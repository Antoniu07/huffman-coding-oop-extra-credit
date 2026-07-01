cmake_minimum_required(VERSION 3.16)
project(Extra_Credit_II___OOP___Huffman)

set(CMAKE_CXX_STANDARD 20)

# Shared source files (used by both encoder and decoder)
set(SHARED_SOURCES
    node.cpp
    code.cpp
    huffman.cpp
    io.cpp
)

# Encoder executable
add_executable(hencode hencode.cpp ${SHARED_SOURCES})

# Decoder executable
add_executable(hdecode hdecode.cpp ${SHARED_SOURCES})
