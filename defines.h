#ifndef DEFINES_H
#define DEFINES_H

#include <cstdint>

#define BLOCK        4096        // 4KB blocks - read blocks of data from the file
#define ALPHABET     256         // ASCII + Extended ASCII
#define MAGIC        0xDEADEAEF // 32-bit magic number -> to verify this is a Huffman-compressed file
#define MAX_CODE_SIZE (ALPHABET / 8) // Bytes for a maximum, 256-bit code
#define MAX_TREE_SIZE (3 * ALPHABET - 1) // Maximum Huffman tree dump size

// Header written at the start of every compressed file
struct Header {
    uint32_t signature;   // Must be MAGIC
    uint16_t tree_size;   // Bytes in the Huffman tree dump
    uint64_t file_size;   // Original (uncompressed) file size in bytes
};

#endif
