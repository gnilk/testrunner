//
// Fixture for test_forkresults_nix.cpp - NOT part of trun_utests.
// The tests which fail on purpose, one for each way to fail. What is expected from each of them is
// in 'test_forkresults_failures'. See also fixture_rust.cpp, which is in the same library.
//
#include "testinterface.h"
#include <stdio.h>

extern "C" {
DLL_EXPORT int test_assert(ITesting *t);
DLL_EXPORT int test_assert_single(ITesting *t);
DLL_EXPORT int test_assert_multiple(ITesting *t);

DLL_EXPORT int test_badreturn(ITesting *t);
DLL_EXPORT int test_badreturn_negative(ITesting *t);

DLL_EXPORT int test_prefail(ITesting *t);
DLL_EXPORT int test_prefail_dummy(ITesting *t);
DLL_EXPORT int test_prefail_exit(ITesting *t);

DLL_EXPORT int test_postfail(ITesting *t);
DLL_EXPORT int test_postfail_dummy(ITesting *t);
DLL_EXPORT int test_postfail_exit(ITesting *t);

DLL_EXPORT int test_abortmod(ITesting *t);
DLL_EXPORT int test_abortmod_dummy(ITesting *t);
DLL_EXPORT int test_abortmod_never(ITesting *t);
DLL_EXPORT int test_abortmod_exit(ITesting *t);
}

DLL_EXPORT int test_assert(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_assert_single(ITesting *t) {
    TR_ASSERT(t, true==false);
    printf("SHOULD NOT BE SEEN: after an assert\n");
    return kTR_Pass;
}
// Both are reported with '--continue-on-assert', otherwise just the first
DLL_EXPORT int test_assert_multiple(ITesting *t) {
    TR_ASSERT(t, 1==2);
    TR_ASSERT(t, 3==4);
    return kTR_Pass;
}

DLL_EXPORT int test_badreturn(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_badreturn_negative(ITesting *) { return -1; }

//
// Test failing during pre-hook
//
static int prefail_pre(ITesting *t) {
    TR_ASSERT(t, false);
    return kTR_Pass;
}
static int pass_hook(ITesting *) {
    return kTR_Pass;
}
DLL_EXPORT int test_prefail(ITesting *t) {
    t->SetPreCaseCallback(prefail_pre);
    t->SetPostCaseCallback(pass_hook);
    return kTR_Pass;
}
DLL_EXPORT int test_prefail_dummy(ITesting *) {
    printf("SHOULD NOT BE SEEN: the pre-hook failed\n");
    return kTR_Pass;
}
DLL_EXPORT int test_prefail_exit(ITesting *) { return kTR_Pass; }

//
// Test failing during post-hook
//
static int postfail_post(ITesting *t) {
    TR_ASSERT(t, false);
    return kTR_Pass;
}
DLL_EXPORT int test_postfail(ITesting *t) {
    t->SetPreCaseCallback(pass_hook);
    t->SetPostCaseCallback(postfail_post);
    return kTR_Pass;
}
DLL_EXPORT int test_postfail_dummy(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_postfail_exit(ITesting *) { return kTR_Pass; }

//
// The rest of the module is skipped but not the module exit
//
DLL_EXPORT int test_abortmod(ITesting *) { return kTR_Pass; }
DLL_EXPORT int test_abortmod_dummy(ITesting *) { return kTR_FailModule; }
DLL_EXPORT int test_abortmod_never(ITesting *) {
    printf("SHOULD NOT BE SEEN: the module is aborted\n");
    return kTR_Pass;
}
DLL_EXPORT int test_abortmod_exit(ITesting *) { return kTR_Pass; }
