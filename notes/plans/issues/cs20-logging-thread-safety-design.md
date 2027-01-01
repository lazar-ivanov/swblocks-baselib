# CS-20 — the two logging races S8.3's ThreadSanitizer pass found: design note

**Date:** 2026-12-25. **CS-20 is done: it landed 2026-12-25, in its one commit,** validated as §4 says, with its
evidence under `http2-l0-state/logs/l8/cs20/`:
- **the code,** agreed in two review rounds, `utf_baselib_utils` at gcc release and clang debug with no warning, and
  through `utf_runlog.py --run` (`code/`);
- **the reds,** each in 50 of 50 runs at the parent, framed in `isEnabled`, `utfLineLogger` and `toDebugLineLogger`,
  and **the greens**, none in 50 (`tsan-redgreen/`), with the control's one report;
- **S8.3's 41-module pass on the change,** clean but for the control (`tsan-pass/`);
- **the whole-suite gate** at gcc debug and clang release against `99fa126` built fresh: nothing moved but the six
  new cases, and every module passed, 69 of 69, 1338 cases and 36 manual skips in each cell (`gate/`).

The Windows section is `issues/windows-matrix-handoff.md`'s "CS-20". **Status:** revision 4, by the code's review
Round 1: the reds' other thread and their start after its first line (C1-6), the child's output behind a prefix and at
`--log_level=error` (C1-1), and its run through `utf_runlog.py`. Revision 3 was **agreed** in review Round 2 on the
condition of R2-1 to R2-5, folded as worded: the flag tested and the queue written under one lock, and the destructor's
last drain after the pools; the child's exit code 201 and its output in the parent's log; and three wordings. **Decided
by the maintainer on 2026-12-25:** "Fix both in CS-20", one change-set after S8.3: T2's fix in core and T1's in the test
harness, together, gated on the whole suite with a ThreadSanitizer red and green. Nothing else in this note needs the
maintainer: each choice is taken in §6 with what would reverse it, under `AGENTS.md` v2.18. Revision 2 folded review
Round 1, N1-1 to N1-9 and its proposals P1 and P2 (`http2-l0-state/l8/reviews/cs20-unit-review.md`): other threads'
lines go to `stdout` through `std::fwrite`, never `std::cout`; the second forwarder, `LoggerUtils.h`'s, takes the same
rule; the third lock, `UtfGlobals::g_lock`, and the unwrapped checks the reds must use; the harness's own flag in place
of Boost.Test's `test_in_progress( )` on other threads; the queue's last drain; the kept-property case's guard and wait;
the pass re-run; the reds' lines; the queue bounded; reported lines prefixed; and citations.

**Why it exists.** S8.3's pass of 2026-12-25 over every client module and CS-18's two
(`issues/l8-s8-3-traceability-record.md` §7) passed every case, but two modules reported a race. Both races are in
logging code of the initial commit, `e3d98b3` of 2017, and neither is in the HTTP/2 plan's code. The evidence is
`http2-l0-state/logs/l8/s8-3/tsan/`.

## 1. What is so

### 1.1 T2: `Channel::isEnabled( )` reads the line logger without the logging lock (core)

- **The read.** `Logging.h:494-503`: `isEnabled( )` returns `lineLoggerRef() && m_level <= getLevel()`, which tests
  the process-wide line logger, a `cpp::function`, for emptiness without `g_lock`. `out( )` (`:509-531`) and
  `outMultiLine( )` (`:537-566`) call it, and take `g_lock` only once it has said yes.
- **The writes.** `setLineLogger( )` (`:328-335`) assigns the logger under `g_lock`, and `LineLoggerPusher`'s
  destructor (`:625-630`) swaps it back under `g_lock`.
- **As reported** in `utf_baselib_apps4`, one report: a pool thread, releasing the last reference to the connection
  pool after bl-tool's command had returned, logged a trace line (`ExecutionQueueImpl.h:1563`), while the case's
  `LineLoggerPusher` went out of scope (`TestHttpClientCommandTcp.h:113` at `cf53e29`).
- **What it can do.** A read of the function object's state while another thread replaces it is undefined. In
  practice a line can be lost while a logger is swapped: the call itself is always made under the lock. Code swaps
  the logger rarely, at start-up, so this mostly bites tests, 22 of whose files push a logger.
- **Since:** the initial commit. `cb431f09` (2026-09-07) only renamed `g_lineLogger` to `lineLoggerRef( )`.

### 1.2 T1: the test harness forwards other threads' log lines into Boost.Test (harness)

- **The forwarder.** `UtfMain.h:84-143`, `utfLineLogger( )`, is the line logger every test module pushes
  (`:156`). While a test is in progress it hands each line to Boost.Test from whichever thread logged it:
  `UTF_ERROR_MESSAGE` (`BOOST_ERROR`) for an error or a warning, `UTF_MESSAGE` for the rest (`:116-133`). It holds
  Logging's `g_lock` (the caller's) and the stdio lock (`BL_STDIO_TEXT`), and `UTF_MESSAGE` and `UTF_ERROR_MESSAGE`
  take `test::UtfGlobals::g_lock` inside them (`Utf.h:597-612`, `:659-664`).
- **The test's own thread** holds `UtfGlobals::g_lock` in every wrapped check, so those are serialized with the
  forwarder. It holds none in the families `Utf.h` leaves unwrapped on purpose (`:780-786`): the `_THROW`,
  `_NO_THROW`, `_EXCEPTION` and `_COLLECTIONS` macros. Nor does it in Boost.Test's own work at a unit's start and
  end. Those are what race. Boost.Test is not thread-safe.
- **A second forwarder,** `LoggerUtils.h:33-66`'s `toDebugLineLogger( )`, behind `warningToDebugLineLogger( )` and
  `errorToDebugLineLogger( )`, hands each line to `UTF_MESSAGE` from whichever thread logs. Nine files of six
  modules push it, none of them in S8.3's pass.
- **As reported** in `utf_baselib_http`, eight reports of one pair: a server thread's debug line
  (`TcpBaseTasks.h:2126`) reaching Boost.Test's log through `UtfMain.h:116`, against the test's own
  `UTF_REQUIRE_NO_THROW` (`TestHttpServer.h:2971`), on Boost.Test's log state (`unit_test_log.ipp:146`,
  `ios_state.hpp:381-383`, `unit_test_log_formatter.hpp:52-53`).
- **What it can do.** A garbled log, or a crash inside Boost.Test; neither has been seen in any run recorded here.
- **What it gives, which must be kept:** a warning or an error logged on any thread during a case fails that case,
  through `BOOST_ERROR`. The maintainer's decision keeps it: other threads' warnings and errors are reported on the
  test's thread, so that they still fail the test.
- **Since:** the initial commit.

## 2. The design

### 2.1 T2, in `core/Logging.h`

- **`isEnabled( )` decides by level alone:** `m_level <= getLevel()`. The level is atomic (`:197-202`), so the read
  is safe from any thread.
- **`out( )` and `outMultiLine( )`** take `g_lock` as now, and then call the logger only if it is not empty. The
  emptiness test moves under the lock, beside the call it guards.
- **Nothing else changes.** A line logged while no logger is set is still dropped; it is now formatted first, which
  matters only if a logger is ever left empty, and no code in the tree sets an empty one (§6, T2-a). `isEnabled( )`'s
  other callers, `FidelityReport.h:1727` and `BaseLib_LoggingLevelPrecedenceTests`, mean the level, and a logger is
  always set.

### 2.2 T1, in `utests/baselib/UtfMain.h`, `Utf.h` and `LoggerUtils.h`

- **The test's thread** is recorded first in `DefaultUtfConfigT( )`'s body, before `m_appInit` makes the pools
  (`:195`), so that their threads see it from their creation. Boost.Test constructs it at `test_start`, on the
  thread which then runs every case (`global_configuration_impl`, `tree/global_fixture.hpp:84-97`). So is whether
  Boost.Test's log level shows messages (`runtime_config::get< log_level >( btrt_log_level )`), read once.
- **Other threads ask the harness, not Boost.Test, whether a test is in progress.** An atomic flag of the harness's
  is raised by the shared fixture's setup of the master suite, and lowered by its teardown once that has emptied
  the queue. `test_in_progress( )` is a plain bool, which the test's thread writes while the pools run
  (`framework.ipp:1258-1261`, `:1708`, `:1727`). The test's own thread goes on asking Boost.Test.
- **Both forwarders take one rule,** a function of the harness's in `Utf.h`, which `LoggerUtils.h` already includes.
  On the test's thread the line goes to Boost.Test; on any other, to `stdout`, at the level's say.
  `toDebugLineLogger( )` has nothing to queue: it lowers warnings and errors to debug.
- **The rule, while a test is in progress:**
  - **on the test's thread,** as now: the line goes to Boost.Test;
  - **on any other thread, never to Boost.Test, and never through `std::cout`.** Every Boost.Test check on the
    test's thread rewrites `std::cout`'s width, precision and flags, before any level test, holding no lock the
    other thread holds (`unit_test_log.ipp:402-413`, `ios_state.hpp:380-384`). So a write to `std::cout` from
    another thread races with it, whatever lock that thread takes. The line is formatted as now (`:102-114`) and
    written with `std::fwrite` to `stdout`, which `std::cout` shares, under the stdio lock:
    - an info, debug, trace or notify line only if Boost.Test's level would have shown it;
    - a warning or an error queued, and written the same way when messages are shown.

    A line logged on another thread while no test is in progress is written to `stdout` through `std::fwrite`
    whatever Boost.Test's level, as `g_defaultLogger` writes it today.
- **The queue is reported on the test's thread, against the unit which ran.** `DefaultUtfConfigT( )` gives every
  test unit, each case and each suite, the master suite among them, one shared fixture: a `test_unit_fixture`
  pushed onto the unit's `p_fixtures`, a `readwrite_property` in Boost 1.75 and 1.90 (`tree/test_unit.hpp:109`).
  Its `teardown( )` swaps the queue out under its lock and reports it outside the lock, so that no lock nests in
  another: one `UTF_ERROR_MESSAGE` per line, each prefixed "logged on another thread:", so that a reader is not
  sent to `UtfMain.h`. Boost.Test runs a unit's teardown on the test's thread with that unit current
  (`framework.ipp:826-834`, its `test_unit_id_restore`), so the error fails the case, as `BOOST_ERROR` from the other
  thread did. An observer's `test_unit_finish( )` would not do: it runs after the case's scope has closed, with its
  suite current (`:812` and `:844-845`).
- **The queue is bounded.** It keeps the first hundred lines of a unit, and the teardown reports how many more
  there were.
- **A line queued between cases,** while no case runs, is reported at the next teardown, a case's or a suite's.
  Today it is reported against the suite. Either way the run fails.
- **Nothing is queued after the master suite's teardown.** Another thread tests the flag and queues under the
  queue's lock, and that teardown swaps the queue out and lowers the flag under the same lock, so that no line can
  enter after the last drain. A line logged later goes to `stdout`, and fails nothing, as the destructor's own errors
  do. **`~DefaultUtfConfigT( )` lowers the flag** before it disposes the pools, and writes to `stdout` whatever is
  still queued once they are gone. Something is left only when a fatal error has skipped the teardowns
  (`framework.ipp:825-826`), and the run has failed already.
- **Below Boost 1.59,** devenv2's 1.58, Boost.Test has no fixture of a unit, and the forwarders stay as they are
  now: `#if BOOST_VERSION < 105900`, as the forwarder's own branch is (`:96-100`). devenv3's 1.63 is not built (the
  maintainer, 2026-09-30); 1.72, 1.75, 1.84 and 1.90 take the new path. The APIs it uses are read here in 1.75's
  and 1.90's headers, and the coordinator's probe ran the fixture on both
  (`http2-l0-state/logs/l8/cs20/probe/fixture-probe-run.log`, `fixture-probe-175-run.log`).

## 3. The cases, in `utf_baselib_utils`

The module is 21.76 MiB at a64 clang debug, 22,819,968 bytes by `stat`, at the empty-module floor, so the cases fit
it (`http2-l0-state/logs/l8/cs20/probe/utils-size.txt`). The T2 cases join the `BaseLib_Logging*` family of
`utf_baselib`, by name, and the T1 cases the harness's `UtfExceptionMacrosTests`, which this module holds.
- **`BaseLib_LoggingLineLoggerSwapWhileLoggingTests`** (T2): one thread logs at an enabled level in a loop while the
  test's thread pushes and pops a `LineLoggerPusher` in a loop, alternating between two loggers of the case's own,
  so that no line reaches the harness's forwarder. It passes in any build; under ThreadSanitizer it is T2's red,
  made dependable as `src/utests/AGENTS.md` asks: the logging thread reads as soon after each swap as it can, and
  waits on a lock no other thread takes. It starts once the other thread has logged its first line, and its count is
  fixed, so that the case's assertion count does not vary.
- **`BaseLib_LoggingAnEmptyLineLoggerDropsTheLineTests`** (T2): with an empty logger pushed, a line at an enabled
  level is dropped and nothing throws. It passes before and after, and pins that the emptiness test moved, not
  vanished.
- **`UtfOtherThreadsLinesStayOutOfBoostTestTests`** (T1): another thread logs debug lines while the test's thread runs
  an unwrapped check in a loop, `UTF_CHECK_NO_THROW( ... )`. A wrapped one is serialized with the forwarder at the
  parent, and would never report. The lines are kept to the hundreds, since each is printed at `test_suite` once the
  fix is in. It passes in any build; under ThreadSanitizer it is T1's red. It starts once the other thread has logged
  its first line, and its count is fixed, so that the case's assertion count does not vary.
- **`UtfDebugLineLoggerFromOtherThreadsTests`** (T1, the second forwarder): with `warningToDebugLineLogger` pushed,
  another thread logs warnings while the test's thread runs an unwrapped check in a loop. Under ThreadSanitizer it
  is this path's red at the parent. Its lines are kept to the hundreds, as T1's red's are.
- **`UtfOtherThreadsWarningFailsTheCaseTests`** (T1, the kept property): it runs its own module as a child, with
  `--run_test=UtfOtherThreadsWarningChildTests -- --is-client`, and checks that the child exits 201, Boost.Test's
  code for a failed case, and that its log names the warning as an error in that case. It writes the child's output
  into its own log, so that the pass sees a ThreadSanitizer report in the child. Each line of the child's output is
  written into the parent's log behind a prefix, and the child runs at `--log_level=error`, so that `utf_runlog.py`
  reads none of it as the parent's: its report patterns anchor at a line's start, and its case patterns match
  anywhere. The child case, skipped without
  `--is-client` as the manual cases are, logs a warning from a thread of its own, waits for it, and returns,
  so that the line is queued in its own case. It passes before and after the change, which is the point: it pins the
  property the change must keep. It is compiled where the new path is, `#if BOOST_VERSION >= 105900`, since
  devenv2's 1.58 drops a test's options after the `--`. Its skip, "requires --is-client (the child of
  `UtfOtherThreadsWarningFailsTheCaseTests`)", makes 36 manual skips in every cell.

## 4. Validation

- **Before the code's review Round 1:** `utf_baselib_utils` at gcc release, and the new cases at clang debug.
- **ThreadSanitizer red and green,** in one instrumented clang debug tree with the positive control
  `utf_baselib_basictask`, by B6's procedure (`http2-l0-state/l8/s8-3/s83-tsan.sh`):
  - each red, T2's and T1's two, at the parent, 50 runs, recording the rate at which it reports; then each green, 50
    runs, which weighs as much as that rate (`src/utests/AGENTS.md`). Each runs at `--log_level=test_suite`, as
    `s83-tsan.sh` does, so that the path to `stdout` runs while the test's thread checks;
  - **and the pass again:** S8.3's 41 modules with its control, by `s83-tsan.sh`, on the change, clean. The two
    modules which reported, `utf_baselib_http` and `utf_baselib_apps4`, among them.
- **The whole-suite gate,** gcc debug and clang release, by CS-18's procedure (`http2-l0-state/l8/cs18-gate.sh`):
  the parent, `99fa126`, built and captured fresh in a worktree of its own, against the change in the main
  worktree, by `utf_runlog.py --compare`; nothing may move but the new cases, and every module must exit as at the
  parent. The change reaches every module twice over, through `Logging.h` and `UtfMain.h`.
- **`utf_baselib_utils` run once through `utf_runlog.py --run`,** whose capture shows 18 expected cases and no
  failures.
- **Tier 1** refreshed for the new cases and the harness's members.

## 5. Records

- The S8.3 record's §7 and §9; the implementation plan's L8 bullet, whose "Next: CS-20" becomes its landed line;
  the L7 plan's line, "CS-20, the two logging races its ThreadSanitizer pass found, is next" (`:606`); design §8.3's
  "As built" line.
- **The Windows matrix** gets a CS-20 section: the harness change runs in every module there, msvc and clang, so
  each cell builds and runs the suite. Windows has no ThreadSanitizer, so the reds are Linux's alone.

## 6. Choices taken under `AGENTS.md` v2.18

| # | Choice | Reverses if |
|---|---|---|
| T2-a | `isEnabled( )` by level alone, the emptiness test under the lock, rather than an atomic flag kept beside the logger | a measurement shows that formatting a line for an empty logger costs something that matters |
| T1-a | Other threads' warnings and errors reported by a fixture of every test unit, in its teardown | a Boost.Test in use lacks `p_fixtures` or runs a unit's teardown with another unit current |
| T1-b | Other threads' other lines to `stdout` through `std::fwrite`, never `std::cout`, and only when Boost.Test's level would show them | the maintainer wants them in Boost.Test's log, delayed to the case's end; or a Boost.Test is found which leaves its stream's state alone while a check is logged below its level |
| T1-c | Below Boost 1.59 the forwarders stay as they are | devenv2 is to be ThreadSanitizer-clean |
| T1-d | The kept property pinned through a child process | a cheaper pin is found which does not need one |
| T1-e | A line too late for a teardown is written, and fails nothing | the maintainer wants it to fail the run, as a leak does through `test::outstandingRefsAtExit( )` (`Utf.h:74-86`) |
| T1-f | The queue keeps a unit's first hundred lines, and counts the rest (the review's P1) | the maintainer wants every line |
| T1-g | Each reported line prefixed "logged on another thread:" (the review's P2) | none |
| G-a | The gate's parent built fresh, as CS-18's was | a whole-suite capture of `99fa126` exists |

## 7. Owed

- The Windows section, by host.
