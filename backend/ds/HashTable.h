#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

#include "DynamicArray.h"

// Turns text into a number (FNV-1a). Every character and its position change the result,
// so "CS-201" and "CS-210" get different values. O(length).
inline std::uint64_t hashKey(const std::string& text) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (unsigned char letter : text) {
        hash ^= letter;
        hash *= 1099511628211ULL;
    }
    return hash;
}

inline std::uint64_t hashKey(std::uint32_t number) {
    std::uint64_t hash = number * 11400714819323198485ULL;
    return hash ^ (hash >> 32);
}

// Hash table with chaining: keys that land in the same bucket share a small linked list.
// When it is 75% full, the number of buckets doubles and every key is placed again (rehashing).
// This keeps the lists short, so set, find and remove are O(1) on average.
// The worst case is O(n), if every key landed in one bucket. The keys have no order.
template <typename Key, typename Value>
class HashTable {
public:
    HashTable() : buckets_(FIRST_SIZE, nullptr) {}
    HashTable(const HashTable&) = delete;
    HashTable& operator=(const HashTable&) = delete;
    ~HashTable() { clear(); }

    // Adds the key, or replaces its value. Returns true if the key is new.
    bool set(const Key& key, Value value) {
        if (Value* existing = find(key)) {
            *existing = std::move(value);
            return false;
        }
        if ((count_ + 1) * 4 > buckets_.size() * 3) rehash(buckets_.size() * 2);
        Node*& first = buckets_[bucketOf(key)];
        first = new Node{key, std::move(value), first};
        ++count_;
        return true;
    }

    // Pointer to the value, or nullptr if the key is missing.
    // The pointer stays valid until this key is removed. Rehashing does not move values.
    Value* find(const Key& key) {
        for (Node* node = buckets_[bucketOf(key)]; node; node = node->next)
            if (node->key == key) return &node->value;
        return nullptr;
    }
    const Value* find(const Key& key) const { return const_cast<HashTable*>(this)->find(key); }

    bool contains(const Key& key) const { return find(key) != nullptr; }

    bool remove(const Key& key) {
        Node** link = &buckets_[bucketOf(key)];
        while (*link && !((*link)->key == key)) link = &(*link)->next;
        if (!*link) return false;
        Node* old = *link;
        *link = old->next;
        delete old;
        --count_;
        return true;
    }

    // Visits every pair, in no particular order. visit(key, value). O(n)
    // Do not add or remove keys inside visit.
    template <typename Visit>
    void forEach(Visit visit) const {
        for (const Node* first : buckets_)
            for (const Node* node = first; node; node = node->next) visit(node->key, node->value);
    }

    void clear() {
        for (Node*& first : buckets_) {
            while (first) {
                Node* old = first;
                first = first->next;
                delete old;
            }
        }
        count_ = 0;
    }

    std::size_t size() const { return count_; }
    std::size_t bucketCount() const { return buckets_.size(); }

    // Length of the longest list. Shows how well the hash function spreads the keys. O(n)
    std::size_t longestChain() const {
        std::size_t longest = 0;
        for (const Node* first : buckets_) {
            std::size_t length = 0;
            for (const Node* node = first; node; node = node->next) ++length;
            if (length > longest) longest = length;
        }
        return longest;
    }

private:
    static constexpr std::size_t FIRST_SIZE = 16;

    struct Node {
        Key key;
        Value value;
        Node* next;
    };

    std::size_t bucketOf(const Key& key) const {
        return static_cast<std::size_t>(hashKey(key) % buckets_.size());
    }

    // Moves the existing nodes into a bigger array. No key or value is copied. O(n)
    void rehash(std::size_t newSize) {
        DynamicArray<Node*> old(newSize, nullptr);
        std::swap(old, buckets_);  // buckets_ is now the bigger, empty array
        for (Node* node : old) {
            while (node) {
                Node* next = node->next;
                Node*& first = buckets_[bucketOf(node->key)];
                node->next = first;
                first = node;
                node = next;
            }
        }
    }

    DynamicArray<Node*> buckets_;
    std::size_t count_ = 0;
};
