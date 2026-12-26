#pragma once
#include <utility>

// Self-balancing search tree. The heights of the two sides of any node differ by at most 1,
// so insert, remove and findCeiling are O(log n), even when keys arrive in sorted order.
// Key needs operator<. Equal keys are stored once.
template <typename Key>
class AVLTree {
public:
    AVLTree() = default;
    AVLTree(const AVLTree&) = delete;
    AVLTree(AVLTree&& other) noexcept { swap(other); }
    AVLTree& operator=(AVLTree other) noexcept {
        swap(other);
        return *this;
    }
    ~AVLTree() { destroy(root_); }

    bool insert(const Key& key) {
        bool added = false;
        root_ = insert(root_, key, added);
        if (added) ++count_;
        return added;
    }

    bool remove(const Key& key) {
        bool removed = false;
        root_ = remove(root_, key, removed);
        if (removed) --count_;
        return removed;
    }

    // Smallest key that is not less than the given one, or nullptr.
    // Used to find the smallest room that still fits an exam.
    const Key* findCeiling(const Key& key) const {
        const Key* best = nullptr;
        const Node* node = root_;
        while (node) {
            if (node->key < key) {
                node = node->right;
            } else {
                best = &node->key;
                node = node->left;
            }
        }
        return best;
    }

    // Largest key, or nullptr. Used when an exam must be split over several rooms.
    const Key* findMax() const {
        const Node* node = root_;
        while (node && node->right) node = node->right;
        return node ? &node->key : nullptr;
    }

    // In-order traversal: visits the keys from smallest to largest. O(n).
    template <typename Visit>
    void forEach(Visit visit) const {
        inOrder(root_, visit);
    }

    int size() const { return count_; }
    int height() const { return heightOf(root_); }

private:
    struct Node {
        explicit Node(const Key& k) : key(k) {}
        Key key;
        Node* left = nullptr;
        Node* right = nullptr;
        int height = 1;
    };

    static int heightOf(const Node* node) { return node ? node->height : 0; }

    static void updateHeight(Node* node) {
        int left = heightOf(node->left);
        int right = heightOf(node->right);
        node->height = 1 + (left > right ? left : right);
    }

    static Node* rotateRight(Node* node) {
        Node* top = node->left;
        node->left = top->right;
        top->right = node;
        updateHeight(node);
        updateHeight(top);
        return top;
    }

    static Node* rotateLeft(Node* node) {
        Node* top = node->right;
        node->right = top->left;
        top->left = node;
        updateHeight(node);
        updateHeight(top);
        return top;
    }

    static Node* rebalance(Node* node) {
        updateHeight(node);
        int balance = heightOf(node->left) - heightOf(node->right);
        if (balance > 1) {
            if (heightOf(node->left->left) < heightOf(node->left->right))
                node->left = rotateLeft(node->left);  // left-right case
            return rotateRight(node);
        }
        if (balance < -1) {
            if (heightOf(node->right->right) < heightOf(node->right->left))
                node->right = rotateRight(node->right);  // right-left case
            return rotateLeft(node);
        }
        return node;
    }

    static Node* insert(Node* node, const Key& key, bool& added) {
        if (!node) {
            added = true;
            return new Node(key);
        }
        if (key < node->key) node->left = insert(node->left, key, added);
        else if (node->key < key) node->right = insert(node->right, key, added);
        return rebalance(node);
    }

    static Node* remove(Node* node, const Key& key, bool& removed) {
        if (!node) return nullptr;
        if (key < node->key) {
            node->left = remove(node->left, key, removed);
        } else if (node->key < key) {
            node->right = remove(node->right, key, removed);
        } else {
            removed = true;
            if (!node->left || !node->right) {
                Node* child = node->left ? node->left : node->right;
                delete node;
                return child;
            }
            Node* next = detachMin(node->right, node->right);
            next->left = node->left;
            next->right = node->right;
            delete node;
            node = next;
        }
        return rebalance(node);
    }

    // Unlinks the smallest node below `node` and returns it. `rest` becomes the remaining tree.
    static Node* detachMin(Node* node, Node*& rest) {
        if (!node->left) {
            rest = node->right;
            return node;
        }
        Node* smallest = detachMin(node->left, node->left);
        rest = rebalance(node);
        return smallest;
    }

    template <typename Visit>
    static void inOrder(const Node* node, Visit& visit) {
        if (!node) return;
        inOrder(node->left, visit);
        visit(node->key);
        inOrder(node->right, visit);
    }

    static void destroy(Node* node) {
        if (!node) return;
        destroy(node->left);
        destroy(node->right);
        delete node;
    }

    void swap(AVLTree& other) noexcept {
        std::swap(root_, other.root_);
        std::swap(count_, other.count_);
    }

    Node* root_ = nullptr;
    int count_ = 0;
};
