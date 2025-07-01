#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include <stddef.h>

// Allocation strategies that can be selected at run-time
#define STRATEGY_BEST_FIT  0
#define STRATEGY_FIRST_FIT 1
#define STRATEGY_BUDDY     2

// Change the algorithm used by my_malloc / my_free
void set_alloc_strategy(int strategy);

// Initialize the allocator
void allocator_init(void);

// Internal debug-enabled allocation routines (do not call direkt).
void* my_malloc_impl(size_t size, const char* file, int line);
void  my_free_impl(void* ptr, const char* file, int line);

// Benutzer-API: Makros fügen automatisch Dateiname & Zeile ein
#define my_malloc(size) my_malloc_impl((size), __FILE__, __LINE__)
#define my_free(ptr)    my_free_impl((ptr), __FILE__, __LINE__)

// Allocate memory using first-fit algorithm
void* my_malloc_first_fit(size_t size);

// Get the total size of allocated memory
size_t get_total_allocated(void);

// Get the number of allocated blocks
size_t get_allocated_blocks(void);

// Initialize buddy system allocator (called by allocator_init)
void buddy_allocator_init(void);

// Allocate memory using buddy system algorithm
void* my_malloc_buddy(size_t size);

// Free memory previously allocated with buddy system
void my_free_buddy_debug(void* ptr, const char* file, int line);

// Add function to report leaks at program exit
void allocator_report_leaks(void);

void* my_realloc_impl(void* ptr, size_t size, const char* file, int line);
#define my_realloc(ptr, size) my_realloc_impl((ptr), (size), __FILE__, __LINE__)

#endif // ALLOCATOR_H 