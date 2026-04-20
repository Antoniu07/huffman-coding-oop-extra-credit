# Huffman Coding — OOP Extra Credit

A C++ implementation of Huffman coding for lossless file compression and                                                                                                                                         
decompression. Built as the second extra-credit assignment for the OOP course.

## Overview

The project builds two command-line tools:

- **`hencode`** — compresses an input file into a `.huf` archive.
- **`hdecode`** — decompresses a `.huf` archive back to the original file.

The encoder builds a frequency histogram of the input, constructs a Huffman                                                                                                                                      
tree with a priority queue, emits the tree structure in post-order traversal
as a header, then writes the bit-packed codes for each input byte. The                                                                                                                                           
decoder reverses the process.

## Build

Requires CMake (≥ 4.1) and a C++20 compiler.

  ```bash                                                                                                                                                                                                          
  mkdir build && cd build                                                                                                                                                                                        
  cmake ..
  make

  This produces two executables in the build directory: hencode and hdecode.                                                                                                                                       
   
  Usage                                                                                                                                                                                                            
                                                                                                                                                                                                                 
  Compress a file:

  ./hencode -i input.txt -o input.huf
                                                                                                                                                                                                                   
  Decompress:
                                                                                                                                                                                                                   
  ./hdecode -i input.huf -o recovered.txt                                                                                                                                                                        

  Flags                                                                                                                                                                                                            
   
  Both tools accept the same options:                                                                                                                                                                              
                                                                                                                                                                                                                 
  - -i <file> — input file                                                                                                                                                                                         
  - -o <file> — output file (defaults to stdout if omitted)
  - -s — print compression/decompression statistics                                                                                                                                                                
  - -h — print help                                                                                                                                                                                              

  Project structure                                                                                                                                                                                                
   
  ┌─────────────┬─────────────────────┐                                                                                                                                                                            
  │       File       │          Purpose          │                                                                                                                                                               
  ├──────────────────┼───────────────────────────┤
  │ hencode.cpp      │ Encoder entry point       │
  ├──────────────────┼───────────────────────────┤
  │ hdecode.cpp      │ Decoder entry point               │                                                                                                                                                         
  ├──────────────────┼───────────────────────────────────┤
  │ huffman.cpp / .h │ Huffman tree construction         │                                                                                                                                                         
  ├──────────────────┼───────────────────────────────────┤                                                                                                                                                         
  │ node.cpp / .h    │ Tree node type                    │
  ├──────────────────┼───────────────────────────────────┤                                                                                                                                                         
  │ code.cpp / .h    │ Code table (symbol → bit pattern) │                                                                                                                                                       
  ├──────────────────┼───────────────────────────────────┤                                                                                                                                                         
  │ io.cpp / .h      │ Bit-level file I/O                │
  ├──────────────────┼───────────────────────────────────┤                                                                                                                                                         
  │ defines.h        │ Shared constants                  │                                                                                                                                                       
  └──────────────────┴───────────────────────────────────┘                                                                                                                                                         
                                                                                                                                                                                                                 
  Example

  The repo includes sample files: test.txt (small) and big_test.txt (~120 KB)                                                                                                                                      
  with their compressed .huf counterparts and recovered outputs, useful for
  sanity-checking a build.                                                                                                                                                                                         
                                                                                                                                                                                                                 
  Author                                                                                                                                                                                                           
                                                                                                                                                                                                                 
  Cimpoies Antoniu - OOP / 2nd Semester