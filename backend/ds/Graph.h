#pragma once
#include <stdexcept>
#include "DynamicArray.h"

struct Edge {
    int to = -1;
    int weight = 0;  // number of students who take both courses
};

// Undirected weighted graph stored as adjacency lists.
// Vertex = course, edge = two courses that share at least one student.
// Space is O(V + E). An adjacency matrix would always need O(V * V).
class Graph {
public:
    explicit Graph(int vertexCount = 0) {
        for (int i = 0; i < vertexCount; ++i) addVertex();
    }

    int addVertex() {
        neighbours_.push(DynamicArray<Edge>());
        return vertexCount() - 1;
    }

    // Adds shared students between a and b. O(degree), because it looks for an existing edge.
    void addEdge(int a, int b, int students = 1) {
        if (a == b) throw std::invalid_argument("a course cannot conflict with itself");
        if (students <= 0) throw std::invalid_argument("an edge needs at least one student");
        checkVertex(a);
        checkVertex(b);
        addOneWay(a, b, students);
        addOneWay(b, a, students);
    }

    // Students shared by a and b, or 0 when there is no edge. O(degree).
    int weight(int a, int b) const {
        for (const Edge& edge : neighbours(a))
            if (edge.to == b) return edge.weight;
        return 0;
    }

    const DynamicArray<Edge>& neighbours(int v) const {
        checkVertex(v);
        return neighbours_[v];
    }

    int degree(int v) const { return static_cast<int>(neighbours(v).size()); }
    int vertexCount() const { return static_cast<int>(neighbours_.size()); }

private:
    void checkVertex(int v) const {
        if (v < 0 || v >= vertexCount()) throw std::out_of_range("no such vertex in the graph");
    }

    void addOneWay(int from, int to, int students) {
        for (Edge& edge : neighbours_[from]) {
            if (edge.to == to) {
                edge.weight += students;
                return;
            }
        }
        neighbours_[from].push(Edge{to, students});
    }

    DynamicArray<DynamicArray<Edge>> neighbours_;
};
