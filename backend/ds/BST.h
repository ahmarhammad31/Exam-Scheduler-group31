#pragma once
#include <utility>

// Plain binary search tree: smaller keys on the left, larger keys on the right.
// find is O(height). That is O(log n) if the keys arrive in a mixed order, but O(n) if they arrive
// sorted, because this tree does not balance itself. The Index therefore adds the middle key first.
// Used for searching: all codes that start with "CS-2" are next to each other in the tree.
template <typename Key, typename Value>
class BST {
public:
    BST() = default;
    BST(const BST&) = delete;
    BST& operator=(const BST&) = delete;
    ~BST() { destroy(root_); }

    // Adds the key, or replaces its value. Returns true if the key is new.
    bool insert(const Key& key, Value value) {
        Node** link = &root_;
        while (*link) {
            if (key < (*link)->key) link = &(*link)->left;
            else if ((*link)->key < key) link = &(*link)->right;
            else {
                (*link)->value = std::move(value);
                return false;
            }
        }
        *link = new Node{key, std::move(value)};
        ++count_;
        return true;
    }

    const Value* find(const Key& key) const {
        const Node* node = root_;
        while (node) {
            if (key < node->key) node = node->left;
            else if (node->key < key) node = node->right;
            else return &node->value;
        }
        return nullptr;
    }

    // In-order visit of all keys that are not less than `from`. visit(key, value) returns false to stop.
    // O(height + visited)
    template <typename Visit>
    void visitFrom(const Key& from, Visit visit) const {
        visitFrom(root_, from, visit);
    }

    int size() const { return count_; }
    int height() const { return height(root_); }

private:
    struct Node {
        Key key;
        Value value;
        Node* left = nullptr;
        Node* right = nullptr;
    };

    template <typename Visit>
    static bool visitFrom(const Node* node, const Key& from, Visit& visit) {
        if (!node) return true;
        if (node->key < from) return visitFrom(node->right, from, visit);
        return visitFrom(node->left, from, visit) && visit(node->key, node->value) &&
               visitFrom(node->right, from, visit);
    }

    static int height(const Node* node) {
        if (!node) return 0;
        int left = height(node->left), right = height(node->right);
        return 1 + (left > right ? left : right);
    }

    static void destroy(Node* node) {
        if (!node) return;
        destroy(node->left);
        destroy(node->right);
        delete node;
    }

    Node* root_ = nullptr;
    int count_ = 0;
};
