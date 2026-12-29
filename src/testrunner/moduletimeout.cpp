//
// See header
//
#include "moduletimeout.h"

using namespace trun;

uint16_t ModuleTimeout::limitSec = 0;
ModuleTimeout::Handler ModuleTimeout::onTimeout = {};
bool ModuleTimeout::isInScope = false;
std::string ModuleTimeout::currentModule = {};
std::chrono::steady_clock::time_point ModuleTimeout::deadline = {};

void ModuleTimeout::Enable(uint16_t timeoutSec, const Handler &handler) {
    limitSec = timeoutSec;
    onTimeout = handler;
}

void ModuleTimeout::WaitFor(const std::future<void> &finished, const std::string &symbolName) {
    if ((limitSec == 0) || !onTimeout || !isInScope) {
        return;
    }
    if (finished.wait_until(deadline) == std::future_status::timeout) {
        onTimeout(currentModule, symbolName);
    }
}

ModuleTimeout::Scope::Scope(const std::string &moduleName) {
    currentModule = moduleName;
    deadline = std::chrono::steady_clock::now() + std::chrono::seconds(limitSec);
    isInScope = true;
}

ModuleTimeout::Scope::~Scope() {
    isInScope = false;
}
