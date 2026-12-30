#pragma once
#include <cstdint>
#include <stdexcept>
#include <string>

#include "../ds/DynamicArray.h"
#include "../ds/MinHeap.h"

// Huffman coding: bytes that appear often get short codes and rare ones get long codes.
// The two rarest nodes are joined again and again (min-heap) until one tree is left. Left is 0, right is 1.
// Compressed text = original size, table of byte counts, then the bits. The reader builds the same tree
// from the counts. O(n + k log k) for n bytes with k different values.
namespace huffman {

struct Node {
    int byte = -1;  // -1 for a joined node
    int left = -1;
    int right = -1;
};

struct Candidate {
    std::uint64_t count = 0;
    int node = 0;
    bool operator<(const Candidate& other) const {
        return count != other.count ? count < other.count : node < other.node;
    }
};

// Returns the nodes. The root is the last one. There must be at least one count above 0.
inline DynamicArray<Node> buildTree(const DynamicArray<std::uint32_t>& counts) {
    DynamicArray<Node> nodes;
    MinHeap<Candidate> heap;
    for (int byte = 0; byte < 256; ++byte) {
        if (counts[byte] == 0) continue;
        heap.push(Candidate{counts[byte], static_cast<int>(nodes.size())});
        nodes.push(Node{byte, -1, -1});
    }
    if (heap.size() == 1) {  // a single kind of byte still needs a code with one bit
        nodes.push(Node{-1, 0, 0});
        return nodes;
    }
    while (heap.size() > 1) {
        Candidate a = heap.pop(), b = heap.pop();
        heap.push(Candidate{a.count + b.count, static_cast<int>(nodes.size())});
        nodes.push(Node{-1, a.node, b.node});
    }
    return nodes;
}

inline void findCodes(const DynamicArray<Node>& nodes, int at, const std::string& code, DynamicArray<std::string>& codes) {
    const Node& node = nodes[at];
    if (node.byte >= 0) {
        codes[node.byte] = code;
        return;
    }
    findCodes(nodes, node.left, code + '0', codes);
    if (node.right != node.left) findCodes(nodes, node.right, code + '1', codes);
}

inline void addNumber(std::string& out, std::uint32_t number) {
    for (int shift = 0; shift < 32; shift += 8) out += static_cast<char>(number >> shift & 255);
}

inline std::uint32_t readNumber(const std::string& text, std::size_t& at) {
    if (at + 4 > text.size()) throw std::runtime_error("the compressed data is cut short");
    std::uint32_t number = 0;
    for (int shift = 0; shift < 32; shift += 8)
        number |= static_cast<std::uint32_t>(static_cast<unsigned char>(text[at++])) << shift;
    return number;
}

inline std::string compress(const std::string& text) {
    if (text.size() > 0x7FFFFFFF) throw std::length_error("too much data to compress");
    std::string out;
    addNumber(out, static_cast<std::uint32_t>(text.size()));
    if (text.empty()) return out;

    DynamicArray<std::uint32_t> counts(256, 0);
    for (unsigned char byte : text) ++counts[byte];
    for (std::uint32_t count : counts) addNumber(out, count);

    DynamicArray<Node> nodes = buildTree(counts);
    DynamicArray<std::string> codes(256, "");
    findCodes(nodes, static_cast<int>(nodes.size()) - 1, "", codes);

    unsigned buffer = 0;
    int used = 0;
    for (unsigned char byte : text) {
        for (char bit : codes[byte]) {
            buffer = buffer << 1 | static_cast<unsigned>(bit == '1');
            if (++used == 8) {
                out += static_cast<char>(buffer);
                buffer = 0;
                used = 0;
            }
        }
    }
    if (used > 0) out += static_cast<char>(buffer << (8 - used));
    return out;
}

// Throws if the data is damaged.
inline std::string decompress(const std::string& packed) {
    std::size_t at = 0;
    std::uint32_t size = readNumber(packed, at);
    std::string text;
    if (size == 0) return text;

    DynamicArray<std::uint32_t> counts(256, 0);
    std::uint64_t total = 0;
    for (std::uint32_t& count : counts) {
        count = readNumber(packed, at);
        total += count;
    }
    // Every byte needs at least one bit, so a damaged size cannot make us reserve too much memory.
    if (total != size || size > (packed.size() - at) * 8) throw std::runtime_error("the compressed data is damaged");

    DynamicArray<Node> nodes = buildTree(counts);
    int root = static_cast<int>(nodes.size()) - 1, node = root;
    text.reserve(size);
    for (; at < packed.size() && text.size() < size; ++at) {
        for (int shift = 7; shift >= 0 && text.size() < size; --shift) {
            node = packed[at] >> shift & 1 ? nodes[node].right : nodes[node].left;
            if (nodes[node].byte < 0) continue;
            text += static_cast<char>(nodes[node].byte);
            node = root;
        }
    }
    if (text.size() != size) throw std::runtime_error("the compressed data is cut short");
    return text;
}

}  // namespace huffman
