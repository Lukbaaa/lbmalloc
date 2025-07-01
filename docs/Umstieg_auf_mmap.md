# Umstieg von `sbrk` auf `mmap` / `VirtualAlloc`

Dieses Dokument beschreibt, warum der Allocator auf seitenbasierte Speicher­syscalls umgestellt wurde, welche Änderungen nötig waren und welche Vor- bzw. Hürden damit verbunden sind.

---

## 1. Motivation für den Umstieg

| Grund | Erläuterung |
|-------|-------------|
| **Portabilität** | `sbrk` ist auf Windows nicht vorhanden und auf vielen Unix‐Systemen als veraltet markiert. |
| **Zukunftssicherheit** | Moderne Allokatoren (jemalloc, tcmalloc, mimalloc, Windows Heap) verwenden seitenorientierte Systemaufrufe und nicht mehr das globale `brk`. |
| **Speicherrückgabe** | `munmap`/`VirtualFree` erlauben es, Speicher dem OS zurück­zugeben – mit `sbrk` ist das nicht möglich. |
| **Thread-Safety** | `sbrk` verändert einen globalen Prozess­zustand; für Multi-Threading muss man synchronisieren. `mmap` ist unabhängiger. |
| **Debug-Features** | Guard-Pages, Lazy Commit und ähnliche Techniken sind nur mit seitenbasierten Aufrufen realisierbar. |

---

## 2. Technische Umsetzung

1. **Plattformabstraktion** (`platform.c/.h`)  
   - `void* os_alloc(size_t size)` holt Speicher;  
     \- POSIX: `mmap(MAP_PRIVATE|MAP_ANONYMOUS)`  
     \- Windows: `VirtualAlloc`  
   - `void os_free(void* ptr, size_t size)` gibt Speicher zurück (z. Z. nur Buddy-Pool).

2. **Allocator-Anpassungen**  
   - Alle drei früheren `sbrk`-Aufrufe wurden durch `os_alloc` ersetzt.  
   - Buddy-Allocator initialisiert seinen Pool jetzt per `os_alloc`; ein optionales `os_free` beim Programmende ist vorgesehen.  
   - Die Listen-Strategien holen weiterhin "so viel wie nötig", verzichten aber (wie zuvor) auf Rückgabe.  
   - Makefile erweitert um `platform.c`.

3. **Tests**  
   - Bestehendes Testprogramm läuft unverändert.  
   - Unter Windows genügt jetzt der Austausch der Compiler-Flags; der Code selbst benötigt keine Änderungen.

---

## 3. Hürden & Komplexität

| Thema | Hürde | Status |
|-------|-------|--------|
| **Seiten-Alignment** | `mmap` liefert bereits page-aligned Speicher; interne 8-Byte-Ausrichtung bleibt bestehen. | ✅ |
| **Rückgabe von Listen-Chunks** | Möchte man Speicher per `munmap` zurückgeben, müssen komplette Chunks erkannt werden. | ❌ (noch offen) |
| **Windows-Spezifika** | `VirtualAlloc` unterscheidet Reserve/Commit; hier sofort Commit. | ✅ |
| **Tools / Header** | `sys/mman.h`, `unistd.h`, `windows.h`. | ✅ |

---

## 4. Vorteile nach Umstellung

* Portabel auf Windows, Linux, macOS, BSD.  
* Möglichkeit, Speicherseiten selektiv zurückzugeben (noch auszubauen).  
* Grundlage für Guard-Pages und andere Debug-Features.  
* Kein globales brk ⇒ weniger Risiko für Race-Conditions bei Multi-Threading.  

---

## 5. Nächste Schritte

1. **Chunk-Verwaltung verbessern** – Ganze Chunks per `os_free` zurückgeben, sobald alle Blöcke frei sind.  
2. **Thread-Safety** – Mutex um interne Strukturen oder arena-basierter Ansatz.  
3. **realloc / calloc** – nutzen ebenfalls `os_alloc`.  
4. **Guard-Pages** – Canary-Mechanismus auf Seitenebene erweitern. 