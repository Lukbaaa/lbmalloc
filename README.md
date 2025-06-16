# Error-Detecting Memory Allocator

A custom memory allocator implementation in C that includes error detection using canary values. This allocator implements the best-fit algorithm and uses `sbrk` for memory expansion.

## Features

- Best-fit allocation algorithm
- Error detection using canary values
- Memory block coalescing
- Memory alignment
- Simple API similar to standard malloc/free

## Building the Library

To build the library, simply run:

```bash
make
```

This will create `liballocator.a`, a static library that you can link with your programs.

## Usage

Include the header file in your program:

```c
#include "allocator.h"
```

Initialize the allocator before use:

```c
allocator_init();
```

Use the allocator functions:

```c
void* ptr = my_malloc(size);  // Allocate memory
my_free(ptr);                 // Free memory
```

## API Reference

- `void allocator_init(void)`: Initialize the allocator
- `void* my_malloc(size_t size)`: Allocate memory of specified size
- `void my_free(void* ptr)`: Free previously allocated memory
- `size_t get_total_allocated(void)`: Get total allocated memory size
- `size_t get_allocated_blocks(void)`: Get number of allocated blocks

## Error Detection

The allocator uses canary values to detect memory corruption. Each allocated block has canary values at both ends. If these values are corrupted, the allocator can detect potential buffer overflows or underflows.

## Future Improvements

- Implementation of first-fit algorithm
- Implementation of buddy system
- Support for mmap-based memory allocation
- More sophisticated error handling
- Memory usage statistics and debugging tools 