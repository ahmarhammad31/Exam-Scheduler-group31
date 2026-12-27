#pragma once
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <future>
#include <mutex>
#include <shared_mutex>
#include <thread>

#include "../ds/CircularQueue.h"

// Makes every change to the data, one at a time and in the order the requests arrived.
// The server answers many requests at once. If two of them changed the timetable together, they could
// damage it, so changes wait in a circular queue and one thread takes them out.
class Worker {
public:
    explicit Worker(std::size_t capacity = 64);

    // Finishes the changes that are already waiting. Stop the server first, so no new ones arrive.
    ~Worker();

    // Waits until it is this job's turn and the job is done, so the job may use the caller's variables.
    // If the job throws, the caller gets the exception and the worker carries on.
    // Returns false without running the job if the queue is full: the user should try again later.
    // Do not call it while holding the lock from read(), because the job would wait for that lock forever.
    bool run(std::function<void()> job);

    // Hold this while reading the data. Many readers may read together, but never during a change.
    // Take it only once per request: a second one would wait for a change that waits for the first.
    std::shared_lock<std::shared_mutex> read();

    std::size_t waiting() const;  // changes in the queue, without the one that is running

private:
    void loop();

    CircularQueue<std::packaged_task<void()>> queue_;
    bool stopping_ = false;
    mutable std::mutex queueLock_;  // protects queue_ and stopping_
    std::condition_variable wake_;  // the worker sleeps on this while the queue is empty
    std::shared_mutex data_;        // held by the worker during a change, shared by readers
    std::mutex turn_;               // taken before data_, so new readers cannot overtake a waiting change
    std::thread thread_;            // last, so that everything above exists before it starts
};
