#pragma once
#include "platform.h"

#include <map>
#include <vector>
#include <mutex>
#include <string>
#include <utility>
#include "testfunc.h"
#include "testresult.h"

namespace trun {
    class ResultSummary {
    public:
        // Exit codes for the process. Not the number of failed tests; just the lowest 8 bits reach the
        // caller, 256 failures would be a success.
        static constexpr int EXIT_CODE_OK = 0;
        static constexpr int EXIT_CODE_TESTS_FAILED = 1;
        static constexpr int EXIT_CODE_UNRELIABLE = 2;      // crash, time out, bad arguments, nothing executed..
    public:
        static ResultSummary &Instance();
        void PrintSummary();

        void AddResult(const TestFunc::Ref tfunc);
        // A module the runner could not finish (forked subprocess timed out or
        // crashed). Distinct from a failing test - the module's tests never
        // reported a result. Reason is a short tag like "timed out" / "crashed".
        void AddIncompleteModule(const std::string &name, const std::string &reason);
        void ListReportingModules();
        // The outcome of the run as one of the exit codes above
        int ExitCode() const;
        // True if anything but the global main/exit has been executed
        bool HasExecutedTests() const;

        const std::vector<TestResult::Ref> &Results() const {
            return results;
        }
        const std::vector<TestFunc::Ref> &TestFunctions() const {
            return testFunctions;
        }
    public:
        int testsExecuted = 0;
        int testsFailed = 0;
        double durationSec = 0.0;
        // (name, reason) of modules that never completed; drives the summary
        // "Modules incomplete" section and trun's non-zero exit code.
        std::vector<std::pair<std::string, std::string>> incompleteModules;
    protected:
        // Protected (not private) so a test can subclass for an isolated instance;
        // production still goes through Instance(). It was private only as the
        // singleton idiom - nothing else depends on it.
        ResultSummary() = default;

        void SendResultToParentProc();

    private:
        // Identifies a test: the library it comes from and its symbol name
        using TestKey = std::pair<const IDynLibrary *, std::string>;

        std::mutex lock;
        std::vector<TestResult::Ref> results;
        std::vector<TestFunc::Ref > testFunctions;
        std::map<TestKey, size_t> resultIndex;      // index in results/testFunctions, for de-dup
    };
}