#ifndef IO_H
#define IO_H

#include <cstdint>
#include <cstdio>
#include "defines.h"
#include "code.h"

// Buffered bit-writer: accumulates bits in a buffer, flushes in BLOCK-sized chunks
class BitWriter {
public:
    FILE *file;
    uint8_t buffer[BLOCK];
    uint32_t bitIndex; // next bit position to write into

    BitWriter(FILE *f);

    // Write a single bit (0 or 1)
    void writeBit(uint8_t bit);

    // Write all bits of a Code object
    void writeCode(const Code &c);

    // Flush remaining buffered bits to the file (pads last byte with 0s)
    void flush();
};

// Buffered bit-reader: reads BLOCK-sized chunks, serves individual bits
class BitReader {
public:
    FILE *file;
    uint8_t buffer[BLOCK];
    uint32_t bitIndex;   // next bit position to read
    uint32_t bitsEnd;    // total valid bits currently in buffer

    BitReader(FILE *f);

    // Read a single bit. Returns false on EOF.
    bool readBit(uint8_t *bit);
};

#endif
