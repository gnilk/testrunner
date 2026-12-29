//
// Fixture for test_forkresults_nix.cpp - NOT part of trun_utests.
// Tests which take too long, to be executed with a module timeout of 1 second.
//
#include <cstdlib>
#include <string>

#include <unistd.h>

#include "testinterface.h"

static int HangIf(const char *where);

extern "C" {
// Gets stuck if FIXTURE_HANG is 'main' or 'exit'
DLL_EXPORT int test_main(ITesting *) { return HangIf("main"); }
DLL_EXPORT int test_exit(ITesting *) { return HangIf("exit"); }

DLL_EXPORT int test_first(ITesting *) { return kTR_Pass; }

DLL_EXPORT int test_hang(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_hang_a(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_hang_b(ITesting *) { sleep(5); return kTR_Pass; }
DLL_EXPORT int test_hang_c(ITesting *) { return kTR_Pass; }

// None of the cases takes too long, but the module does
DLL_EXPORT int test_slow(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_slow_a(ITesting *) { usleep(600000); return kTR_Pass; }
DLL_EXPORT int test_slow_b(ITesting *) { usleep(600000); return kTR_Pass; }
// Together with 'slow_a' too much, but this is another module
DLL_EXPORT int test_slower(ITesting *) { usleep(600000); return kTR_Pass; }

DLL_EXPORT int test_zlast(ITesting *) { return kTR_Pass; }
}

static int HangIf(const char *where) {
    const char *hang = getenv("FIXTURE_HANG");
    if ((hang != nullptr) && (std::string(hang) == where)) {
        sleep(5);
    }
    return kTR_Pass;
}
