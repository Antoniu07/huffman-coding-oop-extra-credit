#ifndef HUFFMAN_H
#define HUFFMAN_H

#include "node.h"
#include "code.h"
#include "defines.h"
#include <cstdint>

class HuffmanCoding {
public:
    // Build a Huffman tree from a histogram of ALPHABET (256) entries.
    // Returns the root node of the tree.
    static Node *buildTree(uint64_t histogram[ALPHABET]);

    // Fill the code table (array of 256 Codes) by traversing the Huffman tree.
    static void buildCodes(Node *root, Code table[ALPHABET]);

    // Reconstruct a Huffman tree from its post-order dump (array of bytes).
    // nbytes = length of the dump.
    static Node *rebuildTree(uint8_t *treeDump, uint16_t nbytes);

private:
    // Recursive helper for buildCodes — performs post-order traversal
    static void buildCodesHelper(Node *node, Code &c, Code table[ALPHABET]);
};

#endif
