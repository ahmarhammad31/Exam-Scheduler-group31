#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <type_traits>

constexpr std::uint32_t NO_ID = 0xFFFFFFFF;
constexpr std::uint8_t NOT_PLACED = 255;
constexpr int MAX_ROOMS_PER_EXAM = 8;
constexpr int MAX_INVIGILATORS_PER_ROOM = 6;

enum class Role : std::uint8_t { Admin, Teacher, Student };
enum class UserStatus : std::uint8_t { Active, Disabled };
enum class RequestStatus : std::uint8_t { Waiting, Approved, Rejected, Undone };

struct FileHeader {
    char magic[4] = {'E', 'X', 'P', 'L'};
    std::uint16_t version = 1;
    std::uint16_t recordSize = 0;
    std::uint32_t recordCount = 0;
    std::uint32_t reserved = 0;
};

struct UserRecord {
    std::uint32_t id = NO_ID;
    Role role = Role::Student;
    UserStatus status = UserStatus::Active;
    std::uint16_t reserved = 0;
    std::uint32_t personId = NO_ID;  // student or invigilator id
    char username[32] = {};
    std::uint8_t salt[16] = {};
    std::uint8_t passwordHash[32] = {};
};

struct StudentRecord {
    std::uint32_t id = NO_ID;
    char rollNo[16] = {};
    char name[48] = {};
    char programme[16] = {};
};

struct InvigilatorRecord {  // every teacher is also an invigilator
    std::uint32_t id = NO_ID;
    char name[48] = {};
    char department[16] = {};
    std::uint16_t dutyCount = 0;
    std::uint16_t reserved = 0;
};

struct CourseRecord {
    std::uint32_t id = NO_ID;
    std::uint32_t teacherId = NO_ID;  // InvigilatorRecord id
    std::uint16_t enrolledCount = 0;
    std::uint16_t durationMinutes = 180;
    char code[12] = {};
    char name[48] = {};
    char department[16] = {};
    char programme[16] = {};
};

struct EnrolmentRecord {
    std::uint32_t studentId = NO_ID;
    std::uint32_t courseId = NO_ID;
};

struct RoomRecord {
    std::uint32_t id = NO_ID;
    std::uint16_t capacity = 0;
    std::uint16_t reserved = 0;
    char name[16] = {};
    char building[24] = {};
};

struct RoomAssignment {  // one room used by one exam
    std::uint32_t roomId = NO_ID;
    std::uint16_t seatsUsed = 0;
    std::uint8_t invigilatorCount = 0;
    std::uint8_t reserved = 0;
    std::uint32_t invigilatorIds[MAX_INVIGILATORS_PER_ROOM] = {};
};

struct ExamRecord {
    std::uint32_t courseId = NO_ID;
    std::uint8_t day = NOT_PLACED;
    std::uint8_t slot = NOT_PLACED;
    std::uint8_t roomCount = 0;
    std::uint8_t reserved = 0;
    RoomAssignment rooms[MAX_ROOMS_PER_EXAM];
};

struct RequestRecord {
    std::int64_t createdAt = 0;  // Unix time in seconds
    std::uint32_t id = NO_ID;
    std::uint32_t courseId = NO_ID;
    std::uint32_t teacherId = NO_ID;
    RequestStatus status = RequestStatus::Waiting;
    std::uint8_t oldDay = NOT_PLACED;
    std::uint8_t oldSlot = NOT_PLACED;
    std::uint8_t newDay = NOT_PLACED;
    std::uint8_t newSlot = NOT_PLACED;
    std::uint8_t reserved[7] = {};
    char reason[64] = {};   // written by the teacher
    char answer[128] = {};  // why it was approved or rejected
};

enum class ChangeKind : std::uint8_t { Import, Generate, Move, Undo, Publish, Restore, Settings, Archive };

// One exam before and after a change. history.log is a list of these and is never rewritten.
// An action that changes many exams writes one record for each: part 0, 1, 2 ... of `parts`.
struct ChangeRecord {
    std::int64_t when = 0;  // Unix time in seconds
    std::uint32_t number = 0;  // the same for all parts of one action
    std::uint32_t userId = NO_ID;
    std::uint32_t requestId = NO_ID;  // the request that was approved, if there was one
    std::uint16_t part = 0;
    std::uint16_t parts = 1;
    ChangeKind kind = ChangeKind::Import;
    std::uint8_t reserved[3] = {};
    std::uint32_t courseCount = 0;  // only for an Import: how many exams the new timetable has
    ExamRecord before;  // courseId is NO_ID if the action changed no exam, for example a publish
    ExamRecord after;
};

struct ArchiveRecord {  // where one semester is inside archive.huf
    std::uint64_t offset = 0;
    std::uint64_t checksum = 0;
    std::int64_t createdAt = 0;
    std::uint32_t compressedSize = 0;
    std::uint32_t originalSize = 0;
    char name[48] = {};
};

struct IndexRecord {  // where the enrolments of one student are inside enrolments.bin
    std::uint64_t offset = 0;
    std::uint32_t studentId = NO_ID;
    std::uint32_t count = 0;
};

struct ConfigRecord {
    std::int64_t firstExamStart = 0;  // Unix time of day 1, slot 1
    std::uint16_t examDays = 12;
    std::uint16_t slotsPerDay = 3;
    std::uint16_t slotHours = 3;
    std::uint16_t slotGapMinutes = 60;
    std::uint16_t maxExamsPerDay = 2;
    std::uint16_t roomUsagePercent = 85;
    std::uint16_t studentsPerInvigilator = 35;
    std::uint16_t maxDuties = 6;
    std::uint16_t repairDepth = 2;
    std::uint16_t requestsPerTeacher = 3;
    std::uint16_t requestWindowHours = 24;
    std::uint16_t freezeHours = 48;
    std::uint16_t undoDepth = 20;
    std::uint16_t pollSeconds = 5;
    std::uint8_t registrationOpen = 1;
    std::uint8_t lockMode = 0;
    std::uint8_t reserved[2] = {};
};

// Returns false if the text does not fit, so nothing is cut silently.
template <std::size_t N>
bool setText(char (&field)[N], const std::string& text) {
    if (text.size() >= N) return false;
    std::memset(field, 0, N);
    std::memcpy(field, text.data(), text.size());
    return true;
}

template <typename T, std::size_t Size>
constexpr bool validRecord = std::is_trivially_copyable_v<T> && sizeof(T) == Size;

static_assert(validRecord<FileHeader, 16>);
static_assert(validRecord<UserRecord, 92>);
static_assert(validRecord<StudentRecord, 84>);
static_assert(validRecord<InvigilatorRecord, 72>);
static_assert(validRecord<CourseRecord, 104>);
static_assert(validRecord<EnrolmentRecord, 8>);
static_assert(validRecord<RoomRecord, 48>);
static_assert(validRecord<RoomAssignment, 32>);
static_assert(validRecord<ExamRecord, 264>);
static_assert(validRecord<RequestRecord, 224>);
static_assert(validRecord<ChangeRecord, 560>);
static_assert(validRecord<ArchiveRecord, 80>);
static_assert(validRecord<IndexRecord, 16>);
static_assert(validRecord<ConfigRecord, 40>);
