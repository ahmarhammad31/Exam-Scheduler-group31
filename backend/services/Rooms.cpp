#include "Rooms.h"

#include "../algo/MergeSort.h"

FreeRooms::FreeRooms(const DynamicArray<RoomRecord>& rooms, const ConfigRecord& config) {
    int mostPerRoom = MAX_INVIGILATORS_PER_ROOM * config.studentsPerInvigilator;
    for (const RoomRecord& room : rooms) {
        int seats = room.capacity * config.roomUsagePercent / 100;
        if (seats > mostPerRoom) seats = mostPerRoom;
        seatsOf_.push(seats);
        if (seats > 0) free_.insert(RoomKey{seats, room.id});
    }
}

bool FreeRooms::assign(ExamRecord& exam, int students) {
    exam.roomCount = 0;
    int left = students;
    while (left > 0) {
        const RoomKey* found = free_.findCeiling(RoomKey{left, 0});
        if (!found) found = free_.findMax();
        if (!found || exam.roomCount == MAX_ROOMS_PER_EXAM) {
            release(exam);
            exam.roomCount = 0;
            return false;
        }
        RoomKey room = *found;  // a copy, because remove deletes the node
        free_.remove(room);

        RoomAssignment assignment;
        assignment.roomId = room.id;
        assignment.seatsUsed = static_cast<std::uint16_t>(left < room.seats ? left : room.seats);
        exam.rooms[exam.roomCount++] = assignment;
        left -= assignment.seatsUsed;
    }
    return true;
}

void FreeRooms::occupy(const ExamRecord& exam) {
    for (int i = 0; i < exam.roomCount; ++i) {
        std::uint32_t id = exam.rooms[i].roomId;
        free_.remove(RoomKey{seatsOf_[id], id});
    }
}

void FreeRooms::release(const ExamRecord& exam) {
    for (int i = 0; i < exam.roomCount; ++i) {
        std::uint32_t id = exam.rooms[i].roomId;
        if (seatsOf_[id] > 0) free_.insert(RoomKey{seatsOf_[id], id});
    }
}

bool assignSlot(DynamicArray<ExamRecord>& exams, const DynamicArray<CourseRecord>& courses,
                const DynamicArray<RoomRecord>& rooms, const ConfigRecord& config) {
    auto students = [&](const ExamRecord& exam) { return courses[exam.courseId].enrolledCount; };
    mergeSort(exams, [&](const ExamRecord& a, const ExamRecord& b) { return students(a) > students(b); });

    FreeRooms free(rooms, config);
    for (ExamRecord& exam : exams)
        if (!free.assign(exam, students(exam))) return false;
    return true;
}
