#pragma once
#include "../ds/DynamicArray.h"
#include "../ds/Graph.h"
#include "MergeSort.h"
#include "Repair.h"

struct ColoringResult {
    DynamicArray<int> slots;     // slots[course] = slot number, or UNPLACED
    DynamicArray<int> unplaced;  // courses that did not fit anywhere
};

// Greedy graph colouring: a colour is an exam slot, and joined courses never share one.
// Courses with the most conflicts go first, because they have the fewest slots to choose from.
// Finding the best colouring is NP-hard, so this gives a good answer quickly, not a perfect one.
// Without repairs: O(V log V) to sort, then O(slots * E) to place.
template <typename Rules>
ColoringResult colorGraph(const Graph& graph, int slotCount, int repairDepth, Rules& rules) {
    ColoringResult result;
    result.slots = DynamicArray<int>(graph.vertexCount(), UNPLACED);

    DynamicArray<int> order;
    for (int course = 0; course < graph.vertexCount(); ++course) order.push(course);
    mergeSort(order, [&](int a, int b) { return graph.degree(a) > graph.degree(b); });

    SlotPlacer<Rules> placer(graph, result.slots, slotCount, rules);
    for (int course : order)
        if (!placer.placeWithRepair(course, repairDepth)) result.unplaced.push(course);
    return result;
}
