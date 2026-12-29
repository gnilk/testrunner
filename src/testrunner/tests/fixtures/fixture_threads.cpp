//
// Fixture for test_forkresults_nix.cpp - NOT part of trun_utests.
// Test cases which use ITesting from threads they have created.
//
#include <thread>
#include <vector>

#include "testinterface.h"

extern "C" {
// 5 executed (module main + 4 cases), 3 fail
DLL_EXPORT int test_threads(ITesting *t);
DLL_EXPORT int test_threads_a_info(ITesting *t);
DLL_EXPORT int test_threads_b_assert(ITesting *t);
DLL_EXPORT int test_threads_c_error(ITesting *t);
DLL_EXPORT int test_threads_d_concurrent(ITesting *t);
// 2 executed, 1 fails - Fatal and Abort stop the module
DLL_EXPORT int test_threadfatal(ITesting *t);
DLL_EXPORT int test_threadfatal_a_fatal(ITesting *t);
DLL_EXPORT int test_threadfatal_b_skipped(ITesting *t);
DLL_EXPORT int test_threadabort(ITesting *t);
DLL_EXPORT int test_threadabort_a_abort(ITesting *t);
DLL_EXPORT int test_threadabort_b_skipped(ITesting *t);
}

DLL_EXPORT int test_threads(ITesting *) {
    return kTR_Pass;
}

DLL_EXPORT int test_threads_a_info(ITesting *t) {
    std::thread thread([t]() {
        t->Debug(__LINE__, __FILE__, "debug");
        t->Info(__LINE__, __FILE__, "info");
        t->Warning(__LINE__, __FILE__, "warning");
        ITestingConfig *config = nullptr;
        t->QueryInterface(ITestingConfig_IFace_ID, (void **)&config);
    });
    thread.join();
    return kTR_Pass;
}

DLL_EXPORT int test_threads_b_assert(ITesting *t) {
    std::thread thread([t]() -> int {
        TR_ASSERT(t, false);
        return kTR_Pass;
    });
    thread.join();
    return kTR_Pass;
}

DLL_EXPORT int test_threads_c_error(ITesting *t) {
    std::thread thread([t]() {
        t->Error(__LINE__, __FILE__, "MESSAGE: error");
    });
    thread.join();
    return kTR_Pass;
}

// Every one of the 800 errors must be counted
DLL_EXPORT int test_threads_d_concurrent(ITesting *t) {
    std::vector<std::thread> threads;
    for (int i = 0; i < 8; ++i) {
        threads.emplace_back([t]() {
            for (int j = 0; j < 100; ++j) {
                t->Error(__LINE__, __FILE__, "concurrent %d", j);
            }
        });
    }
    for (auto &thread : threads) {
        thread.join();
    }
    return kTR_Pass;
}

DLL_EXPORT int test_threadfatal(ITesting *) {
    return kTR_Pass;
}

DLL_EXPORT int test_threadfatal_a_fatal(ITesting *t) {
    std::thread thread([t]() {
        t->Fatal(__LINE__, __FILE__, "MESSAGE: fatal");
    });
    thread.join();
    return kTR_Pass;
}

DLL_EXPORT int test_threadfatal_b_skipped(ITesting *) {
    return kTR_Pass;
}

DLL_EXPORT int test_threadabort(ITesting *) {
    return kTR_Pass;
}

DLL_EXPORT int test_threadabort_a_abort(ITesting *t) {
    std::thread thread([t]() {
        t->Abort(__LINE__, __FILE__, "MESSAGE: abort");
    });
    thread.join();
    return kTR_Pass;
}

DLL_EXPORT int test_threadabort_b_skipped(ITesting *) {
    return kTR_Pass;
}
