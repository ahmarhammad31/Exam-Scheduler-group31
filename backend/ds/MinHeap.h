#pragma once
#include <cstddef>
#include <stdexcept>
#include <utility>

#include "DynamicArray.h"

// Binary min-heap: a parent is never larger than its children, so the smallest item is at the top.
// The tree is stored in an array without pointers. The children of position i are 2i + 1 and 2i + 2.
// top is O(1). push and pop are O(log n), because an item moves along one path of the tree.
// T needs operator<. Equal items come out in no fixed order, so compare an id last if that matters.
template <typename T>
class MinHeap {
public:
    void push(T item) {
        items_.push(std::move(item));
        siftUp(items_.size() - 1);
    }

    const T& top() const {
        if (empty()) throw std::out_of_range("top of an empty MinHeap");
        return items_[0];
    }

    // Removes and returns the smallest item.
    T pop() {
        if (empty()) throw std::out_of_range("pop from an empty MinHeap");
        std::swap(items_[0], items_[items_.size() - 1]);
        T smallest = items_.pop();
        siftDown(0);
        return smallest;
    }

    std::size_t size() const { return items_.size(); }
    bool empty() const { return items_.empty(); }

private:
    // Moves an item up while it is smaller than its parent.
    void siftUp(std::size_t position) {
        while (position > 0) {
            std::size_t parent = (position - 1) / 2;
            if (!(items_[position] < items_[parent])) return;
            std::swap(items_[position], items_[parent]);
            position = parent;
        }
    }

    // Moves an item down while one of its children is smaller.
    void siftDown(std::size_t position) {
        while (true) {
            std::size_t smallest = position;
            for (std::size_t child = 2 * position + 1; child <= 2 * position + 2; ++child)
                if (child < items_.size() && items_[child] < items_[smallest]) smallest = child;
            if (smallest == position) return;
            std::swap(items_[position], items_[smallest]);
            position = smallest;
        }
    }

    DynamicArray<T> items_;
};
