#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

#include "../services/Auth.h"
#include "../services/Config.h"
#include "../services/History.h"
#include "../services/Import.h"
#include "../services/Index.h"
#include "../services/Requests.h"
#include "../services/Scheduler.h"
#include "../storage/Archive.h"
#include "Worker.h"

// Holds all parts of ExamPlan together. Everything is rebuilt from the data folder at start-up.
//
// To read:   auto lock = app.worker.read();  then use the members below.
// To change: call one of the functions. Each one is a job for the worker, so the changes happen one
//            after another. Do not hold the read lock then. They throw RequestError if it is not possible.
class App {
public:
    explicit App(const std::filesystem::path& folder);

    void generate(std::uint32_t userId);
    MovePlan move(std::uint32_t userId, std::uint32_t courseId, int day, int slot);
    void undo(std::uint32_t userId);
    std::uint32_t publish(std::uint32_t userId);  // returns the number of the new version
    void restoreVersion(std::uint32_t userId, std::uint32_t number);

    std::uint32_t submitRequest(std::uint32_t teacherId, std::uint32_t courseId, int day, int slot, const std::string& reason);
    // Moves the exam, or rejects the request with the reason why it cannot move. Returns the request.
    RequestRecord approve(std::uint32_t userId, std::uint32_t requestId);
    void reject(std::uint32_t userId, std::uint32_t requestId, const std::string& answer);

    // `change` edits a copy of the settings. They are checked and saved before they are used.
    void changeSettings(std::uint32_t userId, const std::function<void(ConfigRecord&)>& change);

    // Replaces all data. The timetable, the requests and the versions start empty again.
    void importData(std::uint32_t userId, Dataset data);
    ArchiveRecord archiveSemester(std::uint32_t userId, const std::string& name);
    void restoreSemester(std::uint32_t userId, std::uint32_t archiveId);

    // Helpers for reading. The caller holds the read lock.
    const Version* published() const;  // nullptr if nothing has been published
    int unpublishedChanges() const;    // exams that differ from the published version
    static std::int64_t now();

private:
    std::filesystem::path folder_;

public:
    Dataset data;
    ConfigRecord config;
    std::unique_ptr<Scheduler> scheduler;  // new after every import
    std::unique_ptr<Index> index;          // new after every import
    History history;
    Requests requests;
    Archive archive;
    std::atomic<std::uint32_t> revision;  // goes up with every change, so browsers know when to load again
    Worker worker;
    Auth auth;

private:
    void change(const std::function<void()>& job);
    void replaceExams(ChangeKind kind, std::uint32_t userId, const DynamicArray<ExamRecord>& exams,
                      std::uint32_t requestId = NO_ID);
    void replaceData(std::uint32_t userId, Dataset next);
    void checkNotFrozen(const ExamRecord& exam) const;
    void checkNoExamsRunning() const;
};
