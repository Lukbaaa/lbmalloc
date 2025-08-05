#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include <stddef.h>

// Laufzeitwählbare Allokationsstrategien
#define STRATEGY_BEST_FIT  0
#define STRATEGY_FIRST_FIT 1
#define STRATEGY_BUDDY     2

// Allokationsalgorithmus umschalten
void set_alloc_strategy(int strategy);

// Allocator initialisieren
void lbmalloc_init(void);

// Interne Funktionen mit Debug-Infos (nicht direkt aufrufen)
void* lbmalloc_impl(size_t size, const char* file, int line);
void  lbfree_impl(void* ptr, const char* file, int line);

// Benutzer-API: Makros fügen automatisch Dateiname & Zeile ein
#define lbmalloc(size) lbmalloc_impl((size), __FILE__, __LINE__)
#define lbfree(ptr)    lbfree_impl((ptr), __FILE__, __LINE__)

// Gesamtallokierte Bytes abfragen
size_t get_total_allocated(void);

// Anzahl belegter Blöcke
size_t get_allocated_blocks(void);

/* Use-After-Free-Check aktivieren/deaktivieren; 1 = an, 0 = aus */
void set_uaf_checking(int enabled);

// Buddy-Allocator initialisieren (von init aufgerufen)
void buddy_allocator_init(void);

// Speicher per Buddy-Verfahren reservieren
void* lbmalloc_buddy(size_t size, const char* file, int line);

// Speicher des Buddy-Verfahrens freigeben
void lbfree_buddy(void* ptr, const char* file, int line);

// Speicherlecks am Programmende melden
void allocator_report_leaks(void);

void* lbrealloc_impl(void* ptr, size_t size, const char* file, int line);
#define lbrealloc(ptr, size) lbrealloc_impl((ptr), (size), __FILE__, __LINE__)

#endif // ALLOCATOR_H 