#include "Requests.h"

#include "../ds/MinHeap.h"
#include "../models/RequestError.h"

namespace {

constexpr std::size_t EXPECTED_REQUESTS = 5000;

struct Waiting {
    int time = 0;  // day * 256 + slot
    std::uint32_t id = 0;
    bool operator<(const Waiting& other) const { return time != other.time ? time < other.time : id < other.id; }
};

}  // namespace

Requests::Requests(const std::filesystem::path& folder, const ConfigRecord& config)
    : config_(config), file_(folder / "requests.bin"), seen_(EXPECTED_REQUESTS) {
    requests_ = file_.readAll();
    for (const RequestRecord& request : requests_) seen_.add(keyOf(request));
}

std::uint32_t Requests::submit(std::uint32_t teacherId, std::uint32_t courseId, int day, int slot, const std::string& reason,
                               const Dataset& data, const Scheduler& scheduler, std::int64_t now) {
    if (courseId >= data.courses.size()) throw RequestError(400, "This course does not exist.");
    if (teacherId == NO_ID || data.courses[courseId].teacherId != teacherId)
        throw RequestError(403, "You can only ask to move your own exams.");
    const ExamRecord& exam = scheduler.exams()[courseId];
    if (exam.day == NOT_PLACED) throw RequestError(409, "This exam has no slot yet.");
    if (day < 0 || day >= config_.examDays || slot < 0 || slot >= config_.slotsPerDay)
        throw RequestError(400, "This slot is not in the exam period.");
    if (exam.day == day && exam.slot == slot) throw RequestError(409, "The exam is already in this slot.");
    if (scheduler.isFrozen(exam, now))
        throw RequestError(409, "This exam starts in less than " + std::to_string(config_.freezeHours) + " hours, so it cannot change.");

    RequestRecord request;
    request.createdAt = now;
    request.id = static_cast<std::uint32_t>(requests_.size());
    request.courseId = courseId;
    request.teacherId = teacherId;
    request.oldDay = exam.day;
    request.oldSlot = exam.slot;
    request.newDay = static_cast<std::uint8_t>(day);
    request.newSlot = static_cast<std::uint8_t>(slot);
    if (reason.empty()) throw RequestError(400, "Please give a reason.");
    if (!setText(request.reason, reason)) throw RequestError(400, "The reason is too long (at most 63 characters).");

    // The Bloom filter answers "never seen" at once. Only a "maybe" needs a look at the real requests.
    if (seen_.mayContain(keyOf(request)))
        for (const RequestRecord& other : requests_)
            if (other.status == RequestStatus::Waiting && keyOf(other) == keyOf(request))
                throw RequestError(409, "You have already sent this request.");

    int recent = 0;
    std::int64_t windowStart = now - config_.requestWindowHours * std::int64_t{3600};
    for (const RequestRecord& other : requests_)
        if (other.teacherId == teacherId && other.createdAt > windowStart) ++recent;
    if (recent >= config_.requestsPerTeacher)
        throw RequestError(429, "You can send " + std::to_string(config_.requestsPerTeacher) + " requests in " +
                                    std::to_string(config_.requestWindowHours) + " hours. Please try again later.");

    file_.append(request);
    requests_.push(request);
    seen_.add(keyOf(request));
    return request.id;
}

const RequestRecord& Requests::waiting(std::uint32_t id) const {
    if (id >= requests_.size()) throw RequestError(400, "This request does not exist.");
    if (requests_[id].status != RequestStatus::Waiting) throw RequestError(409, "This request has already been decided.");
    return requests_[id];
}

void Requests::decide(std::uint32_t id, RequestStatus status, const std::string& answer) {
    RequestRecord request = requests_[id];
    request.status = status;
    if (!setText(request.answer, answer)) throw RequestError(400, "The answer is too long (at most 127 characters).");
    file_.update(id, request);
    requests_[id] = request;
}

DynamicArray<std::uint32_t> Requests::queue(const DynamicArray<ExamRecord>& exams) const {
    MinHeap<Waiting> heap;
    for (const RequestRecord& request : requests_)
        if (request.status == RequestStatus::Waiting)
            heap.push(Waiting{exams[request.courseId].day * 256 + exams[request.courseId].slot, request.id});
    DynamicArray<std::uint32_t> ids;
    while (!heap.empty()) ids.push(heap.pop().id);
    return ids;
}

void Requests::removeAll() {
    file_.replaceAll(DynamicArray<RequestRecord>());
    requests_.clear();
}

std::string Requests::keyOf(const RequestRecord& request) {
    return std::to_string(request.teacherId) + "|" + std::to_string(request.courseId) + "|" + std::to_string(request.newDay) +
           "|" + std::to_string(request.newSlot);
}
