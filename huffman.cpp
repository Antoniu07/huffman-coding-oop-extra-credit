#include "huffman.h"
#include <queue>
#include <stack>

// Build the Huffman tree from a frequency histogram.
Node *HuffmanCoding::buildTree(uint64_t histogram[ALPHABET]) {
    // Min-heap priority queue: smallest frequency = highest priority
    std::priority_queue<Node *, std::vector<Node *>, NodeCompare> pq;

    // Create a leaf node for every symbol that has frequency > 0
    for (int i = 0; i < ALPHABET; i++) {
        if (histogram[i] > 0) {
            pq.push(new Node(static_cast<uint8_t>(i), histogram[i]));
        }
    }

    // Repeatedly join the two smallest nodes until one remains
    while (pq.size() > 1) {
        Node *left = pq.top();  pq.pop();
        Node *right = pq.top(); pq.pop();
        pq.push(node_join(left, right));
    }

    return pq.top(); // The root of the Huffman tree
}

// Public entry point: create an empty Code and start traversal
void HuffmanCoding::buildCodes(Node *root, Code table[ALPHABET]) {
    Code c;
    buildCodesHelper(root, c, table);
}

// Pre-order traversal to assign codes.
// Going left = push 0, going right = push 1.
void HuffmanCoding::buildCodesHelper(Node *node, Code &c, Code table[ALPHABET]) {
    if (node == nullptr) return;

    if (node->isLeaf()) {
        // This leaf's code is whatever is currently in c
        table[node->symbol] = c;
        return;
    }

    // Go left: push 0
    c.pushBit(0);
    buildCodesHelper(node->left, c, table);
    uint8_t popped;
    c.popBit(&popped);

    // Go right: push 1
    c.pushBit(1);
    buildCodesHelper(node->right, c, table);
    c.popBit(&popped);
}

// Rebuild the Huffman tree from its post-order dump.
// Format: 'L' followed by symbol byte = leaf, 'I' = interior node.
// The dump can be untrusted input, so validate each step and return nullptr
// (after freeing what was built) on anything malformed.
Node *HuffmanCoding::rebuildTree(uint8_t *treeDump, uint16_t nbytes) {
    std::stack<Node *> stk;

    // free any partial subtrees left on the stack, then bail
    auto fail = [&stk]() -> Node * {
        while (!stk.empty()) { delete stk.top(); stk.pop(); }
        return nullptr;
    };

    for (uint16_t i = 0; i < nbytes; i++) {
        if (treeDump[i] == 'L') {
            // A leaf marker must be followed by its symbol byte.
            if (i + 1 >= nbytes) return fail();
            i++;
            stk.push(new Node(treeDump[i], 0));
        } else if (treeDump[i] == 'I') {
            // An interior marker needs two subtrees already on the stack.
            if (stk.size() < 2) return fail();
            Node *right = stk.top(); stk.pop();
            Node *left  = stk.top(); stk.pop();
            stk.push(node_join(left, right));
        } else {
            // Any other byte means the dump is corrupt.
            return fail();
        }
    }

    // A well-formed dump collapses to exactly one node: the root.
    if (stk.size() != 1) return fail();
    return stk.top();
}
