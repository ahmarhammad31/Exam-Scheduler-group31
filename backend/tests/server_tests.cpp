// Tests for the whole server: App, Routes and Http, through real network connections.
//
// Build from the project folder:
//   g++ -std=c++17 -O2 -Wall -Wextra -static -pthread backend/tests/server_tests.cpp backend/services/*.cpp backend/storage/*.cpp backend/server/*.cpp backend/third_party/monocypher/monocypher.c -o server_tests.exe -lws2_32
#include <atomic>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>

#ifdef _WIN32
#include <winsock2.h>
#define closeSocket closesocket
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#define closeSocket close
#endif

#include "../server/App.h"
#include "../server/Http.h"
#include "../server/Routes.h"

namespace fs = std::filesystem;
static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("  %s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

struct Answer {
    int status = 0;
    std::string head;
    std::string body;
    bool has(const std::string& text) const { return body.find(text) != std::string::npos; }
};

// Sends the text as it is and reads until the server closes the connection.
static Answer sendRaw(int port, const std::string& text) {
    auto s = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<std::uint16_t>(port));
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    Answer answer;
    if (connect(s, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0) {
        for (std::size_t sent = 0; sent < text.size();) {
            int done = static_cast<int>(send(s, text.data() + sent, static_cast<int>(text.size() - sent), 0));
            if (done <= 0) break;
            sent += static_cast<std::size_t>(done);
        }
        std::string all;
        char buffer[8192];
        int got;
        while ((got = static_cast<int>(recv(s, buffer, sizeof(buffer), 0))) > 0) all.append(buffer, static_cast<std::size_t>(got));
        std::size_t end = all.find("\r\n\r\n");
        if (end != std::string::npos) {
            answer.status = std::atoi(all.c_str() + 9);
            answer.head = all.substr(0, end);
            answer.body = all.substr(end + 4);
        }
    }
    closeSocket(s);
    return answer;
}

// A browser that remembers its cookie.
struct Browser {
    int port;
    std::string cookie;

    Answer get(const std::string& path) { return send("GET", path, "", true); }
    Answer post(const std::string& path, const std::string& body = "{}", bool ownHeader = true) { return send("POST", path, body, ownHeader); }

    Answer send(const std::string& method, const std::string& path, const std::string& body, bool ownHeader) {
        std::string text = method + " " + path + " HTTP/1.1\r\nHost: localhost\r\n";
        if (!cookie.empty()) text += "Cookie: other=1; " + cookie + "\r\n";
        if (ownHeader) text += "X-ExamPlan: 1\r\n";
        Answer answer = sendRaw(port, text + "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
        std::size_t at = answer.head.find("Set-Cookie: ");
        if (at != std::string::npos) cookie = answer.head.substr(at + 12, answer.head.find(';', at) - at - 12);
        return answer;
    }
    Answer login(const std::string& name, const std::string& password) {
        return post("/api/login", "{\"username\":\"" + name + "\",\"password\":\"" + password + "\"}");
    }
};

// The server with its own thread, as in main.
struct Running {
    App app;
    Routes routes;
    HttpServer server;
    std::thread thread;

    explicit Running(const fs::path& folder)
        : app(folder / "data"),
          routes(app, folder / "website"),
          server(0, true, [this](const HttpRequest& request) { return routes.handle(request); }),
          thread([this] { server.run(); }) {}
    ~Running() {
        server.stop();
        thread.join();
    }
};

static const std::string FILES[] = {
    "name,building,capacity\nR1,Main,40\nR2,Main,40\nR3,Main,100\n",
    "name,department\nAli Khan,CS\nSara Malik,CS\nOmar Aziz,EE\nHina Shah,EE\n",
    "roll_no,name,programme\nS1,One,BSCS\nS2,Two,BSCS\nS3,Three,BSEE\n",
    "code,name,department,programme,teacher,duration_minutes\n"
    "CS-101,Programming,CS,BSCS,Ali Khan,180\nCS-201,Data Structures,CS,BSCS,Sara Malik,180\nEE-101,Circuits,EE,BSEE,Omar Aziz,120\n",
    "roll_no,course_code\nS1,CS-101\nS1,CS-201\nS2,CS-101\nS2,CS-201\nS3,EE-101\nS3,CS-101\n"};

static Answer import(Browser& admin, const std::string& enrolments) {
    const char* names[] = {"rooms", "invigilators", "students", "courses", "enrolments"};
    std::string path = "/api/admin/import?", body;
    for (int i = 0; i < 5; ++i) {
        const std::string& file = i == 4 ? enrolments : FILES[i];
        path += std::string(names[i]) + "=" + std::to_string(file.size()) + "&";
        body += file;
    }
    return admin.post(path, body);
}

static void testHttp(int port) {
    std::printf("Network\n");
    check(sendRaw(port, "hello\r\n\r\n").status == 400 && sendRaw(port, "GET api HTTP/1.1\r\n\r\n").status == 400, "text that is not HTTP is refused");
    check(sendRaw(port, "POST /api/login HTTP/1.1\r\nContent-Length: 99999999\r\n\r\n").status == 413, "a body that is too big is refused before it is read");
    check(sendRaw(port, "POST / HTTP/1.1\r\nContent-Length: 5\r\nContent-Length: 6\r\n\r\nhello").status == 400 &&
              sendRaw(port, "POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n").status == 400 &&
              sendRaw(port, "POST / HTTP/1.1\r\nContent-Length: -1\r\n\r\n").status == 400,
          "unclear lengths are refused");
    check(sendRaw(port, "GET / HTTP/1.1\r\nX: " + std::string(20000, 'a') + "\r\n\r\n").status == 400, "headers that are too long are refused");

    Browser browser{port, ""};
    Answer page = browser.get("/");
    check(page.status == 200 && page.body == "<h1>Website</h1>" && page.head.find("text/html") != std::string::npos, "the website is served");
    check(browser.get("/admin/requests").body == "<h1>Website</h1>" && browser.get("/assets/app.js").body == "run()", "pages of the app and its files are served");
    bool safe = true;
    for (const char* path : {"/../data/users.bin", "/..%2fdata%2fusers.bin", "/..\\data\\users.bin", "/%2e%2e/data/users.bin", "/C:/Windows/win.ini"})
        safe = safe && browser.get(path).body == "<h1>Website</h1>";
    check(safe, "no file outside the website folder can be read");
    check(browser.get("/api/nothing").status == 404 && browser.get("/api/login").status == 405, "unknown addresses and wrong methods");
}

static void testLogin(int port) {
    std::printf("Login and roles\n");
    Browser guest{port, ""}, admin{port, ""};
    check(guest.get("/api/me").status == 401 && guest.get("/api/admin/overview").status == 401 && guest.post("/api/admin/generate").status == 401,
          "without login nothing is shown");
    check(guest.post("/api/login", "{\"username\":\"boss\"", true).status == 400 && guest.post("/api/login", "{}").has("username is missing"), "broken requests get a clear message");
    check(guest.post("/api/login", "{}", false).status == 403, "a request from another website is refused");
    check(guest.login("boss", "wrong-pass1").status == 401 && guest.cookie.empty(), "a wrong password does not log in");
    Answer login = admin.login("boss", "admin-pass1");
    check(login.status == 200 && login.has("\"role\":\"admin\"") && login.head.find("HttpOnly; SameSite=Strict") != std::string::npos, "the admin logs in and gets a safe cookie");
}

static void testTimetable(const fs::path& folder) {
    std::printf("From import to timetable\n");
    auto running = std::make_unique<Running>(folder);
    Browser admin{running->server.port(), ""}, student = admin, teacher = admin;
    admin.login("boss", "admin-pass1");
    check(admin.post("/api/admin/generate").status == 409, "generate without data is refused");
    Answer bad = import(admin, FILES[4] + "S9,CS-101\n");
    check(bad.status == 200 && bad.has("\"ok\":false") && bad.has("S9"), "a wrong row is reported and nothing is imported");
    check(admin.post("/api/admin/import?rooms=5", "abc").status == 400, "an incomplete upload is refused");
    check(import(admin, FILES[4]).has("\"ok\":true") && admin.get("/api/admin/overview").has("\"courses\":3"), "good files are imported");

    check(student.post("/api/signup", R"({"rollNo":"S1","password":"student-pass1"})").status == 200 && student.login("s1", "student-pass1").has("\"name\":\"One\""),
          "a student signs up with the roll number");
    check(admin.post("/api/admin/teachers", R"({"teacherId":0,"password":"teacher-pass1"})").has("ali.khan") && teacher.login("ali.khan", "teacher-pass1").status == 200,
          "the admin creates a teacher account");
    bool closed = true;
    for (const char* path : {"/api/admin/overview", "/api/admin/accounts", "/api/admin/settings"})
        closed = closed && student.get(path).status == 403 && teacher.get(path).status == 403;
    for (const char* path : {"/api/admin/generate", "/api/admin/undo", "/api/admin/publish", "/api/admin/move", "/api/admin/settings", "/api/admin/import"})
        closed = closed && student.post(path).status == 403 && teacher.post(path).status == 403;
    check(closed && student.get("/api/teacher").status == 403 && teacher.get("/api/student").status == 403, "students and teachers cannot use the admin's functions");

    check(admin.post("/api/admin/generate").status == 200 && admin.get("/api/admin/overview").has("\"placed\":3"), "the timetable is generated");
    check(student.get("/api/student").has("\"version\":0") && student.get("/api/student").has("\"time\":null"), "students do not see the draft");
    check(admin.post("/api/admin/publish").has("\"version\":1") && admin.post("/api/admin/publish").status == 409, "it is published once");
    Answer own = student.get("/api/student");
    check(own.has("CS-101") && own.has("CS-201") && !own.has("EE-101") && !own.has("\"time\":null") && !own.has("invigilators"), "a student sees only the own exams");
    check(student.get("/api/courses?q=cs%2D2").has("CS-201") && !student.get("/api/courses?q=cs%2D2").has("CS-101"), "course search");

    std::printf("Requests, undo and versions\n");
    check(teacher.post("/api/teacher/requests", R"({"courseId":1,"day":6,"slot":1,"reason":"Trip"})").status == 403, "a teacher cannot move another teacher's exam");
    check(teacher.post("/api/teacher/requests", R"({"courseId":0,"day":6,"slot":1,"reason":"Trip"})").status == 200 && admin.get("/api/admin/requests").has("Trip"),
          "a request reaches the admin");
    check(admin.post("/api/admin/approve", R"({"id":0})").has("\"approved\":true") && teacher.get("/api/teacher").has("\"status\":\"approved\""), "the admin approves it and the teacher sees it");
    check(admin.post("/api/admin/approve", R"({"id":0})").status == 409, "it cannot be decided twice");
    admin.post("/api/admin/publish");
    Answer changed = student.get("/api/student");
    check(changed.has("\"version\":2") && changed.has("\"changed\":true") && changed.has("\"oldTime\""), "after publishing, the student sees the changed exam marked");
    admin.post("/api/admin/settings", R"({"repairDepth":0})");
    Answer clash = admin.post("/api/admin/move", R"({"courseId":1,"day":6,"slot":1})");
    check(clash.status == 409 && clash.has("This would clash 2 students with CS-101."), "a move that clashes is refused with the reason");
    teacher.post("/api/teacher/requests", R"({"courseId":0,"day":0,"slot":0,"reason":"Back"})");
    std::string before = admin.get("/api/admin/timetable").body;
    check(admin.post("/api/admin/undo").status == 200 && teacher.get("/api/teacher").has("\"status\":\"undone\""), "undo takes the approved move back");
    check(admin.get("/api/admin/version?number=1").has("\"newer\":2") && admin.get("/api/admin/version?number=0").has("\"older\":1") && admin.get("/api/admin/version?number=7").status == 404,
          "versions can be stepped back and forward");
    check(admin.post("/api/admin/restore-version", R"({"number":2})").status == 200 && admin.get("/api/admin/timetable").body == before, "an older version becomes the draft again");

    std::printf("Settings, lock mode and accounts\n");
    check(admin.post("/api/admin/settings", R"({"examDays":0})").status == 400 && admin.post("/api/admin/settings", R"({"examDays":10,"color":1})").status == 400 &&
              admin.get("/api/info").has("\"days\":12"),
          "wrong settings are refused, and none of them is used");
    check(admin.post("/api/admin/settings", R"({"lockMode":1})").status == 200 && admin.post("/api/admin/undo").status == 403 &&
              teacher.post("/api/teacher/requests", R"({"courseId":0,"day":3,"slot":0,"reason":"x"})").status == 403 && student.get("/api/student").status == 200 &&
              admin.post("/api/admin/settings", R"({"lockMode":0})").status == 200,
          "lock mode stops every change, but the admin can switch it off");
    check(admin.post("/api/admin/account-status", R"({"id":1,"active":false})").status == 200 && student.get("/api/me").status == 401, "a disabled user is logged out at once");
    admin.post("/api/admin/account-status", R"({"id":1,"active":true})");

    std::printf("Archive and restart\n");
    check(admin.post("/api/admin/archives", R"({"name":"Fall"})").status == 200 && admin.post("/api/admin/archives", R"({"name":"Fall"})").status == 409, "the semester is archived");
    std::string timetable = admin.get("/api/admin/timetable").body, overview = admin.get("/api/admin/overview").body;
    running.reset();
    running = std::make_unique<Running>(folder);
    admin.port = student.port = teacher.port = running->server.port();
    check(admin.get("/api/me").status == 401, "after a restart everybody logs in again");
    admin.login("boss", "admin-pass1");
    check(admin.get("/api/admin/timetable").body == timetable && admin.get("/api/admin/overview").body == overview, "timetable, versions, undo steps and requests survive a restart");
    check(import(admin, "roll_no,course_code\nS1,CS-101\n").has("\"ok\":true") && admin.get("/api/admin/overview").has("\"placed\":0") && admin.get("/api/admin/requests").has("\"waiting\":[]"),
          "a new import starts again with an empty timetable");
    check(admin.post("/api/admin/restore-archive", R"({"id":0})").status == 200 && admin.get("/api/admin/overview").has("\"placed\":3"), "the archived semester comes back");
    running.reset();
    running = std::make_unique<Running>(folder);
    admin.port = student.port = running->server.port();
    admin.login("boss", "admin-pass1");
    check(admin.get("/api/admin/overview").has("\"placed\":3") && student.login("S1", "student-pass1").has("\"linked\":true"), "and it is still there after another restart");

    std::printf("Many browsers together\n");
    admin.post("/api/admin/publish");
    std::atomic<int> good{0}, wrong{0};
    DynamicArray<std::thread> threads;
    for (int t = 0; t < 12; ++t)
        threads.push(std::thread([&, t] {
            Browser one = t % 3 == 0 ? admin : student;
            for (int i = 0; i < 25; ++i) {
                Answer answer = t % 3 != 0 ? one.get("/api/student") : one.post(i % 2 ? "/api/admin/undo" : "/api/admin/generate");
                bool ok = t % 3 != 0 ? answer.status == 200 && answer.has("CS-201") : answer.status == 200 || answer.status == 409;
                ok ? ++good : ++wrong;
            }
        }));
    for (std::thread& thread : threads) thread.join();
    check(good == 300 && wrong == 0, "300 requests from 12 browsers, while the timetable changes");
    check(admin.get("/api/admin/overview").has("\"clashes\":0"), "there is still no clash");
    for (int i = 0; i < 12; ++i) Browser{admin.port, ""}.login("boss", "wrong-pass1");
    check(Browser{admin.port, ""}.login("boss", "admin-pass1").status == 429, "after 10 wrong passwords the address has to wait");
}

int main() {
    fs::path folder = fs::temp_directory_path() / "examplan_server_tests";
    fs::remove_all(folder);
    try {
        fs::create_directories(folder / "website" / "assets");
        std::ofstream(folder / "website" / "index.html") << "<h1>Website</h1>";
        std::ofstream(folder / "website" / "assets" / "app.js") << "run()";
        {
            Running running(folder);
            running.app.auth.createAdmin("boss", "admin-pass1");
            testHttp(running.server.port());
            testLogin(running.server.port());
        }
        testTimetable(folder);
    } catch (const std::exception& error) {
        std::printf("  FAIL  stopped by an error: %s\n", error.what());
        ++failures;
    }
    fs::remove_all(folder);
    std::printf(failures == 0 ? "\nAll tests passed\n" : "\n%d checks FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
