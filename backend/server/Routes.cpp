#include "Routes.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <utility>

#include "../algo/MergeSort.h"
#include "../models/RequestError.h"

namespace {

constexpr int MAX_WRONG_LOGINS = 10;  // per address and minute
constexpr const char* COOKIE = "examplan_session";

enum class Access { Public, Anyone, Student, Teacher, Admin };  // Anyone means anyone who is logged in

using Call = Routes::Call;

struct Route {
    const char* method;
    const char* path;
    Access access;
    Json (*run)(App& app, Call& call);
};

// ---- Reading what the browser sent ----

std::uint32_t idFrom(std::int64_t number) {
    if (number < 0 || number >= NO_ID) throw RequestError(400, "This id is not valid.");
    return static_cast<std::uint32_t>(number);
}

std::uint32_t id(const Call& call, const char* name) { return idFrom(call.body.number(name)); }

int smallNumber(const Call& call, const char* name) {
    std::int64_t number = call.body.number(name);
    if (number < 0 || number > 255) throw RequestError(400, std::string(name) + " is not valid.");
    return static_cast<int>(number);
}

std::size_t numberParameter(const Call& call, const char* name) {
    std::string text = call.request.parameter(name);
    if (text.empty() || text.size() > 9) throw RequestError(400, std::string(name) + " is missing or not valid.");
    std::size_t number = 0;
    for (char c : text) {
        if (c < '0' || c > '9') throw RequestError(400, std::string(name) + " must be a number.");
        number = number * 10 + static_cast<std::size_t>(c - '0');
    }
    return number;
}

// ---- Turning records into JSON. The caller holds the read lock. ----

Json slotJson(const App& app, int day, int slot) {
    if (day == NOT_PLACED) return Json();
    return Json::object().set("day", day).set("slot", slot).set("start", app.scheduler->startOf(day, slot));
}

const char* roleName(Role role) {
    return role == Role::Admin ? "admin" : role == Role::Teacher ? "teacher" : "student";
}

bool sameSlot(const ExamRecord& a, const ExamRecord& b) { return a.day == b.day && a.slot == b.slot; }

bool sameRooms(const ExamRecord& a, const ExamRecord& b) {
    if (a.roomCount != b.roomCount) return false;
    for (int r = 0; r < a.roomCount; ++r)
        if (a.rooms[r].roomId != b.rooms[r].roomId) return false;
    return true;
}

// `before` is the same exam in the version before, or nullptr.
Json examJson(const App& app, const ExamRecord& exam, bool withTeachers, const ExamRecord* before = nullptr) {
    const CourseRecord& course = app.data.courses[exam.courseId];
    Json rooms = Json::list();
    for (int r = 0; r < exam.roomCount; ++r) {
        const RoomAssignment& used = exam.rooms[r];
        const RoomRecord& room = app.data.rooms[used.roomId];
        Json item = Json::object();
        item.set("name", room.name).set("building", room.building).set("students", used.seatsUsed);
        if (withTeachers) {
            Json teachers = Json::list();
            for (int k = 0; k < used.invigilatorCount; ++k) teachers.push(app.data.invigilators[used.invigilatorIds[k]].name);
            item.set("invigilators", teachers);
        }
        rooms.push(item);
    }
    Json result = Json::object();
    result.set("id", course.id).set("code", course.code).set("name", course.name);
    result.set("department", course.department).set("programme", course.programme);
    result.set("teacher", app.data.invigilators[course.teacherId].name).set("students", course.enrolledCount);
    result.set("minutes", course.durationMinutes).set("time", slotJson(app, exam.day, exam.slot)).set("rooms", rooms);
    bool moved = before && !sameSlot(exam, *before);
    result.set("changed", before && (moved || !sameRooms(exam, *before)));
    if (moved) result.set("oldTime", slotJson(app, before->day, before->slot));
    return result;
}

// The exam in the version before the published one, so that the browser can highlight what is new.
const ExamRecord* examBefore(const App& app, std::uint32_t courseId) {
    const auto* newest = app.history.versions().last();
    if (!newest || !newest->previous || courseId >= newest->previous->value.exams.size()) return nullptr;
    return &newest->previous->value.exams[courseId];
}

bool earlier(const ExamRecord& a, const ExamRecord& b) {
    if (a.day != b.day) return a.day < b.day;  // unplaced exams have day 255, so they come last
    return a.slot != b.slot ? a.slot < b.slot : a.courseId < b.courseId;
}

Json examsJson(const App& app, DynamicArray<ExamRecord> exams, bool withTeachers) {
    mergeSort(exams, earlier);
    Json list = Json::list();
    for (const ExamRecord& exam : exams) list.push(examJson(app, exam, withTeachers, examBefore(app, exam.courseId)));
    return list;
}

Json studentJson(const App& app, std::uint32_t studentId) {
    const StudentRecord& student = app.data.students[studentId];
    const Version* version = app.published();
    DynamicArray<ExamRecord> exams;
    for (std::uint32_t courseId : app.index->coursesOf(studentId)) {
        ExamRecord notPlaced;
        notPlaced.courseId = courseId;
        exams.push(version ? version->exams[courseId] : notPlaced);
    }
    Json result = Json::object();
    result.set("name", student.name).set("rollNo", student.rollNo).set("programme", student.programme);
    result.set("version", version ? version->number : 0).set("exams", examsJson(app, exams, false));
    return result;
}

Json requestJson(const App& app, const RequestRecord& request) {
    static const char* const STATUS[] = {"waiting", "approved", "rejected", "undone"};
    const CourseRecord& course = app.data.courses[request.courseId];
    const ExamRecord& exam = app.scheduler->exams()[request.courseId];
    Json result = Json::object();
    result.set("id", request.id).set("courseId", course.id).set("code", course.code).set("course", course.name);
    result.set("teacher", app.data.invigilators[request.teacherId].name).set("createdAt", request.createdAt);
    result.set("status", STATUS[static_cast<int>(request.status)]).set("reason", request.reason).set("answer", request.answer);
    result.set("from", slotJson(app, request.oldDay, request.oldSlot)).set("to", slotJson(app, request.newDay, request.newSlot));
    result.set("now", slotJson(app, exam.day, exam.slot));
    return result;
}

Json planJson(const App& app, const MovePlan& plan) {
    Json moves = Json::list();
    for (const ExamRecord& exam : plan.changes) {
        const ExamRecord& before = app.scheduler->exams()[exam.courseId];
        Json one = Json::object();
        one.set("code", app.data.courses[exam.courseId].code).set("onlyRooms", sameSlot(exam, before));
        one.set("from", slotJson(app, before.day, before.slot)).set("to", slotJson(app, exam.day, exam.slot));
        moves.push(one);
    }
    return Json::object().set("problem", plan.problem).set("connected", plan.connected).set("moves", moves);
}

// The numbers that every page needs to draw a timetable.
Json periodJson(const ConfigRecord& config) {
    Json result = Json::object();
    result.set("days", config.examDays).set("slots", config.slotsPerDay).set("slotHours", config.slotHours);
    result.set("gapMinutes", config.slotGapMinutes).set("firstExamStart", config.firstExamStart);
    result.set("freezeHours", config.freezeHours).set("pollSeconds", config.pollSeconds);
    result.set("registrationOpen", config.registrationOpen != 0).set("lockMode", config.lockMode != 0);
    return result;
}

Json accountJson(const App& app, const Account& account) {
    std::string name = account.username;
    if (account.role == Role::Student && account.personId != NO_ID) name = app.data.students[account.personId].name;
    if (account.role == Role::Teacher && account.personId != NO_ID) name = app.data.invigilators[account.personId].name;
    Json result = Json::object();
    result.set("id", account.id).set("username", account.username).set("role", roleName(account.role));
    result.set("name", name).set("active", account.status == UserStatus::Active).set("linked", account.personId != NO_ID);
    return result;
}

Json done() { return Json::object().set("ok", true); }

std::uint32_t personOf(const Call& call, std::size_t count) {
    if (call.account.personId >= count) throw RequestError(409, "Your account is not in the current semester's data.");
    return call.account.personId;
}

// ---- Everybody ----

Json getInfo(App& app, Call&) {
    auto lock = app.worker.read();
    return periodJson(app.config);
}

Json signUp(App& app, Call& call) {
    app.auth.signUp(call.body.text("rollNo"), call.body.text("password"));
    return done();
}

Json logout(App& app, Call& call) {
    app.auth.logout(call.token);
    call.cookie = std::string(COOKIE) + "=; HttpOnly; SameSite=Strict; Path=/; Max-Age=0";
    return done();
}

Json getMe(App& app, Call& call) {
    auto lock = app.worker.read();
    return accountJson(app, call.account);
}

Json changePassword(App& app, Call& call) {
    app.auth.changePassword(call.token, call.body.text("current"), call.body.text("next"));
    return done();
}

// Asked by every browser every few seconds, so the answer is small. If a number is different from last
// time, the page loads its data again.
Json getPoll(App& app, Call& call) {
    auto lock = app.worker.read();
    const Version* version = app.published();
    Json result = Json::object();
    result.set("version", version ? version->number : 0).set("poll", app.config.pollSeconds);
    result.set("lockMode", app.config.lockMode != 0);
    if (call.account.role != Role::Student) result.set("revision", app.revision.load());
    return result;
}

Json searchCourses(App& app, Call& call) {
    auto lock = app.worker.read();
    const Version* version = app.published();
    Json list = Json::list();
    for (std::uint32_t courseId : app.index->searchCourses(call.request.parameter("q"), 20)) {
        ExamRecord exam;
        exam.courseId = courseId;
        if (version) exam = version->exams[courseId];
        list.push(examJson(app, exam, false, examBefore(app, courseId)));
    }
    return list;
}

// ---- Student and teacher ----

Json getStudent(App& app, Call& call) {
    auto lock = app.worker.read();
    return studentJson(app, personOf(call, app.data.students.size()));
}

Json getTeacher(App& app, Call& call) {
    auto lock = app.worker.read();
    std::uint32_t teacher = personOf(call, app.data.invigilators.size());
    const Version* version = app.published();
    DynamicArray<ExamRecord> own, duties;
    for (const CourseRecord& course : app.data.courses) {
        ExamRecord exam;
        exam.courseId = course.id;
        if (version) exam = version->exams[course.id];
        if (course.teacherId == teacher) own.push(exam);
        for (int r = 0; r < exam.roomCount; ++r) {
            for (int k = 0; k < exam.rooms[r].invigilatorCount; ++k) {
                if (exam.rooms[r].invigilatorIds[k] != teacher) continue;
                ExamRecord duty = exam;  // only the room where this teacher has to be
                duty.rooms[0] = exam.rooms[r];
                duty.roomCount = 1;
                duties.push(duty);
            }
        }
    }
    mergeSort(duties, earlier);
    Json dutyList = Json::list(), requests = Json::list();
    for (const ExamRecord& duty : duties) dutyList.push(examJson(app, duty, true));
    for (std::size_t i = app.requests.all().size(); i-- > 0;)  // newest first
        if (app.requests.all()[i].teacherId == teacher) requests.push(requestJson(app, app.requests.all()[i]));
    Json result = Json::object();
    result.set("name", app.data.invigilators[teacher].name).set("version", version ? version->number : 0);
    result.set("exams", examsJson(app, own, true)).set("duties", dutyList).set("requests", requests);
    result.set("limit", app.config.requestsPerTeacher).set("windowHours", app.config.requestWindowHours);
    return result;
}

Json submitRequest(App& app, Call& call) {
    std::uint32_t id = app.submitRequest(call.account.personId, idFrom(call.body.number("courseId")), smallNumber(call, "day"),
                                         smallNumber(call, "slot"), call.body.text("reason"));
    return Json::object().set("id", id);
}

// ---- Admin: timetable ----

Json getOverview(App& app, Call&) {
    auto lock = app.worker.read();
    TimetableReport report = app.scheduler->report(App::now());
    Json unplaced = Json::list();
    for (const UnplacedExam& exam : report.unplaced)
        unplaced.push(Json::object().set("code", app.data.courses[exam.courseId].code).set("reason", exam.reason));
    const Version* version = app.published();
    Json result = Json::object();
    result.set("courses", app.data.courses.size()).set("students", app.data.students.size());
    result.set("rooms", app.data.rooms.size()).set("teachers", app.data.invigilators.size());
    result.set("enrolments", app.data.enrolments.size()).set("placed", report.placed).set("slotsUsed", report.slotsUsed);
    result.set("clashes", report.clashes).set("duties", report.duties).set("fewestDuties", report.fewestDuties);
    result.set("mostDuties", report.mostDuties).set("unplaced", unplaced);
    result.set("version", version ? version->number : 0).set("publishedAt", version ? version->when : 0);
    result.set("unpublished", app.unpublishedChanges()).set("undoSteps", app.history.undoSteps().size());
    result.set("waitingRequests", app.requests.queue(app.scheduler->exams()).size());

    // Level order gives all departments directly after the root.
    Json departments = Json::list();
    app.index->tree().levelOrder([&](const TreeItem& item, int depth) {
        if (depth == 1)
            departments.push(Json::object().set("name", item.name).set("courses", item.courses).set("seats", item.seats));
    });
    result.set("departments", departments);
    return result;
}

Json getTimetable(App& app, Call&) {
    auto lock = app.worker.read();
    const Version* version = app.published();
    DynamicArray<ExamRecord> exams = app.scheduler->exams();
    mergeSort(exams, earlier);
    Json list = Json::list();
    for (const ExamRecord& exam : exams)
        list.push(examJson(app, exam, true, version ? &version->exams[exam.courseId] : nullptr));
    return list;
}

// Pre-order: every department is followed by its programmes, and every programme by its courses.
Json getMenu(App& app, Call&) {
    auto lock = app.worker.read();
    Json list = Json::list();
    app.index->tree().preOrder([&](const TreeItem& item, int depth) {
        if (depth == 1 || depth == 2)
            list.push(Json::object().set("name", item.name).set("depth", depth).set("courses", item.courses));
    });
    return list;
}

Json generate(App& app, Call& call) {
    app.generate(call.account.id);
    return done();
}

Json previewMove(App& app, Call& call) {
    std::uint32_t course = id(call, "courseId");
    int day = smallNumber(call, "day"), slot = smallNumber(call, "slot");
    auto lock = app.worker.read();
    if (course >= app.data.courses.size()) throw RequestError(400, "This course does not exist.");
    return planJson(app, app.scheduler->planMove(course, day, slot, App::now()));
}

Json moveExam(App& app, Call& call) {
    app.move(call.account.id, id(call, "courseId"), smallNumber(call, "day"), smallNumber(call, "slot"));
    return done();
}

Json undo(App& app, Call& call) {
    app.undo(call.account.id);
    return done();
}

Json publish(App& app, Call& call) { return Json::object().set("version", app.publish(call.account.id)); }

// ---- Admin: requests, history and versions ----

Json getRequests(App& app, Call&) {
    auto lock = app.worker.read();
    Json waiting = Json::list(), decided = Json::list();
    for (std::uint32_t id : app.requests.queue(app.scheduler->exams())) {
        const RequestRecord& request = app.requests.all()[id];
        Json one = requestJson(app, request);
        one.set("plan", planJson(app, app.scheduler->planMove(request.courseId, request.newDay, request.newSlot, App::now())));
        waiting.push(one);
    }
    for (std::size_t i = app.requests.all().size(); i-- > 0 && decided.size() < 50;)
        if (app.requests.all()[i].status != RequestStatus::Waiting) decided.push(requestJson(app, app.requests.all()[i]));
    return Json::object().set("waiting", waiting).set("decided", decided);
}

Json approve(App& app, Call& call) {
    RequestRecord request = app.approve(call.account.id, id(call, "id"));
    return Json::object().set("approved", request.status == RequestStatus::Approved).set("answer", request.answer);
}

Json reject(App& app, Call& call) {
    app.reject(call.account.id, id(call, "id"), call.body.text("reason"));
    return done();
}

Json getHistory(App& app, Call&) {
    static const char* const KINDS[] = {"import", "generate", "move", "undo", "publish", "restore", "settings", "archive"};
    DynamicArray<Account> accounts = app.auth.accounts();  // takes the lock itself, so it comes first
    auto lock = app.worker.read();
    Json list = Json::list();
    bool sameData = true;  // before the last import, the course ids meant other courses
    const DynamicArray<Action>& actions = app.history.actions();
    for (std::size_t i = actions.size(); i-- > 0 && list.size() < 100;) {
        const Action& action = actions[i];
        Json one = Json::object();
        one.set("number", action.number).set("when", action.when).set("kind", KINDS[static_cast<int>(action.kind)]);
        one.set("exams", action.exams).set("user", action.userId < accounts.size() ? Json(accounts[action.userId].username) : Json());
        if (sameData && action.courseId < app.data.courses.size()) one.set("code", app.data.courses[action.courseId].code);
        if (action.kind == ChangeKind::Import) sameData = false;
        list.push(one);
    }
    return Json::object().set("actions", list).set("undoSteps", app.history.undoSteps().size());
}

// One published version. `older` and `newer` are the numbers of its neighbours in the linked list.
Json getVersion(App& app, Call& call) {
    std::size_t number = numberParameter(call, "number");  // 0 is the newest
    auto lock = app.worker.read();
    const auto* node = app.history.versions().last();
    while (node && number != 0 && node->value.number != number) node = node->previous;
    if (!node) {
        if (number == 0) return Json();
        throw RequestError(404, "This version does not exist.");
    }
    const DynamicArray<ExamRecord>* before = node->previous ? &node->previous->value.exams : nullptr;
    DynamicArray<ExamRecord> exams = node->value.exams;
    mergeSort(exams, earlier);
    Json list = Json::list();
    for (const ExamRecord& exam : exams)
        list.push(examJson(app, exam, false, before && exam.courseId < before->size() ? &(*before)[exam.courseId] : nullptr));
    Json result = Json::object();
    result.set("number", node->value.number).set("when", node->value.when).set("exams", list);
    result.set("older", node->previous ? Json(node->previous->value.number) : Json());
    result.set("newer", node->next ? Json(node->next->value.number) : Json());
    return result;
}

Json restoreVersion(App& app, Call& call) {
    app.restoreVersion(call.account.id, id(call, "number"));
    return done();
}

// ---- Admin: data, settings and accounts ----

// The body is the five CSV files one after another. The query says how long each of them is.
Json importFiles(App& app, Call& call) {
    ImportFiles files;
    std::string* const targets[] = {&files.rooms, &files.invigilators, &files.students, &files.courses, &files.enrolments};
    const char* const names[] = {"rooms", "invigilators", "students", "courses", "enrolments"};
    std::size_t at = 0;
    for (int i = 0; i < 5; ++i) {
        std::size_t length = numberParameter(call, names[i]);
        if (length > call.request.body.size() - at) throw RequestError(400, "The upload is not complete.");
        *targets[i] = call.request.body.substr(at, length);
        at += length;
    }
    if (at != call.request.body.size()) throw RequestError(400, "The upload is not complete.");

    ImportResult result = importCsv(files);
    Json errors = Json::list();
    for (const std::string& error : result.errors) errors.push(error);
    bool ok = result.ok();
    if (ok) app.importData(call.account.id, std::move(result.data));
    return Json::object().set("ok", ok).set("errorCount", result.errorCount).set("errors", errors);
}

Json getArchives(App& app, Call&) {
    auto lock = app.worker.read();
    Json list = Json::list();
    for (std::size_t i = app.archive.list().size(); i-- > 0;) {
        const ArchiveRecord& entry = app.archive.list()[i];
        list.push(Json::object().set("id", i).set("name", entry.name).set("createdAt", entry.createdAt)
                      .set("originalSize", entry.originalSize).set("compressedSize", entry.compressedSize));
    }
    return list;
}

Json addArchive(App& app, Call& call) {
    app.archiveSemester(call.account.id, call.body.text("name"));
    return done();
}

Json restoreArchive(App& app, Call& call) {
    app.restoreSemester(call.account.id, id(call, "id"));
    return done();
}

Json getSettings(App& app, Call&) {
    auto lock = app.worker.read();
    Json list = Json::list();
    for (const Setting& setting : SETTINGS)
        list.push(Json::object().set("key", setting.key).set("label", setting.label).set("value", app.config.*setting.field)
                      .set("min", setting.min).set("max", setting.max).set("changesTimetable", setting.changesTimetable));
    Json result = Json::object();
    result.set("settings", list).set("registrationOpen", app.config.registrationOpen).set("lockMode", app.config.lockMode);
    result.set("firstExamStart", app.config.firstExamStart);
    return result;
}

Json changeSettings(App& app, Call& call) {
    bool generateAgain = false;
    app.changeSettings(call.account.id, [&](ConfigRecord& config) {
        ConfigRecord before = config;
        for (std::size_t i = 0; i < call.body.size(); ++i)
            setValue(config, call.body.nameOf(i), call.body.number(call.body.nameOf(i)));
        generateAgain = needsNewTimetable(before, config);
    });
    return Json::object().set("generateAgain", generateAgain);
}

Json getAccounts(App& app, Call&) {
    DynamicArray<Account> accounts = app.auth.accounts();
    auto lock = app.worker.read();
    DynamicArray<bool> hasAccount(app.data.invigilators.size(), false);
    Json list = Json::list(), teachers = Json::list();
    for (const Account& account : accounts) {
        list.push(accountJson(app, account));
        if (account.role == Role::Teacher && account.personId < hasAccount.size()) hasAccount[account.personId] = true;
    }
    for (const InvigilatorRecord& teacher : app.data.invigilators)
        if (!hasAccount[teacher.id])
            teachers.push(Json::object().set("id", teacher.id).set("name", teacher.name).set("department", teacher.department));
    return Json::object().set("accounts", list).set("teachersWithout", teachers);
}

Json addTeacher(App& app, Call& call) {
    return Json::object().set("username", app.auth.createTeacher(id(call, "teacherId"), call.body.text("password")));
}

Json setAccountStatus(App& app, Call& call) {
    app.auth.setStatus(id(call, "id"), call.body.flag("active") ? UserStatus::Active : UserStatus::Disabled);
    return done();
}

Json resetPassword(App& app, Call& call) {
    app.auth.resetPassword(id(call, "id"), call.body.text("password"));
    return done();
}

Json findStudents(App& app, Call& call) {
    auto lock = app.worker.read();
    Json list = Json::list();
    for (std::uint32_t id : app.index->searchStudents(call.request.parameter("q"), 20))
        list.push(Json::object().set("rollNo", app.data.students[id].rollNo).set("name", app.data.students[id].name));
    return list;
}

Json getOneStudent(App& app, Call& call) {
    auto lock = app.worker.read();
    std::uint32_t student = app.index->findStudent(call.request.parameter("rollNo"));
    if (student == NO_ID) throw RequestError(404, "There is no student with this roll number.");
    return studentJson(app, student);
}

const Route ROUTES[] = {
    {"GET", "/api/info", Access::Public, getInfo},
    {"POST", "/api/signup", Access::Public, signUp},
    {"POST", "/api/login", Access::Public, nullptr},  // Routes::login, because it counts wrong passwords
    {"POST", "/api/logout", Access::Public, logout},
    {"GET", "/api/me", Access::Anyone, getMe},
    {"POST", "/api/password", Access::Anyone, changePassword},
    {"GET", "/api/poll", Access::Anyone, getPoll},
    {"GET", "/api/courses", Access::Anyone, searchCourses},

    {"GET", "/api/student", Access::Student, getStudent},
    {"GET", "/api/teacher", Access::Teacher, getTeacher},
    {"POST", "/api/teacher/requests", Access::Teacher, submitRequest},

    {"GET", "/api/admin/overview", Access::Admin, getOverview},
    {"GET", "/api/admin/timetable", Access::Admin, getTimetable},
    {"GET", "/api/admin/menu", Access::Admin, getMenu},
    {"POST", "/api/admin/generate", Access::Admin, generate},
    {"POST", "/api/admin/preview", Access::Admin, previewMove},
    {"POST", "/api/admin/move", Access::Admin, moveExam},
    {"POST", "/api/admin/undo", Access::Admin, undo},
    {"POST", "/api/admin/publish", Access::Admin, publish},
    {"GET", "/api/admin/requests", Access::Admin, getRequests},
    {"POST", "/api/admin/approve", Access::Admin, approve},
    {"POST", "/api/admin/reject", Access::Admin, reject},
    {"GET", "/api/admin/history", Access::Admin, getHistory},
    {"GET", "/api/admin/version", Access::Admin, getVersion},
    {"POST", "/api/admin/restore-version", Access::Admin, restoreVersion},
    {"POST", "/api/admin/import", Access::Admin, importFiles},
    {"GET", "/api/admin/archives", Access::Admin, getArchives},
    {"POST", "/api/admin/archives", Access::Admin, addArchive},
    {"POST", "/api/admin/restore-archive", Access::Admin, restoreArchive},
    {"GET", "/api/admin/settings", Access::Admin, getSettings},
    {"POST", "/api/admin/settings", Access::Admin, changeSettings},
    {"GET", "/api/admin/accounts", Access::Admin, getAccounts},
    {"POST", "/api/admin/teachers", Access::Admin, addTeacher},
    {"POST", "/api/admin/account-status", Access::Admin, setAccountStatus},
    {"POST", "/api/admin/reset-password", Access::Admin, resetPassword},
    {"GET", "/api/admin/students", Access::Admin, findStudents},
    {"GET", "/api/admin/student", Access::Admin, getOneStudent},
};

// Login and logout must work in lock mode, and the admin must be able to switch it off again.
bool worksInLockMode(const std::string& path) {
    return path == "/api/login" || path == "/api/logout" || path == "/api/admin/settings" || path == "/api/admin/preview";
}

const char* typeOf(const std::string& extension) {
    if (extension == ".html") return "text/html; charset=utf-8";
    if (extension == ".js") return "text/javascript; charset=utf-8";
    if (extension == ".css") return "text/css; charset=utf-8";
    if (extension == ".svg") return "image/svg+xml";
    if (extension == ".png") return "image/png";
    if (extension == ".woff2") return "font/woff2";
    return "application/octet-stream";
}

}  // namespace

Routes::Routes(App& app, const std::filesystem::path& website) : app_(app), website_(website) {}

HttpResponse Routes::handle(const HttpRequest& request) {
    HttpResponse response;
    if (request.path.compare(0, 5, "/api/") != 0) return websiteFile(request.path);
    Call call{request, Json(), request.cookie(COOKIE), Account(), ""};
    try {
        response.body = answer(call).toText();
        response.cookie = call.cookie;
    } catch (const RequestError& error) {
        response.status = error.status;
        response.body = Json::object().set("error", error.what()).toText();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s %s failed: %s\n", request.method.c_str(), request.path.c_str(), error.what());
        response.status = 500;  // the details stay in the server window
        response.body = Json::object().set("error", "Something went wrong on the server.").toText();
    }
    return response;
}

Json Routes::answer(Call& call) {
    const HttpRequest& request = call.request;
    const Route* found = nullptr;
    bool pathExists = false;
    for (const Route& route : ROUTES) {
        if (request.path != route.path) continue;
        pathExists = true;
        if (request.method == route.method) found = &route;
    }
    if (!found) throw RequestError(pathExists ? 405 : 404, "This address does not exist.");

    bool isPost = request.method == "POST";
    // Another website cannot add this header without our permission, so it cannot send changes in the
    // name of a user who is logged in here.
    if (isPost && request.header("x-examplan").empty()) throw RequestError(403, "This request did not come from ExamPlan.");

    switch (found->access) {
        case Access::Public: break;
        case Access::Anyone: call.account = app_.auth.whoIs(call.token); break;
        case Access::Student: call.account = app_.auth.require(call.token, Role::Student); break;
        case Access::Teacher: call.account = app_.auth.require(call.token, Role::Teacher); break;
        case Access::Admin: call.account = app_.auth.require(call.token, Role::Admin); break;
    }
    if (isPost && !worksInLockMode(request.path)) {
        auto lock = app_.worker.read();
        if (app_.config.lockMode) throw RequestError(403, "ExamPlan is locked at the moment. Nothing can be changed.");
    }
    if (isPost && request.path != "/api/admin/import") call.body = Json::parse(request.body.empty() ? "{}" : request.body);
    return found->run ? found->run(app_, call) : login(call);
}

Json Routes::login(Call& call) {
    std::string username = call.body.text("username"), password = call.body.text("password");
    const std::string& address = call.request.address;
    std::int64_t now = App::now();
    {
        std::lock_guard<std::mutex> lock(attemptsLock_);
        const Attempts* attempts = attempts_.find(address);
        if (attempts && now - attempts->since < 60 && attempts->wrong >= MAX_WRONG_LOGINS)
            throw RequestError(429, "Too many wrong passwords. Please wait a minute.");
    }
    try {
        call.token = app_.auth.login(username, password);
    } catch (const RequestError& error) {
        if (error.status == 401) {
            std::lock_guard<std::mutex> lock(attemptsLock_);
            if (attempts_.size() > 1000) attempts_.clear();
            Attempts attempts;
            if (const Attempts* old = attempts_.find(address)) attempts = *old;
            if (now - attempts.since >= 60) attempts = Attempts{0, now};
            ++attempts.wrong;
            attempts_.set(address, attempts);
        }
        throw;
    }
    // HttpOnly: scripts cannot read the token. SameSite: other websites cannot send it.
    call.cookie = std::string(COOKIE) + "=" + call.token + "; HttpOnly; SameSite=Strict; Path=/; Max-Age=28800";
    call.account = app_.auth.whoIs(call.token);
    return getMe(app_, call);
}

HttpResponse Routes::websiteFile(const std::string& path) const {
    // Only simple names are allowed, so "/../users.bin" can never leave the website folder.
    bool safe = path.find("..") == std::string::npos;
    for (char c : path)
        safe = safe && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/' || c == '.' ||
                        c == '-' || c == '_');
    HttpResponse response;
    std::filesystem::path file = website_ / (safe ? path.substr(1) : "");
    std::error_code error;
    // Addresses such as /admin/requests are pages inside the React app, which starts from index.html.
    if (!safe || !std::filesystem::is_regular_file(file, error)) file = website_ / "index.html";
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        response.status = 404;
        response.type = "text/plain; charset=utf-8";
        response.body = "The website is not built yet. Run \"npm run build\" in the frontend folder.";
        return response;
    }
    response.body.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    response.type = typeOf(file.extension().string());
    response.keepInCache = path.compare(0, 8, "/assets/") == 0 && file.filename() != "index.html";
    return response;
}
