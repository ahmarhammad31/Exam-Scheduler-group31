#pragma once
#include <cstdint>

#include "../ds/DynamicArray.h"
#include "../ds/MinHeap.h"
#include "../models/Records.h"

// One invigilator for every 35 students (set in the control panel), and at least one per room.
int invigilatorsNeeded(int students, const ConfigRecord& config);

// The teachers who can still take a duty in one exam slot, fewest duties first.
class FreeInvigilators {
public:
    // Leaves out teachers who have reached the maximum number of duties, and teachers who are
    // already on duty in `sameSlot`, the other exams of this slot. O(n log n) for n teachers.
    FreeInvigilators(DynamicArray<InvigilatorRecord>& teachers, const DynamicArray<ExamRecord>& sameSlot,
                     const ConfigRecord& config);

    // Gives every room of the exam its invigilators and adds one to the duty count of each of them.
    // The exam must have its rooms, but no invigilators yet. Returns false and changes nothing if
    // there are not enough teachers. O(k log n) for k duties.
    bool assign(ExamRecord& exam);

private:
    struct Candidate {
        int duties = 0;
        std::uint32_t id = 0;
        bool operator<(const Candidate& other) const {
            return duties != other.duties ? duties < other.duties : id < other.id;
        }
    };

    DynamicArray<InvigilatorRecord>& teachers_;
    const ConfigRecord& config_;
    MinHeap<Candidate> free_;
};

// Takes the invigilators off an exam and lowers their duty counts, for example before it moves.
void releaseInvigilators(ExamRecord& exam, DynamicArray<InvigilatorRecord>& teachers);
