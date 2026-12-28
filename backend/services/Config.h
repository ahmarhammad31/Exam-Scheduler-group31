#pragma once
#include <cstdint>
#include <filesystem>
#include <string>

#include "../models/Records.h"

// One number in the control panel, with the smallest and largest value that is allowed.
struct Setting {
    const char* key;    // name in the web API
    const char* label;  // shown to the admin, and used in error messages
    std::uint16_t ConfigRecord::*field;
    int min;
    int max;
    bool changesTimetable;  // the timetable has to be generated again to follow the new value
};

// The control panel page is built from this list, so a limit is written down only once.
inline constexpr Setting SETTINGS[] = {
    {"examDays", "Exam days", &ConfigRecord::examDays, 1, 30, true},
    {"slotsPerDay", "Slots per day", &ConfigRecord::slotsPerDay, 1, 5, true},
    {"slotHours", "Slot length in hours", &ConfigRecord::slotHours, 1, 6, true},
    {"slotGapMinutes", "Break between slots in minutes", &ConfigRecord::slotGapMinutes, 0, 240, false},
    {"maxExamsPerDay", "Exams per student per day", &ConfigRecord::maxExamsPerDay, 1, 5, true},
    {"roomUsagePercent", "Room usage in percent", &ConfigRecord::roomUsagePercent, 10, 100, true},
    {"studentsPerInvigilator", "Students per invigilator", &ConfigRecord::studentsPerInvigilator, 5, 200, true},
    {"maxDuties", "Duties per invigilator", &ConfigRecord::maxDuties, 1, 50, true},
    {"repairDepth", "Repair depth", &ConfigRecord::repairDepth, 0, 3, false},
    {"requestsPerTeacher", "Requests per teacher", &ConfigRecord::requestsPerTeacher, 0, 50, false},
    {"requestWindowHours", "Request window in hours", &ConfigRecord::requestWindowHours, 1, 168, false},
    {"freezeHours", "Freeze window in hours", &ConfigRecord::freezeHours, 0, 336, false},
    {"undoDepth", "Undo depth", &ConfigRecord::undoDepth, 1, 100, false},
    {"pollSeconds", "Polling interval in seconds", &ConfigRecord::pollSeconds, 2, 60, false},
};

// Changes one value by its key. Besides SETTINGS there are registrationOpen and lockMode (0 or 1) and
// firstExamStart (Unix time in seconds, 0 if not set). Throws RequestError if the key is unknown or
// the value is not allowed.
void setValue(ConfigRecord& config, const std::string& key, std::int64_t value);

// Checks everything, also that the slots of one day fit into 24 hours. Throws RequestError.
void checkConfig(const ConfigRecord& config);

// True if a new value only takes effect in the timetable after generating it again.
bool needsNewTimetable(const ConfigRecord& before, const ConfigRecord& after);

// Reads config.bin. Before the first save it returns the default values.
ConfigRecord loadConfig(const std::filesystem::path& folder);

// Checks and writes the settings. To change them while the server runs, use a job: make a copy, call
// setValue on it for each change, save it, and only then replace the settings in memory.
void saveConfig(const ConfigRecord& config, const std::filesystem::path& folder);
