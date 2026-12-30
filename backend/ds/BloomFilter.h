#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

#include "DynamicArray.h"
#include "HashTable.h"

// Answers "have we seen this text?" with a few bits per item instead of the text itself.
// "No" is always right. "Yes" can be wrong for about 1 in 100 items, so a yes is checked again in
// the real data. add and mayContain are O(HASHES), however many items there are.
class BloomFilter {
public:
    // 10 bits per item with 7 hash functions gives about 1% wrong answers.
    explicit BloomFilter(std::size_t expectedItems) : bits_((expectedItems + 1) * 10 / 64 + 1, 0) {}

    void add(const std::string& text) {
        forEachBit(text, [this](std::size_t bit) {
            bits_[bit / 64] |= std::uint64_t{1} << (bit % 64);
            return true;
        });
    }

    bool mayContain(const std::string& text) const {
        return forEachBit(text, [this](std::size_t bit) { return (bits_[bit / 64] >> (bit % 64) & 1) != 0; });
    }

private:
    static constexpr int HASHES = 7;

    // Makes all positions from two hashes: a, a + b, a + 2b, and so on.
    template <typename Test>
    bool forEachBit(const std::string& text, Test test) const {
        std::uint64_t a = hashKey(text);
        std::uint64_t b = hashKey(text + '#') | 1;
        for (int i = 0; i < HASHES; ++i, a += b)
            if (!test(static_cast<std::size_t>(a % (bits_.size() * 64)))) return false;
        return true;
    }

    DynamicArray<std::uint64_t> bits_;
};
