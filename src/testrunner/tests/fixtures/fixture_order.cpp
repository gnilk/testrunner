//
// Fixture for test_forkresults_nix.cpp - NOT part of trun_utests.
// Three modules and a few cases, everything passes. Used to check what a filter selects and in which order.
//
#include "testinterface.h"

extern "C" {
DLL_EXPORT int test_moda(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_moda_one(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_moda_three(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_moda_two(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_modb(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_modc(ITesting *) { return kTR_Pass; }
}
