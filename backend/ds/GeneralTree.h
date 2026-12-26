#pragma once
#include <cstddef>
#include <utility>
#include "DynamicArray.h"

// Tree where a node can have any number of children.
// Holds university -> department -> programme -> course.
template <typename T>
class GeneralTree {
public:
    struct Node {
        explicit Node(T v) : value(std::move(v)) {}
        T value;
        DynamicArray<Node*> children;
    };

    explicit GeneralTree(T rootValue) : root_(new Node(std::move(rootValue))) {}
    GeneralTree(const GeneralTree&) = delete;
    GeneralTree& operator=(const GeneralTree&) = delete;
    ~GeneralTree() { destroy(root_); }

    Node* root() { return root_; }

    // Returns the child with this value and adds it first if it is missing. O(children).
    Node* findOrAddChild(Node* parent, const T& value) {
        for (Node* child : parent->children)
            if (child->value == value) return child;
        Node* child = new Node(value);
        parent->children.push(child);
        return child;
    }

    // Parent before its children: the order of an indented menu. O(n).
    // visit(value, depth)
    template <typename Visit>
    void preOrder(Visit visit) const {
        preOrder(root_, 0, visit);
    }

    // One full level at a time: all departments, then all programmes, and so on. O(n).
    // visit(value, depth)
    template <typename Visit>
    void levelOrder(Visit visit) const {
        struct Item {
            const Node* node = nullptr;
            int depth = 0;
        };
        DynamicArray<Item> queue;  // `next` marks the front, so nothing has to shift
        queue.push(Item{root_, 0});
        for (std::size_t next = 0; next < queue.size(); ++next) {
            Item item = queue[next];
            visit(item.node->value, item.depth);
            for (const Node* child : item.node->children) queue.push(Item{child, item.depth + 1});
        }
    }

private:
    template <typename Visit>
    static void preOrder(const Node* node, int depth, Visit& visit) {
        visit(node->value, depth);
        for (const Node* child : node->children) preOrder(child, depth + 1, visit);
    }

    static void destroy(Node* node) {
        for (Node* child : node->children) destroy(child);
        delete node;
    }

    Node* root_;
};
