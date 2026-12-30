#include "Scheduler.h"

#include <cstring>
#include <stdexcept>

#include "../algo/BFS.h"
#include "../algo/Coloring.h"
#include "../algo/MergeSort.h"
#include "../ds/SinglyList.h"
#include "../storage/BinaryFile.h"
#include "Invigilators.h"
#include "Rooms.h"

namespace {

enum class Problem { None, Frozen, TooLong, DailyLimit, Rooms, Invigilators };

bool isPlaced(const ExamRecord& exam) { return exam.day != NOT_PLACED; }

bool sameTime(const ExamRecord& a, const ExamRecord& b) { return a.day == b.day && a.slot == b.slot; }

// The rules besides clashes, checked by the colouring and the repair before an exam goes into a slot.
// Slots are numbered through all days: day 0 has slots 0, 1, 2, day 1 has slots 3, 4, 5, and so on.
class PlacementRules {
public:
    // Slots before firstOpenSlot start too soon, so no exam may be put there.
    PlacementRules(const Dataset& data, const ConfigRecord& config, int firstOpenSlot)
        : data_(data), config_(config), firstOpenSlot_(firstOpenSlot) {
        int slotCount = config.examDays * config.slotsPerDay;
        examsIn_ = DynamicArray<DynamicArray<ExamRecord>>(slotCount, DynamicArray<ExamRecord>());
        dutiesIn_ = DynamicArray<int>(slotCount, 0);
        studentsOf_ = DynamicArray<DynamicArray<std::uint32_t>>(data.courses.size(), DynamicArray<std::uint32_t>());
        for (const EnrolmentRecord& e : data.enrolments) studentsOf_[e.courseId].push(e.studentId);
        for (std::size_t i = 0; i < data.students.size(); ++i) slotsOf_.push(SinglyList<int>());
    }

    bool allows(int course, int slot) const { return findProblem(course, slot) == Problem::None; }

    Problem findProblem(int course, int slot) const {
        if (slot < firstOpenSlot_) return Problem::Frozen;
        if (data_.courses[course].durationMinutes > config_.slotHours * 60) return Problem::TooLong;

        int day = slot / config_.slotsPerDay;
        auto onThisDay = [&](int other) { return other / config_.slotsPerDay == day; };
        for (std::uint32_t student : studentsOf_[course])
            if (slotsOf_[student].countIf(onThisDay) >= config_.maxExamsPerDay) return Problem::DailyLimit;

        DynamicArray<ExamRecord> exams = examsIn_[slot];
        exams.push(newExam(course));
        if (!assignSlot(exams, data_.courses, data_.rooms, config_)) return Problem::Rooms;

        // With these two limits, handing out the duties later cannot fail.
        int teachers = static_cast<int>(data_.invigilators.size());
        int duties = dutiesFor(exams);
        int allDuties = allDuties_ - dutiesIn_[slot] + duties;
        if (duties > teachers || allDuties > teachers * config_.maxDuties) return Problem::Invigilators;
        return Problem::None;
    }

    void placed(int course, int slot) {
        examsIn_[slot].push(newExam(course));
        updateRooms(slot);
        for (std::uint32_t student : studentsOf_[course]) slotsOf_[student].insertSorted(slot);
    }

    void removed(int course, int slot) {
        DynamicArray<ExamRecord>& exams = examsIn_[slot];
        std::size_t i = 0;
        while (exams[i].courseId != static_cast<std::uint32_t>(course)) ++i;
        exams.removeAt(i);
        updateRooms(slot);
        for (std::uint32_t student : studentsOf_[course]) slotsOf_[student].remove(slot);
    }

    // The exams of one slot with their rooms.
    const DynamicArray<ExamRecord>& examsIn(int slot) const { return examsIn_[slot]; }

private:
    static ExamRecord newExam(int course) {
        ExamRecord exam;
        exam.courseId = static_cast<std::uint32_t>(course);
        return exam;
    }

    int dutiesFor(const DynamicArray<ExamRecord>& exams) const {
        int duties = 0;
        for (const ExamRecord& exam : exams)
            for (int r = 0; r < exam.roomCount; ++r) duties += invigilatorsNeeded(exam.rooms[r].seatsUsed, config_);
        return duties;
    }

    void updateRooms(int slot) {
        assignSlot(examsIn_[slot], data_.courses, data_.rooms, config_);
        allDuties_ -= dutiesIn_[slot];
        dutiesIn_[slot] = dutiesFor(examsIn_[slot]);
        allDuties_ += dutiesIn_[slot];
    }

    const Dataset& data_;
    const ConfigRecord& config_;
    int firstOpenSlot_;
    DynamicArray<DynamicArray<ExamRecord>> examsIn_;        // slot -> its exams
    DynamicArray<int> dutiesIn_;                            // slot -> invigilators needed
    int allDuties_ = 0;
    DynamicArray<DynamicArray<std::uint32_t>> studentsOf_;  // course -> its students
    DynamicArray<SinglyList<int>> slotsOf_;                 // student -> slots of their exams, in date order
};

// Explains an unplaced exam by counting what is wrong with each slot.
std::string explain(const Graph& graph, const DynamicArray<int>& slots, const PlacementRules& rules, int course,
                    int slotCount) {
    int clash = 0, frozen = 0, daily = 0, rooms = 0, teachers = 0;
    for (int slot = 0; slot < slotCount; ++slot) {
        if (findWorstClash(graph, slots, course, slot).course != -1) {
            ++clash;
            continue;
        }
        switch (rules.findProblem(course, slot)) {
            case Problem::TooLong: return "the exam is longer than a slot";
            case Problem::Frozen: ++frozen; break;
            case Problem::DailyLimit: ++daily; break;
            case Problem::Rooms: ++rooms; break;
            case Problem::Invigilators: ++teachers; break;
            case Problem::None: return "a slot is free now, please generate again";
        }
    }
    std::string reason;
    auto add = [&](int count, const char* what) {
        if (count == 0) return;
        if (!reason.empty()) reason += ", ";
        reason += std::to_string(count) + (count == 1 ? " slot has " : " slots have ") + what;
    };
    add(clash, "a clash");
    add(frozen, "too little time left before it starts");
    add(daily, "students at the daily limit");
    add(rooms, "too few free rooms");
    add(teachers, "too few invigilators");
    return reason.empty() ? "there are no exam slots" : reason;
}

// Puts the existing timetable into the rules. Exams outside the exam period count as unplaced, because
// the admin may have made the period shorter since then. Returns the slot of every course.
DynamicArray<int> placeExisting(const DynamicArray<ExamRecord>& exams, const ConfigRecord& config, PlacementRules& rules) {
    DynamicArray<int> slots(exams.size(), UNPLACED);
    for (std::size_t i = 0; i < exams.size(); ++i) {
        if (!isPlaced(exams[i]) || exams[i].day >= config.examDays || exams[i].slot >= config.slotsPerDay) continue;
        slots[i] = exams[i].day * config.slotsPerDay + exams[i].slot;
        rules.placed(static_cast<int>(i), slots[i]);
    }
    return slots;
}

// Gives rooms and invigilators to the exams that just moved into one slot. The other exams keep theirs
// if possible. If the free rooms are not enough, all exams of the slot get new rooms.
bool fillSlot(DynamicArray<ExamRecord>& exams, DynamicArray<bool>& moved, int day, int slot, const Dataset& data,
              DynamicArray<InvigilatorRecord>& teachers, const ConfigRecord& config) {
    DynamicArray<ExamRecord> staying, arriving;
    FreeRooms rooms(data.rooms, config);
    for (const ExamRecord& exam : exams) {
        if (exam.day != day || exam.slot != slot) continue;
        if (moved[exam.courseId]) {
            arriving.push(exam);
        } else {
            staying.push(exam);
            rooms.occupy(exam);
        }
    }
    auto students = [&](const ExamRecord& exam) { return data.courses[exam.courseId].enrolledCount; };
    mergeSort(arriving, [&](const ExamRecord& a, const ExamRecord& b) { return students(a) > students(b); });

    bool fits = true;
    for (ExamRecord& exam : arriving) fits = fits && rooms.assign(exam, students(exam));
    if (!fits) {
        for (ExamRecord& exam : staying) {
            releaseInvigilators(exam, teachers);
            arriving.push(exam);
        }
        staying.clear();
        for (ExamRecord& exam : arriving) {
            ExamRecord empty;
            empty.courseId = exam.courseId;
            empty.day = exam.day;
            empty.slot = exam.slot;
            exam = empty;
        }
        if (!assignSlot(arriving, data.courses, data.rooms, config)) return false;
    }

    FreeInvigilators free(teachers, staying, config);
    for (ExamRecord& exam : arriving) {
        if (!free.assign(exam)) return false;
        exams[exam.courseId] = exam;
    }
    return true;
}

}  // namespace

// O(sum of k * k) edges for students with k courses each.
Scheduler::Scheduler(Dataset& data, const ConfigRecord& config)
    : data_(data), config_(config), graph_(static_cast<int>(data.courses.size())) {
    DynamicArray<DynamicArray<int>> coursesOf(data.students.size(), DynamicArray<int>());
    for (const EnrolmentRecord& e : data.enrolments) coursesOf[e.studentId].push(static_cast<int>(e.courseId));
    for (const DynamicArray<int>& courses : coursesOf)
        for (std::size_t i = 0; i < courses.size(); ++i)
            for (std::size_t j = i + 1; j < courses.size(); ++j) graph_.addEdge(courses[i], courses[j]);
    clear();
}

void Scheduler::generate(std::int64_t now) {
    int slotCount = config_.examDays * config_.slotsPerDay;
    PlacementRules rules(data_, config_, firstOpenSlot(now));
    colorGraph(graph_, slotCount, config_.repairDepth, rules);

    clear();
    for (int slot = 0; slot < slotCount; ++slot) {
        FreeInvigilators free(data_.invigilators, DynamicArray<ExamRecord>(), config_);
        for (ExamRecord exam : rules.examsIn(slot)) {
            if (!free.assign(exam)) throw std::logic_error("the placement rules let in too many duties");
            exam.day = static_cast<std::uint8_t>(slot / config_.slotsPerDay);
            exam.slot = static_cast<std::uint8_t>(slot % config_.slotsPerDay);
            exams_[exam.courseId] = exam;
        }
    }
}

TimetableReport Scheduler::report(std::int64_t now) const {
    TimetableReport report;
    PlacementRules rules(data_, config_, firstOpenSlot(now));
    DynamicArray<int> slots = placeExisting(exams_, config_, rules);
    int slotCount = config_.examDays * config_.slotsPerDay;

    for (std::size_t i = 0; i < exams_.size(); ++i) {
        if (!isPlaced(exams_[i])) continue;
        ++report.placed;
        bool newSlot = true;
        for (std::size_t j = 0; j < i; ++j)
            if (sameTime(exams_[i], exams_[j])) newSlot = false;
        if (newSlot) ++report.slotsUsed;
        for (const Edge& edge : graph_.neighbours(static_cast<int>(i)))
            if (edge.to < static_cast<int>(i) && sameTime(exams_[i], exams_[edge.to])) report.clashes += edge.weight;
    }

    for (const ExamRecord& exam : exams_)
        if (!isPlaced(exam))
            report.unplaced.push(UnplacedExam{
                exam.courseId, explain(graph_, slots, rules, static_cast<int>(exam.courseId), slotCount)});

    for (const InvigilatorRecord& teacher : data_.invigilators) {
        report.duties += teacher.dutyCount;
        if (teacher.id == 0 || teacher.dutyCount < report.fewestDuties) report.fewestDuties = teacher.dutyCount;
        if (teacher.dutyCount > report.mostDuties) report.mostDuties = teacher.dutyCount;
    }
    return report;
}

MovePlan Scheduler::planMove(std::uint32_t courseId, int day, int slot, std::int64_t now) const {
    MovePlan plan;
    int course = static_cast<int>(courseId);
    const ExamRecord& exam = exams_[courseId];
    auto refuse = [&](const std::string& problem) {
        plan.problem = problem;
        return plan;
    };
    if (day < 0 || day >= config_.examDays || slot < 0 || slot >= config_.slotsPerDay)
        return refuse("This slot is not in the exam period.");
    if (exam.day == day && exam.slot == slot) return refuse("The exam is already in this slot.");
    if (isFrozen(exam, now))
        return refuse("This exam starts in less than " + std::to_string(config_.freezeHours) + " hours, so it cannot change.");

    PlacementRules rules(data_, config_, firstOpenSlot(now));
    DynamicArray<int> slots = placeExisting(exams_, config_, rules);
    DynamicArray<int> before = slots;
    int target = day * config_.slotsPerDay + slot;
    SlotPlacer<PlacementRules> placer(graph_, slots, config_.examDays * config_.slotsPerDay, rules);
    for (const ExamRecord& other : exams_)
        if (isFrozen(other, now)) placer.lock(static_cast<int>(other.courseId));
    plan.connected = static_cast<int>(bfs(graph_, course, 1).size()) - 1;

    if (!placer.moveTo(course, target, config_.repairDepth)) {
        if (slots[course] != UNPLACED) rules.removed(course, slots[course]);
        Problem problem = rules.findProblem(course, target);
        if (problem == Problem::Frozen)
            return refuse("This slot starts in less than " + std::to_string(config_.freezeHours) + " hours.");
        Clash clash = findWorstClash(graph_, slots, course, target);
        if (clash.course != -1)
            return refuse("This would clash " + std::to_string(clash.students) +
                          (clash.students == 1 ? " student with " : " students with ") + data_.courses[clash.course].code + ".");
        switch (problem) {
            case Problem::TooLong: return refuse("The exam is longer than a slot.");
            case Problem::DailyLimit:
                return refuse("Some students would have more than " + std::to_string(config_.maxExamsPerDay) + " exams on this day.");
            case Problem::Rooms: return refuse("There are too few free rooms in this slot.");
            default: return refuse("There are too few free invigilators in this slot.");
        }
    }

    DynamicArray<ExamRecord> exams = exams_;
    DynamicArray<InvigilatorRecord> teachers = data_.invigilators;
    DynamicArray<bool> moved(exams.size(), false);
    for (std::size_t i = 0; i < exams.size(); ++i) {
        if (slots[i] == before[i]) continue;
        moved[i] = true;
        releaseInvigilators(exams[i], teachers);
        exams[i] = ExamRecord();
        exams[i].courseId = static_cast<std::uint32_t>(i);
        exams[i].day = static_cast<std::uint8_t>(slots[i] / config_.slotsPerDay);
        exams[i].slot = static_cast<std::uint8_t>(slots[i] % config_.slotsPerDay);
    }
    for (std::size_t i = 0; i < exams.size(); ++i) {
        if (!moved[i] || exams[i].roomCount > 0) continue;  // its slot is already filled
        if (!fillSlot(exams, moved, exams[i].day, exams[i].slot, data_, teachers, config_))
            return refuse("There are too few free invigilators in this slot.");
    }
    for (std::size_t i = 0; i < exams.size(); ++i)
        if (std::memcmp(&exams[i], &exams_[i], sizeof(ExamRecord)) != 0) plan.changes.push(exams[i]);
    return plan;
}

void Scheduler::apply(const DynamicArray<ExamRecord>& changes) {
    for (const ExamRecord& exam : changes) exams_[exam.courseId] = exam;
    countDuties();
}

bool Scheduler::replaceAll(const DynamicArray<ExamRecord>& exams) {
    if (!fitsData(exams)) return false;
    exams_ = exams;
    countDuties();
    return true;
}

std::int64_t Scheduler::startOf(int day, int slot) const {
    if (config_.firstExamStart == 0) return 0;
    return config_.firstExamStart + day * std::int64_t{86400} + slot * (config_.slotHours * 60 + config_.slotGapMinutes) * 60;
}

bool Scheduler::isFrozen(const ExamRecord& exam, std::int64_t now) const {
    if (now == 0 || config_.firstExamStart == 0 || !isPlaced(exam)) return false;
    return startOf(exam.day, exam.slot) < now + config_.freezeHours * std::int64_t{3600};
}

int Scheduler::firstOpenSlot(std::int64_t now) const {
    if (now == 0 || config_.firstExamStart == 0) return 0;
    int slotCount = config_.examDays * config_.slotsPerDay, slot = 0;
    std::int64_t open = now + config_.freezeHours * std::int64_t{3600};
    while (slot < slotCount && startOf(slot / config_.slotsPerDay, slot % config_.slotsPerDay) < open) ++slot;
    return slot;
}

void Scheduler::save(const std::filesystem::path& folder) const {
    BinaryFile<ExamRecord>(folder / "schedule.bin").replaceAll(exams_);
    BinaryFile<InvigilatorRecord>(folder / "invigilators.bin").replaceAll(data_.invigilators);
}

bool Scheduler::load(const std::filesystem::path& folder) {
    clear();
    DynamicArray<ExamRecord> saved = BinaryFile<ExamRecord>(folder / "schedule.bin").readAll();
    if (saved.empty() || !fitsData(saved)) return false;
    exams_ = saved;
    countDuties();
    return true;
}

void Scheduler::clear() {
    exams_.clear();
    for (const CourseRecord& course : data_.courses) {
        ExamRecord exam;
        exam.courseId = course.id;
        exams_.push(exam);
    }
    countDuties();
}

// Checks every id before it is used, and that each placed exam has a seat for all of its students.
bool Scheduler::fitsData(const DynamicArray<ExamRecord>& exams) const {
    if (exams.size() != data_.courses.size()) return false;
    for (std::size_t i = 0; i < exams.size(); ++i) {
        const ExamRecord& exam = exams[i];
        if (exam.courseId != i || exam.roomCount > MAX_ROOMS_PER_EXAM) return false;
        int seats = 0;
        for (int r = 0; r < exam.roomCount; ++r) {
            const RoomAssignment& room = exam.rooms[r];
            if (room.roomId >= data_.rooms.size() || room.invigilatorCount > MAX_INVIGILATORS_PER_ROOM) return false;
            for (int k = 0; k < room.invigilatorCount; ++k)
                if (room.invigilatorIds[k] >= data_.invigilators.size()) return false;
            seats += room.seatsUsed;
        }
        if (seats != (isPlaced(exam) ? data_.courses[i].enrolledCount : 0)) return false;
    }
    return true;
}

// Counts from the timetable itself, so the counts are right even if only one of the two files was saved.
void Scheduler::countDuties() {
    for (InvigilatorRecord& teacher : data_.invigilators) teacher.dutyCount = 0;
    for (const ExamRecord& exam : exams_)
        for (int r = 0; r < exam.roomCount; ++r)
            for (int k = 0; k < exam.rooms[r].invigilatorCount; ++k)
                ++data_.invigilators[exam.rooms[r].invigilatorIds[k]].dutyCount;
}
