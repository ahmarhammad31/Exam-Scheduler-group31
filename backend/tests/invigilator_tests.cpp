// Tests for Invigilators.
//
// Build from the project folder:
//   g++ -std=c++17 -O2 -Wall -Wextra -static backend/tests/invigilator_tests.cpp backend/services/Invigilators.cpp -o invigilator_tests.exe
#include <cstdio>
#include <random>

#include "../services/Invigilators.h"

static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("  %s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

static DynamicArray<InvigilatorRecord> makeTeachers(int count) {
    DynamicArray<InvigilatorRecord> teachers;
    for (int i = 0; i < count; ++i) {
        InvigilatorRecord teacher;
        teacher.id = static_cast<std::uint32_t>(i);
        teachers.push(teacher);
    }
    return teachers;
}

static void addRoom(ExamRecord& exam, int students) {
    exam.rooms[exam.roomCount++].seatsUsed = static_cast<std::uint16_t>(students);
}

static int totalDuties(const DynamicArray<InvigilatorRecord>& teachers) {
    int total = 0;
    for (const InvigilatorRecord& teacher : teachers) total += teacher.dutyCount;
    return total;
}

static void testNeeded() {
    std::printf("invigilatorsNeeded\n");
    ConfigRecord config;
    check(invigilatorsNeeded(1, config) == 1 && invigilatorsNeeded(35, config) == 1, "up to 35 students need 1");
    check(invigilatorsNeeded(36, config) == 2 && invigilatorsNeeded(70, config) == 2, "36 to 70 students need 2");
}

static void testAssign() {
    std::printf("FreeInvigilators\n");
    ConfigRecord config;  // at most 6 duties each
    DynamicArray<ExamRecord> none;
    {
        auto teachers = makeTeachers(4);
        teachers[0].dutyCount = 3;
        teachers[1].dutyCount = 1;
        teachers[2].dutyCount = 2;
        teachers[3].dutyCount = 6;
        ExamRecord exam;
        addRoom(exam, 50);
        FreeInvigilators free(teachers, none, config);
        check(free.assign(exam) && exam.rooms[0].invigilatorCount == 2 && exam.rooms[0].invigilatorIds[0] == 1 &&
                  exam.rooms[0].invigilatorIds[1] == 2,
              "the teachers with the fewest duties are chosen");
        check(teachers[1].dutyCount == 2 && teachers[2].dutyCount == 3, "their duty counts go up by one");

        ExamRecord big;
        addRoom(big, 30);
        addRoom(big, 30);
        check(!free.assign(big) && big.rooms[0].invigilatorCount == 0 && totalDuties(teachers) == 14,
              "a refused exam changes nothing");
        ExamRecord small;
        addRoom(small, 30);
        check(free.assign(small) && small.rooms[0].invigilatorIds[0] == 0, "the last free teacher can still be used");
        ExamRecord extra;
        addRoom(extra, 1);
        check(!free.assign(extra), "a teacher with 6 duties is never chosen");
    }
    {
        auto teachers = makeTeachers(3);
        DynamicArray<ExamRecord> slot(1, ExamRecord());
        addRoom(slot[0], 60);
        FreeInvigilators(teachers, none, config).assign(slot[0]);  // takes teachers 0 and 1
        teachers[2].dutyCount = 5;
        ExamRecord moved;
        addRoom(moved, 20);
        check(FreeInvigilators(teachers, slot, config).assign(moved) && moved.rooms[0].invigilatorIds[0] == 2,
              "teachers on duty in the same slot are skipped");
        releaseInvigilators(moved, teachers);
        check(moved.rooms[0].invigilatorCount == 0 && teachers[2].dutyCount == 5, "release takes the duty back");
    }
    {
        auto teachers = makeTeachers(20);
        config.studentsPerInvigilator = 10;
        ExamRecord exam;
        addRoom(exam, 61);
        check(!FreeInvigilators(teachers, none, config).assign(exam), "a room that needs more than 6 is refused");
    }
}

static void testWholeTimetable() {
    std::printf("Whole timetable\n");
    // 100 teachers with 6 duties each cover exactly 600 duties, if no slot needs more than 100.
    ConfigRecord config;
    std::mt19937 random(9);
    bool complete = true, single = true, enough = true, fair = true, counted = true;
    for (int round = 0; round < 200; ++round) {
        auto teachers = makeTeachers(100);
        int left = 600;
        while (left > 0) {
            DynamicArray<ExamRecord> slot;
            DynamicArray<int> duties(teachers.size(), 0);
            int slotLeft = 1 + static_cast<int>(random() % 100);
            if (slotLeft > left) slotLeft = left;
            left -= slotLeft;
            FreeInvigilators free(teachers, slot, config);
            while (slotLeft > 0) {
                ExamRecord exam;
                while (slotLeft > 0 && exam.roomCount < 3) {
                    int needed = 1 + static_cast<int>(random() % MAX_INVIGILATORS_PER_ROOM);
                    if (needed > slotLeft) needed = slotLeft;
                    addRoom(exam, needed * 35 - static_cast<int>(random() % 35));
                    slotLeft -= needed;
                }
                complete = free.assign(exam) && complete;
                slot.push(exam);
            }
            for (const ExamRecord& exam : slot)
                for (int r = 0; r < exam.roomCount; ++r) {
                    const RoomAssignment& room = exam.rooms[r];
                    if (room.invigilatorCount * 35 < room.seatsUsed) enough = false;
                    for (int i = 0; i < room.invigilatorCount; ++i)
                        if (++duties[room.invigilatorIds[i]] > 1) single = false;
                }
            int fewest = 1000, most = 0;
            for (const InvigilatorRecord& teacher : teachers) {
                if (teacher.dutyCount < fewest) fewest = teacher.dutyCount;
                if (teacher.dutyCount > most) most = teacher.dutyCount;
            }
            if (most - fewest > 1) fair = false;
            if (totalDuties(teachers) != 600 - left) counted = false;
        }
    }
    check(complete, "200 random timetables with 600 duties are filled completely");
    check(single, "no teacher is in two rooms at the same time");
    check(enough, "every room has enough invigilators");
    check(fair, "duty counts never differ by more than one");
    check(counted, "the duty counts add up");
}

int main() {
    testNeeded();
    testAssign();
    testWholeTimetable();
    std::printf(failures == 0 ? "\nAll tests passed\n" : "\n%d checks FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
