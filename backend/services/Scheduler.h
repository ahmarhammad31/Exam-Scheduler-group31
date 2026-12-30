#pragma once
#include <cstdint>
#include <filesystem>
#include <string>

#include "../ds/DynamicArray.h"
#include "../ds/Graph.h"
#include "../models/Records.h"
#include "../storage/Dataset.h"

struct UnplacedExam {
    std::uint32_t courseId = NO_ID;
    std::string reason;  // what is wrong with each slot, for example "30 slots have a clash, ..."
};

// What the admin sees after pressing Generate.
struct TimetableReport {
    int placed = 0;
    int slotsUsed = 0;
    int clashes = 0;  // counted again from the finished timetable, must be 0
    int duties = 0;
    int fewestDuties = 0;  // of one teacher
    int mostDuties = 0;
    DynamicArray<UnplacedExam> unplaced;
};

// What would happen if one exam moved to another slot.
struct MovePlan {
    std::string problem;              // why it is not possible, empty if it is
    int connected = 0;                // exams that share students with this one, only these can clash
    DynamicArray<ExamRecord> changes;  // the new record of every exam that has to change

    bool ok() const { return problem.empty(); }
};

// Builds the exam timetable: a slot, rooms and invigilators for every course.
// The data and the settings must stay in memory as long as the scheduler is used. After a new import,
// make a new scheduler, because the ids and the conflict graph have changed.
class Scheduler {
public:
    // Builds the conflict graph from the enrolments. The timetable is still empty.
    Scheduler(Dataset& data, const ConfigRecord& config);

    // Replaces the whole timetable and all duty counts. An exam that fits nowhere stays unplaced.
    // Slots that start inside the freeze window are not used. `now` is Unix time, 0 ignores the window.
    void generate(std::int64_t now = 0);

    TimetableReport report(std::int64_t now = 0) const;

    // Checks a move without changing anything. If exactly one exam is in the way, the repair may move it.
    // The rules are checked again only for the exams that move and the slots they enter.
    MovePlan planMove(std::uint32_t courseId, int day, int slot, std::int64_t now) const;

    // Replaces the records of these exams, for example with the changes of a plan, or to undo them.
    void apply(const DynamicArray<ExamRecord>& changes);

    // Replaces the whole timetable. Returns false and changes nothing if it belongs to other data.
    bool replaceAll(const DynamicArray<ExamRecord>& exams);

    // Unix time when this slot starts, or 0 if the admin has not set the first exam date.
    std::int64_t startOf(int day, int slot) const;

    // True if the exam starts within the freeze window or has already started. It cannot change then.
    bool isFrozen(const ExamRecord& exam, std::int64_t now) const;

    // Writes schedule.bin, and invigilators.bin because of the duty counts.
    void save(const std::filesystem::path& folder) const;

    // Returns false and leaves the timetable empty if none was saved, or if it belongs to other data.
    bool load(const std::filesystem::path& folder);

    const DynamicArray<ExamRecord>& exams() const { return exams_; }  // exams()[course id]
    const Graph& graph() const { return graph_; }

private:
    void clear();
    bool fitsData(const DynamicArray<ExamRecord>& exams) const;
    void countDuties();
    int firstOpenSlot(std::int64_t now) const;

    Dataset& data_;
    const ConfigRecord& config_;
    Graph graph_;
    DynamicArray<ExamRecord> exams_;
};
