// Tests for Config.
//
// Build from the project folder:
//   g++ -std=c++17 -O2 -Wall -Wextra -static backend/tests/config_tests.cpp backend/services/Config.cpp -o config_tests.exe
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <string>

#include "../models/RequestError.h"
#include "../services/Config.h"
#include "../storage/BinaryFile.h"

namespace fs = std::filesystem;
static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("  %s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

template <typename Action>
static std::string errorFrom(Action action) {
    try {
        action();
    } catch (const std::exception& error) {
        return error.what();
    }
    return "";
}

static bool same(const ConfigRecord& a, const ConfigRecord& b) { return std::memcmp(&a, &b, sizeof(a)) == 0; }

static void testValues() {
    std::printf("Values\n");
    ConfigRecord config;
    check(errorFrom([&] { checkConfig(config); }).empty(), "the default values are allowed");

    bool limits = true, unchanged = true;
    for (const Setting& setting : SETTINGS) {
        ConfigRecord changed;
        for (int value : {setting.min, setting.max}) {
            setValue(changed, setting.key, value);
            limits = limits && changed.*setting.field == value;
        }
        ConfigRecord before = changed;
        for (long long value : {setting.min - 1LL, setting.max + 1LL, setting.min + 65536LL})
            limits = limits && !errorFrom([&] { setValue(changed, setting.key, value); }).empty();
        unchanged = unchanged && same(before, changed);
    }
    check(limits, "every setting accepts its smallest and largest value, and nothing outside");
    check(unchanged, "a refused value changes nothing");
    check(errorFrom([&] { setValue(config, "slotsPerDay", 0); }) == "Slots per day must be from 1 to 5.",
          "the message names the setting and its limits");

    setValue(config, "registrationOpen", 0);
    setValue(config, "lockMode", 1);
    setValue(config, "firstExamStart", 1798790400);  // 1 January 2027, 08:00 UTC
    check(config.registrationOpen == 0 && config.lockMode == 1 && config.firstExamStart == 1798790400,
          "switches and the first exam can be set");
    check(!errorFrom([&] { setValue(config, "lockMode", 2); }).empty() &&
              !errorFrom([&] { setValue(config, "firstExamStart", 5); }).empty() &&
              !errorFrom([&] { setValue(config, "examdays", 5); }).empty(),
          "wrong switches, dates and names are refused");
}

static void testTogether() {
    std::printf("Rules between settings\n");
    ConfigRecord config;
    config.slotsPerDay = 4;
    config.slotHours = 6;
    config.slotGapMinutes = 0;
    check(errorFrom([&] { checkConfig(config); }).empty(), "4 slots of 6 hours fill the day exactly");
    config.slotGapMinutes = 1;
    check(errorFrom([&] { checkConfig(config); }) == "The slots of one day do not fit into 24 hours.",
          "slots that run past midnight are refused");

    ConfigRecord before, after;
    after.pollSeconds = 10;
    after.lockMode = 1;
    check(!needsNewTimetable(before, after), "a new polling interval does not affect the timetable");
    after.maxExamsPerDay = 1;
    check(needsNewTimetable(before, after), "a new daily limit needs a new timetable");
}

static void testFile(const fs::path& folder) {
    std::printf("File\n");
    check(same(loadConfig(folder), ConfigRecord()), "the first start uses the default values");
    ConfigRecord config;
    config.examDays = 10;
    config.freezeHours = 24;
    saveConfig(config, folder);
    config.examDays = 14;
    saveConfig(config, folder);
    check(same(loadConfig(folder), config), "the settings survive a restart");

    ConfigRecord wrong = config;
    wrong.studentsPerInvigilator = 0;
    check(!errorFrom([&] { saveConfig(wrong, folder); }).empty() && same(loadConfig(folder), config),
          "wrong settings are not saved");
    BinaryFile<ConfigRecord>(folder / "config.bin").update(0, wrong);
    check(errorFrom([&] { loadConfig(folder); }).find("config.bin is damaged") == 0, "a damaged file is reported");
}

int main() {
    fs::path folder = fs::temp_directory_path() / "examplan_config_tests";
    try {
        fs::remove_all(folder);
        testValues();
        testTogether();
        testFile(folder);
    } catch (const std::exception& error) {
        std::printf("  FAIL  stopped by an error: %s\n", error.what());
        ++failures;
    }
    fs::remove_all(folder);
    std::printf(failures == 0 ? "\nAll tests passed\n" : "\n%d checks FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
