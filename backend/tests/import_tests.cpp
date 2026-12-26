// Tests for Import and Dataset.
//
// Build from the project folder:
//   g++ -std=c++17 -O2 -Wall -Wextra -static backend/tests/import_tests.cpp backend/services/Import.cpp -o import_tests.exe
// Give it the sample data folder to also test at full size:
//   ./import_tests.exe sample_data
#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "../services/Import.h"

namespace fs = std::filesystem;
static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("  %s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

static ImportFiles goodFiles() {
    ImportFiles files;
    files.rooms = "name,building,capacity\nHall 1,Main Block,200\nAB 1,Academic Block,120\n";
    files.invigilators = "name,department\nAli Khan,CS\nSara Malik,EE\n";
    files.students = "roll_no,name,programme\nBSCS25001,Omar Raza,BSCS\nBSCS25002,Hira Butt,BSCS\n";
    files.courses =
        "code,name,department,programme,teacher,duration_minutes\n"
        "CS-201,Data Structures,CS,BSCS,Ali Khan,180\nEE-101,Circuits,EE,BSEE,Sara Malik,120\n";
    files.enrolments = "roll_no,course_code\nBSCS25001,CS-201\nBSCS25001,EE-101\nBSCS25002,CS-201\n";
    return files;
}

static bool firstErrorIs(const ImportFiles& files, const char* expected) {
    ImportResult result = importCsv(files);
    if (!result.ok() && result.errors[0] == expected) return true;
    std::printf("        got: %s\n", result.ok() ? "no error" : result.errors[0].c_str());
    return false;
}

static void testGoodFiles() {
    std::printf("Good files\n");
    ImportResult result = importCsv(goodFiles());
    const Dataset& data = result.data;
    check(result.ok() && data.rooms.size() == 2 && data.enrolments.size() == 3, "reads all rows");
    check(data.courses[1].teacherId == 1 && data.courses[0].enrolledCount == 2 && data.courses[1].id == 1,
          "links teachers and counts students");

    ImportFiles excel = goodFiles();
    excel.rooms = "\xEF\xBB\xBFName, Building ,Capacity\r\n\r\n\"Hall 1, East\",\"The \"\"Old\"\" Block\",200\r\n";
    excel.enrolments = "roll_no,course_code\n bscs25001 , cs-201 ";
    ImportResult fromExcel = importCsv(excel);
    check(fromExcel.ok() && std::string(fromExcel.data.rooms[0].name) == "Hall 1, East" &&
              std::string(fromExcel.data.rooms[0].building) == "The \"Old\" Block",
          "reads files saved by Excel");
    check(fromExcel.ok() && fromExcel.data.enrolments.size() == 1, "ignores case and spaces in codes");
}

static void testBadFiles() {
    std::printf("Bad files\n");
    ImportFiles files = goodFiles();
    files.enrolments += "BSCS25002,CS-999\n";
    check(firstErrorIs(files, "enrolments.csv line 5: unknown course CS-999"), "unknown course");
    files = goodFiles();
    files.enrolments += "BSCS99999,CS-201\n";
    check(firstErrorIs(files, "enrolments.csv line 5: unknown student BSCS99999"), "unknown student");
    files = goodFiles();
    files.enrolments += "BSCS25001,CS-201\n";
    check(firstErrorIs(files, "enrolments.csv line 5: BSCS25001 is already enrolled in CS-201"), "repeated enrolment");
    files = goodFiles();
    files.courses += "CS-301,Algorithms,CS,BSCS,Nobody,180\n";
    check(firstErrorIs(files, "courses.csv line 4: unknown teacher Nobody"), "unknown teacher");
    files = goodFiles();
    files.courses += "cs-201,Again,CS,BSCS,Ali Khan,180\n";
    check(firstErrorIs(files, "courses.csv line 4: CS-201 is listed twice"), "repeated course code");
    files = goodFiles();
    files.invigilators += "Ali Khan,EE\n";
    check(firstErrorIs(files, "invigilators.csv line 4: Ali Khan is listed twice"), "two teachers with one name");
    files = goodFiles();
    files.rooms += "AB 2,Academic Block,-5\n";
    check(firstErrorIs(files, "rooms.csv line 4: the capacity must be a whole number from 1 to 5000"), "bad capacity");
    files = goodFiles();
    files.rooms += "A very long room name,Main,50\n";
    check(firstErrorIs(files, "rooms.csv line 4: the name is longer than 15 characters"), "name too long");
    files = goodFiles();
    files.rooms += ",Main,50\n";
    check(firstErrorIs(files, "rooms.csv line 4: the name is empty"), "empty name");
    files = goodFiles();
    files.rooms += "AB 2,Main\n";
    check(firstErrorIs(files, "rooms.csv line 4: expected 3 values but found 2"), "missing value");
    files = goodFiles();
    files.rooms += "\"AB 2,Main,50\n";
    check(firstErrorIs(files, "rooms.csv line 4: a quote is not closed"), "quote not closed");
    files = goodFiles();
    files.rooms = files.students;
    check(firstErrorIs(files, "rooms.csv line 1: the first line must be name,building,capacity"), "wrong file");
    files = goodFiles();
    files.rooms = "";
    check(firstErrorIs(files, "rooms.csv line 1: the first line must be name,building,capacity"), "empty file");
    files = goodFiles();
    files.rooms = "name,building,capacity\n";
    check(firstErrorIs(files, "rooms.csv line 1: there are no rows after the first line"), "no rows");

    files = goodFiles();
    for (int i = 0; i < 100; ++i) files.enrolments += "BSCS25001,CS-999\n";
    ImportResult many = importCsv(files);
    check(many.errorCount == 100 && many.errors.size() == 20, "counts 100 errors but lists only 20");
}

static void testSaving(const fs::path& folder) {
    std::printf("Saving\n");
    check(loadDataset(folder).courses.empty(), "everything is empty before the first import");
    saveDataset(importCsv(goodFiles()).data, folder);
    Dataset loaded = loadDataset(folder);
    check(loaded.students.size() == 2 && std::string(loaded.courses[0].code) == "CS-201" &&
              loaded.courses[0].enrolledCount == 2,
          "data is back after a restart");

    // Only one of the files was replaced, as if the server stopped in the middle of a save.
    BinaryFile<EnrolmentRecord>(folder / "enrolments.bin").replaceAll(DynamicArray<EnrolmentRecord>());
    bool refused = false;
    try {
        loadDataset(folder);
    } catch (const std::exception&) {
        refused = true;
    }
    check(refused, "files that do not match are refused");
}

static std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

static void testFullSize(const fs::path& source, const fs::path& folder) {
    std::printf("Full size\n");
    ImportFiles files{readFile(source / "rooms.csv"), readFile(source / "invigilators.csv"),
                      readFile(source / "students.csv"), readFile(source / "courses.csv"),
                      readFile(source / "enrolments.csv")};
    auto start = std::chrono::steady_clock::now();
    ImportResult result = importCsv(files);
    if (result.ok()) saveDataset(result.data, folder);
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    for (const std::string& error : result.errors) std::printf("        %s\n", error.c_str());
    check(result.ok(), "the sample data has no errors");
    Dataset loaded = loadDataset(folder);
    std::printf("        %zu courses, %zu students, %zu enrolments, imported and saved in %.0f ms\n",
                loaded.courses.size(), loaded.students.size(), loaded.enrolments.size(), ms);
    check(loaded.enrolments.size() == result.data.enrolments.size(), "every enrolment is saved");
}

int main(int argc, char** argv) {
    fs::path folder = fs::temp_directory_path() / "examplan_import_tests";
    fs::remove_all(folder);
    try {
        testGoodFiles();
        testBadFiles();
        testSaving(folder / "small");
        if (argc > 1) testFullSize(argv[1], folder / "full");
    } catch (const std::exception& error) {
        check(false, error.what());
    }
    fs::remove_all(folder);
    std::printf(failures == 0 ? "\nAll tests passed\n" : "\n%d checks FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
