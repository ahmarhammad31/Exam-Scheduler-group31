#pragma once
#include <utility>

// Singly linked list that keeps its items in order.
// Holds one student's exams by date. A student has only a few exams, so O(n) steps are cheap,
// and adding or removing an exam only changes one link instead of shifting items.
// T needs operator< and operator==.
template <typename T>
class SinglyList {
    struct Node {
        T value;
        Node* next;
    };

public:
    SinglyList() = default;
    SinglyList(const SinglyList&) = delete;
    SinglyList(SinglyList&& other) noexcept { swap(other); }
    SinglyList& operator=(SinglyList other) noexcept {
        swap(other);
        return *this;
    }
    ~SinglyList() { clear(); }

    // O(n): walks to the first item that must come after the new one.
    void insertSorted(const T& value) {
        Node** link = &head_;
        while (*link && !(value < (*link)->value)) link = &(*link)->next;
        *link = new Node{value, *link};
        ++count_;
    }

    // Removes the first equal item. O(n).
    bool remove(const T& value) {
        Node** link = &head_;
        while (*link && !((*link)->value == value)) link = &(*link)->next;
        if (!*link) return false;
        Node* old = *link;
        *link = old->next;
        delete old;
        --count_;
        return true;
    }

    // Counts items that pass a test, for example "exam is on day 3". O(n).
    template <typename Test>
    int countIf(Test test) const {
        int found = 0;
        for (const Node* node = head_; node; node = node->next)
            if (test(node->value)) ++found;
        return found;
    }

    template <typename Visit>
    void forEach(Visit visit) const {
        for (const Node* node = head_; node; node = node->next) visit(node->value);
    }

    void clear() {
        while (head_) {
            Node* old = head_;
            head_ = head_->next;
            delete old;
        }
        count_ = 0;
    }

    int size() const { return count_; }
    bool empty() const { return head_ == nullptr; }

private:
    void swap(SinglyList& other) noexcept {
        std::swap(head_, other.head_);
        std::swap(count_, other.count_);
    }

    Node* head_ = nullptr;
    int count_ = 0;
};
