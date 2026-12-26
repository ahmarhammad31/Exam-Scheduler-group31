#include "Import.h"

#include <cctype>
#include <cstddef>
#include <cstdint>

#include "../ds/HashTable.h"

namespace {

constexpr int MAX_LISTED_ERRORS = 20;

std::string trim(const std::string& text) {
    const char* spaces = " \t\r\n";
    std::size_t first = text.find_first_not_of(spaces);
    if (first == std::string::npos) return "";
    return text.substr(first, text.find_last_not_of(spaces) - first + 1);
}

// "cs-201" and "CS-201" must mean the same course.
std::string upper(std::string text) {
    for (char& letter : text) letter = static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
    return text;
}

// Splits one line at its commas. A value in "quotes" may contain commas, as Excel writes them.
// Returns false if a quote is never closed.
bool splitLine(const std::string& line, DynamicArray<std::string>& values) {
    values.clear();
    std::string current;
    bool quoted = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (quoted && c == '"' && i + 1 < line.size() && line[i + 1] == '"') {
            current += '"';  // "" inside quotes means one quote
            ++i;
        } else if (quoted && c == '"') {
            quoted = false;
        } else if (quoted) {
            current += c;
        } else if (c == '"' && trim(current).empty()) {
            current.clear();
            quoted = true;
        } else if (c == ',') {
            values.push(trim(current));
            current.clear();
        } else {
            current += c;
        }
    }
    values.push(trim(current));
    return !quoted;
}

// Reads one CSV file row by row and reports problems with the file name and line number.
class CsvReader {
public:
    CsvReader(const char* fileName, const std::string& text, const char* columns, ImportResult& result)
        : fileName_(fileName), text_(text), result_(result) {
        if (text_.compare(0, 3, "\xEF\xBB\xBF") == 0) position_ = 3;  // mark that Excel puts first
        splitLine(columns, values_);
        columnCount_ = values_.size();

        std::string line, found;
        if (readLine(line) && splitLine(line, values_))
            for (const std::string& name : values_) found += (found.empty() ? "" : ",") + name;
        if (upper(found) != upper(columns)) {
            error(std::string("the first line must be ") + columns);
            position_ = text_.size();
            headerOk_ = false;
        }
    }

    // Moves to the next row with the right number of values.
    bool next() {
        std::string line;
        while (readLine(line)) {
            ++rows_;
            if (!splitLine(line, values_)) error("a quote is not closed");
            else if (values_.size() != columnCount_)
                error("expected " + std::to_string(columnCount_) + " values but found " +
                      std::to_string(values_.size()));
            else return true;
        }
        if (headerOk_ && rows_ == 0) error("there are no rows after the first line");
        return false;
    }

    const std::string& value(std::size_t column) const { return values_[column]; }

    template <std::size_t N>
    bool readText(const std::string& text, const char* what, char (&field)[N]) {
        if (text.empty()) return error(std::string("the ") + what + " is empty");
        if (!setText(field, text))
            return error(std::string("the ") + what + " is longer than " + std::to_string(N - 1) + " characters");
        return true;
    }

    bool readNumber(const std::string& text, const char* what, int min, int max, std::uint16_t& field) {
        bool digits = !text.empty() && text.size() <= 5 && text.find_first_not_of("0123456789") == std::string::npos;
        int number = digits ? std::stoi(text) : -1;
        if (number < min || number > max)
            return error(std::string("the ") + what + " must be a whole number from " + std::to_string(min) +
                         " to " + std::to_string(max));
        field = static_cast<std::uint16_t>(number);
        return true;
    }

    // Always returns false, so that a check can end with `return error(...)`.
    bool error(const std::string& message) {
        ++result_.errorCount;
        if (result_.errorCount <= MAX_LISTED_ERRORS)
            result_.errors.push(std::string(fileName_) + " line " + std::to_string(line_ == 0 ? 1 : line_) + ": " + message);
        return false;
    }

private:
    // Next line that is not blank.
    bool readLine(std::string& line) {
        while (position_ < text_.size()) {
            std::size_t end = text_.find('\n', position_);
            if (end == std::string::npos) end = text_.size();
            line = text_.substr(position_, end - position_);
            position_ = end + 1;
            ++line_;
            if (!trim(line).empty()) return true;
        }
        return false;
    }

    const char* fileName_;
    const std::string& text_;
    ImportResult& result_;
    DynamicArray<std::string> values_;
    std::size_t columnCount_ = 0;
    std::size_t position_ = 0;
    int line_ = 0;  // 0 until the first line is read
    int rows_ = 0;
    bool headerOk_ = true;
};

using IdTable = HashTable<std::string, std::uint32_t>;  // name or code -> id

template <typename T>
std::uint32_t nextId(const DynamicArray<T>& records) {
    return static_cast<std::uint32_t>(records.size());
}

// Gives a new name its id, or reports that it is already there.
bool addUnique(IdTable& table, const std::string& name, std::uint32_t id, CsvReader& csv) {
    if (table.contains(name)) return csv.error(name + " is listed twice");
    return table.set(name, id);
}

void importRooms(const std::string& text, ImportResult& result) {
    CsvReader csv("rooms.csv", text, "name,building,capacity", result);
    IdTable names;
    while (csv.next()) {
        RoomRecord room;
        room.id = nextId(result.data.rooms);
        if (csv.readText(csv.value(0), "name", room.name) && csv.readText(csv.value(1), "building", room.building) &&
            csv.readNumber(csv.value(2), "capacity", 1, 5000, room.capacity) &&
            addUnique(names, room.name, room.id, csv))
            result.data.rooms.push(room);
    }
}

void importInvigilators(const std::string& text, ImportResult& result, IdTable& teachers) {
    CsvReader csv("invigilators.csv", text, "name,department", result);
    while (csv.next()) {
        InvigilatorRecord person;
        person.id = nextId(result.data.invigilators);
        if (csv.readText(csv.value(0), "name", person.name) &&
            csv.readText(upper(csv.value(1)), "department", person.department) &&
            addUnique(teachers, person.name, person.id, csv))
            result.data.invigilators.push(person);
    }
}

void importStudents(const std::string& text, ImportResult& result, IdTable& students) {
    CsvReader csv("students.csv", text, "roll_no,name,programme", result);
    while (csv.next()) {
        StudentRecord student;
        student.id = nextId(result.data.students);
        if (csv.readText(upper(csv.value(0)), "roll number", student.rollNo) &&
            csv.readText(csv.value(1), "name", student.name) &&
            csv.readText(upper(csv.value(2)), "programme", student.programme) &&
            addUnique(students, student.rollNo, student.id, csv))
            result.data.students.push(student);
    }
}

void importCourses(const std::string& text, ImportResult& result, const IdTable& teachers, IdTable& courses) {
    CsvReader csv("courses.csv", text, "code,name,department,programme,teacher,duration_minutes", result);
    while (csv.next()) {
        CourseRecord course;
        course.id = nextId(result.data.courses);
        const std::uint32_t* teacher = teachers.find(csv.value(4));
        if (!teacher) {
            csv.error("unknown teacher " + csv.value(4));
            continue;
        }
        course.teacherId = *teacher;
        if (csv.readText(upper(csv.value(0)), "code", course.code) && csv.readText(csv.value(1), "name", course.name) &&
            csv.readText(upper(csv.value(2)), "department", course.department) &&
            csv.readText(upper(csv.value(3)), "programme", course.programme) &&
            csv.readNumber(csv.value(5), "duration", 30, 360, course.durationMinutes) &&
            addUnique(courses, course.code, course.id, csv))
            result.data.courses.push(course);
    }
}

void importEnrolments(const std::string& text, ImportResult& result, const IdTable& students,
                      const IdTable& courses) {
    CsvReader csv("enrolments.csv", text, "roll_no,course_code", result);
    // A student has only a few courses, so looking through them for a repeat is quick.
    DynamicArray<DynamicArray<std::uint32_t>> coursesOf(students.size(), DynamicArray<std::uint32_t>());
    while (csv.next()) {
        std::string roll = upper(csv.value(0)), code = upper(csv.value(1));
        const std::uint32_t* student = students.find(roll);
        const std::uint32_t* course = courses.find(code);
        if (!student) {
            csv.error("unknown student " + roll);
            continue;
        }
        if (!course) {
            csv.error("unknown course " + code);
            continue;
        }
        bool repeated = false;
        for (std::uint32_t taken : coursesOf[*student]) repeated = repeated || taken == *course;
        if (repeated) {
            csv.error(roll + " is already enrolled in " + code);
            continue;
        }
        coursesOf[*student].push(*course);
        EnrolmentRecord enrolment;
        enrolment.studentId = *student;
        enrolment.courseId = *course;
        result.data.enrolments.push(enrolment);
        ++result.data.courses[*course].enrolledCount;
    }
}

}  // namespace

ImportResult importCsv(const ImportFiles& files) {
    ImportResult result;
    IdTable teachers, students, courses;
    importRooms(files.rooms, result);
    importInvigilators(files.invigilators, result, teachers);
    importStudents(files.students, result, students);
    // Later files refer to earlier ones. Stop here if those have problems, because one bad teacher
    // row would otherwise also cause "unknown teacher" for all of that teacher's courses.
    if (!result.ok()) return result;
    importCourses(files.courses, result, teachers, courses);
    if (!result.ok()) return result;
    importEnrolments(files.enrolments, result, students, courses);
    return result;
}
