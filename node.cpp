#include "node.h"

Node::Node(uint8_t symbol, uint64_t frequency)
    : left(nullptr), right(nullptr), symbol(symbol), frequency(frequency) {}

Node::~Node() {
    delete left;
    delete right;
}

bool Node::isLeaf() const {
    return left == nullptr && right == nullptr;
}

Node *node_join(Node *left, Node *right) {
    Node *parent = new Node('$', left->frequency + right->frequency);
    parent->left = left;
    parent->right = right;
    return parent;
}

// For std::priority_queue: returns true if a has HIGHER frequency than b,
// because priority_queue is a max-heap by default — we want a min-heap.
bool NodeCompare::operator()(const Node *a, const Node *b) const {
    return a->frequency > b->frequency;
}
