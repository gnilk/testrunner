//
// Fixture library for test_forkresults_nix.cpp - NOT part of trun_utests.
// It is executed by a separate trun process and the outcome is checked from the outside.
//
#include <cstdlib>
#include <cstring>

#include "testinterface.h"

#define TEN(CASE, M, N) \
    CASE(M, N##0) CASE(M, N##1) CASE(M, N##2) CASE(M, N##3) CASE(M, N##4) \
    CASE(M, N##5) CASE(M, N##6) CASE(M, N##7) CASE(M, N##8) CASE(M, N##9)
#define HUNDRED(CASE, M, N) \
    TEN(CASE, M, N##0) TEN(CASE, M, N##1) TEN(CASE, M, N##2) TEN(CASE, M, N##3) TEN(CASE, M, N##4) \
    TEN(CASE, M, N##5) TEN(CASE, M, N##6) TEN(CASE, M, N##7) TEN(CASE, M, N##8) TEN(CASE, M, N##9)

// 400 passing cases, small results but many of them (~27KB frame)
#define PASS_CASE(M, N) \
    extern "C" DLL_EXPORT int test_##M##_case_with_a_typical_descriptive_name_##N(ITesting *) { return kTR_Pass; }

HUNDRED(PASS_CASE, manypass, 1)
HUNDRED(PASS_CASE, manypass, 2)
HUNDRED(PASS_CASE, manypass, 3)
HUNDRED(PASS_CASE, manypass, 4)

// 4 modules, each with 100 failing cases and ~900 byte messages (~100KB frame per module)
static const char *LongMessage() {
    static char message[900];
    memset(message, 'x', sizeof(message) - 1);
    return message;
}

#define FAIL_CASE(M, N) \
    extern "C" DLL_EXPORT int test_##M##_case##N(ITesting *t) { \
        t->Error(__LINE__, __FILE__, "%s", LongMessage()); \
        return kTR_Fail; \
    }

HUNDRED(FAIL_CASE, biga, 1)
HUNDRED(FAIL_CASE, bigb, 1)
HUNDRED(FAIL_CASE, bigc, 1)
HUNDRED(FAIL_CASE, bigd, 1)

// Leaves the process normally (exit code 0) without ever reporting a result
extern "C" DLL_EXPORT int test_silent_exit(ITesting *) {
    _Exit(0);
}
