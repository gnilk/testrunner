//
// Unix signals, see interrupt.h
//
#include <array>
#include <atomic>
#include <cstdio>

#include <signal.h>

#include "../interrupt.h"

using namespace trun;

static constexpr std::array<int, 3> INTERRUPT_SIGNALS = {SIGINT, SIGTERM, SIGHUP};

// Written by the signal handler, 0 - no signal received
static std::atomic<int> receivedSignal = 0;
static_assert(std::atomic<int>::is_always_lock_free, "Must be safe to use in a signal handler");

static std::array<struct sigaction, INTERRUPT_SIGNALS.size()> previousActions = {};

static void OnSignal(int signal);

InterruptGuard::InterruptGuard() {
    receivedSignal = 0;
    struct sigaction action = {};
    action.sa_handler = OnSignal;
    action.sa_flags = SA_RESTART;
    sigemptyset(&action.sa_mask);

    for (size_t i = 0; i < INTERRUPT_SIGNALS.size(); ++i) {
        sigaction(INTERRUPT_SIGNALS[i], nullptr, &previousActions[i]);
        // Keep ignoring what is already ignored (like 'nohup' does)
        if (previousActions[i].sa_handler != SIG_IGN) {
            sigaction(INTERRUPT_SIGNALS[i], &action, nullptr);
        }
    }
    isActive = true;
}

static void OnSignal(int signal) {
    receivedSignal = signal;
}

InterruptGuard::~InterruptGuard() {
    Restore();
}

bool InterruptGuard::IsInterrupted() const {
    return (receivedSignal != 0);
}

void InterruptGuard::Forward() {
    Restore();
    const int signal = receivedSignal;
    if (signal != 0) {
        fflush(stdout);
        raise(signal);
    }
}

void InterruptGuard::Restore() {
    if (!isActive) {
        return;
    }
    for (size_t i = 0; i < INTERRUPT_SIGNALS.size(); ++i) {
        sigaction(INTERRUPT_SIGNALS[i], &previousActions[i], nullptr);
    }
    isActive = false;
}

void trun::IgnoreTerminalStop() {
    signal(SIGTTIN, SIG_IGN);
    signal(SIGTTOU, SIG_IGN);
}
