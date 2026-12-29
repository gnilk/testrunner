/*-------------------------------------------------------------------------
 File    : responseproxy.cpp
 Author  : FKling
 Version : -
 Orginal : 2018-10-18
 Descr   : implements C/C++ calling convention wrappers for test reponses

 Proxy between flat-c callback functions and test execution handling.
 One proxy per module. The test case may also use it from threads it has created.

 Part of testrunner
 BSD3 License!
 
 Modified: $Date: $ by $Author: $
 ---------------------------------------------------------------------------
 TO-DO: [ -:Not done, +:In progress, !:Completed]
 <pre>
 </pre>

 \History
 - 2018.10.18, FKling, Implementation
 ---------------------------------------------------------------------------*/
#ifdef WIN32
#include <Windows.h>
#else
#include <pthread.h>
#include <stdarg.h>
#endif

#include <string.h>
#include "testinterface_internal.h"
#include "responseproxy.h"
#include "logger.h"
#include "config.h"
#include "testrunner.h"


#include <stdlib.h> // malloc

#include <map>
#include <memory>
#include <string>

using namespace trun;

// Trampoline functions
static void int_trp_debug(int line, const char *file, const char *format, ...);
static void int_trp_info(int line, const char *file, const char *format, ...);
static void int_trp_warning(int line, const char *file, const char *format, ...);
static void int_trp_error(int line, const char *file, const char *format, ...);
static void int_trp_fatal(int line, const char *file, const char *format, ...);
static void int_trp_abort(int line, const char *file, const char *format, ...);
static void int_trp_assert_error(const char *exp, const char *file, int line);
static kTRContinueMode int_trp_assert_error_v2(int line, const char *file, const char *exp);
static void int_trp_hook_precase_v2(TRUN_PRE_POST_HOOK_DELEGATE_V2 cbPreCase);
static void int_trp_hook_postcase_v2(TRUN_PRE_POST_HOOK_DELEGATE_V2 cbPostCase);
static void int_trp_casedepend(const char *caseName, const char *dependencyList);
static void int_trp_moduledepend(const char *moduleName, const char *dependencyList);
static void int_trp_query_interface(uint32_t interface_id, void **ouPtr);

// V1
static void int_trp_hook_precase_v1(TRUN_PRE_POST_HOOK_DELEGATE_V1 cbPreCase);
static void int_trp_hook_postcase_v1(TRUN_PRE_POST_HOOK_DELEGATE_V1 cbPostCase);




// Config interface
static size_t int_tcfg_list(size_t maxItems, TRUN_ConfigItem *outArray);
static void int_tcfg_get(const char *key, TRUN_ConfigItem *outValue);

// Coverage
static void int_tcov_begincov(const char *symbol);

//
// Setup the test response proxy before a test is invoked
//
void TestResponseProxy::Begin(const std::string &use_symbolName, const std::string &use_moduleName) {
    std::lock_guard<std::mutex> guard(lock);
    symbolName = use_symbolName;
    moduleName = use_moduleName;
    errorCount = 0;
    assertCount = 0;
    testResult = kTestResult_Pass;
    exceptionThrown = false;
    forciblyTerminated = false;
    exceptionString = {};

    pLogger = gnilk::Logger::GetLogger("TestResponseProxy");

    // Reset the timer
    timer.Reset();
    assertError.Reset();
}

//
//
//
void TestResponseProxy::End() {
    std::lock_guard<std::mutex> guard(lock);
    tElapsed = timer.Sample();
    pLogger = nullptr;
}


// Consider moving this out of here

ITestingVersioned *TestResponseProxy::GetTRTestInterface(const Version &version) {
    // First distinguish from major - then if needed we can check minor..
    switch(version.Major()) {
        case 1 :
            return GetTRTestInterfaceV1();
        case 2 :
            return GetTRTestInterfaceV2();
        default:
            fprintf(stderr, "Critical error, unsupported version: %s\n", version.AsString().c_str());
            exit(1);
    }
    // Never reach...
}

// Move to other file
ITestingConfig *TestResponseProxy::GetTRConfigInterface() {
    static ITestingConfig trp_config_bridge = {
            .List = int_tcfg_list,
            .Get = int_tcfg_get,
    };
    return &trp_config_bridge;
}
ITestingCoverage *TestResponseProxy::GetTRCoverageInterface() {
    static ITestingCoverage trp_coverage_bridge = {
        .BeginCoverage =  int_tcov_begincov,
    };
    return &trp_coverage_bridge;
}

double TestResponseProxy::ElapsedTimeInSec() {
    return tElapsed;
}

int TestResponseProxy::Errors() {
    return errorCount;
}

int TestResponseProxy::Asserts() {
    return assertCount;
}

kTestResult TestResponseProxy::Result() {
    return testResult;
}

void TestResponseProxy::SetExceptionError(const std::string &exception) {
    std::lock_guard<std::mutex> guard(lock);
    exceptionThrown = true;
    exceptionString = exception;
}

void TestResponseProxy::SetForciblyTerminated(const char *reason) {
    std::lock_guard<std::mutex> guard(lock);
    // NOTE: deliberately does NOT set exceptionThrown - a forced abort-unwind is our own
    // control flow, not an escaped user exception. The severity is already in 'testResult'.
    forciblyTerminated = true;
    if (reason != nullptr) {
        exceptionString = reason;
    }
}

// ITesting mirror
void TestResponseProxy::Debug(int line, const char *file, std::string message) {
    std::lock_guard<std::mutex> guard(lock);
    if (pLogger != nullptr) {
        pLogger->Debug("%s:%d:%s", file, line, message.c_str());
    }
}
void TestResponseProxy::Info(int line, const char *file, std::string message) {
    std::lock_guard<std::mutex> guard(lock);
    if (pLogger != nullptr) {
        pLogger->Info("%s:%d:%s", file, line, message.c_str());
    }
}
void TestResponseProxy::Warning(int line, const char *file, std::string message) {
    std::lock_guard<std::mutex> guard(lock);
    if (pLogger != nullptr) {
        pLogger->Warning("%s:%d:%s", file, line, message.c_str());
    }
}

//
// Note: These function may abort the running thread if threads are enabled (default = yes) and we are using
// pthreads (--pthreads) or on Windows..
//
void TestResponseProxy::Error(int line, const char *file, std::string message) {
    // Record the detail into the assert list like Fatal/Abort/AssertError do, so an
    // Error-only failure carries a file/line/message for the reporters (and across the
    // fork boundary - IPCTestResults marshals the list when it is non-empty, gated on
    // TestResult::Asserts() == AssertError::NumErrors()). kAssert_Error is the same class
    // AssertError uses; both mean "test failed, proceed to next".
    if (!RecordFailure(kTestResult_TestFail, errorCount, AssertError::kAssert_Error, line, file, message)) {
        return;
    }
    // Error is the soft one: under V2 it flags and continues; it only force-terminates
    // in forced mode (V1 / --allow-thread-exit).
    TerminateThreadIfNeeded(false);
}

void TestResponseProxy::Fatal(int line, const char *file, std::string message) {
    if (!RecordFailure(kTestResult_ModuleFail, errorCount, AssertError::kAssert_Fatal, line, file, message)) {
        return;
    }
    // Fatal means "stop this module" - always terminate the current test.
    TerminateThreadIfNeeded(true);
}

void TestResponseProxy::Abort(int line, const char *file, std::string message) {
    if (!RecordFailure(kTestResult_AllFail, errorCount, AssertError::kAssert_Abort, line, file, message)) {
        return;
    }
    // Abort means "stop execution" - always terminate the current test.
    TerminateThreadIfNeeded(true);
}

kTRContinueMode TestResponseProxy::AssertError(const char *exp, const char *file, const int line) {
    if (!RecordFailure(kTestResult_TestFail, assertCount, AssertError::kAssert_Error, line, file, exp)) {
        return kTRContinueMode::kTRLeave;
    }
    if (Config::Instance().continueOnAssert) {
        return kTRContinueMode::kTRContinue;
    }
    // V2 asserts return cooperatively (the TR_ASSERT macro acts on kTRLeave); only V1 /
    // --allow-thread-exit force-terminate here.
    TerminateThreadIfNeeded(false);
    return kTRContinueMode::kTRLeave;
}

bool TestResponseProxy::RecordFailure(kTestResult severity, int &counter, trun::AssertError::kAssertClass assertClass, int line, const char *file, const std::string &message) {
    std::lock_guard<std::mutex> guard(lock);
    // From a thread which has outlived its test case, the result has already been reported
    if (pLogger == nullptr) {
        printf("*** IGNORED, the test case has already finished: %s:%d\t'%s'\n", file, line, message.c_str());
        return false;
    }

    switch (assertClass) {
        case trun::AssertError::kAssert_Fatal :
            printf("*** FATAL ERROR: %s:%d\t'%s'\n", file, line, message.c_str());
            break;
        case trun::AssertError::kAssert_Abort :
            printf("*** ABORT ERROR: %s:%d\t'%s'\n", file, line, message.c_str());
            break;
        default :
            printf("*** %s ERROR: %s:%d\t'%s'\n", (&counter == &assertCount) ? "ASSERT" : "GENERAL", file, line, message.c_str());
            break;
    }
    pLogger->Debug("%s:%d\t'%s'", file, line, message.c_str());

    counter++;
    if (testResult < severity) {
        testResult = severity;
    }
    assertError.Add(assertClass, line, file, message);

    // Fatal/Abort can't unwind this thread, so the test case goes on and returns normally. Flag it here,
    // otherwise the return code decides and 'stop the module' / 'stop execution' is lost.
    if (!IsTestCaseThread() && (severity > kTestResult_TestFail)) {
        forciblyTerminated = true;
    }
    return true;
}

// Terminates the running test thread when required.
//  - alwaysTerminate (Fatal/Abort): terminate whenever running threaded - these calls
//    semantically mean "stop the module" / "stop execution".
//  - otherwise (Error/Assert): terminate only in forced mode (kThreadedWithExit), i.e. V1
//    libraries or --allow-thread-exit. V2 Error stays flag-and-continue and V2 asserts
//    return cooperatively via the TR_ASSERT macro.
// Termination unwinds via a thrown TestAbortException (caught in
// TestFuncExecutorSequential::Execute); without exceptions it falls back to pthread_exit.
void TestResponseProxy::TerminateThreadIfNeeded(bool alwaysTerminate) {

    bool forcedMode = (Config::Instance().testExecutionType == TestExecutiontype::kThreadedWithExit);
    if (!alwaysTerminate && !forcedMode) {
        return;
    }
    // Nobody catches the exception in a thread created by the test case, it would take down the whole process.
    // The failure is recorded, the thread has to return by itself.
    if (!IsTestCaseThread()) {
        return;
    }
    #ifdef TRUN_HAVE_EXCEPTIONS
        throw TestAbortException{"aborted - better reason required"};
    #else
        #ifdef WIN32
            TerminateThread(GetCurrentThread(), 0);
        #else
            pthread_exit(NULL);
        #endif
    #endif

}

// The runner sets the current module for the threads it creates
bool TestResponseProxy::IsTestCaseThread() {
    return (TestRunner::GetCurrentTestModule() != nullptr);
}

void TestResponseProxy::SetPreCaseCallback(const CBPrePostHook &cbPreCase) {
    std::lock_guard<std::mutex> guard(lock);
    auto testModule = TestRunner::GetCallingTestModule();
    if (testModule != nullptr) {
        testModule->cbPreHook = cbPreCase;
    }
}

void TestResponseProxy::SetPostCaseCallback(const CBPrePostHook &cbPostCase) {
    std::lock_guard<std::mutex> guard(lock);
    auto testModule = TestRunner::GetCallingTestModule();
    if (testModule != nullptr) {
        testModule->cbPostHook = cbPostCase;
    }
}

void TestResponseProxy::CaseDepends(const char *caseName, const char *dependencyList) {
    std::lock_guard<std::mutex> guard(lock);
    auto testModule = TestRunner::GetCallingTestModule();
    if (testModule != nullptr) {
        testModule->AddDependencyForCase(caseName, dependencyList);
    }
}

// FIXME: Implement
void TestResponseProxy::ModuleDepends(const char *modName, const char *dependencyList) {
    std::lock_guard<std::mutex> guard(lock);
    auto ptrRunner = TestRunner::GetCallingRunner();

    if (ptrRunner == nullptr) {
        gnilk::Logger::GetLogger("TestResponseProxy")->Error("No test runner!");
        return;
    }
    ptrRunner->AddDependenciesForModule(modName, dependencyList);
}

void TestResponseProxy::QueryInterface(uint32_t interface_id, void **outPtr) {
    // Not the member, it is only valid while a test case executes
    auto queryLogger = gnilk::Logger::GetLogger("TestResponseProxy");
    if (outPtr == nullptr) {
        queryLogger->Error("QueryInterface, outPtr is null");
    }

    switch(interface_id) {
        case ITestingConfig_IFace_ID :
            queryLogger->Debug("QueryInterface, interface_id = %d, returning TRUN_IConfig", interface_id);
            *outPtr = (void *)GetTRConfigInterface();
            break;
        case ITestingCoverage_IFace_ID :
            queryLogger->Debug("QueryInterface, interface_id = %d, returning TRUN_ICoverage", interface_id);
            *outPtr = (void *)GetTRCoverageInterface();
            break;
        default :
            *outPtr = nullptr;
            queryLogger->Debug("QueryInterface, invalid interface id (%d)", interface_id);
            break;
    }

}

// the ITestingVx inherits from empty ITestingVersioned to allow type checking on various places (alt. would be 'void *)
// however, while ITestingVersioned is an empty structure I get complaints about anonymous fields not being initialized..

#ifndef _MSC_VER
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif

// static private helpers
ITestingV1 *TestResponseProxy::GetTRTestInterfaceV1() {
    static ITestingV1 trp_bridge_v1 = [] {
        ITestingV1 v{};

        v.Debug = int_trp_debug;
        v.Info = int_trp_info;
        v.Warning = int_trp_warning;
        v.Error = int_trp_error;
        v.Fatal = int_trp_fatal;
        v.Abort = int_trp_abort;
        v.AssertError = int_trp_assert_error;
        v.SetPreCaseCallback = int_trp_hook_precase_v1;
        v.SetPostCaseCallback = int_trp_hook_postcase_v1;
        v.CaseDepends = int_trp_casedepend;

        return v;
    }();

    return &trp_bridge_v1;
}
ITestingV2 *TestResponseProxy::GetTRTestInterfaceV2() {
    static ITestingV2 trp_bridge_v2 = [] {
        ITestingV2 v{};

        v.Debug = int_trp_debug;
        v.Info = int_trp_info;
        v.Warning = int_trp_warning;
        v.Error = int_trp_error;
        v.Fatal = int_trp_fatal;
        v.Abort = int_trp_abort;
        v.AssertError = int_trp_assert_error_v2;
        v.SetPreCaseCallback = int_trp_hook_precase_v2;
        v.SetPostCaseCallback = int_trp_hook_postcase_v2;
        v.CaseDepends = int_trp_casedepend;
        v.ModuleDepends = int_trp_moduledepend;
        v.QueryInterface = int_trp_query_interface;

        return v;
    }();

    return &trp_bridge_v2;

    // static ITestingV2 trp_bridge_v2 = {
    //         .Debug = int_trp_debug,
    //         .Info = int_trp_info,
    //         .Warning = int_trp_warning,
    //         .Error = int_trp_error,
    //         .Fatal = int_trp_fatal,
    //         .Abort = int_trp_abort,
    //         .AssertError = int_trp_assert_error_v2,
    //         .SetPreCaseCallback = int_trp_hook_precase_v2,
    //         .SetPostCaseCallback = int_trp_hook_postcase_v2,
    //         .CaseDepends = int_trp_casedepend,
    //         .ModuleDepends = int_trp_moduledepend,
    //         .QueryInterface = int_trp_query_interface,
    // };
    // return &trp_bridge_v2;
}
#ifndef _MSC_VER
#pragma GCC diagnostic pop
#endif

//
// Trampoline stuff below this point
//

//
// wrappers for pure C call's (no this) - only one call per thread allowed.
//

// Compose the varargs into `newstr`, a stack buffer (alloca, so it must live in the
// caller's frame - hence a macro). vsnprintf reports the length it WOULD need with a
// large positive return on truncation, never a negative one; the old grow-loop keyed on
// `res < 0`, so it never grew and silently truncated any message past the fixed 1024
// bytes. Measure the exact size once, cap it at the configured limit, then compose.
#define CREATE_REPORT_STRING() \
	va_list	values;													\
    va_start( values, format );   								\
    int needed = vsnprintf(NULL, 0, format, values);            \
    va_end(	values);											\
    uint32_t szbuf = (needed < 0) ? 1024u : ((uint32_t)needed + 1u); \
    if (!IsMsgSizeOk(szbuf)) {                                  \
        szbuf = Config::Instance().responseMsgByteLimit;       \
    }                                                           \
    char * newstr = (char *)alloca(szbuf);                      \
    va_start( values, format );   								\
    vsnprintf(newstr, szbuf, format, values);	                \
    va_end(	values);											\

// The proxy for the test case which the calling thread belongs to.
// Keeps the module alive during the call, the thread can outlive both its test case and the module.
static std::shared_ptr<TestResponseProxy> GetCallingProxy() {
    auto testModule = TestRunner::GetCallingTestModule();
    if (testModule != nullptr) {
        return {testModule, &testModule->GetTestResponseProxy()};
    }
    // Between test cases. This one is never executing, so it ignores (and tells about) anything reported.
    // Never destroyed on purpose, a detached thread can still be running when the process exits.
    static auto &idleProxy = *new std::shared_ptr<TestResponseProxy>(std::make_shared<TestResponseProxy>());
    return idleProxy;
}

static bool IsMsgSizeOk(uint32_t szbuf) {
    if (szbuf > Config::Instance().responseMsgByteLimit) {
        auto pLogger = gnilk::Logger::GetLogger("TestResponseProxy");
        pLogger->Error("Message buffer (%u bytes) exceeds limit (%u bytes), truncating..",
                       szbuf, Config::Instance().responseMsgByteLimit);
        return false;
    }
    return true;
}

static void int_trp_debug(int line, const char *file, const char *format, ...) {
    CREATE_REPORT_STRING()
    GetCallingProxy()->Debug(line, file, std::string(newstr));
}
static void int_trp_info(int line, const char *file, const char *format, ...) {
    CREATE_REPORT_STRING()
    GetCallingProxy()->Info(line, file, std::string(newstr));
}
static void int_trp_warning(int line, const char *file, const char *format, ...) {
    CREATE_REPORT_STRING()
    GetCallingProxy()->Warning(line, file, std::string(newstr));
}
static void int_trp_error(int line, const char *file, const char *format, ...) {
    CREATE_REPORT_STRING()
    GetCallingProxy()->Error(line, file, std::string(newstr));
}
static void int_trp_fatal(int line, const char *file, const char *format, ...) {
    CREATE_REPORT_STRING()
    GetCallingProxy()->Fatal(line, file, std::string(newstr));
}
static void int_trp_abort(int line, const char *file, const char *format, ...) {
    CREATE_REPORT_STRING()
    GetCallingProxy()->Abort(line, file, std::string(newstr));
}
static void int_trp_assert_error(const char *exp, const char *file, int line) {
    GetCallingProxy()->AssertError(exp, file, line);
}

static kTRContinueMode int_trp_assert_error_v2(int line, const char *file, const char *exp) {
    // Just swizzle the arguments back to the old interface..
    return GetCallingProxy()->AssertError(exp, file, line);
}


#undef CREATE_REPORT_STRING

static void int_trp_hook_precase_v2(TRUN_PRE_POST_HOOK_DELEGATE_V2 cbPreCase) {
    CBPrePostHook hook;
    hook.cbHookV2 = cbPreCase;
    GetCallingProxy()->SetPreCaseCallback(hook);
}
static void int_trp_hook_postcase_v2(TRUN_PRE_POST_HOOK_DELEGATE_V2 cbPostCase) {
    CBPrePostHook hook;
    hook.cbHookV2 = cbPostCase;
    GetCallingProxy()->SetPostCaseCallback(hook);
}

static void int_trp_casedepend(const char *caseName, const char *dependencyList) {
    GetCallingProxy()->CaseDepends(caseName, dependencyList);
}
static void int_trp_moduledepend(const char *moduleName, const char *dependencyList) {
    GetCallingProxy()->ModuleDepends(moduleName, dependencyList);
}
static void int_trp_query_interface(uint32_t interface_id, void **outPtr) {
    GetCallingProxy()->QueryInterface(interface_id, outPtr);
}

//
// V1 trampoline versions
//
static void int_trp_hook_precase_v1(TRUN_PRE_POST_HOOK_DELEGATE_V1 cbPreCase) {
    CBPrePostHook hook;
    hook.cbHookV1 = cbPreCase;
    GetCallingProxy()->SetPreCaseCallback(hook);
}
static void int_trp_hook_postcase_v1(TRUN_PRE_POST_HOOK_DELEGATE_V1 cbPostCase) {
    CBPrePostHook hook;
    hook.cbHookV1 = cbPostCase;
    GetCallingProxy()->SetPostCaseCallback(hook);
}



// Taken from another project...
#define TRUN_ARRAY_LENGTH(x) ((sizeof(x)/sizeof(0[x])) / ((size_t)(!(sizeof(x) % sizeof(0[x])))))

static TRUN_ConfigItem *get_config_items(size_t *nItems) {
    // This should wrap into the Config::instance instead...
    static TRUN_ConfigItem glb_Config[1] = {};
/*
    static TRUN_ConfigItem glb_Config[] = {
            {
                    .isValid = true,
                    .name = "item1",
                    .value_type = kTRCfgType_Num,
                    .value {
                            .num = 1,
                    }
            },
            {
                    .isValid = true,
                    .name = "item2",
                    .value_type = kTRCfgType_Bool,
                    .value {
                            .boolean = false,
                    }
            },
            {
                    .isValid = true,
                    .name = "discardTestReturnCode",
                    .value_type = kTRCfgType_Bool,
                    .value {
                            .boolean = Config::Instance().discardTestReturnCode,
                    }
            },
            {
                    .isValid = true,
                    .name = "item5",
                    .value_type = kTRCfgType_Num,
                    .value {
                            .num = 4711,
                    }
            },
    };
    */
    if (nItems != NULL) {
        *nItems = TRUN_ARRAY_LENGTH(glb_Config);
    }
    return glb_Config;
}

////
static size_t int_tcfg_list(size_t maxItems, TRUN_ConfigItem *outArray) {
    // Return number of items available

    size_t nGlbItems = 0;
    auto glb_config = get_config_items(&nGlbItems);

    if (outArray == nullptr) {
        return nGlbItems;
    }

    size_t nToCopy = (maxItems<nGlbItems)?maxItems:nGlbItems;
    for(size_t i=0;i<nToCopy;i++) {
        outArray[i] = glb_config[i];
    }
    return nToCopy;
}

static void int_tcfg_get(const char *key, TRUN_ConfigItem *outValue) {
    if (key == nullptr) {
        return;
    }
    if (outValue == nullptr) {
        return;
    }
    // test test
    if (key == std::string("continue_on_assert")) {
        outValue->isValid = true;
        strncpy(outValue->name, key, TR_CFG_ITEM_NAME_LEN-1);
        outValue->value_type = kTRCfgType_Bool;
        outValue->value.boolean = Config::Instance().continueOnAssert;
        return;
    }


    // TODO: Implement properly...
    if (key != std::string("enableThreadTestExecution")) {
        return;
    }
    outValue->isValid = true;
    strncpy(outValue->name,  "enableThreadTestExecution", TR_CFG_ITEM_NAME_LEN-1);
    outValue->value_type = kTRCfgType_Bool;
//    outValue->value.boolean = Config::Instance().enableThreadTestExecution;
    outValue->value.boolean = true;
}

// CITestingCoverage_IFace_ID
// BeginCoverage is retained as a no-op. The coverage interface (ITestingCoverage, reached
// via QueryInterface) stays part of the V2 contract, but the code-driven "instrument this
// symbol mid-run" RPC to tcov was an abandoned experiment and has been removed - it drove
// the last IPC dependency out of responseproxy. The supported coverage workflow is tcov's
// static --symbols breakpoints, which never used this path.
static void int_tcov_begincov([[maybe_unused]] const char *symbol) {
}