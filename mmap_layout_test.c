#define _GNU_SOURCE     // stellt MAP_ANONYMOUS und sbrk bereit

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/mman.h>

// Dummy-Funktion zur Stack-Adresse
void print_stack_address() {
    int local_var = 0;
    printf("Adresse einer Stack-Variable:        %p\n", (void*)&local_var);
}

int main() {
    // Heap-Adresse (Ende des aktuellen Heaps)
    void* heap_end = sbrk(0);
    printf("Program Break (Heap-Ende via sbrk):  %p\n", heap_end);

    // mmap-Allokation (anonyme 1 Seite)
    void* mmap_ptr = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mmap_ptr == MAP_FAILED) {
        perror("mmap");
        return 1;
    }
    printf("Adresse des mmap-Bereichs:           %p\n", mmap_ptr);

    // Stack-Adresse
    print_stack_address();

    // Aufräumen
    munmap(mmap_ptr, 4096);

    return 0;
}

