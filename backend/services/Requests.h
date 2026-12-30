#pragma once
#include <cstdint>
#include <filesystem>
#include <string>

#include "../ds/BloomFilter.h"
#include "../ds/DynamicArray.h"
#include "../models/Records.h"
#include "../storage/BinaryFile.h"
#include "Scheduler.h"

// The teachers' requests to move an exam (requests.bin). Only the worker thread may change them.
// Functions throw RequestError if the request cannot be done.
class Requests {
public:
    Requests(const std::filesystem::path& folder, const ConfigRecord& config);

    // Checks that it is the teacher's own exam, the freeze window, duplicates and the limit per teacher.
    // Whether the new slot works is checked when the admin approves it. Returns the id.
    std::uint32_t submit(std::uint32_t teacherId, std::uint32_t courseId, int day, int slot, const std::string& reason,
                         const Dataset& data, const Scheduler& scheduler, std::int64_t now);

    // The request, if it is still waiting. Otherwise it throws 409.
    const RequestRecord& waiting(std::uint32_t id) const;

    // Saves the decision with its reason, which the teacher sees.
    void decide(std::uint32_t id, RequestStatus status, const std::string& answer);

    // Waiting requests, the one whose exam starts first at the front (min-heap). O(n log n)
    DynamicArray<std::uint32_t> queue(const DynamicArray<ExamRecord>& exams) const;

    const DynamicArray<RequestRecord>& all() const { return requests_; }  // all()[id]

    void removeAll();  // after an import, because the ids of the courses are new

private:
    static std::string keyOf(const RequestRecord& request);

    const ConfigRecord& config_;
    BinaryFile<RequestRecord> file_;
    DynamicArray<RequestRecord> requests_;
    BloomFilter seen_;
};
