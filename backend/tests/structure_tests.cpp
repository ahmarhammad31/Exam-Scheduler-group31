// Tests for the structures behind accounts, requests and history.
//
// Build from the project folder:
//   g++ -std=c++17 -O2 -Wall -Wextra -static backend/tests/structure_tests.cpp -o structure_tests.exe
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>

#include "../ds/DynamicArray.h"
#include "../ds/HashTable.h"

static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("  %s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

// Counts live objects, so a leak or a double delete shows up as a number other than 0.
struct Tracked {
    static int live;
    int value;
    Tracked(int v = 0) : value(v) { ++live; }
    Tracked(const Tracked& other) : value(other.value) { ++live; }
    Tracked& operator=(const Tracked&) = default;
    ~Tracked() { --live; }
};
int Tracked::live = 0;

// A key whose hash is always the same, so that every key collides.
struct BadKey {
    int id;
    bool operator==(const BadKey& other) const { return id == other.id; }
};
static std::uint64_t hashKey(const BadKey&) { return 5; }

static void testHashTable() {
    std::printf("HashTable\n");
    {
        HashTable<std::string, Tracked> courses;
        check(courses.set("CS-201", 7) && courses.find("CS-201")->value == 7, "finds a stored key");
        check(!courses.set("CS-201", 8) && courses.size() == 1 && courses.find("CS-201")->value == 8,
              "setting it again replaces the value");
        check(courses.find("CS-999") == nullptr && !courses.remove("CS-999"), "a missing key is reported");
        check(courses.remove("CS-201") && !courses.contains("CS-201") && courses.size() == 0, "removes a key");
    }
    {
        HashTable<BadKey, Tracked> same;
        for (int i = 0; i < 100; ++i) same.set({i}, i);
        bool right = same.longestChain() == 100;
        for (int i = 0; i < 100; i += 2) right = right && same.remove({i});
        for (int i = 0; i < 100; ++i) {
            Tracked* found = same.find({i});
            right = right && (i % 2 == 0 ? found == nullptr : found && found->value == i);
        }
        check(right && same.size() == 50, "still correct when every key collides");
    }
    {
        HashTable<std::string, Tracked> students;
        students.set("first", -1);
        Tracked* first = students.find("first");
        bool right = true;
        for (int i = 0; i < 3000; ++i) students.set("BSCS25" + std::to_string(1000 + i), i);
        for (int i = 0; i < 3000; ++i) {
            Tracked* found = students.find("BSCS25" + std::to_string(1000 + i));
            right = right && found && found->value == i;
        }
        check(right && students.size() == 3001, "finds all 3000 roll numbers after rehashing");
        check(students.find("first") == first, "rehashing does not move values");
        check(students.bucketCount() * 3 >= students.size() * 4, "never more than 75% full");
        std::printf("        %zu keys, %zu buckets, longest chain %zu\n", students.size(),
                    students.bucketCount(), students.longestChain());
        check(students.longestChain() <= 10, "similar roll numbers spread out well");
    }
    {
        // Random changes, compared with a plain array.
        HashTable<std::uint32_t, Tracked> table;
        DynamicArray<int> model(2000, -1);  // -1 = missing
        std::mt19937 random(3);
        bool same = true;
        for (int step = 0; step < 50000; ++step) {
            std::uint32_t key = static_cast<std::uint32_t>(random() % 2000);
            if (random() % 2 == 0) {
                same = same && table.set(key, step) == (model[key] == -1);
                model[key] = step;
            } else {
                same = same && table.remove(key) == (model[key] != -1);
                model[key] = -1;
            }
        }
        std::size_t present = 0, visited = 0;
        for (int value : model) present += value != -1;
        table.forEach([&](std::uint32_t key, const Tracked& value) {
            same = same && model[key] == value.value;
            ++visited;
        });
        check(same && visited == present && table.size() == present,
              "matches a simple model after 50000 random changes");
        table.clear();
        check(table.size() == 0 && !table.contains(1) && table.set(1, 1), "can be used again after clear");
    }
    check(Tracked::live == 0, "no memory leak");
}

int main() {
    testHashTable();
    std::printf(failures == 0 ? "\nAll tests passed\n" : "\n%d checks FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
