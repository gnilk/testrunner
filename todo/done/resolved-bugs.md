## Resolved bugs / cleanups — archive

Archived from `todo/open-bugs.md` on 2026-07-06 to keep the active file lean. Everything below is
**resolved** (each links its fix branch/commit) or superseded. Still-open items stayed in
`todo/open-bugs.md`.

### Dead code drifting from the live paths

- ✅ RESOLVED (`cleanup/dead-module-parallel`, 2026-06-29) —
  `TestModuleExecutorParallel` (thread-per-module, was `moduleexecutors.cpp:167`)
  deleted. It was unreachable in every build: desktop has `TRUN_HAVE_FORK` so the
  factory maps `kParallel -> forkExecutor`; embedded lacks `TRUN_HAVE_THREADS` so it
  never compiled. Suite unchanged (fork == seq == 102/15).
- [folded into `embedded_impl.md`] `old_Config_FromArguments` switch-parser
  (`config.cpp`) — guarded by `TRUN_EMBEDDED`, only call site commented out
  (`config.cpp:121`), returns `kError` under EMBEDDED, never called (embedded uses
  `RunTests()`). It's embedded-specific dead code living in a file the embedded
  rewrite will replace, so the cleanup is tracked there, not here.

### Minor

- ✅ RESOLVED (`cleanup/dead-module-parallel`, 2026-06-29) —
  `--continue_on_assert` / `--continue-on-assert` deprecation handling
  (`config.cpp`) simplified: each spelling is now checked exactly once
  (was four `IsPresent` calls across two spellings).

### testrunner core — audit 2026-07-05

Focused bug sweep of the runner core (coverage out of scope). The suite stays green
because the two worst defects sit on paths the self-suite doesn't exercise. Confirmed
real: #1, #2, #3.

- ✅ RESOLVED (`fix/fatal-abort-result-decision`, commit 9a3179a) — #1 below. The result decision is
  split out of the thread/exception control flow into a pure `TestResult::DeriveResult(...)`
  and the forced abort-unwind is flagged distinctly from a user C++ exception
  (`TestResponseProxy::SetForciblyTerminated`), so Fatal keeps ModuleFail / Abort keeps
  AllFail. Covered by pure unit tests (`tests/test_resultdecision.cpp`, module
  `resultdecision`) that assert `DeriveResult`/`CheckIfContinue` without terminating.
  The end-to-end abort fixtures stay excluded from the inline run via `run_test_suite.sh`
  (documented there) rather than a subprocess observer (build/maintenance cost not worth it).
  Follow-on work in the same branch then aligned fork with sequential for `Abort`/`AllFail`
  (see the fork-`AllFail` resolved item below).
- **[#1 — FIXED, see resolved item above] `t->Fatal()` / `t->Abort()` used to not stop the module /
  the run** in the
  default (threaded + exceptions) build. `testfunc.cpp:162-171`: forced termination
  throws `TestAbortException`; the catch sets `exceptionThrown`, and `CreateTestResult`'s
  `else` branch then overwrites the result with `kTestResult_TestFail`, clobbering the
  `ModuleFail`/`AllFail` that `Fatal`/`Abort` set (`responseproxy.cpp:188-212`). So
  `CheckIfContinue()` (`testresult.cpp:87-107`) returns `kContinue` instead of
  `kAbortModule`/`kAbortAll`. Affects V1 + V2. Proof it's a bug not intent: the
  no-exceptions (`pthread_exit`) path never sets `exceptionThrown`, so the severity
  survives there — only the default build is broken. Untested: the `abortmod`/`abortall`
  self-tests use **return codes** (`kTR_FailModule`/`kTR_FailAll`, a different, working
  path); the only `t->Fatal()` caller is `test_rust_fatal`, which asserts nothing. Same
  overwrite also replaces the real message with the literal
  `"aborted - better reason required"` and forces `numError = 1` (detail survives only in
  the separate `assertError` vector). Fix: don't route the internal abort-unwind through
  `exceptionThrown`; or only downgrade to `TestFail` when `proxy.Result()` is still `Pass`.
  Add a regression test (`t->Fatal()` ⇒ `ModuleFail` + module stops; `t->Abort()` ⇒
  `AllFail` + run stops), under both `--sequential` and fork.
- ✅ RESOLVED (`fix/fatal-abort-result-decision`) — **[#2] Filter glob + negation unified.** The
  three divergent matchers (`caseMatch`, `ModuleMatch`, `TestCaseMatch`) are collapsed to the single
  shared `caseMatch` (`strutil.cpp`), now used by listing and by both execution paths. `caseMatch`
  keeps its first-match-wins semantics (the documented `!abortall,!exception,-` idiom depends on it)
  and drops its `goto`. `ModuleMatch` and `TestCaseMatch` (plus their `enum kMatchResult` and the
  `assert(matches.size()==1)`) are deleted; `TestModuleExecutorSequential::Execute` and
  `TestModule::DoExecute` now iterate the (name-sorted) candidates and select each via `caseMatch` -
  exactly what the fork executor already did. Fixes:
  - `--sequential -m 'ipc*'` now runs **all** matches (was: only the first, name-sorted) → seq == fork.
  - `-t '!spl*,-'` no longer `assert`-aborts a debug build on a multi-match negation; it excludes
    every match (verified split+split2 both excluded, exit 0).
  - `-l` (listing) and the sequential run now use the same matcher, so they agree.
  - Regression test rewritten from a scratchpad into `test_execorder_match` (pins glob, negated glob,
    the exclusions-first idiom, plain lists). Filtered-out modules still run as dependencies
    (`ExecuteDependencies` bypasses the filter - verified `-m mdepmodA` pulls B,C,D). Full suite
    fork == seq == 107/13.
- ✅ RESOLVED (`fix/fatal-abort-result-decision`) — **Fork now forwards `-t` (case filter) to child
  processes.** `SubProcess::Start` (`subprocess.cpp`) built the child args (`-m <module>`, `-G/-D/-c/-C`,
  `--sequential/--subprocess/--ipc-name`) but never forwarded `Config::testcases`, so a forked child ran
  **all** cases of its module regardless of `-t` (`-t split` was honoured in `--sequential` but ignored
  under the default fork). Now rejoins `Config::testcases` into the comma-separated form and passes
  `-t <cases>` when spawning the child (the trivial default `{"-"}` is skipped to keep the child cmdline
  clean). Verified `-t split` / `-t '!spl*,-'` / `-t 'trim,split'` now give identical results in fork and
  `--sequential`; full suite fork == seq == 107/13.
- ✅ RESOLVED (`fix/fatal-abort-result-decision`) — **[#3] `close(fifofd)` closed the owner's stdin
  (fd 0).** `mkfifo` returns **0 on success** (it makes a filesystem object, not a descriptor), so
  `fifofd` was always 0 and both `close(fifofd)` calls (in `Close()` and the `ConnectTo` error path)
  were `close(0)` - silently closing the owner's stdin. Removed both; `mkfifo`'s return is now just a
  success check, the `fifofd` member is gone (the only real fd is `rwfd`), and the `ConnectTo` error
  path now removes the fifo file it created (previously leaked). Regression test
  `test_ipcfifo_keepstdin` points fd 0 at `/dev/null`, runs an owner `Open()/Close()`, and asserts fd 0
  is still open (then restores real stdin) - verified it fails on the old code and passes on the fix.
  Full suite fork == seq == 108/13.
- ✅ RESOLVED (`fix/fatal-abort-result-decision`) — **`Abort`/`AllFail` now stops the fork run
  too.** Previously an `AllFail` in one child did **not** stop sibling module processes (fork just
  drained the result and kept dispatching the queue). `TestModuleExecutorFork::Execute` now flags
  `abortAll` when a drained child result yields `CheckIfContinue()==kAbortAll`: it stops launching
  pending modules and kills any in-flight sibling once (`Kill`/`AddIncompleteModule("run aborted")`,
  reusing the timeout path), sparing the reporting child (recorded in `abortingModules`, reaped
  normally). Verified fork `--max-concurrency 1 -m -` matches sequential exactly; auto-concurrency
  kills the running siblings and exits non-zero without hanging. See `todo/result_model.md`.
  - **Follow-up — DONE (same series):** sequential's own `kAbortAll` `break` only escaped the inner
    `matches` loop, so it truly stopped only when one `-m` arg matched many modules (`-m -`/glob); an
    explicit `-m a,b,c` list kept running `b,c`. `TestModuleExecutorSequential::Execute` now sets an
    `abortAll` flag and breaks the outer `-m` arg loop too (verified `-m abortall,strutil` stops after
    `abortall`; a non-abort `-m strutil,timer` still runs both).
  - `Fatal`/`ModuleFail` "stop this module's remaining cases" holds in both modes (unchanged).
- ✅ RESOLVED (`fix/fatal-abort-result-decision`) — **[IPC hardening] Decoders now check every
  read-error return.** The three `Unmarshal`s in `IPCMessages.cpp` (`IPCResultSummary`,
  `IPCTestResults`, `IPCAssertError`) discarded every `Read*` return and `return true`d, so a
  corrupt/short frame (`Read` returns `-1` on frame overrun) was recorded as a real result with
  zero/garbage fields. They now `return false` on any read failure, so `Process()` fails and the drain
  loop skips the frame (the whole body is consumed first, so the stream stays frame-aligned).
  Regression test `test_ipcframe_truncated` shrinks a frame's declared body so a field overruns and
  asserts `Process()==false` (verified it fails on the old code).
- ✅ RESOLVED (`fix/fatal-abort-result-decision`) — **[IPC hardening] `WriteStr` length is now 32-bit.**
  A 16-bit length prefix wrapped for strings > 65535 bytes while still writing the full payload →
  intra-frame desync. `WriteStr`/`ReadStr` now use a 32-bit length (safe: all IPC endpoints are the same
  binary). `ReadStr` also bound-checks the length against the remaining frame **before** `resize`, so a
  corrupt/oversized length fails the frame instead of forcing a huge (OOM) allocation. Regression test
  `test_ipcframe_largestring` round-trips a 70000-byte string (verified it fails on the old 16-bit code).
  The assert-count field (`IPCMessages.cpp` `WriteU16`) is left 16-bit - it is an item count, not a
  payload length, and each item is independently bounds-checked, so it cannot desync.
- ✅ RESOLVED (`fix/fatal-abort-result-decision`) — **[IPC hardening] `IPCFifoUnix::Write` loops on
  partial writes.** `write()` to a FIFO is only atomic up to `PIPE_BUF` and can short-count a large
  frame or be interrupted (`EINTR`); since the buffered writer clears its buffer after one `Write`, a
  short write silently truncated the frame. `Write` now loops until all bytes are sent (retrying
  `EINTR`), or returns `-1` on a hard error.
- ✅ RESOLVED (`fix/reporting-hardening`, commits `fdde5e1` + `f7b3509`) — **[reporting] JSON
  `Symbol`/`File` emitted unescaped + lossy `EscapeString` + 256-byte compose buffer.** `Symbol`,
  `File`, `Library`, `Module`, `Case` now all route through `EscapeString` (only `Message` did), so
  a Windows path `C:\src\foo.cpp` no longer breaks the JSON. `EscapeString` rewritten as a proper
  JSON escaper: `"`/`\` escaped, control chars via `\n`/`\t`/`\u00XX`, and bytes >= 0x80 passed
  through (the old signed-`char < 31` test dropped all UTF-8). The three reporting `Write*` methods
  no longer share a `static char[256]` - a `ComposeString()` helper sizes the buffer exactly
  (no mid-string truncation of long lines, reentrant). Tests: `test_jsonreport_escapestring`,
  `test_report_longline` (both proven to fail pre-fix).
- ✅ RESOLVED (`fix/reporting-hardening`, commit `ac7c7de`) — **[robustness] `CREATE_REPORT_STRING`
  truncation + `IsMsgSizeOk` vararg UB.** The grow-loop keyed on `res < 0`, but `vsnprintf` signals
  truncation with a large positive return, so a message > 1024 bytes was silently clamped to 1023.
  Replaced with a measure-once approach (`vsnprintf(NULL,0,...)` → size, cap at
  `responseMsgByteLimit`, single `alloca` + compose). `IsMsgSizeOk`'s `%d`-with-no-arg is fixed
  (passes size + limit, `%u`). Verified end-to-end (3000-byte `t->Error` reaches the reporter whole
  vs 1023 pre-fix); the static trampoline + live-runner requirement means no clean inline unit test.
- ✅ RESOLVED (`fix/reporting-hardening`, commit `7b2052d`) — **[robustness] `ConsumePipes` OOB
  write.** `read()` return is now `ssize_t`, guarded `> 0`; only the actual bytes are forwarded
  (`substr(0, bytes_read)`), so a `-1` no longer writes one byte before the buffer and child output
  is no longer padded to 1024 with an embedded NUL. Test `test_module_procoutput` (`echo hello` →
  exactly `"hello\n"`; proven to fail pre-fix).
- ✅ RESOLVED (`fix/reporting-hardening`, commit `4212a4e`) — **[robustness] Global main/exit
  null-deref.** `ExecuteMain`/`ExecuteMainExit` now `!= nullptr`-guard the `result->Result()` deref
  (mirroring every other `Execute()` call site); a global `test_main`/`test_exit` that can't run no
  longer crashes the runner. Defensive guard, no happy-path change (trigger not reproducible in the
  self-suite, so no dedicated test).
- ✅ RESOLVED (`fix/reporting-hardening`, commits `76b780d` + `aca1ddb`) — **[robustness] empty
  `-m`/`-t` filter + `PopIndent` underflow.** An all-separator/whitespace filter (`-t ,,,`) splits
  to `{}`; the parse layer no longer overwrites the `-` match-all default with it (keeps the filter,
  warns on stderr) - so the run isn't silently emptied. `split()` itself is unchanged (symbol/dep
  parsing rely on its empty-field dropping). `PopIndent`'s underflow branch got its missing
  `return` (it used to `pop_back()` an emptied string - UB / ASan SEGV). Tests
  `test_config_emptyfilter`, `test_report_popindent` (both proven to fail pre-fix).
- ✅ RESOLVED (`fix/reporting-hardening`, commit `142c916`) — **[dead/cosmetic]** removed
  `TestFunc::IsModuleMain` (FIXME'd, dup of `IsGlobalMain`, never called), the redundant
  `GetOrAddModule` re-call (`testrunner.cpp`), and the `fsync()`-on-a-FIFO no-op
  (`IPCFifoUnix::Write`). **Still open:** test-case dependency results computed but never
  `AddResult`'d (`ExecuteDependencies`) - left alone as a dependency-accounting *semantics* decision
  entangled with the `depends` tests, not a mechanical cleanup. Windows no-exceptions
  `TerminateThread(GetCurrentThread(),0)` unwinding gap (`responseproxy.cpp`, non-default build) also
  still open.

### IPC - results lost in fork mode (audit 2026-12-22, finding 1)

- ✅ RESOLVED (`fix/ipc-per-child-channel`, 2026-12-28) — A result message larger than the pipe buffer
  (~16KB macOS, ~64KB Linux) was dropped and the run still exited 0. In addition, concurrent large
  messages got mixed up on the shared FIFO (listed here as "probably not an issue in practice"; it was:
  8 children with 5KB each was enough), which could hang the parent and leave orphaned children.
  Every child now has its own FIFO/pipe, read by one poll loop (`WaitForData`), and messages are decoded
  once complete (`IPCFrameBuffer`). A child which exits normally without a summary makes the module
  incomplete (`[no results]`, exit code 1). Covered by the `forkresults` module.
  The Windows transport got the same change.

### Results - failures dropped by the de-duplication (audit 2026-12-22, finding 2)

- ✅ RESOLVED (`fix/result-dedup-per-library`, 2026-12-29) — `AddResult` dropped every result whose symbol
  name had been seen before in the run, so a failure in a second library with the same test name
  (always the case for `test_main` / `test_exit`) was reported as 0 failed. Now identified by library +
  symbol. Two related holes, not in the audit, closed as well:
  - copies of a dependency's result which disagree: the first one won, now a failure does.
  - `test_main` / `test_exit` failing only in a module subprocess was never reported. The child now
    reports a failed global and the parent folds it into its own result (counted once per library).
  `-R jsonext` also has the `Library` field in fork mode now.

### Results - case dependencies never recorded (audit 2026-12-22, finding 3)

- ✅ RESOLVED (`fix/case-dependency-results`, 2026-12-29) — A case executed because another one depends on it
  (`CaseDepends`, when it sorts after the dependent) printed its result but was never reported; also moved
  here from `open-bugs.md`. `TestModule::DoExecute` now orders the dependencies itself and executes them
  like any other case, `TestFunc::ExecuteDependencies` is gone. Semantics are those of a dependency which
  happened to sort first: it is counted (also when the filter excludes it), an ordinary failure doesn't
  stop the dependent case, `kTR_FailModule` / `kTR_FailAll` do stop the module / run.

### CLI - flags ignored in fork mode (audit 2026-12-22, finding 4)

- ✅ RESOLVED (`fix/forward-flags-to-subprocess`, 2026-12-29) — `--continue-on-assert`, `--allow-thread-exit`,
  `-r` and `-g` were never passed on to the module subprocesses. Neither was `-v` (not in the audit), so
  `t->Info` / `t->Debug` messages were only visible with `--sequential`. What to forward is now decided in one
  place, `Config::ToSubProcessArguments`, with a round-trip test; the `forkresults` module checks each flag
  in fork and sequential mode.

### CLI - filter value starting with '-' read as flags (audit 2026-12-22, finding 5)

- ✅ RESOLVED (`fix/filter-value-as-flags`, 2026-12-29) — `-t '-,!exit'` was also read as `-x` (don't execute),
  so nothing ran and trun exited 0. `ArgParser::SetValueOptions` declares which options take a value and
  those values are never treated as options. Opt-in: used by trun, tcov is unchanged.

### CLI - exit code 0 for failed tests and when nothing ran (audit 2026-12-22, finding 11)

- ✅ RESOLVED (`feature/exit-codes`, 2026-12-29) — exit codes are now 0 (all passed), 1 (tests failed) and 2 (the
  result can't be trusted: incomplete modules, bad arguments, no library, no tests). Default, no flag. Not the number
  of failed tests as only 8 bits reach the caller. This replaces the earlier decision to exit 0 for failed tests, made
  for CI jobs reading the JSON report; those must accept exit code 1. Bad option values which are not detected yet
  (finding 10) still don't affect the exit code.

### Exceptions - runner crashed when a test case threw (audit 2026-12-22, finding 6)

- ✅ RESOLVED (`fix/exception-crash`, 2026-12-29) — `UnwindException` stops at the first `trun::` frame. Without
  symbols there is none, so it indexed one past the last frame and `std::out_of_range` left the exception handler.
  Now the exception is reported without a location in that case. Still open: cpptrace resolves no symbols at all on
  macOS (seen with a Debug build), so the location and function names are missing there.

### ITesting - calls from a thread created by the test case crashed (audit 2026-12-22, finding 7)

- ✅ RESOLVED (`fix/itesting-foreign-thread`, 2026-12-29) — the current module is `thread_local`, so it was null in such
  a thread. It now falls back to the executing test case (`TestRunner::ExecutionScope`) and `TestResponseProxy` is
  protected by a mutex. `Fatal`/`Abort`/V1 asserts don't throw in a thread the runner didn't create (nobody catches it);
  the severity is recorded and the thread continues. Late reports are ignored with a message, or recorded for the next
  test case if that has started - can't be told apart.

### Results - Fatal/Abort in a pre/post hook didn't stop anything (audit 2026-12-22, finding 9)

- ✅ RESOLVED (`fix/hook-severity`, 2026-12-29) — `DeriveResult` ignored the recorded severity when the case returned
  normally; now it is the most severe of both channels as in the authority contract (`result_model.md`). Same for a
  Fatal/Abort caught by the test case. A post hook returning `kTR_Fail` no longer replaces `kTR_FailModule`/
  `kTR_FailAll` from the test case.

### ModuleDepends - silently ignored outside of test_main (audit 2026-12-22, finding 8)

- ✅ RESOLVED (`fix/module-depends-outside-main`, 2026-12-29) — by design module dependencies are declared in `test_main`;
  the modules are executing after that and rolling back was rejected (see `fork_executor_fixes.md`). The call was silently
  ignored anywhere else, now it fails the calling test case (always, not only for a module which has started).

### CLI - bad arguments were not rejected (audit 2026-12-22, finding 10)

- ✅ RESOLVED (`fix/argument-validation`, 2026-12-29) — `ArgParser::SetOptions` checks the command line against the accepted
  options before anything is parsed (replaces `SetValueOptions`). Unknown options, missing values and invalid or out of
  range numbers give exit code 2 and nothing is executed. `-vm mod` works and inputs can be placed anywhere. Opt-in:
  tcov doesn't use it, only the stricter number parsing is shared.

### Fork mode - spin-wait for the module subprocess (audit 2026-12-22, robustness)

- ✅ RESOLVED (`fix/process-spin-wait`, 2026-12-29) — `SpawnAndLoop` polled with a zero timeout. It now waits for output or
  exit: the parent closes its write end so it sees the pipe being closed, then blocks in `waitpid`. Falls back to a 10 ms
  interval if a background process keeps the pipe open. The pipes are `CLOEXEC`. Windows waits on the process handle
  between reads (compiled in CI only, not executed). Still open: a timeout kills the module but not what it has started.

### Fork mode - programs started by a test survived a kill (audit 2026-12-22, robustness)

- ✅ RESOLVED (`fix/kill-process-tree`, 2026-12-29) — each module subprocess leads its own process group and the group is
  killed on time out, abort and SIGINT/SIGTERM/SIGHUP (`InterruptGuard`). Left alone if the module finishes normally, by
  decision. Also: `Kill` before the process was started called `kill(0)`, which is our own process group, and it could use a
  pid which had been reused. A stopped (SIGSTOP) module is no longer taken for a crashed one. Windows uses a job object
  (compiled in CI only). Not handled: `kill -9` of trun and programs which create their own group (like a nested trun).

### Filters - order of execution lost, exclusions depended on the order (audit 2026-12-22, nit)

- ✅ RESOLVED (`fix/filter-order`, 2026-12-29) — the `-m`/`-t` lists define the order of execution (`-m shared,-`), this was lost
  in v4.0.0 when the matchers were unified (147202b). `caseSelect` restores it for modules and cases in both modes. Exclusions
  always win and a list with nothing but exclusions means everything else. The audit is wrong about `-,!case`, that did work;
  what failed was `foo*,!foobar`.

### Self test - 13 failures on purpose in a healthy run (audit 2026-12-22, I1-I3)

- ✅ RESOLVED (`feature/green-test-suite`, 2026-12-29) — 9 moved to `libtrun_fixture_failures`, checked by
  `forkresults_failures`. `ifv2_assert` was a duplicate of `assert_single`, removed. `ifv1` was V1 code in a V2 library, now executed from `libtrv1_utest`. `tfunc_exec` required a
  non-threaded mode which doesn't exist any longer, repaired. CI runs the whole suite. `abortall` and
  `exception` followed (`feature/suite-without-filter`), no filter is needed. Found on the way: `Fatal`/`Abort` in a test case was reported as `(post-hook)`.

### No timeout in `--sequential` (audit 2026-12-22)

- ✅ RESOLVED (`feature/sequential-timeout`, 2026-12-29) — only if `--module-timeout` is given, by decision. An earlier version
  used `TerminateThread`, which caused all sorts of problems. Now the main thread stops waiting, prints the results so far
  and leaves with exit code 2 (`ModuleTimeout`). Also for `test_main`/`test_exit`, which could block a fork run as well.
  Programs started by the stuck test are not stopped, that needs a subprocess.

### Random hang in the logger

- ✅ RESOLVED (2026-12-29) — `gnklog` could lose the notification of its sink thread, `Logger::Consume()` then waited forever.
  About 1 of 264 runs: a random `[timed out]` for a module, or a hang of `trun` itself. Fixed in gnklog `ec71b40`.

### Nits and documentation (audit 2026-12-22, nits + D1)

- ✅ RESOLVED (`fix/audit-nits`, 2026-12-29) — `QueryInterface` with a null pointer, the printed invalid return code, `-g` in
  `--help`, the unused `testLogFilter`, permissions of the FIFO (0600). README: `test_main`/`test_exit` are per process.
