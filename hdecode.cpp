#include <iostream>
#include <cstdio>
#include <cstring>
#include "defines.h"
#include "node.h"
#include "huffman.h"
#include "io.h"

static void printHelp() {
    std::cout << "Usage: hdecode [options]\n"
              << "  -h           Print this help message\n"
              << "  -i infile    Input file to decode\n"
              << "  -o outfile   Output file for decompressed data (default: stdout)\n"
              << "  -s           Print decompression statistics\n";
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

    // Open input file
    FILE *infile = stdin;
    if (infileName) {
        infile = fopen(infileName, "rb");
        if (!infile) {
            std::cerr << "Error: cannot open input file " << infileName << "\n";
            return 1;
        }
    }

    // ---- Step 1: Read and verify header ----
    // Input may be any uploaded file, so validate as we go.
    Header header;
    if (fread(&header, sizeof(Header), 1, infile) != 1) {
        std::cerr << "Error: file is too small to contain a valid header.\n";
        if (infile != stdin) fclose(infile);
        return 1;
    }

    if (header.signature != MAGIC) {
        std::cerr << "Error: invalid file. Magic number does not match (expected 0xDEADEAEF).\n";
        if (infile != stdin) fclose(infile);
        return 1;
    }

    // tree_size comes from the file, so reject implausible values before allocating.
    if (header.tree_size == 0 || header.tree_size > MAX_TREE_SIZE) {
        std::cerr << "Error: invalid tree size in header.\n";
        if (infile != stdin) fclose(infile);
        return 1;
    }

    // ---- Step 2: Read tree dump and reconstruct the Huffman tree ----
    uint8_t *treeDump = new uint8_t[header.tree_size];
    if (fread(treeDump, 1, header.tree_size, infile) != header.tree_size) {
        std::cerr << "Error: truncated tree dump.\n";
        delete[] treeDump;
        if (infile != stdin) fclose(infile);
        return 1;
    }

    Node *root = HuffmanCoding::rebuildTree(treeDump, header.tree_size);
    delete[] treeDump;

    // rebuildTree returns nullptr on a malformed dump; a single leaf (no
    // interior nodes) also can't be decoded by the walk below.
    if (root == nullptr || root->isLeaf()) {
        std::cerr << "Error: malformed Huffman tree.\n";
        delete root;
        if (infile != stdin) fclose(infile);
        return 1;
    }

    // Open output file (default: stdout)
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

    // ---- Step 3: Decode bits one at a time ----
    BitReader reader(infile);
    Node *current = root;
    uint64_t decoded = 0;
    uint8_t bit;

    while (decoded < header.file_size) {
        if (!reader.readBit(&bit)) break;

        if (bit == 0) {
            current = current->left;
        } else {
            current = current->right;
        }

        // if a malformed tree let us walk off the end, stop instead of dereferencing null
        if (current == nullptr) {
            std::cerr << "Error: corrupt compressed data.\n";
            break;
        }

        if (current->isLeaf()) {
            fwrite(&current->symbol, 1, 1, outfile);
            decoded++;
            current = root; // restart from root
        }
    }

    // ---- Step 4: Close files ----
    if (infile != stdin) fclose(infile);

    long compressedSize = 0;
    if (infileName) {
        FILE *tmp = fopen(infileName, "rb");
        if (tmp) {
            fseek(tmp, 0, SEEK_END);
            compressedSize = ftell(tmp);
            fclose(tmp);
        }
    }

    if (outfile != stdout) fclose(outfile);

    // ---- Print statistics if requested ----
    if (showStats) {
        double saving = header.file_size
            ? 100.0 * (1.0 - (double)compressedSize / (double)header.file_size)
            : 0.0;
        std::cerr << "Compressed file size:   " << compressedSize << " bytes\n";
        std::cerr << "Decompressed file size: " << header.file_size << " bytes\n";
        std::cerr << "Space saving:           " << saving << "%\n";
    }

    delete root;
    return 0;
}
