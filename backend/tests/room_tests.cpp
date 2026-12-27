// Tests for Rooms.
//
// Build from the project folder:
//   g++ -std=c++17 -O2 -Wall -Wextra -static backend/tests/room_tests.cpp backend/services/Rooms.cpp -o room_tests.exe
#include <cstdio>
#include <random>

#include "../services/Rooms.h"

static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("  %s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

template <std::size_t N>
static DynamicArray<RoomRecord> makeRooms(const int (&capacities)[N]) {
    DynamicArray<RoomRecord> rooms;
    for (int capacity : capacities) {
        RoomRecord room;
        room.id = static_cast<std::uint32_t>(rooms.size());
        room.capacity = static_cast<std::uint16_t>(capacity);
        rooms.push(room);
    }
    return rooms;
}

static bool usesRoom(const ExamRecord& exam, int index, std::uint32_t room, int seats) {
    return exam.rooms[index].roomId == room && exam.rooms[index].seatsUsed == seats;
}

static void testAssign() {
    std::printf("FreeRooms\n");
    ConfigRecord config;  // 85% of the seats, 35 students per invigilator
    auto rooms = makeRooms({200, 120, 80, 50});  // usable: 170, 102, 68, 42
    ExamRecord exam;
    {
        FreeRooms free(rooms, config);
        check(free.assign(exam, 42) && exam.roomCount == 1 && usesRoom(exam, 0, 3, 42), "42 students fit in 85% of 50 seats");
        check(free.assign(exam, 42) && usesRoom(exam, 0, 2, 42), "a used room is not given again");
    }
    {
        FreeRooms free(rooms, config);
        check(free.assign(exam, 43) && usesRoom(exam, 0, 2, 43), "43 students need the next larger room");
        free.release(exam);
        check(free.assign(exam, 60) && usesRoom(exam, 0, 2, 60), "a released room can be used again");
    }
    {
        FreeRooms free(rooms, config);
        check(free.assign(exam, 250) && exam.roomCount == 2 && usesRoom(exam, 0, 0, 170) && usesRoom(exam, 1, 1, 80),
              "250 students are split over two rooms");
        FreeRooms other(rooms, config);
        other.occupy(exam);
        ExamRecord next;
        check(other.assign(next, 100) && next.roomCount == 2 && usesRoom(next, 0, 2, 68) && usesRoom(next, 1, 3, 32),
              "occupied rooms are skipped");
    }
    {
        FreeRooms free(rooms, config);
        check(!free.assign(exam, 383) && exam.roomCount == 0, "one student too many is refused");
        check(free.assign(exam, 382) && exam.roomCount == 4, "a refused exam leaves every room free");
    }
    {
        auto small = makeRooms({20, 20, 20, 20, 20, 20, 20, 20, 20, 20});  // 17 usable each
        FreeRooms free(small, config);
        check(!free.assign(exam, 8 * 17 + 1) && free.assign(exam, 8 * 17), "an exam uses at most 8 rooms");
        auto hall = makeRooms({1000});
        FreeRooms big(hall, config);
        check(!big.assign(exam, 211) && big.assign(exam, 210), "a huge hall is limited to 6 invigilators");
    }
}

static void testAssignSlot() {
    std::printf("assignSlot\n");
    ConfigRecord config;
    std::mt19937 random(6);
    bool valid = true, sorted = true;
    int full = 0;
    for (int round = 0; round < 2000; ++round) {
        DynamicArray<RoomRecord> rooms;
        for (int i = 0; i < 20; ++i) {
            RoomRecord room;
            room.id = static_cast<std::uint32_t>(i);
            room.capacity = static_cast<std::uint16_t>(20 + random() % 200);
            rooms.push(room);
        }
        DynamicArray<CourseRecord> courses;
        DynamicArray<ExamRecord> exams;
        int count = 1 + static_cast<int>(random() % 15);
        for (int i = 0; i < count; ++i) {
            CourseRecord course;
            course.enrolledCount = static_cast<std::uint16_t>(random() % 250);
            courses.push(course);
            ExamRecord exam;
            exam.courseId = static_cast<std::uint32_t>(i);
            exams.push(exam);
        }
        if (!assignSlot(exams, courses, rooms, config)) {
            ++full;
            continue;
        }
        DynamicArray<bool> used(rooms.size(), false);
        for (std::size_t e = 0; e < exams.size(); ++e) {
            int seated = 0;
            for (int i = 0; i < exams[e].roomCount; ++i) {
                const RoomAssignment& a = exams[e].rooms[i];
                if (used[a.roomId] || a.seatsUsed * 100 > rooms[a.roomId].capacity * 85) valid = false;
                used[a.roomId] = true;
                seated += a.seatsUsed;
            }
            if (seated != courses[exams[e].courseId].enrolledCount) valid = false;
            if (e > 0 && courses[exams[e].courseId].enrolledCount > courses[exams[e - 1].courseId].enrolledCount)
                sorted = false;
        }
    }
    std::printf("        2000 random slots, %d of them too full\n", full);
    check(valid, "everyone has a seat, no room is shared or over 85%");
    check(sorted, "the largest exams choose first");
    check(full > 0 && full < 2000, "both full and fitting slots were tested");
}

int main() {
    testAssign();
    testAssignSlot();
    std::printf(failures == 0 ? "\nAll tests passed\n" : "\n%d checks FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
