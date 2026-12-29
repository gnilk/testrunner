//
// Created by Fredrik Kling on 18.08.22.
//

// using dev-version, instead of install version... self-hosting..
#include <chrono>
#include <string>

#include <sys/resource.h>
#include "config.h"
#include "testinterface_internal.h"
#include "../../shared/dynlib.h"
#include "../../shared/procspawn.h"
#include "unix/dynlib_unix.h"

extern "C" {
DLL_EXPORT int test_module(ITesting *t);
DLL_EXPORT int test_module_scan(ITesting *t);
DLL_EXPORT int test_module_symbol(ITesting *t);
DLL_EXPORT int test_module_copysym(ITesting *t);
DLL_EXPORT int test_module_procoutput(ITesting *t);
DLL_EXPORT int test_module_procwait(ITesting *t);
DLL_EXPORT int test_module_procclosedpipes(ITesting *t);
DLL_EXPORT int test_module_procbackground(ITesting *t);
DLL_EXPORT int test_module_procbothpipes(ITesting *t);
DLL_EXPORT int test_module_prockillearly(ITesting *t);
}

static double RunAndMeasureCpu(const std::string &script);
static double CpuTimeSec();

using namespace trun;

DLL_EXPORT int test_module(ITesting *t) {
    // Since we are testing the internals we will be linking against
    // the runner configuration instance and affect the global logger etc..
    Config::Instance();
    gnilk::Logger::SetAllSinkDebugLevel(gnilk::LogLevel::kError);

    return kTR_Pass;
}

DLL_EXPORT int test_module_scan(ITesting *t) {
    DynLibLinux modloader;

#ifdef APPLE
    auto res = modloader.Scan("lib/libtrun_utests.dylib");
#else
    auto res = modloader.Scan("lib/libtrun_utests.so");
#endif
    TR_ASSERT(t, res);
    // We should at least find some testable stuff in our own library...
    TR_ASSERT(t, modloader.Exports().size() > 0);

    return kTR_Pass;
}

DLL_EXPORT int test_module_symbol(ITesting *t) {
    DynLibLinux modloader;

#ifdef APPLE
    auto res = modloader.Scan("lib/libtrun_utests.dylib");
#else
    auto res = modloader.Scan("lib/libtrun_utests.so");
#endif

    TR_ASSERT(t, res);
    // We should find this...
    TR_ASSERT(t, modloader.FindExportedSymbol("test_module_symbol"));
    // but not this..
    TR_ASSERT(t, !modloader.FindExportedSymbol("test_fake_symbol"));

    return kTR_Pass;
}

DLL_EXPORT int test_module_copysym(ITesting *t) {
    DynLibLinux modloader;

#ifdef APPLE
    auto res = modloader.Scan("lib/libtrun_utests.dylib");
#else
    auto res = modloader.Scan("lib/libtrun_utests.so");
#endif
    TR_ASSERT(t, res == true);
    TR_ASSERT(t, modloader.Exports().size() > 0);
    return kTR_Pass;
}

namespace {
    class CollectStdout : public ProcessCallbackBase {
    public:
        void OnStdOutData(std::string chunk) override { data.append(chunk); }
        void OnStdErrData(std::string chunk) override { errorData.append(chunk); }
        std::string data;
        std::string errorData;
    };
}

// ConsumePipes must forward exactly the bytes read from the child, not the whole
// 1024-byte buffer. Pre-fix it null-terminated a fixed-length string and forwarded it
// with the trailing space padding (and an embedded NUL), so a 6-byte 'hello\n' arrived
// as a 1024-char blob. Drive a known-output command through Process and check the size.
DLL_EXPORT int test_module_procoutput(ITesting *t) {
    CollectStdout cb;
    Process proc("echo");           // resolved via PATH by posix_spawnp (like 'nm')
    proc.SetCallback(&cb);
    proc.AddArgument("hello");

    TR_ASSERT(t, proc.ExecuteAndWait());
    TR_ASSERT(t, cb.data == "hello\n");
    TR_ASSERT(t, cb.data.size() == 6);   // no 1024-byte padding, no embedded NUL

    return kTR_Pass;
}

// Waiting for a process must not cost any CPU time
DLL_EXPORT int test_module_procwait(ITesting *t) {
    TR_ASSERT(t, RunAndMeasureCpu("sleep 1") < 0.1);
    return kTR_Pass;
}

// Same when there is nothing left to wait for but the process itself
DLL_EXPORT int test_module_procclosedpipes(ITesting *t) {
    TR_ASSERT(t, RunAndMeasureCpu("exec >&- 2>&-; sleep 1") < 0.1);
    return kTR_Pass;
}

// A background process which has inherited the pipes must not delay the exit of its parent
DLL_EXPORT int test_module_procbackground(ITesting *t) {
    CollectStdout cb;
    Process proc("sh");
    proc.SetCallback(&cb);
    proc.AddArgument(std::string("-c"));
    proc.AddArgument(std::string("sleep 3 & echo hello"));

    const auto tStart = std::chrono::steady_clock::now();
    TR_ASSERT(t, proc.ExecuteAndWait());
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - tStart;

    TR_ASSERT(t, cb.data == "hello\n");
    TR_ASSERT(t, elapsed.count() < 2.0);
    return kTR_Pass;
}

// More than fits in a pipe on both of them, nothing may get lost
DLL_EXPORT int test_module_procbothpipes(ITesting *t) {
    CollectStdout cb;
    Process proc("sh");
    proc.SetCallback(&cb);
    proc.AddArgument(std::string("-c"));
    proc.AddArgument(std::string("head -c 300000 /dev/zero & head -c 200000 /dev/zero >&2; wait"));

    TR_ASSERT(t, proc.ExecuteAndWait());
    TR_ASSERT(t, cb.data.size() == 300000);
    TR_ASSERT(t, cb.errorData.size() == 200000);
    return kTR_Pass;
}

// Killed before it is started (a run can be aborted that early), there is no pid to use yet
DLL_EXPORT int test_module_prockillearly(ITesting *t) {
    CollectStdout cb;
    Process proc("echo");
    proc.SetCallback(&cb);
    proc.AddArgument("hello");
    proc.Kill();

    TR_ASSERT(t, !proc.ExecuteAndWait());
    TR_ASSERT(t, cb.data.empty());
    TR_ASSERT(t, proc.GetExitStatus() == ProcessExitStatus::kAbnormal);
    return kTR_Pass;
}

static double RunAndMeasureCpu(const std::string &script) {
    CollectStdout cb;
    Process proc("sh");
    proc.SetCallback(&cb);
    proc.AddArgument(std::string("-c"));
    proc.AddArgument(script);

    const double tStart = CpuTimeSec();
    proc.ExecuteAndWait();
    return CpuTimeSec() - tStart;
}

// User and system time of this process, children not included
static double CpuTimeSec() {
    rusage usage = {};
    getrusage(RUSAGE_SELF, &usage);
    auto toSec = [](const timeval &tv) { return static_cast<double>(tv.tv_sec) + (static_cast<double>(tv.tv_usec) / 1e6); };
    return toSec(usage.ru_utime) + toSec(usage.ru_stime);
}
