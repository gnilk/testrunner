//
// Fixture for test_forkresults_nix.cpp - NOT part of trun_utests.
// The V1 interface; a failing assert normally terminates the thread of the test case, but the runner can't do
// that with a thread it didn't create. 3 are executed (module main + 2 cases) and 1 fails.
//
#include <thread>

#include "testinterface_v1.h"

extern "C" {
DLL_EXPORT int test_threadsv1(ITesting *t);
DLL_EXPORT int test_threadsv1_a_assert(ITesting *t);
DLL_EXPORT int test_threadsv1_b_pass(ITesting *t);
}

DLL_EXPORT int test_threadsv1(ITesting *) {
    return kTR_Pass;
}

DLL_EXPORT int test_threadsv1_a_assert(ITesting *t) {
    std::thread thread([t]() {
        TR_ASSERT(t, false);
    });
    thread.join();
    return kTR_Pass;
}

DLL_EXPORT int test_threadsv1_b_pass(ITesting *) {
    return kTR_Pass;
}
