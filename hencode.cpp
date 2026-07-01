
#include <iostream>
#include <cstdio>
#include <cstring>
#include "defines.h"
#include "node.h"
#include "code.h"
#include "huffman.h"
#include "io.h"

// Post-order traversal: dump the tree structure to the output file.
// Leaf → write 'L' then the symbol byte.  Interior → write 'I'.
static void dumpTree(FILE *out, Node *node) {
    if (node == nullptr) return;
    dumpTree(out, node->left);
    dumpTree(out, node->right);

    if (node->isLeaf()) {
        uint8_t L = 'L';
        fwrite(&L, 1, 1, out);
        fwrite(&node->symbol, 1, 1, out);
    } else {
        uint8_t I = 'I';
        fwrite(&I, 1, 1, out);
    }
}

// Count unique symbols that have frequency > 0
static uint16_t countUniqueSymbols(uint64_t histogram[ALPHABET]) {
    uint16_t count = 0;
    for (int i = 0; i < ALPHABET; i++) {
        if (histogram[i] > 0) count++;
    }
    return count;
}

static void printHelp() {
    std::cout << "Usage: hencode [options]\n"
              << "  -h           Print this help message\n"
              << "  -i infile    Input file to encode (default: stdin)\n"
              << "  -o outfile   Output file for compressed data\n"
              << "  -s           Print compression statistics\n";
}

int main(int argc, char *argv[]) {
    const char *infileName = nullptr;
    const char *outfileName = nullptr;
    bool showStats = false;

    // Parse command-line arguments
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0) {
            printHelp();
            return 0;
        } else if (strcmp(argv[i], "-i") == 0 && i + 1 < argc) {
            infileName = argv[++i];
        } else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            outfileName = argv[++i];
        } else if (strcmp(argv[i], "-s") == 0) {
            showStats = true;
        }
    }

    // Open input (default: stdin)
    FILE *infile = stdin;
    if (infileName) {
        infile = fopen(infileName, "rb");
        if (!infile) {
            std::cerr << "Error: cannot open input file " << infileName << "\n";
            return 1;
        }
    }

    // ---- Step 1: Build histogram ----
    uint64_t histogram[ALPHABET] = {0};
    uint8_t readBuf[BLOCK];
    size_t bytesRead;
    while ((bytesRead = fread(readBuf, 1, BLOCK, infile)) > 0) {
        for (size_t j = 0; j < bytesRead; j++) {
            histogram[readBuf[j]]++;
        }
    }

    // Step 2: Ensure at least two symbols exist (element 0 and 255)
    histogram[0]++;
    histogram[255]++;

    // Get original file size
    uint64_t fileSize = 0;
    for (int i = 0; i < ALPHABET; i++) {
        fileSize += histogram[i];
    }
    // Subtract the 2 we artificially added
    fileSize -= 2;

    // ---- Step 3: Build Huffman tree ----
    Node *root = HuffmanCoding::buildTree(histogram);

    // ---- Step 4: Build code table ----
    Code table[ALPHABET];
    HuffmanCoding::buildCodes(root, table);

    // ---- Step 5: Construct header ----
    uint16_t uniqueSymbols = countUniqueSymbols(histogram);
    Header header{};   // zero-init so the struct's padding bytes aren't written to the file
    header.signature = MAGIC;
    header.tree_size = (3 * uniqueSymbols) - 1;
    header.file_size = fileSize;

    // Open output file
    FILE *outfile = stdout;
    if (outfileName) {
        outfile = fopen(outfileName, "wb");
        if (!outfile) {
            std::cerr << "Error: cannot open output file " << outfileName << "\n";
            delete root;
            if (infile != stdin) fclose(infile);
            return 1;
        }
    }

    // ---- Step 6: Write header ----
    fwrite(&header, sizeof(Header), 1, outfile);

    // ---- Step 7: Dump the tree (post-order traversal) ----
    dumpTree(outfile, root);

    // ---- Step 8: Encode the file — rewind input and write codes ----
    rewind(infile);
    BitWriter writer(outfile);

    while ((bytesRead = fread(readBuf, 1, BLOCK, infile)) > 0) {
        for (size_t j = 0; j < bytesRead; j++) {
            writer.writeCode(table[readBuf[j]]);
        }
    }
    writer.flush();

    // ---- Step 9: Close files ----
    if (infile != stdin) fclose(infile);

    // Get compressed size before closing
    long compressedSize = ftell(outfile);
    if (outfile != stdout) fclose(outfile);

    // ---- Print statistics if requested ----
    if (showStats) {
        double saving = 100.0 * (1.0 - (double)compressedSize / (double)fileSize);
        std::cerr << "Uncompressed file size: " << fileSize << " bytes\n";
        std::cerr << "Compressed file size:   " << compressedSize << " bytes\n";
        std::cerr << "Space saving:           " << saving << "%\n";
    }

    delete root;
    return 0;
}
