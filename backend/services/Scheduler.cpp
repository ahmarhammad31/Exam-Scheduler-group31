#include "Scheduler.h"

#include <stdexcept>

#include "../algo/BFS.h"
#include "../algo/Coloring.h"
#include "../ds/SinglyList.h"
#include "../storage/BinaryFile.h"
#include "Invigilators.h"
#include "Rooms.h"

namespace {

enum class Problem { None, TooLong, DailyLimit, Rooms, Invigilators };

bool isPlaced(const ExamRecord& exam) { return exam.day != NOT_PLACED; }

bool sameTime(const ExamRecord& a, const ExamRecord& b) { return a.day == b.day && a.slot == b.slot; }

// The rules besides clashes, checked by the colouring and the repair before an exam goes into a slot.
// Slots are numbered through all days: day 0 has slots 0, 1, 2, day 1 has slots 3, 4, 5, and so on.
class PlacementRules {
public:
    PlacementRules(const Dataset& data, const ConfigRecord& config) : data_(data), config_(config) {
        int slotCount = config.examDays * config.slotsPerDay;
        examsIn_ = DynamicArray<DynamicArray<ExamRecord>>(slotCount, DynamicArray<ExamRecord>());
        dutiesIn_ = DynamicArray<int>(slotCount, 0);
        studentsOf_ = DynamicArray<DynamicArray<std::uint32_t>>(data.courses.size(), DynamicArray<std::uint32_t>());
        for (const EnrolmentRecord& e : data.enrolments) studentsOf_[e.courseId].push(e.studentId);
        for (std::size_t i = 0; i < data.students.size(); ++i) slotsOf_.push(SinglyList<int>());
    }

    bool allows(int course, int slot) const { return findProblem(course, slot) == Problem::None; }

    Problem findProblem(int course, int slot) const {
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
    DynamicArray<DynamicArray<ExamRecord>> examsIn_;        // slot -> its exams
    DynamicArray<int> dutiesIn_;                            // slot -> invigilators needed
    int allDuties_ = 0;
    DynamicArray<DynamicArray<std::uint32_t>> studentsOf_;  // course -> its students
    DynamicArray<SinglyList<int>> slotsOf_;                 // student -> slots of their exams, in date order
};

// Explains an unplaced exam by counting what is wrong with each slot.
std::string explain(const Graph& graph, const DynamicArray<int>& slots, const PlacementRules& rules, int course,
                    int slotCount) {
    int clash = 0, daily = 0, rooms = 0, teachers = 0;
    for (int slot = 0; slot < slotCount; ++slot) {
        if (findWorstClash(graph, slots, course, slot).course != -1) {
            ++clash;
            continue;
        }
        switch (rules.findProblem(course, slot)) {
            case Problem::TooLong: return "the exam is longer than a slot";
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
    add(daily, "students at the daily limit");
    add(rooms, "too few free rooms");
    add(teachers, "too few invigilators");
    return reason.empty() ? "there are no exam slots" : reason;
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

void Scheduler::generate() {
    int slotCount = config_.examDays * config_.slotsPerDay;
    PlacementRules rules(data_, config_);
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

TimetableReport Scheduler::report() const {
    TimetableReport report;
    DynamicArray<int> slots(exams_.size(), UNPLACED);
    PlacementRules rules(data_, config_);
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

        // The admin may have made the exam period shorter since the timetable was generated.
        if (exams_[i].day < config_.examDays && exams_[i].slot < config_.slotsPerDay) {
            slots[i] = exams_[i].day * config_.slotsPerDay + exams_[i].slot;
            rules.placed(static_cast<int>(i), slots[i]);
        }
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
