# Compiler and archiver
# Nutze explizit gcc, da Make standardmäßig CC=cc setzt, was unter Windows/MSYS oft nicht vorhanden ist.
# Wer einen anderen Compiler will, kann CC beim Aufruf überschreiben: `make CC=clang`.
CC      := gcc
AR      ?= ar
ARFLAGS ?= rcs
CFLAGS  ?= -Wall -Wextra -g

# -----------------------------------------------------------------------------
# Plattform-Erkennung
# -----------------------------------------------------------------------------
# 1. Native Windows-Shell (cmd/PowerShell, MinGW):  OS==Windows_NT
# 2. MSYS2/Bash: `uname -s` liefert MSYS_NT-…, MINGW64_NT-…, CYGWIN_NT-…
# 3. Alles andere behandeln wir als POSIX (Linux, macOS …)
# -----------------------------------------------------------------------------

ifeq ($(OS),Windows_NT)
    WINDOWS := 1
else
    UNAME_S := $(shell uname -s)
    ifneq (,$(filter MSYS_NT% MINGW% CYGWIN%,$(UNAME_S)))
        WINDOWS := 1
    endif
endif

ifeq ($(WINDOWS),1)
    EXE_EXT    := .exe
    EXTRA_LIBS := -ldbghelp
else
    EXE_EXT    :=
    EXTRA_LIBS :=
endif

# -----------------------------------------------------------------------------
# Targets & sources
# -----------------------------------------------------------------------------
LIBNAME := liblbmalloc.a
SRCS    := lbmalloc.c
OBJS    := $(SRCS:.c=.o)

# -----------------------------------------------------------------------------
# Shared library settings
# -----------------------------------------------------------------------------
ifeq ($(WINDOWS),1)
    SHARED_LIB := lbmalloc.dll
    SHARED_LDFLAGS := -shared
    PIC_FLAG :=
else
    ifeq ($(UNAME_S),Darwin)
        SHARED_EXT := dylib
    else
        SHARED_EXT := so
    endif
    SHARED_LIB := liblbmalloc.$(SHARED_EXT)
    SHARED_LDFLAGS := -shared
    PIC_FLAG := -fPIC
endif

TEST_PROG := test_lbmalloc$(EXE_EXT)

# -----------------------------------------------------------------------------
# Build rules
# -----------------------------------------------------------------------------
.PHONY: all clean

all: $(LIBNAME) $(SHARED_LIB) $(TEST_PROG)

$(LIBNAME): $(OBJS)
	$(AR) $(ARFLAGS) $@ $^

%.o: %.c
	$(CC) $(CFLAGS) $(PIC_FLAG) -c $< -o $@

# Build shared library
$(SHARED_LIB): $(SRCS)
	$(CC) $(CFLAGS) $(PIC_FLAG) $(SHARED_LDFLAGS) -o $@ $(SRCS) $(EXTRA_LIBS)


$(TEST_PROG): test_lbmalloc.c $(LIBNAME) $(SHARED_LIB)
ifeq ($(WINDOWS),1)
	$(CC) $(CFLAGS) -o $@ $< -L. -llbmalloc $(EXTRA_LIBS)
else
	$(CC) $(CFLAGS) -o $@ $< -L. -llbmalloc -Wl,-rpath,'$$ORIGIN' $(EXTRA_LIBS)
endif

clean:
	rm -f $(OBJS) $(LIBNAME) $(SHARED_LIB) $(TEST_PROG)
