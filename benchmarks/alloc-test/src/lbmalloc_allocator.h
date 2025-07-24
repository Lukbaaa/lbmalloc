#pragma once

#include "test_common.h"

/* Zugriff auf die C-API des Allocators */
extern "C" {
#include "lbmalloc/allocator.h"
}

class LbmallocAllocatorForTest {
    ThreadTestRes* res_;
public:
    explicit LbmallocAllocatorForTest(ThreadTestRes* r) : res_(r) {}

    static constexpr bool isFake() { return false; }
    static constexpr const char* name() { return "lbmalloc"; }

    void init()               { allocator_init(); }
    void* allocate(size_t sz) { return lbmalloc_impl(sz, __FILE__, __LINE__); }
    void  deallocate(void* p) { lbfree_impl(p, __FILE__, __LINE__); }
    void deinit()             { allocator_report_leaks(); }

    /* Hooks, bei Bedarf leer lassen */
    void doWhateverAfterSetupPhase()   {}
    void doWhateverAfterMainLoopPhase(){}
    void doWhateverAfterCleanupPhase() {}

    ThreadTestRes* getTestRes() { return res_; }
}; 