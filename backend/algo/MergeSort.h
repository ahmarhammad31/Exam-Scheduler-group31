#pragma once
#include <cstddef>
#include <utility>
#include "../ds/DynamicArray.h"

// Merge sort: O(n log n) in every case, O(n) extra space.
// It is stable: items that compare equal keep their original order.
// comesFirst(a, b) returns true when a must be placed before b.

template <typename T, typename Compare>
void mergeSortRange(DynamicArray<T>& items, DynamicArray<T>& temp, std::size_t left,
                    std::size_t right, Compare& comesFirst) {  // sorts [left, right)
    if (right - left < 2) return;
    std::size_t middle = left + (right - left) / 2;
    mergeSortRange(items, temp, left, middle, comesFirst);
    mergeSortRange(items, temp, middle, right, comesFirst);

    std::size_t a = left, b = middle;
    for (std::size_t out = left; out < right; ++out) {
        // Take from the right half only if it is strictly first. This keeps the sort stable.
        bool takeRight = a == middle || (b < right && comesFirst(items[b], items[a]));
        temp[out] = std::move(takeRight ? items[b++] : items[a++]);
    }
    for (std::size_t i = left; i < right; ++i) items[i] = std::move(temp[i]);
}

template <typename T, typename Compare>
void mergeSort(DynamicArray<T>& items, Compare comesFirst) {
    DynamicArray<T> temp(items.size(), T());
    mergeSortRange(items, temp, 0, items.size(), comesFirst);
}
