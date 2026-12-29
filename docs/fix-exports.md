# Don't export symbols from trun

Status: implemented in v4.1.0. Tested on macOS (2026-12-29), Linux is tested by CI. `test_forkresults_exports` checks it.

## Problem

`trun` has gnklog, fmt and cpptrace linked in statically, and the executable exports their symbols (2461 exported symbols
on macOS). When a test library contains the same code, the dynamic linker can bind the library's calls to the copy in
`trun`. The tests then run the code in `trun` and not the code being tested.

On macOS this only affects weak symbols, i.e. inline and template functions, which makes it hard to spot: most calls go to
the right place. It also depends on the build type, since an inlined call can't be redirected.

Seen in gnklog: `test_logmanager` closes the log manager and expects `logA->Debug("closed")` to fail. In a default build it
returned ok, `Log::Debug<const char*>` was the one in `trun` and used the log manager in `trun`, which was still open. In a
release build the call was inlined and the check passed. It also hid a crash in another test (`test_logcache_sinkattach`),
because the message never reached the library's own logger.

## Fix

Let the executable export nothing. In `src/app/trun/CMakeLists.txt`, after `add_executable(trun ...)`:

```cmake
# trun has gnklog, fmt and cpptrace linked in. Don't export any of it, otherwise a test library
# containing the same code can end up calling the copy in trun instead of its own.
if(APPLE)
    target_link_options(trun PRIVATE "LINKER:-no_exported_symbols")
elseif(UNIX)
    target_link_options(trun PRIVATE "LINKER:--exclude-libs,ALL")
endif()
```

It is a link option for `trun` only, the dependencies are compiled as before.

## Platforms

- **macOS**: `-no_exported_symbols` requires a fairly recent Xcode linker. The symbols are still in the binary, as local
  symbols.
- **Linux**: the option is a safeguard. An executable exports little unless it is linked with `-rdynamic`, which isn't used
  in our CMake files: `trun` v4.0.0 exports 107 weak symbols, none of them from gnklog, fmt, cpptrace or `trun`.
  `--exclude-libs,ALL` hides what comes from static libraries, but not the code of `trun` itself. Keep `RTLD_DEEPBIND`
  (`src/shared/unix/dynlib_unix.cpp`), it makes a test library prefer its own symbols. Note that `-D` disables it.
- **Windows**: nothing to do. Symbols are not merged between an executable and a DLL, and the dependencies are linked
  statically. Keep it that way: with a shared dependency, `LoadLibrary` can return the DLL already loaded by `trun` when the
  name is the same.

## Results on macOS

Debug build.

|                                                  | today                         | with the option |
|--------------------------------------------------|-------------------------------|-----------------|
| Exported symbols                                 | 2461                          | 0               |
| gnklog `test_logmanager`, `Debug("closed")` check | fails, runs the copy in `trun` | passes          |
| gnklog unit tests (`7b84877`)                    | 27 of 27 pass                 | 27 of 27 pass   |
| `trun_utests`                                    | 0 failed                      | 0 failed        |

The `test_logmanager` row is with gnklog `73bb276`, before it got its own workaround. Only the `Debug("closed")` check passes
there, the test then fails at `logCounter > 1`. That is an error in the test, also fixed in `7b84877`.

Also checked:

- Release build: 2136 exported symbols without the option, 0 with it. `trun_utests` passes.
- The Debug build works with ASan enabled.
- Stack traces from cpptrace are the same as before. They have no function names on macOS, with or without the option.
- `tcov` gives the same coverage.

To check by hand: `nm -gU trun | wc -l` is 0 on macOS. On Linux,
`nm -D --defined-only trun | c++filt | grep -E 'gnilk|fmt::|cpptrace'` shows nothing.

## Not solved: test libraries sharing code with each other

On macOS with `--sequential`, two test libraries containing the same inline function share one copy. Fork mode is fine, a
module process only runs one library. `dlopen` is called without `RTLD_LOCAL` and the default is global on macOS (local on
Linux). `RTLD_LOCAL` solved it in a small program outside `trun`. It is not done yet, since it can break a project where one
test library uses symbols from another.

## Related

gnklog hides the inline functions in its own unit test library (`VISIBILITY_INLINES_HIDDEN` on `gnklog_utest`, commit
`7b84877`). That should stay, it is needed when the tests are run with an older `trun`. Other projects sharing a dependency
with `trun` need the same for versions before v4.1.0.
