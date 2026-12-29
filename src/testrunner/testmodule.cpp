/*-------------------------------------------------------------------------
 File    : testmodule.cpp
 Author  : FKling
 Version : -
 Orginal : 2021-11-03
 Descr   : Implementation of a test-module

 Part of testrunner
 BSD3 License!

 Modified: $Date: $ by $Author: $
 ---------------------------------------------------------------------------
 TO-DO: [ -:Not done, +:In progress, !:Completed]
 <pre>
 </pre>

 \History
 - 2021.11.03, FKling, Implementation
 ---------------------------------------------------------------------------*/
#include <string>
#include <memory>
#include <algorithm>
#include <set>

#include "platform.h"

#include "../shared/dynlib.h"
#include "config.h"
#include "logger.h"
#include "testresult.h"
#include "responseproxy.h"
#include "testinterface_internal.h"
#include "testmodule.h"
#include "../shared/strutil.h"
#include "resultsummary.h"

#include "std_backport.h"

using namespace trun;

TestModule::Ref TestModule::Create(const std::string &moduleName) {
    return std::make_shared<TestModule>(moduleName);
}

TestModule::TestModule(const std::string &moduleName) :
        name(moduleName) {
}

void TestModule::AddTestFunc(const TestFunc::Ref &tfunc) {
    testFuncs.push_back(tfunc);
    std::sort(testFuncs.begin(), testFuncs.end(), [](const TestFunc::Ref &a, const TestFunc::Ref &b) -> bool {
        return (a->CaseName() < b->CaseName());
    });
}

// Used when listing modules/testcases to determine if they should run or not
bool TestModule::ShouldExecute() const {
    if (State() != kState::Idle) {
        return false;
    }
    return caseMatch(name, Config::Instance().modules);
}

// Execute a module
TestResult::Ref TestModule::Execute(const IDynLibrary::Ref &dynlib) {
    // Should not happen - but you never know..
    if (State() != kState::Idle) {
        return nullptr;
    }
    // Important - change state first - this way we prohibit circular dependencies
    ChangeState(kState::Executing);

    // First execute dependencies...
    ExecuteDependencies(dynlib);
    // Then we execute the module it self
    auto result = DoExecute(dynlib);

    ChangeState(kState::Finished);
    return result;
}


static void AddInExecutionOrder(std::vector<TestFunc::Ref> &outOrder, std::set<const TestFunc *> &visited, const TestFunc::Ref &func);

// Internal - make state handling easier..
TestResult::Ref TestModule::DoExecute(const IDynLibrary::Ref &dynlib) {
    auto mainResult = ExecuteMain(dynlib);
    if ((mainResult != nullptr) && (mainResult->CheckIfContinue() != TestResult::kRunResultAction::kContinue)) {
        return mainResult;
    }

    // testFuncs holds only the module's test cases (main/exit are stored separately), already
    // sorted by case name. Select each with the shared filter matcher - the same caseMatch the
    // listing and module filtering use - so a case glob like -t 'foo*' runs EVERY match and a
    // negation like -t '!foo*,-' correctly excludes them all. (The old TestCaseMatch pushed all
    // matches then asserted matches==1 on a negation, aborting a debug build when >1 matched.)
    for (auto &func : testFuncs) {
        if (!func->IsIdle()) {
            continue;
        }
        if (!caseMatch(func->CaseName(), Config::Instance().testcases)) {
            continue;
        }
        // The dependencies come first; they are not subject to the filter but otherwise treated like
        // any other case. Resolved here (not up front) as a case can declare dependencies as well.
        std::vector<TestFunc::Ref> toExecute;
        std::set<const TestFunc *> visited;
        AddInExecutionOrder(toExecute, visited, func);

        for (auto &next : toExecute) {
            auto result = DoExecuteTestCase(dynlib, next);
            if (result == nullptr) {
                continue;
            }
            ResultSummary::Instance().AddResult(next);
            if (result->CheckIfContinue() != TestResult::kRunResultAction::kContinue) {
                // main ran OK, so a case that says "stop" still needs the module exit to clean up.
                ExecuteExit(dynlib);
                return result;
            }
        }
    }

    auto exitResult = ExecuteExit(dynlib);
    return exitResult;
}

// Adds the function after everything it depends on, leaving out what has been executed already.
// 'visited' protects against circular dependencies.
static void AddInExecutionOrder(std::vector<TestFunc::Ref> &outOrder, std::set<const TestFunc *> &visited, const TestFunc::Ref &func) {
    if (!func->IsIdle() || !visited.insert(func.get()).second) {
        return;
    }
    for (auto &dependency : func->Dependencies()) {
        AddInExecutionOrder(outOrder, visited, dependency);
    }
    outOrder.push_back(func);
}

// Execute a single test case
TestResult::Ref TestModule::DoExecuteTestCase(const IDynLibrary::Ref &dynlib, const TestFunc::Ref &func) const {
    // note: keeping them separate because easier debugging...
    auto result = func->Execute(dynlib, cbPreHook, cbPostHook);
    return result;
}

// Execute module main function
TestResult::Ref TestModule::ExecuteMain(const IDynLibrary::Ref &dynlib) {
    if (mainFunc == nullptr) return nullptr;
    if (!Config::Instance().testModuleGlobals) return nullptr;

    auto testResult = mainFunc->Execute(dynlib, {}, {});
    if (testResult != nullptr) {
        ResultSummary::Instance().AddResult(mainFunc);
    }

    return testResult;
}

// Execute module exit function
TestResult::Ref TestModule::ExecuteExit(const IDynLibrary::Ref &dynlib) {
    if (exitFunc == nullptr) return nullptr;
    if (!Config::Instance().testModuleGlobals) return nullptr;

    auto testResult = exitFunc->Execute(dynlib, {}, {});

    if (testResult != nullptr) {
        ResultSummary::Instance().AddResult(exitFunc);
    }
    return testResult;
}

// Execute module dependencies
void TestModule::ExecuteDependencies(const IDynLibrary::Ref &dynlib) {
    for (auto &mod : dependencies) {
        // We are not idle - i.e. either we are executing or executed, protect against circular dependencies as well
        if (!mod->IsIdle()) {
            continue;
        }
        mod->Execute(dynlib);
    }
}

// Add a module dependency to the list
void TestModule::AddDependency(TestModule::Ref depModule) {
    dependencies.push_back(depModule);
}

// Parse and handle test case dependencies..
// Dependencies are a comma separated case-name list..  it; 'test_module_<case>'
void TestModule::AddDependencyForCase(const std::string &caseName, const std::string &dependencyList) const {
    std::vector<std::string> deplist;

    trun::split(deplist, dependencyList.c_str(), ',');

    auto tc = TestCaseFromName(caseName);
    if (tc == nullptr) {
        return;
    }
    for(auto &dep : deplist) {
        auto tc_dep = TestCaseFromName(dep);
        if (tc_dep == nullptr) {
            continue;
        }
        tc->AddDependency(tc_dep);
    }
}

TestFunc::Ref TestModule::TestCaseFromName(const std::string &caseName) const {
    for (auto func: testFuncs) {
        if (func->CaseName() == caseName) {
            return func;
        }
    }
    return nullptr;
}


