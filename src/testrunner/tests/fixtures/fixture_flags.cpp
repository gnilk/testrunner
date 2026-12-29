//
// Fixture for test_forkresults_nix.cpp - NOT part of trun_utests.
// Each case behaves differently depending on one command line flag; without any flag 4 are executed
// (module main + 3 cases) and all 3 cases fail.
//
#include <cstdio>

#include "testinterface.h"

extern "C" {
// Skipped with -g, the messages are visible with -v (info) and -vv (debug)
DLL_EXPORT int test_flags(ITesting *t) {
    t->Info(__LINE__, __FILE__, "MESSAGE: info");
    t->Debug(__LINE__, __FILE__, "MESSAGE: debug");
    return kTR_Pass;
}

// Continues after the assert with --continue-on-assert
DLL_EXPORT int test_flags_assert(ITesting *t) {
    TR_ASSERT(t, false);
    printf("REACHED: after assert\n");
    return kTR_Pass;
}

// Stops at the error with --allow-thread-exit
DLL_EXPORT int test_flags_error(ITesting *t) {
    t->Error(__LINE__, __FILE__, "just an error");
    printf("REACHED: after error\n");
    return kTR_Pass;
}

// Passes with -r
DLL_EXPORT int test_flags_returncode(ITesting *) {
    return kTR_Fail;
}
}
