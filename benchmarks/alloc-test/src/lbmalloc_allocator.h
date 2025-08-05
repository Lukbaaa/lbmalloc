#pragma once

#include "test_common.h"

#include "lbmalloc/allocator.h"
#include <mutex>

class LbmallocAllocatorForTest {
    ThreadTestRes* res_;
public:
    explicit LbmallocAllocatorForTest(ThreadTestRes* r) : res_(r) {}

    static constexpr bool isFake() { return false; }
    static constexpr const char* name() { return "lbmalloc"; }

    void init()               {
        static std::once_flag once;
        std::call_once(once, []{ lbmalloc_init(); });
        set_alloc_strategy(STRATEGY_FIRST_FIT);
    }
    void* allocate(size_t sz) { return lbmalloc_impl(sz, __FILE__, __LINE__); }
    void  deallocate(void* p) { lbfree_impl(p, __FILE__, __LINE__); }
    void deinit()             {}

    /* Hooks, bei Bedarf leer lassen */
    void doWhateverAfterSetupPhase()   {}
    void doWhateverAfterMainLoopPhase(){}
    void doWhateverAfterCleanupPhase() {}

    ThreadTestRes* getTestRes() { return res_; }
}; 