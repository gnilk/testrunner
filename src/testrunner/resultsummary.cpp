/*-------------------------------------------------------------------------
 File    : resultsummary.cpp
 Author  : FKling
 Version : -
 Orginal : 2022-08-17
 Descr   : Result summary and report execution

 Part of testrunner
 BSD3 License!

 Modified: $Date: $ by $Author: $
 ---------------------------------------------------------------------------
 TO-DO: [ -:Not done, +:In progress, !:Completed]
 <pre>
 </pre>

 \History
 - 2022.08.17, FKling, Implementation
 ---------------------------------------------------------------------------*/
#include <map>
#include <functional>
#include <stdio.h>
#include <string_view>

#include "../shared/strutil.h"
#include "config.h"
#include "resultsummary.h"
#include "reporting/reportingbase.h"

// Include any reporting library we have
#include "reporting/reportconsole.h"

// This is defined for the console application but not for the embedded library (default)
#if defined(TRUN_HAVE_EXT_REPORTING)
#include "reporting/reportjson.h"
#include "reporting/reportjsonext.h"
#endif


// IPC is only used by SendResultToParentProc, which a subprocess (isSubProcess) invokes to
// ship its results to the forking parent. The embedded engine never runs as a subprocess, so
// this stays linked-but-inert there.
#ifdef WIN32
    #include "win32/IPCPipeWin.h"
#else
    #include "unix/IPCFifoUnix.h"
#endif
#include "ipc/IPCBase.h"
#include "IPCMessages.h"
#include "ipc/IPCCore.h"
#include "ipc/IPCBufferedWriter.h"
#include "ipc/IPCEncoder.h"

using namespace trun;

using ReportFactory = std::function<ResultsReportPinterBase *()>;

// Add new reporting modules here
// NOTE: Must be lowercase for library name - we are converting everything to lower case before lookup
// DO NOT USE THE SPECIAL NAME 'list'
static std::map<std::string_view, ReportFactory > reportFactories = {
        {"console",[] () { return new ResultsReportConsole(); } },
#if defined(TRUN_HAVE_EXT_REPORTING)
        {"json",[] () { return new ResultsReportJSON(); } },
        {"jsonext",[] () { return new ResultsReportJSONExtensive(); } },
#endif
};

void ResultSummary::PrintSummary() {

    if (Config::Instance().isSubProcess) {
        SendResultToParentProc();
        return;
    }


    // strutil mutates the incoming string - let's not do that in this instance...
    auto reportingModule = std::string(Config::Instance().reportingModule);
    trun::to_lower(reportingModule);

    if (reportFactories.find(reportingModule) == reportFactories.end()) {
        // not found, or special name..
        if (reportingModule != "list") {
            printf("ERR: No such reporting library '%s'\n", Config::Instance().reportingModule.c_str());
        }
        ListReportingModules();
        return;
    }

    // Create the reporting instance...
    auto reportInstance = reportFactories[reportingModule]();
    if (reportInstance == nullptr) {
        return;
    }

    reportInstance->Begin();
    reportInstance->PrintReport();
    reportInstance->End();

    // Modules the runner could not finish are not part of the structured report
    // (their tests produced no results); surface them as a separate section so
    // they don't silently vanish from the counts.
    if (!incompleteModules.empty()) {
        printf("Modules incomplete: %zu\n", incompleteModules.size());
        for (auto &[name, reason] : incompleteModules) {
            printf("  %s [%s]\n", name.c_str(), reason.c_str());
        }
    }
}

void ResultSummary::ListReportingModules() {
    printf("  Reporting modules:\n");
    for(auto rm : reportFactories) {
        printf("    %s\n", rm.first.data());
    }
}

void ResultSummary::AddResult(const TestFunc::Ref tfunc) {
    auto result = tfunc->Result();

    std::lock_guard<std::mutex> guard(lock);

    // De-duplicate by library and test symbol; the same symbol in another library is another test.
    // Under forked execution a module that is pulled in as a dependency runs (and is reported) by
    // several child processes, so the same test can arrive here more than once. It is counted once,
    // but the copies are different executions and may disagree - never let a pass hide a failure.
    const TestKey key = {tfunc->Library().get(), tfunc->SymbolName()};
    auto [it, isNew] = resultIndex.try_emplace(key, results.size());
    if (!isNew) {
        const size_t idx = it->second;
        if ((results[idx]->Result() == kTestResult_Pass) && (result->Result() != kTestResult_Pass)) {
            testFunctions[idx] = tfunc;
            results[idx] = result;
            testsFailed++;
        }
        return;
    }

    testFunctions.push_back(tfunc);
    results.push_back(result);

    testsExecuted++;
    if (result->Result() != kTestResult_Pass) {
        testsFailed++;
    }
}

void ResultSummary::AddIncompleteModule(const std::string &name, const std::string &reason) {
    std::lock_guard<std::mutex> guard(lock);
    incompleteModules.emplace_back(name, reason);
}

int ResultSummary::ExitCode() const {
    if (!incompleteModules.empty()) {
        return EXIT_CODE_UNRELIABLE;
    }
    if (testsFailed > 0) {
        return EXIT_CODE_TESTS_FAILED;
    }
    // Last, a failing global main is a failure and also the reason for not having executed anything
    if (!HasExecutedTests()) {
        return EXIT_CODE_UNRELIABLE;
    }
    return EXIT_CODE_OK;
}

bool ResultSummary::HasExecutedTests() const {
    for (const auto &func : testFunctions) {
        if (!func->IsGlobalMain() && !func->IsGlobalExit()) {
            return true;
        }
    }
    return false;
}

// Really dislike CPP for 'simple' stuff (add <value>, esi)
//
template<typename TTo, typename TFrom>
TTo *PtrAdvanceFromTo(void *base) {
    auto toVoid = static_cast<void *>(static_cast<uint8_t *>(base) + sizeof(TFrom));
    return static_cast<TTo *>(toVoid);
}

void ResultSummary::SendResultToParentProc() {
#ifdef WIN32
    gnilk::IPCPipeWin ipc;
#else
    gnilk::IPCFifoUnix ipc;
#endif

    // Now, try to connect to the other side...
    if (!ipc.ConnectTo(Config::Instance().ipcName)) {
        return;
    }


    IPCResultSummary summary;
    summary.testsExecuted = testsExecuted;
    summary.testsFailed = testsFailed;
    summary.durationSec = durationSec;
    // Create the test results objects
    for(auto res : results) {
        auto tr = std::make_unique<IPCTestResults>(res);
        tr->symbolName = res->SymbolName();
        // add to the ipc summary
        summary.testResults.push_back(std::move(tr));
    }

        gnilk::IPCBufferedWriter bufferedWriter(ipc);
        gnilk::IPCBinaryEncoder encoder(bufferedWriter);

        summary.Marshal(encoder);
        // Flush and send...
        bufferedWriter.Flush();
        ipc.Close();
}


ResultSummary &ResultSummary::Instance() {
    static ResultSummary glbInstance;
    return glbInstance;
}