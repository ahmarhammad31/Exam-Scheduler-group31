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

// Builds the exam timetable: a slot, rooms and invigilators for every course.
// The data and the settings must stay in memory as long as the scheduler is used. After a new import,
// make a new scheduler, because the ids and the conflict graph have changed.
class Scheduler {
public:
    // Builds the conflict graph from the enrolments. The timetable is still empty.
    Scheduler(Dataset& data, const ConfigRecord& config);

    // Replaces the whole timetable and all duty counts. An exam that fits nowhere stays unplaced.
    void generate();

    TimetableReport report() const;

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

    Dataset& data_;
    const ConfigRecord& config_;
    Graph graph_;
    DynamicArray<ExamRecord> exams_;
};
