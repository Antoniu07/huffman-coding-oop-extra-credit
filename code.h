#ifndef CODE_H
#define CODE_H

#include <cstdint>
#include "defines.h"

class Code {
public:
    uint32_t top;                    // Index of the next open slot (also = number of bits stored)
    uint8_t bits[MAX_CODE_SIZE];     // Array of bytes holding the bits

    Code();

    bool isEmpty() const;
    bool isFull() const;
    uint32_t size() const;

    // Push a bit (0 or 1) onto the code. Returns false if full.
    bool pushBit(uint8_t bit);

    // Pop a bit from the code. Stores the popped bit in *bit. Returns false if empty.
    bool popBit(uint8_t *bit);

    // Get the bit at position i (0-indexed from the bottom of the stack)
    uint8_t getBit(uint32_t i) const;
};

#endif
