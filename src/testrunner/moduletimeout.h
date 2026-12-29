#pragma once
#include "platform.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <future>
#include <string>

namespace trun {
    //
    // Limits the time for what is executed in this process: the modules with '--sequential' and the global main/exit.
    // The modules executed by a subprocess are handled by TestModuleExecutorFork, which can kill those.
    //
    // There is no safe way to stop a thread which is stuck in a test case, so nothing here tries to. The only way out
    // is to end the process and this is what the handler must do. Without a handler (default, like when embedded) there
    // is no time out.
    //
    class ModuleTimeout {
    public:
        // moduleName; what the time out was for, symbolName; the function which was executing. Must not return.
        using Handler = std::function<void(const std::string &moduleName, const std::string &symbolName)>;

        // timeoutSec; 0 is no time out
        static void Enable(uint16_t timeoutSec, const Handler &handler);
        // Waits for the thread executing a test function. Returns directly if there is no time out.
        static void WaitFor(const std::future<void> &finished, const std::string &symbolName);

        // The time starts here and is for everything executed until the end of the scope
        class Scope {
        public:
            explicit Scope(const std::string &moduleName);
            ~Scope();
            Scope(const Scope &) = delete;
            Scope &operator=(const Scope &) = delete;
        };

    private:
        // Only used by the thread executing the modules
        static uint16_t limitSec;
        static Handler onTimeout;
        static bool isInScope;
        static std::string currentModule;
        static std::chrono::steady_clock::time_point deadline;
    };
}
