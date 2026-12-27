#pragma once
#include <cstdint>

#include "../ds/AVLTree.h"
#include "../ds/DynamicArray.h"
#include "../models/Records.h"

// The rooms that are still free in one exam slot, ordered by the seats we may use.
class FreeRooms {
public:
    // At first every room is free. Usable seats are limited by the room usage percentage and by the
    // number of invigilators that fit in one record.
    FreeRooms(const DynamicArray<RoomRecord>& rooms, const ConfigRecord& config);

    // Best fit: takes the smallest free room that holds everyone. If there is none, fills the largest
    // free room and repeats for the students who are left. Writes the rooms into the exam.
    // Returns false and takes nothing if the exam does not fit. O(k log r) for k rooms used of r.
    bool assign(ExamRecord& exam, int students);

    // Marks the rooms of an exam as used, or as free again. O(k log r)
    void occupy(const ExamRecord& exam);
    void release(const ExamRecord& exam);

private:
    struct RoomKey {
        int seats = 0;
        std::uint32_t id = 0;
        bool operator<(const RoomKey& other) const {
            return seats != other.seats ? seats < other.seats : id < other.id;
        }
    };

    AVLTree<RoomKey> free_;
    DynamicArray<int> seatsOf_;  // room id -> usable seats
};

// Gives rooms to all exams of one slot, largest exam first, so that big exams get the big rooms.
// Sorts `exams` by size. Returns false if they do not all fit, and then the rooms are not complete.
bool assignSlot(DynamicArray<ExamRecord>& exams, const DynamicArray<CourseRecord>& courses,
                const DynamicArray<RoomRecord>& rooms, const ConfigRecord& config);
