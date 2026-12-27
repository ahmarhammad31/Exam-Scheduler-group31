// Tests for Scheduler.
//
// Build from the project folder (one line):
//   g++ -std=c++17 -O2 -Wall -Wextra -static backend/tests/scheduler_tests.cpp backend/services/Scheduler.cpp backend/services/Rooms.cpp backend/services/Invigilators.cpp backend/services/Import.cpp -o scheduler_tests.exe
// Give it the sample data folder to also build the full-size timetable:
//   ./scheduler_tests.exe sample_data
#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>

#include "../services/Import.h"
#include "../services/Scheduler.h"

namespace fs = std::filesystem;
static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("  %s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

static void addRoom(Dataset& data, int capacity) {
    RoomRecord room;
    room.id = static_cast<std::uint32_t>(data.rooms.size());
    room.capacity = static_cast<std::uint16_t>(capacity);
    data.rooms.push(room);
}

static void addTeachers(Dataset& data, int count) {
    for (int i = 0; i < count; ++i) {
        InvigilatorRecord teacher;
        teacher.id = static_cast<std::uint32_t>(data.invigilators.size());
        data.invigilators.push(teacher);
    }
}

static void addStudents(Dataset& data, int count) {
    for (int i = 0; i < count; ++i) {
        StudentRecord student;
        student.id = static_cast<std::uint32_t>(data.students.size());
        data.students.push(student);
    }
}

// A course taken by the students first, first + 1, ... last.
static void addCourse(Dataset& data, int first, int last, int minutes = 180) {
    CourseRecord course;
    course.id = static_cast<std::uint32_t>(data.courses.size());
    course.teacherId = 0;
    course.durationMinutes = static_cast<std::uint16_t>(minutes);
    course.enrolledCount = static_cast<std::uint16_t>(last - first + 1);
    data.courses.push(course);
    for (int student = first; student <= last; ++student)
        data.enrolments.push(EnrolmentRecord{static_cast<std::uint32_t>(student), course.id});
}

// Checks every hard rule from the finished timetable only, without using the scheduler's own code.
static bool obeysAllRules(const Dataset& data, const ConfigRecord& config, const DynamicArray<ExamRecord>& exams) {
    int days = config.examDays, perDay = config.slotsPerDay;
    DynamicArray<int> roomUse(data.rooms.size() * days * perDay, 0);
    DynamicArray<int> teacherUse(data.invigilators.size() * days * perDay, 0);
    DynamicArray<int> studentSlot(data.students.size() * days * perDay, 0);
    DynamicArray<int> studentDay(data.students.size() * days, 0);
    DynamicArray<int> duties(data.invigilators.size(), 0);

    for (const ExamRecord& exam : exams) {
        if (exam.day == NOT_PLACED) {
            if (exam.roomCount != 0) return false;
            continue;
        }
        const CourseRecord& course = data.courses[exam.courseId];
        if (exam.day >= days || exam.slot >= perDay || course.durationMinutes > config.slotHours * 60) return false;
        int time = exam.day * perDay + exam.slot, seated = 0;
        for (int r = 0; r < exam.roomCount; ++r) {
            const RoomAssignment& room = exam.rooms[r];
            if (roomUse[room.roomId * days * perDay + time]++ > 0) return false;
            if (room.seatsUsed * 100 > data.rooms[room.roomId].capacity * config.roomUsagePercent) return false;
            if (room.invigilatorCount * config.studentsPerInvigilator < room.seatsUsed) return false;
            for (int i = 0; i < room.invigilatorCount; ++i) {
                if (teacherUse[room.invigilatorIds[i] * days * perDay + time]++ > 0) return false;
                ++duties[room.invigilatorIds[i]];
            }
            seated += room.seatsUsed;
        }
        if (seated != course.enrolledCount) return false;
    }
    for (const EnrolmentRecord& e : data.enrolments) {
        const ExamRecord& exam = exams[e.courseId];
        if (exam.day == NOT_PLACED) continue;
        if (studentSlot[(e.studentId * days + exam.day) * perDay + exam.slot]++ > 0) return false;
        if (++studentDay[e.studentId * days + exam.day] > config.maxExamsPerDay) return false;
    }
    for (std::size_t i = 0; i < duties.size(); ++i)
        if (duties[i] != data.invigilators[i].dutyCount || duties[i] > config.maxDuties) return false;
    return true;
}

static bool sameExams(const DynamicArray<ExamRecord>& a, const DynamicArray<ExamRecord>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::memcmp(&a[i], &b[i], sizeof(ExamRecord)) != 0) return false;
    return true;
}

// Builds a timetable where one exam must stay out, and checks the reason for it.
static bool reasonIs(Dataset& data, const ConfigRecord& config, const char* expected) {
    Scheduler scheduler(data, config);
    scheduler.generate();
    TimetableReport report = scheduler.report();
    if (!obeysAllRules(data, config, scheduler.exams())) return false;
    if (report.unplaced.size() == 1 && report.unplaced[0].reason == expected) return true;
    std::printf("        got: %d unplaced, %s\n", static_cast<int>(report.unplaced.size()),
                report.unplaced.empty() ? "" : report.unplaced[0].reason.c_str());
    return false;
}

static Dataset smallData() {
    Dataset data;
    addRoom(data, 100);
    addRoom(data, 100);
    addTeachers(data, 10);
    addStudents(data, 60);
    return data;
}

static void testRules() {
    std::printf("Rules\n");
    ConfigRecord config;
    {
        Dataset data = smallData();
        addCourse(data, 0, 29);
        addCourse(data, 20, 49);
        addCourse(data, 50, 59);
        Scheduler scheduler(data, config);
        check(scheduler.graph().weight(0, 1) == 10 && scheduler.graph().weight(0, 2) == 0,
              "the graph counts shared students");
        scheduler.generate();
        TimetableReport report = scheduler.report();
        check(report.placed == 3 && report.slotsUsed == 2 && report.clashes == 0 && report.unplaced.empty(),
              "only the clashing courses get different slots");
        check(obeysAllRules(data, config, scheduler.exams()), "all rules are kept");
        scheduler.generate();
        check(scheduler.report().duties == report.duties && obeysAllRules(data, config, scheduler.exams()),
              "generating twice does not count duties twice");
    }
    config.examDays = 1;
    {
        Dataset data = smallData();
        for (int i = 0; i < 3; ++i) addCourse(data, 0, 9);
        check(reasonIs(data, config, "2 slots have a clash, 1 slot has students at the daily limit"),
              "a third exam on one day is refused");
    }
    config.slotsPerDay = 1;
    {
        Dataset data = smallData();
        addCourse(data, 0, 9);
        addCourse(data, 10, 19, 240);
        check(reasonIs(data, config, "the exam is longer than a slot"), "a 4 hour exam does not fit in a 3 hour slot");
    }
    {
        Dataset data = smallData();
        for (int i = 0; i < 3; ++i) addCourse(data, i * 10, i * 10 + 9);
        check(reasonIs(data, config, "1 slot has too few free rooms"), "three exams do not fit in two rooms");
    }
    {
        Dataset data = smallData();
        while (data.invigilators.size() > 1) data.invigilators.pop();
        addCourse(data, 0, 9);
        addCourse(data, 10, 19);
        check(reasonIs(data, config, "1 slot has too few invigilators"), "one teacher cannot watch two rooms");
        config.examDays = 2;
        config.maxDuties = 1;
        check(reasonIs(data, config, "2 slots have too few invigilators"), "the maximum number of duties is kept");
    }
    {
        Dataset empty;
        Scheduler scheduler(empty, config);
        scheduler.generate();
        check(scheduler.report().placed == 0, "no data gives an empty timetable");
    }
}

static void testRandom() {
    std::printf("Random data\n");
    std::mt19937 random(12);
    auto pick = [&](int low, int high) { return low + static_cast<int>(random() % (high - low + 1)); };
    bool valid = true, explained = true, clean = true;
    int exams = 0, unplaced = 0;
    for (int round = 0; round < 1500; ++round) {
        ConfigRecord config;
        config.examDays = static_cast<std::uint16_t>(pick(1, 5));
        config.slotsPerDay = static_cast<std::uint16_t>(pick(1, 4));
        config.maxExamsPerDay = static_cast<std::uint16_t>(pick(1, 3));
        config.maxDuties = static_cast<std::uint16_t>(pick(1, 6));
        config.repairDepth = static_cast<std::uint16_t>(pick(0, 3));
        Dataset data;
        for (int i = pick(1, 6); i > 0; --i) addRoom(data, pick(10, 200));
        addTeachers(data, pick(1, 25));
        addStudents(data, 200);
        for (int i = pick(1, 30); i > 0; --i) {
            int first = pick(0, 199), last = first + pick(0, 80);
            addCourse(data, first, last < 200 ? last : 199, pick(0, 20) == 0 ? 240 : 120);
        }
        Scheduler scheduler(data, config);
        scheduler.generate();
        valid = obeysAllRules(data, config, scheduler.exams()) && valid;
        TimetableReport report = scheduler.report();
        if (report.clashes != 0) clean = false;
        for (const UnplacedExam& exam : report.unplaced)
            if (exam.reason.find("generate again") != std::string::npos) explained = false;
        exams += static_cast<int>(data.courses.size());
        unplaced += static_cast<int>(report.unplaced.size());
    }
    std::printf("        1500 timetables, %d of %d exams did not fit\n", unplaced, exams);
    check(valid, "every timetable keeps all rules");
    check(clean, "the report finds no clashes");
    check(explained, "an exam is only left out if no slot is free for it");
}

static void testFiles(const fs::path& folder) {
    std::printf("Files\n");
    ConfigRecord config;
    Dataset data = smallData();
    for (int i = 0; i < 6; ++i) addCourse(data, i * 5, i * 5 + 19);
    saveDataset(data, folder);
    {
        Scheduler scheduler(data, config);
        check(!scheduler.load(folder) && scheduler.report().placed == 0, "there is no timetable before the first save");
    }
    Scheduler scheduler(data, config);
    scheduler.generate();
    scheduler.save(folder);

    Dataset again = loadDataset(folder);
    Scheduler restarted(again, config);
    check(restarted.load(folder) && sameExams(restarted.exams(), scheduler.exams()) &&
              obeysAllRules(again, config, restarted.exams()),
          "the timetable survives a restart");

    BinaryFile<InvigilatorRecord>(folder / "invigilators.bin").update(0, InvigilatorRecord{0, {}, {}, 99, 0});
    Dataset damaged = loadDataset(folder);
    Scheduler repaired(damaged, config);
    check(repaired.load(folder) && obeysAllRules(damaged, config, repaired.exams()),
          "wrong duty counts in the file are corrected");

    Dataset other = smallData();
    for (int i = 0; i < 6; ++i) addCourse(other, i * 5, i * 5 + 9);
    Scheduler imported(other, config);
    check(!imported.load(folder) && imported.report().placed == 0, "a timetable of other data is refused");
}

static std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path.string());
    return std::string(std::istreambuf_iterator<char>(in), {});
}

static void testFullSize(const fs::path& csvFolder, const fs::path& folder) {
    std::printf("Full size\n");
    ImportFiles files;
    files.rooms = readFile(csvFolder / "rooms.csv");
    files.invigilators = readFile(csvFolder / "invigilators.csv");
    files.students = readFile(csvFolder / "students.csv");
    files.courses = readFile(csvFolder / "courses.csv");
    files.enrolments = readFile(csvFolder / "enrolments.csv");
    ImportResult imported = importCsv(files);
    if (!imported.ok()) throw std::runtime_error(imported.errors[0]);
    Dataset& data = imported.data;

    ConfigRecord config;
    auto start = std::chrono::steady_clock::now();
    Scheduler scheduler(data, config);
    scheduler.generate();
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    TimetableReport report = scheduler.report();
    std::printf("        %d exams in %d of %d slots, %d clashes, %d duties, %d to %d per teacher, %.0f ms\n",
                report.placed, report.slotsUsed, config.examDays * config.slotsPerDay, report.clashes, report.duties,
                report.fewestDuties, report.mostDuties, ms);
    for (const UnplacedExam& exam : report.unplaced)
        std::printf("        %s: %s\n", data.courses[exam.courseId].code, exam.reason.c_str());
    for (const ExamRecord& exam : scheduler.exams())
        if (exam.day == 0 && exam.slot == 0) {
            std::printf("        day 1, slot 1: %-8s %3d students in", data.courses[exam.courseId].code,
                        data.courses[exam.courseId].enrolledCount);
            for (int r = 0; r < exam.roomCount; ++r)
                std::printf(" %s (%d)", data.rooms[exam.rooms[r].roomId].name, exam.rooms[r].seatsUsed);
            std::printf("\n");
        }
    check(report.unplaced.empty() && obeysAllRules(data, config, scheduler.exams()), "every exam is placed, all rules kept");
    check(ms < 2000, "it takes less than two seconds");
    saveDataset(data, folder);
    scheduler.save(folder);
    Dataset again = loadDataset(folder);
    Scheduler restarted(again, config);
    check(restarted.load(folder) && sameExams(restarted.exams(), scheduler.exams()), "it is the same after a restart");
}

int main(int argc, char** argv) {
    fs::path folder = fs::temp_directory_path() / "examplan_scheduler_tests";
    try {
        fs::remove_all(folder);
        testRules();
        testRandom();
        testFiles(folder / "small");
        if (argc > 1) testFullSize(argv[1], folder / "full");
    } catch (const std::exception& error) {
        std::printf("  FAIL  stopped by an error: %s\n", error.what());
        ++failures;
    }
    fs::remove_all(folder);
    std::printf(failures == 0 ? "\nAll tests passed\n" : "\n%d checks FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
