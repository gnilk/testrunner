## Open bugs / cleanups (ungrouped)

Catch-all for one-off findings that don't yet warrant their own file. Promote to a
dedicated doc if a cluster grows around any of them.

> Resolved items were archived to `todo/done/resolved-bugs.md` (2026-07-06). This file is
> **open items only**.

### Coverage

- **`int_tcov_begincov` / `ITestingCoverage::BeginCoverage` is now a no-op** (since 2026-07-06).
  The `TRUN_HAVE_FORK` removal (`todo/done/remove_trun_have_fork.md`) deleted the code-driven
  coverage RPC but kept the `ITestingCoverage` interface + `QueryInterface` per that work package's
  scope. So `t->QueryInterface(ITestingCoverage_IFace_ID, ...)->BeginCoverage(sym)` now does nothing
  (`responseproxy.cpp`). The whole `QueryInterface`/`ITestingConfig`/`ITestingCoverage` extension
  mechanism is experimental + unused outside its own tests — candidate for removal from `ITesting`.
  tcov's `--symbols` static-breakpoint path is the supported coverage workflow and is unaffected.
- **`SymbolResolver::IsInProject` skeleton** → **promoted to its own task:**
  `todo/tcov_isinproject_filter.md` (2026-07-14). Intentional placeholder for a path-scope filter
  (keep + implement, not delete): **auto-derive the project root** from available input, with a
  `--project-dir` override. Tracked there, out of this catch-all.

### Semantics / platform (deferred)

- **`kTR_FailAll` from a module executed as a dependency doesn't stop a `--sequential` run.**
  `TestModule::ExecuteDependencies` ignores the result of the dependency. The failure is reported, but the
  dependent and all later modules still run; in fork mode no further modules are started.
- **Windows no-exceptions `TerminateThread(GetCurrentThread(), 0)` unwinding gap**
  (`responseproxy.cpp`, non-default build). Forced thread termination without stack unwinding; only
  the `TRUN_HAVE_EXCEPTIONS` build (the default) unwinds cleanly via the thrown `TestAbortException`.
