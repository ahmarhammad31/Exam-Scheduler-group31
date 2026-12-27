#include "Invigilators.h"

int invigilatorsNeeded(int students, const ConfigRecord& config) {
    int perTeacher = config.studentsPerInvigilator;
    int needed = (students + perTeacher - 1) / perTeacher;  // rounds up
    return needed > 0 ? needed : 1;
}

FreeInvigilators::FreeInvigilators(DynamicArray<InvigilatorRecord>& teachers,
                                   const DynamicArray<ExamRecord>& sameSlot, const ConfigRecord& config)
    : teachers_(teachers), config_(config) {
    DynamicArray<bool> busy(teachers.size(), false);
    for (const ExamRecord& exam : sameSlot)
        for (int r = 0; r < exam.roomCount; ++r)
            for (int i = 0; i < exam.rooms[r].invigilatorCount; ++i) busy[exam.rooms[r].invigilatorIds[i]] = true;

    for (const InvigilatorRecord& teacher : teachers)
        if (!busy[teacher.id] && teacher.dutyCount < config.maxDuties)
            free_.push(Candidate{teacher.dutyCount, teacher.id});
}

bool FreeInvigilators::assign(ExamRecord& exam) {
    // Count first, so that nothing has to be undone if there are too few teachers.
    std::size_t total = 0;
    for (int r = 0; r < exam.roomCount; ++r) {
        int needed = invigilatorsNeeded(exam.rooms[r].seatsUsed, config_);
        if (needed > MAX_INVIGILATORS_PER_ROOM) return false;  // the record has no space for them
        total += needed;
    }
    if (total > free_.size()) return false;

    for (int r = 0; r < exam.roomCount; ++r) {
        RoomAssignment& room = exam.rooms[r];
        int needed = invigilatorsNeeded(room.seatsUsed, config_);
        room.invigilatorCount = 0;
        while (room.invigilatorCount < needed) {
            // A teacher who is taken does not go back into the heap, so nobody gets two rooms at once.
            std::uint32_t id = free_.pop().id;
            room.invigilatorIds[room.invigilatorCount++] = id;
            ++teachers_[id].dutyCount;
        }
    }
    return true;
}

void releaseInvigilators(ExamRecord& exam, DynamicArray<InvigilatorRecord>& teachers) {
    for (int r = 0; r < exam.roomCount; ++r) {
        RoomAssignment& room = exam.rooms[r];
        for (int i = 0; i < room.invigilatorCount; ++i) --teachers[room.invigilatorIds[i]].dutyCount;
        room.invigilatorCount = 0;
    }
}
