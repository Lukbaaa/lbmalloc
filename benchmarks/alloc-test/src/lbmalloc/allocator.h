#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include <stddef.h>

// Allocation strategies that can be selected at run-time
#define STRATEGY_BEST_FIT  0
#define STRATEGY_FIRST_FIT 1
#define STRATEGY_BUDDY     2

// Change the algorithm used by lbmalloc / lbfree
void set_alloc_strategy(int strategy);

// Initialize the allocator
void lbmalloc_init(void);

// Internal debug-enabled allocation routines (do not call direkt).
void* lbmalloc_impl(size_t size, const char* file, int line);
void  lbfree_impl(void* ptr, const char* file, int line);

// Benutzer-API: Makros fügen automatisch Dateiname & Zeile ein
#define lbmalloc(size) lbmalloc_impl((size), __FILE__, __LINE__)
#define lbfree(ptr)    lbfree_impl((ptr), __FILE__, __LINE__)

// Allocate memory using first-fit algorithm
void* lbmalloc_first_fit(size_t size, const char* file, int line);

// Get the total size of allocated memory
size_t get_total_allocated(void);

// Get the number of allocated blocks
size_t get_allocated_blocks(void);

// Initialize buddy system allocator (called by allocator_init)
void buddy_allocator_init(void);

// Allocate memory using buddy system algorithm
void* lbmalloc_buddy(size_t size, const char* file, int line);

// Free memory previously allocated with buddy system
void lbfree_buddy(void* ptr, const char* file, int line);

// Add function to report leaks at program exit
void allocator_report_leaks(void);

void* lbrealloc_impl(void* ptr, size_t size, const char* file, int line);
#define lbrealloc(ptr, size) lbrealloc_impl((ptr), (size), __FILE__, __LINE__)

#endif // ALLOCATOR_H 