/*-------------------------------------------------------------------------
 Author  : FKling
 Descr   : POSIX process-spawn backend - posix_spawn + pipes + poll.

 Renamed from Process_Unix / unix/process.cpp when Process was split into a
 portable front (../process.cpp) and this per-OS ProcessImpl.

 Modified: $Date: $ by $Author: $
 ---------------------------------------------------------------------------
 TODO: [ -:Not done, +:In progress, !:Completed]
 <pre>
 </pre>


 \History
 - 23.03.2012, FKling, Implementation
 - 2026-07-05, FKling, Renamed from Process_Unix to ProcessImpl

 ---------------------------------------------------------------------------*/

#include <stdio.h>
#include <iostream>
#include <string>
#include <vector>
#include <list>
#include <string.h>
#include <errno.h>

#include <spawn.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <stdarg.h>

#include "logger.h"
#include "process_unix.h"

using namespace trun;

// How long to wait for output before checking if the process is still there. Normally both pipes are closed
// when it exits so we don't have to wait for this, but a background process it has started keeps them open.
static constexpr int POLL_INTERVAL_MS = 10;

extern char **environ;

ProcessImpl::ProcessImpl() {

}
ProcessImpl::~ProcessImpl() {

}

bool ProcessImpl::PrepareFileDescriptors() {
	int status = posix_spawn_file_actions_init(&child_fd_actions);
	if (status != 0) {
        gnilk::Logger::GetLogger("ProcessImpl")->Error("posix_spawn_file_actions_init %d, %s", status, strerror(status));
		return false;
	}
	return true;
}

bool ProcessImpl::CreatePipes() {
	if (!CreatePipe(pipe_stdout)) return false;
	if (!CreatePipe(pipe_stderr)) return false;
	return true;
}

bool ProcessImpl::SetNonBlocking() {
	// if (!SetNonBlockingPipe(pipe_stdout)) return false;
	// if (!SetNonBlockingPipe(pipe_stderr)) return false;
	return true;
}


bool ProcessImpl::Duplicate() {
	int status;
	// stdout
	status = posix_spawn_file_actions_adddup2(&child_fd_actions, pipe_stdout[1], 1);
	if (status) {
        gnilk::Logger::GetLogger("ProcessImpl")->Error("posix_spawn_file_actions_adddup2 %d, %s", status, strerror(status));
		return false;
	}
	// stderr
	status = posix_spawn_file_actions_adddup2(&child_fd_actions, pipe_stderr[1], 2);
	if (status) {
        gnilk::Logger::GetLogger("ProcessImpl")->Error("posix_spawn_file_actions_adddup2 %d, %s", status, strerror(status));
		return false;
	}
	return true;
}

bool ProcessImpl::Kill() {
    std::lock_guard<std::mutex> guard(pidLock);
    isKillRequested = true;
    // Never pass anything else on, kill has a special meaning for 0 and negative values (our own process group, ...)
    if (pid <= 0) {
        return false;
    }
    // The process is the leader of its group, the group has the same id
    return (kill(killIncludesChildren ? -pid : pid, SIGKILL) == 0);
}

bool ProcessImpl::SpawnAndLoop(std::string command, std::list<std::string> &arguments, ProcessCallbackBase *callback) {

	// construct param array
	int count = arguments.size();
	char **param = (char **)alloca(sizeof(char *) * (count + 2));
	int i = 0;
	// command is argv[0]
	param[i] = (char *)command.c_str();
	i++;
	for (auto it = arguments.begin(); it!=arguments.end(); it++) {
		param[i] = (char *)it->c_str();
		i++;
	}
	param[i] = NULL;

	if (Spawn(command, param)) {
        gnilk::Logger::GetLogger("ProcessImpl")->Debug("Spawn ok, entering monitoring loop");
		// The child must be the only writer, otherwise we never see the pipes being closed
		CloseDescriptor(pipe_stdout[1]);
		CloseDescriptor(pipe_stderr[1]);

		callback->OnProcessStarted();
		// With nothing more to read the only thing left to wait for is the exit
		while (!IsFinished()) {
			if (ArePipesOpen()) {
				ConsumePipes(callback, POLL_INTERVAL_MS);
			} else {
				WaitForExit();
			}
		}
		// Consume what ever is left after the process exited, perhaps this is enough...
		while(ConsumePipes(callback, 0)>0) {}


        gnilk::Logger::GetLogger("ProcessImpl")->Debug("Process loop finished");
		callback->OnProcessExit();

		ClosePipe(pipe_stdout);
		ClosePipe(pipe_stderr);
	} else {
		ClosePipe(pipe_stdout);
		ClosePipe(pipe_stderr);
		posix_spawn_file_actions_destroy(&child_fd_actions);
		return false;
	}
	posix_spawn_file_actions_destroy(&child_fd_actions);
	return true;
}

bool ProcessImpl::Spawn(const std::string &command, char **param) {
	posix_spawnattr_t attributes;
	posix_spawnattr_init(&attributes);
	if (killIncludesChildren) {
		// A new process group, with the process as the leader
		posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP);
		posix_spawnattr_setpgroup(&attributes, 0);
	}

	bool isSpawned = false;
	{
		std::lock_guard<std::mutex> guard(pidLock);
		if (isKillRequested) {
			exitStatus = ProcessExitStatus::kAbnormal;
		} else {
			pid_t newPid = -1;
			int status = posix_spawnp(&newPid, command.c_str(), &child_fd_actions, &attributes, param, environ);
			if (status == 0) {
				pid = newPid;
				isSpawned = true;
			} else {
				gnilk::Logger::GetLogger("ProcessImpl")->Error("spawn: %d, %s", status, strerror(status));
			}
		}
	}
	posix_spawnattr_destroy(&attributes);
	return isSpawned;
}

bool ProcessImpl::ArePipesOpen() const {
	return (pipe_stdout[0] != -1) || (pipe_stderr[0] != -1);
}

// Leaves the exit status to be collected by 'IsFinished', this can't hold the lock as it would block 'Kill'
void ProcessImpl::WaitForExit() const {
	siginfo_t info = {};
	waitid(P_PID, static_cast<id_t>(pid), &info, WEXITED | WNOWAIT);
}

bool ProcessImpl::IsFinished() {
	std::lock_guard<std::mutex> guard(pidLock);
	int status = 0;
	pid_t result = waitpid(pid, &status, WNOHANG);
	if ((result == 0) || ((result == -1) && (errno == EINTR))) {
		// Child still alive (or we were interrupted by a signal, try again)
		return false;
	}
	pid = -1;
	if (result == -1) {
		// There is no process to wait for so trying again won't help
		gnilk::Logger::GetLogger("ProcessImpl")->Error("Process error %d, %s", errno, strerror(errno));
		exitStatus = ProcessExitStatus::kAbnormal;
		return true;
	}
	// Child exited
	gnilk::Logger::GetLogger("ProcessImpl")->Debug("Process exit");
	exitStatus = WIFEXITED(status) ? ProcessExitStatus::kNormal : ProcessExitStatus::kAbnormal;
	return true;
}

int ProcessImpl::ConsumePipes(ProcessCallbackBase *callback, int timeoutMs) {
	// Closed descriptors are -1, those are ignored by poll
	pollfd plist[2] = { {pipe_stdout[0], POLLIN, 0}, {pipe_stderr[0], POLLIN, 0} };
	if (poll(plist, 2, timeoutMs) <= 0) {
		return 0;
	}

	int totalBytes = 0;
	int *descriptors[2] = { &pipe_stdout[0], &pipe_stderr[0] };
	for (int i = 0; i < 2; ++i) {
		if (plist[i].revents == 0) {
			continue;
		}
		// There can be data left when the other side has closed the pipe, so always read.
		char buffer[4096];
		// read() returns ssize_t: -1 on error (e.g. EINTR after poll signalled readable) or
		// 0 at EOF. Only forward the bytes read.
		const ssize_t bytesRead = read(*descriptors[i], buffer, sizeof(buffer));
		if (bytesRead > 0) {
			const std::string data(buffer, static_cast<size_t>(bytesRead));
			if (i == 0) {
				callback->OnStdOutData(data);
			} else {
				callback->OnStdErrData(data);
			}
			totalBytes += static_cast<int>(bytesRead);
		} else if ((bytesRead == 0) || (errno != EINTR)) {
			// Must be left out from now on, poll returns at once for a closed pipe
			CloseDescriptor(*descriptors[i]);
		}
	}
	return totalBytes;
}

// -- pipe helpers
bool ProcessImpl::CreatePipe(int *filedes) {
	int status = pipe(filedes);
	if (status == -1) {
        gnilk::Logger::GetLogger("ProcessImpl")->Error("stdout pipe %d, %s", status, strerror(status));
		return false;
	}
	// Processes started at the same time by other threads must not inherit these, it would keep the pipe open.
	// The child itself gets a duplicate (see: Duplicate) which isn't affected.
	fcntl(filedes[0], F_SETFD, FD_CLOEXEC);
	fcntl(filedes[1], F_SETFD, FD_CLOEXEC);
	return true;
}

void ProcessImpl::ClosePipe(int *filedes) {
	CloseDescriptor(filedes[0]);
	CloseDescriptor(filedes[1]);
}

void ProcessImpl::CloseDescriptor(int &fd) {
	if (fd != -1) {
		close(fd);
		fd = -1;
	}
}

bool ProcessImpl::SetNonBlockingPipe(int *filedes) {
	int status = fcntl(filedes[0], O_NONBLOCK);
	if (status == -1) {
        gnilk::Logger::GetLogger("ProcessImpl")->Error("fcntl %d", errno);
		return false;
	}
	status = fcntl(filedes[1], O_NONBLOCK);
	if (status == -1) {
        gnilk::Logger::GetLogger("ProcessImpl")->Error("fcntl %d", errno);
		return false;
	}
	return true;
}
