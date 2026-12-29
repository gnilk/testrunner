//
// Fixture for test_forkresults_nix.cpp - NOT part of trun_utests.
// Case dependencies which sort after the case depending on them: a -> y -> z, 'b' is independent.
// The environment variable FIXTURE_RESULT decides what 'z' returns: pass, fail, failmodule or failall
//
#include <cstdlib>
#include <string>

#include "testinterface.h"

static int ResultFromEnvironment();

extern "C" {
DLL_EXPORT int test_dep(ITesting *t) {
    t->CaseDepends("a", "y");
    t->CaseDepends("y", "z");
    return kTR_Pass;
}

DLL_EXPORT int test_dep_a(ITesting *) {
    return kTR_Pass;
}

DLL_EXPORT int test_dep_b(ITesting *) {
    return kTR_Pass;
}

DLL_EXPORT int test_dep_y(ITesting *) {
    return kTR_Pass;
}

DLL_EXPORT int test_dep_z(ITesting *) {
    return ResultFromEnvironment();
}

DLL_EXPORT int test_dep_exit(ITesting *) {
    return kTR_Pass;
}

// Another module, executed after 'dep'
DLL_EXPORT int test_later_run(ITesting *) {
    return kTR_Pass;
}
}

static int ResultFromEnvironment() {
    const char *value = getenv("FIXTURE_RESULT");
    const std::string result = (value != nullptr) ? value : "pass";
    if (result == "fail") {
        return kTR_Fail;
    }
    if (result == "failmodule") {
        return kTR_FailModule;
    }
    if (result == "failall") {
        return kTR_FailAll;
    }
    return kTR_Pass;
}
