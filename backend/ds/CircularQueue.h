#pragma once
#include <cstddef>
#include <stdexcept>
#include <utility>

// First-in, first-out queue in a fixed-size array.
// The front moves forward as items leave, and positions wrap around to the start of the array,
// so nothing ever shifts. enqueue and dequeue are always O(1). Space is O(capacity).
// The fixed size also protects the server: when the queue is full, new requests are refused
// instead of using more and more memory.
// Not thread-safe by itself. The Worker locks it, because many requests arrive at once.
template <typename T>
class CircularQueue {
public:
    explicit CircularQueue(std::size_t capacity) : capacity_(capacity) {
        if (capacity == 0) throw std::invalid_argument("a queue needs room for at least one item");
        items_ = new T[capacity];
    }
    CircularQueue(const CircularQueue&) = delete;
    CircularQueue& operator=(const CircularQueue&) = delete;
    ~CircularQueue() { delete[] items_; }

    // Adds an item at the back. Returns false if the queue is full.
    bool enqueue(T item) {
        if (full()) return false;
        items_[(front_ + count_) % capacity_] = std::move(item);
        ++count_;
        return true;
    }

    // Moves the oldest item into `item`. Returns false if the queue is empty.
    bool dequeue(T& item) {
        if (empty()) return false;
        item = std::move(items_[front_]);
        items_[front_] = T();  // free anything the old item still held
        front_ = (front_ + 1) % capacity_;
        --count_;
        return true;
    }

    std::size_t size() const { return count_; }
    std::size_t capacity() const { return capacity_; }
    bool empty() const { return count_ == 0; }
    bool full() const { return count_ == capacity_; }

private:
    T* items_ = nullptr;
    std::size_t capacity_;
    std::size_t front_ = 0;  // position of the oldest item
    std::size_t count_ = 0;
};
