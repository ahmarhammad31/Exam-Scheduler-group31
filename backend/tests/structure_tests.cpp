// Tests for the structures behind accounts, requests and history.
//
// Build from the project folder:
//   g++ -std=c++17 -O2 -Wall -Wextra -static backend/tests/structure_tests.cpp -o structure_tests.exe
#include <cstdint>
#include <cstdio>
#include <memory>
#include <mutex>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>

#include "../ds/CircularQueue.h"
#include "../ds/DynamicArray.h"
#include "../ds/HashTable.h"
#include "../ds/MinHeap.h"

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
    bool operator<(const Tracked& other) const { return value < other.value; }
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

static void testCircularQueue() {
    std::printf("CircularQueue\n");
    {
        CircularQueue<Tracked> queue(3);
        Tracked item;
        check(!queue.dequeue(item), "dequeue on an empty queue is refused");
        queue.enqueue(1);
        queue.enqueue(2);
        queue.enqueue(3);
        check(queue.full() && !queue.enqueue(4) && queue.size() == 3, "enqueue on a full queue is refused");
        bool right = queue.dequeue(item) && item.value == 1;
        right = right && queue.enqueue(4);  // goes into the slot that 1 left
        for (int expected = 2; expected <= 4; ++expected)
            right = right && queue.dequeue(item) && item.value == expected;
        check(right && queue.empty(), "keeps arrival order when it wraps around");
    }
    check(Tracked::live == 0, "no memory leak");
    {
        CircularQueue<std::shared_ptr<int>> queue(4);
        auto data = std::make_shared<int>(7);
        queue.enqueue(data);
        {
            std::shared_ptr<int> out;
            queue.dequeue(out);
        }
        check(data.use_count() == 1, "a finished item is released");
    }
    {
        CircularQueue<int> queue(7);
        std::mt19937 random(4);
        int nextIn = 0, nextOut = 0;
        bool right = true;
        for (int step = 0; step < 50000; ++step) {
            if (random() % 2 == 0) {
                bool added = queue.enqueue(nextIn);
                right = right && added == (nextIn - nextOut < 7);
                nextIn += added;
            } else {
                int item = -1;
                bool removed = queue.dequeue(item);
                right = right && removed == (nextIn > nextOut) && (!removed || item == nextOut);
                nextOut += removed;
            }
        }
        check(right && static_cast<int>(queue.size()) == nextIn - nextOut, "correct after 50000 random steps");
    }
    {
        // The way the server will use it: 30 users send at once, one worker takes requests in order.
        struct Request {
            int user = -1;
            int number = -1;
        };
        const int users = 30, perUser = 1000;
        CircularQueue<Request> queue(64);
        std::mutex lock;
        DynamicArray<std::thread> senders;
        for (int user = 0; user < users; ++user) {
            senders.push(std::thread([&, user] {
                for (int number = 0; number < perUser;) {
                    bool added;
                    {
                        std::lock_guard<std::mutex> guard(lock);
                        added = queue.enqueue(Request{user, number});
                    }
                    if (added) ++number;
                    else std::this_thread::yield();  // full: try again
                }
            }));
        }
        DynamicArray<int> next(users, 0);
        bool inOrder = true;
        for (int handled = 0; handled < users * perUser;) {
            Request request;
            bool got;
            {
                std::lock_guard<std::mutex> guard(lock);
                got = queue.dequeue(request);
            }
            if (!got) {
                std::this_thread::yield();
                continue;
            }
            inOrder = inOrder && request.number == next[request.user]++;
            ++handled;
        }
        for (std::thread& sender : senders) sender.join();
        check(inOrder && queue.empty(), "30 users, 30000 requests: none lost, each user's order kept");
    }
}

// Fewest duties first. The id decides between equal ones, so the result is always the same.
struct Duty {
    int duties = 0;
    int teacher = 0;
    bool operator<(const Duty& other) const {
        return duties != other.duties ? duties < other.duties : teacher < other.teacher;
    }
};

static void testMinHeap() {
    std::printf("MinHeap\n");
    {
        MinHeap<Tracked> heap;
        bool threw = false;
        try {
            heap.pop();
        } catch (const std::out_of_range&) {
            threw = true;
        }
        check(threw, "pop on empty throws");
        int values[] = {5, 3, 8, 1, 3};
        for (int value : values) heap.push(value);
        check(heap.top().value == 1 && heap.size() == 5, "the smallest item is on top");
        int expected[] = {1, 3, 3, 5, 8};
        bool right = true;
        for (int value : expected) right = right && heap.pop().value == value;
        check(right && heap.empty(), "items come out smallest first, repeats included");
    }
    {
        // Random pushes and pops, compared with counting how often each value is inside.
        MinHeap<Tracked> heap;
        DynamicArray<int> inside(500, 0);
        std::mt19937 random(5);
        bool right = true;
        for (int step = 0; step < 50000; ++step) {
            if (heap.empty() || random() % 2 == 0) {
                int value = static_cast<int>(random() % 500);
                heap.push(value);
                ++inside[value];
            } else {
                int smallest = 0;
                while (inside[smallest] == 0) ++smallest;
                right = right && heap.pop().value == smallest;
                --inside[smallest];
            }
        }
        check(right, "matches a simple model after 50000 random steps");
    }
    check(Tracked::live == 0, "no memory leak");
    {
        // 490 duties for 100 teachers: take the least busy teacher, add a duty, put them back.
        MinHeap<Duty> heap;
        for (int teacher = 0; teacher < 100; ++teacher) heap.push(Duty{0, teacher});
        for (int duty = 0; duty < 490; ++duty) {
            Duty next = heap.pop();
            ++next.duties;
            heap.push(next);
        }
        int fewest = heap.top().duties, most = 0;
        while (!heap.empty()) most = heap.pop().duties;
        check(fewest == 4 && most == 5, "490 duties are shared fairly: 4 or 5 each");
    }
}

int main() {
    testHashTable();
    testCircularQueue();
    testMinHeap();
    std::printf(failures == 0 ? "\nAll tests passed\n" : "\n%d checks FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
