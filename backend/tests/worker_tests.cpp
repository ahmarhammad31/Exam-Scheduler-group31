// Tests for Worker.
//
// Build from the project folder:
//   g++ -std=c++17 -O2 -Wall -Wextra -static -pthread backend/tests/worker_tests.cpp backend/server/Worker.cpp -o worker_tests.exe
#include <atomic>
#include <chrono>
#include <cstdio>
#include <future>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>

#include "../ds/DynamicArray.h"
#include "../server/Worker.h"

static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("  %s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

static void joinAll(DynamicArray<std::thread>& threads) {
    for (std::thread& thread : threads) thread.join();
}

static void waitFor(const Worker& worker, std::size_t waiting) {
    while (worker.waiting() != waiting) std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

// Keeps the worker busy until open() is called, so that other jobs have to wait in the queue.
class Gate {
public:
    explicit Gate(Worker& worker) {
        std::promise<void> started;
        std::future<void> running = started.get_future();
        thread_ = std::thread([this, &worker, &started] {
            worker.run([&] {
                started.set_value();
                opened_.get_future().wait();
            });
        });
        running.wait();
    }
    void open() {
        opened_.set_value();
        thread_.join();
    }

private:
    std::promise<void> opened_;
    std::thread thread_;
};

static void testOneAtATime() {
    std::printf("Many threads\n");
    Worker worker;
    int counter = 0;  // a plain int: only correct if the changes never overlap
    std::atomic<int> inside{0};
    std::atomic<bool> overlapped{false}, refused{false};
    DynamicArray<std::thread> threads;
    for (int t = 0; t < 8; ++t)
        threads.push(std::thread([&] {
            for (int i = 0; i < 2000; ++i) {
                bool ran = worker.run([&] {
                    if (++inside != 1) overlapped = true;
                    ++counter;
                    --inside;
                });
                if (!ran) refused = true;
            }
        }));
    joinAll(threads);
    check(counter == 16000 && !refused, "16000 changes from 8 threads are all made");
    check(!overlapped, "two changes never run at the same time");
}

static void testOrder() {
    std::printf("Queue\n");
    Worker worker(5);
    DynamicArray<int> order;
    DynamicArray<std::thread> threads;
    Gate gate(worker);
    for (int i = 0; i < 5; ++i) {
        threads.push(std::thread([&, i] { worker.run([&, i] { order.push(i); }); }));
        waitFor(worker, i + 1);  // the next request starts only when this one is in the queue
    }
    bool ran = false;
    check(!worker.run([&] { ran = true; }) && !ran, "a request is refused when the queue is full");
    gate.open();
    joinAll(threads);
    bool right = order.size() == 5;
    for (std::size_t i = 0; right && i < 5; ++i) right = order[i] == static_cast<int>(i);
    check(right, "waiting requests are handled in order of arrival");
    check(worker.run([&] { ran = true; }) && ran, "new requests are accepted again afterwards");
}

static void testErrors() {
    std::printf("Errors\n");
    Worker worker;
    std::string message;
    try {
        worker.run([] { throw std::runtime_error("no such exam"); });
    } catch (const std::runtime_error& error) {
        message = error.what();
    }
    check(message == "no such exam", "an error reaches the request that caused it");
    bool ran = false;
    check(worker.run([&] { ran = true; }) && ran, "the worker still works after an error");
    bool threw = false;
    worker.run([&] {
        try {
            worker.run([] {});
        } catch (const std::logic_error&) {
            threw = true;
        }
    });
    check(threw, "a job that waits for another job is an error, not a deadlock");
}

static void testReaders() {
    std::printf("Readers\n");
    Worker worker;
    int first = 0, second = 0;  // always equal, except in the middle of a change
    std::atomic<bool> stop{false}, halfDone{false};
    std::atomic<int> reads{0};
    DynamicArray<std::thread> readers;
    for (int t = 0; t < 4; ++t)
        readers.push(std::thread([&] {
            while (!stop) {
                {
                    auto lock = worker.read();
                    if (first != second) halfDone = true;
                }
                ++reads;
                std::this_thread::yield();
            }
        }));
    for (int i = 0; i < 100; ++i)
        worker.run([&] {
            ++first;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            ++second;
        });
    while (reads == 0) std::this_thread::yield();
    stop = true;
    joinAll(readers);
    check(!halfDone, "readers never see a half-finished change");

    // Four readers whose reading times overlap, so that somebody is always reading.
    stop = false;
    DynamicArray<std::thread> busy;
    for (int t = 0; t < 4; ++t)
        busy.push(std::thread([&] {
            while (!stop) {
                auto lock = worker.read();
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        }));
    std::future<void> change = std::async(std::launch::async, [&] {
        for (int i = 0; i < 20; ++i) worker.run([] {});
    });
    bool inTime = change.wait_for(std::chrono::seconds(5)) == std::future_status::ready;
    stop = true;
    joinAll(busy);
    check(inTime, "constant reading does not hold up changes");

    auto lock = worker.read();
    std::future<void> other = std::async(std::launch::async, [&] { auto second = worker.read(); });
    check(other.wait_for(std::chrono::seconds(5)) == std::future_status::ready, "two readers can read together");
}

static void testStop() {
    std::printf("Stopping\n");
    auto worker = std::make_unique<Worker>();
    std::atomic<int> finished{0};
    DynamicArray<std::thread> threads;
    Gate gate(*worker);
    for (int i = 0; i < 10; ++i) threads.push(std::thread([&] { worker->run([&] { ++finished; }); }));
    waitFor(*worker, 10);
    std::thread stopper([&] { worker.reset(); });
    std::this_thread::sleep_for(std::chrono::milliseconds(100));  // the worker is told to stop first
    gate.open();
    stopper.join();
    check(finished == 10, "changes that were already waiting are finished first");
    joinAll(threads);
}

int main() {
    testOneAtATime();
    testOrder();
    testErrors();
    testReaders();
    testStop();
    std::printf(failures == 0 ? "\nAll tests passed\n" : "\n%d checks FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
