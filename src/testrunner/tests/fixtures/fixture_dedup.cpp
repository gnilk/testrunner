//
// Fixture for test_forkresults_nix.cpp - NOT part of trun_utests.
// Built twice (FIXTURE_LIBRARY 1 and 2) to get two libraries with identical symbol names. Library 1
// always passes; library 2 fails in the place given by the environment variable FIXTURE_FAIL:
//   case, main, exit  - that function fails
//   childmain         - test_main passes in the parent process but fails in the module subprocesses
//   dependency        - 'dep' passes the first time and fails when executed again by another process
//
#include <chrono>
#include <cstdlib>
#include <string>
#include <thread>

#include <sys/stat.h>

#include "testinterface.h"

static bool ShouldFail(const std::string &where);
static bool IsFirstProcess();

extern "C" {
DLL_EXPORT int test_main(ITesting *t) {
    t->ModuleDepends("usr", "dep");
    if (ShouldFail("main") || (ShouldFail("childmain") && !IsFirstProcess())) {
        t->Error(__LINE__, __FILE__, "main failed");
        return kTR_Fail;
    }
    return kTR_Pass;
}

DLL_EXPORT int test_exit(ITesting *t) {
    if (ShouldFail("exit")) {
        t->Error(__LINE__, __FILE__, "exit failed");
        return kTR_Fail;
    }
    return kTR_Pass;
}

DLL_EXPORT int test_cfg_load(ITesting *t) {
    if (ShouldFail("case")) {
        t->Error(__LINE__, __FILE__, "case failed");
        return kTR_Fail;
    }
    return kTR_Pass;
}

DLL_EXPORT int test_dep_run(ITesting *t) {
    if (ShouldFail("dependency") && !IsFirstProcess()) {
        // Make sure the passing result is the first one to arrive
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        t->Error(__LINE__, __FILE__, "dependency failed");
        return kTR_Fail;
    }
    return kTR_Pass;
}

DLL_EXPORT int test_usr_run(ITesting *) {
    return kTR_Pass;
}
}

static bool ShouldFail(const std::string &where) {
    const char *failAt = getenv("FIXTURE_FAIL");
    return (FIXTURE_LIBRARY == 2) && (failAt != nullptr) && (where == failAt);
}

// Creating a directory is atomic, only one process succeeds
static bool IsFirstProcess() {
    const char *marker = getenv("FIXTURE_MARKER");
    return (marker != nullptr) && (mkdir(marker, 0700) == 0);
}
