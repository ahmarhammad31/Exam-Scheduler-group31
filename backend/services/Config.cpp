#include "Config.h"

#include <stdexcept>

#include "../models/RequestError.h"
#include "../storage/BinaryFile.h"

namespace {

constexpr std::int64_t YEAR_2020 = 1577836800, YEAR_2100 = 4102444800;

// Checked before the value is stored, because 65537 would silently become 1 in a 16-bit field.
void checkRange(const std::string& label, std::int64_t value, std::int64_t min, std::int64_t max) {
    if (value < min || value > max)
        throw RequestError(400, label + " must be from " + std::to_string(min) + " to " + std::to_string(max) + ".");
}

void checkStart(std::int64_t value) {
    if (value != 0 && (value < YEAR_2020 || value >= YEAR_2100))
        throw RequestError(400, "The first exam must be between the years 2020 and 2100.");
}

}  // namespace

void setValue(ConfigRecord& config, const std::string& key, std::int64_t value) {
    for (const Setting& setting : SETTINGS) {
        if (key != setting.key) continue;
        checkRange(setting.label, value, setting.min, setting.max);
        config.*setting.field = static_cast<std::uint16_t>(value);
        return;
    }
    if (key == "registrationOpen") {
        checkRange("Registration", value, 0, 1);
        config.registrationOpen = static_cast<std::uint8_t>(value);
    } else if (key == "lockMode") {
        checkRange("Lock mode", value, 0, 1);
        config.lockMode = static_cast<std::uint8_t>(value);
    } else if (key == "firstExamStart") {
        checkStart(value);
        config.firstExamStart = value;
    } else {
        throw RequestError(400, "There is no setting called " + key + ".");
    }
}

void checkConfig(const ConfigRecord& config) {
    for (const Setting& setting : SETTINGS)
        checkRange(setting.label, config.*setting.field, setting.min, setting.max);
    checkRange("Registration", config.registrationOpen, 0, 1);
    checkRange("Lock mode", config.lockMode, 0, 1);
    checkStart(config.firstExamStart);

    int minutes = config.slotsPerDay * config.slotHours * 60 + (config.slotsPerDay - 1) * config.slotGapMinutes;
    if (minutes > 24 * 60) throw RequestError(400, "The slots of one day do not fit into 24 hours.");
}

bool needsNewTimetable(const ConfigRecord& before, const ConfigRecord& after) {
    for (const Setting& setting : SETTINGS)
        if (setting.changesTimetable && before.*setting.field != after.*setting.field) return true;
    return false;
}

ConfigRecord loadConfig(const std::filesystem::path& folder) {
    BinaryFile<ConfigRecord> file(folder / "config.bin");
    if (file.count() == 0) return ConfigRecord();
    ConfigRecord config = file.read(0);
    try {
        checkConfig(config);
    } catch (const RequestError& error) {
        throw std::runtime_error(std::string("config.bin is damaged: ") + error.what());
    }
    return config;
}

void saveConfig(const ConfigRecord& config, const std::filesystem::path& folder) {
    checkConfig(config);
    BinaryFile<ConfigRecord>(folder / "config.bin").replaceAll(DynamicArray<ConfigRecord>(1, config));
}
