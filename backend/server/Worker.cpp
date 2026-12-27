#include "Worker.h"

#include <stdexcept>
#include <utility>

Worker::Worker(std::size_t capacity) : queue_(capacity), thread_([this] { loop(); }) {}

Worker::~Worker() {
    {
        std::lock_guard<std::mutex> lock(queueLock_);
        stopping_ = true;
        wake_.notify_one();
    }
    thread_.join();
}

bool Worker::run(std::function<void()> job) {
    if (std::this_thread::get_id() == thread_.get_id())
        throw std::logic_error("a job cannot wait for another job");

    std::packaged_task<void()> task(std::move(job));  // keeps the exception, if the job throws one
    std::future<void> done = task.get_future();
    {
        std::lock_guard<std::mutex> lock(queueLock_);
        if (stopping_ || !queue_.enqueue(std::move(task))) return false;
        wake_.notify_one();
    }
    done.get();
    return true;
}

std::shared_lock<std::shared_mutex> Worker::read() {
    std::lock_guard<std::mutex> turn(turn_);
    return std::shared_lock<std::shared_mutex>(data_);
}

std::size_t Worker::waiting() const {
    std::lock_guard<std::mutex> lock(queueLock_);
    return queue_.size();
}

void Worker::loop() {
    while (true) {
        std::packaged_task<void()> task;
        {
            std::unique_lock<std::mutex> lock(queueLock_);
            wake_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (!queue_.dequeue(task)) return;  // stopping, and nothing is left to do
        }
        // The queue is unlocked here, so new requests can still join it during a long job.
        // Without turn_, Linux would let new readers in first, and a change could wait forever.
        std::unique_lock<std::mutex> turn(turn_);
        std::unique_lock<std::shared_mutex> lock(data_);
        turn.unlock();
        task();
    }
}
