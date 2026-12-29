//
// Fixture for test_forkresults_nix.cpp - NOT part of trun_utests.
// Module dependencies must be declared in test_main, everywhere else it is a failure.
// Each of the modules 'inmain', 'inother', 'incase' and 'inhook' executes 2 (module main + 1 case) and 1 fails.
// With the environment variable FIXTURE_EXIT set test_exit fails as well.
//
#include <cstdlib>

#include "testinterface.h"

static int DeclareInHook(ITesting *t);

extern "C" {
DLL_EXPORT int test_main(ITesting *t) {
    t->ModuleDepends("allowed", "zdep");
    return kTR_Pass;
}

DLL_EXPORT int test_exit(ITesting *t) {
    if (getenv("FIXTURE_EXIT") != nullptr) {
        t->ModuleDepends("allowed", "zdep");
    }
    return kTR_Pass;
}

// Declared in test_main, 'zdep' (2 executed) comes first
DLL_EXPORT int test_allowed(ITesting *) {
    return kTR_Pass;
}

DLL_EXPORT int test_allowed_run(ITesting *) {
    return kTR_Pass;
}

DLL_EXPORT int test_inmain(ITesting *t) {
    t->ModuleDepends("inmain", "zdep");
    return kTR_Pass;
}

DLL_EXPORT int test_inmain_run(ITesting *) {
    return kTR_Pass;
}

// For a module which has not been started yet
DLL_EXPORT int test_inother(ITesting *t) {
    t->ModuleDepends("zlast", "zdep");
    return kTR_Pass;
}

DLL_EXPORT int test_inother_run(ITesting *) {
    return kTR_Pass;
}

DLL_EXPORT int test_incase(ITesting *) {
    return kTR_Pass;
}

DLL_EXPORT int test_incase_run(ITesting *t) {
    t->ModuleDepends("zlast", "zdep");
    return kTR_Pass;
}

DLL_EXPORT int test_inhook(ITesting *t) {
    t->SetPreCaseCallback(DeclareInHook);
    return kTR_Pass;
}

DLL_EXPORT int test_inhook_run(ITesting *) {
    return kTR_Pass;
}

DLL_EXPORT int test_zdep(ITesting *) {
    return kTR_Pass;
}

DLL_EXPORT int test_zdep_run(ITesting *) {
    return kTR_Pass;
}

DLL_EXPORT int test_zlast(ITesting *) {
    return kTR_Pass;
}
}

static int DeclareInHook(ITesting *t) {
    t->ModuleDepends("zlast", "zdep");
    return kTR_Pass;
}
