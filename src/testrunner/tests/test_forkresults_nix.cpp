//
// Black-box tests for how results travel from the module subprocesses to the parent.
// Runs a real trun process (fork mode) on a fixture library and checks the final report.
// Like the 'module' tests this must be executed from the build directory.
//
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#include "ext_testinterface/testinterface.h"
#include "../../shared/procspawn.h"

extern "C" {
DLL_EXPORT int test_forkresults(ITesting *t);
DLL_EXPORT int test_forkresults_manycases(ITesting *t);
DLL_EXPORT int test_forkresults_concurrent(ITesting *t);
DLL_EXPORT int test_forkresults_missing(ITesting *t);
DLL_EXPORT int test_forkresults_nomatch(ITesting *t);
DLL_EXPORT int test_forkresults_samecase(ITesting *t);
DLL_EXPORT int test_forkresults_globalmain(ITesting *t);
DLL_EXPORT int test_forkresults_globalexit(ITesting *t);
DLL_EXPORT int test_forkresults_childmain(ITesting *t);
DLL_EXPORT int test_forkresults_dependency(ITesting *t);
DLL_EXPORT int test_forkresults_libraryname(ITesting *t);
DLL_EXPORT int test_forkresults_casedeps(ITesting *t);
DLL_EXPORT int test_forkresults_casedepsfilter(ITesting *t);
DLL_EXPORT int test_forkresults_casedepsstop(ITesting *t);
DLL_EXPORT int test_forkresults_noflags(ITesting *t);
DLL_EXPORT int test_forkresults_continueonassert(ITesting *t);
DLL_EXPORT int test_forkresults_allowthreadexit(ITesting *t);
DLL_EXPORT int test_forkresults_discardreturn(ITesting *t);
DLL_EXPORT int test_forkresults_skipmoduleglobals(ITesting *t);
DLL_EXPORT int test_forkresults_verbose(ITesting *t);
DLL_EXPORT int test_forkresults_dashfilter(ITesting *t);
DLL_EXPORT int test_forkresults_exitcode(ITesting *t);
DLL_EXPORT int test_forkresults_exitcodenotests(ITesting *t);
DLL_EXPORT int test_forkresults_exitcodelist(ITesting *t);
DLL_EXPORT int test_forkresults_exceptions(ITesting *t);
DLL_EXPORT int test_forkresults_threads(ITesting *t);
DLL_EXPORT int test_forkresults_threadstop(ITesting *t);
DLL_EXPORT int test_forkresults_threadv1(ITesting *t);
DLL_EXPORT int test_forkresults_hookstopmodule(ITesting *t);
DLL_EXPORT int test_forkresults_hookstopall(ITesting *t);
DLL_EXPORT int test_forkresults_abortall(ITesting *t);
DLL_EXPORT int test_forkresults_moduledeps(ITesting *t);
DLL_EXPORT int test_forkresults_moduledepswrong(ITesting *t);
DLL_EXPORT int test_forkresults_badarguments(ITesting *t);
DLL_EXPORT int test_forkresults_help(ITesting *t);
DLL_EXPORT int test_forkresults_killtimeout(ITesting *t);
DLL_EXPORT int test_forkresults_killabort(ITesting *t);
DLL_EXPORT int test_forkresults_killsignal(ITesting *t);
DLL_EXPORT int test_forkresults_leaverunning(ITesting *t);
DLL_EXPORT int test_forkresults_moduleorder(ITesting *t);
DLL_EXPORT int test_forkresults_caseorder(ITesting *t);
DLL_EXPORT int test_forkresults_failures(ITesting *t);
DLL_EXPORT int test_forkresults_multipleasserts(ITesting *t);
DLL_EXPORT int test_forkresults_v1library(ITesting *t);
DLL_EXPORT int test_forkresults_exports(ITesting *t);
// A module of its own, these take some time and 'forkresults' has a time out as well
DLL_EXPORT int test_moduletimeout_sequential(ITesting *t);
DLL_EXPORT int test_moduletimeout_module(ITesting *t);
DLL_EXPORT int test_moduletimeout_globals(ITesting *t);
DLL_EXPORT int test_moduletimeout_silent(ITesting *t);
DLL_EXPORT int test_incompletejson(ITesting *t);
}

static std::string RunFixture(const std::string &options);
static std::string RunDedupFixtures(const std::string &failAt, const std::string &options, const std::string &libraries);
static std::string RunCaseDepsFixture(const std::string &result, const std::string &options);
static std::string RunFlagsFixture(const std::string &options);
static std::string RunTrun(const std::string &environment, const std::string &arguments);
static std::string RunProcTreeFixture(const std::string &arguments, const std::string &whileRunning);
static std::string RunTimeoutFixture(const std::string &hang, const std::string &options);
static std::string RunScript(const std::string &script);
static std::string RemoveWhitespace(const std::string &text);
static std::string FixturePath(const std::string &name);
static std::string LibraryPath(const std::string &path);
static std::string ExecutedTests(const std::string &options);
static bool HasFailure(const std::string &output, const std::string &failure, const std::string &detail);
static bool HasExitCode(const std::string &output, int exitCode);
static bool HasCounts(const std::string &output, int nExecuted, int nFailed);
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
    TR_ASSERT(t, Contains(output, "EXIT=1\n"));
    return kTR_Pass;
}

// A module process that exits normally without reporting must never go unnoticed
DLL_EXPORT int test_forkresults_missing(ITesting *t) {
    auto output = RunFixture("-m silent");
    TR_ASSERT(t, Contains(output, "Modules incomplete: 1\n"));
    TR_ASSERT(t, Contains(output, "silent [no results]\n"));
    TR_ASSERT(t, Contains(output, "EXIT=2\n"));
    return kTR_Pass;
}

// ...but a case filter which matches nothing in the module is not a missing result
DLL_EXPORT int test_forkresults_nomatch(ITesting *t) {
    auto output = RunFixture("-m manypass -t nosuchcase");
    TR_ASSERT(t, Contains(output, "no tests executed (check filters)"));
    TR_ASSERT(t, !Contains(output, "Modules incomplete"));
    TR_ASSERT(t, Contains(output, "EXIT=2\n"));
    return kTR_Pass;
}

//
// Two libraries with the same symbols; main, exit and 3 cases each. All must be counted per library.
//
DLL_EXPORT int test_forkresults_samecase(ITesting *t) {
    TR_ASSERT(t, HasCounts(RunDedupFixtures("nowhere", "", "12"), 10, 0));
    TR_ASSERT(t, HasCounts(RunDedupFixtures("case", "", "12"), 10, 1));
    TR_ASSERT(t, HasCounts(RunDedupFixtures("case", "", "21"), 10, 1));
    TR_ASSERT(t, HasCounts(RunDedupFixtures("case", "--sequential", "12"), 10, 1));
    return kTR_Pass;
}

// When test_main fails nothing else is executed for that library
DLL_EXPORT int test_forkresults_globalmain(ITesting *t) {
    TR_ASSERT(t, HasCounts(RunDedupFixtures("main", "", "12"), 6, 1));
    TR_ASSERT(t, HasCounts(RunDedupFixtures("main", "--sequential", "12"), 6, 1));
    return kTR_Pass;
}

DLL_EXPORT int test_forkresults_globalexit(ITesting *t) {
    TR_ASSERT(t, HasCounts(RunDedupFixtures("exit", "", "12"), 10, 1));
    TR_ASSERT(t, HasCounts(RunDedupFixtures("exit", "--sequential", "12"), 10, 1));
    return kTR_Pass;
}

// test_main fails in the subprocesses only, so no case is executed: main (once, failed) and exit
DLL_EXPORT int test_forkresults_childmain(ITesting *t) {
    TR_ASSERT(t, HasCounts(RunDedupFixtures("childmain", "", "2"), 2, 1));
    return kTR_Pass;
}

// A dependency is executed by several subprocesses; counted once and a failure in any of them counts
DLL_EXPORT int test_forkresults_dependency(ITesting *t) {
    TR_ASSERT(t, HasCounts(RunDedupFixtures("nowhere", "", "2"), 5, 0));
    TR_ASSERT(t, HasCounts(RunDedupFixtures("dependency", "", "2"), 5, 1));
    return kTR_Pass;
}

// Results from a subprocess know which library they belong to
DLL_EXPORT int test_forkresults_libraryname(ITesting *t) {
    auto output = RunDedupFixtures("nowhere", "-G -m cfg -R jsonext", "1");
    TR_ASSERT(t, Contains(output, "\"Library\" : \"" + FixturePath("dedup1") + "\""));
    return kTR_Pass;
}

//
// Case dependencies; a -> y -> z and b, plus module main, exit and one case in a later module.
// One module at a time, otherwise it is random if the later module has started before a stop.
//
static const std::vector<std::string> MODULE_EXECUTION_OPTIONS = {"--sequential", "--max-concurrency 1"};

// Dependencies are executed first and are reported like any other case
DLL_EXPORT int test_forkresults_casedeps(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        auto output = RunCaseDepsFixture("pass", options);
        TR_ASSERT(t, HasCounts(output, 7, 0));
        TR_ASSERT(t, output.find("test_dep_z") < output.find("test_dep_y"));
        TR_ASSERT(t, output.find("test_dep_y") < output.find("test_dep_a"));

        // An ordinary failure doesn't stop the cases depending on it
        TR_ASSERT(t, HasCounts(RunCaseDepsFixture("fail", options), 7, 1));
    }
    return kTR_Pass;
}

// Dependencies are executed even if the filter doesn't include them - and must be reported then too
DLL_EXPORT int test_forkresults_casedepsfilter(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        TR_ASSERT(t, HasCounts(RunCaseDepsFixture("fail", options + " -m dep -t a"), 5, 1));
        TR_ASSERT(t, HasCounts(RunCaseDepsFixture("fail", options + " -m dep -t b"), 3, 0));
    }
    return kTR_Pass;
}

// A dependency can stop the module or the whole run, just like any other case
DLL_EXPORT int test_forkresults_casedepsstop(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        // main, z and exit + the later module
        TR_ASSERT(t, HasCounts(RunCaseDepsFixture("failmodule", options), 4, 1));
        // main, z and exit
        TR_ASSERT(t, HasCounts(RunCaseDepsFixture("failall", options), 3, 1));
    }
    return kTR_Pass;
}

//
// Flags read by the process executing the test must work the same way in a subprocess
//
DLL_EXPORT int test_forkresults_noflags(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        auto output = RunFlagsFixture(options);
        TR_ASSERT(t, HasCounts(output, 4, 3));
        TR_ASSERT(t, !Contains(output, "REACHED: after assert"));
        TR_ASSERT(t, Contains(output, "REACHED: after error"));
    }
    return kTR_Pass;
}

DLL_EXPORT int test_forkresults_continueonassert(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        auto output = RunFlagsFixture(options + " --continue-on-assert");
        TR_ASSERT(t, HasCounts(output, 4, 3));
        TR_ASSERT(t, Contains(output, "REACHED: after assert"));
    }
    return kTR_Pass;
}

DLL_EXPORT int test_forkresults_allowthreadexit(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        auto output = RunFlagsFixture(options + " --allow-thread-exit");
        TR_ASSERT(t, HasCounts(output, 4, 3));
        TR_ASSERT(t, !Contains(output, "REACHED: after error"));
    }
    return kTR_Pass;
}

DLL_EXPORT int test_forkresults_discardreturn(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        TR_ASSERT(t, HasCounts(RunFlagsFixture(options + " -r"), 4, 2));
    }
    return kTR_Pass;
}

DLL_EXPORT int test_forkresults_skipmoduleglobals(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        TR_ASSERT(t, HasCounts(RunFlagsFixture(options + " -g"), 3, 3));
    }
    return kTR_Pass;
}

// Messages from the test cases; the configuration is printed once, not by every subprocess
DLL_EXPORT int test_forkresults_verbose(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        auto output = RunFlagsFixture(options);
        TR_ASSERT(t, !Contains(output, "MESSAGE: info"));

        output = RunFlagsFixture(options + " -v");
        TR_ASSERT(t, Contains(output, "MESSAGE: info"));
        TR_ASSERT(t, !Contains(output, "MESSAGE: debug"));

        output = RunFlagsFixture(options + " -vv");
        TR_ASSERT(t, Contains(output, "MESSAGE: debug"));
        TR_ASSERT(t, HasCounts(output, 4, 3));
        const std::string header = "Current Configuration";
        TR_ASSERT(t, Contains(output, header));
        TR_ASSERT(t, output.find(header) == output.rfind(header));
    }
    return kTR_Pass;
}

// The letters of a filter starting with '-' are not flags; here 'x' (don't execute) and 'r'. The case
// filter is parsed twice in fork mode, by the parent and by the subprocess.
DLL_EXPORT int test_forkresults_dashfilter(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        TR_ASSERT(t, HasCounts(RunFlagsFixture(options + " -t '-,!xr'"), 4, 3));
        TR_ASSERT(t, HasCounts(RunFlagsFixture(options + " -m '-,!xr'"), 4, 3));
    }
    return kTR_Pass;
}

// 0 - all passed, 1 - tests failed, 2 - the result can't be trusted
DLL_EXPORT int test_forkresults_exitcode(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        TR_ASSERT(t, HasExitCode(RunCaseDepsFixture("pass", options), 0));
        TR_ASSERT(t, HasExitCode(RunCaseDepsFixture("fail", options), 1));
        TR_ASSERT(t, HasExitCode(RunCaseDepsFixture("failall", options), 1));
        TR_ASSERT(t, HasExitCode(RunDedupFixtures("main", options, "12"), 1));
    }
    // Failed tests and a module without results
    TR_ASSERT(t, HasExitCode(RunFixture("-m biga,silent"), 2));
    return kTR_Pass;
}

DLL_EXPORT int test_forkresults_exitcodenotests(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        TR_ASSERT(t, HasExitCode(RunFixture(options + " -m nosuchmodule"), 2));
        TR_ASSERT(t, HasExitCode(RunTrun("", options + " nosuchlibrary"), 2));
        // This library has a test_main and test_exit, they are executed but don't count as tests
        TR_ASSERT(t, HasExitCode(RunDedupFixtures("nowhere", options + " -m nosuchmodule", "1"), 2));
    }
    return kTR_Pass;
}

// Not executing anything is what was asked for
DLL_EXPORT int test_forkresults_exitcodelist(ITesting *t) {
    TR_ASSERT(t, HasExitCode(RunFixture("-lx"), 0));
    TR_ASSERT(t, HasExitCode(RunFixture("--help"), 0));
    TR_ASSERT(t, HasExitCode(RunFixture("--version"), 0));
    return kTR_Pass;
}

// An exception leaving a test case fails that case, the runner must survive it
DLL_EXPORT int test_forkresults_exceptions(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        auto output = RunTrun("", options + " " + FixturePath("exceptions"));
        TR_ASSERT(t, HasCounts(output, 5, 3));
        TR_ASSERT(t, HasExitCode(output, 1));
        TR_ASSERT(t, Contains(output, "MESSAGE: std"));
        TR_ASSERT(t, Contains(output, "MESSAGE: nested"));
        TR_ASSERT(t, Contains(output, "unknown exception"));
    }
    return kTR_Pass;
}

// ITesting is used from threads created by the test case
DLL_EXPORT int test_forkresults_threads(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        auto output = RunTrun("", options + " -m threads " + FixturePath("threads"));
        TR_ASSERT(t, HasCounts(output, 5, 3));
        TR_ASSERT(t, HasExitCode(output, 1));
        TR_ASSERT(t, Contains(output, "MESSAGE: error"));
        // result, errors, recorded details
        TR_ASSERT(t, Contains(output, " sec, 1, 800, 800\n"));
    }
    return kTR_Pass;
}

// Fatal and Abort can't terminate such a thread, but they still stop the module
DLL_EXPORT int test_forkresults_threadstop(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        for (const auto &module : {"threadfatal", "threadabort"}) {
            auto output = RunTrun("", options + " -m " + module + " " + FixturePath("threads"));
            TR_ASSERT(t, HasCounts(output, 2, 1));
            TR_ASSERT(t, HasExitCode(output, 1));
        }
    }
    return kTR_Pass;
}

DLL_EXPORT int test_forkresults_threadv1(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        auto output = RunTrun("", options + " " + FixturePath("threadsv1"));
        TR_ASSERT(t, HasCounts(output, 3, 1));
        TR_ASSERT(t, HasExitCode(output, 1));
    }
    return kTR_Pass;
}

// The rest of the module is skipped but the next module ('zlast') is executed
DLL_EXPORT int test_forkresults_hookstopmodule(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        for (const auto &module : {"hookprefatal", "hookpostfatal", "hookmilder", "swallowed"}) {
            auto output = RunTrun("", options + " -m " + module + ",zlast " + FixturePath("hooks"));
            TR_ASSERT(t, HasCounts(output, 4, 1));
            TR_ASSERT(t, HasExitCode(output, 1));
        }
    }
    return kTR_Pass;
}

DLL_EXPORT int test_forkresults_hookstopall(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        for (const auto &module : {"hookpreabort", "hookpostabort"}) {
            auto output = RunTrun("", options + " -m " + module + ",zlast " + FixturePath("hooks"));
            TR_ASSERT(t, HasCounts(output, 2, 1));
            TR_ASSERT(t, HasExitCode(output, 1));
        }
    }
    return kTR_Pass;
}

DLL_EXPORT int test_forkresults_abortall(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        auto output = RunTrun("", options + " -m abortall,zlast " + FixturePath("hooks"));
        TR_ASSERT(t, HasFailure(output, "[tmA]: test_abortall_a", ""));
        TR_ASSERT(t, HasCounts(output, 3, 1));
        TR_ASSERT(t, HasExitCode(output, 1));
        TR_ASSERT(t, Contains(output, "test_abortall_exit"));
        TR_ASSERT(t, !Contains(output, "test_zlast"));
    }
    return kTR_Pass;
}

DLL_EXPORT int test_forkresults_moduledeps(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        // test_main, test_exit and both modules
        auto output = RunTrun("", options + " -m allowed " + FixturePath("moduledeps"));
        TR_ASSERT(t, HasCounts(output, 6, 0));
        TR_ASSERT(t, HasExitCode(output, 0));
    }
    return kTR_Pass;
}

// Declared anywhere but in test_main: fails, and the dependency is not executed
DLL_EXPORT int test_forkresults_moduledepswrong(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        for (const auto &module : {"inmain", "inother", "incase", "inhook"}) {
            auto output = RunTrun("", options + " -m " + module + " " + FixturePath("moduledeps"));
            TR_ASSERT(t, HasCounts(output, 4, 1));
            TR_ASSERT(t, HasExitCode(output, 1));
            TR_ASSERT(t, Contains(output, "must be called from 'test_main'"));
        }
        auto output = RunTrun("FIXTURE_EXIT=1", options + " -m allowed " + FixturePath("moduledeps"));
        TR_ASSERT(t, HasCounts(output, 6, 1));
        TR_ASSERT(t, HasExitCode(output, 1));
    }
    return kTR_Pass;
}

// Nothing is executed
DLL_EXPORT int test_forkresults_badarguments(ITesting *t) {
    for (const auto &options : {"--sequencial", "-z", "--max-concurrency abc", "-mv manypass"}) {
        auto output = RunFixture(options);
        TR_ASSERT(t, HasExitCode(output, 2));
        TR_ASSERT(t, !Contains(output, "=== RUN"));
    }
    return kTR_Pass;
}

// The flags which are easy to forget when a new one is added
DLL_EXPORT int test_forkresults_help(ITesting *t) {
    auto output = RunTrun("", "--help");
    TR_ASSERT(t, HasExitCode(output, 0));
    for (const char letter : std::string("vldSDGgsrcCxROmt")) {
        TR_ASSERT(t, Contains(output, std::string("\n  -") + letter + "  "));
    }
    return kTR_Pass;
}

// A program started by a test case must not survive when its module is killed
DLL_EXPORT int test_forkresults_killtimeout(ITesting *t) {
    auto output = RunProcTreeFixture("--module-timeout 1 -m hang", "");
    TR_ASSERT(t, Contains(output, "hang [timed out]"));
    TR_ASSERT(t, Contains(output, "EXIT=2\n"));
    TR_ASSERT(t, Contains(output, "PROGRAM=gone\n"));
    return kTR_Pass;
}

DLL_EXPORT int test_forkresults_killabort(ITesting *t) {
    auto output = RunProcTreeFixture("--module-timeout 10 --max-concurrency 2 -m hang,zabort", "");
    TR_ASSERT(t, Contains(output, "hang [run aborted]"));
    TR_ASSERT(t, Contains(output, "PROGRAM=gone\n"));
    return kTR_Pass;
}

// The modules don't receive the signal themselves. The exit code tells it was terminated by it (128 + 15)
DLL_EXPORT int test_forkresults_killsignal(ITesting *t) {
    auto output = RunProcTreeFixture("--module-timeout 10 -m hang", "kill -TERM $trun");
    TR_ASSERT(t, Contains(output, "EXIT=143\n"));
    TR_ASSERT(t, Contains(output, "PROGRAM=gone\n"));
    return kTR_Pass;
}

DLL_EXPORT int test_forkresults_leaverunning(ITesting *t) {
    auto output = RunProcTreeFixture("--module-timeout 10 -m leave", "");
    TR_ASSERT(t, Contains(output, "EXIT=0\n"));
    TR_ASSERT(t, Contains(output, "PROGRAM=running\n"));
    return kTR_Pass;
}

// The filter decides the order as well, names matching the same entry are sorted
DLL_EXPORT int test_forkresults_moduleorder(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        const std::string all = options + " -t none -m ";
        TR_ASSERT(t, ExecutedTests(all + "-") == "moda modb modc ");
        TR_ASSERT(t, ExecutedTests(all + "modc,-") == "modc moda modb ");
        TR_ASSERT(t, ExecutedTests(all + "modc,moda") == "modc moda ");
        TR_ASSERT(t, ExecutedTests(all + "modb,'mod*',-") == "modb moda modc ");
        TR_ASSERT(t, ExecutedTests(all + "modc,'!moda',-") == "modc modb ");
        TR_ASSERT(t, ExecutedTests(all + "modc,-,'!moda'") == "modc modb ");
        TR_ASSERT(t, ExecutedTests(all + "'!modb'") == "moda modc ");
    }
    return kTR_Pass;
}

DLL_EXPORT int test_forkresults_caseorder(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        const std::string moda = options + " -m moda -t ";
        TR_ASSERT(t, ExecutedTests(moda + "-") == "moda moda_one moda_three moda_two ");
        TR_ASSERT(t, ExecutedTests(moda + "two,-") == "moda moda_two moda_one moda_three ");
        TR_ASSERT(t, ExecutedTests(moda + "two,one") == "moda moda_two moda_one ");
        TR_ASSERT(t, ExecutedTests(moda + "'t*,!two'") == "moda moda_three ");
        TR_ASSERT(t, ExecutedTests(moda + "'!two'") == "moda moda_one moda_three ");
    }
    return kTR_Pass;
}

// Everything which fails on purpose. Each must fail in its own way and nothing else must fail.
DLL_EXPORT int test_forkresults_failures(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        auto output = RunTrun("", options + " " + FixturePath("failures"));
        TR_ASSERT(t, HasFailure(output, "[Tma]: test_assert_single", "true==false"));
        TR_ASSERT(t, HasFailure(output, "[Tma]: test_assert_multiple", "1==2"));
        TR_ASSERT(t, HasFailure(output, "[tma]: test_badreturn_negative", ""));
        TR_ASSERT(t, Contains(output, "=== INVALID RETURN CODE (-1) for "));
        TR_ASSERT(t, Contains(output, "test_badreturn_negative\n\n"));
        TR_ASSERT(t, HasFailure(output, "[Tma]: test_prefail_dummy (pre-hook)", "fixture_failures.cpp"));
        TR_ASSERT(t, HasFailure(output, "[Tma]: test_postfail_dummy (post-hook)", "fixture_failures.cpp"));
        TR_ASSERT(t, HasFailure(output, "[tMa]: test_abortmod_dummy", ""));
        TR_ASSERT(t, HasFailure(output, "[Tma]: test_rust_assert", "fixture_rust.cpp"));
        TR_ASSERT(t, HasFailure(output, "[Tma]: test_rust_fail", ""));
        TR_ASSERT(t, HasFailure(output, "[tMa]: test_rust_fatal", "asfasf"));
        TR_ASSERT(t, HasCounts(output, 20, 9));
        TR_ASSERT(t, HasExitCode(output, 1));
        TR_ASSERT(t, !Contains(output, "SHOULD NOT BE SEEN"));
        TR_ASSERT(t, !Contains(output, "this should not be seen"));
    }
    return kTR_Pass;
}

DLL_EXPORT int test_forkresults_multipleasserts(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        const std::string multiple = options + " -m assert -t multiple ";
        auto output = RunTrun("", multiple + FixturePath("failures"));
        TR_ASSERT(t, Contains(output, "1==2"));
        TR_ASSERT(t, !Contains(output, "3==4"));

        output = RunTrun("", multiple + "--continue-on-assert " + FixturePath("failures"));
        TR_ASSERT(t, HasFailure(output, "[Tma]: test_assert_multiple", "1==2"));
        TR_ASSERT(t, HasFailure(output, "[Tma]: test_assert_multiple", "3==4"));
        TR_ASSERT(t, HasCounts(output, 2, 1));
    }
    return kTR_Pass;
}

// Built with the V1 interface, the hooks don't return anything
DLL_EXPORT int test_forkresults_v1library(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        auto output = RunTrun("", options + " " + LibraryPath("lib/libtrv1_utest"));
        TR_ASSERT(t, HasCounts(output, 4, 0));
        TR_ASSERT(t, HasExitCode(output, 0));
        TR_ASSERT(t, Contains(output, "Pre V1"));
        TR_ASSERT(t, Contains(output, "Post V1"));
    }
    return kTR_Pass;
}

// A test library must run its own code, not the copy in trun. '-D' disables RTLD_DEEPBIND, which hides it on Linux.
DLL_EXPORT int test_forkresults_exports(ITesting *t) {
    // Log::Debug<const char *>, the fixture proves nothing unless trun has it as well
    TR_ASSERT(t, Contains(RunScript("nm ./trun | grep Log5DebugIJPKcE"), "Log5DebugIJPKcE"));

    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        for (const std::string deepBinding : {"", " -D"}) {
            auto output = RunTrun("", options + deepBinding + " " + FixturePath("exports"));
            TR_ASSERT(t, HasCounts(output, 1, 0));
            TR_ASSERT(t, HasExitCode(output, 0));
        }
    }
    return kTR_Pass;
}

// A test case can't be stopped without a subprocess, so the run ends there. Executed: main, first, hang and hang_a
DLL_EXPORT int test_moduletimeout_sequential(ITesting *t) {
    auto output = RunTimeoutFixture("", "--sequential --module-timeout 1 -m first,hang,zlast");
    TR_ASSERT(t, HasCounts(output, 4, 0));
    TR_ASSERT(t, HasExitCode(output, 2));
    TR_ASSERT(t, Contains(output, "Modules incomplete: 1\n"));
    TR_ASSERT(t, Contains(output, "hang [timed out]\n"));
    TR_ASSERT(t, Contains(output, "test_hang_b' is still running"));
    TR_ASSERT(t, !Contains(output, "test_hang_c"));
    TR_ASSERT(t, !Contains(output, "test_zlast"));
    return kTR_Pass;
}

// The time out is for the module and starts over with the next one
DLL_EXPORT int test_moduletimeout_module(ITesting *t) {
    auto output = RunTimeoutFixture("", "--sequential --module-timeout 1 -m slow");
    TR_ASSERT(t, HasExitCode(output, 2));
    TR_ASSERT(t, Contains(output, "slow [timed out]\n"));

    output = RunTimeoutFixture("", "--sequential --module-timeout 1 -t a -m slow,slower");
    TR_ASSERT(t, HasExitCode(output, 0));
    // No time out
    output = RunTimeoutFixture("", "--sequential --module-timeout 0 -m slow");
    TR_ASSERT(t, HasExitCode(output, 0));
    return kTR_Pass;
}

// These are always executed by trun itself, in fork mode as well
DLL_EXPORT int test_moduletimeout_globals(ITesting *t) {
    for (const auto &options : MODULE_EXECUTION_OPTIONS) {
        for (const std::string global : {"main", "exit"}) {
            auto output = RunTimeoutFixture(global, options + " --module-timeout 1 -m zlast");
            TR_ASSERT(t, HasExitCode(output, 2));
            TR_ASSERT(t, Contains(output, "test_" + global + " [timed out]\n"));
        }
    }
    return kTR_Pass;
}

// The report must be printed even if the output of the tests is suppressed
DLL_EXPORT int test_moduletimeout_silent(ITesting *t) {
    auto output = RunTimeoutFixture("", "-s --sequential --module-timeout 1 -m hang");
    TR_ASSERT(t, HasExitCode(output, 2));
    TR_ASSERT(t, Contains(output, "hang [timed out]\n"));
    TR_ASSERT(t, !Contains(output, "=== RUN"));
    return kTR_Pass;
}

// An incomplete module is part of the JSON and nothing must follow after it
DLL_EXPORT int test_incompletejson(ITesting *t) {
    for (const std::string report : {"json", "jsonext"}) {
        for (const auto &options : MODULE_EXECUTION_OPTIONS) {
            const std::string arguments = "-s -R " + report + " " + options + " --module-timeout 1 -m ";
            auto output = RemoveWhitespace(RunTimeoutFixture("", arguments + "hang"));
            TR_ASSERT(t, Contains(output, R"(],"IncompleteModules":[{"Name":"hang","Reason":"timedout"}]}EXIT=2)"));

            output = RemoveWhitespace(RunTimeoutFixture("", arguments + "first"));
            TR_ASSERT(t, Contains(output, R"(],"IncompleteModules":[]}EXIT=0)"));
        }
    }
    return kTR_Pass;
}

namespace {
    class CollectOutput : public trun::ProcessCallbackBase {
    public:
        void OnStdOutData(std::string chunk) override { data.append(chunk); }
        std::string data;
    };
}

static std::string RunFixture(const std::string &options) {
    return RunTrun("", options + " " + FixturePath("forkresults"));
}

// libraries; the ones to run in order, like "12"
static std::string RunDedupFixtures(const std::string &failAt, const std::string &options, const std::string &libraries) {
    std::string arguments = options;
    for (auto library : libraries) {
        arguments += " " + FixturePath(std::string("dedup") + library);
    }
    return RunTrun("FIXTURE_FAIL=" + failAt + " FIXTURE_MARKER=$dir/marker", arguments);
}

static std::string RunCaseDepsFixture(const std::string &result, const std::string &options) {
    return RunTrun("FIXTURE_RESULT=" + result, options + " " + FixturePath("casedeps"));
}

static std::string RunFlagsFixture(const std::string &options) {
    return RunTrun("", options + " " + FixturePath("flags"));
}

// Through the shell as Process does not expose the exit code. The module timeout is well below
// the default one of the outer trun, so a hang here can't outlive the test.
static std::string RunTrun(const std::string &environment, const std::string &arguments) {
    return RunScript("dir=$(mktemp -d); " + environment + " ./trun --module-timeout 10 " + arguments +
                     " 2>/dev/null; echo EXIT=$?; rm -rf \"$dir\"");
}

// whileRunning; executed once the test case has started the program, $trun is the pid of trun
static std::string RunProcTreeFixture(const std::string &arguments, const std::string &whileRunning) {
    return RunScript(
        "dir=$(mktemp -d); export FIXTURE_PIDFILE=\"$dir/pid\"\n"
        "./trun " + arguments + " " + FixturePath("proctree") + " 2>/dev/null &\n"
        "trun=$!; n=0\n"
        "while [ ! -f \"$dir/pid\" ] && [ $n -lt 100 ]; do sleep 0.05; n=$((n+1)); done\n"
        + whileRunning + "\n"
        "wait $trun; echo EXIT=$?\n"
        "program=$(cat \"$dir/pid\"); sleep 0.2\n"
        "if kill -0 $program 2>/dev/null; then echo PROGRAM=running; kill $program; else echo PROGRAM=gone; fi\n"
        "rm -rf \"$dir\"\n");
}

// hang; the global function to get stuck in. Not using RunTrun, that has a module timeout of its own.
static std::string RunTimeoutFixture(const std::string &hang, const std::string &options) {
    return RunScript("FIXTURE_HANG=" + hang + " ./trun " + options + " " + FixturePath("timeout") + " 2>&1; echo EXIT=$?");
}

static std::string RunScript(const std::string &script) {
    CollectOutput collector;
    trun::Process proc("sh");
    proc.SetCallback(&collector);
    proc.AddArgument(std::string("-c"));
    proc.AddArgument(script);
    if (!proc.ExecuteAndWait()) {
        return {};
    }
    return collector.data;
}

static std::string RemoveWhitespace(const std::string &text) {
    std::string result = text;
    std::erase_if(result, [](unsigned char c) { return std::isspace(c) != 0; });
    return result;
}

static std::string FixturePath(const std::string &name) {
    return LibraryPath("fixtures/libtrun_fixture_" + name);
}

static std::string LibraryPath(const std::string &path) {
#ifdef APPLE
    return path + ".dylib";
#else
    return path + ".so";
#endif
}

// In the order of execution without the 'test_' prefix, like: "moda moda_one "
static std::string ExecutedTests(const std::string &options) {
    const std::string marker = "=== RUN  \t";
    const std::string prefix = "test_";
    const auto output = RunTrun("", options + " " + FixturePath("order"));

    std::string executed;
    for (auto pos = output.find(marker); pos != std::string::npos; pos = output.find(marker, pos + 1)) {
        const auto start = output.find(prefix, pos) + prefix.size();
        executed += output.substr(start, output.find('\n', start) - start) + " ";
    }
    return executed;
}

// failure; like "[Tma]: test_module_case", the detail must be on the same line
static bool HasFailure(const std::string &output, const std::string &failure, const std::string &detail) {
    // Exported symbols start with '_' on macOS
    std::string summary = output.substr(std::min(output.find("Failed:\n"), output.size()));
    for (auto pos = summary.find(": _test_"); pos != std::string::npos; pos = summary.find(": _test_")) {
        summary.erase(pos + 2, 1);
    }
    for (auto pos = summary.find(failure + ","); pos != std::string::npos; pos = summary.find(failure + ",", pos + 1)) {
        if (Contains(summary.substr(pos, summary.find('\n', pos) - pos), detail)) {
            return true;
        }
    }
    return false;
}

static bool HasExitCode(const std::string &output, int exitCode) {
    return Contains(output, "EXIT=" + std::to_string(exitCode) + "\n");
}

static bool HasCounts(const std::string &output, int nExecuted, int nFailed) {
    return Contains(output, "Tests Executed: " + std::to_string(nExecuted) + "\n") &&
           Contains(output, "Tests Failed..: " + std::to_string(nFailed) + "\n");
}

static bool Contains(const std::string &output, const std::string &text) {
    return output.find(text) != std::string::npos;
}
