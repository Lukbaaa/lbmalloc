#include "lbmalloc.h"
#ifndef _WIN32
#include <unistd.h>
#endif
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <limits.h>
#include <stdlib.h>
#ifndef _WIN32
#include <sys/mman.h>
#endif

// Add platform-specific includes right after current includes
#ifdef _WIN32
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
static CRITICAL_SECTION alloc_lock;
#define ALLOC_LOCK_INIT() InitializeCriticalSection(&alloc_lock)
#define ALLOC_LOCK() EnterCriticalSection(&alloc_lock)
#define ALLOC_UNLOCK() LeaveCriticalSection(&alloc_lock)
#else
#include <pthread.h>
#include <execinfo.h>
static pthread_mutex_t alloc_lock;
#define ALLOC_LOCK_INIT()                                                       \
    do {                                                                        \
        pthread_mutexattr_t attr;                                               \
        pthread_mutexattr_init(&attr);                                          \
        pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);              \
        pthread_mutex_init(&alloc_lock, &attr);                                 \
        pthread_mutexattr_destroy(&attr);                                       \
    } while (0)
#define ALLOC_LOCK()   pthread_mutex_lock(&alloc_lock)
#define ALLOC_UNLOCK() pthread_mutex_unlock(&alloc_lock)
#endif

/* Forward declaration (defined later) */
static size_t align_size(size_t size);

// Canary value for error detection
#define CANARY_VALUE 0xDEADBEEF

// Pattern used to overwrite user memory after it has been freed.
#define FREED_PATTERN 0xAB

/* Use-After-Free checker -------------------------------------------------- */
static int check_freed_pattern(const unsigned char* p, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        if (p[i] != (unsigned char)FREED_PATTERN) return 0;
    }
    return 1;
}

// Block header structure
typedef struct block_header {
    size_t size;           // Size of the block (including header)
    int is_free;           // Flag to indicate if block is free
    uint32_t canary_start; // Canary value at start of block
    struct block_header* next; // Pointer to next block
} block_header;

// Global variables
static block_header* head = NULL;
static size_t total_allocated = 0;
static size_t allocated_blocks = 0;
static int lbmalloc_initialized = 0;

#ifdef _WIN32
static CRITICAL_SECTION init_lock;
static int init_lock_initialized = 0;
#else
static pthread_mutex_t init_lock = PTHREAD_MUTEX_INITIALIZER;
#endif

static void ensure_lbmalloc_initialized(void) {
    if (lbmalloc_initialized) {
        return; // Fast path - no locking needed
    }
    
#ifdef _WIN32
    // Initialize init_lock if not done yet (this itself has a race, but is less critical)
    if (!init_lock_initialized) {
        InitializeCriticalSection(&init_lock);
        init_lock_initialized = 1;
    }
    EnterCriticalSection(&init_lock);
#else
    pthread_mutex_lock(&init_lock);
#endif
    
    // Double-checked locking pattern
    if (!lbmalloc_initialized) {
        lbmalloc_init();
    }
    
#ifdef _WIN32
    LeaveCriticalSection(&init_lock);
#else
    pthread_mutex_unlock(&init_lock);
#endif
}

/* Current allocation strategy (default: buddy) */
static int current_strategy = STRATEGY_BUDDY;

static size_t buddy_pool_size = 0; // size of the buddy arena

// Forward declaration for leak report so we can register with atexit
static void allocator_report_leaks_internal(void);

#ifdef _WIN32
static void print_backtrace(void) {
    void* stack[64];
    HANDLE process = GetCurrentProcess();
    USHORT frames = CaptureStackBackTrace(0, 64, stack, NULL);
    SymInitialize(process, NULL, TRUE);
    SYMBOL_INFO* symbol = (SYMBOL_INFO*)calloc(sizeof(SYMBOL_INFO) + 256 * sizeof(char), 1);
    if (!symbol) return;
    symbol->MaxNameLen = 255;
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    for (USHORT i = 0; i < frames; ++i) {
        DWORD64 addr = (DWORD64)(stack[i]);
        if (SymFromAddr(process, addr, 0, symbol)) {
            printf("  #%02u 0x%llx %s\n", i, symbol->Address, symbol->Name);
        }
    }
    free(symbol);
}
#else
static void print_backtrace(void) {
    void* buffer[64];
    int nptrs = backtrace(buffer, 64);
    char** strings = backtrace_symbols(buffer, nptrs);
    for (int i = 0; i < nptrs; ++i) {
        printf("  %s\n", strings[i]);
    }
    free(strings);
}
#endif

void set_alloc_strategy(int strategy) {
    ALLOC_LOCK();
    current_strategy = strategy;
    ALLOC_UNLOCK();
}

// Buddy System Definitions
#define BUDDY_MIN_ORDER 5              /* 2^5 = 32  bytes minimal block */
#define BUDDY_MAX_ORDER 30             /* 2^30 = 1 GiB total pool size */
#define BUDDY_ORDERS (BUDDY_MAX_ORDER - BUDDY_MIN_ORDER + 1)

typedef struct buddy_block_header {
    unsigned int order;                 /* power-of-two order of the block */
    size_t requested_size;              /* tatsächlich angeforderte Nutzgröße (0 bei free-Blöcken) */
    int is_free;                        /* 1 if block is in free list */
    uint32_t canary_start;              /* canary at start */
    struct buddy_block_header* next;    /* next block in free list */
} buddy_block_header;

/* Base of the buddy pool */
static char* buddy_base = NULL;
/* Array of free lists indexed by order */
static buddy_block_header* buddy_free_lists[BUDDY_ORDERS] = {0};

/* Map order to index in free_lists */
static inline int order_index(unsigned int order) {
    return (int)order - BUDDY_MIN_ORDER;
}

/* Compute size of block for an order */
static inline size_t order_size(unsigned int order) {
    return (size_t)1 << order;
}

/* Canary helpers --------------------------------------------------------- */
/* Für freie Blöcke: Canary am Blockende (alte Logik) */
static void buddy_set_canary(buddy_block_header* block) {
    block->canary_start = CANARY_VALUE;
    size_t size = order_size(block->order);
    uint32_t* end = (uint32_t*)((char*)block + size - sizeof(uint32_t));
    *end = CANARY_VALUE;
}

static int buddy_check_canary(buddy_block_header* block) {
    size_t size = order_size(block->order);
    uint32_t* end = (uint32_t*)((char*)block + size - sizeof(uint32_t));
    return (block->canary_start == CANARY_VALUE && *end == CANARY_VALUE);
}

/* Für belegte Blöcke: Canary direkt hinter Userbereich */
static void buddy_set_canary_alloc(buddy_block_header* block) {
    block->canary_start = CANARY_VALUE;
    uint32_t* end = (uint32_t*)((char*)block + sizeof(buddy_block_header) + block->requested_size);
    *end = CANARY_VALUE;
}

static int buddy_check_canary_alloc(buddy_block_header* block) {
    uint32_t* end = (uint32_t*)((char*)block + sizeof(buddy_block_header) + block->requested_size);
    return (block->canary_start == CANARY_VALUE && *end == CANARY_VALUE);
}

/* Add block to free list */
static void buddy_add_free_block(buddy_block_header* block) {
    int idx = order_index(block->order);
    block->is_free = 1;
    /* Fülle Nutzbereich mit FREED_PATTERN, damit UAF-Prüfung nicht bei frisch
       angelegten (noch nie verwendeten) Blöcken anschlägt. */
    size_t user_size = order_size(block->order) - sizeof(buddy_block_header) - 2 * sizeof(uint32_t);
    if (user_size > 0) {
        memset((char*)block + sizeof(buddy_block_header), FREED_PATTERN, user_size);
    }
    block->next = buddy_free_lists[idx];
    buddy_free_lists[idx] = block;
}

/* Remove a specific block from free list (linear search) */
static void buddy_remove_free_block(buddy_block_header* block) {
    int idx = order_index(block->order);
    buddy_block_header* curr = buddy_free_lists[idx];
    buddy_block_header* prev = NULL;
    while (curr) {
        if (curr == block) {
            if (prev)
                prev->next = curr->next;
            else
                buddy_free_lists[idx] = curr->next;
            curr->next = NULL;
            curr->is_free = 0;
            return;
        }
        prev = curr;
        curr = curr->next;
    }
}

// Platform abstraction for page-based allocation
static inline size_t get_page_size(void) {
#ifdef _WIN32
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return (size_t)si.dwPageSize;
#else
    long ps = sysconf(_SC_PAGESIZE);
    return (size_t)(ps > 0 ? ps : 4096);
#endif
}

static void* os_alloc(size_t size) {
    /* Round size to whole pages for efficiency */
    size_t page = get_page_size();
    size_t aligned = (size + page - 1) & ~(page - 1);
#ifdef _WIN32
    return VirtualAlloc(NULL, aligned, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
#else
    void* p = mmap(NULL, aligned, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) {
        printf("Error: Failed to allocate memory (buddy) at %s:%d\n", __FILE__, __LINE__);
        return NULL;
    }
    return p;
#endif
}

static void os_free(void* ptr, size_t size) {
    if (!ptr) return;
#ifdef _WIN32
    (void)size; /* size not required */
    VirtualFree(ptr, 0, MEM_RELEASE);
#else
    size_t page = get_page_size();
    size_t aligned = (size + page - 1) & ~(page - 1);
    munmap(ptr, aligned);
#endif
}

/* Initialize buddy system with a single block of 2^BUDDY_MAX_ORDER bytes */
void buddy_allocator_init(void) {
    /* Clear lists */
    for (int i = 0; i < BUDDY_ORDERS; ++i)
        buddy_free_lists[i] = NULL;

    size_t pool_size = order_size(BUDDY_MAX_ORDER);
    buddy_pool_size = pool_size;
    buddy_base = (char*)os_alloc(pool_size);
    if (buddy_base == NULL) {
        printf("Error: Failed to initialize buddy allocator (memory request)\n");
        return;
    }

    /* Create initial block */
    buddy_block_header* initial = (buddy_block_header*)buddy_base;
    initial->order = BUDDY_MAX_ORDER;
    initial->next = NULL;
    buddy_set_canary(initial);
    buddy_add_free_block(initial);
}

/* Buddy malloc */
void* lbmalloc_buddy(size_t size) {
    ALLOC_LOCK();
    if (size == 0 || !buddy_base) { ALLOC_UNLOCK(); return NULL; }

    /* Account for header + end canary */
    size_t needed = align_size(size + sizeof(buddy_block_header) + 2 * sizeof(uint32_t));

    unsigned int order = BUDDY_MIN_ORDER;
    while (order <= BUDDY_MAX_ORDER && order_size(order) < needed)
        ++order;

    if (order > BUDDY_MAX_ORDER) {
        /* Too large for buddy system – fallback to current best-fit implementation */
        int prev = current_strategy;
        ALLOC_UNLOCK();
        set_alloc_strategy(STRATEGY_BEST_FIT);
        void* res = lbmalloc_impl(size, __FILE__, __LINE__);
        set_alloc_strategy(prev);
        return res;
    }

    unsigned int current_order = order;
    int idx = order_index(current_order);
    while (current_order <= BUDDY_MAX_ORDER && buddy_free_lists[idx] == NULL) {
        ++current_order;
        ++idx;
    }

    /* No free block; Fallback to list-allocator */
    if (current_order > BUDDY_MAX_ORDER) {
        int prev = current_strategy;
        ALLOC_UNLOCK();
        set_alloc_strategy(STRATEGY_BEST_FIT);
        void* res = lbmalloc_impl(size, __FILE__, __LINE__);
        set_alloc_strategy(prev);
        return res;
    }

    /* Remove block from higher order list */
    buddy_block_header* block = buddy_free_lists[order_index(current_order)];
    buddy_free_lists[order_index(current_order)] = block->next;
    block->next = NULL;
    /* Canary + UAF-Pattern prüfen, bevor wir den Block benutzen */
    if (!buddy_check_canary(block)) {
        printf("Error: Canary values corrupted (buddy alloc) at %s:%d\n", __FILE__, __LINE__);
        print_backtrace();
    } else {
        size_t user_size = order_size(block->order) - sizeof(buddy_block_header) - 2 * sizeof(uint32_t);
        unsigned char* user_ptr = (unsigned char*)block + sizeof(buddy_block_header);
        if (user_size && !check_freed_pattern(user_ptr, user_size)) {
            printf("Error: Use-after-free detected (buddy) at %p\n", user_ptr);
        }
    }

    /* Split down to desired order */
    while (current_order > order) {
        --current_order;
        size_t half_size = order_size(current_order);
        char* buddy_addr = (char*)block + half_size;
        buddy_block_header* buddy_block = (buddy_block_header*)buddy_addr;
        buddy_block->order = current_order;
        buddy_block->requested_size = 0;
        buddy_set_canary(buddy_block);
        buddy_add_free_block(buddy_block);
        block->order = current_order;
    }

    block->is_free = 0;
    block->requested_size = size;
    buddy_set_canary_alloc(block);

    allocated_blocks++;
    total_allocated += order_size(order);
    ALLOC_UNLOCK();
    return (void*)((char*)block + sizeof(buddy_block_header));
}

/* Buddy free (debug version) */
void lbfree_buddy(void* ptr, const char* file, int line) {
    ALLOC_LOCK();
    if (!ptr || !buddy_base) { ALLOC_UNLOCK(); return; }

    buddy_block_header* block = (buddy_block_header*)((char*)ptr - sizeof(buddy_block_header));

    /* Double free check first - this works even with corrupted canaries */
    if (block->is_free) {
        printf("Error: Double free detected (buddy) at %p (%s:%d)\n", ptr, file, line);
        ALLOC_UNLOCK();
        return;
    }

    /* Canary corruption check second */
    if (!buddy_check_canary_alloc(block)) {
        printf("Error: Canary values corrupted (buddy) (%s:%d)\n", file, line);
        /* Mark block as free to enable double-free detection on subsequent calls */
        block->is_free = 1;
        ALLOC_UNLOCK();
        return;
    }

    /* Overwrite user area */
    size_t user_size = block->requested_size;
    memset(ptr, FREED_PATTERN, user_size);

    block->requested_size = 0; /* markieren als frei */

    allocated_blocks--;
    total_allocated -= order_size(block->order);

    /* Merge with buddies while possible */
    unsigned int order = block->order;
    char* block_addr = (char*)block;

    while (order < BUDDY_MAX_ORDER) {
        size_t size = order_size(order);
        size_t offset = (size_t)(block_addr - buddy_base);
        size_t buddy_offset = offset ^ size;
        char* buddy_addr = buddy_base + buddy_offset;
        buddy_block_header* buddy_block = (buddy_block_header*)buddy_addr;

        if (!buddy_block->is_free || buddy_block->order != order) {
            break; /* Buddy not free or different size */
        }

        /* Remove buddy from free list */
        buddy_remove_free_block(buddy_block);

        /* Determine new block address (lower one) */
        if (buddy_addr < block_addr) block_addr = buddy_addr;

        order++;
    }

    /* Create/Update merged block header */
    buddy_block_header* merged = (buddy_block_header*)block_addr;
    merged->order = order;
    merged->requested_size = 0;
    buddy_set_canary(merged);
    buddy_add_free_block(merged);
    ALLOC_UNLOCK();
}

// Helper function to align size to 8 bytes
static size_t align_size(size_t size) {
    return (size + 7) & ~7;
}
 
// Helper function to check if a block's canary values are intact
static int check_canary(block_header* block) {
    uint32_t* canary_end = (uint32_t*)((char*)block + block->size - sizeof(uint32_t));
    return (block->canary_start == CANARY_VALUE && *canary_end == CANARY_VALUE);
}

// Helper function to set canary values
static void set_canary(block_header* block) {
    block->canary_start = CANARY_VALUE;
    uint32_t* canary_end = (uint32_t*)((char*)block + block->size - sizeof(uint32_t));
    *canary_end = CANARY_VALUE;
}

void lbmalloc_init(void) {
    /* Ensure allocator is initialized only once */
    if (lbmalloc_initialized) {
        return;
    }
    lbmalloc_initialized = 1;
    ALLOC_LOCK_INIT();
    head = NULL;
    total_allocated = 0;
    allocated_blocks = 0;

    buddy_allocator_init();
}

void* lbmalloc_impl(size_t size, const char* file, int line) {
    ensure_lbmalloc_initialized();
    ALLOC_LOCK();
    printf("lbmalloc_impl: %zu\n", size);
    /* Dispatch to selected strategy first */
    if (current_strategy == STRATEGY_FIRST_FIT) {
        void* res = lbmalloc_first_fit(size);
        ALLOC_UNLOCK();
        return res;
    } else if (current_strategy == STRATEGY_BUDDY) {
        void* res = lbmalloc_buddy(size);
        ALLOC_UNLOCK();
        return res;
    }

    /* --- Best-Fit (default) implementation follows --- */

    if (size == 0) { ALLOC_UNLOCK(); return NULL; }

    // Calculate total size needed (including header and canary)
    size_t total_size = align_size(size + sizeof(block_header) + 2 * sizeof(uint32_t));
    
    // Find best fit block
    block_header* current = head;
    block_header* best_fit = NULL;
    size_t min_diff = SIZE_MAX;

    while (current) {
        // Detect corruption in previously freed blocks (use-after-free).
        if (current->is_free && !check_canary(current)) {
            printf("Error: Memory corruption detected in a free block (possible use-after-free) at %s:%d\n", file, line);
        }

        if (current->is_free && current->size >= total_size) {
            size_t diff = current->size - total_size;
            if (diff < min_diff) {
                min_diff = diff;
                best_fit = current;
            }
        }
        /* Prüfe Use-After-Free-Pattern */
        if (current->is_free) {
            void* user_area = (char*)current + sizeof(block_header);
            size_t user_len = current->size - sizeof(block_header) - 2 * sizeof(uint32_t);
            if (user_len && !check_freed_pattern((const unsigned char*)user_area, user_len)) {
                printf("Error: Use-after-free detected (best-fit) at %s:%d\n", file, line);
            }
        }
        current = current->next;
    }

    // found a suitable block
    if (best_fit) {
        // If the remaining space is large enough, split the block
        if (best_fit->size >= total_size + sizeof(block_header) + 2 * sizeof(uint32_t)) {
            block_header* new_block = (block_header*)((char*)best_fit + total_size);
            new_block->size = best_fit->size - total_size;
            new_block->is_free = 1;
            new_block->next = best_fit->next;
            best_fit->next = new_block;
            best_fit->size = total_size;
            /* Muster setzen, damit spätere UAF-Prüfung nicht anschlägt */
            size_t user_n = new_block->size - sizeof(block_header) - 2 * sizeof(uint32_t);
            if (user_n > 0)
                memset((char*)new_block + sizeof(block_header), FREED_PATTERN, user_n);
        }
        
        best_fit->is_free = 0;
        set_canary(best_fit);
        allocated_blocks++;
        total_allocated += best_fit->size;
        
        ALLOC_UNLOCK();
        return (void*)((char*)best_fit + sizeof(block_header));
    }

    // If no suitable block found, request more memory from the system
    block_header* new_block = (block_header*)os_alloc(total_size);
    if (!new_block) { ALLOC_UNLOCK(); return NULL; }

    new_block->size = total_size;
    new_block->is_free = 0;
    new_block->next = head;
    head = new_block;
    set_canary(new_block);
    
    allocated_blocks++;
    total_allocated += total_size;

    ALLOC_UNLOCK();
    return (void*)((char*)new_block + sizeof(block_header));
}

// Allocate memory using first-fit strategy
void* lbmalloc_first_fit(size_t size) {
    ALLOC_LOCK();
    if (size == 0) { ALLOC_UNLOCK(); return NULL; }

    // Calculate total size needed (including header and canary)
    size_t total_size = align_size(size + sizeof(block_header) + 2 * sizeof(uint32_t));

    block_header* current = head;
    block_header* first_fit = NULL;

    while (current) {
        // Detect corruption in previously freed blocks (use-after-free).
        if (current->is_free && !check_canary(current)) {
            printf("Error: Memory corruption detected in a free block (possible use-after-free) at %s:%d\n", __FILE__, __LINE__);
        }

        if (current->is_free && current->size >= total_size) {
            first_fit = current;
            break; // first adequate block found
        }
        if (current->is_free) {
            void* user_area = (char*)current + sizeof(block_header);
            size_t user_len = current->size - sizeof(block_header) - 2 * sizeof(uint32_t);
            if (user_len && !check_freed_pattern((const unsigned char*)user_area, user_len)) {
                printf("Error: Use-after-free detected (first-fit) at %s:%d\n", __FILE__, __LINE__);
            }
        }
        current = current->next;
    }

    if (first_fit) {
        // If the remaining space is large enough, split the block
        if (first_fit->size >= total_size + sizeof(block_header) + 2 * sizeof(uint32_t)) {
            block_header* new_block = (block_header*)((char*)first_fit + total_size);
            new_block->size = first_fit->size - total_size;
            new_block->is_free = 1;
            new_block->next = first_fit->next;
            first_fit->next = new_block;
            first_fit->size = total_size;
            /* Muster setzen für neuen Free-Block */
            size_t user_n = new_block->size - sizeof(block_header) - 2 * sizeof(uint32_t);
            if (user_n > 0)
                memset((char*)new_block + sizeof(block_header), FREED_PATTERN, user_n);
        }

        first_fit->is_free = 0;
        set_canary(first_fit);
        allocated_blocks++;
        total_allocated += first_fit->size;

        ALLOC_UNLOCK();
        return (void*)((char*)first_fit + sizeof(block_header));
    }

    // No suitable block found – request more memory
    block_header* new_block = (block_header*)os_alloc(total_size);
    if (!new_block) { ALLOC_UNLOCK(); return NULL; }

    new_block->size = total_size;
    new_block->is_free = 0;
    new_block->next = head;
    head = new_block;
    set_canary(new_block);

    allocated_blocks++;
    total_allocated += total_size;

    ALLOC_UNLOCK();
    return (void*)((char*)new_block + sizeof(block_header));
}

void lbfree_impl(void* ptr, const char* file, int line) {
    ensure_lbmalloc_initialized();
    ALLOC_LOCK();
    if (!ptr) { ALLOC_UNLOCK(); return; }

    /* If pointer lies within buddy arena, use buddy-free regardless of current strategy */
    if (buddy_base && ptr >= (void*)buddy_base && ptr < (void*)(buddy_base + buddy_pool_size)) {
        lbfree_buddy(ptr, file, line);
        ALLOC_UNLOCK();
        return;
    }

    /* Now we handle list-based blocks (best/first fit) */
    block_header* block = (block_header*)((char*)ptr - sizeof(block_header));

    /* Verify that this block actually belongs to our list */
    block_header* finder = head;
    int found = 0;
    while (finder) {
        if (finder == block) {
            found = 1;
            break;
        }
        finder = finder->next;
    }
    if (!found) {
        printf("Error: Invalid pointer passed to free (%p) at %s:%d\n", ptr, file, line);
        ALLOC_UNLOCK();
        return;
    }

    // Detect double free
    if (block->is_free) {
        printf("Error: Double free detected at %p (%s:%d)\n", ptr, file, line);
        ALLOC_UNLOCK();
        return;
    }

    // Check canary
    if (!check_canary(block)) {
        printf("Error: Canary values corrupted (%s:%d)\n", file, line);
        ALLOC_UNLOCK();
        return;
    }

    block->is_free = 1;

    // Overwrite user area with a known pattern to help catch use-after-free.
    size_t user_size = block->size - sizeof(block_header) - 2 * sizeof(uint32_t);
    if (user_size > 0) {
        memset((char*)block + sizeof(block_header), FREED_PATTERN, user_size);
    }

    allocated_blocks--;
    total_allocated -= block->size;

    // Coalesce adjacent free blocks
    block_header* current = head;
    while (current && current->next) {
        if (current->is_free && current->next->is_free &&
            ((char*)current + current->size == (char*)current->next)) {
            current->size += current->next->size;
            current->next = current->next->next;
            /* Aktualisiere Canary am neuen Blockende, um spätere Checks nicht
               gegen ungültige Adresse laufen zu lassen */
            set_canary(current);
            /* Fülle den nun vergrößerten User-Bereich vollständig mit FREED_PATTERN, 
               da der Bereich, in dem vorher der Header des Nachbarblocks lag, noch
               kein Muster enthielt. */
            size_t merged_user = current->size - sizeof(block_header) - 2 * sizeof(uint32_t);
            if (merged_user > 0) {
                memset((char*)current + sizeof(block_header), FREED_PATTERN, merged_user);
            }
        } else {
            current = current->next;
        }
    }

    ALLOC_UNLOCK();
}

size_t get_total_allocated(void) {
    ALLOC_LOCK();
    size_t ret = total_allocated;
    ALLOC_UNLOCK();
    return ret;
}

size_t get_allocated_blocks(void) {
    ALLOC_LOCK();
    size_t ret = allocated_blocks;
    ALLOC_UNLOCK();
    return ret;
}

/* Leak reporter implementation */
static void allocator_report_leaks_internal(void) {
    ALLOC_LOCK();
    if (allocated_blocks == 0) { ALLOC_UNLOCK(); return; }

    printf("\n[Allocator] Detected %zu memory leak(s), total %zu bytes still allocated.\n", allocated_blocks, total_allocated);

    /* Optionally list remaining blocks for list-based allocator */
    block_header* current = head;
    while (current) {
        if (!current->is_free) {
            printf("  Leak at %p : %zu bytes\n", (char*)current + sizeof(block_header), current->size - sizeof(block_header) - 2 * sizeof(uint32_t));
        }
        current = current->next;
    }
    ALLOC_UNLOCK();
}

/* Public wrapper so user code can call explicitly if desired */
void allocator_report_leaks(void) {
    ALLOC_LOCK();
    allocator_report_leaks_internal();
    ALLOC_UNLOCK();
}

/* -------------------- realloc implementation -------------------- */
void* lbrealloc_impl(void* ptr, size_t size, const char* file, int line) {
    ensure_lbmalloc_initialized();
    ALLOC_LOCK();
    /* Equivalent semantics to C realloc */
    if (ptr == NULL) {
        void* res = lbmalloc_impl(size, file, line);
        ALLOC_UNLOCK();
        return res;
    }
    if (size == 0) {
        lbfree_impl(ptr, file, line);
        ALLOC_UNLOCK();
        return NULL;
    }

    /* Determine if ptr lies in buddy arena */
    int in_buddy = (buddy_base && ptr >= (void*)buddy_base && ptr < (void*)(buddy_base + buddy_pool_size));

    if (in_buddy) {
        /* Buddy allocator */
        buddy_block_header* block = (buddy_block_header*)((char*)ptr - sizeof(buddy_block_header));
        size_t old_capacity = order_size(block->order) - sizeof(buddy_block_header) - 2 * sizeof(uint32_t);
        if (size <= old_capacity) {
            /* Fits; update requested_size and canary to reflect (possibly) new, smaller user size */
            if (block->requested_size != size) {
                block->requested_size = size;
                buddy_set_canary_alloc(block);
            }
            ALLOC_UNLOCK();
            return ptr;
        }
        /* Need larger block – allocate new, copy, free old */
        void* new_ptr = lbmalloc_impl(size, file, line);
        if (!new_ptr) {
            ALLOC_UNLOCK();
            return NULL; /* allocation failed */
        }
        memcpy(new_ptr, ptr, old_capacity);
        lbfree_impl(ptr, file, line);
        ALLOC_UNLOCK();
        return new_ptr;
    }

    /* List allocator */
    block_header* block = (block_header*)((char*)ptr - sizeof(block_header));
    size_t old_capacity = block->size - sizeof(block_header) - 2 * sizeof(uint32_t);

    if (size <= old_capacity) {
        /* Potentially shrink */
        size_t total_new_size = align_size(size + sizeof(block_header) + 2 * sizeof(uint32_t));
        /* Only split if remaining space big enough for a new block */
        if (block->size - total_new_size >= sizeof(block_header) + 2 * sizeof(uint32_t) + 8) {
            block_header* new_block = (block_header*)((char*)block + total_new_size);
            new_block->size = block->size - total_new_size;
            new_block->is_free = 1;
            new_block->next = block->next;
            block->next = new_block;
            block->size = total_new_size;
            set_canary(new_block);
            /* Mark newly freed memory */
            size_t user = new_block->size - sizeof(block_header) - 2 * sizeof(uint32_t);
            if (user > 0) memset((char*)new_block + sizeof(block_header), FREED_PATTERN, user);
        }
        /* Update canaries of the resized block */
        set_canary(block);
        /* No stats change because we consider allocated size constant for user; keeping same block */
        ALLOC_UNLOCK();
        return ptr;
    }

    /* Need to grow */
    /* Check if next block is physically adjacent, free and large genug */
    if (block->next && block->next->is_free &&
        ( (char*)block + block->size == (char*)block->next) ) {

        size_t combined = block->size + block->next->size;
        size_t total_needed = align_size(size + sizeof(block_header) + 2 * sizeof(uint32_t));
        if (combined >= total_needed) {
            /* Merge blocks */
            block_header* next = block->next;
            block->size = combined;
            block->next = next->next;
            /* If space still more than needed, split */
            if (combined - total_needed >= sizeof(block_header) + 2 * sizeof(uint32_t) + 8) {
                block_header* split_block = (block_header*)((char*)block + total_needed);
                split_block->size = combined - total_needed;
                split_block->is_free = 1;
                split_block->next = block->next;
                block->next = split_block;
                block->size = total_needed;
                set_canary(split_block);
            }
            set_canary(block);
            total_allocated += (block->size - old_capacity - sizeof(block_header) - 2 * sizeof(uint32_t));
            ALLOC_UNLOCK();
            return ptr;
        }
    }

    /* Fallback: allocate new memory */
    void* new_ptr = lbmalloc_impl(size, file, line);
    if (!new_ptr) {
        ALLOC_UNLOCK();
        return NULL;
    }
    memcpy(new_ptr, ptr, old_capacity);
    lbfree_impl(ptr, file, line);
    ALLOC_UNLOCK();
    return new_ptr;
} 
