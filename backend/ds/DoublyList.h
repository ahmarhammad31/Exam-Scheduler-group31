#pragma once
#include <cstddef>
#include <utility>

// Doubly linked list. Every node knows the one before and the one after it, so from any published
// version the admin can step to the older or the newer one in O(1).
template <typename T>
class DoublyList {
public:
    struct Node {
        T value;
        Node* previous = nullptr;
        Node* next = nullptr;
    };

    DoublyList() = default;
    DoublyList(const DoublyList&) = delete;
    DoublyList& operator=(const DoublyList&) = delete;
    ~DoublyList() { clear(); }

    // O(1)
    void pushBack(T value) {
        Node* node = new Node{std::move(value), last_, nullptr};
        if (last_) last_->next = node;
        else first_ = node;
        last_ = node;
        ++count_;
    }

    // Removes the oldest item. Returns false if the list is empty. O(1)
    bool popFront() {
        if (!first_) return false;
        Node* old = first_;
        first_ = old->next;
        if (first_) first_->previous = nullptr;
        else last_ = nullptr;
        delete old;
        --count_;
        return true;
    }

    void clear() {
        while (popFront()) {}
    }

    const Node* first() const { return first_; }
    const Node* last() const { return last_; }
    std::size_t size() const { return count_; }

private:
    Node* first_ = nullptr;
    Node* last_ = nullptr;
    std::size_t count_ = 0;
};
