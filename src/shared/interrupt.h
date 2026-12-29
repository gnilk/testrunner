#ifndef TESTRUNNER_INTERRUPT_H
#define TESTRUNNER_INTERRUPT_H

//
// Being asked to stop from the outside, like Ctrl-C.
// Implemented by unix/interrupt_unix.cpp and win32/interrupt_win32.cpp
//
namespace trun {

    // While this exists a request to stop the process is recorded instead of terminating it. Just one at a time.
    class InterruptGuard {
    public:
        InterruptGuard();
        ~InterruptGuard();
        InterruptGuard(const InterruptGuard &) = delete;
        InterruptGuard &operator=(const InterruptGuard &) = delete;

        bool IsInterrupted() const;
        // Ends the guard and hands over the recorded request to whoever would have received it without the guard,
        // normally this terminates the process.
        void Forward();
    private:
        void Restore();
    private:
        bool isActive = false;
    };

    // For a process which isn't in the foreground of the terminal but can use it anyway. By default it is stopped
    // when it reads from the terminal or changes its settings.
    void IgnoreTerminalStop();
}

#endif //TESTRUNNER_INTERRUPT_H
