#include "allocator.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>

// Test function to demonstrate basic allocation and deallocation
void test_basic_allocation(void) {
    printf("Testing basic allocation...\n");
    
    void* ptr1 = my_malloc(100);
    assert(ptr1 != NULL);
    printf("Allocated 100 bytes at %p\n", ptr1);
    
    strcpy(ptr1, "Hello, Memory Allocator!");
    printf("Written data: %s\n", (char*)ptr1);
    
    void* ptr2 = my_malloc(200);
    assert(ptr2 != NULL);
    printf("Allocated 200 bytes at %p\n", ptr2);
    
    my_free(ptr1);
    my_free(ptr2);
    printf("Memory freed successfully\n\n");
}

// Test function to demonstrate memory reuse
void test_memory_reuse(void) {
    printf("Testing memory reuse...\n");
    
    for (int i = 0; i < 3; i++) {
        void* ptr = my_malloc(50);
        assert(ptr != NULL);
        printf("Allocation %d: %p\n", i + 1, ptr);
        my_free(ptr);
    }
    printf("Memory reuse test completed\n\n");
}

// Test function to demonstrate error detection
void test_error_detection(void) {
    printf("Testing error detection...\n");
    
    char* ptr = my_malloc(20);
    assert(ptr != NULL);
    
    printf("Intentionally causing buffer overflow...\n");
    strcpy(ptr, "This string is too long for the allocated memory!");
    
    printf("Attempting to free corrupted memory...\n");
    my_free(ptr);
    printf("Error detection test completed\n\n");

    // double free
    // different allocations before double free
}

// Test function to demonstrate memory statistics
void test_memory_statistics(void) {
    printf("Testing memory statistics...\n");
    
    void* ptr1 = my_malloc(100);
    void* ptr2 = my_malloc(200);
    void* ptr3 = my_malloc(300);
    
    printf("Total allocated memory: %zu bytes\n", get_total_allocated());
    printf("Number of allocated blocks: %zu\n", get_allocated_blocks());
    
    my_free(ptr2);
    printf("\nAfter freeing one block:\n");
    printf("Total allocated memory: %zu bytes\n", get_total_allocated());
    printf("Number of allocated blocks: %zu\n", get_allocated_blocks());
    
    my_free(ptr1);
    my_free(ptr3);
    printf("\nAfter freeing all blocks:\n");
    printf("Total allocated memory: %zu bytes\n", get_total_allocated());
    printf("Number of allocated blocks: %zu\n", get_allocated_blocks());
    printf("Memory statistics test completed\n\n");
}

int main(void) {
    printf("Starting memory allocator tests...\n\n");
    
    allocator_init();
    
    test_basic_allocation();
    test_memory_reuse();
    test_error_detection();
    test_memory_statistics();
    
    printf("All tests completed!\n");
    return 0;
} 