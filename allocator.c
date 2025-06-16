#include "allocator.h"
#include <unistd.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>

// Canary value for error detection
#define CANARY_VALUE 0xDEADBEEF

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

void allocator_init(void) {
    head = NULL;
    total_allocated = 0;
    allocated_blocks = 0;
}

void* my_malloc(size_t size) {
    if (size == 0) return NULL;

    // Calculate total size needed (including header and canary)
    size_t total_size = align_size(size + sizeof(block_header) + 2 * sizeof(uint32_t));
    
    // Find best fit block
    block_header* current = head;
    block_header* best_fit = NULL;
    size_t min_diff = SIZE_MAX;

    while (current) {
        if (current->is_free && current->size >= total_size) {
            size_t diff = current->size - total_size;
            if (diff < min_diff) {
                min_diff = diff;
                best_fit = current;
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
        }
        
        best_fit->is_free = 0;
        set_canary(best_fit);
        allocated_blocks++;
        total_allocated += best_fit->size;
        
        return (void*)((char*)best_fit + sizeof(block_header));
    }

    // If no suitable block found, request more memory from the system
    block_header* new_block = sbrk(total_size);
    if (new_block == (void*)-1) return NULL;

    new_block->size = total_size;
    new_block->is_free = 0;
    new_block->next = head;
    head = new_block;
    set_canary(new_block);
    
    allocated_blocks++;
    total_allocated += total_size;

    return (void*)((char*)new_block + sizeof(block_header));
}

void my_free(void* ptr) {
    if (!ptr) return;

    block_header* block = (block_header*)((char*)ptr - sizeof(block_header));
    
    // Check if canary values are intact
    if (!check_canary(block)) {
        // Handle error - canary values corrupted
        printf("Error: Canary values corrupted\n");
        return;
    }

    block->is_free = 1;
    allocated_blocks--;
    total_allocated -= block->size;

    // Coalesce adjacent free blocks
    block_header* current = head;
    while (current && current->next) {
        if (current->is_free && current->next->is_free) {
            current->size += current->next->size;
            current->next = current->next->next;
        } else {
            current = current->next;
        }
    }
}

size_t get_total_allocated(void) {
    return total_allocated;
}

size_t get_allocated_blocks(void) {
    return allocated_blocks;
} 