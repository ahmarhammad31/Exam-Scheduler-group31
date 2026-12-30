#pragma once
#include <cstdint>
#include <filesystem>

#include "../ds/DoublyList.h"
#include "../ds/DynamicArray.h"
#include "../ds/Stack.h"
#include "../models/Records.h"
#include "../storage/BinaryFile.h"

struct ExamChange {
    ExamRecord before;
    ExamRecord after;
};

// One line of the change log, without the exams.
struct Action {
    std::uint32_t number = 0;
    std::int64_t when = 0;
    std::uint32_t userId = NO_ID;
    std::uint32_t requestId = NO_ID;
    ChangeKind kind = ChangeKind::Import;
    int exams = 0;                   // how many exams it changed
    std::uint32_t courseId = NO_ID;  // the first of them
};

struct UndoStep {
    Action action;
    DynamicArray<ExamChange> changes;
};

// A published timetable. Teachers and students always see the newest one.
struct Version {
    std::uint32_t number = 0;
    std::int64_t when = 0;
    std::uint32_t userId = NO_ID;
    DynamicArray<ExamRecord> exams;  // exams[course id]
};

// Every change of the timetable, written to history.log. The log is only ever added to: an undo is a new
// entry too. At start-up the log is played again from the beginning, which gives back the timetable,
// the undo stack and the published versions.
class History {
public:
    static constexpr std::size_t VERSIONS_KEPT = 50;

    // The settings must stay in memory, because undoDepth can change while the server runs.
    History(const std::filesystem::path& folder, const ConfigRecord& config);

    // Writes the action to the log, then updates the timetable, the undo stack and the versions here.
    void record(ChangeKind kind, std::uint32_t userId, std::int64_t when,
                const DynamicArray<ExamChange>& changes = DynamicArray<ExamChange>(), std::uint32_t requestId = NO_ID);

    // Starts again with an empty timetable for the new courses. The undo stack and the versions are
    // emptied too, because the ids of the courses are new.
    void recordImport(std::uint32_t userId, std::int64_t when, std::size_t courseCount);

    const Stack<UndoStep>& undoSteps() const { return undo_; }
    const DoublyList<Version>& versions() const { return versions_; }
    const DynamicArray<Action>& actions() const { return actions_; }  // oldest first
    const DynamicArray<ExamRecord>& exams() const { return exams_; }  // the timetable after the last action

private:
    void append(ChangeRecord record, const DynamicArray<ExamChange>& changes);
    void play(const ChangeRecord& record, const DynamicArray<ExamChange>& changes);

    const ConfigRecord& config_;
    BinaryFile<ChangeRecord> file_;
    DynamicArray<Action> actions_;
    DynamicArray<ExamRecord> exams_;
    Stack<UndoStep> undo_;
    DoublyList<Version> versions_;
    std::uint32_t nextNumber_ = 1;
    std::uint32_t nextVersion_ = 1;
};
