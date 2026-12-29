/*-------------------------------------------------------------------------
 File    : config.cpp
 Author  : FKling
 Version : -
 Orginal : 2018-10-18
 Descr   : Holds the configuration for this application (singleton)

 Part of testrunner
 BSD3 License!
 
 Modified: $Date: $ by $Author: $
 ---------------------------------------------------------------------------
 TO-DO: [ -:Not done, +:In progress, !:Completed]
 <pre>
 </pre>

 \History
 - 2018.12.21, FKling, Support for test case specification and skipping test_main
 - 2018.10.18, FKling, Implementation
 ---------------------------------------------------------------------------*/
#include <limits>
#include <string>
#include <stdint.h>
#include <inttypes.h>
#include <functional>
#include <optional>

#include <fmt/format.h>

#include "config.h"
#include "logger.h"
#include "resultsummary.h"

#include "ArgParser.h"

using namespace trun;

Config &Config::Instance() {
    static Config glbConfig;
    return glbConfig;
}

Config::Config() {
    // set default
    inputs.push_back(".");    // Search current directory
    modules.push_back("-");
    testcases.push_back("-");
#ifdef TRUN_VERSION
    version = TRUN_VERSION;
#else
    version = "<unknown>";
#endif
    description = "C/C++ Unit Test Runner";
    // Test cases always run in their own thread. Module-level parallelism is fork-based
    // (one subprocess per module); the CLI default is parallel. The embedded engine
    // (trunlib) overrides this to kSequential in trun::Initialize.
    testExecutionType = TestExecutiontype::kThreaded;
    moduleExecuteType = ModuleExecutionType::kParallel;

    dumpConfig = false;

    //
    // Setup logger
    //
    auto logLevel = gnilk::LogLevel::kDebug;
	gnilk::Logger::Initialize();
	//if (logLevel != gnilk::LogLevel::kNone) {
        // Note: Console already added
        //auto consoleSink = gnilk::LogConsoleSink::Create();
        //gnilk::Logger::AddSink(consoleSink, "Console");
		//gnilk::Logger::AddSink(gnilk::Logger::CreateSink("LogConsoleSink"), "console", 0, NULL);
	//}
	gnilk::Logger::SetAllSinkDebugLevel(logLevel);
    pLogger = gnilk::Logger::GetLogger("main");
}

static void ParseModuleFilters(const char *filterstring) {
    std::vector<std::string> modules;
    trun::split(modules, filterstring, ',');

    // split() drops empty fields, so an all-separator/whitespace filter ('-m ,,,' or
    // '-m "  "') yields an empty list. Overwriting the '-' match-all default with that
    // filtered out every module and ran nothing, silently. Keep the current filter and
    // tell the user instead.
    if (modules.empty()) {
        fprintf(stderr, "Warning: module filter '%s' has no usable entries - ignored (keeping current filter)\n", filterstring);
        return;
    }

    Config::Instance().modules = modules;
}
static void ParseTestCaseFilters(const char *filterstring) {
    std::vector<std::string> testcases;
    trun::split(testcases, filterstring, ',');
    if (testcases.empty()) {
        fprintf(stderr, "Warning: test-case filter '%s' has no usable entries - ignored (keeping current filter)\n", filterstring);
        return;
    }
    Config::Instance().testcases = testcases;
}

/*
static void ConfigureLogger() {
    // Setup up logger according to verbose flags
    gnilk::Logger::SetAllSinkDebugLevel(gnilk::LogLevel::kError);
    if (Config::Instance().verbose > 0) {
        gnilk::Logger::SetAllSinkDebugLevel(gnilk::LogLevel::kInfo);
        if (Config::Instance().verbose > 1) {
            gnilk::Logger::SetAllSinkDebugLevel(gnilk::LogLevel::kDebug);
        }
    }
}
*/

static bool ParseNumber(ArgParser &argParser, uint16_t &outValue, const std::string &option);

// Argument parsing using ArgParser. The embedded front-end doesn't call this (it sets
// Config directly via RunTests()), but it compiles into every target all the same.
Config::FromArgRes Config::FromArguments(int argc, const char **argv) {
    ArgParser argParser(argc, argv);
    // Every option below must be listed here, anything else is rejected
    const auto error = argParser.SetOptions({
        .flagLetters = "hH?rdxDlScCgGsv",
        .valueLetters = "ROtm",
        .flagNames = {"--help", "--version", "--verbose", "--sequential", "--continue-on-assert", "--continue_on_assert",
                      "--allow-thread-exit", "--subprocess", "--coverage"},
        .valueNames = {"--module-timeout", "--max-concurrency", "--ipc-name"},
    });
    if (!error.empty()) {
        fmt::println(stderr, "Error: {}, use --help to list the options", error);
        return FromArgRes::kError;
    }
    Config::Instance().appName = argv[0];
    if (argParser.IsPresent("-hH?","--help")) {
        return FromArgRes::kHelp;
    }

    // Support both spellings; the underscore form was renamed to the dashed one in 3.0.2.
    bool deprecatedContinueOnAssert = argParser.IsPresent("","--continue_on_assert");
    if (deprecatedContinueOnAssert) {
        fmt::println(stderr, "Warning: --continue_on_assert is deprecated, use --continue-on-assert instead");
    }
    Config::Instance().continueOnAssert = argParser.IsPresent("","--continue-on-assert") || deprecatedContinueOnAssert;
    Config::Instance().discardTestReturnCode = argParser.IsPresent("-r");
    Config::Instance().dumpConfig = argParser.IsPresent("-d");
    Config::Instance().executeTests = !argParser.IsPresent("-x");
    Config::Instance().linuxUseDeepBinding = !argParser.IsPresent("-D");
    Config::Instance().listTests = argParser.IsPresent("-l");
    Config::Instance().printPassSummary = argParser.IsPresent("-S");
    Config::Instance().skipOnModuleFail = !argParser.IsPresent("-c");
    Config::Instance().stopOnAllFail = !argParser.IsPresent("-C");
    Config::Instance().testModuleGlobals = !argParser.IsPresent("-g");
    Config::Instance().testGlobalMain = !argParser.IsPresent("-G");

    if (argParser.IsPresent("-s")) {
        Config::Instance().testLogFilter = true;
        Config::Instance().suppressProgressMsg = true;
    }
    Config::Instance().verbose = argParser.CountPresence("-v","--verbose");

    Config::Instance().reportingModule = *argParser.TryParse(Config::Instance().reportingModule,"-R","");
    Config::Instance().reportFile = *argParser.TryParse(Config::Instance().reportFile,"-O","");

    if (argParser.IsPresent("", "--version")) {
        return Config::FromArgRes::kVersion;
    }


    if (argParser.IsPresent("-t")) {
        std::string testCases;
        testCases = *argParser.TryParse(testCases, "-t");
        if (!testCases.empty()) {
            ParseTestCaseFilters(testCases.c_str());
        }
    }
    if (argParser.IsPresent("-m")) {
        std::string testModules;
        testModules = *argParser.TryParse(testModules, "-m");
        if (!testModules.empty()) {
            ParseModuleFilters(testModules.c_str());
        }
    }

    // special stuff

    if (argParser.IsPresent("", "--sequential")) {
        Config::Instance().moduleExecuteType = trun::ModuleExecutionType::kSequential;
    }
    if (argParser.IsPresent("", "--allow-thread-exit")) {
        Config::Instance().testExecutionType = trun::TestExecutiontype::kThreadedWithExit;
    }
    Config::Instance().isModuleTimeoutGiven = argParser.IsPresent("", "--module-timeout");
    if (!ParseNumber(argParser, Config::Instance().moduleExecTimeoutSec, "--module-timeout") ||
        !ParseNumber(argParser, Config::Instance().moduleExecConcurrency, "--max-concurrency")) {
        return FromArgRes::kError;
    }
    Config::Instance().ipcName = *argParser.TryParse(Config::Instance().ipcName, "", "--ipc-name");

    // Hidden
    if (argParser.IsPresent("", "--subprocess")) {
        // HIDDEN (only used internally) - We are started by another trun process
        Config::Instance().isSubProcess = true;
    }
    Config::Instance().isCoverageRunning = argParser.IsPresent("", "--coverage");


    if (!argParser.Inputs().empty()) {
        Config::Instance().inputs = argParser.Inputs();
    }

    return Config::FromArgRes::kSuccess;
}

// Keeps the current value if the option isn't present, returns false (and tells why) if it isn't a valid number
static bool ParseNumber(ArgParser &argParser, uint16_t &outValue, const std::string &option) {
    const auto value = argParser.TryParse(outValue, "", option);
    if (!value.has_value()) {
        fmt::println(stderr, "Error: Invalid value for '{}', must be a number from 0 to {}", option, std::numeric_limits<uint16_t>::max());
        return false;
    }
    outValue = *value;
    return true;
}

// The reverse of FromArguments, for everything which affects how a test case is executed or what it
// can print. NOTE: a new flag which is read by the process executing the tests must be added here, or it is ignored in fork
// mode. What only concerns the parent (reporting, timeout, concurrency, ...) is left out.
std::vector<std::string> Config::ToSubProcessArguments() const {
    std::vector<std::string> arguments;

    std::string flags;
    if (!testGlobalMain) { flags += "G"; }
    if (!testModuleGlobals) { flags += "g"; }
    if (!linuxUseDeepBinding) { flags += "D"; }
    if (!skipOnModuleFail) { flags += "c"; }
    if (!stopOnAllFail) { flags += "C"; }
    if (discardTestReturnCode) { flags += "r"; }
    // One 'v' per level. Doesn't affect the execution, but the messages from the tests depend on it
    flags.append(static_cast<size_t>(verbose), 'v');
    if (!flags.empty()) {
        arguments.push_back("-" + flags);
    }

    if (continueOnAssert) {
        arguments.emplace_back("--continue-on-assert");
    }
    if (testExecutionType == TestExecutiontype::kThreadedWithExit) {
        arguments.emplace_back("--allow-thread-exit");
    }

    // Rejoin the case filter into the comma-separated form the parser expects. The default is just
    // {"-"} (all cases) - skip that to keep the command line clean.
    const bool isDefaultFilter = (testcases.size() == 1) && (testcases[0] == "-");
    if (!testcases.empty() && !isDefaultFilter) {
        std::string caseFilter;
        for (const auto &testcase : testcases) {
            if (!caseFilter.empty()) {
                caseFilter += ",";
            }
            caseFilter += testcase;
        }
        arguments.emplace_back("-t");
        arguments.push_back(caseFilter);
    }
    return arguments;
}


void Config::Dump() {
    printf("Current Configuration\n");
    printf("TestRunner v%s - %s\n", version.c_str(), description.c_str());
    printf("  Verbose....: %s (%d)\n",verbose?"yes":"no", verbose);
    printf("  List Tests.: %s\n", listTests?"yes":"no");
    printf("  Run Tests..: %s\n", executeTests?"yes":"no");
    printf("  Pass in summary: %s\n", printPassSummary?"yes":"no");
    printf("  TestMain...: %s\n", mainFuncName.c_str());
    printf("  Test Module Globals: %s\n", testModuleGlobals ? "yes" : "no");
    printf("  Test Main Global: %s\n", testGlobalMain?"yes":"no");
    printf("  TestCase Log Filter: %s\n", testLogFilter?"yes":"no");
    printf("  Response Message Size Limit: %" PRIu32 "\n", responseMsgByteLimit);
    printf("  Skip rest on library failure: %s\n", skipOnModuleFail?"yes":"no");
    printf("  Stop on full failure: %s\n", stopOnAllFail?"yes":"no");
    printf("  Silent mode: %s\n", suppressProgressMsg?"yes":"no");
    printf("  Discard test return code: %s\n", discardTestReturnCode?"yes":"no");
    printf("  Reporting module: %s\n", reportingModule.c_str());
    printf("  Reporting indent size: %d\n", reportIndent);
    printf("  Module execution policy: %s\n", ModuleExecutionTypeToStr(moduleExecuteType).c_str());
    printf("  Module exec timeout (sec): %d\n", moduleExecTimeoutSec);
    printf("  Module exec concurrency: %d (0 = auto)\n", moduleExecConcurrency);
    printf("  Testcase execution policy: %s\n", TestExecutionTypeToStr(testExecutionType).c_str());
    printf("  Continue on assert: %s\n", continueOnAssert?"yes":"no");
    printf("  Modules:\n");
    for(auto x:modules) {
        printf("    %s\n", x.c_str());
    }
    printf("  Test cases:\n");
    for(auto x:testcases) {
        printf("    %s\n", x.c_str());
    }
    printf("  Inputs:\n");
    for(auto x:inputs) {
        printf("    %s\n", x.c_str());

    }
    ResultSummary::Instance().ListReportingModules();
    printf("\n");

}
