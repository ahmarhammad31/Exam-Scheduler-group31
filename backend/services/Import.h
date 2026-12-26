#pragma once
#include <string>

#include "../ds/DynamicArray.h"
#include "../storage/Dataset.h"

// The text of the five CSV files that the admin uploads.
struct ImportFiles {
    std::string rooms;         // name,building,capacity
    std::string invigilators;  // name,department
    std::string students;      // roll_no,name,programme
    std::string courses;       // code,name,department,programme,teacher,duration_minutes
    std::string enrolments;    // roll_no,course_code
};

struct ImportResult {
    Dataset data;                      // use it only if ok()
    DynamicArray<std::string> errors;  // the first few problems, each with its file and line
    int errorCount = 0;                // all problems, including those not listed

    bool ok() const { return errorCount == 0; }
};

// Checks the files and turns them into records. It is all or nothing: one bad row fails the import,
// so the timetable is never built from incomplete data. Nothing is saved here.
// O(n) on average for n rows, because names and codes are looked up in hash tables.
ImportResult importCsv(const ImportFiles& files);
