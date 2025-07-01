CC = gcc
CFLAGS = -Wall -Wextra -g #-Wno-deprecated-declarations
AR = ar
ARFLAGS = rcs

# Library name
LIBNAME = liballocator.a

# Source files
SRCS = allocator.c
OBJS = $(SRCS:.c=.o)

# Test program
TEST_PROG = test_allocator

# Default target
all: $(LIBNAME) $(TEST_PROG)

# Create the static library
$(LIBNAME): $(OBJS)
	$(AR) $(ARFLAGS) $@ $^

# Compile source files
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# Build test program
$(TEST_PROG): test_allocator.c $(LIBNAME)
	$(CC) $(CFLAGS) -o $@ $< -L. -lallocator

# Clean build files
clean:
	rm -f $(OBJS) $(LIBNAME) $(TEST_PROG)

.PHONY: all clean 