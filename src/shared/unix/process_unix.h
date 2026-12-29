#pragma once
/*-------------------------------------------------------------------------
 Author  : FKling
 Descr   : POSIX process-spawn backend for Process (posix_spawn + pipes + poll).

 Renamed from Process_Unix / unix/process.h when Process was split into a
 portable front (../process.h) and this per-OS ProcessImpl.

Note: Remove any "Logger" references if you just want to use this...

 Modified: $Date: $ by $Author: $
 ---------------------------------------------------------------------------
 TODO: [ -:Not done, +:In progress, !:Completed]
 <pre>
 </pre>


 \History
 - 23.03.2012, FKling, Implementation
 - 2026-07-05, FKling, Renamed from Process_Unix to ProcessImpl

 ---------------------------------------------------------------------------*/

#include <spawn.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <mutex>
#include <string>
#include <list>

#include "../procspawn.h"

namespace trun
{
    // Don't use this directly, use 'Process' instead..
    class ProcessImpl {
        friend class Process;
    public:
        ProcessImpl();
        virtual ~ProcessImpl();
    private:
        // To be called in this exact order
        bool PrepareFileDescriptors();
        bool CreatePipes();
        bool SetNonBlocking();
        bool Duplicate();
        bool SpawnAndLoop(std::string command, std::list<std::string> &arguments, ProcessCallbackBase *callback);
        // Waits for output (or the pipes being closed), returns the number of bytes read
        int ConsumePipes(ProcessCallbackBase *callback, int timeoutMs);
        bool ArePipesOpen() const;
        bool Spawn(const std::string &command, char **param);
        void WaitForExit() const;
        bool IsFinished();

        bool Kill();
        bool CreatePipe(int *pipe);
        bool SetNonBlockingPipe(int *pipe);
        void ClosePipe(int *pipe);
        void CloseDescriptor(int &fd);

    protected:
        // -1 when closed
        int pipe_stdout[2] = {-1, -1};
        int pipe_stderr[2] = {-1, -1};

        ProcessExitStatus exitStatus = ProcessExitStatus::kUnknown;

        bool killIncludesChildren = false;

        // Protects the ones below, 'Kill' is called from another thread. The pid is only valid until the exit
        // status has been collected, after that the system can use it for something else.
        std::mutex pidLock;
        bool isKillRequested = false;
        pid_t pid = -1;     // -1 when there is no process
        posix_spawn_file_actions_t child_fd_actions = {};
        //char **argv;
    };
}
