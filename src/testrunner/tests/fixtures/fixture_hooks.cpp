//
// Fixture for test_forkresults_nix.cpp - NOT part of trun_utests.
// Failures which stop the module or everything, mostly around the pre/post hooks. Unless noted 2 are executed (module main
// and case 'a') and 1 fails; case 'b' must never be executed.
// Modules are executed in name order, 'zlast' comes after all the others.
//
#include "testinterface.h"

extern "C" {
DLL_EXPORT int test_hookprefatal(ITesting *t);
DLL_EXPORT int test_hookprefatal_a(ITesting *t);
DLL_EXPORT int test_hookprefatal_b(ITesting *t);
DLL_EXPORT int test_hookpreabort(ITesting *t);
DLL_EXPORT int test_hookpreabort_a(ITesting *t);
DLL_EXPORT int test_hookpreabort_b(ITesting *t);
DLL_EXPORT int test_hookpostfatal(ITesting *t);
DLL_EXPORT int test_hookpostfatal_a(ITesting *t);
DLL_EXPORT int test_hookpostfatal_b(ITesting *t);
DLL_EXPORT int test_hookpostabort(ITesting *t);
DLL_EXPORT int test_hookpostabort_a(ITesting *t);
DLL_EXPORT int test_hookpostabort_b(ITesting *t);
// The case stops the module, the post hook just fails
DLL_EXPORT int test_hookmilder(ITesting *t);
DLL_EXPORT int test_hookmilder_a(ITesting *t);
DLL_EXPORT int test_hookmilder_b(ITesting *t);
// No hooks, the case itself catches everything
DLL_EXPORT int test_swallowed(ITesting *t);
DLL_EXPORT int test_swallowed_a(ITesting *t);
DLL_EXPORT int test_swallowed_b(ITesting *t);
// No hooks, the return code stops everything but the module exit is still executed: 3 executed
DLL_EXPORT int test_abortall(ITesting *t);
DLL_EXPORT int test_abortall_a(ITesting *t);
DLL_EXPORT int test_abortall_b(ITesting *t);
DLL_EXPORT int test_abortall_exit(ITesting *t);
// 2 executed, both pass
DLL_EXPORT int test_zlast(ITesting *t);
DLL_EXPORT int test_zlast_a(ITesting *t);
}

static int HookFatal(ITesting *t) {
    t->Fatal(__LINE__, __FILE__, "MESSAGE: fatal");
    return kTR_Pass;
}

static int HookAbort(ITesting *t) {
    t->Abort(__LINE__, __FILE__, "MESSAGE: abort");
    return kTR_Pass;
}

static int HookFail(ITesting *) {
    return kTR_Fail;
}

DLL_EXPORT int test_hookprefatal(ITesting *t) {
    t->SetPreCaseCallback(HookFatal);
    return kTR_Pass;
}
DLL_EXPORT int test_hookprefatal_a(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_hookprefatal_b(ITesting *) { return kTR_Pass; }

DLL_EXPORT int test_hookpreabort(ITesting *t) {
    t->SetPreCaseCallback(HookAbort);
    return kTR_Pass;
}
DLL_EXPORT int test_hookpreabort_a(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_hookpreabort_b(ITesting *) { return kTR_Pass; }

DLL_EXPORT int test_hookpostfatal(ITesting *t) {
    t->SetPostCaseCallback(HookFatal);
    return kTR_Pass;
}
DLL_EXPORT int test_hookpostfatal_a(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_hookpostfatal_b(ITesting *) { return kTR_Pass; }

DLL_EXPORT int test_hookpostabort(ITesting *t) {
    t->SetPostCaseCallback(HookAbort);
    return kTR_Pass;
}
DLL_EXPORT int test_hookpostabort_a(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_hookpostabort_b(ITesting *) { return kTR_Pass; }

DLL_EXPORT int test_hookmilder(ITesting *t) {
    t->SetPostCaseCallback(HookFail);
    return kTR_Pass;
}
DLL_EXPORT int test_hookmilder_a(ITesting *) { return kTR_FailModule; }
DLL_EXPORT int test_hookmilder_b(ITesting *) { return kTR_Pass; }

DLL_EXPORT int test_swallowed(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_swallowed_a(ITesting *t) {
    try {
        t->Fatal(__LINE__, __FILE__, "MESSAGE: fatal");
    } catch (...) {
    }
    return kTR_Pass;
}
DLL_EXPORT int test_swallowed_b(ITesting *) { return kTR_Pass; }

DLL_EXPORT int test_abortall(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_abortall_a(ITesting *) { return kTR_FailAll; }
DLL_EXPORT int test_abortall_b(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_abortall_exit(ITesting *) { return kTR_Pass; }

DLL_EXPORT int test_zlast(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_zlast_a(ITesting *) { return kTR_Pass; }
