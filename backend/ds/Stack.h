#pragma once
#include <cstddef>
#include <stdexcept>
#include <utility>

#include "DynamicArray.h"

// Last in, first out. Holds the admin's changes, so undo always takes back the newest one.
// push and pop are O(1) on average.
template <typename T>
class Stack {
public:
    void push(T item) { items_.push(std::move(item)); }

    T pop() {
        if (empty()) throw std::out_of_range("pop from an empty Stack");
        return items_.pop();
    }

    const T& top() const {
        if (empty()) throw std::out_of_range("top of an empty Stack");
        return items_[items_.size() - 1];
    }

    // Drops the oldest items at the bottom until at most `count` are left. O(n)
    void keepNewest(std::size_t count) {
        while (items_.size() > count) items_.removeAt(0);
    }

    void clear() { items_ = DynamicArray<T>(); }  // also frees what the items held
    std::size_t size() const { return items_.size(); }
    bool empty() const { return items_.empty(); }

private:
    DynamicArray<T> items_;
};
