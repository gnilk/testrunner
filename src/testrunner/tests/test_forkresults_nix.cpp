//
// Black-box tests for how results travel from the module subprocesses to the parent.
// Runs a real trun process (fork mode) on a fixture library and checks the final report.
// Like the 'module' tests this must be executed from the build directory.
//
#include <string>

#include "ext_testinterface/testinterface.h"
#include "../../shared/procspawn.h"

extern "C" {
DLL_EXPORT int test_forkresults(ITesting *t);
DLL_EXPORT int test_forkresults_manycases(ITesting *t);
DLL_EXPORT int test_forkresults_concurrent(ITesting *t);
DLL_EXPORT int test_forkresults_missing(ITesting *t);
DLL_EXPORT int test_forkresults_nomatch(ITesting *t);
}

static std::string RunFixture(const std::string &options);
static bool Contains(const std::string &output, const std::string &text);

// Without the fixture every test below would be meaningless, so check that first
DLL_EXPORT int test_forkresults(ITesting *t) {
    auto output = RunFixture("--sequential -m manypass");
    TR_ASSERT(t, Contains(output, "Tests Executed: 400\n"));
    return kTR_Pass;
}

// One module whose result frame is larger than the pipe buffer
DLL_EXPORT int test_forkresults_manycases(ITesting *t) {
    auto output = RunFixture("-m manypass");
    TR_ASSERT(t, Contains(output, "Tests Executed: 400\n"));
    TR_ASSERT(t, Contains(output, "EXIT=0\n"));
    return kTR_Pass;
}

// Several modules writing large frames at the same time - they must not get mixed up
DLL_EXPORT int test_forkresults_concurrent(ITesting *t) {
    auto output = RunFixture("--max-concurrency 4 -m 'big*'");
    TR_ASSERT(t, Contains(output, "Tests Executed: 400\n"));
    TR_ASSERT(t, Contains(output, "Tests Failed..: 400\n"));
    TR_ASSERT(t, Contains(output, "EXIT=0\n"));
    return kTR_Pass;
}

// A module process that exits normally without reporting must never go unnoticed
DLL_EXPORT int test_forkresults_missing(ITesting *t) {
    auto output = RunFixture("-m silent");
    TR_ASSERT(t, Contains(output, "Modules incomplete: 1\n"));
    TR_ASSERT(t, Contains(output, "silent [no results]\n"));
    TR_ASSERT(t, Contains(output, "EXIT=1\n"));
    return kTR_Pass;
}

// ...but a case filter which matches nothing in the module is not a missing result
DLL_EXPORT int test_forkresults_nomatch(ITesting *t) {
    auto output = RunFixture("-m manypass -t nosuchcase");
    TR_ASSERT(t, Contains(output, "no tests executed (check filters)"));
    TR_ASSERT(t, !Contains(output, "Modules incomplete"));
    TR_ASSERT(t, Contains(output, "EXIT=0\n"));
    return kTR_Pass;
}

namespace {
    class CollectOutput : public trun::ProcessCallbackBase {
    public:
        void OnStdOutData(std::string chunk) override { data.append(chunk); }
        std::string data;
    };
}

// Through the shell as Process does not expose the exit code. The module timeout is well below
// the default one of the outer trun, so a hang here can't outlive the test.
static std::string RunFixture(const std::string &options) {
#ifdef APPLE
    const std::string library = "fixtures/libtrun_fixture_forkresults.dylib";
#else
    const std::string library = "fixtures/libtrun_fixture_forkresults.so";
#endif
    CollectOutput collector;
    trun::Process proc("sh");
    proc.SetCallback(&collector);
    proc.AddArgument(std::string("-c"));
    proc.AddArgument(std::string("./trun --module-timeout 10 " + options + " " + library + " 2>/dev/null; echo EXIT=$?"));
    if (!proc.ExecuteAndWait()) {
        return {};
    }
    return collector.data;
}

static bool Contains(const std::string &output, const std::string &text) {
    return output.find(text) != std::string::npos;
}
