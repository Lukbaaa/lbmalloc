#pragma once

#include <cstdlib>
#include "test_common.h"

class LibcAllocatorForTest {
    ThreadTestRes* res_;
public:
    explicit LibcAllocatorForTest(ThreadTestRes* r): res_(r) {}

    static constexpr bool isFake() { return false; }
    static constexpr const char* name() { return "libc malloc"; }

    void init() {}
    void* allocate(size_t sz) { return std::malloc(sz); }
    void deallocate(void* p) { std::free(p); }
    void deinit() {}

    void doWhateverAfterSetupPhase() {}
    void doWhateverAfterMainLoopPhase() {}
    void doWhateverAfterCleanupPhase() {}

    ThreadTestRes* getTestRes() { return res_; }
}; 