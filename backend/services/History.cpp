#include "History.h"

#include <stdexcept>

History::History(const std::filesystem::path& folder, const ConfigRecord& config)
    : config_(config), file_(folder / "history.log") {
    DynamicArray<ExamChange> changes;
    for (std::uint32_t i = 0; i < file_.count(); ++i) {
        ChangeRecord record = file_.read(i);
        if (record.number >= nextNumber_) nextNumber_ = record.number + 1;
        if (record.part == 0) changes.clear();
        // If the server stopped while writing an action, its last parts are missing. It is skipped then,
        // so the timetable is never left half changed.
        if (record.after.courseId != NO_ID) changes.push(ExamChange{record.before, record.after});
        if (record.part + 1 != record.parts) continue;
        if (record.after.courseId != NO_ID && changes.size() != record.parts) continue;
        play(record, changes);
        changes.clear();
    }
}

void History::record(ChangeKind kind, std::uint32_t userId, std::int64_t when, const DynamicArray<ExamChange>& changes,
                     std::uint32_t requestId) {
    ChangeRecord record;
    record.when = when;
    record.userId = userId;
    record.requestId = requestId;
    record.kind = kind;
    append(record, changes);
}

void History::recordImport(std::uint32_t userId, std::int64_t when, std::size_t courseCount) {
    ChangeRecord record;
    record.when = when;
    record.userId = userId;
    record.kind = ChangeKind::Import;
    record.courseCount = static_cast<std::uint32_t>(courseCount);
    append(record, DynamicArray<ExamChange>());
}

void History::append(ChangeRecord record, const DynamicArray<ExamChange>& changes) {
    if (changes.size() > 0xFFFF) throw std::length_error("too many changes in one action");
    record.number = nextNumber_++;
    record.parts = static_cast<std::uint16_t>(changes.empty() ? 1 : changes.size());
    for (; record.part < record.parts; ++record.part) {
        if (!changes.empty()) {
            record.before = changes[record.part].before;
            record.after = changes[record.part].after;
        }
        file_.append(record);
    }
    play(record, changes);
}

void History::play(const ChangeRecord& record, const DynamicArray<ExamChange>& changes) {
    Action action{record.number, record.when, record.userId, record.requestId, record.kind, static_cast<int>(changes.size()), NO_ID};
    if (!changes.empty()) action.courseId = changes[0].after.courseId;

    if (action.kind == ChangeKind::Import) {
        exams_ = DynamicArray<ExamRecord>(record.courseCount, ExamRecord());
        for (std::size_t i = 0; i < exams_.size(); ++i) exams_[i].courseId = static_cast<std::uint32_t>(i);
        undo_.clear();
        versions_.clear();
    }
    for (const ExamChange& change : changes) exams_[change.after.courseId] = change.after;

    if (action.kind == ChangeKind::Undo) {
        if (!undo_.empty()) undo_.pop();
    } else if (action.kind == ChangeKind::Publish) {
        versions_.pushBack(Version{nextVersion_++, action.when, action.userId, exams_});
        if (versions_.size() > VERSIONS_KEPT) versions_.popFront();
    } else if (!changes.empty()) {
        undo_.push(UndoStep{action, changes});
        undo_.keepNewest(config_.undoDepth);
    }
    actions_.push(action);
}
