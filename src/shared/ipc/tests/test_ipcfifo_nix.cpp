//
// Unit tests for IPCFifoUnix (the unix FIFO transport for fork results).
//
#include "ext_testinterface/testinterface.h"
#include "unix/IPCFifoUnix.h"

#include <string>
#include <cstdio>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <filesystem>

extern "C" {
DLL_EXPORT int test_ipcfifo(ITesting *t);
DLL_EXPORT int test_ipcfifo_removestale(ITesting *t);
DLL_EXPORT int test_ipcfifo_keepstdin(ITesting *t);
DLL_EXPORT int test_ipcfifo_separate(ITesting *t);
DLL_EXPORT int test_ipcfifo_noowner(ITesting *t);
}

DLL_EXPORT int test_ipcfifo(ITesting *t) {
    return kTR_Pass;
}

// Open() is supposed to remove a leftover fifo file from a previously crashed
// run before creating its own. The fifo path is '/tmp/testrunner_<pid>_<n>' (see
// IPCFifoUnix.cpp) where n increases with every Open(). Plant a stale regular file at that exact path and confirm
// Open() still succeeds (mkfifo would fail with EEXIST if it wasn't removed).
DLL_EXPORT int test_ipcfifo_removestale(ITesting *t) {
    // Learn the current number, the next Open() uses the one after it
    gnilk::IPCFifoUnix previous;
    TR_ASSERT(t, previous.Open());
    const std::string prefix = "/tmp/testrunner_" + std::to_string(getpid()) + "_";
    const std::string previousName = previous.EndpointName();
    previous.Close();
    TR_ASSERT(t, previousName.rfind(prefix, 0) == 0);
    std::string staleName = prefix + std::to_string(std::stoi(previousName.substr(prefix.size())) + 1);

    // Start clean, then plant a stale file at the exact path Open() will use.
    std::filesystem::remove(staleName);
    FILE *f = fopen(staleName.c_str(), "w");
    TR_ASSERT(t, f != nullptr);
    fputs("stale", f);
    fclose(f);
    TR_ASSERT(t, std::filesystem::exists(staleName));

    gnilk::IPCFifoUnix ipc;
    bool opened = ipc.Open();
    const std::string openedName = ipc.EndpointName();
    ipc.Close();

    // Clean up regardless of outcome so a failed run doesn't poison the next.
    std::filesystem::remove(staleName);

    TR_ASSERT(t, opened);
    TR_ASSERT(t, openedName == staleName);
    return kTR_Pass;
}

// Regression: Open() used to store mkfifo()'s return (0 on success) in 'fifofd', and Close() did
// close(fifofd) == close(0) - silently closing the owner's stdin. Verify an owner Open()/Close()
// leaves fd 0 exactly as it was. We point fd 0 at /dev/null first so the check is deterministic
// even when the runner was started with stdin closed/redirected, and restore the real stdin after.
DLL_EXPORT int test_ipcfifo_keepstdin(ITesting *t) {
    int savedStdin = dup(0);                          // -1 if stdin was already closed
    int devnull = open("/dev/null", O_RDONLY);
    TR_ASSERT(t, devnull >= 0);
    dup2(devnull, 0);                                 // fd 0 is now a known-open descriptor

    gnilk::IPCFifoUnix ipc;
    bool opened = ipc.Open();
    ipc.Close();

    bool stdinStillOpen = (fcntl(0, F_GETFD) != -1);  // the bug closed fd 0 in Close()

    // Restore the process's real stdin no matter what.
    if (savedStdin >= 0) {
        dup2(savedStdin, 0);
        close(savedStdin);
    }
    close(devnull);

    TR_ASSERT(t, opened);
    TR_ASSERT(t, stdinStillOpen);
    return kTR_Pass;
}

// Every module subprocess has its own fifo: what is written to one must not show up in another
DLL_EXPORT int test_ipcfifo_separate(ITesting *t) {
    gnilk::IPCFifoUnix first;
    gnilk::IPCFifoUnix second;
    TR_ASSERT(t, first.Open());
    TR_ASSERT(t, second.Open());
    TR_ASSERT(t, first.EndpointName() != second.EndpointName());

    gnilk::IPCFifoUnix sender;
    TR_ASSERT(t, sender.ConnectTo(second.EndpointName()));
    TR_ASSERT(t, sender.Write("hello", 5) == 5);
    sender.Close();

    TR_ASSERT(t, !first.Available());
    char buffer[16] = {};
    TR_ASSERT(t, second.Read(buffer, sizeof(buffer)) == 5);
    TR_ASSERT(t, std::string(buffer) == "hello");

    first.Close();
    second.Close();
    return kTR_Pass;
}

// Without an owner the sender must fail right away. It used to connect (being its own reader) and
// then block forever once the pipe was full, leaving an orphaned subprocess behind.
DLL_EXPORT int test_ipcfifo_noowner(ITesting *t) {
    const std::string name = "/tmp/testrunner_noowner_" + std::to_string(getpid());
    TR_ASSERT(t, mkfifo(name.c_str(), 0600) == 0);

    gnilk::IPCFifoUnix sender;
    const bool isConnected = sender.ConnectTo(name);
    sender.Close();
    std::filesystem::remove(name);

    TR_ASSERT(t, !isConnected);
    return kTR_Pass;
}
