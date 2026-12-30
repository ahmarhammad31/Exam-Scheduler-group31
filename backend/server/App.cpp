#include "App.h"

#include <cstring>
#include <ctime>
#include <utility>

#include "../models/RequestError.h"

namespace {

bool sameExam(const ExamRecord& a, const ExamRecord& b) { return std::memcmp(&a, &b, sizeof(ExamRecord)) == 0; }

}  // namespace

App::App(const std::filesystem::path& folder)
    : folder_(folder),
      data(loadDataset(folder)),
      config(loadConfig(folder)),
      scheduler(std::make_unique<Scheduler>(data, config)),
      index(std::make_unique<Index>(data, folder)),
      history(folder, config),
      requests(folder, config),
      archive(folder),
      revision(static_cast<std::uint32_t>(now())),
      auth(data, config, worker, folder) {
    // The log is written before schedule.bin, so after a crash the log is the one that is right.
    scheduler->load(folder);
    bool same = history.exams().size() == scheduler->exams().size();
    for (std::size_t i = 0; same && i < history.exams().size(); ++i) same = sameExam(history.exams()[i], scheduler->exams()[i]);
    if (same) return;
    if (!history.exams().empty() && scheduler->replaceAll(history.exams())) scheduler->save(folder);
    else history.recordImport(NO_ID, now(), data.courses.size());  // the log belongs to older data
}

std::int64_t App::now() { return static_cast<std::int64_t>(std::time(nullptr)); }

const Version* App::published() const {
    const auto* newest = history.versions().last();
    return newest ? &newest->value : nullptr;
}

int App::unpublishedChanges() const {
    const Version* version = published();
    int changes = 0;
    for (const ExamRecord& exam : scheduler->exams()) {
        bool known = version && exam.courseId < version->exams.size();
        if (known ? !sameExam(exam, version->exams[exam.courseId]) : exam.day != NOT_PLACED) ++changes;
    }
    return changes;
}

void App::change(const std::function<void()>& job) {
    if (!worker.run([&] {
            job();
            ++revision;
        }))
        throw RequestError(503, "The server is busy, please try again.");
}

void App::checkNotFrozen(const ExamRecord& exam) const {
    if (scheduler->isFrozen(exam, now()))
        throw RequestError(409, std::string(data.courses[exam.courseId].code) + " starts in less than " +
                                    std::to_string(config.freezeHours) + " hours, so the timetable cannot change like this.");
}

// New data may only arrive before the freeze window begins, or after the last exam is over.
void App::checkNoExamsRunning() const {
    bool frozen = false, ahead = false;
    for (const ExamRecord& exam : scheduler->exams()) {
        frozen = frozen || scheduler->isFrozen(exam, now());
        ahead = ahead || (exam.day != NOT_PLACED && scheduler->startOf(exam.day, exam.slot) + config.slotHours * 3600 > now());
    }
    if (frozen && ahead) throw RequestError(409, "The exams are about to start or are running, so the data cannot be replaced.");
}

// Writes the differences to the log and then uses them. `exams` may be the whole timetable or a part.
void App::replaceExams(ChangeKind kind, std::uint32_t userId, const DynamicArray<ExamRecord>& exams, std::uint32_t requestId) {
    DynamicArray<ExamChange> changes;
    DynamicArray<ExamRecord> next;
    for (const ExamRecord& exam : exams) {
        const ExamRecord& before = scheduler->exams()[exam.courseId];
        if (sameExam(before, exam)) continue;
        changes.push(ExamChange{before, exam});
        next.push(exam);
    }
    history.record(kind, userId, now(), changes, requestId);
    scheduler->apply(next);
    scheduler->save(folder_);
}

void App::generate(std::uint32_t userId) {
    change([&] {
        if (data.courses.empty()) throw RequestError(409, "Please import the data first.");
        for (const ExamRecord& exam : scheduler->exams()) checkNotFrozen(exam);
        // A second scheduler works on copies, so the old timetable is still there if something fails.
        Dataset copy = data;
        Scheduler next(copy, config);
        next.generate(now());
        replaceExams(ChangeKind::Generate, userId, next.exams());
    });
}

MovePlan App::move(std::uint32_t userId, std::uint32_t courseId, int day, int slot) {
    MovePlan plan;
    change([&] {
        if (courseId >= data.courses.size()) throw RequestError(400, "This course does not exist.");
        plan = scheduler->planMove(courseId, day, slot, now());
        if (!plan.ok()) throw RequestError(409, plan.problem);
        replaceExams(ChangeKind::Move, userId, plan.changes);
    });
    return plan;
}

void App::undo(std::uint32_t userId) {
    change([&] {
        if (history.undoSteps().empty()) throw RequestError(409, "There is nothing to undo.");
        const UndoStep& step = history.undoSteps().top();
        std::uint32_t requestId = step.action.requestId;
        DynamicArray<ExamRecord> old;
        for (const ExamChange& one : step.changes) {
            checkNotFrozen(one.before);
            checkNotFrozen(one.after);
            old.push(one.before);
        }
        replaceExams(ChangeKind::Undo, userId, old, requestId);
        if (requestId != NO_ID) requests.decide(requestId, RequestStatus::Undone, "The admin took this change back.");
    });
}

std::uint32_t App::publish(std::uint32_t userId) {
    std::uint32_t number = 0;
    change([&] {
        if (unpublishedChanges() == 0) throw RequestError(409, "There is nothing new to publish.");
        history.record(ChangeKind::Publish, userId, now());
        number = published()->number;
    });
    return number;
}

void App::restoreVersion(std::uint32_t userId, std::uint32_t number) {
    change([&] {
        const auto* node = history.versions().last();
        while (node && node->value.number != number) node = node->previous;
        if (!node) throw RequestError(404, "This version does not exist.");
        DynamicArray<ExamRecord> exams = node->value.exams;
        bool differs = false;
        for (const ExamRecord& exam : exams) {
            if (sameExam(exam, scheduler->exams()[exam.courseId])) continue;
            differs = true;
            checkNotFrozen(exam);
            checkNotFrozen(scheduler->exams()[exam.courseId]);
        }
        if (!differs) throw RequestError(409, "The timetable is already the same as this version.");
        replaceExams(ChangeKind::Restore, userId, exams);
    });
}

std::uint32_t App::submitRequest(std::uint32_t teacherId, std::uint32_t courseId, int day, int slot, const std::string& reason) {
    std::uint32_t id = NO_ID;
    change([&] { id = requests.submit(teacherId, courseId, day, slot, reason, data, *scheduler, now()); });
    return id;
}

RequestRecord App::approve(std::uint32_t userId, std::uint32_t requestId) {
    RequestRecord result;
    change([&] {
        RequestRecord request = requests.waiting(requestId);
        MovePlan plan = scheduler->planMove(request.courseId, request.newDay, request.newSlot, now());
        if (plan.ok()) {
            replaceExams(ChangeKind::Move, userId, plan.changes, requestId);
            requests.decide(requestId, RequestStatus::Approved, "The exam was moved.");
        } else {
            requests.decide(requestId, RequestStatus::Rejected, plan.problem);
        }
        result = requests.all()[requestId];
    });
    return result;
}

void App::reject(std::uint32_t, std::uint32_t requestId, const std::string& answer) {
    if (answer.empty()) throw RequestError(400, "Please give a reason.");
    change([&] {
        requests.waiting(requestId);
        requests.decide(requestId, RequestStatus::Rejected, answer);
    });
}

void App::changeSettings(std::uint32_t userId, const std::function<void(ConfigRecord&)>& edit) {
    change([&] {
        ConfigRecord next = config;
        edit(next);
        saveConfig(next, folder_);
        config = next;
        history.record(ChangeKind::Settings, userId, now());
    });
}

// The log comes first: if the server stops in the middle, it already knows that the old timetable is gone.
void App::replaceData(std::uint32_t userId, Dataset next) {
    sortEnrolments(next.enrolments);
    history.recordImport(userId, now(), next.courses.size());
    requests.removeAll();
    saveDataset(next, folder_);
    index.reset();
    scheduler.reset();
    data = std::move(next);
    scheduler = std::make_unique<Scheduler>(data, config);
    scheduler->save(folder_);
    index = std::make_unique<Index>(data, folder_);
    auth.linkPeople();
}

void App::importData(std::uint32_t userId, Dataset next) {
    change([&] {
        checkNoExamsRunning();
        replaceData(userId, std::move(next));
    });
}

ArchiveRecord App::archiveSemester(std::uint32_t userId, const std::string& name) {
    if (name.empty() || name.size() >= sizeof(ArchiveRecord::name))
        throw RequestError(400, "The name must have 1 to 47 characters.");
    ArchiveRecord entry;
    change([&] {
        if (data.courses.empty()) throw RequestError(409, "There is no data to archive.");
        for (const ArchiveRecord& other : archive.list())
            if (name == other.name) throw RequestError(409, "There is already an archive with this name.");
        entry = archive.add(name, Semester{data, config, scheduler->exams()}, now());
        history.record(ChangeKind::Archive, userId, now());
    });
    return entry;
}

void App::restoreSemester(std::uint32_t userId, std::uint32_t archiveId) {
    change([&] {
        if (archiveId >= archive.list().size()) throw RequestError(404, "This archive does not exist.");
        Semester semester = archive.read(archiveId);
        checkNoExamsRunning();
        ConfigRecord next = semester.config;
        next.registrationOpen = config.registrationOpen;  // these two are about today, not about the semester
        next.lockMode = config.lockMode;
        saveConfig(next, folder_);
        config = next;
        replaceData(userId, std::move(semester.data));
        replaceExams(ChangeKind::Restore, userId, semester.exams);
    });
}
