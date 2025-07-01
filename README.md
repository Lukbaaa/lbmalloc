# Fehlererkennender Speicher-Allocator (C)

Ein eigener `malloc`/`free`-Ersatz, der mehrere Allokationsstrategien beherrscht und typische Speicherfehler schon zur Laufzeit meldet.

---

## Inhaltsverzeichnis
1. Motivation & Überblick  
2. Funktionsprinzip  
&nbsp;&nbsp;2.1 Datenstrukturen  
&nbsp;&nbsp;2.2 Allokationsstrategien  
3. Fehlererkennung  
4. Aktueller Umsetzungsstand  
5. Build- & Laufanleitung  
6. Zukünftige Arbeiten  
7. Umstieg von sbrk() auf mmap / VirtualAlloc()
8. Testabdeckung & offene Szenarien

---

## 1. Motivation & Überblick

C bietet mit `malloc` und `free` zwar flexible Speicherverwaltung, aber keinerlei eingebaute
Schutzmechanismen gegen Buffer-Überläufe, Double-Free oder ähnliche Fehler. Dieser
Allocator verfolgt zwei Ziele:

1. **Fehler sichtbar machen** – durch Canary-Werte, Musterüberschreibung und Konsistenzprüfungen.  
2. **Verschiedene Strategien vergleichen** – Best-Fit, First-Fit und ein Buddy-System können zur Laufzeit umgeschaltet werden.

Der gesamte Code ist selbstständig, benötigt außer der Standard-C-Bibliothek keine Abhängigkeiten und lässt sich als statische Bibliothek einbinden.

---

## 2. Funktionsprinzip

### 2.1 Datenstrukturen
| Strategie | Verwaltungs-Header | Besonderheiten |
|-----------|-------------------|----------------|
| Listen-Allocator (Best/First-Fit) | `struct block_header` enthält Größe, Free-Flag, Canary, Next-Zeiger | Speicher von `sbrk`, Splitting & Coalescing in einer einfach verketteten Liste |
| Buddy-System | `struct buddy_block_header` mit Order (2^n-Größe), Free-Flag, Canary, Next-Zeiger | Fester Pool (1 MiB), geteilte Freilisten für jede Order |

Alle Blöcke besitzen **Canary-Werte** (0xDEADBEEF) am Anfang sowie kurz vor Ende des Blocks.

### 2.2 Allokationsstrategien
1. **Best-Fit** (Standard bei Listen) – sucht den kleinsten ausreichenden freien Block.  
2. **First-Fit** – nimmt den ersten passenden Block.  
3. **Buddy** – rundet Anfragen auf eine 2er-Potenz, splittet & mergen von Blöcken per Buddy-Adresse.

Die Strategie lässt sich zur Laufzeit ändern:
```c
set_alloc_strategy(STRATEGY_BUDDY);   // oder _BEST_FIT / _FIRST_FIT
```

---

## 3. Fehlererkennung
| Erkanntes Problem | Nachweis & Meldung |
|-------------------|--------------------|
| Buffer Over- / Underrun | Canary-Vergleich bei `free` → `Error: Canary values corrupted` |
| Double-Free | Free-Flag bereits gesetzt → `Error: Double free detected` |
| Use-after-Free | Benutzerbereich wird nach `free` mit 0xAB überschrieben; jede spätere Canary-Prüfung meldet Korruption |
| Ungültiger Zeiger | Adresse gehört zu keinem verwalteten Block → `Error: Invalid pointer passed to free` |
| Mismatched Strategy | Block wird anhand Adresse richtiger Strategie zugeordnet (Listen vs. Buddy) |
| Speicherleck | Bei Programmende meldet `atexit`-Handler verbleibende Blöcke → `[Allocator] Detected … memory leak(s)` |

---

## 4. Aktueller Umsetzungsstand
✅ Allokationsstrategien Best-Fit, First-Fit, Buddy (fester 1 MiB-Pool; 32 B Minimalgröße)  
✅ Block-Splitting & Coalescing (Listen) / rekursives Zusammenlegen (Buddy)  
✅ Fehlererkennung laut Tabelle oben  
✅ Statistikfunktionen `get_total_allocated`, `get_allocated_blocks`  
✅ Speicher-Resize via `my_realloc` (In-Place-Shrink, Merge-Growth, Fallback-Copy)  
✅ Leak-Reporter per `atexit` & manuell aufrufbar (`allocator_report_leaks`)  
✅ Beispiel- und Testprogramm `test_allocator.c`  

---

## 5. Build- & Laufanleitung
```bash
# kompilieren
make        # erzeugt liballocator.a und test_allocator

# Tests ausführen
./test_allocator
```

Einbinden in eigene Programme:
```c
#include "allocator.h"

int main() {
    allocator_init();              // einmalig initialisieren
    void *p = my_malloc(128);      // Speicher anfordern
    /* … */
    my_free(p);                    // Speicher freigeben
    return 0;                      // Leak-Report erfolgt automatisch
}
```
Beim Linken einfach `-L<pfad> -lallocator` angeben oder die Bibliothek statisch einbinden.

---

## 6. Zukünftige Arbeiten
* **Thread-Safety** – Schutz via Mutex oder Lock-Free-Strukturen.  
* **Konfigurierbare Buddy-Pool-Größe** oder `mmap`-basierte Reservierung.  
* **Zero-Initialisierte Blöcke (`my_calloc`)**  
* **Erweiterte Diagnostik** – Fragmentierungsmetriken, grafische Ausgabe der Free-Listen.  
* **Valgrind-ähnlicher Report** – Stacktrace für jede Allocation (erfordert Plattform-abhängigen Backtrace-Support).  
* **Portierung** – Embedded-Systeme ohne `sbrk`, Windows-Unterstützung.

---

## 7. Umstieg von sbrk() auf mmap / VirtualAlloc()

### 7.1 Gründe
* **Portabilität** – `sbrk` existiert nicht unter Windows und ist selbst auf Unix veraltet.  
* **Thread-Safety** – mehrere Allokatoren können eigene Arenen anlegen, ohne das globale Program-brk zu verändern.  
* **Rückgabe von Speicher** – Seiten lassen sich via `munmap`/`VirtualFree` wieder freigeben.  
* **Debug-Features** – Schutzseiten, Guard-Pages, lazy commit.

### 7.2 Technische Umsetzung
1. _Plattform-Wrapper_ `os_alloc` / `os_free` implementiert (POSIX ↔︎ Win32).  
2. Alle bisherigen `sbrk`-Aufrufe wurden auf `os_alloc` umgestellt.  
3. Buddy-Allocator erhält seinen Pool per Einmal-`os_alloc`.  
4. Listen-Allocator mappt jeden benötigten Block einzeln (noch keine `os_free`-Rückgabe; vergleichbares Verhalten zu sbrk).  
5. Makefile & Code jetzt völlig unabhängig von `unistd.h`-`sbrk`.

### 7.3 Hürden / To-Dos
* **Seitengröße** beachten (per `sysconf` bzw. `GetSystemInfo`) → in `os_alloc` erledigt.  
* **Rückgabe-Heuristik**: derzeit wird Speicher nicht freigegeben; kann später mit Block-/Chunk-Referenzzählung ergänzt werden.  
* **Minimale Blockgrößen**: `mmap` reserviert ganze Seiten ⇒ sehr kleine Allokationen ineffizient; daher lohnt evtl. ein Sub-Allocator für < 1 KiB.

### 7.4 Vorteile
* Läuft jetzt unverändert auf Linux, macOS **und** Windows.  
* Keine `-Wdeprecated-declarations`-Warnings mehr.  
* Potential für Guard-Pages – einfacher Buffer-Overflow-Schutz auf Seitenebene.  
* Grundlage für zukünftige Features wie Dynamisches Freigeben großer, ungenutzter Arenen.

© 2024  – Lehrprojekt zur Demonstration von Speicherverwaltung und Fehlersuche in C.

---

## 8. Testabdeckung & offene Szenarien
Derzeit prüft das Beispielprogramm nur einen kleinen Teil des Funktionsumfangs. Folgende Bereiche sollten künftig über Unit-Tests oder Fuzzing abgedeckt werden:

1. **Allokationsstrategien & Umschalten**
   * Aktivierung von *First-Fit* und *Best-Fit*, inklusive Laufzeit-Umschalten.
   * Fallback-Pfad, wenn Anforderung > Buddy-Pool.
2. **Buddy-Interna**
   * Splitten großer Blöcke, korrektes Setzen der Canaries.
   * Rekursives Zusammenfügen nach `free`.
3. **Fehlerfälle**
   * Freigabe eines komplett ungültigen Zeigers.
   * Use-after-free (Schreiben nach `free`).
   * Canary-Korruption am Block-Anfang.
4. **Statistiken & Leak-Erkennung**
   * Genauigkeit von `get_total_allocated` / `get_allocated_blocks` bei komplexen Sequenzen.
   * Test, dass `allocator_report_leaks` keine Leaks meldet, wenn alles freigegeben wurde.
5. **Randfälle**
   * `my_malloc(0)` – sollte `NULL` liefern.
   * Extrem große / extrem kleine Anfragen, Alignment prüfen.
   * Mehrfache Aufrufe von `allocator_init`.
6. **Plattform-Wrapper**
   * Fehlerpfade von `os_alloc` / `os_free` (z. B. `SIZE_MAX`).
7. **Nebenläufigkeit (später)**
   * Parallelitätstests nach Einführung von Locks.

Diese Liste dient als Leitfaden für die nächste Ausbaustufe der Test-Suite.
