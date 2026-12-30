#include "Index.h"

#include <stdexcept>

#include "../algo/MergeSort.h"
#include "../storage/BinaryFile.h"

namespace {

std::string upper(std::string text) {
    for (char& c : text)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
    return text;
}

struct Entry {
    std::string key;
    std::uint32_t id = 0;
};

// Adds the middle key first, then the middle of each half. This way the plain BST stays flat even
// though the keys are sorted. O(n log n)
void addBalanced(const DynamicArray<Entry>& sorted, std::size_t left, std::size_t right, BST<std::string, std::uint32_t>& tree) {
    if (left == right) return;
    std::size_t middle = left + (right - left) / 2;
    tree.insert(sorted[middle].key, sorted[middle].id);
    addBalanced(sorted, left, middle, tree);
    addBalanced(sorted, middle + 1, right, tree);
}

void fill(DynamicArray<Entry>& entries, BST<std::string, std::uint32_t>& tree) {
    mergeSort(entries, [](const Entry& a, const Entry& b) { return a.key < b.key; });
    addBalanced(entries, 0, entries.size(), tree);
}

DynamicArray<std::uint32_t> search(const BST<std::string, std::uint32_t>& tree, const std::string& text, std::size_t limit) {
    std::string start = upper(text);
    DynamicArray<std::uint32_t> found;
    tree.visitFrom(start, [&](const std::string& key, std::uint32_t id) {
        if (found.size() == limit || key.compare(0, start.size(), start) != 0) return false;
        found.push(id);
        return true;
    });
    return found;
}

constexpr std::uint64_t offsetOf(std::uint64_t record) {
    return sizeof(FileHeader) + record * sizeof(EnrolmentRecord);
}

}  // namespace

void sortEnrolments(DynamicArray<EnrolmentRecord>& enrolments) {
    mergeSort(enrolments, [](const EnrolmentRecord& a, const EnrolmentRecord& b) {
        return a.studentId != b.studentId ? a.studentId < b.studentId : a.courseId < b.courseId;
    });
}

Index::Index(const Dataset& data, const std::filesystem::path& folder)
    : data_(data), knownCodes_(data.courses.size()), tree_(TreeItem{"University", NO_ID, 0, 0}) {
    DynamicArray<Entry> codes, rollNos;
    for (const CourseRecord& course : data.courses) {
        std::string code = upper(course.code);
        knownCodes_.add(code);
        courseIds_.set(code, course.id);
        codes.push(Entry{code, course.id});
    }
    for (const StudentRecord& student : data.students) rollNos.push(Entry{upper(student.rollNo), student.id});
    fill(codes, courseTree_);
    fill(rollNos, studentTree_);
    buildTree();

    BinaryFile<IndexRecord> file(folder / "index.bin");
    places_ = file.readAll();
    if (matches(places_)) return;
    places_.clear();
    std::size_t at = 0;
    for (const StudentRecord& student : data.students) {
        IndexRecord place;
        place.studentId = student.id;
        place.offset = offsetOf(at);
        while (at < data.enrolments.size() && data.enrolments[at].studentId == student.id) {
            ++at;
            ++place.count;
        }
        places_.push(place);
    }
    if (at != data.enrolments.size()) throw std::runtime_error("the enrolments must be sorted by student");
    file.replaceAll(places_);
}

// Every student must start where the one before ended, and own the enrolments in between.
bool Index::matches(const DynamicArray<IndexRecord>& places) const {
    if (places.size() != data_.students.size()) return false;
    std::size_t at = 0;
    for (std::size_t i = 0; i < places.size(); ++i) {
        if (places[i].studentId != i || places[i].offset != offsetOf(at)) return false;
        if (places[i].count > data_.enrolments.size() - at) return false;
        for (std::uint32_t k = 0; k < places[i].count; ++k)
            if (data_.enrolments[at++].studentId != i) return false;
    }
    return at == data_.enrolments.size();
}

std::uint32_t Index::findCourse(const std::string& code) const {
    std::string key = upper(code);
    if (!knownCodes_.mayContain(key)) return NO_ID;
    const std::uint32_t* id = courseIds_.find(key);
    return id ? *id : NO_ID;
}

std::uint32_t Index::findStudent(const std::string& rollNo) const {
    const std::uint32_t* id = studentTree_.find(upper(rollNo));
    return id ? *id : NO_ID;
}

DynamicArray<std::uint32_t> Index::searchCourses(const std::string& start, std::size_t limit) const {
    return search(courseTree_, start, limit);
}

DynamicArray<std::uint32_t> Index::searchStudents(const std::string& start, std::size_t limit) const {
    return search(studentTree_, start, limit);
}

DynamicArray<std::uint32_t> Index::coursesOf(std::uint32_t studentId) const {
    const IndexRecord& place = places_[studentId];
    std::size_t first = static_cast<std::size_t>((place.offset - sizeof(FileHeader)) / sizeof(EnrolmentRecord));
    DynamicArray<std::uint32_t> courses;
    for (std::uint32_t k = 0; k < place.count; ++k) courses.push(data_.enrolments[first + k].courseId);
    return courses;
}

void Index::buildTree() {
    for (const CourseRecord& course : data_.courses) {
        auto* university = tree_.root();
        auto* department = tree_.findOrAddChild(university, TreeItem{course.department, NO_ID, 0, 0});
        auto* programme = tree_.findOrAddChild(department, TreeItem{course.programme, NO_ID, 0, 0});
        auto* leaf = tree_.findOrAddChild(programme, TreeItem{course.code, course.id, 0, 0});
        for (auto* node : {university, department, programme, leaf}) {
            ++node->value.courses;
            node->value.seats += course.enrolledCount;
        }
    }
}
