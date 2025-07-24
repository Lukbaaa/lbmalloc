#ifndef LBMALLOC_ALLOCATOR_H
#define LBMALLOC_ALLOCATOR_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* allocation strategies */
#define STRATEGY_BEST_FIT   0
#define STRATEGY_FIRST_FIT  1
#define STRATEGY_BUDDY      2

void set_alloc_strategy(int strategy);

/* life-cycle */
void allocator_init(void);
void allocator_report_leaks(void);

/* allocation core */
void* lbmalloc_impl(size_t size, const char* file, int line);
void* lbrealloc_impl(void* ptr, size_t size, const char* file, int line);
void  lbfree_impl(void* ptr, const char* file, int line);

/* optional specific sub-strategies (implemented in allocator.c) */
void* lbmalloc_first_fit(size_t size);
void* lbmalloc_buddy(size_t size);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* LBMALLOC_ALLOCATOR_H */ 