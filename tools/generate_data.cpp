// Makes sample data for ExamPlan at the design target: 150 courses and 3000 students.
// The admin imports these CSV files through the website. The server then stores its own binary files.
//
// Build and run from the project folder:
//   g++ -std=c++17 -O2 -Wall -Wextra -static tools/generate_data.cpp -o generate_data.exe
//   ./generate_data.exe [folder] [seed]
//
// The same seed always gives the same data. Files from an earlier run are overwritten.
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <random>
#include <stdexcept>
#include <string>

#include "../backend/ds/DynamicArray.h"

struct Department {
    const char* code;
    const char* programme;
    const char* subjects[5];
};

// Each subject is taught at three levels, so a department has 15 courses.
const Department DEPARTMENTS[] = {
    {"CS", "BSCS", {"Programming", "Algorithms", "Databases", "Operating Systems", "Computer Networks"}},
    {"SE", "BSSE", {"Software Design", "Requirements", "Software Testing", "Web Engineering", "Project Management"}},
    {"AI", "BSAI", {"Machine Learning", "Computer Vision", "Language Processing", "Robotics", "Knowledge Systems"}},
    {"DS", "BSDS", {"Data Analysis", "Data Mining", "Visualization", "Big Data", "Statistical Computing"}},
    {"EE", "BSEE", {"Circuits", "Electronics", "Signals", "Power Systems", "Control Systems"}},
    {"CE", "BSCE", {"Digital Logic", "Computer Architecture", "Embedded Systems", "Microprocessors", "VLSI Design"}},
    {"ME", "BSME", {"Mechanics", "Thermodynamics", "Fluid Mechanics", "Materials", "Machine Design"}},
    {"MG", "BBA", {"Accounting", "Marketing", "Finance", "Human Resources", "Business Strategy"}},
    {"EC", "BSEC", {"Microeconomics", "Macroeconomics", "Econometrics", "Public Policy", "Development"}},
    {"MT", "BSMT", {"Calculus", "Linear Algebra", "Probability", "Real Analysis", "Numerical Methods"}},
};
const char* const LEVELS[] = {"I", "II", "III"};

const char* const FIRST_NAMES[] = {"Ali", "Sara", "Usman", "Ayesha", "Bilal", "Fatima", "Hamza", "Zainab",
                                   "Omar", "Maryam", "Hassan", "Hira", "Saad", "Noor", "Talha", "Iqra",
                                   "Danish", "Sana", "Fahad", "Laiba"};
const char* const LAST_NAMES[] = {"Khan", "Malik", "Butt", "Sheikh", "Raza", "Iqbal", "Hussain", "Qureshi",
                                  "Chaudhry", "Siddiqui", "Mirza", "Javed", "Aslam", "Rashid", "Farooq",
                                  "Nawaz", "Akram", "Saleem", "Tariq", "Yousaf"};

struct RoomGroup {
    const char* building;
    const char* prefix;
    int rooms;
    int capacity;
};
const RoomGroup ROOM_GROUPS[] = {
    {"Main Block", "Hall", 2, 200},
    {"Academic Block", "AB", 4, 120},
    {"Science Block", "SB", 6, 80},
    {"Library Block", "LB", 8, 50},
};

constexpr int DEPARTMENT_COUNT = 10;
constexpr int LEVEL_COUNT = 3;
constexpr int SUBJECT_COUNT = 5;
constexpr int COURSES_PER_DEPARTMENT = LEVEL_COUNT * SUBJECT_COUNT;
constexpr int TEACHERS_PER_DEPARTMENT = 10;
constexpr int BATCHES[] = {22, 23, 24, 25};
constexpr int STUDENTS_PER_BATCH = 75;  // in each department
constexpr int COURSES_PER_STUDENT = 5;
constexpr int ELECTIVE_PERCENT = 20;  // students who take one course from another department

// Different for every index below 400, because there are 20 first names and 20 last names.
std::string personName(int index) {
    int first = index % 20;
    int last = (index / 20 + first) % 20;
    return std::string(FIRST_NAMES[first]) + " " + LAST_NAMES[last];
}

int teacherIndex(int department, int number) { return department * TEACHERS_PER_DEPARTMENT + number; }

std::string courseCode(int department, int course) {
    int level = course / SUBJECT_COUNT + 1;
    int subject = course % SUBJECT_COUNT + 1;
    return std::string(DEPARTMENTS[department].code) + "-" + std::to_string(level * 100 + subject);
}

std::string rollNumber(int department, int batch, int number) {
    std::string digits = std::to_string(number);
    return DEPARTMENTS[department].programme + std::to_string(batch) + std::string(3 - digits.size(), '0') + digits;
}

std::ofstream openCsv(const std::filesystem::path& path, const char* columns) {
    std::ofstream out(path, std::ios::trunc);
    if (!out) throw std::runtime_error("cannot write " + path.string());
    out << columns << '\n';
    return out;
}

void finish(std::ofstream& out, const char* name, int rows) {
    out.close();
    if (!out) throw std::runtime_error(std::string("could not finish writing ") + name);
    std::printf("  %-18s %6d rows\n", name, rows);
}

void writeRooms(const std::filesystem::path& folder) {
    std::ofstream out = openCsv(folder / "rooms.csv", "name,building,capacity");
    int rows = 0;
    for (const RoomGroup& group : ROOM_GROUPS)
        for (int i = 1; i <= group.rooms; ++i, ++rows)
            out << group.prefix << ' ' << i << ',' << group.building << ',' << group.capacity << '\n';
    finish(out, "rooms.csv", rows);
}

void writeInvigilators(const std::filesystem::path& folder) {
    std::ofstream out = openCsv(folder / "invigilators.csv", "name,department");
    for (int d = 0; d < DEPARTMENT_COUNT; ++d)
        for (int t = 0; t < TEACHERS_PER_DEPARTMENT; ++t)
            out << personName(teacherIndex(d, t)) << ',' << DEPARTMENTS[d].code << '\n';
    finish(out, "invigilators.csv", DEPARTMENT_COUNT * TEACHERS_PER_DEPARTMENT);
}

void writeCourses(const std::filesystem::path& folder) {
    std::ofstream out = openCsv(folder / "courses.csv", "code,name,department,programme,teacher,duration_minutes");
    for (int d = 0; d < DEPARTMENT_COUNT; ++d) {
        for (int c = 0; c < COURSES_PER_DEPARTMENT; ++c) {
            out << courseCode(d, c) << ',' << DEPARTMENTS[d].subjects[c % SUBJECT_COUNT] << ' '
                << LEVELS[c / SUBJECT_COUNT] << ',' << DEPARTMENTS[d].code << ',' << DEPARTMENTS[d].programme << ','
                << personName(teacherIndex(d, c % TEACHERS_PER_DEPARTMENT)) << ','
                << (c % 3 == 0 ? 120 : 180) << '\n';
        }
    }
    finish(out, "courses.csv", DEPARTMENT_COUNT * COURSES_PER_DEPARTMENT);
}

// Students mostly take courses from their own department. If they picked from the whole university,
// almost every pair of courses would share a student and no clash-free timetable would fit.
DynamicArray<std::string> pickCourses(int department, std::mt19937& random) {
    DynamicArray<std::string> picked;
    if (static_cast<int>(random() % 100) < ELECTIVE_PERCENT) {
        int other = (department + 1 + static_cast<int>(random() % (DEPARTMENT_COUNT - 1))) % DEPARTMENT_COUNT;
        picked.push(courseCode(other, static_cast<int>(random() % COURSES_PER_DEPARTMENT)));
    }
    while (static_cast<int>(picked.size()) < COURSES_PER_STUDENT) {
        std::string code = courseCode(department, static_cast<int>(random() % COURSES_PER_DEPARTMENT));
        bool already = false;
        for (const std::string& p : picked) already = already || p == code;
        if (!already) picked.push(code);
    }
    return picked;
}

void writeStudentsAndEnrolments(const std::filesystem::path& folder, std::mt19937& random) {
    std::ofstream students = openCsv(folder / "students.csv", "roll_no,name,programme");
    std::ofstream enrolments = openCsv(folder / "enrolments.csv", "roll_no,course_code");
    int studentRows = 0, enrolmentRows = 0;
    for (int d = 0; d < DEPARTMENT_COUNT; ++d) {
        for (int batch : BATCHES) {
            for (int number = 1; number <= STUDENTS_PER_BATCH; ++number) {
                std::string roll = rollNumber(d, batch, number);
                students << roll << ',' << personName(static_cast<int>(random() % 400)) << ','
                         << DEPARTMENTS[d].programme << '\n';
                ++studentRows;
                for (const std::string& code : pickCourses(d, random)) {
                    enrolments << roll << ',' << code << '\n';
                    ++enrolmentRows;
                }
            }
        }
    }
    finish(students, "students.csv", studentRows);
    finish(enrolments, "enrolments.csv", enrolmentRows);
}

unsigned readSeed(const std::string& text) {
    if (text.empty() || text.size() > 9 || text.find_first_not_of("0123456789") != std::string::npos)
        throw std::invalid_argument("the seed must be a whole number with up to 9 digits");
    return static_cast<unsigned>(std::stoul(text));
}

int main(int argc, char** argv) {
    try {
        std::filesystem::path folder = argc > 1 ? argv[1] : "sample_data";
        std::mt19937 random(argc > 2 ? readSeed(argv[2]) : 31u);
        std::filesystem::create_directories(folder);
        std::printf("Writing sample data to %s\n", folder.string().c_str());
        writeRooms(folder);
        writeInvigilators(folder);
        writeCourses(folder);
        writeStudentsAndEnrolments(folder, random);
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Failed: %s\n", error.what());
        return 1;
    }
}
