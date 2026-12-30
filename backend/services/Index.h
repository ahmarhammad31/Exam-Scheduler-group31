#pragma once
#include <cstdint>
#include <filesystem>
#include <string>

#include "../ds/BST.h"
#include "../ds/BloomFilter.h"
#include "../ds/DynamicArray.h"
#include "../ds/GeneralTree.h"
#include "../ds/HashTable.h"
#include "../storage/Dataset.h"

// A department, a programme or a course in the admin's filter menu.
struct TreeItem {
    std::string name;
    std::uint32_t courseId = NO_ID;  // only set for a course
    int courses = 0;
    int seats = 0;  // enrolments in all of these courses

    bool operator==(const TreeItem& other) const { return name == other.name; }
};

// Sorts the enrolments by student, then by course. Call it before saving an import, so that the
// enrolments of one student are next to each other in the file.
void sortEnrolments(DynamicArray<EnrolmentRecord>& enrolments);

// Everything that is needed to search the imported data quickly. Make a new one after each import.
// Capital and small letters are treated the same.
class Index {
public:
    // Reads index.bin. If it is missing or does not belong to this data, it is made again.
    Index(const Dataset& data, const std::filesystem::path& folder);

    // The course with exactly this code, or NO_ID. The Bloom filter rejects most unknown codes first.
    std::uint32_t findCourse(const std::string& code) const;
    std::uint32_t findStudent(const std::string& rollNo) const;

    // Ids of the courses or students whose code or roll number starts with this text, in order.
    // O(height + limit)
    DynamicArray<std::uint32_t> searchCourses(const std::string& start, std::size_t limit) const;
    DynamicArray<std::uint32_t> searchStudents(const std::string& start, std::size_t limit) const;

    // O(1) to find the place, then one step per course.
    DynamicArray<std::uint32_t> coursesOf(std::uint32_t studentId) const;

    // University -> department -> programme -> course.
    const GeneralTree<TreeItem>& tree() const { return tree_; }

private:
    bool matches(const DynamicArray<IndexRecord>& places) const;
    void buildTree();

    const Dataset& data_;
    BloomFilter knownCodes_;
    HashTable<std::string, std::uint32_t> courseIds_;  // code -> graph vertex
    BST<std::string, std::uint32_t> courseTree_;
    BST<std::string, std::uint32_t> studentTree_;
    DynamicArray<IndexRecord> places_;  // student id -> place in enrolments.bin
    GeneralTree<TreeItem> tree_;
};
