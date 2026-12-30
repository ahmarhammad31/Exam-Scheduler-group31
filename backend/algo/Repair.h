#pragma once
#include "../ds/DynamicArray.h"
#include "../ds/Graph.h"

constexpr int UNPLACED = -1;

// How many exams one repair may try to move before it gives up. Without this limit, an exam that
// fits nowhere (for example because there are too few rooms) could keep the server busy for minutes.
constexpr int MAX_REPAIR_TRIES = 100;

// Rules other than clashes, such as the daily limit and free rooms.
// The scheduler passes its own class with these three functions.
struct NoExtraRules {
    bool allows(int /*course*/, int /*slot*/) const { return true; }
    void placed(int /*course*/, int /*slot*/) {}
    void removed(int /*course*/, int /*slot*/) {}
};

// Puts courses into slots. slots[course] is the slot number, or UNPLACED.
template <typename Rules>
class SlotPlacer {
public:
    SlotPlacer(const Graph& graph, DynamicArray<int>& slots, int slotCount, Rules& rules)
        : graph_(graph),
          slots_(slots),
          slotCount_(slotCount),
          rules_(rules),
          locked_(graph.vertexCount(), false) {}

    // A locked exam is never moved by a repair, for example inside the freeze window.
    void lock(int course) { locked_[course] = true; }

    // First slot with no clash that also passes the other rules. O(slots * degree).
    bool placeDirectly(int course) {
        for (int slot = 0; slot < slotCount_; ++slot) {
            if (blockersIn(course, slot).count == 0 && rules_.allows(course, slot)) {
                put(course, slot);
                return true;
            }
        }
        return false;
    }

    // Recursive depth-first search. If no slot fits, take a slot blocked by exactly one exam,
    // move that exam somewhere else, and go one level deeper if it does not fit directly either.
    // At most maxMoves other exams move. On failure everything is put back as it was.
    // Worst case O(slots^maxMoves) attempts, but never more than MAX_REPAIR_TRIES.
    bool placeWithRepair(int course, int maxMoves) {
        triesLeft_ = MAX_REPAIR_TRIES;
        return repair(course, maxMoves);
    }

    // Moves the course into this slot. If exactly one exam blocks it, that exam is moved away, together
    // with at most maxMoves - 1 more. On failure everything is put back as it was.
    bool moveTo(int course, int slot, int maxMoves) {
        triesLeft_ = MAX_REPAIR_TRIES;
        int oldSlot = slots_[course];
        if (oldSlot != UNPLACED) take(course);
        if (blockersIn(course, slot).count == 0 && rules_.allows(course, slot)) {
            put(course, slot);
            return true;
        }
        if (makeRoom(course, slot, maxMoves)) return true;
        if (oldSlot != UNPLACED) put(course, oldSlot);
        return false;
    }

private:
    struct Blockers {
        int count = 0;
        int course = -1;
    };

    bool repair(int course, int maxMoves) {
        if (placeDirectly(course)) return true;
        if (maxMoves <= 0) return false;

        for (int slot = 0; slot < slotCount_ && triesLeft_ > 0; ++slot)
            if (makeRoom(course, slot, maxMoves)) return true;
        return false;
    }

    // Puts the course into a slot that is blocked by exactly one other exam, and finds a new slot for
    // that exam. Changes nothing if this is not possible.
    bool makeRoom(int course, int slot, int maxMoves) {
        Blockers found = blockersIn(course, slot);
        if (found.count != 1 || locked_[found.course] || maxMoves <= 0 || triesLeft_ == 0) return false;
        --triesLeft_;
        int blocker = found.course;

        take(blocker);
        if (rules_.allows(course, slot)) {
            put(course, slot);
            bool wasLocked = locked_[course];
            locked_[course] = true;  // deeper levels must not move it again
            bool solved = repair(blocker, maxMoves - 1);
            locked_[course] = wasLocked;
            if (solved) return true;
            take(course);
        }
        put(blocker, slot);
        return false;
    }

    Blockers blockersIn(int course, int slot) const {
        Blockers found;
        for (const Edge& edge : graph_.neighbours(course)) {
            if (slots_[edge.to] != slot) continue;
            ++found.count;
            found.course = edge.to;
            if (found.count > 1) break;  // more than one blocker is never repaired
        }
        return found;
    }

    void put(int course, int slot) {
        slots_[course] = slot;
        rules_.placed(course, slot);
    }

    void take(int course) {
        int slot = slots_[course];
        slots_[course] = UNPLACED;
        rules_.removed(course, slot);
    }

    const Graph& graph_;
    DynamicArray<int>& slots_;
    int slotCount_;
    Rules& rules_;
    DynamicArray<bool> locked_;
    int triesLeft_ = 0;
};
