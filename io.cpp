#include "io.h"
#include <cstring>

// ---- BitWriter ----

BitWriter::BitWriter(FILE *f) : file(f), bitIndex(0) {
    memset(buffer, 0, BLOCK);
}

void BitWriter::writeBit(uint8_t bit) {
    if (bit == 1) {
        buffer[bitIndex / 8] |= (1 << (bitIndex % 8));
    }
    // bit == 0: buffer already zeroed, so nothing to do
    bitIndex++;

    // If the buffer is full (BLOCK bytes = BLOCK*8 bits), flush it
    if (bitIndex == BLOCK * 8) {
        fwrite(buffer, 1, BLOCK, file);
        memset(buffer, 0, BLOCK);
        bitIndex = 0;
    }
}

void BitWriter::writeCode(const Code &c) {
    for (uint32_t i = 0; i < c.size(); i++) {
        writeBit(c.getBit(i));
    }
}

void BitWriter::flush() {
    if (bitIndex > 0) {
        // How many bytes are partially or fully used
        uint32_t bytes = (bitIndex + 7) / 8;
        fwrite(buffer, 1, bytes, file);
        memset(buffer, 0, BLOCK);
        bitIndex = 0;
    }
}

// ---- BitReader ----

BitReader::BitReader(FILE *f) : file(f), bitIndex(0), bitsEnd(0) {}

bool BitReader::readBit(uint8_t *bit) {
    // If we've consumed all bits in the buffer, read more
    if (bitIndex == bitsEnd) {
        uint32_t bytesRead = fread(buffer, 1, BLOCK, file);
        if (bytesRead == 0) return false; // EOF
        bitsEnd = bytesRead * 8;
        bitIndex = 0;
    }

    *bit = (buffer[bitIndex / 8] >> (bitIndex % 8)) & 1;
    bitIndex++;
    return true;
}
