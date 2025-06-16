#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include <stddef.h>

// Initialize the allocator
void allocator_init(void);

// Allocate memory of size bytes
void* my_malloc(size_t size);

// Free previously allocated memory
void my_free(void* ptr);

// Get the total size of allocated memory
size_t get_total_allocated(void);

// Get the number of allocated blocks
size_t get_allocated_blocks(void);

#endif // ALLOCATOR_H 