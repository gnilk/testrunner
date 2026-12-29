//
// Fixture for test_forkresults_nix.cpp - NOT part of trun_utests.
// Test cases which start a program ('sleep 20') and leave it running. The pid of the program is written to the
// file given by the environment variable FIXTURE_PIDFILE.
//
#include <cstdio>
#include <cstdlib>
#include <string>

#include <spawn.h>
#include <unistd.h>

#include "testinterface.h"

extern char **environ;

static bool StartProgram();
static bool IsProgramStarted();

extern "C" {
// Never finishes by itself
DLL_EXPORT int test_hang(ITesting *) {
    StartProgram();
    sleep(20);
    return kTR_Pass;
}

// Finishes normally
DLL_EXPORT int test_leave(ITesting *) {
    return StartProgram() ? kTR_Pass : kTR_Fail;
}

// Stops the whole run as soon as 'hang' has started the program
DLL_EXPORT int test_zabort(ITesting *t) {
    for (int i = 0; (i < 500) && !IsProgramStarted(); ++i) {
        usleep(10000);
    }
    t->Abort(__LINE__, __FILE__, "stop");
    return kTR_FailAll;
}
}

static bool StartProgram() {
    char program[] = "sleep";
    char seconds[] = "20";
    char *argv[] = {program, seconds, nullptr};
    pid_t pid = 0;
    if (posix_spawnp(&pid, program, nullptr, nullptr, argv, environ) != 0) {
        return false;
    }
    // Written to another file first, whoever waits for the file must see all of it
    const std::string pidFile = getenv("FIXTURE_PIDFILE");
    const std::string temporaryFile = pidFile + ".tmp";
    FILE *file = fopen(temporaryFile.c_str(), "w");
    if (file == nullptr) {
        return false;
    }
    fprintf(file, "%d\n", (int)pid);
    fclose(file);
    return (rename(temporaryFile.c_str(), pidFile.c_str()) == 0);
}

static bool IsProgramStarted() {
    return (access(getenv("FIXTURE_PIDFILE"), F_OK) == 0);
}
