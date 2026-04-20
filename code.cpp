#include "code.h"
#include <cstring>

Code::Code() : top(0) {
    memset(bits, 0, MAX_CODE_SIZE);
}

bool Code::isEmpty() const {
    return top == 0;
}

bool Code::isFull() const {
    return top == MAX_CODE_SIZE * 8; // MAX_CODE_SIZE bytes * 8 bits each = 256 bits max
}

uint32_t Code::size() const {
    return top;
}

bool Code::pushBit(uint8_t bit) {
    if (isFull()) return false;

    // Which byte does bit #top live in?  top / 8
    // Which bit within that byte?        top % 8
    if (bit == 1) {
        bits[top / 8] |= (1 << (top % 8));   // set the bit
    } else {
        bits[top / 8] &= ~(1 << (top % 8));  // clear the bit
    }
    top++;
    return true;
}

bool Code::popBit(uint8_t *bit) {
    if (isEmpty()) return false;

    top--;
    *bit = (bits[top / 8] >> (top % 8)) & 1;  // extract the bit
    return true;
}

uint8_t Code::getBit(uint32_t i) const {
    return (bits[i / 8] >> (i % 8)) & 1;
}
