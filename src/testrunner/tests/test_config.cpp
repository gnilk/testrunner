//
// Unit tests for Config::FromArguments command-line parsing.
//
// Covers two regressions in the ArgParser-based parser (config.cpp):
//   * '-t <case>' without '-m' must only populate the test-case filter, not the
//     module filter (a bare '-t' previously ran nothing).
//   * '-d' (dump config) and '-D' (disable Linux RTLD_DEEPBIND) must be two
//     independent flags (they previously collided on '-d').
//
#include "../testinterface_internal.h"
#include "../config.h"
#include <vector>
#include <string>

using namespace trun;

extern "C" {
    DLL_EXPORT int test_config(ITesting *t);
    DLL_EXPORT int test_config_twithoutm(ITesting *t);
    DLL_EXPORT int test_config_dumponly(ITesting *t);
    DLL_EXPORT int test_config_deepbind(ITesting *t);
    DLL_EXPORT int test_config_emptyfilter(ITesting *t);
    DLL_EXPORT int test_config_subprocessargs(ITesting *t);
    DLL_EXPORT int test_config_dashvalue(ITesting *t);
    DLL_EXPORT int test_config_dashvaluelast(ITesting *t);
    DLL_EXPORT int test_config_flagsaroundvalue(ITesting *t);
    DLL_EXPORT int test_config_subprocessdefaults(ITesting *t);
    DLL_EXPORT int test_config_unknownoption(ITesting *t);
    DLL_EXPORT int test_config_missingvalue(ITesting *t);
    DLL_EXPORT int test_config_badnumber(ITesting *t);
    DLL_EXPORT int test_config_bundledvalue(ITesting *t);
    DLL_EXPORT int test_config_inputsanywhere(ITesting *t);
    DLL_EXPORT int test_config_queryinterface(ITesting *t);
}

static Config::FromArgRes Parse(const std::vector<const char *> &arguments, Config &outConfig);
static bool IsRejected(const std::vector<const char *> &arguments);

DLL_EXPORT int test_config(ITesting *t) {
    return kTR_Pass;
}

// '-t <case>' without '-m' should only set the test-case filter and leave the
// module filter at its match-all default ('-'). Previously '-t' was also fed
// into the module filter (which replaces the list), so a bare '-t' filtered out
// every module and ran nothing.
DLL_EXPORT int test_config_twithoutm(ITesting *t) {
    Config saved = Config::Instance();

    const char *argv[] = {"trun", "-t", "split", "lib.so"};
    auto res = Config::FromArguments(4, argv);

    auto modules = Config::Instance().modules;
    auto testcases = Config::Instance().testcases;

    Config::Instance() = saved;

    TR_ASSERT(t, res == Config::FromArgRes::kSuccess);
    // module filter must stay at the match-all default
    TR_ASSERT(t, modules.size() == 1);
    TR_ASSERT(t, modules[0] == "-");
    // test-case filter must hold the requested case
    TR_ASSERT(t, testcases.size() == 1);
    TR_ASSERT(t, testcases[0] == "split");
    return kTR_Pass;
}

// An all-separator/whitespace filter ('-t ,,,') splits to zero usable entries.
// It must NOT overwrite the match-all default and silently run nothing - the
// filter is ignored (with a stderr warning) and '-' is left in place.
DLL_EXPORT int test_config_emptyfilter(ITesting *t) {
    Config saved = Config::Instance();

    const char *argv[] = {"trun", "-t", ",,,", "-m", "  ", "lib.so"};
    auto res = Config::FromArguments(6, argv);

    auto modules = Config::Instance().modules;
    auto testcases = Config::Instance().testcases;

    Config::Instance() = saved;

    TR_ASSERT(t, res == Config::FromArgRes::kSuccess);
    // both filters must stay at the match-all default rather than becoming empty
    TR_ASSERT(t, testcases.size() == 1);
    TR_ASSERT(t, testcases[0] == "-");
    TR_ASSERT(t, modules.size() == 1);
    TR_ASSERT(t, modules[0] == "-");
    return kTR_Pass;
}

// '-d' should only request the configuration dump and must NOT change Linux
// deep-binding behaviour (that is the separate '-D' flag).
DLL_EXPORT int test_config_dumponly(ITesting *t) {
    Config saved = Config::Instance();

    const char *argv[] = {"trun", "-d", "lib.so"};
    auto res = Config::FromArguments(3, argv);

    bool dumpConfig = Config::Instance().dumpConfig;
    bool useDeepBinding = Config::Instance().linuxUseDeepBinding;

    Config::Instance() = saved;

    TR_ASSERT(t, res == Config::FromArgRes::kSuccess);
    TR_ASSERT(t, dumpConfig == true);
    TR_ASSERT(t, useDeepBinding == true);
    return kTR_Pass;
}

// '-D' should disable Linux deep-binding and must NOT request the config dump.
DLL_EXPORT int test_config_deepbind(ITesting *t) {
    Config saved = Config::Instance();

    const char *argv[] = {"trun", "-D", "lib.so"};
    auto res = Config::FromArguments(3, argv);

    bool dumpConfig = Config::Instance().dumpConfig;
    bool useDeepBinding = Config::Instance().linuxUseDeepBinding;

    Config::Instance() = saved;

    TR_ASSERT(t, res == Config::FromArgRes::kSuccess);
    TR_ASSERT(t, dumpConfig == false);
    TR_ASSERT(t, useDeepBinding == false);
    return kTR_Pass;
}

// Everything affecting the execution of a test must survive the trip to a module subprocess
DLL_EXPORT int test_config_subprocessargs(ITesting *t) {
    Config saved = Config::Instance();

    const char *argv[] = {"trun", "-GgDcCrvv", "--continue-on-assert", "--allow-thread-exit", "-t", "one,!two", "lib.so"};
    Config::FromArguments(7, argv);
    const auto arguments = Config::Instance().ToSubProcessArguments();

    // Parse in the same way as the subprocess, starting from the defaults
    Config::Instance() = saved;
    std::vector<const char *> subArgv = {"trun"};
    for (const auto &argument : arguments) {
        subArgv.push_back(argument.c_str());
    }
    subArgv.push_back("lib.so");
    const auto res = Config::FromArguments(static_cast<int>(subArgv.size()), subArgv.data());
    const Config parsed = Config::Instance();
    Config::Instance() = saved;

    TR_ASSERT(t, res == Config::FromArgRes::kSuccess);
    TR_ASSERT(t, !parsed.testGlobalMain);
    TR_ASSERT(t, !parsed.testModuleGlobals);
    TR_ASSERT(t, !parsed.linuxUseDeepBinding);
    TR_ASSERT(t, !parsed.skipOnModuleFail);
    TR_ASSERT(t, !parsed.stopOnAllFail);
    TR_ASSERT(t, parsed.discardTestReturnCode);
    TR_ASSERT(t, parsed.verbose == 2);
    TR_ASSERT(t, parsed.continueOnAssert);
    TR_ASSERT(t, parsed.testExecutionType == TestExecutiontype::kThreadedWithExit);
    TR_ASSERT(t, parsed.testcases == std::vector<std::string>({"one", "!two"}));
    TR_ASSERT(t, parsed.inputs == std::vector<std::string>({"lib.so"}));
    return kTR_Pass;
}

DLL_EXPORT int test_config_subprocessdefaults(ITesting *t) {
    Config saved = Config::Instance();

    const char *argv[] = {"trun", "lib.so"};
    Config::FromArguments(2, argv);
    const auto arguments = Config::Instance().ToSubProcessArguments();
    Config::Instance() = saved;

    TR_ASSERT(t, arguments.empty());
    return kTR_Pass;
}

// The value of an option can start with '-' (like: '-t -,!exit'), that doesn't make it a list of flags.
// The letters used here are all flags; -x would turn off the execution
DLL_EXPORT int test_config_dashvalue(ITesting *t) {
    Config saved = Config::Instance();

    const char *argv[] = {"trun", "-m", "-,!sdvS", "-t", "-,!exitcCgGrl", "lib.so"};
    const auto res = Config::FromArguments(6, argv);
    const Config parsed = Config::Instance();
    Config::Instance() = saved;

    TR_ASSERT(t, res == Config::FromArgRes::kSuccess);
    TR_ASSERT(t, parsed.modules == std::vector<std::string>({"-", "!sdvS"}));
    TR_ASSERT(t, parsed.testcases == std::vector<std::string>({"-", "!exitcCgGrl"}));
    TR_ASSERT(t, parsed.inputs == std::vector<std::string>({"lib.so"}));
    TR_ASSERT(t, parsed.executeTests);
    TR_ASSERT(t, parsed.verbose == 0);
    TR_ASSERT(t, !parsed.listTests);
    TR_ASSERT(t, !parsed.dumpConfig);
    TR_ASSERT(t, !parsed.suppressProgressMsg);
    TR_ASSERT(t, !parsed.printPassSummary);
    TR_ASSERT(t, !parsed.discardTestReturnCode);
    TR_ASSERT(t, parsed.skipOnModuleFail);
    TR_ASSERT(t, parsed.stopOnAllFail);
    TR_ASSERT(t, parsed.testModuleGlobals);
    TR_ASSERT(t, parsed.testGlobalMain);
    return kTR_Pass;
}

// A value which is identical to an option is still just a value
DLL_EXPORT int test_config_dashvaluelast(ITesting *t) {
    Config saved = Config::Instance();

    const char *argv[] = {"trun", "-m", "-t", "-t", "--sequential", "one.so", "two.so"};
    const auto res = Config::FromArguments(7, argv);
    const Config parsed = Config::Instance();
    Config::Instance() = saved;

    TR_ASSERT(t, res == Config::FromArgRes::kSuccess);
    TR_ASSERT(t, parsed.modules == std::vector<std::string>({"-t"}));
    TR_ASSERT(t, parsed.testcases == std::vector<std::string>({"--sequential"}));
    TR_ASSERT(t, parsed.moduleExecuteType == saved.moduleExecuteType);
    TR_ASSERT(t, parsed.inputs == std::vector<std::string>({"one.so", "two.so"}));
    return kTR_Pass;
}

// Real flags must be found before, between and after the values - also when bundled
DLL_EXPORT int test_config_flagsaroundvalue(ITesting *t) {
    Config saved = Config::Instance();

    const char *argv[] = {"trun", "-vS", "-m", "-,!list", "-r", "-t", "-,!exit", "-gv", "lib.so"};
    const auto res = Config::FromArguments(9, argv);
    const Config parsed = Config::Instance();
    Config::Instance() = saved;

    TR_ASSERT(t, res == Config::FromArgRes::kSuccess);
    TR_ASSERT(t, parsed.verbose == 2);
    TR_ASSERT(t, parsed.printPassSummary);
    TR_ASSERT(t, parsed.discardTestReturnCode);
    TR_ASSERT(t, !parsed.testModuleGlobals);
    TR_ASSERT(t, !parsed.listTests);
    TR_ASSERT(t, parsed.executeTests);
    TR_ASSERT(t, parsed.inputs == std::vector<std::string>({"lib.so"}));
    return kTR_Pass;
}

DLL_EXPORT int test_config_unknownoption(ITesting *t) {
    TR_ASSERT(t, IsRejected({"--sequencial", "lib.so"}));
    TR_ASSERT(t, IsRejected({"--module-timeout=5", "lib.so"}));
    TR_ASSERT(t, IsRejected({"-z", "lib.so"}));
    TR_ASSERT(t, IsRejected({"-vzS", "lib.so"}));
    TR_ASSERT(t, IsRejected({"lib.so", "--nope"}));
    return kTR_Pass;
}

DLL_EXPORT int test_config_missingvalue(ITesting *t) {
    TR_ASSERT(t, IsRejected({"lib.so", "-m"}));
    TR_ASSERT(t, IsRejected({"lib.so", "-t"}));
    TR_ASSERT(t, IsRejected({"lib.so", "-R"}));
    TR_ASSERT(t, IsRejected({"lib.so", "-O"}));
    TR_ASSERT(t, IsRejected({"lib.so", "-vm"}));
    TR_ASSERT(t, IsRejected({"lib.so", "--module-timeout"}));
    return kTR_Pass;
}

DLL_EXPORT int test_config_badnumber(ITesting *t) {
    for (const auto &option : {"--module-timeout", "--max-concurrency"}) {
        TR_ASSERT(t, IsRejected({option, "abc", "lib.so"}));
        TR_ASSERT(t, IsRejected({option, "10abc", "lib.so"}));
        TR_ASSERT(t, IsRejected({option, "", "lib.so"}));
        TR_ASSERT(t, IsRejected({option, "-1", "lib.so"}));
        TR_ASSERT(t, IsRejected({option, "70000", "lib.so"}));
        TR_ASSERT(t, IsRejected({option, "99999999999999999999", "lib.so"}));
    }

    Config parsed = Config::Instance();
    TR_ASSERT(t, Parse({"--module-timeout", "0", "--max-concurrency", "65535", "lib.so"}, parsed) == Config::FromArgRes::kSuccess);
    TR_ASSERT(t, parsed.moduleExecTimeoutSec == 0);
    TR_ASSERT(t, parsed.moduleExecConcurrency == 65535);
    return kTR_Pass;
}

// Flags can be combined with one option taking a value if that is the last one
DLL_EXPORT int test_config_bundledvalue(ITesting *t) {
    Config parsed = Config::Instance();
    TR_ASSERT(t, Parse({"-vSm", "many", "-rt", "-,!x", "lib.so"}, parsed) == Config::FromArgRes::kSuccess);
    TR_ASSERT(t, parsed.verbose == 1);
    TR_ASSERT(t, parsed.printPassSummary);
    TR_ASSERT(t, parsed.discardTestReturnCode);
    TR_ASSERT(t, parsed.executeTests);
    TR_ASSERT(t, parsed.modules == std::vector<std::string>({"many"}));
    TR_ASSERT(t, parsed.testcases == std::vector<std::string>({"-", "!x"}));
    TR_ASSERT(t, parsed.inputs == std::vector<std::string>({"lib.so"}));

    TR_ASSERT(t, IsRejected({"-mv", "many", "lib.so"}));
    TR_ASSERT(t, IsRejected({"-mt", "many", "case", "lib.so"}));
    return kTR_Pass;
}

DLL_EXPORT int test_config_inputsanywhere(ITesting *t) {
    Config parsed = Config::Instance();
    TR_ASSERT(t, Parse({"one.so", "-v", "two.so", "-m", "mod", "three.so", "-S"}, parsed) == Config::FromArgRes::kSuccess);
    TR_ASSERT(t, parsed.inputs == std::vector<std::string>({"one.so", "two.so", "three.so"}));
    TR_ASSERT(t, parsed.modules == std::vector<std::string>({"mod"}));

    // Everything after '--' is an input
    TR_ASSERT(t, Parse({"-v", "--", "-odd.so"}, parsed) == Config::FromArgRes::kSuccess);
    TR_ASSERT(t, parsed.inputs == std::vector<std::string>({"-odd.so"}));

    // Without any the default is kept
    const auto defaultInputs = Config::Instance().inputs;
    TR_ASSERT(t, Parse({"-v"}, parsed) == Config::FromArgRes::kSuccess);
    TR_ASSERT(t, parsed.inputs == defaultInputs);
    return kTR_Pass;
}

static bool IsRejected(const std::vector<const char *> &arguments) {
    Config parsed = Config::Instance();
    return Parse(arguments, parsed) == Config::FromArgRes::kError;
}

// Leaves the configuration of the running trun untouched
static Config::FromArgRes Parse(const std::vector<const char *> &arguments, Config &outConfig) {
    std::vector<const char *> argv = {"trun"};
    argv.insert(argv.end(), arguments.begin(), arguments.end());

    Config saved = Config::Instance();
    const auto res = Config::FromArguments(static_cast<int>(argv.size()), argv.data());
    outConfig = Config::Instance();
    Config::Instance() = saved;
    return res;
}

// How a test case can read the configuration of the runner executing it
DLL_EXPORT int test_config_queryinterface(ITesting *t) {
    ITestingConfig *runnerConfig = nullptr;
    t->QueryInterface(ITestingConfig_IFace_ID, (void **)&runnerConfig);
    TR_ASSERT(t, runnerConfig != nullptr);

    TRUN_ConfigItem continueOnAssert = {};
    runnerConfig->Get("continue_on_assert", &continueOnAssert);
    TR_ASSERT(t, continueOnAssert.isValid);
    TR_ASSERT(t, continueOnAssert.value_type == kTRCfgType_Bool);

    TRUN_ConfigItem unknown = {};
    runnerConfig->Get("no_such_item", &unknown);
    TR_ASSERT(t, !unknown.isValid);

    // Nowhere to put the result, must not crash
    t->QueryInterface(ITestingConfig_IFace_ID, nullptr);
    return kTR_Pass;
}
