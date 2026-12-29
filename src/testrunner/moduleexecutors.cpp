/*-------------------------------------------------------------------------
 File    : moduleexecutors.cpp
 Author  : FKling
 Version : -
 Orginal : 2024-05-02
 Descr   : Implementation of different execution 'strategies' for modules

 Part of testrunner
 BSD3 License!

 Modified: $Date: $ by $Author: $
 ---------------------------------------------------------------------------
 TO-DO: [ -:Not done, +:In progress, !:Completed]
 <pre>
   ! TextExecutor using 'fork' that spawns the test-runner (hope to solve problem with parallel modules execution causing crashes)
 </pre>

 \History
 - 2024.05.02, FKling, Implementation
 ---------------------------------------------------------------------------*/
#include "../shared/interrupt.h"
#include "testrunner.h"
#include "../shared/strutil.h"
#include "moduleexecutors.h"
#include "resultsummary.h"
#include "testfunc.h"
#include <vector>
#include <algorithm>
#include <chrono>
#include "std_backport.h"

#include "subprocess.h"
#include "IPCMessages.h"
#include "ipc/IPCDecoder.h"
#include "ipc/IPCFrameBuffer.h"
#ifdef WIN32
    #include "win32/IPCPipeWin.h"
#else
    #include "unix/IPCFifoUnix.h"
#endif

// hardware_concurrency() needs <thread>.
#include <thread>

using namespace trun;

TestModuleExecutorBase &TestModuleExecutorFactory::Create() {
    // Lazily constructed on first use, per policy: a sequential-only run (the embedded engine,
    // or --sequential) never constructs the fork executor and so never touches its subprocess/IPC
    // machinery. The fork executor is inert but linked on trunlib; keeping its construction
    // behind the kParallel case makes that inertness real, not just unreachable.
    static TestModuleExecutorSequential sequentialExecutor;

    switch(Config::Instance().moduleExecuteType) {
        case ModuleExecutionType::kSequential :
            return sequentialExecutor;
        case ModuleExecutionType::kParallel : {
            static TestModuleExecutorFork forkExecutor;
            return forkExecutor;
        }
        default:
            printf("Unknown or unsupported execution protocol, using default\n");
    }
    return sequentialExecutor;
}


bool TestModuleExecutorSequential::Execute(const IDynLibrary::Ref &library, const std::map<std::string, TestModule::Ref> &testModules) {
    bool bRes = true;
    pLogger = gnilk::Logger::GetLogger("TestModExeSeq");

    // Deterministic, name-sorted order - matches the fork executor and the listing. std::map is
    // already name-sorted; keep an explicit vector so the intent is clear.
    std::vector<TestModule::Ref> testModulesList;
    for(auto &[k,v] : testModules) {
        testModulesList.push_back(v);
    }
    std::sort(testModulesList.begin(), testModulesList.end(), [](const TestModule::Ref &a, const TestModule::Ref &b) {
        return (a->name < b->name);
    });

    for (auto &testModule : testModulesList) {
        // Shared filter matcher (ShouldExecute -> caseMatch): the same decision the listing and the
        // fork executor use, so -l and the run agree and a glob like -m 'ipc*' runs EVERY match
        // (the old per-arg ModuleMatch stopped at the first). A module filtered out here can still
        // run if pulled in as a dependency - ExecuteDependencies does not consult the filter.
        if (!testModule->ShouldExecute()) {
            continue;
        }
        // Already executed (e.g. as a dependency of an earlier module).
        if (!testModule->IsIdle()) {
            continue;
        }

        pLogger->Info("Executing tests for library: %s", testModule->name.c_str());
        TestRunner::SetCurrentTestModule(testModule);
        auto result = testModule->Execute(library);
        TestRunner::SetCurrentTestModule(nullptr);

        // A module signalling "stop the whole run" (Abort / kTR_FailAll) stops launching any
        // further module - same as the fork executor now does.
        if ((result != nullptr) && (result->CheckIfContinue() == TestResult::kRunResultAction::kAbortAll)) {
            break;
        }
    }

    return bRes;
}


// FIXME: Probably implement as a proper class - we need more features on this object than just holding some data
// To-Do
// + Fix IPC between forked TRUN and other
//   !Transmission solution (i.e. pipe/fifo/shm/other?)
//      ! FIFO; has name
//   - Serialization, do we need it? => YES
//   ! one pipe per fork or multiplex (how to pass the FD?) => one per fork, passed by name
// ! Make Forking the main module-parallel technique
// ! in Config, remove the various booleans and create enums for module/test execution selection


// The only OS seam in this file: everything below routes through the portable
// IPCBase interface, so the concrete transport (FIFO vs named pipe) is chosen here.
#ifdef WIN32
using ModuleIPCTransport = gnilk::IPCPipeWin;
#else
using ModuleIPCTransport = gnilk::IPCFifoUnix;
#endif

namespace {
    // A live module subprocess and the channel it reports its results on. The channel is private
    // to the subprocess: concurrent writers on a shared one get their messages mixed up.
    struct RunningModule {
        std::unique_ptr<SubProcess> proc;
        gnilk::IPCBase::Ref channel;
        gnilk::IPCFrameBuffer received;
        bool hasReported = false;   // the result summary has arrived
        // Make the kill/log/record happen exactly once and mark the output as dropped.
        bool timedOut = false;
        bool aborted = false;
    };
}

static void WaitForResults(const std::vector<RunningModule> &inflight);
static bool ReceiveResults(RunningModule &running, const IDynLibrary::Ref &library);
static void FinishModule(RunningModule &running);
static void KillAll(std::vector<RunningModule> &inflight, const std::string &reason);

bool TestModuleExecutorFork::Execute(const IDynLibrary::Ref &library, const std::map<std::string, TestModule::Ref> &testModules) {
    pLogger = gnilk::Logger::GetLogger("TestModExeFork");
    pLogger->Debug("Forking module tests");

    // Set when a child result asks to stop the whole run (Abort / kTR_FailAll),
    // mirroring the sequential module executor which breaks its loop on kAbortAll.
    bool abortAll = false;

    // Deterministic list of modules to run (std::map iterates name-sorted).
    std::vector<TestModule::Ref> pending;
    for (auto &[name, module] : testModules) {
        if (!module->ShouldExecute()) {
            // Skip, this is not part of the configured filter..
            continue;
        }
        if (!module->IsIdle()) {
            // Already executed (e.g. pulled in as a dependency)
            continue;
        }
        pending.push_back(module);
    }

    // Bound how many module subprocesses run at once. Each child re-runs the
    // (heavy) global test_main; forking one per module all at once oversubscribes
    // the machine and makes every process cross the timeout deadline together.
    unsigned int maxConcurrency = Config::Instance().moduleExecConcurrency;
    if (maxConcurrency == 0) {
        maxConcurrency = std::max(1u, std::thread::hardware_concurrency());
    }
    const long timeoutSec = Config::Instance().moduleExecTimeoutSec;

    // Only live processes; reaped ones are erased.
    std::vector<RunningModule> inflight;
    size_t nextIdx = 0;
    size_t started = 0;

    pLogger->Debug("Running %zu modules, max %u concurrent", pending.size(), maxConcurrency);

    // The modules don't receive Ctrl-C from the terminal (see: SubProcess::Start), we have to stop them
    InterruptGuard interruptGuard;
    bool isInterruptHandled = false;

    while ((!abortAll && (nextIdx < pending.size())) || !inflight.empty()) {
        if (interruptGuard.IsInterrupted() && !isInterruptHandled) {
            isInterruptHandled = true;
            abortAll = true;
            fprintf(stderr, "Interrupted, stopping %zu running module(s)\n", inflight.size());
            KillAll(inflight, "interrupted");
        }
        // Top up the window with the next pending modules. Once a child has asked to
        // stop the whole run, launch nothing further - the remaining pending modules
        // simply do not run, exactly as sequential stops iterating on kAbortAll.
        while (!abortAll && (inflight.size() < maxConcurrency) && (nextIdx < pending.size())) {
            auto &module = pending[nextIdx++];
            started++;
            printf("Starting module tests '%s' (%zu / %zu)\n", module->name.c_str(), started, pending.size());

            RunningModule running;
            running.channel = std::make_shared<ModuleIPCTransport>();
            if (!running.channel->Open()) {
                pLogger->Error("Unable to create IPC channel for '%s'", module->name.c_str());
                ResultSummary::Instance().AddIncompleteModule(module->name, "no IPC channel");
                continue;
            }
            running.proc = std::make_unique<SubProcess>();
            running.proc->Start(library, module, running.channel->EndpointName());
            inflight.push_back(std::move(running));
        }

        // Keep reading while the children run: a child with more results than fit in the
        // pipe is blocked until we make room.
        WaitForResults(inflight);
        for (auto &running : inflight) {
            abortAll |= ReceiveResults(running, library);
        }

        // Poll the window: reap finished, time out runaways (once each).
        for (auto it = inflight.begin(); it != inflight.end(); ) {
            auto &p = it->proc;

            // Stop a runaway module once it exceeds the timeout (0 == infinity).
            // Log/kill/record exactly once; the killed process reaches kFinished
            // on a later spin when its worker observes the SIGKILL.
            if (!it->timedOut && !it->aborted && (timeoutSec > 0) && (p->Duration() > timeoutSec)) {
                pLogger->Error("Process for '%s' timed out after %lds, killing", p->Name().c_str(), timeoutSec);
                p->Kill();
                it->timedOut = true;
                ResultSummary::Instance().AddIncompleteModule(p->Name(), "timed out");
            }

            // A sibling asked to stop the whole run: kill any still-running module once
            // (same kill/record path as the timeout). A child which has reported - like the
            // one asking for the abort - is done and on its way out, so it is left alone.
            if (abortAll && !it->timedOut && !it->aborted && !it->hasReported &&
                (p->State() != SubProcessState::kFinished)) {
                pLogger->Warning("Run aborted, killing in-flight module '%s'", p->Name().c_str());
                p->Kill();
                it->aborted = true;
                ResultSummary::Instance().AddIncompleteModule(p->Name(), "run aborted");
            }

            if (p->State() != SubProcessState::kFinished) {
                ++it;
                continue;
            }

            // Finished: join the worker (publishes its writes), pick up what it wrote since
            // the last read and handle once.
            p->Wait();
            abortAll |= ReceiveResults(*it, library);
            FinishModule(*it);
            it = inflight.erase(it);
        }
    }

    // Normally this terminates us
    interruptGuard.Forward();
    return true;
}

static void KillAll(std::vector<RunningModule> &inflight, const std::string &reason) {
    for (auto &running : inflight) {
        running.proc->Kill();
        if (!running.timedOut && !running.aborted && !running.hasReported) {
            ResultSummary::Instance().AddIncompleteModule(running.proc->Name(), reason);
        }
        running.aborted = true;
    }
}

// Returns as soon as any child has written something. The timeout is short since process exit and
// module timeouts are checked in between.
static void WaitForResults(const std::vector<RunningModule> &inflight) {
    static constexpr int POLL_INTERVAL_MS = 5;

    std::vector<gnilk::IPCBase::Ref> channels;
    for (const auto &running : inflight) {
        channels.push_back(running.channel);
    }
    ModuleIPCTransport::WaitForData(channels, POLL_INTERVAL_MS);
}

// Reads what the child has written so far, without waiting for more, and records the results once
// the summary is complete. Returns true if a result asks to stop the whole run.
static bool ReceiveResults(RunningModule &running, const IDynLibrary::Ref &library) {
    bool isAbortRequested = false;

    running.received.FillFrom(*running.channel);
    while (running.received.HasFrame()) {
        IPCResultSummary summary;
        gnilk::IPCBinaryDecoder decoder(running.received, summary);
        if (!decoder.Process()) {
            continue;
        }
        running.hasReported = true;
        for (auto &ipcTestResult : summary.testResults) {
            // We need to create a fake test-func here..
            auto tfuncWrapper = TestRunner::CreateTestFunc(ipcTestResult->symbolName);
            tfuncWrapper->SetLibrary(library);
            tfuncWrapper->SetResultFromSubProcess(ipcTestResult->testResult);
            ResultSummary::Instance().AddResult(tfuncWrapper);
            // The global exit comes last, there is nothing left to stop - and it must not take the
            // modules running in the other subprocesses down.
            if (!tfuncWrapper->IsGlobalExit() &&
                (ipcTestResult->testResult->CheckIfContinue() == TestResult::kRunResultAction::kAbortAll)) {
                isAbortRequested = true;
            }
        }
    }
    return isAbortRequested;
}

// Prints the output of a finished child and records it as incomplete if its results are missing
static void FinishModule(RunningModule &running) {
    auto pLogger = gnilk::Logger::GetLogger("TestModExeFork");
    auto &proc = running.proc;

    running.channel->Close();
    if (running.timedOut || running.aborted) {
        // Already logged + recorded; drop the partial output.
        return;
    }
    if (proc->GetExitStatus() != ProcessExitStatus::kNormal) {
        pLogger->Error("Process for '%s' crashed (abnormal exit)", proc->Name().c_str());
        ResultSummary::Instance().AddIncompleteModule(proc->Name(), "crashed");
        return;
    }
    for (auto &s : proc->Strings()) {
        printf("%s", s.c_str());
    }
    if (!running.hasReported) {
        pLogger->Error("Process for '%s' exited without reporting any results", proc->Name().c_str());
        ResultSummary::Instance().AddIncompleteModule(proc->Name(), "no results");
    }
}
