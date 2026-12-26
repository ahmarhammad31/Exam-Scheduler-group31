#pragma once
#include <cstddef>
#include <stdexcept>
#include <utility>

// Growable array. When it is full, the capacity doubles, so push is O(1) on average.
// Access by index is O(1). removeAt is O(n) because later items shift left.
template <typename T>
class DynamicArray {
public:
    DynamicArray() = default;

    DynamicArray(std::size_t count, const T& value) {
        reserve(count);
        for (std::size_t i = 0; i < count; ++i) push(value);
    }

    DynamicArray(const DynamicArray& other) {
        reserve(other.count_);
        for (std::size_t i = 0; i < other.count_; ++i) push(other.items_[i]);
    }

    DynamicArray(DynamicArray&& other) noexcept { swap(other); }

    // Takes a copy, then swaps with it. Handles both copy and move assignment.
    DynamicArray& operator=(DynamicArray other) noexcept {
        swap(other);
        return *this;
    }

    ~DynamicArray() { delete[] items_; }

    void push(T value) {
        if (count_ == capacity_) reserve(capacity_ == 0 ? 4 : capacity_ * 2);
        items_[count_++] = std::move(value);
    }

    T pop() {
        if (count_ == 0) throw std::out_of_range("pop from an empty DynamicArray");
        return std::move(items_[--count_]);
    }

    void removeAt(std::size_t index) {
        checkIndex(index);
        for (std::size_t i = index + 1; i < count_; ++i) items_[i - 1] = std::move(items_[i]);
        --count_;
    }

    void reserve(std::size_t newCapacity) {
        if (newCapacity <= capacity_) return;
        T* bigger = new T[newCapacity];
        for (std::size_t i = 0; i < count_; ++i) bigger[i] = std::move(items_[i]);
        delete[] items_;
        items_ = bigger;
        capacity_ = newCapacity;
    }

    void clear() { count_ = 0; }

    T& operator[](std::size_t index) {
        checkIndex(index);
        return items_[index];
    }
    const T& operator[](std::size_t index) const {
        checkIndex(index);
        return items_[index];
    }

    std::size_t size() const { return count_; }
    bool empty() const { return count_ == 0; }

    T* begin() { return items_; }
    T* end() { return items_ + count_; }
    const T* begin() const { return items_; }
    const T* end() const { return items_ + count_; }

private:
    void checkIndex(std::size_t index) const {
        if (index >= count_) throw std::out_of_range("DynamicArray index is out of range");
    }

    void swap(DynamicArray& other) noexcept {
        std::swap(items_, other.items_);
        std::swap(count_, other.count_);
        std::swap(capacity_, other.capacity_);
    }

    T* items_ = nullptr;
    std::size_t count_ = 0;
    std::size_t capacity_ = 0;
};
