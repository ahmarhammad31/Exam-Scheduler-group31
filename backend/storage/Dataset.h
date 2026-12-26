#pragma once
#include <cstdint>
#include <filesystem>
#include <stdexcept>

#include "../ds/DynamicArray.h"
#include "../models/Records.h"
#include "BinaryFile.h"

// Everything the admin imports. An id is the position in its array and in its file.
struct Dataset {
    DynamicArray<RoomRecord> rooms;
    DynamicArray<InvigilatorRecord> invigilators;
    DynamicArray<StudentRecord> students;
    DynamicArray<CourseRecord> courses;
    DynamicArray<EnrolmentRecord> enrolments;
};

// Replaces the five files in the folder.
inline void saveDataset(const Dataset& data, const std::filesystem::path& folder) {
    BinaryFile<RoomRecord>(folder / "rooms.bin").replaceAll(data.rooms);
    BinaryFile<InvigilatorRecord>(folder / "invigilators.bin").replaceAll(data.invigilators);
    BinaryFile<StudentRecord>(folder / "students.bin").replaceAll(data.students);
    BinaryFile<CourseRecord>(folder / "courses.bin").replaceAll(data.courses);
    BinaryFile<EnrolmentRecord>(folder / "enrolments.bin").replaceAll(data.enrolments);
}

// Checks that the files belong together. They may not if the server stopped in the middle of a save.
inline void checkDataset(const Dataset& data) {
    const char* problem = "the data files do not match each other, please import the data again";
    DynamicArray<std::uint32_t> enrolled(data.courses.size(), 0);
    for (const CourseRecord& course : data.courses)
        if (course.teacherId >= data.invigilators.size()) throw std::runtime_error(problem);
    for (const EnrolmentRecord& enrolment : data.enrolments) {
        if (enrolment.studentId >= data.students.size() || enrolment.courseId >= data.courses.size())
            throw std::runtime_error(problem);
        ++enrolled[enrolment.courseId];
    }
    for (std::size_t i = 0; i < data.courses.size(); ++i)
        if (data.courses[i].enrolledCount != enrolled[i]) throw std::runtime_error(problem);
}

// Reads the five files at start-up. Everything is empty before the first import.
inline Dataset loadDataset(const std::filesystem::path& folder) {
    Dataset data;
    data.rooms = BinaryFile<RoomRecord>(folder / "rooms.bin").readAll();
    data.invigilators = BinaryFile<InvigilatorRecord>(folder / "invigilators.bin").readAll();
    data.students = BinaryFile<StudentRecord>(folder / "students.bin").readAll();
    data.courses = BinaryFile<CourseRecord>(folder / "courses.bin").readAll();
    data.enrolments = BinaryFile<EnrolmentRecord>(folder / "enrolments.bin").readAll();
    checkDataset(data);
    return data;
}
