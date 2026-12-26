// Tests for BinaryFile.
//
// Build from the project folder:
//   g++ -std=c++17 -O2 -Wall -Wextra -static backend/tests/storage_tests.cpp -o storage_tests.exe
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string>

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

static bool has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

static CourseRecord course(std::uint32_t id) {
    CourseRecord record;
    record.id = id;
    setText(record.code, "CS-" + std::to_string(id));
    return record;
}

static void runTests(const fs::path& folder) {
    fs::path path = folder / "data" / "courses.bin";
    {
        BinaryFile<CourseRecord> file(path);
        check(file.count() == 0 && fs::file_size(path) == 16, "a new file holds only the header");
        check(file.readAll().empty(), "readAll on an empty file is fine");
        for (std::uint32_t i = 0; i < 150; ++i) file.append(course(i));
        check(fs::file_size(path) == 16 + 150 * 104, "150 courses take 16 + 150 * 104 bytes");
        CourseRecord changed = file.read(7);
        changed.enrolledCount = 120;
        file.update(7, changed);
        check(!errorFrom([&] { file.read(150); }).empty(), "a record that does not exist is refused");
        check(file.read(149).id == 149, "the file still works after an error");
    }
    {
        BinaryFile<CourseRecord> file(path);
        check(file.count() == 150 && file.read(7).enrolledCount == 120, "data is back after a restart");
        check(std::string(file.read(6).code) == "CS-6" && std::string(file.read(8).code) == "CS-8",
              "an update leaves its neighbours alone");
        DynamicArray<CourseRecord> all = file.readAll();
        bool right = all.size() == 150;
        for (std::uint32_t i = 0; i < all.size(); ++i) right = right && all[i].id == i;
        check(right, "readAll returns every record in order");
    }
    {
        // A crash after writing a record but before writing the new count.
        std::ofstream(path, std::ios::binary | std::ios::app).write("half a record", 13);
        BinaryFile<CourseRecord> file(path);
        check(file.count() == 150 && file.append(course(150)) == 150 && file.read(150).id == 150,
              "leftover bytes from a crash are ignored and overwritten");
        DynamicArray<CourseRecord> two;
        two.push(course(1));
        two.push(course(2));
        file.replaceAll(two);
        file.append(course(3));
        check(file.count() == 3 && file.read(0).id == 1 && file.read(2).id == 3 &&
                  fs::file_size(path) == 16 + 3 * 104,
              "replaceAll swaps the content and the file stays usable");
        check(!fs::exists(path.string() + ".tmp"), "no temporary file is left behind");
    }
    check(has(errorFrom([&] { BinaryFile<RoomRecord> wrong(path); }), "different version"),
          "opening with the wrong record type is refused");
    fs::resize_file(path, 16 + 2 * 104 + 50);
    check(has(errorFrom([&] { BinaryFile<CourseRecord> cut(path); }), "cut short"), "a cut file is refused");
    fs::path text = folder / "notes.txt";
    std::ofstream(text) << "this is only a text file";
    check(has(errorFrom([&] { BinaryFile<CourseRecord> other(text); }), "not an ExamPlan file"),
          "a file from another program is refused");
}

int main() {
    std::printf("BinaryFile\n");
    fs::path folder = fs::temp_directory_path() / "examplan_storage_tests";
    fs::remove_all(folder);
    fs::create_directories(folder);
    std::string error = errorFrom([&] { runTests(folder); });
    check(error.empty(), error.empty() ? "no unexpected error" : error.c_str());
    fs::remove_all(folder);
    std::printf(failures == 0 ? "\nAll tests passed\n" : "\n%d checks FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
