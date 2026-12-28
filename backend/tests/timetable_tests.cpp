// Tests for the timetable engine: DynamicArray, Graph, AVLTree, SinglyList, GeneralTree,
// MergeSort, BFS, Repair and Coloring.
//
// Build from the project folder:
//   g++ -std=c++17 -O2 -Wall -Wextra -static backend/tests/timetable_tests.cpp -o timetable_tests.exe
#include <chrono>
#include <cstdio>
#include <random>
#include <stdexcept>
#include <string>

#include "../algo/BFS.h"
#include "../algo/Coloring.h"
#include "../algo/MergeSort.h"
#include "../algo/Repair.h"
#include "../ds/AVLTree.h"
#include "../ds/DynamicArray.h"
#include "../ds/GeneralTree.h"
#include "../ds/Graph.h"
#include "../ds/SinglyList.h"

static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("  %s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

template <typename Action>
static bool throws(Action action) {
    try {
        action();
    } catch (const std::exception&) {
        return true;
    }
    return false;
}

// Counts live objects, so a leak or a double delete shows up as a number other than 0.
struct Tracked {
    static int live;
    int value;
    Tracked(int v = 0) : value(v) { ++live; }
    Tracked(const Tracked& other) : value(other.value) { ++live; }
    Tracked& operator=(const Tracked&) = default;
    ~Tracked() { --live; }
    bool operator<(const Tracked& other) const { return value < other.value; }
    bool operator==(const Tracked& other) const { return value == other.value; }
};
int Tracked::live = 0;

static void testDynamicArray() {
    std::printf("DynamicArray\n");
    {
        DynamicArray<Tracked> items;
        for (int i = 0; i < 1000; ++i) items.push(i);
        check(items.size() == 1000 && items[999].value == 999, "grows to 1000 items");
        items.removeAt(0);
        check(items.size() == 999 && items[0].value == 1 && items[998].value == 999, "removeAt shifts items");
        DynamicArray<Tracked> copy = items;
        copy[0].value = -5;
        check(items[0].value == 1, "a copy is independent");
        items.push(items[0]);
        check(items.pop().value == 1, "can push one of its own items");
        check(throws([&] { items[999]; }), "a bad index throws");
        DynamicArray<Tracked> none;
        check(throws([&] { none.pop(); }), "pop on empty throws");
    }
    check(Tracked::live == 0, "no memory leak");
}

static void testMergeSort() {
    std::printf("MergeSort\n");
    struct Item {
        int key = 0;
        int order = 0;
    };
    std::mt19937 random(1);
    DynamicArray<Item> items;
    for (int i = 0; i < 5000; ++i) items.push(Item{static_cast<int>(random() % 50), i});
    mergeSort(items, [](const Item& a, const Item& b) { return a.key < b.key; });
    bool sorted = true, stable = true;
    for (std::size_t i = 1; i < items.size(); ++i) {
        if (items[i].key < items[i - 1].key) sorted = false;
        if (items[i].key == items[i - 1].key && items[i].order < items[i - 1].order) stable = false;
    }
    check(sorted, "sorts 5000 items");
    check(stable, "equal items keep their order");
    DynamicArray<int> none;
    mergeSort(none, [](int a, int b) { return a < b; });
    check(none.empty(), "an empty array is fine");
}

static void testGraph() {
    std::printf("Graph\n");
    Graph graph(3);
    graph.addEdge(0, 1);
    graph.addEdge(1, 0);
    graph.addEdge(1, 2, 14);
    check(graph.weight(0, 1) == 2 && graph.weight(1, 0) == 2, "a repeated edge adds to the weight both ways");
    check(graph.degree(1) == 2 && graph.weight(0, 2) == 0, "degree and missing edge are right");
    check(throws([&] { graph.addEdge(1, 1); }), "a course cannot conflict with itself");
    check(throws([&] { graph.addEdge(0, 9); }), "an unknown course throws");
}

struct RoomKey {
    int capacity = 0;
    int id = 0;
    bool operator<(const RoomKey& other) const {
        return capacity != other.capacity ? capacity < other.capacity : id < other.id;
    }
};

static void testAVLTree() {
    std::printf("AVLTree\n");
    AVLTree<RoomKey> rooms;
    rooms.insert({40, 1});
    rooms.insert({40, 2});
    rooms.insert({100, 3});
    check(rooms.size() == 3, "two rooms may have the same capacity");
    check(rooms.findCeiling({41, 0})->id == 3, "finds the smallest room that fits");
    check(rooms.findCeiling({101, 0}) == nullptr && rooms.findMax()->id == 3, "no room fits, largest is known");
    {
        AVLTree<Tracked> tree;
        for (int i = 0; i < 10000; ++i) tree.insert(i);
        check(tree.height() <= 18, "10000 sorted inserts stay balanced");
        check(!tree.insert(5) && !tree.remove(-1), "duplicate insert and missing remove do nothing");

        // Random inserts and removes, compared with a plain array of flags.
        std::mt19937 random(2);
        DynamicArray<bool> present(10000, true);
        bool same = true;
        for (int step = 0; step < 30000; ++step) {
            int key = static_cast<int>(random() % 10000);
            bool changed = present[key] ? tree.remove(key) : tree.insert(key);
            present[key] = !present[key];
            if (!changed) same = false;
        }
        int next = 0, seen = 0;
        tree.forEach([&](const Tracked& key) {
            while (next < 10000 && !present[next]) ++next;
            if (key.value != next++) same = false;
            ++seen;
        });
        check(same && seen == tree.size(), "matches a simple model after 30000 random changes");
        check(tree.height() <= 18, "still balanced after the removes");
    }
    check(Tracked::live == 0, "no memory leak");
}

static void testSinglyList() {
    std::printf("SinglyList\n");
    {
        SinglyList<Tracked> exams;  // slot numbers, 3 slots per day
        int slots[] = {7, 0, 4, 1};
        for (int slot : slots) exams.insertSorted(slot);
        std::string text;
        exams.forEach([&](const Tracked& slot) { text += std::to_string(slot.value) + " "; });
        check(text == "0 1 4 7 ", "keeps exams in date order");
        check(exams.countIf([](const Tracked& slot) { return slot.value / 3 == 0; }) == 2, "counts exams on day 1");
        check(exams.remove(0) && exams.remove(7) && !exams.remove(99) && exams.size() == 2,
              "removes first, last and ignores a missing one");
    }
    check(Tracked::live == 0, "no memory leak");
}

static void testGeneralTree() {
    std::printf("GeneralTree\n");
    GeneralTree<std::string> tree("ITU");
    auto* cs = tree.findOrAddChild(tree.root(), "CS");
    auto* ee = tree.findOrAddChild(tree.root(), "EE");
    tree.findOrAddChild(cs, "BSCS");
    tree.findOrAddChild(ee, "BSEE");
    check(tree.findOrAddChild(tree.root(), "CS") == cs, "a department is added only once");
    std::string menu, levels;
    tree.preOrder([&](const std::string& name, int) { menu += name + " "; });
    tree.levelOrder([&](const std::string& name, int depth) { levels += name + std::to_string(depth) + " "; });
    check(menu == "ITU CS BSCS EE BSEE ", "pre-order gives menu order");
    check(levels == "ITU0 CS1 EE1 BSCS2 BSEE2 ", "level-order goes level by level");
}

static void testBFS() {
    std::printf("BFS\n");
    Graph graph(5);  // 0-1-2-3, and 4 alone
    graph.addEdge(0, 1, 5);
    graph.addEdge(1, 2, 14);
    graph.addEdge(2, 3, 1);
    check(bfs(graph, 0, 2).size() == 3, "stops at the distance limit");
    DynamicArray<Reached> all = bfs(graph, 0, 100);
    check(all.size() == 4 && all[3].course == 3 && all[3].distance == 3, "never reaches an unconnected course");
    DynamicArray<int> slots(5, 0);
    Clash clash = findWorstClash(graph, slots, 1, 0);
    check(clash.course == 2 && clash.students == 14, "reports the worst clash");
    check(findWorstClash(graph, slots, 1, 3).course == -1, "reports no clash for a free slot");
}

static void testRepair() {
    std::printf("Repair\n");
    // Course 0 clashes with 1 and 2. Course 1 is in slot 0 and course 2 in slot 1, so 0 has no slot.
    // Moving 1 into slot 1 frees slot 0, because 1 and 2 share nobody.
    Graph graph(3);
    graph.addEdge(0, 1);
    graph.addEdge(0, 2);
    NoExtraRules rules;
    DynamicArray<int> slots(3, UNPLACED);
    slots[1] = 0;
    slots[2] = 1;
    {
        SlotPlacer<NoExtraRules> placer(graph, slots, 2, rules);
        check(!placer.placeWithRepair(0, 0) && slots[0] == UNPLACED, "depth 0 moves nothing");
        placer.lock(1);
        placer.lock(2);
        check(!placer.placeWithRepair(0, 2) && slots[1] == 0 && slots[2] == 1, "locked exams never move");
    }
    SlotPlacer<NoExtraRules> placer(graph, slots, 2, rules);
    check(placer.placeWithRepair(0, 1) && slots[0] == 0 && slots[1] == 1 && slots[2] == 1,
          "moves one blocking exam");

    Graph triangle(3);
    triangle.addEdge(0, 1);
    triangle.addEdge(1, 2);
    triangle.addEdge(0, 2);
    DynamicArray<int> full(3, UNPLACED);
    full[0] = 0;
    full[1] = 1;
    SlotPlacer<NoExtraRules> stuck(triangle, full, 2, rules);
    check(!stuck.placeWithRepair(2, 2) && full[0] == 0 && full[1] == 1 && full[2] == UNPLACED,
          "an impossible repair restores everything");

    // 41 courses that all clash with each other cannot fit into 40 slots.
    // Trying every combination would take 40 * 40 * 40 moves.
    struct CountMoves : NoExtraRules {
        int moves = 0;
        void removed(int, int) { ++moves; }
    } counter;
    Graph crowded(41);
    for (int a = 0; a < 41; ++a)
        for (int b = a + 1; b < 41; ++b) crowded.addEdge(a, b);
    ColoringResult result = colorGraph(crowded, 40, 3, counter);
    bool kept = result.unplaced.size() == 1;
    for (int a = 0; a < 41; ++a)
        for (int b = a + 1; b < 41; ++b)
            if (result.slots[a] != UNPLACED && result.slots[a] == result.slots[b]) kept = false;
    check(kept && counter.moves > 0 && counter.moves <= 2 * MAX_REPAIR_TRIES, "a hopeless repair gives up early");
}

// Daily limit, using one SinglyList of slots for each student.
struct DailyLimit {
    const DynamicArray<DynamicArray<int>>& studentsOf;  // course -> students
    DynamicArray<SinglyList<int>>& examsOf;             // student -> slots
    int slotsPerDay;
    int limit;

    bool allows(int course, int slot) const {
        int day = slot / slotsPerDay;
        for (int student : studentsOf[course])
            if (examsOf[student].countIf([&](int s) { return s / slotsPerDay == day; }) >= limit) return false;
        return true;
    }
    void placed(int course, int slot) {
        for (int student : studentsOf[course]) examsOf[student].insertSorted(slot);
    }
    void removed(int course, int slot) {
        for (int student : studentsOf[course]) examsOf[student].remove(slot);
    }
};

// 150 courses, 3000 students, 5 courses each, 12 days of 3 slots.
// electivePercent = chance that a student takes one course from outside their own department.
// fullyRandom = every course is picked at random from the whole university.
static void runFullSize(const char* name, int electivePercent, bool fullyRandom, bool mustFit) {
    const int courses = 150, students = 3000, perStudent = 5, slotsPerDay = 3, slotCount = 36;
    const int departments = 10, perDepartment = courses / departments;
    std::mt19937 random(7);
    DynamicArray<DynamicArray<int>> studentsOf(courses, DynamicArray<int>());
    DynamicArray<DynamicArray<int>> coursesOf(students, DynamicArray<int>());

    for (int s = 0; s < students; ++s) {
        int department = s % departments;
        bool elective = static_cast<int>(random() % 100) < electivePercent;
        while (static_cast<int>(coursesOf[s].size()) < perStudent) {
            bool outside = fullyRandom || (elective && coursesOf[s].empty());
            int course = outside ? static_cast<int>(random() % courses)
                                 : department * perDepartment + static_cast<int>(random() % perDepartment);
            bool already = false;
            for (int c : coursesOf[s]) already = already || c == course;
            if (already) continue;
            coursesOf[s].push(course);
            studentsOf[course].push(s);
        }
    }

    auto start = std::chrono::steady_clock::now();
    Graph graph(courses);
    for (const auto& list : coursesOf)
        for (std::size_t i = 0; i < list.size(); ++i)
            for (std::size_t j = i + 1; j < list.size(); ++j) graph.addEdge(list[i], list[j]);

    DynamicArray<SinglyList<int>> examsOf;
    for (int s = 0; s < students; ++s) examsOf.push(SinglyList<int>());
    DailyLimit rules{studentsOf, examsOf, slotsPerDay, 2};
    ColoringResult result = colorGraph(graph, slotCount, 2, rules);
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();

    // Checked straight from the enrolments, without using the graph or the rules above.
    int clashes = 0, overLimit = 0, edges = 0, used = 0;
    for (const auto& list : coursesOf) {
        int perSlot[36] = {}, perDay[12] = {};
        for (int course : list) {
            int slot = result.slots[course];
            if (slot == UNPLACED) continue;
            if (++perSlot[slot] == 2) ++clashes;
            if (++perDay[slot / slotsPerDay] == 3) ++overLimit;
        }
    }
    bool slotUsed[36] = {};
    for (int course = 0; course < courses; ++course) {
        edges += graph.degree(course);
        if (result.slots[course] != UNPLACED) slotUsed[result.slots[course]] = true;
    }
    for (bool u : slotUsed) used += u;
    std::printf("  %s: %.0f%% of course pairs conflict, %d slots used, %d unplaced, %.0f ms\n", name,
                100.0 * edges / (courses * (courses - 1)), used, static_cast<int>(result.unplaced.size()), ms);
    check(clashes == 0 && overLimit == 0, "no clash and no student over the daily limit");
    if (mustFit) check(result.unplaced.empty(), "every exam is placed");
}

int main() {
    testDynamicArray();
    testMergeSort();
    testGraph();
    testAVLTree();
    testSinglyList();
    testGeneralTree();
    testBFS();
    testRepair();
    std::printf("Coloring at full size (150 courses, 3000 students)\n");
    runFullSize("Own department only", 0, false, true);
    runFullSize("20% take an elective", 20, false, true);
    runFullSize("Fully random courses", 0, true, false);
    std::printf(failures == 0 ? "\nAll tests passed\n" : "\n%d checks FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
