//
// Fixture for test_forkresults_nix.cpp - NOT part of trun_utests.
// Exceptions leaving a test case: 5 are executed (module main + 4 cases) and 3 cases fail. The last case
// passes, it is only executed if the runner survives the others.
//
#include <stdexcept>

#include "testinterface.h"

extern "C" {
DLL_EXPORT int test_exceptions(ITesting *t);
DLL_EXPORT int test_exceptions_a_std(ITesting *t);
DLL_EXPORT int test_exceptions_b_nested(ITesting *t);
DLL_EXPORT int test_exceptions_c_unknown(ITesting *t);
DLL_EXPORT int test_exceptions_d_pass(ITesting *t);
}

static void ThrowFromFunction();

DLL_EXPORT int test_exceptions(ITesting *) {
    return kTR_Pass;
}

DLL_EXPORT int test_exceptions_a_std(ITesting *) {
    throw std::runtime_error("MESSAGE: std");
}

DLL_EXPORT int test_exceptions_b_nested(ITesting *) {
    ThrowFromFunction();
    return kTR_Pass;
}

DLL_EXPORT int test_exceptions_c_unknown(ITesting *) {
    throw 42;
}

DLL_EXPORT int test_exceptions_d_pass(ITesting *) {
    return kTR_Pass;
}

static void ThrowFromFunction() {
    throw std::runtime_error("MESSAGE: nested");
}
