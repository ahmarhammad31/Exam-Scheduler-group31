// Tests for Password and Auth.
//
// Build from the project folder (one line):
//   g++ -std=c++17 -O2 -Wall -Wextra -static -pthread backend/tests/auth_tests.cpp backend/services/Auth.cpp backend/services/Password.cpp backend/server/Worker.cpp backend/third_party/monocypher/monocypher.c -o auth_tests.exe
#include <atomic>
#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>

#include "../models/RequestError.h"
#include "../services/Auth.h"
#include "../third_party/monocypher/monocypher.h"

namespace fs = std::filesystem;
static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("  %s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

// The HTTP status of the error, or 0 if there was none.
template <typename Action>
static int statusOf(Action action) {
    try {
        action();
    } catch (const RequestError& error) {
        return error.status;
    }
    return 0;
}

template <typename Action>
static std::string messageOf(Action action) {
    try {
        action();
    } catch (const RequestError& error) {
        return error.what();
    }
    return "";
}

static void addStudent(Dataset& data, const char* rollNo) {
    StudentRecord student;
    student.id = static_cast<std::uint32_t>(data.students.size());
    setText(student.rollNo, rollNo);
    data.students.push(student);
}

static void addTeacher(Dataset& data, const char* name) {
    InvigilatorRecord teacher;
    teacher.id = static_cast<std::uint32_t>(data.invigilators.size());
    setText(teacher.name, name);
    data.invigilators.push(teacher);
}

static void testPassword() {
    std::printf("Password\n");
    {
        // The official Argon2id example from RFC 9106, section 5.3.
        std::uint8_t pass[32], salt[16], key[8], extra[12], hash[32];
        std::memset(pass, 1, sizeof(pass));
        std::memset(salt, 2, sizeof(salt));
        std::memset(key, 3, sizeof(key));
        std::memset(extra, 4, sizeof(extra));
        const std::uint8_t expected[32] = {0x0d, 0x64, 0x0d, 0xf5, 0x8d, 0x78, 0x76, 0x6c, 0x08, 0xc0, 0x37,
                                           0xa3, 0x4a, 0x8b, 0x53, 0xc9, 0xd0, 0x1e, 0xf0, 0x45, 0x2d, 0x75,
                                           0xb6, 0x5e, 0xb5, 0x25, 0x20, 0xe9, 0x6b, 0x01, 0xe6, 0x59};
        DynamicArray<std::uint64_t> memory(32 * 128, 0);
        crypto_argon2(hash, 32, memory.begin(), {CRYPTO_ARGON2_ID, 32, 3, 4}, {pass, salt, 32, 16}, {key, extra, 8, 12});
        check(std::memcmp(hash, expected, 32) == 0, "the library gives the published Argon2id result");
    }
    PasswordHash a = hashPassword("exam2026"), b = hashPassword("exam2026");
    check(std::memcmp(a.salt, b.salt, 16) != 0 && std::memcmp(a.hash, b.hash, 32) != 0,
          "the same password gets a different salt and hash each time");
    check(passwordMatches("exam2026", a) && passwordMatches("exam2026", b), "the right password matches");
    check(!passwordMatches("exam2027", a) && !passwordMatches("Exam2026", a) && !passwordMatches("", a),
          "a wrong password does not match");
    HashTable<std::string, int> tokens;
    bool different = true;
    for (int i = 0; i < 10000; ++i) different = tokens.set(randomToken(32), i) && different;
    check(different && randomToken(32).size() == 64, "10000 tokens are all different");
}

struct Server {
    explicit Server(const fs::path& folder, std::chrono::seconds sessionLength = std::chrono::hours(8))
        : auth((addPeople(data), data), config, worker, folder, sessionLength) {}

    static void addPeople(Dataset& data) {
        addStudent(data, "BSCS25001");
        addStudent(data, "BSCS25002");
        addTeacher(data, "Ali Khan");
        addTeacher(data, "Dr. Sara Malik");
        addTeacher(data, "Omar Raza");
        addTeacher(data, "OMAR RAZA");
    }

    Dataset data;
    ConfigRecord config;
    Worker worker;
    Auth auth;
};

static void testAccounts(const fs::path& folder) {
    std::printf("Accounts\n");
    Server server(folder);
    Auth& auth = server.auth;
    auto signUp = [&](const char* rollNo, const std::string& password) {
        return statusOf([&] { auth.signUp(rollNo, password); });
    };
    check(signUp("BSCS25001", "short1") == 400 && signUp("BSCS25001", "onlyletters") == 400 &&
              signUp("BSCS25001", "12345678") == 400 && signUp("BSCS25001", std::string(72, 'a') + "1") == 400,
          "weak or too long passwords are refused");
    check(signUp("BSCS99999", "exam2026") == 400 && signUp("Ali Khan", "exam2026") == 400 && signUp("", "exam2026") == 400,
          "only students from the student list can sign up");
    check(signUp(" bscs25001", "exam2026") == 0 && signUp("BSCS25001", "other2026") == 409, "one account per student");

    Account account = auth.whoIs(auth.login("BSCS25001", "exam2026"));
    check(account.role == Role::Student && account.personId == 0 && account.username == "bscs25001",
          "a student can log in and is linked to the student list");

    check(auth.createTeacher(1, "teach2026") == "dr.sara.malik", "a teacher's username is made from the name");
    account = auth.whoIs(auth.login("dr.sara.malik", "teach2026"));
    check(account.role == Role::Teacher && account.personId == 1, "a teacher can log in");
    check(statusOf([&] { auth.createTeacher(2, "teach2026"); }) == 409 &&
              statusOf([&] { auth.createTeacher(77, "teach2026"); }) == 400,
          "teachers with the same username, or unknown ones, are refused");

    server.worker.run([&] { server.config.registrationOpen = 0; });
    check(signUp("BSCS25002", "exam2026") == 403, "the admin can close sign-up");
}

static void testLogin(const fs::path& folder) {
    std::printf("Login and sessions\n");
    Server server(folder);
    Auth& auth = server.auth;
    auth.signUp("BSCS25001", "exam2026");
    auth.createAdmin("admin", "admin2026");
    std::string wrongName = messageOf([&] { auth.login("bscs25002", "exam2026"); });
    std::string wrongPassword = messageOf([&] { auth.login("bscs25001", "exam2027"); });
    check(!wrongName.empty() && wrongName == wrongPassword, "a wrong username and a wrong password look the same");
    check(statusOf([&] { auth.login("bscs25001", std::string(1000000, 'a')); }) == 401, "a huge password is refused");

    std::string student = auth.login("bscs25001", "exam2026"), admin = auth.login("admin", "admin2026");
    check(statusOf([&] { auth.require(student, Role::Admin); }) == 403 && auth.require(admin, Role::Admin).role == Role::Admin,
          "a student cannot use admin functions");
    check(statusOf([&] { auth.whoIs(""); }) == 401 && statusOf([&] { auth.whoIs(std::string(64, '0')); }) == 401,
          "a made-up token is refused");
    std::string second = auth.login("bscs25001", "exam2026");
    auth.logout(student);
    check(statusOf([&] { auth.whoIs(student); }) == 401 && statusOf([&] { auth.whoIs(second); }) == 0,
          "logout ends only that session");

    check(statusOf([&] { auth.changePassword(second, "wrong2026", "new12026"); }) == 400 &&
              statusOf([&] { auth.changePassword(second, "exam2026", "weak"); }) == 400,
          "changing a password needs the current one and a strong new one");
    std::string third = auth.login("bscs25001", "exam2026");
    auth.changePassword(second, "exam2026", "changed2026");
    check(statusOf([&] { auth.whoIs(third); }) == 401 && statusOf([&] { auth.whoIs(second); }) == 0,
          "a changed password logs out the other devices");
    check(statusOf([&] { auth.login("bscs25001", "exam2026"); }) == 401 &&
              statusOf([&] { auth.login("bscs25001", "changed2026"); }) == 0,
          "only the new password works");
    auth.resetPassword(0, "reset2026");
    check(statusOf([&] { auth.whoIs(second); }) == 401 && statusOf([&] { auth.login("bscs25001", "reset2026"); }) == 0,
          "the admin can reset a forgotten password");

    std::string fourth = auth.login("bscs25001", "reset2026");
    auth.setStatus(0, UserStatus::Disabled);
    check(statusOf([&] { auth.whoIs(fourth); }) == 401 && statusOf([&] { auth.login("bscs25001", "reset2026"); }) == 403,
          "a disabled user is logged out and cannot log in");
    auth.setStatus(0, UserStatus::Active);
    check(statusOf([&] { auth.whoIs(fourth); }) == 401, "enabling a user does not bring old sessions back");
    check(statusOf([&] { auth.setStatus(1, UserStatus::Disabled); }) == 409 && statusOf([&] { auth.whoIs(admin); }) == 0,
          "the last admin cannot be disabled");
}

static void testExpiry(const fs::path& folder) {
    Server server(folder, std::chrono::seconds(1));
    server.auth.createAdmin("admin", "admin2026");
    std::string token = server.auth.login("admin", "admin2026");
    bool before = statusOf([&] { server.auth.whoIs(token); }) == 0;
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    check(before && statusOf([&] { server.auth.whoIs(token); }) == 401, "a session ends after its time");
}

static void testRestart(const fs::path& folder) {
    std::printf("Restart and import\n");
    {
        Server server(folder);
        server.auth.signUp("BSCS25002", "exam2026");
        server.auth.createTeacher(0, "teach2026");
        server.auth.resetPassword(0, "reset2026");
    }
    std::ifstream in(folder / "users.bin", std::ios::binary);
    std::string bytes(std::istreambuf_iterator<char>(in), {});
    in.close();
    check(bytes.find("bscs25002") != std::string::npos && bytes.find("exam2026") == std::string::npos &&
              bytes.find("reset2026") == std::string::npos,
          "the file does not contain any password");

    Server server(folder);
    std::string student = server.auth.login("bscs25002", "reset2026"), teacher = server.auth.login("ali.khan", "teach2026");
    check(server.auth.whoIs(student).personId == 1, "accounts survive a restart");
    server.worker.run([&] {
        Dataset imported;
        addStudent(imported, "BSCS25002");
        addTeacher(imported, "Zara Butt");
        server.data = imported;
        server.auth.linkPeople();
    });
    check(server.auth.whoIs(student).personId == 0 && server.auth.whoIs(teacher).personId == NO_ID,
          "after an import, accounts are linked to the new ids");
}

static void testManyUsers(const fs::path& folder) {
    std::printf("Many requests at once\n");
    Server server(folder);
    server.auth.signUp("BSCS25002", "exam2026");
    std::atomic<int> created{0}, refused{0}, wrong{0};
    DynamicArray<std::thread> threads;
    for (int t = 0; t < 6; ++t)
        threads.push(std::thread([&] {
            int status = statusOf([&] { server.auth.signUp("BSCS25001", "exam2026"); });
            if (status == 0) ++created;
            if (status == 409) ++refused;
            for (int i = 0; i < 3; ++i) {
                std::string token = server.auth.login("bscs25002", "exam2026");
                if (server.auth.whoIs(token).username != "bscs25002") ++wrong;
                server.auth.logout(token);
                if (statusOf([&] { server.auth.whoIs(token); }) != 401) ++wrong;
            }
        }));
    for (std::thread& thread : threads) thread.join();
    check(created == 1 && refused == 5, "six sign-ups for one student make one account");
    check(wrong == 0, "sessions never get mixed up");
}

int main() {
    fs::path folder = fs::temp_directory_path() / "examplan_auth_tests";
    try {
        fs::remove_all(folder);
        testPassword();
        testAccounts(folder / "accounts");
        testLogin(folder / "login");
        testExpiry(folder / "expiry");
        testRestart(folder / "restart");
        testManyUsers(folder / "many");
    } catch (const std::exception& error) {
        std::printf("  FAIL  stopped by an error: %s\n", error.what());
        ++failures;
    }
    fs::remove_all(folder);
    std::printf(failures == 0 ? "\nAll tests passed\n" : "\n%d checks FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
