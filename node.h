#ifndef NODE_H
#define NODE_H

#include <cstdint>

class Node {
public:
    Node *left;
    Node *right;
    uint8_t symbol;
    uint64_t frequency;

    // Parameterized constructor
    Node(uint8_t symbol, uint64_t frequency);

    // Destructor - recursively deletes children
    ~Node();

    // Returns true if the node is a leaf (no children)
    bool isLeaf() const;
};

// Joins two nodes into a parent. Left becomes left child, right becomes right child.
// Parent symbol is '$', frequency is sum of children.
Node *node_join(Node *left, Node *right);

// Comparator for the priority queue (min-heap by frequency)
struct NodeCompare {
    bool operator()(const Node *a, const Node *b) const;
};

#endif
