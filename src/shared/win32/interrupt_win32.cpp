//
// Windows, see interrupt.h
// Nothing to do here; Ctrl-C reaches every process attached to the console, also those started by the tests.
//
#include "../interrupt.h"

using namespace trun;

InterruptGuard::InterruptGuard() {
    isActive = true;
}

InterruptGuard::~InterruptGuard() {
    Restore();
}

bool InterruptGuard::IsInterrupted() const {
    return false;
}

void InterruptGuard::Forward() {
    Restore();
}

void InterruptGuard::Restore() {
    isActive = false;
}

void trun::IgnoreTerminalStop() {
}
