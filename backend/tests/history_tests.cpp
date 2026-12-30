// Tests for Stack, DoublyList, BST, BloomFilter, Huffman, Index, History, Requests, Archive and moving one exam.
//
// Build from the project folder:
//   g++ -std=c++17 -O2 -Wall -Wextra -static backend/tests/history_tests.cpp backend/services/History.cpp backend/services/Requests.cpp backend/services/Index.cpp backend/services/Scheduler.cpp backend/services/Rooms.cpp backend/services/Invigilators.cpp backend/services/Import.cpp backend/storage/Archive.cpp -o history_tests.exe
// Give it the sample data folder to also move exams in the full-size timetable:
//   ./history_tests.exe sample_data
#include <chrono>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>

#include "../algo/Huffman.h"
#include "../ds/BST.h"
#include "../ds/BloomFilter.h"
#include "../ds/DoublyList.h"
#include "../ds/Stack.h"
#include "../models/RequestError.h"
#include "../services/History.h"
#include "../services/Import.h"
#include "../services/Index.h"
#include "../services/Requests.h"
#include "../services/Scheduler.h"
#include "../storage/Archive.h"

namespace fs = std::filesystem;
static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("  %s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

template <typename Action>
static std::string errorFrom(Action action) {
    try {
        action();
    } catch (const std::exception& error) {
        return error.what();
    }
    return "";
}

static void testStructures() {
    std::printf("Stack, DoublyList, BST and BloomFilter\n");
    Stack<int> stack;
    for (int i = 1; i <= 5; ++i) stack.push(i);
    stack.keepNewest(3);
    bool order = stack.size() == 3 && stack.pop() == 5 && stack.pop() == 4 && stack.pop() == 3 && stack.empty();
    check(order, "the stack gives back the newest first and drops the oldest");
    check(!errorFrom([&] { stack.pop(); }).empty(), "pop from an empty stack is reported");

    DoublyList<int> list;
    for (int i = 1; i <= 4; ++i) list.pushBack(i);
    list.popFront();
    const auto* node = list.last();
    bool walk = node->value == 4 && node->previous->value == 3 && node->previous->previous->value == 2 &&
                node->previous->previous->previous == nullptr && node->previous->next == node && list.first()->value == 2;
    while (list.popFront()) {}
    list.pushBack(9);
    check(walk && list.size() == 1 && list.first() == list.last(), "the list can be walked back and forward, and emptied");

    BST<std::string, int> tree;
    for (const char* key : {"M", "C", "X", "A", "D", "Z", "CA"}) tree.insert(key, key[0]);
    std::string visited;
    tree.visitFrom("C", [&](const std::string& key, int) {
        visited += key + " ";
        return key != "M";
    });
    check(visited == "C CA D M " && tree.find("D") && !tree.find("B") && !tree.insert("D", 1) && *tree.find("D") == 1,
          "the search tree finds keys and visits them in order from any start");

    BloomFilter filter(3000);
    for (int i = 0; i < 3000; ++i) filter.add("CS-" + std::to_string(i));
    int missed = 0, wrong = 0;
    for (int i = 0; i < 3000; ++i) missed += !filter.mayContain("CS-" + std::to_string(i));
    for (int i = 0; i < 30000; ++i) wrong += filter.mayContain("EE-" + std::to_string(i));
    check(missed == 0 && wrong < 600, "the Bloom filter never misses an item and is wrong for less than 2%");
}

static void testHuffman() {
    std::printf("Huffman\n");
    std::mt19937 random(7);
    bool same = true;
    for (const std::string& text : {std::string(), std::string("a"), std::string(1000, 'x'), std::string("abracadabra")})
        same = same && huffman::decompress(huffman::compress(text)) == text;
    for (int round = 0; round < 300; ++round) {
        std::string text;
        int kinds = 1 + static_cast<int>(random() % 256), length = static_cast<int>(random() % 3000);
        for (int i = 0; i < length; ++i) text += static_cast<char>(random() % kinds);
        same = same && huffman::decompress(huffman::compress(text)) == text;
    }
    check(same, "300 random texts come back the same, also empty ones and ones with a single letter");

    std::string packed = huffman::compress(std::string(5000, 'a') + std::string(500, 'b') + "cdefg");
    check(packed.size() < 5505 / 4 + 1028, "common letters get short codes");
    int crashed = 0;
    for (int round = 0; round < 2000; ++round) {
        std::string damaged = packed;
        damaged[random() % damaged.size()] = static_cast<char>(random());
        if (round % 2) damaged.resize(random() % damaged.size());
        try {
            huffman::decompress(damaged);
        } catch (const std::runtime_error&) {
        } catch (...) {
            ++crashed;
        }
    }
    check(crashed == 0, "damaged data is reported and does not crash");
}

static ImportFiles smallFiles() {
    ImportFiles files;
    files.rooms = "name,building,capacity\nR1,Main,40\nR2,Main,40\nR3,Main,100\n";
    files.invigilators = "name,department\nAli Khan,CS\nSara Malik,CS\nOmar Aziz,EE\nHina Shah,EE\n";
    files.students = "roll_no,name,programme\nS1,One,BSCS\nS2,Two,BSCS\nS3,Three,BSEE\nS4,Four,BSEE\n";
    files.courses =
        "code,name,department,programme,teacher,duration_minutes\n"
        "CS-101,Programming,CS,BSCS,Ali Khan,180\nCS-201,Data Structures,CS,BSCS,Sara Malik,180\n"
        "EE-101,Circuits,EE,BSEE,Omar Aziz,120\nEE-900,Too Long,EE,BSEE,Omar Aziz,300\n";
    files.enrolments = "roll_no,course_code\nS4,EE-101\nS1,CS-201\nS1,CS-101\nS2,CS-101\nS2,CS-201\nS3,EE-101\nS3,CS-101\nS4,EE-900\n";
    return files;
}

static Dataset smallData() {
    Dataset data = importCsv(smallFiles()).data;
    sortEnrolments(data.enrolments);
    return data;
}

static void testIndex(const fs::path& folder) {
    std::printf("Index\n");
    Dataset data = smallData();
    Index index(data, folder);
    check(index.findCourse("cs-201") == 1 && index.findCourse("XX-1") == NO_ID && index.findStudent("s3") == 2 &&
              index.findStudent("S9") == NO_ID,
          "courses and students are found by code and roll number, in small letters too");
    DynamicArray<std::uint32_t> found = index.searchCourses("cs", 10);
    check(found.size() == 2 && found[0] == 0 && found[1] == 1 && index.searchCourses("", 3).size() == 3, "search by the first letters");
    DynamicArray<std::uint32_t> courses = index.coursesOf(0);
    check(courses.size() == 2 && courses[0] == 0 && courses[1] == 1 && index.coursesOf(3).size() == 2, "the courses of a student");

    std::string menu;
    index.tree().preOrder([&](const TreeItem& item, int depth) { menu += std::string(depth, '-') + item.name + " "; });
    check(menu == "University -CS --BSCS ---CS-101 ---CS-201 -EE --BSEE ---EE-101 ---EE-900 ", "the menu goes through the tree in pre-order");

    IndexRecord place = BinaryFile<IndexRecord>(folder / "index.bin").read(2);
    check(place.studentId == 2 && place.count == 2 && place.offset == sizeof(FileHeader) + 4 * sizeof(EnrolmentRecord),
          "index.bin holds the byte where the enrolments of a student start");
    place.count = 1;
    BinaryFile<IndexRecord>(folder / "index.bin").update(2, place);
    check(Index(data, folder).coursesOf(2).size() == 2, "a wrong index.bin is noticed and made again");
}

static bool equal(const DynamicArray<ExamRecord>& a, const DynamicArray<ExamRecord>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::memcmp(&a[i], &b[i], sizeof(ExamRecord)) != 0) return false;
    return true;
}

static ExamChange changeOf(std::uint32_t course, int from, int to) {
    ExamChange change;
    change.before.courseId = change.after.courseId = course;
    change.before.day = static_cast<std::uint8_t>(from);
    change.after.day = static_cast<std::uint8_t>(to);
    change.after.slot = 1;
    return change;
}

static void testHistory(const fs::path& folder) {
    std::printf("History\n");
    ConfigRecord config;
    config.undoDepth = 3;
    {
        History history(folder, config);
        history.recordImport(0, 100, 5);
        for (int day = 0; day < 5; ++day) {
            DynamicArray<ExamChange> changes(1, changeOf(1, day == 0 ? NOT_PLACED : day - 1, day));
            changes.push(changeOf(2, day == 0 ? NOT_PLACED : day - 1, day));
            history.record(ChangeKind::Move, 7, 200 + day, changes);
            if (day == 1 || day == 3) history.record(ChangeKind::Publish, 7, 300);
        }
        DynamicArray<ExamChange> back(1, changeOf(1, 4, 3));
        history.record(ChangeKind::Undo, 7, 400, back);
    }
    History history(folder, config);
    check(history.exams().size() == 5 && history.exams()[1].day == 3 && history.exams()[2].day == 4 && history.exams()[4].day == NOT_PLACED,
          "after a restart the log gives back the same timetable");
    check(history.undoSteps().size() == 2 && history.undoSteps().top().action.when == 203, "the undo stack keeps its depth and its order");
    const auto* newest = history.versions().last();
    check(history.versions().size() == 2 && newest->value.number == 2 && newest->value.exams[1].day == 3 &&
              newest->previous->value.exams[1].day == 1,
          "published versions are kept as they were");

    std::uint32_t count = BinaryFile<ChangeRecord>(folder / "history.log").count();
    ChangeRecord half;
    half.number = 99;
    half.part = 0;
    half.parts = 2;
    half.kind = ChangeKind::Move;
    half.before = history.exams()[1];
    half.after = changeOf(1, 0, 9).after;
    BinaryFile<ChangeRecord>(folder / "history.log").append(half);
    History again(folder, config);
    check(again.exams()[1].day == 3, "an action that was only half written is skipped");
    again.record(ChangeKind::Publish, 7, 500);
    check(BinaryFile<ChangeRecord>(folder / "history.log").count() == count + 2 && History(folder, config).versions().size() == 3,
          "the log only grows, and works after the broken part");
    again.recordImport(0, 600, 2);
    check(again.undoSteps().empty() && again.versions().size() == 0 && again.exams().size() == 2, "an import starts with an empty timetable");
}

static void testRequests(const fs::path& folder) {
    std::printf("Requests\n");
    Dataset data = smallData();
    ConfigRecord config;
    config.requestsPerTeacher = 2;
    Scheduler scheduler(data, config);
    scheduler.generate();
    Requests requests(folder, config);
    const ExamRecord exam = scheduler.exams()[0];
    int free = exam.day == 5 ? 6 : 5;
    auto submit = [&](std::uint32_t teacher, std::uint32_t course, int day, int slot, const std::string& reason, std::int64_t now) {
        return errorFrom([&] { requests.submit(teacher, course, day, slot, reason, data, scheduler, now); });
    };
    check(submit(1, 0, free, 0, "x", 1000) == "You can only ask to move your own exams.", "only the teacher of the course may ask");
    check(!submit(0, 0, exam.day, exam.slot, "x", 1000).empty() && !submit(0, 0, 12, 0, "x", 1000).empty() &&
              !submit(0, 0, free, 0, "", 1000).empty() && !submit(0, 0, free, 0, std::string(64, 'x'), 1000).empty() &&
              !submit(2, 3, 0, 0, "x", 1000).empty(),
          "wrong slots, reasons and unplaced exams are refused");
    check(submit(0, 0, free, 0, "Conference", 1000).empty(), "a good request is accepted");
    check(submit(0, 0, free, 0, "Again", 1000) == "You have already sent this request.", "the same request twice is refused");
    check(submit(0, 0, free, 1, "Other slot", 1000).empty() && !submit(0, 0, free, 2, "Third", 1000).empty(), "the limit per teacher is kept");
    check(submit(0, 0, free, 2, "Next day", 1000 + 24 * 3600).empty(), "after the time window the teacher can ask again");
    config.firstExamStart = 1000000;
    check(submit(0, 0, free, 0, "Late", scheduler.startOf(exam.day, exam.slot) - 47 * 3600).find("48 hours") != std::string::npos,
          "inside the freeze window requests are refused");
    config.firstExamStart = 0;

    submit(1, 1, 9, 0, "Trip", 1000);
    DynamicArray<std::uint32_t> queue = requests.queue(scheduler.exams());
    bool ordered = queue.size() == 4;
    auto time = [&](std::uint32_t id) {
        const ExamRecord& e = scheduler.exams()[requests.all()[id].courseId];
        return e.day * 256 + e.slot;
    };
    for (std::size_t i = 1; i < queue.size(); ++i) ordered = ordered && time(queue[i - 1]) <= time(queue[i]);
    check(ordered, "the earliest exam is first in the queue");
    requests.decide(0, RequestStatus::Rejected, "No room");
    Requests again(folder, config);
    check(again.all().size() == 4 && again.all()[0].status == RequestStatus::Rejected && std::string(again.all()[0].answer) == "No room" &&
              errorFrom([&] { again.waiting(0); }) == "This request has already been decided.",
          "decisions are saved and cannot be made twice");
}

static void testArchive(const fs::path& folder) {
    std::printf("Archive\n");
    Dataset data = smallData();
    ConfigRecord config;
    config.examDays = 9;
    Scheduler scheduler(data, config);
    scheduler.generate();
    {
        Archive archive(folder);
        archive.add("Fall 2026", Semester{data, config, scheduler.exams()}, 1000);
        archive.add("Empty", Semester(), 2000);
    }
    Archive archive(folder);
    Semester semester = archive.read(0);
    check(archive.list().size() == 2 && semester.config.examDays == 9 && semester.data.courses.size() == 4 &&
              std::string(semester.data.students[3].name) == "Four" && equal(semester.exams, scheduler.exams()) &&
              archive.read(1).data.courses.empty(),
          "archived semesters come back the same, also after a restart");
    std::fstream file(folder / "archive.huf", std::ios::in | std::ios::out | std::ios::binary);
    file.seekp(archive.list()[0].compressedSize - 20);
    file.write("damaged!", 8);
    file.close();
    check(!errorFrom([&] { archive.read(0); }).empty(), "a damaged archive is reported");
}

// Checks every hard rule from the exams alone. Returns the first problem, or "".
static std::string brokenRule(const Dataset& data, const ConfigRecord& config, const DynamicArray<ExamRecord>& exams) {
    int slots = config.examDays * config.slotsPerDay;
    DynamicArray<int> roomBusy(slots * data.rooms.size(), 0), teacherBusy(slots * data.invigilators.size(), 0);
    DynamicArray<int> inSlot(data.students.size() * slots, 0), onDay(data.students.size() * config.examDays, 0);
    DynamicArray<int> duties(data.invigilators.size(), 0);
    for (const ExamRecord& exam : exams) {
        if (exam.day == NOT_PLACED) continue;
        int slot = exam.day * config.slotsPerDay + exam.slot, seats = 0;
        for (int r = 0; r < exam.roomCount; ++r) {
            const RoomAssignment& room = exam.rooms[r];
            seats += room.seatsUsed;
            if (room.seatsUsed * 100 > data.rooms[room.roomId].capacity * config.roomUsagePercent) return "room over its capacity";
            if (++roomBusy[slot * data.rooms.size() + room.roomId] > 1) return "room used twice";
            if (room.invigilatorCount * config.studentsPerInvigilator < room.seatsUsed) return "too few invigilators";
            for (int k = 0; k < room.invigilatorCount; ++k) {
                if (++teacherBusy[slot * data.invigilators.size() + room.invigilatorIds[k]] > 1) return "teacher in two rooms";
                if (++duties[room.invigilatorIds[k]] > config.maxDuties) return "too many duties";
            }
        }
        if (seats != data.courses[exam.courseId].enrolledCount) return "students without a seat";
    }
    for (std::size_t i = 0; i < duties.size(); ++i)
        if (duties[i] != data.invigilators[i].dutyCount) return "wrong duty count";
    for (const EnrolmentRecord& e : data.enrolments) {
        const ExamRecord& exam = exams[e.courseId];
        if (exam.day == NOT_PLACED) continue;
        if (++inSlot[e.studentId * slots + exam.day * config.slotsPerDay + exam.slot] > 1) return "student clash";
        if (++onDay[e.studentId * config.examDays + exam.day] > config.maxExamsPerDay) return "daily limit";
    }
    return "";
}

static void testSmallMoves() {
    std::printf("Moving one exam\n");
    Dataset data = smallData();
    ConfigRecord config;
    config.repairDepth = 0;
    Scheduler scheduler(data, config);
    scheduler.generate();
    const ExamRecord first = scheduler.exams()[0], second = scheduler.exams()[1];
    MovePlan clash = scheduler.planMove(1, first.day, first.slot, 0);
    check(clash.problem == "This would clash 2 students with CS-101.", "a clash names the course and the number of students");
    MovePlan good = scheduler.planMove(1, 6, 2, 0);
    check(good.ok() && good.connected == 1 && good.changes.size() == 1 && good.changes[0].day == 6 && good.changes[0].slot == 2 &&
              scheduler.exams()[1].day == second.day,
          "a plan shows the change without making it");
    scheduler.apply(good.changes);
    check(scheduler.exams()[1].day == 6 && brokenRule(data, config, scheduler.exams()).empty(), "applying the plan moves the exam");
    config.repairDepth = 1;
    MovePlan swap = scheduler.planMove(1, scheduler.exams()[0].day, scheduler.exams()[0].slot, 0);
    check(swap.ok() && swap.changes.size() == 2, "with repair, the exam in the way moves to another slot");
    check(scheduler.planMove(3, 5, 0, 0).problem == "The exam is longer than a slot.", "an exam that is too long is refused");

    config.firstExamStart = 10000000;
    std::int64_t now = scheduler.startOf(2, 0) - 48 * 3600 + 1;
    check(scheduler.planMove(1, 2, 0, now).problem == "This slot starts in less than 48 hours." && scheduler.planMove(1, 2, 1, now).ok(),
          "no exam moves into the freeze window");
    MovePlan early = scheduler.planMove(0, 8, 0, scheduler.startOf(scheduler.exams()[0].day, scheduler.exams()[0].slot));
    check(early.problem.find("so it cannot change") != std::string::npos, "an exam inside the freeze window does not move");
}

static std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

static void testFullSize(const fs::path& source) {
    std::printf("Full size\n");
    ImportFiles files{readFile(source / "rooms.csv"), readFile(source / "invigilators.csv"), readFile(source / "students.csv"),
                      readFile(source / "courses.csv"), readFile(source / "enrolments.csv")};
    Dataset data = importCsv(files).data;
    ConfigRecord config;
    Scheduler scheduler(data, config);
    using Clock = std::chrono::steady_clock;
    auto start = Clock::now();
    scheduler.generate();
    double generateMs = std::chrono::duration<double, std::milli>(Clock::now() - start).count();

    std::mt19937 random(5);
    int moved = 0, refused = 0, withRepair = 0;
    std::string problem;
    double moveMs = 0;
    for (int i = 0; i < 1500 && problem.empty(); ++i) {
        std::uint32_t course = random() % data.courses.size();
        int day = random() % config.examDays, slot = random() % config.slotsPerDay;
        start = Clock::now();
        MovePlan plan = scheduler.planMove(course, day, slot, 0);
        moveMs += std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        if (!plan.ok()) {
            ++refused;
            continue;
        }
        DynamicArray<ExamRecord> before = scheduler.exams(), old;
        for (const ExamRecord& change : plan.changes) old.push(before[change.courseId]);
        scheduler.apply(plan.changes);
        problem = brokenRule(data, config, scheduler.exams());
        if (scheduler.exams()[course].day != day || scheduler.exams()[course].slot != slot) problem = "moved to the wrong slot";
        if (moved % 3 == 0) {  // undo
            scheduler.apply(old);
            if (!equal(before, scheduler.exams())) problem = "undo is not exact";
            scheduler.apply(plan.changes);
        }
        ++moved;
        if (plan.changes.size() > 1) ++withRepair;
    }
    std::printf("        %d moves (%d with repair), %d refused, %.2f ms each. Generate takes %.2f ms\n", moved, withRepair, refused,
                moveMs / (moved + refused), generateMs);
    if (!problem.empty()) std::printf("        %s\n", problem.c_str());
    check(problem.empty() && moved > 100 && refused > 0, "1500 random moves keep every rule");
    check(scheduler.report().clashes == 0, "there is still no clash");
}

int main(int argc, char** argv) {
    fs::path folder = fs::temp_directory_path() / "examplan_history_tests";
    fs::remove_all(folder);
    try {
        testStructures();
        testHuffman();
        testIndex(folder / "index");
        testHistory(folder / "history");
        testRequests(folder / "requests");
        testArchive(folder / "archive");
        testSmallMoves();
        if (argc > 1) testFullSize(argv[1]);
    } catch (const std::exception& error) {
        std::printf("  FAIL  stopped by an error: %s\n", error.what());
        ++failures;
    }
    fs::remove_all(folder);
    std::printf(failures == 0 ? "\nAll tests passed\n" : "\n%d checks FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
