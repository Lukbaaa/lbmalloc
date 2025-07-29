#pragma once

#include "test_common.h"

// Ensure jemalloc header is available
#ifdef __has_include
#  if __has_include(<jemalloc/jemalloc.h>)
#    include <jemalloc/jemalloc.h>
#  else
#    error "jemalloc/jemalloc.h not found – ensure jemalloc development headers are installed"
#  endif
#else
#  include <jemalloc/jemalloc.h>
#endif

class JemallocAllocatorForTest {
    ThreadTestRes* res_;
public:
    explicit JemallocAllocatorForTest(ThreadTestRes* r): res_(r) {}

    static constexpr bool isFake() { return false; }
    static constexpr const char* name() { return "jemalloc"; }

    void init() {
        /* jemalloc is self-initializing; nothing to do.
           Could call mallctl to tune the allocator if desired. */
    }

    void* allocate(size_t sz) {
        return malloc(sz);
    }
    void deallocate(void* p) {
        free(p);
    }
    void deinit() {}

    void doWhateverAfterSetupPhase() {}
    void doWhateverAfterMainLoopPhase() {}
    void doWhateverAfterCleanupPhase() {}

    ThreadTestRes* getTestRes() { return res_; }
}; 