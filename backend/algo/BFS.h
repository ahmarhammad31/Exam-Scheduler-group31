#pragma once
#include <cstddef>
#include "../ds/DynamicArray.h"
#include "../ds/Graph.h"

struct Reached {
    int course = -1;
    int distance = 0;
};

// Breadth-first search from one course, up to maxDistance edges away. O(V + E).
// Distance 1 = courses that share students with it, distance 2 = their neighbours, and so on.
// Nearest courses come first, which a depth-first search would not guarantee.
inline DynamicArray<Reached> bfs(const Graph& graph, int start, int maxDistance) {
    DynamicArray<bool> visited(graph.vertexCount(), false);
    DynamicArray<Reached> queue;  // also the result: it ends up in visiting order
    graph.neighbours(start);      // throws if start is not a real course
    visited[start] = true;
    queue.push(Reached{start, 0});

    for (std::size_t next = 0; next < queue.size(); ++next) {
        Reached current = queue[next];
        if (current.distance == maxDistance) continue;
        for (const Edge& edge : graph.neighbours(current.course)) {
            if (visited[edge.to]) continue;
            visited[edge.to] = true;
            queue.push(Reached{edge.to, current.distance + 1});
        }
    }
    return queue;
}

struct Clash {
    int course = -1;  // -1 means there is no clash
    int students = 0;
};

// The course in targetSlot that shares the most students with `course`. O(degree).
// Gives the reason for a rejected move: "would clash 14 students with CS-301".
inline Clash findWorstClash(const Graph& graph, const DynamicArray<int>& slots, int course,
                            int targetSlot) {
    Clash worst;
    for (const Edge& edge : graph.neighbours(course))
        if (slots[edge.to] == targetSlot && edge.weight > worst.students)
            worst = Clash{edge.to, edge.weight};
    return worst;
}
