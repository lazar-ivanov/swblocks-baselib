# What the Windows matrix owes this work — handoff

**Date:** 2026-09-24. **For:** whoever runs the Windows matrix. **Status:** the complete list at the
end of the astra remediation and the batch that followed it.

**RUN ON WINDOWS 2026-09-24.** Items 2, 3, 6, 8, 9 and 10 are settled, item 4 is measured and its
narrowing taken at `ed0ced5`, items 1 and 5 turned into decisions — taken and done 2026-09-25 —
and item 7 was measured and closed on 2026-09-25. The run also found one product defect none of the
items named, the TLS wrapper's by-value handler, fixed at `9ca4678`. Tier 3 ran on the platform it
was built for, and its baseline was refreshed there on 2026-09-25, over 28 modules. Every result is
in `astra-remediation-owed-work.md`'s Windows rows, 4 to 5c and W1 to W9, which is where to read
them; the text below is kept as the instructions it was.

**SECTIONS A TO D RUN ON WINDOWS 2026-09-29**, at `edd921b`, which contains `5db9ae8` and `f0890bd`.
Every item is answered and settled, three of them through decisions the maintainer took on
2026-09-29: the HTTP/2 test peer's close, whose reset destroyed a response on a loaded Windows host
(`h2client2`); A6's stalled sink, whose short write raced the cap's cancel; and E2's Linux-only
count, which holds on Windows too. The gate ran on its own platform three times, tiers 1 and 2
passing throughout. Tier 3 was red on the first run for W11, W12 and one failure each of two other
modules which then passed 10 of 10; on the second - the fixed tree - for a harness race in
`h2client4`, found and fixed (W18), and one abort of `blobtransfer2`, not reproduced (W19); and on the
third, with W18 fixed, every module exited clean and one case of `utf_baselib_tasks` went unseen, not
reproduced. Every result is in `astra-remediation-owed-work.md`'s rows W10 to W20, which is where to
read them; sections A to D below are kept as the instructions they were.

**OPEN, as of 2027-01-02:** every section from "L7-D, 2026-09-30" to the end of this file. None has a result yet.

Everything here was found on Linux and **cannot be settled there**. Two of the items are things a
Linux run *provably* cannot reach — not "has not yet", but cannot. The rest are measurements this
host has no way to take.

Each item says **what to run**, **what to read**, and **what each possible answer means**, so that a
result is a decision rather than a data point. Where an item can only be answered one way, that is
said too.

---

## Start here: the state you are inheriting, and the order to work in

**The branch is `lazari2`. Nothing is pushed** — the maintainer pushes. Do not merge to it from a
lane; commit on your own branch and let the merge be deliberate.

**What Linux has already established, so that anything you find is yours and not inherited:**

| | |
|---|---|
| whole-suite G1 gate | **clean** over `9cd211c`, `gcc1520` `debug` — see `g1-gate-result-2026-09-24.md`, which also explains why it exits 1 and why that means nothing |
| tier 1 | **PASS**, C1–C13, and `selftest_inventory.py` PASS at 76 probes |
| tier 2 | **SKIP — it has never run anywhere.** It needs an x86 debug tree, which only you can make |
| tier 3 | **SKIP on Linux by design.** Its baseline speaks for `win-x86-vc143-debug`, so **your host is the only place it can run** |

**Two of the three tiers have therefore never been exercised on the platform they were built for.**
That is the largest single thing this handoff is asking for, and it is not in the numbered list
because it is not a measurement — it is the gate itself finally running.

**The order that gets the most out of the least work:**

1. **Build `win-x86-vc143-debug` first.** It answers **item 8** as a side effect — if a module is over
   the 75 MB ceiling the build fails and names it, and if it succeeds the sizes are there to record.
   It is also the tree tiers 2 and 3 both need. **Name it exactly that**, or tier 3 will refuse: the
   stamp is the basename of the `--bld` tree and the baseline says `win-x86-vc143-debug`. See §10.
2. **Run the three tiers** against that tree — `check_split.sh --bld <tree> --run`. This is the first
   time tier 2 will have run at all and the first time tier 3 will have run since its baseline was
   captured. Expect the coverage statement naming 17 uncovered modules; that is normal and §10 says
   why.
3. **Then the behavioural items, 1 through 7.** These need runs of specific cases and are
   independent of each other, so take them in whatever order suits the machine. **Item 1 needs dozens
   of iterations** because the abort case is a race — budget for that rather than concluding early.
4. **Item 5 is a decision, not a measurement**, and it is the only one here that is. Read it before
   you build anything extra.

**A build on x86 is where this project has previously been unable to compile at all**, so if step 1
fails, that is a result worth reporting immediately rather than working around — `src/utests/AGENTS.md`
carries the module-size rules and the splitting procedure.

---

## Read this first, or item 1 will mislead you

`notes/plans/issues/windows-peer-close-error-codes-record.md` opens with *"the divergence is
permanent — it is in the operating system, not in this library."* **That status line is superseded by
the section directly below it**, added 2026-09-23: the divergence the record measured was
**self-inflicted**, by this library's own `shutdown_both`. `bb53bdd` changed
`TcpSocketCommonBase::shutdownSocket( )` to `shutdown_send`, and the measurements change with it:

```
shutdown_both   the reader saw 10054 / 10053 and 0 of 16384 bytes
shutdown_send   the reader saw eof and 16384 of 16384 bytes
```

**The rule still stands** — ask `net::` predicates, never hand-compare a transport code. What was
withdrawn is the claim that Windows collapses a *clean* close into the reset spellings. Whether it
ever does is **not measured**, and several items below exist because of that.

---

## 1. N2's Windows arm — a Linux run provably cannot catch a breach

**What.** S6R.2's N2 changed the h1 driver to ask `net::isPeerClosedErrorCode( )` instead of
comparing codes by hand. That predicate admits `connection_reset` and `connection_aborted`, spellings
that occur only on Windows.

**Why Linux cannot settle it.** On Linux the two `net::` predicates admit the *identical* set; they
diverge only on a POSIX reset, which never carries the Windows spellings. So a Linux run exercises
the arm without ever discriminating it. The Linux half is fully verified; the Windows half has never
executed.

**Run.** The h1 driver's peer-close cases in `utf_baselib_httpclient7`, on `win-x64` and `win-x86`.
Because the abort case is a race, expect to need **dozens of iterations** — AGENTS.md says so and
this project has paid for it three times.

**Read.** Any case that reds intermittently there. **Suspect this rule first.**

---

## 2. The TLS peer's steps 2 and 3 — the reported code decides, not the verdict

**What.** A 2026-09-21 measurement attributed a `10054` to the platform. Step 1 (`2a4ad5f`) found
that peer was manufacturing the reset itself — it read 1024 bytes of a **1500-byte** ClientHello and
tore down over the remainder. It now reads the whole hello.

**Run.** `TcpPreHandshakeStageTls_RetryableHandshakeErrorTests` and
`..._StageRunsOncePerAttemptTests` at `--log_level=message`.

**Read — and this is the point: both cases pass either way, so the verdict tells you nothing. The
reported code is the answer.**

| code | meaning |
|---|---|
| `eof` or `asio.ssl.stream:1` | the 2026-09-21 row was that peer's own reset, and the Windows `connection_reset` arm rests on **nothing measured** |
| a persisting `10054` | it was measured after all, against a now-orderly peer |

---

## 3. `m_wasSocketShutdownForcefully`'s own red — the second thing Linux cannot reach

**What.** The teardown design's §2.3 argues that flag prevents a failure. On Linux, **dropping the
flag leaves the task clean in all 35 runs that reached the assertion** — because the h1 driver task
never performs the handshake (the establisher does), so `isExpectedException( )` takes its
`! m_isHandshakeCompleted` arm and `isExpectedSocketException( )` already lists `broken_pipe`.

**So the flag's red is reachable only on Windows, or through the h2 driver, which handshakes for
itself.** Recorded at the point of use in `initiate-close-teardown-design.md` §17, with the four
degradation controls that *were* produced on Linux.

**Run.** `Http1DriverTls_WriteInFlightCloseSkipsCloseNotifyTests` in `utf_baselib_httpclient5`, with
the flag's assignment removed, on Windows.

**Read.** A red earns the flag. A green says the flag is doing nothing on that platform either, and
§2.3's argument needs rewriting rather than re-running.

---

## 4. A1-cleartext's Windows ordering — a decision waiting on a measurement

**What.** `net::isPeerResetOnWriteErrorCode( )` treats a write's `connection_reset` as proof the
ending was a reset with no FIN before it. That holds on POSIX by the kernel's own rule —
`tcp_reset( )` writes `ECONNRESET` only from `ESTABLISHED` and `EPIPE` from `CLOSE_WAIT`, and
`tcp_fin( )` sets `SOCK_DONE`. **Winsock has no CLOSE_WAIT→EPIPE rule**, so a write's reset spelling
there cannot prove the same thing.

**The consequence is conservative, not dangerous:** a peer that half-closes and *then* aborts would
have its FIN-framed message reported as a reset rather than completed. That is a complete message
called an error — not a truncation called a success.

**A one-line narrowing exists and was deliberately NOT taken.** The reason is worth carrying: the two
candidates fail in **opposite directions**. The landed code fails conservative; the narrowed code
fails as a **truncation-reported-as-success**, the worst class on this project's list. Narrowing on
an unmeasured premise is exactly how the Windows record came to need superseding.

**Run.** A peer that sends a FIN, then aborts, with a close-delimited body in flight, on Windows.

**Read.** If the write there carries a reset spelling *after* a FIN, take the narrowing. If it does
not, leave it and record that it was measured.

---

## 5. Two new h2 cases are compiled out on Windows

`utf_baselib_h2client6/TestHttp2DriverWritePeerClose.h` is wrapped in
`#if ! defined( _WIN32 )`. The reasoning: the FIN-then-`EPIPE` ending is POSIX kernel behaviour, and
on Windows a send takes codes the read-side predicate already admitted, so the cases would be green
before *and* after and prove nothing.

**That reasoning is plausible and unverified.** Either confirm it — and record that the exclusion is
measured rather than assumed — or build the Windows-shaped equivalent. **An exclusion nobody has
checked is the same shape as a control that does not control**, which this batch hit three times.

---

## 6. A1-tls's `WSAESHUTDOWN` route

`cancelTask( )`'s `shutdown_send` makes a parked write complete `WSAESHUTDOWN` on Windows, and
`net::isPeerClosedOnWriteErrorCode( )` **refuses** it — a second route into the write handler's
`CHK_EC( )` that Linux does not have. It is still behind an external cancel, so face 2's gate covers
it, but nobody has measured that.

**Run.** `utf_baselib_httpclient5`'s two TLS cancel-close cases on Windows, and check whether the
composed-read window has the same shape under IOCP as it does under epoll — the "only two windows"
derivation is for the cleartext policy on POSIX.

---

## 7. The TLS spelling of a *write's* reset

Owed since the teardown design's §13.9 and still owed. The lane measured the TLS spelling of a
write's **cancel** (`operation_aborted`, passed through the engine unchanged, confirming asio's
`map_error_code( )` touches only `eof`). **No arrangement on this host produces a write's reset under
TLS.**

**Measured on Windows 2026-09-25, and closed:** `connection_reset`, `system:10054`, passed through the
engine unchanged, 5 of 5 on `win-x64-vc143-debug` - see `astra-remediation-owed-work.md` W8.

---

## 8. x86 debug object sizes for `utf_baselib_httpclient4`, `5` and `6`

**Unmeasured and unrecorded in `notes/` for all three.** `win-x86-*-debug` is the platform the 40 MB
target is calibrated on and the only one that **fails the build** at the 75 MB ceiling.

Current a64 clang debug: `httpclient4` **49.0 MB**, `httpclient5` **47.4**, `httpclient6` **42.4**.

`httpclient6` is 2.4 MB over the 40 MB target, accepted 2026-09-24 with a recorded reason — no
under-target home exists for a session-level case needing a peer, and a sibling pays the ~21 MB TU
floor again for no change in peak. **The deciding number is the family peak, `httpclient4`, not
`httpclient6`:** if 6 were near 75 on x86, 4 and 5 would already be over.

**Also note** `x86` `release` is governed by peak memory in the *optimizer*, not object size — its
release object is *smaller* than its debug object — so no figure here speaks to it. The only check is
whether that combination builds.

---

## 9. A byte-order mark in any file you add will red the gate

**Added 2026-09-24, and it is the one item here that a Windows *agent* can cause rather than measure.**

`utf_inventory.py`'s `read_lines` opens files as `utf-8`, not `utf-8-sig`. A UTF-8 **BOM** is not
whitespace, so the licence block at the top of a file stops being recognised as a comment — and
**C11 is the only invariant that reads line 1.** Measured: a new `Main.cpp` saved UTF-8-with-BOM
reports `C11 file-scope text ADDED: <BOM>/*`; strip the BOM and it passes.

**This is invisible to every control in the repository, because no file in the tree has a BOM.** It
was found by a reviewer constructing one deliberately.

**FIXED 2026-09-24 at `c35b7e0`** — `read_lines` now opens `utf-8-sig`, so the BOM is stripped and the
licence block is recognised again. **This item is closed**; you no longer need to police your editor.
It is kept because the symptom is baffling on an older checkout, and because it is still the shape to
suspect if a file you merely *saved* reds tier 1.

---

## 10. The gate changed under you on 2026-09-24 — read this before running anything

Everything above was written before a day of work on the verification tooling. Four things are new,
and the first one will look like a broken gate if you do not expect it.

**Tier 3 now refuses to compare across platforms, and Windows is the platform it speaks for.**
`runlog.json` was always a `win-x86-vc143-debug` capture and nothing recorded that; it now carries
`__platform__`, and `utf_runlog.py --compare` **refuses** — exit **3**, rendered by `check_split.sh`
as `SKIP` with the reason named — when the baseline's stamp does not match the tree. On Linux that is
why tier 3 now skips. **On your host it should match and tier 3 should actually run, for the first
time in this project's history on any machine but yours.**

**So the first thing to check is your tree's name.** The stamp is the basename of the `--bld` tree,
and the baseline says exactly `win-x86-vc143-debug`. If your tree is named anything else — a
different toolchain version, a different arch — **tier 3 will refuse and it will not be a defect**.
Nobody has been able to verify your tree's name from here, and it is the one thing that decides
whether tier 3 works for you.

**The unstable list is stamped too, and now carries provenance.** `nondeterministic.json` became an
object: `__platform__`, `unstable` (the ten names a derivation produces), and **`observed`** — names
added from a single sighting rather than from a pair of captures, which a refresh can no longer drop.
There is one, `IO_SimpleConnectAndTransmitDataMessageDispatcherOutgoingTests`, added at `77ef537`
after re-running the binary gave 8199 then 8194. **If you re-derive the list, merge it with what is
there; never let it replace.** A bare array is still read, so an old list is not an error.

**Tier 1 grew from C1–C10 to C1–C13**, and now folds the enclosing `#if` stack into C6's and C11's
identity. Two consequences for you: a helper or a file-scope span that moves under a *different*
preprocessor condition reports `GUARD STACK CHANGED` rather than a loss, and **the condition is
compared as written**, so re-spelling `#if ! defined( X )` as `#ifndef X` reports. That is deliberate.
It also now reads `src/utests/include/`, which no invariant used to.

**Exit code 3 is not reserved, and you will meet all three.** `utf_runlog.py --compare` returns 3 for
a platform refusal; `utf_inventory.py` returns 3 for a PARSE PROBLEM, which `check_split.sh` renders
as a tier-1 **FAIL**; and `build-slot.sh` exits 3 when free disk is below its floor. If you wrap a
tier-3 run in the slot and switch on 3, **a disk stop renders as a platform skip and the gate reads
GREEN.** Nothing does that today. Distinguish them by the printed reason, not the code.

**One thing genuinely unmeasured, and it is yours to settle.** `check_split.sh` extracts the refusal
reason with `sed`, and on a Windows checkout a `\r` would survive into the SKIP line. Cosmetic if it
happens, but nobody has run `check_split.sh` on Windows at all, so the rendering of the three new
states there is unverified in general — not only the carriage return.

## Traps this batch paid for, which apply to any run

- **A running process is not a progressing process.** Check the log's mtime moving, the phase files
  appearing, the binary under execution changing — not that a PID exists.
- **`pgrep -f PATTERN` matches the watcher's own command line**, because `bash -c` carries the whole
  script as its argv. Write `[g]1-gate.sh`, not `g1-gate.sh`.
- **Bound every module invocation with `timeout` and treat `rc=124` as a result.** A hang sends no
  completion notification, which is exactly when a watcher is needed. One hang cost twenty minutes of
  an invisible build slot here.
- **Boost.Test refuses an unrecognised `--` argument outright.** A batch that looked 5-of-5 red was
  an argument error. Driver logging needs `-- --bl-logging-level=6`, and the `--` is not optional.
- **A control adjacent to the risk is not a control.** Three times in this batch an instrument
  measured something one step to the side of what it claimed: a seam subject to the race it measured,
  a relocation control that moved a helper rather than a file, a probe whose cut window started
  inside a namespace.

---

## What to do with the results

Each item above names what its answers mean. Record them where the reasoning lives — the file each
item cites — and update `astra-remediation-owed-work.md`'s Windows table, which is the single place a
reader is told to look for what is left.

**If a run reds something not on this list**, that is more valuable than anything on it. Everything
here is a known unknown.

---

## Astra's second review, 2026-09-27 — what CS-1 to CS-3 owe Windows

**Added 2026-09-27.** The decisions and the change-sets are in `astra-second-review-decisions.md`:
§3 for each decision, §9 for those taken during the run, and §10 for how each change-set landed.
**Run only from a tip the maintainer has pushed** that contains the merge commits named here, and
record the tip in the result.

**What Linux established:**
- **CS-3**, merged at `f48acd2`: gated green, 24 of 24, clang release and gcc debug.
- **CS-1**, merged at `a04f29c`: gated green, 18 of 18, on the same two combinations.
- **CS-2**, merged at `bc431f2`: gated green, 18 of 18, on the same two combinations.
- Every red was deterministic, and tier 1 passes after each re-capture.

**What Linux cannot settle:**

- **A1. D1 — how a TLS ending is classified.** Run `utf_baselib_httpclient8`, four cases. The red
  case's peer ends its transport with no close_notify, and the case asserts that the request fails.
  - The control asserts that a close_notify completes the body.
  - Three cases also assert the ending the peer's script records, `client-ended:asio.misc:2`: it saw
    our end of stream.
  - AGENTS.md's networking rule applies. On Windows a peer's close can arrive as `connection_reset` or
    `connection_aborted`. So if the recorded ending is spelled differently while the request's verdict
    holds, that is a spelling to record, not a D1 regression.
  - If the verdict itself differs — a truncated body reported complete — that is D1 failing on
    Windows. Report it at once.
- **A2. The A1-tls gates, re-pinned** (`TestHttp1DriverTlsCancelClose.h` in `…5`). The three cases'
  peer now seals a close_notify and answers our FIN with it, so the ending is clean and only the
  gates stop a cut-short body completing.
  - Run `…5` whole.
  - A red here is the peer-close divergence meeting the re-pin's exchange. Read the peer's recorded
    ending before concluding anything.
- **A3. D2 — the first I/O on every HTTP/1.1 connection.**
  - The first read now starts inside `onStartConnection( )`, an accounted strand handler, and a
    request's first write can no longer overlap it.
  - A cancel before the start now ends the connection with our own orderly close — over TLS, a
    close_notify exchange.
  - Run `utf_baselib_httpclient11` and `…12`, D2's cases, then `…7` (A4's route) and `…3`, which
    start drivers throughout. **Each case is deterministic on Linux.** A Windows red is therefore a
    platform difference in the start's ordering or in the close exchange, and worth reporting as found.
- **A4. x86 debug sizes of the new modules.** The 75 MB ceiling is enforced on `win-x86-*-debug`.
  Record each size; a module over the 40 MB target carries its reason in its `Main.cpp` already.
  Estimates, from a64 clang debug and `…7`'s ratio:

  | Module | a64 clang debug | x86 estimate |
  |---|---|---|
  | `utf_baselib_httpclient8` | 36.8 MB | about 41 MB |
  | `utf_baselib_httpclient11` | 32.4 MB | not estimated |
  | `utf_baselib_httpclient12` | 35.6 MB | about 39.7 MB |
  | `utf_baselib_h2client8` | 35.4 MB | about 39 MB |

  The a64 figures here are MB of 10^6 bytes, not the 2^20 which `utf_objsize.py`, the size gate and
  `src/utests/AGENTS.md` use, in which each reads about 4.6% lower: `…8`'s 36,844,520 bytes are
  35.1 MB. The estimates are unaffected: each scales by `…7`'s ratio, whose a64 figure, 34.1, is
  10^6 too, so that unit cancels.

  `…5` grew 9,088 bytes with the re-pin, and was already over the target.
- **A5. CS-3's `utf_baselib_h2client8`.** Run it whole, five cases. Nothing in it is expected to
  differ on Windows: D6 and D7 are boundary inputs, and the two DATA-block cases run a driver against
  a scripted peer. Run it because it is new.

- **A6. CS-2, merged at `bc431f2`.**
  - **Run `utf_baselib_httpclient9` whole.**
    - E2 asserts `establishmentTimeouts == 2` on Linux only. Its other assertions on Windows are
      derived, not run. On Linux the full-queue drop it relies on assumes `tcp_abort_on_overflow = 0`,
      and Winsock resets a full queue instead, which is why the count is Linux-only. On Windows the
      case must still fail with the establishment's chained cause.
    - D3's stalled-sink case rests on two premises: socket buffers far smaller than 64 MiB, and the
      client's socket closing with unread data, so the peer's blocked write is released by a RST. On
      Linux the peer wrote 84 of its 1,024 chunks. Record what Windows does. A green with a different
      count is a result; a hang in the peer's write is a finding.
  - **Run `…10` whole.**
  - **Record both modules' x86 debug sizes:** 39.8 and 46.6 MB at a64 clang debug. Both carry their
    reason already. `…10`'s x86 size is the one most likely to be large.

---

## Astra's second review, continued, 2026-09-28 — what CS-4 to CS-6 owe Windows

**Added 2026-09-28.** The decisions are in `astra-second-review-decisions.md` §11, and how each
change-set landed is in §10. CS-6's two design notes say what Windows must measure:
`astra2-cs6-tls-shutdown-after-truncation-design.md` and `astra2-cs6-lost-forced-cancel-design.md`,
whose §6 has the list. **Run only from a tip the maintainer has pushed** that contains `f2baa2f`, and
record the tip in the result.

**What Linux established:**
- **CS-5** is merged at `31e6365`, **CS-4** at `988544a` and **CS-6** at `f2baa2f`.
- **One whole-suite gate covers all three: green on `0f6f05d`.** It ran all 58 modules in clang
  release and gcc debug. The two exceptions are explained in the decision record §10:
  - `utf_baselib_jni`'s pre-existing teardown exit, after all 11 of its cases passed;
  - `utf_baselib_plugin`, which is a library, not an executable.
- **CS-6 changed transport teardown**, so `AGENTS.md`'s networking rule applies to every item below.

**What Linux cannot settle:**

- **B1. I13, the forced cancel's `SO_LINGER` write, now deleted.** Run `utf_baselib_tasks3`'s
  `Tcp_ForcedCancel*` cases. Windows has no ThreadSanitizer, so these cases stand in for I13's TSan
  evidence.
- **B2. I2 on IOCP: a truncated TLS stream's shutdown does not wait for the close_notify.**
  - **The cases:**
    - `tasks3`'s `TlsShutdown_ATruncationDoesNotWaitForTheCloseNotifyTests`;
    - `utf_baselib_httpclient13`'s `Http1DriverTls_*` and both `SimpleHttpTls_*`;
    - `utf_baselib_h2client9`'s `Http2DriverTls_*`.
  - **The hang is epoll-specific (INFERRED)**, so on IOCP a case may already be green before the fix
    (`a5d9d9a`). After it, every one must be green.
- **B3. `WSARecv` after the peer's FIN and then a reset: does the read get the reset?** On Linux it
  gets end of stream, and the error is left pending. If it gets the reset,
  `TlsShutdown_ATruncationThenACloseEndsCleanTests` is the red on Windows.
- **B4. D-L3-1's gap on IOCP.** `CancelIoEx` reaps only outstanding I/O (INFERRED). Measure `tasks3`'s
  reds — W1 stranded, W1 plain, W2 stranded — before and after the fix.
- **B5. (c)'s premise: `shutdown( SD_RECEIVE )`.**
  - Does a `WSARecv` started after it complete at once, and with which code? `WSAESHUTDOWN` is the
    documented one, NOT VERIFIED.
  - Does one already outstanding complete?
- **B6. (c)'s effect on the peer.**
  - A peer which sends after our receive shutdown is reset. On Linux that holds once our FIN is out,
    and Windows is expected to reset it always.
  - Record which code the cancelled handshake fails with: end of stream, `WSAESHUTDOWN` or
    `WSAECONNRESET`. Only end of stream reaches the retry path, so the retry guard's red there must
    come from the orderly-close peer.
- **B7. The four (a2) reds and the HTTP/2 application-phase characterization,** in `tasks3`,
  `utf_baselib_h2client10` and `utf_baselib_http3`.
  - Their logic is platform-independent, and their transport codes are not.
  - Check that `http3`'s response-timer case's 1 MB write stays blocked on Windows, as it does on
    Linux.
- **B8. D2, the SimpleHttpTask handshake timer:** `http3`'s red and its two controls. Expected
  platform-independent.
- **B9. D3, the per-endpoint connect loop, on IOCP (`ConnectEx`).**
  - Run the non-TSan red in `utf_baselib_tasks4`: a cancel during a multi-address connect ends at
    once.
  - Run the loop's ordinary cases: endpoints tried in order, the last error when none connects, and
    the proxy tunnel's connect through the same helper.
  - The socket closed and re-opened for each endpoint must re-associate with the IOCP. asio's open
    does that; verify it.
- **B10. Does a full accept queue drop a SYN on Windows, or reset it?** D3's prompt-cancel red
  depends on it. If Windows resets, that red is Linux-only, and the case should say so.
- **B11. D-A's `TcpConnectOpenFailure_*` cases in `tasks4` skip on Windows.** Nothing can make the
  open fail there without a seam. Record the skip, and nothing more.
- **B12. I6 off Linux.** `utf_baselib_h2client`'s `H2Connect_SilentProxyHitsTheConnectDeadlineTests`
  is the first MSVC check of CS-4's premise: editing the exception in place reaches the recorded
  failure, because a rethrown copy shares boost::exception's error-info container.
- **B13. Run the six new modules whole:** `tasks3`, `tasks4`, `http3`, `httpclient13`, `h2client9` and
  `h2client10`.
- **B14. x86 debug sizes.** The 75 MB ceiling is enforced on `win-x86-*-debug`. Every new module
  records its size and reason in its `Main.cpp` (D-B).

  | Module | a64 clang debug | x86 estimate |
  |---|---|---|
  | `utf_baselib_tasks3` | 36.9 MB | about 41–43 MB |
  | `utf_baselib_tasks4` | 31.9 MB | about 35–37 MB |
  | `utf_baselib_http3` | 36.1 MB | about 40–42 MB |
  | `utf_baselib_httpclient13` | 36.9 MB | about 41–43 MB |
  | `utf_baselib_h2client9` | 37.5 MB | about 42–44 MB |
  | `utf_baselib_h2client10` | 37.6 MB | about 42–44 MB |
  | `utf_baselib_httpclient9` | 40.1 MB, over the target since CS-4 | not estimated |
  | `utf_baselib_httpclient5`, `…10` | as CS-5 left them | not estimated |

  The a64 figures here are MB of 10^6 bytes, except `…9`'s, which is already 2^20 (42,023,512
  bytes) - the unit `utf_objsize.py`, the size gate and `src/utests/AGENTS.md` use. In it the others
  read about 4.6% lower: `…13` is 36,931,648 bytes at `d13859c`, 35.2 MB. The estimates scale by
  1.11 to 1.17, and only the upper ratio is measured in one unit: row 5c of
  `astra-remediation-owed-work.md` measures 1.13 to 1.17, while 1.11 is `…7`'s x86 figure over its
  10^6 a64 one. In one unit, 1.13 to 1.17 puts `…13` at about 40 to 41 MB.

  *(2026-09-29, CS-9: each of these modules' `Main.cpp` now records its size in 2^20 bytes, with row
  5c's ratio. `tasks3` 35.2 MB, about 40–41 MB on x86; `tasks4` 30.4 MB at `8866065`, about 34–36;
  `http3` 34.4, about 39–40; `httpclient13` 35.2, about 40–41; `h2client9` 35.7, about 40–42;
  `h2client10` 35.9, about 41–42. Bytes and sources: `logs/astra4/cs9/sizes-units.txt`.)*
  *(Measured on Windows the same day, `win-x86-vc143-debug` and `ccl16`:
  - `tasks3` 44.0 and 43.8 MB;
  - `httpclient13` 42.8 and 42.9;
  - `http3` 41.8 and 42.2;
  - `h2client9` 41.3 and 41.4;
  - `h2client10` 41.4 and 41.6.

  None is above 45 MB, so D-B stands. The ratio ran 1.15 to 1.25, above row 5c's. The `Main.cpp`
  notes now carry the measured figures.)*

  **If any module measures above about 45 MB,** the maintainer's D-B reverses for the splittable
  ones: `tasks3`, `httpclient13` and `http3`. Report it.

---

## Astra's third review, 2026-09-28 — what CS-7 owes Windows

**Run only from a tip the maintainer has pushed** that contains `605b7d9`, CS-7's merge, and record the
tip in the result. The decisions are in `astra-third-review-decisions.md`.

**What Linux established:**
- CS-7 is merged at `605b7d9`, and its tier-1 refresh is `083898d`.
- It is gated green on `083898d`: clang release and gcc debug over the seven modules whose objects
  include `HttpClientRequestTask.h` (`utf_baselib_httpclient`, `…4`, `…5`, `…6`, `…8`, `…9` and
  `…10`), 14 of 14.
- Its reds were deterministic, and its ThreadSanitizer pair was red in 50 of 50 runs and green after.
- CS-8, merged at `28f7026`, is text only and owes Windows nothing.

- **C1. T01, the status pair frozen at completion:** run `utf_baselib_httpclient`'s
  `HttpClientRequestTask_ACloseAfterTheFailureChangesNoStatusTests` and
  `HttpClientRequestTask_ACloseInTheFailuresBatchStillSetsTheStatusTests` once. Both are
  deterministic, and they are all of CS-7 that Windows can run: its ThreadSanitizer pair is
  Linux-only. CS-7 changes no transport error handling.
- **C2. `utf_baselib_httpclient`'s x86 debug size.** Record it. CS-7 added 95,056 bytes at a64 clang
  debug, to 36,786,320 - 35.1 MB as `utf_objsize.py` counts - which is about 39.6 to 41 MB on x86 by
  the ratio row 5c measured: inferred, not measured. Its reason is in its `Main.cpp`.

---

## Astra's fourth review, 2026-09-29 — what CS-9 owes Windows

**Run only from a tip the maintainer has pushed** that contains CS-9's merge, and record the tip in the
result. CS-9's merge is `5db9ae8`, and its Linux gate is green on `bb8d320`. The decision is D1 of
`astra-fourth-review-decisions.md`, shape (a″), and the mechanism is in
`astra4-cs9-negotiated-publication-design.md`, agreed.

**What CS-9 changed:** the HTTP client's connection publishes its negotiated protocol itself.
`ClientConnectionTaskBaseT::continueAfterConnected( )` writes the value once, then sets an atomic flag,
and both getters - the base's and the HTTP/2 driver's - read the flag first: `Unknown` with no
identifier until it is set, the settled value from then on. **It changes no transport error handling.**

**What Linux established** (lane 1, clang debug; the orchestrator's gate added clang release and gcc
debug over the 22 affected modules, green 44 of 44 on `bb8d320`):
- The getter case's red was deterministic, and it is green after the fix.
- The race it closes was red under ThreadSanitizer in 102 of 102 runs of the committed reader, and in
  none of 50 after the fix, with the positive control reporting in both trees.
- The three request cases were green on both sides of the fix, and `utf_baselib_h2client11` ran 50
  times clean.
- The driver and contract modules the lane may build - `utf_baselib_h2client`, `…2`, `…3` and
  `utf_baselib_httpclient` - are green at clang debug: 12, 14, 3 and 78 cases.
- `ClientConnection.h`'s comment edit is preprocess-identical, so it changes no object on any platform.

**What Linux cannot settle:**

- **D1. Run `utf_baselib_h2client11` whole.** Its five cases, and what each means on Windows:
  - `NegotiatedPublication_AValueWrittenButNotPublishedIsNotReadTests` - the contract. One thread, a
    pure input, no I/O: it is expected green anywhere. It is the one case which separates the decided
    shape from the withdrawn (a′), since it reads the published value from a driver still `Connecting`.
  - `NegotiatedPublication_ACancelDuringAHeldHandshakeReportsUnknownTests` - U01's own route. Its
    handshake is held by a listener which never accepts, as `utf_baselib_h2client10`'s connect-deadline
    reds hold one (B7), so it rests on two things this host has not measured:
    - the connect completing from the listener's backlog before any accept, as it does on Linux - the
      same arrangement as those reds;
    - the driver's cancel ending a held TLS handshake on IOCP, which is B4 to B6.

    It asserts the request's own cancel and its `Unknown` value, which are platform-independent. Its
    slot comes back only from the driver's terminal, so if the driver's cancel does not end the held
    handshake, neither the release nor the stop arrives: the case waits 30 s for each and then waits
    without a bound for the driver task, which only the driver's own 60 s connect deadline, re-issuing
    the cancel (CS-6's (a2)), can end. It then fails first on "the request did not give its one slot
    back exactly once", with "released no" and "driver stopped no" in its description - read B4
    first. If it hangs instead, the re-issued cancel did not end the handshake either. Every case here
    which cancels its driver ends in such a wait, so a hang in any of them points the same way: B4
    before the handshake, B7 after it.
  - `NegotiatedPublication_ACancelAfterTheHandshakeReportsH2Tests` - rests on the driver's
    application-phase cancel, which B7 characterizes in `utf_baselib_h2client10`.
  - `NegotiatedPublication_AFallbackToHttp11ReportsHttp11Tests` - the http/1.1 fallback, with a stub
    driver which keeps the stream. Expected platform-independent.
  - `NegotiatedPublication_AReaderOffTheStrandSeesTheSettledValueTests` - on Windows only a functional
    check. It passes on both sides of the fix by design; its verdict is ThreadSanitizer's, which this
    host lacks.
- **D2. `utf_baselib_h2client11`'s x86 debug size.** Record it. It is 39,802,696 bytes at a64 clang
  debug at CS-9's merge, and 39,802,744 after CS-10's (`f0890bd`) - 38.0 MB either way, as
  `utf_objsize.py` counts - which is about 43 to 44 MB on x86 by the ratio row 5c
  measured, 1.13 to 1.17: inferred, not measured. That is over the 40 MB target and under the 75 MB
  ceiling, and its reason is in its `Main.cpp`: the HTTP/2 driver over the stranded TLS policy, which
  every case instantiates.
- **D3. Whether it builds at x86 `ccl16` release.** Object size does not govern that combination, so
  the size above says nothing about it (`src/utests/AGENTS.md`, "The x86 release caveat"). The only
  check is the build.

## L7-D, 2026-09-30 — what the HTTP/2 fingerprint owes Windows

**Run only from a tip the maintainer has pushed** that contains L7-D's merge, and record the tip in
the result. L7-D's merge is `5fcb700`, and its tier-1 refresh is `e514fe2`.

**What L7-D changed:**
- It added `http2/Fingerprint.h`, which is pure computation over bytes, with no socket and no
  OpenSSL.
- It added a new module for its ten cases, `utf_baselib_h2core2`.
- It edited comments in `http2/FrameCodec.h` and `http2/Session.h`, line for line.

**What Linux established:**
- The gate is green: `utf_baselib_h2core2` at clang release and gcc debug, 10 cases each, and 50 runs
  clean at clang debug.
- The comment edits change no object. `utf_baselib_h2core`, rebuilt after the merge, is byte-identical
  at gcc debug and at clang release. So no other module needs a Windows run for them.

**What Linux cannot settle:**
- **E1. Run `utf_baselib_h2core2` whole.** Its cases are pure inputs, so they are expected green on
  every flavor.
- **E2. Its x86 debug size.** Record it. It is 24,009,840 bytes (22.9 MB) at a64 clang debug. That is
  about 26.3 to 28.6 MB on x86 by the measured 1.15 to 1.25 ratio: inferred, not measured.
- **E3. Whether it builds at x86 `ccl16` release.** As D3 above, only the build can tell.

## L7-C, 2026-09-30 — what the browser profile loader owes Windows

**Run only from a tip the maintainer has pushed** that contains L7-C's merge, and record the tip in
the result. L7-C's merge is `05b6ab6`, and its tier-1 refresh is `79d3d3d`.

**What L7-C changed:** three new headers:
- `crypto/TlsNameRules.h`;
- `httpclient/BrowserProfiles.h`;
- `httpclient/BrowserProfile.h`.

Only `utf_baselib_h2profiles` includes them, and it gained 16 cases. No existing header includes them
yet. L7-B's part 2 will make `crypto/CryptoBase.h` include the first. *(2026-12-21: it did; see "L7-B
part 2" below.)* *(2026-12-22: the TLS isolation moved all three to `httpclient/impersonation/`, and
`CryptoBase.h` includes none of them; see "The TLS isolation" below.)*

**What Linux established:**
- The gate is green: `utf_baselib_h2profiles` at clang release and gcc debug.
- 50 runs are clean at clang debug, and 10 of 10 negative controls are caught.

**What Linux cannot settle:**
- **F1. Run `utf_baselib_h2profiles` whole.** MSVC and clang-cl compile the new headers here for the
  first time.
  - `TlsNameRules_AgreesWithTheLinkedOpenSslTests` compares the rule with the linked OpenSSL's own
    classification of every suite it knows. Against the same 3.5.4 it is expected green.
  - A failure there means the Windows dist's OpenSSL is configured differently. Report which suites
    differ.
- **F2. Its x86 debug size.** Record it. It is 28,142,808 bytes (26.839 MB) at a64 clang debug. That is
  about 30.9 to 33.5 MB on x86 by the measured 1.15 to 1.25 ratio: inferred, not measured. Either way
  it is under the 40 MB target.
- **F3. Whether it builds at x86 `ccl16` release.** As D3 above, only the build can tell.

## L7-A, 2026-09-30 — what the capture tool owes Windows

**Run only from a tip the maintainer has pushed** that contains L7-A's merge, `0219b6b`, and record the
tip in the result.

**What L7-A changed:** `scripts/impersonation/capture.py` and its README. It is a standard-library
Python tool the maintainer runs on capture day, on Windows and on a Mac, with its tests in
`scripts/tests/test_impersonation_capture_unit.py` and `…_functional.py`. It touches nothing the C++
matrix builds.

**What Linux established:** the whole Python suite on the integrated tree, 749 passed, 2 skipped (the
Windows-only `debug_harness` cases). The two impersonation files hold 135 unit and 21 functional
cases, over loopback only.

**What Linux cannot settle:**
- **G1. Run the two impersonation test files on Windows**, through the procedure in
  `scripts/devenv7/AGENTS.md`, "Python Test Suite on Windows". Two code paths exist only there and are
  untested:
  - the CLI test's `CTRL_BREAK_EVENT` branch;
  - the tool's `SO_LINGER` packing.

  Record the result per file. A failure there is a capture-day failure found early.
  *Since 2026-12-20 no capture day is planned (D-L7-1, revised): the tool is kept as the diagnostic for
  a misbehaving profile, so this run still matters.*

## CS-11, 2026-12-21 — what the HPACK insertion cap owes Windows

**Run only from a tip the maintainer has pushed** that contains CS-11's commit, and record the tip in
the result.

**What CS-11 changed** (`cs11-hpack-block-insertion-cap-design.md`):
- `http2/HpackDecoder.h` caps what one header block may insert into the dynamic table - beyond the
  larger of the decoded bound and twice the table's capacity the connection ends with
  `ENHANCE_YOUR_CALM` - and builds no field past the decoded bound that it would drop. Comments in
  `Fingerprint.h`, `Globals.h` and `HpackDynamicTable.h` changed with it.
- `data/DataModelObjectDefs.h` includes `core/Utils.h` (Decision 3), guarded by a compile-only
  translation unit in `utf_baselib_data`; `httpclient/BrowserProfiles.h` drops its workaround include.
- `utf_baselib_h2core2` gains nine cases, `TestHpackBlockBounds.h`, and a second translation unit,
  `AllocationCounter.cpp`, which replaces the scalar `operator new( std::size_t )` and
  `operator delete( void* )` to count what one thread requests.
- `utf_baselib_h2client4/TestConnectionPool.h:2547`: `H2Pool_ADrainingAtBirthOriginIsBoundedTests`
  checks each task before it sets the task's state. That is the fold for gcc 15's release build, which
  CS-11's matrix found broken at the parent. The case counts 18 assertions where it counted 15, and
  nothing else in the module changed.

**What Linux established**, at a64 on the unit's tree before its commit:
- The whole-suite gate is green at gcc debug and clang release against the parent. Its only differences
  are the nine new cases and, at clang release, the parent's own `Tasks_SimpleTimerTests` failure from a
  clock step of this VM, which passed in the parent's second capture and passes here.
- The 44 modules that include a header the unit changes are green at clang debug and gcc release;
  `utf_baselib_jni`'s exit 200 at teardown is the one exception, as at the parent.
- 50 runs of `utf_baselib_h2core2` are clean at clang debug, with
  `HpackBlockBounds_DroppedFieldsAreNotBuiltTests` run, not skipped, in every one.
- Each red case is red against the unfixed code and green after it, at clang debug.
- A pre-existing gcc release build break in `utf_baselib_h2client4`'s pool test, reproduced at the
  parent, is folded into the unit; that module is green in all four cells.

**What Linux cannot settle:**
- **H1. Run `utf_baselib_h2core2` whole**, and record per flavor whether
  `HpackBlockBounds_DroppedFieldsAreNotBuiltTests` RAN or is listed under SKIPPED CASES. MSVC compiles
  at C++14, where its STL frees through the sized `operator delete( void*, std::size_t )`; the case
  relies on the CRT's default of that operator forwarding to the replaced unsized one, which is
  INFERRED. If the case fails, or the module does not link, record the output and stop: that is the
  trigger for the design note's candidate 2 (§5.3), not something to work around.
- **H2. `HpackBlockBounds_EnormousCapacityTests` on x86.** §2.1's doubling saturates rather than wrap,
  which is a 32-bit concern: on x86 the case's capacity is 2^31, where a doubling that wrapped would
  refuse the first insertion. Record its result there.
- **H3. Decision 3's guard builds.** `utf_baselib_data` must compile on every flavor. Under cl.exe
  without `/permissive-`, and under clang-cl below C++20, the guard is inert - a template's member
  bodies are parsed only when one is instantiated - so it needs only to build there.
- **H4. `utf_baselib_h2core2`'s x86 debug size.** Record it, and `AllocationCounter.obj`'s beside it.
  It is 24,529,640 bytes (23.4 MB) at a64 clang debug, about 26.9 to 29.2 MB on x86 by the measured
  1.15 to 1.25 ratio: inferred, not measured.
- **H5. Whether it builds at x86 `ccl16` release.** As D3 above, only the build can tell.

## The shared HTTP/2 error raiser, 2026-12-21 — what it owes Windows

**Run only from a tip the maintainer has pushed** that contains the unit's commit, and record the tip
in the result.

**What the unit changed** (`http2-error-raiser-consolidation-record.md`, "As built"):
- `http2/Globals.h` gains the shared raisers of an RFC 9113 section 7 error. The raisers in
  `FrameCodec.h`, `FlowControlWindow.h`, `StreamStateMachine.h` and `Session.h` forward to them, and
  so does the HPACK cap in `HpackDecoder.h`, which no longer includes `FrameCodec.h`. Every message is
  byte-identical. A comment in `Fingerprint.h` changed with it.
- `utf_baselib_h2core2` gains two cases, `TestHttp2ErrorRaisers.h`. They pin each raiser's exact
  message, its error code, and its stream identifier or the absence of one.

**What Linux established**, at a64 on the unit's tree before its commit:
- Both new cases are green on the parent's raisers and after the change, at clang debug. The run on the
  parent's raisers predates the stream case's array growing from four octets to five, which changes no path
  the case takes.
- Each header the unit touched compiles on its own, at clang debug.
- The whole-suite gate is green at gcc debug and clang release against the parent, except for
  `utf_baselib_jni`'s exit 200 at teardown, as at the parent. Its only differences are the two new
  cases.
- The 19 modules that include a header the unit changes are green at clang debug and gcc release.

**What Linux cannot settle:**
- **R1. Run the 19 modules that include a header the unit changes**, on every flavor:
  `utf_baselib_h2client` and `h2client2` to `h2client11`, `utf_baselib_h2core` and `h2core2`, and
  `utf_baselib_httpclient`, `httpclient4`, `5`, `6`, `9` and `10`. Nothing in the unit is
  platform-specific, so every case is expected green. If either new case fails, record its output: a
  message that differs on one flavor is a finding.
- **R2. H4 and H5 above, measured from a tip that contains this unit, include its two cases.**
  `utf_baselib_h2core2`'s main object is now 24,649,768 bytes (23.5 MB) at a64 clang debug, which is
  about 27.0 to 29.4 MB on x86 by the same ratio: inferred, not measured.

## The ASCII fold, 2026-12-21 — what `str::ascii` owes Windows

**Run only from a tip the maintainer has pushed** that contains the unit's commit, and record the
tip in the result.

**What the unit changed** (`ascii-fold-consolidation-record.md`, "As built"):
- `core/StringUtils.h` gains `str::ascii`: `to_lower_copy` for a char and for a string, `is_ws` and
  `trim_ws_copy`, four `inline` functions. Every translation unit compiles that header.
- Twelve headers drop their private copies of the fold and the trim, and eleven of them call
  `str::ascii` instead: `httpclient/BrowserProfiles.h`'s copy had no caller. Three of the twelve,
  `http/HeaderList.h`, `http2/HpackEncoder.h` and `crypto/TlsNameRules.h`, now include
  `core/StringUtils.h`. Behaviour is unchanged.
- `utf_baselib_utils` gains two cases, `TestStringUtilsAscii.h`. One runs under a hostile `ctype`
  facet built the way `utf_baselib_httpclient`'s and `utf_baselib2`'s locale cases build theirs.

**What Linux established**, at a64 on the unit's tree before its commit:
- Both new cases are green at clang debug (libc++) and at gcc release (libstdc++). The hostile
  facet's negative control holds on both: `str::to_lower_copy` and `str::trim_copy` are perturbed,
  and `str::ascii` is not.
- Each header the unit touched compiles on its own, at clang debug.
- The whole suite at gcc debug, against the parent, differs only in the two new cases, and in two
  assertion counts that vary from run to run at the parents too. The whole suite at clang debug is
  green, except for `utf_baselib_jni`'s exit 200 at teardown, as at the parent.
- Not run, by the maintainer's decision for this change only: the whole suite at clang release and at
  gcc release. A1's release flavors are the first to run it optimized. Every module that includes one
  of the twelve headers did compile at gcc release, with no error or warning.

**What Linux cannot settle:**
- **A1. Run the whole suite on every flavor.** `core/StringUtils.h` reaches every translation unit.
  Four cases are the ones to watch: the three locale cases, `StringUtilsAscii_LocaleIndependenceTests`,
  `Http1Codec_LocaleIndependenceTests` and `Uri_LocaleIndependenceTests`, and
  `StringUtilsAscii_FoldAndTrimTests` beside them. MSVC's standard library is the third whose
  `ctype` the facet meets. If a negative control fails there, the facet does not bite on that
  library: record the output, because that is a fact about the library, not a defect of
  `str::ascii`. *Kept whole by the maintainer on 2026-12-21, although later units define "affected"
  by behaviour.*
- **A2. `utf_baselib_io` on `win-x86-ccl16-debug`.** `crypto/TlsNameRules.h` records that this
  module sits within a megabyte of its 75 MB ceiling there *(2026-12-22: that comment went with the TLS
  isolation, which moved the header out of core; the fact is W16's, in the sizes record)*. The four
  functions are `inline` at namespace scope, like the rest of `StringUtils.h`'s, and every translation
  unit now sees them.
  Record the module's object size, and say if it crossed the ceiling. It is expected not to move:
  the module includes `core/StringUtils.h` but none of the eleven headers that call `str::ascii`, so
  it never uses the four. A growth is a finding.

## L7-B part 2, 2026-12-21 — what the TLS context builder owes Windows

**Run only from a tip the maintainer has pushed** that contains the unit's commit, and record the tip in
the result.

**What the unit changed** (`l7-b-tls-spike-design.md`, §9; the measurements are `l7-tls-spike-record.md`):
- `crypto/CryptoBase.h`'s `createAsioSslClientContext( profile )` now applies a profile's groups and key
  share marks, its signature algorithms and its extension switches, and refuses, by name, any name which
  does not resolve on the linked OpenSSL to exactly one item. Every new function is a static member of
  `CryptoInitT` in a class-scope `#if OPENSSL_VERSION_NUMBER >= 0x30500000L` block.
- `crypto/CryptoBase.h` now includes `crypto/TlsNameRules.h`, so every module that compiles OpenSSL code
  compiles it. Four guards move from 1.1.0 to 1.1.1, with no change to what compiles on 3.5.4. *(2026-12-22:
  the include and the builder left core with the TLS isolation; see the next section.)*
- `crypto/TlsClientProfile.h` and the data model gain `encryptThenMac`; `crypto/TlsClientHello.h` parses
  the key shares. `utf_baselib_h2profiles` gains ten cases and edits two.

**What Linux established**, at a64 on the unit's tree before its commit:
- Each red case is red against the old builder and green after it, at clang debug. The comment step's
  object is byte-identical to the code step's.
- `utf_baselib_h2profiles` is green whole at clang debug and gcc release, with no warning at gcc release.
- `utf_baselib_io` at clang debug: +2,568 bytes (57,850,192 to 57,852,760), all of it debug information -
  2,042 in the debug sections and 528 in their relocations - and no code or data.
- Not run, by the maintainer's one-time exception for this unit: the whole-suite gate, gcc debug and
  clang release, and any build of the other modules, although each compiles the changed
  `CryptoBase.h`.

**What Linux cannot settle:**
- **B1. `utf_baselib_io` on `win-x86-ccl16-debug`** (G8), within a megabyte of its 75 MB ceiling there.
  It instantiates none of the new members, which the a64 delta shows. Record its object size, and say if
  it crossed the ceiling. A growth beyond the a64 delta's scale is a finding.
- **B2. Build the whole suite on every flavor.** Under the exception, this round and the next unit's
  builds are the first to compile the other modules with the change. A compile error anywhere is this
  unit's.
- **B3. Run `utf_baselib_h2profiles` whole on every flavor**, 40 cases. Its switch cases assume that the
  linked OpenSSL has OCSP and CT: without them the builder throws `NotSupportedException` for a profile
  asking for `status_request` or SCTs. If one fails that way, record the build's configuration: that is a
  fact about that OpenSSL, not a defect. Record the module's x86 debug object size too. It is 27.4 MB at
  a64 clang debug, and 64.0 MB at a64 gcc release, short of the 65 MB the maintainer set on 2026-12-21 as
  the point at which part 2's cases would have gone to a sibling.

## The TLS isolation, 2026-12-22 — what moving browser impersonation out of core crypto owes Windows

**Run only from a tip the maintainer has pushed** that contains the unit's two commits, its moves and the unit
itself, and record the tip in the result.

**What the unit changed** (`tls-impersonation-isolation-design.md`):
- `crypto/CryptoBase.h` gains `createShapedAsioSslClientContext( shaper )`, a member template in the 1.1.1 region
  beside the floor check, which builds a client context, calls the caller's shaper on it and re-checks the floor
  after it. It loses the profile code and no longer includes any profile header.
- `TlsClientProfile.h`, `TlsNameRules.h` and `TlsClientHello.h` move from `crypto/`, and `BrowserProfile.h` and
  `BrowserProfiles.h` from `httpclient/`, to `httpclient/impersonation/`, with a new `TlsProfileContext.h`, whose
  `create( profile )` is the old builder on top of the hook. The code moves verbatim but for its namespace and
  qualifiers.
- `utf_baselib_http2` gains five cases, in `TestTlsShapedClientContext.h`. `utf_baselib_h2profiles` follows the
  names, and one of its cases asserts 32 fewer times, having lost its comparison with the removed
  `isCipherSuiteNameSafe`.

**What Linux established**, at a64 on the unit's tree before its commits:
- Each of the hook's refusals is red against a hook without that check, and green with it, at clang debug.
- `utf_baselib_http2` and `utf_baselib_h2profiles` are green whole at gcc release and clang debug, with no warning.
- `utf_baselib_h2profiles`' per-case assertion counts equal the parent's but for that one case, and the 21 hellos
  of `l7-tls-spike-record.md` give the same `capture.py` summaries.
- The whole-suite gate, gcc debug and clang release against the parent: nothing moved but the five new cases and that
  one case's count, beside a randomised case's count and a case the gate's launch could not see (the note's "As
  built" says which, and why).
- `utf_baselib_io`: code, read-only data and data the same size at gcc debug and clang release, and its debug
  sections smaller by 36,118 and 3,539 bytes.
- `ClientConnectionTaskBase.h`'s floor-check guard reads 1.1.1 now, as `CryptoBase.h` has since L7-B part 2; at
  3.5.4 a translation unit including it preprocesses to the same bytes.

**What Linux cannot settle:**
- **I1. Build the whole suite on every flavor.** `CryptoBase.h` reaches every module, and L7-B part 2's B2 still
  stands. A compile error anywhere is this unit's or that one's.
- **I2. `utf_baselib_io` on `win-x86-ccl16-debug`** (G8). It no longer compiles any profile code or header, so it
  is expected to shrink. Record its object size, and say if it moved the other way.
- **I3. `utf_baselib_http2`'s x86 debug object size.** At a64 it is 39.11 MB at gcc debug, from 38.85 MB before the
  five cases, and 60.46 MB at gcc release. If it is near the 40 MB target on `win-x86-*-debug`, where that target is
  calibrated, say so: the note's §10 then moves the five cases to `utf_baselib_security`.
- **I4. Run `utf_baselib_http2` and `utf_baselib_h2profiles` whole on every flavor.** The five new cases read a
  context's security level, minimum version, options, suites, trust store and session cache mode back from
  OpenSSL. A failure there is about the linked OpenSSL's defaults, so record the build's configuration with it.

## CS-12, 2026-12-22 — what L7-F's core change-set owes Windows

**Run only from a tip the maintainer has pushed** that contains CS-12's commit, and record the tip in the result.

**What the unit changed** (`l7-f-wiring-design.md` §3.1, §3.2, §3.4 and §7 step 1):
- `tasks/AsioSslStreamWrapper.h` gains a strand constructor which takes a client context shared and keeps it, so
  the context lives at least as long as the stream. `tasks/TcpSslStrandedStreams.h` builds each stream on the
  context a connection carries, `ClientConnectionConfig::clientContext`, and on the process global one when it
  carries none, as before.
- `httpclient/ClientConnectionTaskBase.h`: a connection which offered protocols without `http/1.1` fails when its
  peer selects nothing, where it used to fall back to HTTP/1.1. An empty offer, and one naming `http/1.1`, still
  fall back.
- `http2/Session.h` and `http2/StreamStateMachine.h`: a client opens its first request stream above every stream id
  its profile names, and refuses a profile naming one above `http2::Globals::MAX_PROFILE_STREAM_ID`, 255. Until it
  has opened a stream, a peer's frame on an identifier it skipped is refused as unopened. The loader holds a profile
  to the same bound.
- A new module, `utf_baselib_h2client12`, with four cases. `utf_baselib_h2core2` gains six, and
  `utf_baselib_h2profiles`' bounds case moves to 255.

**What Linux established**, at a64 on the unit's tree before its commit:
- Every fix case which compiles at the parent is red there and green with the unit. Each of three controls, the
  unit with one mechanism taken out, reds only the case which reads that mechanism
  (`http2-l0-state/logs/l7/cs12/reds/`).
- `utf_baselib_h2client12`, `utf_baselib_h2core2` and `utf_baselib_h2profiles` are green whole at clang debug and
  gcc release, with no warning.
- The 40 modules whose code calls a changed function, read by symbol from the objects, are green at gcc release and
  then clang debug: 494 of 494 cases, no warning.
- The whole-suite gate, gcc debug and clang release against `b2ef83a`'s behaviour: nothing moved but the new cases,
  the bounds case's two added assertions, and two things the unit does not cause - a randomised case's count, and
  `BaseLib_OSProcessTerminationStatusTests`, which the baseline's launch had aborted (the note's §7 step 1, As
  built).
- `utf_baselib_io`: read-only data and data the same size at gcc debug and clang release; its code 180 and 156 bytes
  larger, the wrapper's new member's destruction, and its debug sections 4,756 and 2,662 bytes larger.

**What Linux cannot settle:**
- **K1. `utf_baselib_h2client12`'s x86 debug object size.** It is 36.9 MB at a64 clang debug: about 42.5 to
  46.1 MB on `win-x86-*-debug` by the measured ratio, inferred, so over the 40 MB target there, with the reason in
  its main. Record the measured figure in that main, and `utf_baselib_h2core2`'s in its own: about 27.4 to
  29.7 MB, inferred.
- **K2. Run `utf_baselib_h2client12`, `utf_baselib_h2core2` and `utf_baselib_h2profiles` whole on every flavor.**
  `utf_baselib_h2client12`'s refusal case needs a peer which selects no ALPN protocol: the library's own server
  answers NOACK when nothing overlaps, as `H2Driver_TlsAlpnNoOverlapSelectsNothingTests` pins. Its handshake case
  counts handshakes through a context's info callback.
- **K3. The wrapper's new member reaches every TLS stream.** Build the whole suite on every flavor, and record
  `utf_baselib_io`'s object size on `win-x86-ccl16-debug` (G8): the wrapper gains one `std::shared_ptr` member and a
  constructor nothing in `io` calls. At a64 its object grew by 10,064 bytes at gcc debug, so it is expected to stay
  under 75 MB there, from 74.34 when it was last measured, 2026-09-21; it has moved since by other units' changes,
  so measure it, and say if it does not. *(2027-01-02: two of its cases are in `utf_baselib_io2` since CS-60. AY1 below
  has what is expected now, and takes the place of this, of A2, of B1 and of I2 as far as the size goes.)*

## L7-F, 2026-12-22 — what a browser profile on a session owes Windows

**Run only from a tip the maintainer has pushed** that contains L7-F's commit, and record the tip in the result.

**What the unit changed** (`l7-f-wiring-design.md` §3 and §7 step 2):
- `httpclient/ClientSession.h`: `ClientSession::profile( BrowserProfile )` puts a profile's TLS and HTTP/2 layers in
  a registry the connection factory reads by the key's ids, and its header layer in the session's configuration.
  The session computes the `host` marker, `accept-language` and `sec-fetch-site`, renders every name through the
  kind's HTTP/1.1 case map, and narrows the profile's ALPN list to its own offer.
- `httpclient/ClientTypes.h` gains a request's initiator origin and a same-site declaration;
  `httpclient/RedirectPolicy.h` drops a caller's `Host` on a cross-origin hop; `http2/Session.h` gains
  `chkClientProfile( )`, additive; the loader and the data model lose `priorityHeaderValue`, and the loader
  requires `isComputed` on exactly the four names the session computes.
- A new module, `utf_baselib_h2profiles2`, with 26 cases. `utf_baselib_h2profiles` and `utf_baselib_httpclient`
  change cases.

**What Linux established**, at a64 on the unit's tree before its commit:
- The cases which test the unit's fixes and build at the parent are red there - the three header-wire cases and two
  of the loader's - and eighteen controls, each the unit with one mechanism taken out and run on its whole module,
  red the cases about that mechanism and no other (`http2-l0-state/logs/l7/l7f/reds/`).
- The 22 modules whose code calls a changed function, read by symbol from the objects, are green at gcc release and
  then clang debug (the note's §7 step 2, As built).
- The cleartext session modules carry no TLS profile code, read by symbol (`http2-l0-state/logs/l7/l7f/symbols.txt`).

**What Linux cannot settle:**
- **F1. The sizes, on `win-x86-*-debug`** (the note's §6). `utf_baselib_h2profiles2` is 51.15 MB at a64 clang
  debug: about 58.8 to 63.9 MB on `win-x86-*-debug` by the ratio, inferred - over the 40 MB target, with the reason
  in its main, and under the 75 MB ceiling. `utf_baselib_httpclient5` and `…10` grew 0.93 MB each at a64 clang
  debug, about 1.07 to 1.16 MB there, and `utf_baselib_httpclient4` 0.35 MB, about 0.40 to 0.43 MB. Record each
  measured figure in its module's main.
- **F2. `utf_baselib_h2profiles2` on the x86 ccl16 release build.** Its a64 gcc release object is 115.14 MB, the
  largest in the tree, and `src/utests/AGENTS.md`'s x86 release caveat says object size does not govern
  `x86` + `ccl16` + `release`: only building that combination checks it.
- **F3. Run `utf_baselib_h2profiles2`, `utf_baselib_h2profiles` and the session modules whole on every flavor.**
  - The module's wire peer (`TestSessionProfileHelpers.h`) shuts a live socket down with `::shutdown( )` and asio's
    `shutdown_both`, which is `SD_BOTH` on Windows, to end a connection a failing case leaves open.
  - Its field-count pins (`TestSessionProfileRegistry.h`, `hasExactlyFields( )`) rely on aggregate initialization
    inside SFINAE, the device Boost.PFR uses. If MSVC answered wrongly, the case would fail there for that reason,
    not because a field was added - say which.

## CS-13, 2026-12-23 — what one rule for a request's method and `Host` owes Windows

**Run only from a tip the maintainer has pushed** that contains CS-13's commit, and record the tip in the result.

**What the unit changed** (`cs13-rider-host-refusal-design.md` §3 and §10):
- A new header, `http/RequestFields.h`: the `Host` rule the HTTP/2 driver kept, moved out unchanged, and a method
  rule, a token by RFC 9110 §9.1.
- `httpclient/Http1ConnectionTask.h`: `submit( )` throws, before it accepts anything, for a method which is not a
  token, more than one `Host`, a `Host` which is not the URL's authority, and a caller's `Transfer-Encoding`, which it
  used to refuse at render. An agreeing `Host` goes out as the URL's authority. The render asserts, in a debug build,
  that no `Transfer-Encoding` reached it.
- `http2/Http2ConnectionTask.h`: the same rule, with messages which name no protocol; `toSessionRequest( )` refuses a
  method which is not a token.
- Comments only in `httpclient/HttpClientRequestTask.h` and `httpclient/ClientConnection.h`.
- New cases in `utf_baselib_httpclient11` (four), `utf_baselib_h2client8` (one) and `utf_baselib_h2client4` (one).
  `utf_baselib_httpclient3`'s `Transfer-Encoding` block expects the throw.

**What Linux established**, at a64 on the unit's tree before its commit:
- The cases which build at the parent are red there. Eight controls, each the unit with one mechanism taken out and
  run on its whole module, red only the cases about that mechanism (`http2-l0-state/logs/l7/cs13/reds/`).
- The 21 modules whose code calls a changed function, read by symbol, and `utf_baselib_h2client4` are green at gcc
  release and then clang debug: 168 of 168 cases, with no warning.
- The whole-suite gate, gcc debug and clang release, against a composite of CS-12's change captures and L7-F's modules
  captured afresh at `cebdd6f`: nothing moved but CS-13's own cases and a randomised case (the note's §10).
- 50 runs each of the four modules whose cases changed, all clean.

**What Linux cannot settle:**
- **N1. The sizes, on `win-x86-*-debug`.** At a64 clang debug `utf_baselib_httpclient11` is 31.39 MiB, about 36.1 to
  39.2 there; `utf_baselib_h2client4` is 28.21 MiB, about 32.4 to 35.3; and `utf_baselib_h2client8` is 33.72 MiB, about
  38.8 to 42.1, by the L7 plan's ratio (inferred). `h2client8` is the one which may be over the 40 MB target there:
  the maintainer kept its one new pure case in it on 2026-12-22 (the note's §7). Measure all three, and record each
  measured figure in its module's main.
- **N2. Run the whole suite on every flavor.** The refusals reach every request on both drivers, and the HTTP/1.1
  render's assertion is live in every debug flavor.

## CS-14, 2026-12-23 — what keeping a TE off HTTP/1.1 owes Windows

**Run only from a tip the maintainer has pushed** that contains CS-14's commit, and record the tip in the result.

**What the unit changed** (`l7-e-builtin-profiles-design.md` §8, step 1, and its Q1):
- `httpclient/Http1ConnectionTask.h`: the render drops every TE field when no Connection field names `TE` (RFC 9110
  §10.1.4), as the HTTP/2 driver already normalises TE.
- `utf_baselib_httpclient11` gains one case over the cleartext hook driver.

**What Linux established**, at a64 on the unit's tree before its commit:
- The case is red at the parent on exactly the three rows no Connection field names, and so is a control, the unit
  with the rule taken out (`http2-l0-state/logs/l7/cs14/reds/`).
- The 12 modules whose code calls the HTTP/1.1 driver's render, read by symbol, are green at gcc release and then
  clang debug: 106 of 106 cases, with no warning.
- The whole-suite gate, gcc debug and clang release, against CS-13's change captures: nothing moved but the new case
  and a randomised case.

**What Linux cannot settle:**
- **P1. `utf_baselib_httpclient11`'s size on `win-x86-*-debug`.** It grew 58,256 B at a64 clang debug, to 31.44 MiB:
  about 36.1 to 39.3 MiB there by the L7 plan's ratio (inferred), at the top of that range. Measure it with CS-13's N1,
  which asks for the same module.
- **P2. Run `utf_baselib_httpclient11` whole on every flavor,** and the whole suite with CS-13's N2: the rule reaches
  every HTTP/1.1 request a caller sends with a TE.

## L7-E, 2026-12-23 — what the four built-in browser profiles owe Windows

**Run only from a tip the maintainer has pushed** that contains L7-E's commit, and record the tip in the result.

**What the unit changed** (`l7-e-builtin-profiles-design.md` §8, step 2):
- `httpclient/impersonation/BuiltinProfileDocuments.h`, new and generated: the four profiles' JSON texts, each in two
  raw string literal pieces of at most 7,974 bytes; `BrowserProfiles.h` returns them, and `get( )` takes a family's
  name as well as an id.
- `scripts/impersonation/builtin_profiles.py`, new, with its pytest file, and PyYAML declared in
  `scripts/tests/requirements-test.txt`.
- Two new modules, `utf_baselib_h2profiles3` (the stored sources and the match check) and `utf_baselib_h2profiles4`
  (each profile composed with a TLS session); `WirePeer` moved to `utests/baselib/TlsWirePeer.h`.

**What Linux established**, at a64 on the unit's tree: the four modules green at clang debug and gcc release, and each
check shown red on purpose (the note's step 2 As built).

**What Linux cannot settle:**
- **Q1. The sizes on `win-x86-*-debug`.** At a64 clang debug `utf_baselib_h2profiles4` is 47.79 MiB, about 55.0 to
  59.7 there by the L7 plan's ratio (inferred) - over the 40 MB target from its first case, as its main records, and
  under the 75 MB ceiling; `…h2profiles3` 23.85 MiB, about 27.4 to 29.8; `…h2profiles` 27.61, about 31.8 to 34.5; and
  `…h2profiles2` 51.16, about 58.8 to 63.9, as at L7-F. Measure all four, and record each figure in its module's main.
- **Q2. MSVC's string literal limit (C2026).** Every piece is under half the documented 16,380 bytes, which is inferred
  from the documentation and not probed: compile `utf_baselib_h2profiles` with `msvc` and with `clang`.
- **Q3. The stored sources' line ends.** `utf_baselib_h2profiles3/.gitattributes` keeps `data/` from end-of-line
  conversion, since `PROVENANCE` records each file's sha256. A checkout which converted them fails
  `BuiltinProfiles_StoredSourcesAreTheOnesProvenanceRecordsTests` and the pytest file, naming the file: record which
  `core.autocrlf` the host has, and that the case passes. The pytest file compares the generated header without
  regard to CR LF, so a converting checkout passes it; `data/` alone is pinned, since its sha256s are of the bytes.
- **Q4. The Python suite on Windows,** with the provisioned CPython (`scripts/devenv7/AGENTS.md`): the new pytest file
  needs PyYAML, which `make pytest-install` now installs by name.
- **Q5. Run the four modules on every flavor.** The composing case drives a real TLS session over loopback on both
  drivers, through `WirePeer`, whose teardown is the kind of transport path where Windows reports a peer close by
  codes of its own (`AGENTS.md`, networking error codes).

## CS-15, 2026-12-23 — what a caller's `Accept-Encoding` fix owes Windows

**Run only from a tip the maintainer has pushed** that contains CS-15's commit, and record the tip in the result.

**What the unit changed** (`issues/cs15-caller-accept-encoding-record.md`):
- `httpclient/ClientSession.h`: on a session with a browser profile, the profile's `accept-encoding` default is placed
  whatever its value, so a caller's own `Accept-Encoding` never goes out - also where the session sends none.
- `utf_baselib_h2profiles2`'s `SessionHeaders_CallerValueWinsExceptAcceptEncodingTests` gains two rows.

**What Linux established**, at a64 on the unit's tree before its commit:
- The row with no coding registered is red at the parent's `ClientSession.h` (`http2-l0-state/logs/l7/cs15/reds/`).
- The 8 modules whose objects carry `buildRequestHeaders( )`, read by symbol, are green at gcc release and then clang
  debug: 151 of 151 cases, with no warning.
- The whole-suite gate, gcc debug and clang release, against a composite baseline of the parent: nothing moved but
  the extended case, from 1 assertion to 3.

**What Linux cannot settle:**
- **U1. `utf_baselib_h2profiles2`'s size on `win-x86-*-debug`:** 51.16 MiB at a64 clang debug, about 58.8 to 63.9
  there by the L7 plan's ratio (inferred). That is over the 40 MB target, as its main records, and under the 75 MB
  ceiling.
- **U2. Run the 8 modules whose objects carry `buildRequestHeaders( )` on every flavor:** `utf_baselib_h2profiles2`
  and `h2profiles4`, and `utf_baselib_httpclient`, `httpclient4`, `5`, `6`, `9` and `10`.

## CS-16, 2026-12-23 — what a connection's capture of its own opening owes Windows

**Run only from a tip the maintainer has pushed** that contains CS-16's commit, and record the tip in the result.

**What the unit changed** (`issues/l7-g-fidelity-report-design.md` §8, step 1):
- A connection whose configuration asks captures what it sent at its opening: its ClientHello, the version and cipher
  its handshake settled, and its HTTP/2 opening up to the frame which ends the first request's header block. It
  publishes that record once, and both drivers answer it through a queried interface (`httpclient/ClientConnection.h`).
- The session's connection factory asks for it on a key which names a registered TLS profile.
- `http2/PreCompiled.h` includes `Fingerprint.h` (the plan's L7-D row).
- A new module, `utf_baselib_h2client13`, holds its ten cases.

**What Linux established**, at a64 on the unit's tree before its commit:
- Each case is red against a control which breaks the property it pins (`http2-l0-state/logs/l7/cs16/reds/`).
- The 27 modules whose objects carry a function CS-16 changes, read by symbol, are green at gcc release and then
  clang debug: 277 of 277 cases, with no warning.
- The whole-suite gate, gcc debug and clang release, against CS-15's change captures: nothing moved but the new
  module and, at clang release, the randomised `BaseLib_Base64UrlTests`.

**What Linux cannot settle:**
- **J1. `utf_baselib_h2client13`'s size on `win-x86-*-debug`:** 42.37 MiB at a64 clang debug, about 48.7 to 53.0
  there by the L7 plan's ratio (inferred) - over the 40 MB target from its first case, as its main records, and under
  the 75 MB ceiling. Measure it, and record the figure in its main.
- **J2. Run the 27 modules whose objects carry a function CS-16 changes on every flavor,** and
  `utf_baselib_h2client4` through tier 3's runner, where W18's harness race alone reproduced (G5): CS-16 changes both
  drivers, which `h2client4`'s pool cases drive.
- **J3. The retry case's premise.** `ConnectionOpening_ARetryRecordsTheAttemptWhichConnectedTests` ends the client's
  first connection in the middle of its handshake, after reading its ClientHello whole, and needs the establisher to
  retry. On Windows a peer's close can arrive as `connection_reset` or `connection_aborted` (`AGENTS.md`, networking
  error codes). Record whether the case passes, and if it does not, the code the first attempt ended with.

## CS-17, 2026-12-23 — what making a random test count fixed owes Windows

**Run only from a tip the maintainer has pushed** that contains CS-17's commit, and record the tip in the result.

**What the unit changed** (`issues/utf-runlog-nondeterministic-sampling-record.md`, option 2): in
`utf_baselib/TestBaselibDefault.h`, `BaseLib_Base64UrlTests` makes its three size-dependent assertions on every
iteration, so its assertion count no longer depends on its random draws.

**What Linux established**, at a64: fifty runs of the case gave four counts before the change and one, 16396, after
(`http2-l0-state/logs/l7/cs17/`); `utf_baselib` is 189 of 189 at clang debug and at gcc release.

**What Linux cannot settle:**
- **L1. The case's count on every flavor:** 16396 on each run. None of its assertions is conditional, and none
  sits under a preprocessor condition, so a different count would mean an assertion skipped on that flavor,
  which is a finding.
- **L2. The committed win-x86 nondeterministic list names the case, and must until the baseline is
  re-captured.** The committed passes hold 16372 and 16384 for it. At the refresh which re-captures both over
  a tip containing CS-17, drop the name, citing CS-17. The merge rule (`src/utests/AGENTS.md`) would keep it,
  and while it stays, tier 3 compares the case on outcome alone.

## L7-G, 2026-12-24 — what the fidelity report owes Windows

**Run only from a tip the maintainer has pushed** that contains L7-G's step 2 commit, and record the tip in the result.

**What the unit changed** (`issues/l7-g-fidelity-report-design.md` §8, step 2):
- `httpclient/impersonation/FidelityReport.h`, new: the report on each response of a session with a browser profile.
  - It reads back the record the connection keeps of its opening (CS-16): the ClientHello's JA3 and JA4, and each
    TLS list, named through OpenSSL's own lookups; and L7-D's HTTP/2 fingerprint, with each HTTP/2 knob.
  - It states by rule what the wire cannot show, and lists the deviations.
  - It logs the first report of each profile and backend at debug level.
- `httpclient/ClientSession.h`: each request's plan snapshots the browser profile, and whether the header layer is
  still the profile's, and `absorbResponse( )` attaches the report.
- A new module, `utf_baselib_h2profiles5`, holds its fourteen cases.

**What Linux established**, at a64 on the unit's tree before its commit:
- Each case is red against a control which breaks the property it pins (`http2-l0-state/logs/l7/l7g/step2/reds/`).
- The 9 modules whose objects carry a function step 2 changes, read by symbol, are green at gcc release and then
  clang debug: 165 of 165 cases at each, with no warning.
- `utf_baselib_h2profiles5` is 50 of 50 clean.

**What Linux cannot settle:**
- **V1. The sizes on `win-x86-*-debug`.** These are a64 clang debug, with the L7 plan's ratio for x86 (inferred):
  - `utf_baselib_h2profiles5`: 49.33 MiB, about 56.7 to 61.7. That is over the 40 MB target from its first case, as
    its main records, and under the 75 MB ceiling.
  - Every module which compiles the session grew. The largest are `utf_baselib_h2profiles2`, 51.92 MiB, about 59.7
    to 64.9; `httpclient4`, 50.35, about 57.9 to 62.9; `httpclient5`, 49.33, about 56.7 to 61.7; and `h2profiles4`
    and `httpclient10`, 48.54 and 48.50, about 55.8 to 60.7 and 55.8 to 60.6.

  Measure those five and `h2profiles5`, and record `h2profiles5`'s figure in its main. A module over 63.5 MiB
  (65,000 KB) is at or past the line the maintainer drew on 2026-12-23 for a session module (the L7-G note's §7):
  record which, so that its split is put to the maintainer.
- **V2. Run the 9 modules on every flavor:** `utf_baselib_h2profiles2`, `4` and `5`, and `utf_baselib_httpclient`,
  `httpclient4`, `5`, `6`, `9` and `10`.
- **V3. The TLS lists, read back on each flavor's OpenSSL.** The four built-in profiles' cases work out each list's
  status from the hello the peer received, through the tests' own table of names, and hold the report to it. The
  report names the code points through OpenSSL's own lookups, which were probed on Linux's 3.5.4 only. On Linux
  every list reads Honored but Firefox's and Safari's signature schemes, whose SHA-1 schemes are not sent. Record
  whether the four cases pass, and each profile's knob table, which a run at `--log_level=test_suite` writes once
  per profile as the report's debug line.

## L7-H, 2026-12-24 — what the vectors of the built-in profiles owe Windows

**Run only from a tip the maintainer has pushed** that contains L7-H's commit, and record the tip in the result.

**What the unit changed** (`issues/l7-h-vectors-and-refresh-design.md` §8's As built):
- `utf_baselib_h2profiles5` gains four cases, `ProfileVectors_ChromeTests` and its Edge, Firefox and Safari siblings,
  in `TestProfileVectors.h`.
  - Each holds what its profile sends to a committed file in the module's new `data/`, `vectors-<family>.txt`:
    JA3, JA3 hash and JA4; the HTTP/2 fingerprint, the opening's bytes before the first HEADERS, and that frame's
    representation; and each request's fields, over HTTP/2 and HTTP/1.1, in two decoder states.
  - Each logs the browser's own fingerprints beside ours, computed from `browser-<family>.txt`, which
    `builtin_profiles.py generate` writes.
- `scripts/impersonation/builtin_profiles.py` writes and checks the browser files, and its pytest file holds them.
- The refresh procedure is a document of its own, `scripts/impersonation/refreshing-the-builtin-profiles.md`.

**What Linux established**, at a64 on the unit's tree before its commit:
- The vectors were pinned at clang debug, against OpenSSL 3.5.4, and hold at gcc release.
- Each control is red where it should be (`http2-l0-state/logs/l7/l7h/reds/`).
- The module is 50 of 50 clean.

**What Linux cannot settle:**
- **H1. The size on `win-x86-*-debug`.** At a64 clang debug `utf_baselib_h2profiles5` is 50.12 MiB, about 57.6 to
  62.7 on x86 by the L7 plan's ratio (inferred). Measure it and record the figure in its main. A module over 63.5 MiB
  (65,000 KB) is at or past the line the maintainer drew on 2026-12-23 for a session module, as L7-G's V1 says:
  record which, so that its split is put to the maintainer.
- **H2. The vectors on every flavor.** The TLS vectors are pinned against Linux's OpenSSL 3.5.4, which writes the
  ClientHello. A flavor whose OpenSSL writes another hello fails the four cases in their `tls.*` sections alone.
  - Run the module on every flavor, and record which cases pass.
  - Where a case fails, run its pin mode into a scratch directory and keep the diff against the committed file:
    `utf-baselib-h2profiles5.exe --run_test=ProfileVectors_* -- --output-path <scratch>`. The `--` is needed, since
    Boost.Test refuses the option without it.
  - A difference outside `tls.*` is a defect, not a flavor. Report it, and change nothing.
- **H3. The line ends.** `utf_baselib_h2profiles5/.gitattributes` keeps `data/` from end-of-line conversion. The
  cases read the files with CR LF folded to LF, the pytest file compares the browser files the same way, and tier 1's
  hashes fold CR LF too, so even a converting checkout should pass all three (inferred). Record which
  `core.autocrlf` the host has, and the cases' outcome.
- **H4. The pytest file on Windows,** with the provisioned CPython (`scripts/devenv7/AGENTS.md`): its 14 new cases.
  One holds the committed browser files to the generator; four derive them from the stored recordings, one of them
  by running `generate` into a scratch directory; four read Chrome's recording; and five read no file.

## CS-18, 2026-12-24 — what S8.1's core change-set owes Windows

**Run only from a tip the maintainer has pushed** that contains CS-18's commit, and record the tip in the result.

**What the unit changed** (`issues/l8-s8-1-compatibility-facade-design.md` §3.8's As built):
- `core/ProcessDisposables.h`, new: `bl::ProcessDisposables`, the registry of process-default objects. An
  `AppInitDone` which makes a pool of its own opens it, and disposes it first in its `dispose( )`, before those
  pools. Its process instance is made on first use through `core/Singleton.h` and never destroyed.
- `core/AppInitDone.h` opens and disposes it. `UtfMain.h` includes that header, so every test module compiles it.
- `http/SimpleHttpResponseRules.h`, new: how `SimpleHttpTask` reads a response - the field line's split and fold,
  the `Content-Length` parse, the charset and its decoding, the redirect URL - none of it through `std::locale( )`.
  `http/SimpleHttpTask.h` calls it, and refuses a `Content-Length` which is not ASCII digits, is past
  `std::size_t`, or is its largest value, through its own `UnexpectedException`.
- `utf_baselib_utils` gains seven cases, in `TestProcessDisposables.h` and `TestSimpleHttpResponseRules.h`, and
  `utf_baselib_http`'s `Client_SimpleHttpContentLengthValidationTests` changes.

**What Linux established**, at a64 on the unit's tree before its commit:
- The whole suite at gcc debug and at clang release, against the parent built fresh: nothing moved but the seven new
  cases and that case's count, and every module exits as it did at the parent.
- The two modules at gcc release and then clang debug, with no warning; 50 of 50 runs clean.
- Each control is red where it should be, at clang debug on libc++ (`http2-l0-state/logs/l8/cs18/reds/`), the
  harness's exit check among them. At gcc release, on libstdc++, the locale case's own checks show each facet
  biting, and the case is green.

**What Linux cannot settle:**
- **M1. The whole suite on every flavor.** `core/AppInitDone.h` reaches every test module. Watch the seven new cases,
  `Client_SimpleHttpContentLengthValidationTests`, and each module's exit. A run which fails at exit with "baselib
  object references leaked at exit", or ends in "The process-default objects must be disposed before the default
  thread pools", is CS-18's.
- **M2. The classic locale on MSVC's standard library.** `SimpleHttpResponseRules_FieldTests` compares the rules'
  trim and upper-casing with `std::locale::classic( )`'s, octet for octet, and MSVC's is the third standard library
  it meets. If it differs at an octet, record the octet and the two answers. That is a fact about the library, and it
  qualifies the note's claim that nothing the old task read under the classic locale reads differently.
- **M3. The regexes.** On Windows Boost.Regex's default traits are `w32_regex_traits`, which read no `std::locale`.
  So `SimpleHttpResponseRules_LocaleIndependenceTests` takes its `#else` there, and asserts that a regex made under
  the hostile facet is not perturbed (the S8.1 code review's CR2-1, INFERRED from the header). Record that it passes
  on each flavor. If it fails on that requirement, the traits read the C++ locale on that flavor: record the flavor
  and the build's `BOOST_REGEX_USE_*`, and change nothing.
- **M4. `utf_baselib_utils` on `win-x86-*-debug`.** Record its object size. At a64 gcc debug it went from 26.3 MB
  to 27.96 MB with CS-18's two headers (29,315,592 B), far under the 40 MB target.

## S8.1's facade, 2026-12-24 — what the compatibility facade owes Windows

**Run only from a tip the maintainer has pushed** that contains the facade's commit, and record the tip in the result.

**What the unit changed** (`issues/l8-s8-1-compatibility-facade-design.md` §8, step 2's As built):
- `httpclient/SimpleHttp2Task.h`, new: the eleven facade types, with the old task's constructors and getters over a
  request on one of two process-default sessions, which CS-18's registry has `AppInitDone` dispose before its pools.
- Two modules, split by transport so that each instantiates one session: `utf_baselib_h2client14`, eleven cases over
  TLS against the peer of design 8.2, and `utf_baselib_h2client15`, seven over cleartext, the old task and the facade
  side by side against the library's own HTTP server among them. Their shared helpers are
  `utests/baselib/SimpleHttp2TestUtils.h`.

**What Linux established**, at a64 on the unit's tree before its commit:
- Both modules at gcc release, then clang debug, with no warning; 50 of 50 runs clean.
- Each control is red where it should be, at clang debug on libc++ (`http2-l0-state/logs/l8/facade/reds/`), the
  harness's exit check among them. The one which turns the redirect policy on stays green by design.

**What Linux cannot settle:**
- **T1. The sizes on `win-x86-*-debug`.** At a64 clang debug `utf_baselib_h2client14` is 51.22 MiB and
  `utf_baselib_h2client15` 49.10, about 58.9 to 64.0 and 56.5 to 61.4 on x86 by the L7 plan's ratio (inferred).
  Measure both and record them in their mains. A module over 63.5 MiB (65,000 KB) is at or past the line the
  maintainer drew on 2026-12-23 for a session module: record which, so that a further split is put to the
  maintainer.
- **T2. Both modules on every flavor.** The timeout case sets a 300 ms deadline against a peer which waits 3
  seconds, and the cancel case cancels once the peer has the request, which it answers after 5 seconds. Record
  any case which fails, with its run's log, before re-running.
- **T3. The equivalence case** runs the library's HTTP server on the UTF port under the machine global test lock, as
  the old task's own cases do. Record that it passes, and the header maps it prints for each path.

## S8.2's command, 2026-12-25 — what the bl-tool command over the HTTP client owes Windows

**Run only from a tip the maintainer has pushed** that contains S8.2's commit, and record the tip in the result.

**What the unit changed** (`issues/l8-s8-2-bl-tool-command-design.md`):
- bl-tool gains `httpclient request`: every option of `http request`, and `--profile`, `--alpn`, `--h2c` and
  `--report`, over a session of its own. It is compiled in a second translation unit of bl-tool,
  `src/apps/bl-tool/HttpClientCommand.cpp`, and attached to the tree at run time, so bl-tool is the first app with
  two. The old command's `--headers` takes several values, and bl-tool exits non-zero on an invalid command line.
- Two modules, split by transport so that each makes one session: `utf_baselib_apps3`, six cases over TLS, and
  `utf_baselib_apps4`, seven over cleartext and with no peer. Their shared helpers are
  `utests/baselib/BlToolHttpClientTestUtils.h`.

**What Linux established**, at a64 on the unit's tree before its commit:
- bl-tool, `utf_baselib_apps` and both new modules at gcc release, then clang debug, with no warning; 50 of 50 runs
  of each new module clean (`http2-l0-state/logs/l8/s8-2/f-gcc/`, `f-clang/` and `runs50/`).
- Each of 27 controls is red where it should be, at clang debug (`http2-l0-state/logs/l8/s8-2/reds/`).
- The plan's manual GET and POST, over cleartext and over TLS against a local server
  (`http2-l0-state/logs/l8/s8-2/manual/m2/`).

**What Linux cannot settle:**
- **U1. The sizes on `win-x86-*-debug`.** At a64 clang debug `utf_baselib_apps3` is 53.75 MiB and
  `utf_baselib_apps4` 48.73, about 61.8 to 67.2 and 56.0 to 60.9 on x86 by the L7 plan's ratio (inferred). Measure
  both and record them in their mains. A module over 63.5 MiB (65,000 KB) is at or past the line the maintainer drew
  on 2026-12-23 for a session module: record which, so that its split is put to the maintainer (the note's T12).
- **U2. bl-tool's two objects on every cell.** The second holds the client's whole weight, 42.58 MiB at a64 clang
  debug and 96.78 at gcc release, and neither is gated, since the size gate judges `utf*` targets alone. Record both
  objects' sizes on x86, and whether `win-x86-ccl16-release` compiles the second, where peak optimizer memory and not
  object size is the limit (`src/utests/AGENTS.md`, the x86 release caveat).
- **U3. The command on every flavor.** Both modules' cases; `bl-tool --help` listing `httpclient request`; and an
  invalid command line, such as `bl-tool http request --path /`, exiting non-zero with "Invalid command line: the
  option '--host' is required but missing".

*Added by S8.3, 2026-12-25:* the command writes the body **exactly as it was received**, by the maintainer's decision
after S8.3's interop showed that the old command's line-by-line copy ends a body which lacks a final newline with one
(`issues/http2-manual-interop-procedure.md`). `utf_baselib_apps4` gains `HttpClient_BodyIsWrittenByteForByteTests`,
eight cases in all, and U1 measures it with the case: 48.81 MiB at a64 clang debug, about 56.1 to 61.0 on x86
(`http2-l0-state/logs/l8/s8-3/code/sizes-2.txt`). Run U4 and the new case from a tip which contains S8.3's commit.
Linux established the change at gcc release and clang debug, with its controls, and 50 runs of each module
(`http2-l0-state/logs/l8/s8-3/code/`, and the S8.3 record's §10).
- **U4. Standard output's text mode.** `--out` is opened `"wb"`, so it is exact on every platform. Standard output
  keeps the C runtime's text mode, unless a program sets it to binary, which this one does not; so on Windows a body's
  LF should reach a redirected file as CR LF (inferred, not measured). The case cannot see it, since it captures
  `std::cout`'s buffer, above the C runtime. Fetch one body which holds a LF in two ways: with `--out body.bin`, and
  with `> out.bin`. Standard output also carries bl-tool's banner and status line before the body, since its log goes
  there. Record whether the bytes of `out.bin` after the `HTTP status` line equal `body.bin`'s.

## CS-20, 2026-12-25 — what the two logging fixes owe Windows

**Run only from a tip the maintainer has pushed** that contains CS-20's commit, and record the tip in the result.

**What the unit changed** (`issues/cs20-logging-thread-safety-design.md`):
- `core/Logging.h`: `isEnabled( )` decides by level alone, and `out( )` and `outMultiLine( )` test the line logger
  under the logging lock.
- The test harness, `Utf.h`, `UtfMain.h` and `LoggerUtils.h`, in every module on Boost 1.59 and later:
  - a line logged on a thread other than the test's goes neither to Boost.Test nor through `std::cout`; it is
    written to `stdout` with `std::fwrite`;
  - such a line which is a warning or an error is queued as well, and reported in the teardown of a fixture every
    test unit is given, so that it still fails the case.
- `utf_baselib_utils` gains six cases (`TestLoggingOtherThreads.h`). One of them runs the module as a child of
  itself.

**What Linux established**, at a64 on the unit's tree before its commit (`http2-l0-state/logs/l8/cs20/`):
- Each of the three ThreadSanitizer reds reported in 50 of 50 runs at the parent and in none of 50 with the change
  (`tsan-redgreen/`). S8.3's 41-module pass, re-run on the change, was clean but for its control (`tsan-pass/`).
- The whole-suite gate at gcc debug and clang release, against `99fa126` built fresh: nothing moved but the six new
  cases, and every module passed (`gate/`).

**What Linux cannot settle:**
- **W1. The whole suite on every cell.** The harness change reaches every module, on every cell, a64, x64 and x86,
  msvc and clang, debug and release: record that every module exits as before. Windows has no ThreadSanitizer, so
  the reds are Linux's alone.
- **W2. The child case.** `UtfOtherThreadsWarningFailsTheCaseTests` runs its own module through
  `os::createProcess( )` and `os::getCurrentExecutablePath( )`. Record that it passes, and that the child's lines in
  its log name the warning as an error of `UtfOtherThreadsWarningChildTests`.
- **W3. Leaks.** The cases make `os::thread`s of their own, and the harness gives every unit a fixture. Record the
  module's outstanding references at exit, which the harness reports.
- **W4. Other threads' lines.** They now reach `stdout` through `std::fwrite`, in the C runtime's text mode. Record
  that they appear in a module's log as they did.

## CS-21, 2026-12-26 — what the default receive windows and bl-tool's failure line owe Windows

**Run only from a tip the maintainer has pushed** that contains CS-21's commit, and record the tip in the result.

**What the unit changed** (`issues/cs21-default-windows-and-bl-tool-failures-design.md`):
- `http2/Http2ConnectionTask.h`: a connection under no browser profile advertises Chrome's receive windows, 6 MiB for
  each stream and 15 MiB for the connection. That is every session's connection but a profiled one's, the facade's
  and bl-tool's included.
- bl-tool's `httpclient request` says a failed request in one line, `The HTTP request to <host>:<port> failed:
  <cause>`, and exits as before. A `--verify-root-ca` file which cannot be read, is a directory or holds no PEM
  certificate is refused before it is registered.
- Cases: `utf_baselib_h2profiles2`, one extended; `utf_baselib_h2client14`, one new; `utf_baselib_apps4`, three new;
  `utf_baselib_h2client8`, two adjusted to empty their profile.

**What Linux established**, at a64 on the unit's tree before its commit (`http2-l0-state/logs/l8/cs21/`):
- Every module whose object includes `Http2ConnectionTask.h`, 25 of them, at clang debug (`code/discovery/`).
- The four modules whose cases changed, and bl-tool, at gcc release, with no warning, on revision 1's code
  (`code/gccrel-r1/`).
- Each case whose property is the change red at the parent, and `utf_baselib_h2client8`'s two green there
  (`red/`).
- Round 1's folds: bl-tool, `utf_baselib_apps4` and `utf_baselib_apps3` at clang debug, with no warning
  (`code/fold1/`), and the trial's command lines with that bl-tool (`code/bl-tool-trial.log`, its third part).
- On the agreed tree: the four modules, `utf_baselib_apps3` and bl-tool at gcc release, then clang debug, with no
  warning (`code/final-gccrel/`, `code/final-clangdbg/`); and the whole-suite gate at gcc debug and clang release
  against CS-20's change captures, 69 of 69 modules passing in each cell, nothing moved but what the note's §4
  explains (`gate/`).

**What Linux cannot settle:**
- **X1. The whole suite on every cell.** The default reaches every HTTP/2 connection a session makes under no profile.
  Record that every module exits as before, on a64, x64 and x86, msvc and clang, debug and release.
- **X2. The failure line on Windows.** `HttpClient_FailureCauseTests` expects `connection_refused`'s own message for a
  connection to `127.0.0.1:1`, and its value as the failure's system error code, which is the command's exit status. A
  refused loopback connection can take a second or two there. Record that the case passes, or, if Windows reports the
  refusal under another code, the line the command printed and its exit status. Do not compare the code by hand
  (`AGENTS.md`, "Networking Error Codes Are Not Portable").
- **X3. The root CA file's refusals.** `HttpClient_RootCaFileRefusalsTests` expects the path quoted as
  `boost::filesystem` writes it. Record that it passes with a Windows path, and what `bl-tool httpclient request
  --verify-root-ca <a directory>` prints.
- **X4. The sizes.** At a64 clang debug CS-21's revision 1 adds 126,448 bytes to `utf_baselib_apps4`, its cases and
  the command's new code, and about 20 KB each to `utf_baselib_h2profiles2` and `utf_baselib_h2client14`. Record the
  three objects on `win-x86-*-debug`.

## CS-22, 2026-12-27 — what fixing the blob transfer cancel cases' counts owes Windows

**Run only from a tip the maintainer has pushed** that contains CS-22's commit, and record the tip in the result.

**What the unit changed** (`issues/cs22-blobtransfer-cancel-counts-design.md`): in
`utests/baselib/TestBlobTransferUtils.h`, a cancelling pass of the transfer pipeline is cut short where its cancel
lands, and makes every later check by its first operand. So `BlobTransfer_FilesPackagerInMemoryCancelUploadTests`,
`...CancelDownloadTests` and `...CancelRemoveTests` make seven checks in every pass, wherever their cancels land.
Every other case of `utf_baselib_blobtransfer` and `utf_baselib_blobtransfer2` makes the checks it made.

**What Linux established**, at a64 on the unit's tree before its commit (`http2-l0-state/logs/l8/cs22/`):
- Seven checks in every pass, traced at clang debug, against two to six at the parent (`code/after2-*-trace.txt`).
- Both modules at gcc debug compared with CS-21's whole-suite gate capture: only the three cancel cases moved, 35,
  44 and 51 to 59, 60 and 59 (`gcc-debug/compare.txt`).
- Fifty runs of each cancel case at clang debug, each case giving one count in every run (`runs50/`).
- On the agreed tree: both modules at gcc release, then clang debug, with no warning, every case passing
  (`code/final-gccrel/`, `code/final-clangdbg/`).

**What Linux cannot settle:**
- **Y1. The three counts on every flavor:** 59, 60 and 59 on each run. No check of them depends on where a cancel
  lands, so a different count would mean a check skipped on that flavor, which is a finding.
- **Y2. The committed win-x86 nondeterministic list names two of them, and must until the baseline is
  re-captured:** the upload case under `unstable`, the download case under `observed`. The committed passes hold
  their old counts. At the refresh which re-captures both passes over a tip containing CS-22, drop both names,
  citing CS-22, and update `src/utests/AGENTS.md`'s account of the list (`:247-253`), which counts its names and
  takes the upload case as its example. While they stay, tier 3 compares the two cases on outcome alone.
- **Y3. Tier 3 reports the removal case.** `BlobTransfer_FilesPackagerInMemoryCancelRemoveTests` is on no list, and
  the committed passes hold 51 for it. So against them a tip containing CS-22 reports 51 to 59, which is CS-22's and
  expected until Y2's refresh re-captures it. Record the line, and that no other case of the module moved.

## The full review of 2026-12-27 — what its change-sets owe Windows

**Run only from a tip the maintainer has pushed** that contains the change-set in question, and record the tip in the
result. The change-sets are those of `../http2-full-review-implementation-plan.md`. All of them have landed. Each one
which owes something has its part here, and where a part and that plan's §7 differ, the part counts.

### CS-23, 2026-12-29 — what each built-in profile sends for ordinary requests

**What it changed:** tests and one document. The new module `utf_baselib_h2profiles6` holds what a loopback TLS peer
receives from a session under each built-in profile to four files; the peer, `utests/baselib/TlsWirePeer.h`, learned to
read a request's body, to answer by a request's path, and to say how a connection ended.

**What Linux cannot settle:**
- **Z1. The four files are the same on every flavor.** Run `utf_baselib_h2profiles6` and `utf_baselib_h2profiles5`. A
  section which moved on one flavor alone is a finding; do not re-pin it there.
- **Z2. How a cancelled HTTP/1.1 connection ends.** 50 runs of `ProfileShapes_*` with `--log_level=message`. Each run logs a
  line for each family, "The cancelled request's HTTP/1.1 connection ended with …, by …": record how often each ending and
  each code came. Linux has `none` by the truncation, until CS-32 also `close_notify`. The case fails when the code is
  none which `sessionprofile::endingOf( )` knows, and prints it. Such a code belongs into that function through a
  predicate of `core/NetUtils.h`, never as a comparison (`AGENTS.md`, "Networking Error Codes Are Not Portable"). A
  `none` which stands for a reset proves nothing there, since a reset discards what the reader has not read yet, and
  that can be a `close_notify`. Since CS-32 the files hold the ending to `none`, so say whether resets came at all.
- **Z3. The size** of the module's object on `win-x86-vc143-debug` and `win-x86-ccl16-debug` (`make utests-sizes`).

### CS-24, 2026-12-29 — the HTTP/2 driver opens a stream only when a write takes it

**What it changed:** `http2/Http2ConnectionTask.h`. A request waits in the driver until a write is about to take it. And
the end of a connection answers each request by what became of it: one whose response is complete succeeds, whatever ended
the connection, and one which was never sent is retryable. Two older defects went with it: a cancel of the connection's
task could get lost behind a completed read, and on a connection error the requests were answered before the state was
published.

**What Linux cannot settle:**
- **AA1. A peer's close behind a complete response.** 50 runs of `H2Driver_ACompleteResponseSurvivesThePeersCloseTests`
  and of its control, `H2Driver_ACutResponseStaysAFailureTests` (`utf_baselib_h2client17`). The peer closes in order,
  resets, or stops answering `PING`s, or the connection's own task is cancelled. Which code a reset arrives with differs
  there, and a reset may discard what the driver has not read, which the case rules out by a round trip ahead of it. A
  red row names the ending: record the code the driver's read got.
- **AA2. The driver's modules:** `utf_baselib_h2client2`, `utf_baselib_h2client6`, `utf_baselib_h2client16` and
  `utf_baselib_h2client17`, whole. `H2Driver_ACancelBehindAStalledWriteSendsNothingTests` and
  `HttpClientRequestTask_ATimeoutBehindAStalledWriteSendsNothingTests` rest on a write which stalls in small socket
  buffers. If the case fails because no write stalled ("waitForBigWrite"), the buffers there are larger than asked for.
- **AA3. The sizes** of `utf_baselib_h2client16` and `utf_baselib_h2client17` on both x86 debug flavors.

### CS-25, 2026-12-29 — the pool dispatches by the limit which the server states

**What it changed:** `httpclient/ConnectionPool.h`, with one interface in `httpclient/ClientConnection.h` which the HTTP/2
driver implements, and the request task, which tells the pool when it gives up.

**What Linux cannot settle:**
- **AB1. A limit of 2^32 - 1 on a 32-bit build.** `H2Pool_ABusyClientStaysUnderTheLimitTests` (`utf_baselib_h2client17`) on
  `win-x86`. There that number is the one which means "not known yet", so the driver states it one lower. A red second
  half (`slotsInUse( )` of 1 and not 20) means that it does not.
- **AB2. The pool's modules:** `utf_baselib_h2client4`, `utf_baselib_h2client5` and `utf_baselib_httpclient15`, whole.
  `H2Pool_AFactoryWhichReturnsLateTests` keeps every thread of the general pool busy, and
  `H2Pool_ACancelWhichMeetsTheDispatchTests` rests on two threads which start together: its message says how many
  requests were served and how many cancelled, and neither should be 0.
- **AB3. The sizes** of `utf_baselib_h2client17` and `utf_baselib_httpclient15` on both x86 debug flavors.

### CS-27 and CS-28, 2026-12-30 — late timers, and a silent connection

Neither changes how a transport ends, so nothing is owed beyond the matrix, but for:
- **AC1. The sizes** of `utf_baselib_http4`, `utf_baselib_h2client19` and `utf_baselib_httpclient14` on both x86 debug
  flavors. The last one is 42.3 MB at clang debug (a64) with one case, and later change-sets add to it.

### CS-29, 2026-12-30 — which host a certificate is asked for

**What it changed:** the certificate check (`crypto/TlsPeerVerification.h`) and the server name (`tasks/TcpSslBaseTasks.h`)
judge the spelling of an IPv4 address by a rule of this library, `core/HostSpelling.h`, and no longer by a parser's.

**What Linux cannot settle:**
- **AD1. How the resolver there reads such a spelling.** One `getaddrinfo` for each of `127.1`, `0x7f000001`,
  `010.0.0.1`, `16909060`, `1.2.3`, `10.08.0.1`, `127.0.0.1.` and `256.1.1.1`, and what it answers. The rule treats all
  eight alike, so no answer makes it wrong. One which reads a spelling that the rule calls a name would: try `1..2`,
  `0x` and `1.2.3.4a` as well, which have to fail.
- **AD2. `HostSpelling_IPv4Tests`, `TlsPeerVerification_NamesWhichMatchNothingTests` and
  `TcpSslTask_WhichServerNameIsSentTests`** (`utf_baselib_http2`), and `ClientSession_ATrailingDotIsServedTests`
  (`utf_baselib_h2profiles6`). The last one asks the resolver for `localhost.` first and is skipped, with a message, where
  that is not known.

### CS-32, 2026-12-30 — a cancel ends an HTTP/1.1 connection

**What it changed:** a cancel which comes once the HTTP/1.1 driver has begun with a request shuts its socket down by
force (`httpclient/Http1ConnectionTask.h`), so that the read which waits for the server ends.

**What Linux cannot settle:**
- **AE1. What that read ends with there.** `Http1Driver_ACancelAfterTheStartEndsTheConnectionTests`,
  `Http1Driver_ACancelInTheMiddleOfTheContentTests` and `Http1DriverTls_ACancelAfterTheStartSendsNoCloseNotifyTests`
  (`utf_baselib_httpclient16`), 50 times each. On Linux it is asio's `operation_aborted`, which the driver excuses while
  it closes, as it does a peer's close. Any other code makes a failure of the connection, and the cases print it. And
  `utf_baselib_httpclient12`, whole: a cancel ahead of the driver's start still ends with a `close_notify`.
- **AE2. The size** of `utf_baselib_httpclient16` on both x86 debug flavors.

### CS-33, 2026-12-30 — why a request failed

It does not change how a transport ends, so nothing is owed beyond the matrix, but for:
- **AF1. The size** of `utf_baselib_h2client18` on both x86 debug flavors. It has a whole client over TLS.
- **AF2. A copy of an exception.** Requests which fail with the same connection get copies of its failure
  (`core/OwnFailure.h` by now). To make one, the original is rethrown, and there that copies the object and counts a
  reference on its error infos with a plain int. The helper makes one copy at a time for that reason, which no run on
  Linux can show to be enough. `H2Pool_FailedEstablishmentRetriesQueuedRequestsTests` (`utf_baselib_h2client4`),
  `H2Driver_ACommandWhichThrowsLosesNoRequestTests` (`utf_baselib_h2client16`) and
  `OwnFailure_ACopyIsWholeAndApartTests` (`utf_baselib_tasks6` by now), 50 times each; and
  `http2-l0-state/logs/cs33/review1/probe/StressMain.cpp`, with `MODE=facade`, `REQUESTS=8` and `ROUNDS=20`, since a
  refused connect can take seconds there. It has to end, and to count no request which names another one's URL.

### CS-38, 2026-12-30 — the old client

**What it changed:** `http/SimpleHttpTask.h` takes an answer to `HEAD`, a 204 and a 304 for whole once their head is
there, however the stream ends behind it, and checks a request before it is sent.

**What Linux cannot settle:**
- **AG1. How the stream ends there.** `utf_baselib_http5`, whole, 50 times, and `utf_baselib_http` and
  `utf_baselib_http3` once. The rows of `SimpleHttp_NoBodyCanFollowTests` without a `close_notify` need the end to
  arrive as the stream's truncation. One which arrives as a reset fails the request, as it does for every other response
  of this client. The peer of the first two (`utests/baselib/RawHttpResponder.h`) ends the process on a code of its own
  socket which does not say that the client has gone: record it. `RawFrameScriptPeer` (`utf_baselib_h2core`,
  `utf_baselib_h2client2`, `utf_baselib_h2client8`) and the fake proxy of `utf_baselib_httpclient2` keep such a code
  as their failure, which the cases show.
- **AG2. The size** of `utf_baselib_http5` on both x86 debug flavors.
- **AG3. Tier 3 reports one case.** `Client_SimpleHttpRequestFramingTests` (`utf_baselib_http`) makes one check of
  `Host` where it made two, so the committed passes hold 25 for it, and a tip with CS-38 gives 24. That is expected
  until the baseline is captured again. `NetUtils_tryParseEndpointTest` (`utf_baselib2`) has other rows and still
  counts 35.

### CS-39, 2026-12-30 — the HTTP server

**What it changed:** the server answers where it closed the connection before, when a backend throws
(`httpserver/HttpServer.h`), and an answer to `HEAD` ends behind its head.

**What Linux cannot settle:**
- **AH1. That the answer arrives.** `HttpServer_HeadIsAnsweredWithoutABodyTests` and
  `HttpServer_AThrowingBackendIsAnsweredTests` (`utf_baselib_http4`), 50 times each, and `utf_baselib_http`,
  `utf_baselib_http3` and `utf_baselib_security3` once. The client reads until the server ends the connection, and a
  reset there would discard what it has not read yet.
- **AH2. The size** of `utf_baselib_rest2` on both x86 debug flavors.
- **AH3. Tier 3 reports three cases,** which have other rows. In `utf_baselib_http` `BaseLib_ParserHelpersParseHeader`
  makes 31 checks, where the committed passes hold 29, and `BaseLib_HttpServerBackendResponseHeadersTest` 9 in place of
  8. In `utf_baselib_rest` `RestServiceSslGatewayResponseMetadataTests` makes 27 in place of 28. That is expected until
  the baseline is captured again. `BaseLib_ResponseHeaderValidationTest` has other rows and still counts 10.

### CS-40, 2026-12-30 — the gateway, the REST backend and the echo example

It does not change how a transport ends, so nothing is owed beyond the matrix, but for:
- **AJ1. Tier 3 reports one case more.** `RestServiceSslBackendAssortedTests` (`utf_baselib_rest`) makes 247 checks,
  where the committed passes hold 245. That is expected until the baseline is captured again.
  `RestServiceSslGatewayResponseMetadataTests`, `RestServiceSslRequestSizeEnvelopeTests`,
  `EchoServerContentTypeHeaderLookupTests` and `RestUtils_HttpStatusMappingTests` have other rows or comments, and count
  27 (as since CS-39), 25, 6 and 34. In `utf_baselib_tasks2` it reports the new
  `Tasks_TheBrokersTaskCanBeAskedAtAnyTimeTests` as added.
- **AJ2. The size** of `utf_baselib_rest2` on both x86 debug flavors, with the cases which it has now.

### CS-41, 2026-12-31 — a proxy's answer is read to its end and no further

**What it changed:** the answer to a `CONNECT` is read in pieces of one to four octets (`tasks/TcpTunnelStage.h`).

**What Linux cannot settle:**
- **AI1. That the small reads end as they do here.** Run `utf_baselib_httpclient2`, and
  `TcpTunnelStage_ReadsNoOctetOfTheOriginTests` 50 times: the ten octets behind the answer have to come out of the
  tunnel, however the reads before them ended.

### CS-42b and CS-42c, 2026-12-31 — two corrections in shared code

Neither changes how a transport ends, so nothing is owed beyond the matrix, but for:
- **AK1. Tier 3 reports one case more.** In `utf_baselib2` it reports the new `Uri_APathWhichLooksLikeAnAuthorityTests`
  as added. That is expected until the baseline is captured again.

### CS-43, 2026-12-31 — what tier 3 reports against the committed passes, for all of them together

`utf_inventory.py` compared the tree of `4c7aea0` with this one, for the 28 modules which the committed passes cover.
The changed cases which count otherwise are in the parts above (AG3, AH3, AJ1). Four more have changed text and count
what they did, 9, 47, 22 and 4: `BaseLib_HttpServerBackendFailureStatusTest`,
`Client_SimpleHttpSecureModeRedactionTests` and `Client_SimpleHttpTimeoutTests` (`utf_baselib_http`), and
`RestServiceGatewayShutsDownWhenBackendDisconnectedTests` (`utf_baselib_rest`). Since CS-44 a fifth has, by its comments
only: `Tasks_SimpleTaskControlTokenTests` (`utf_baselib_tasks`), with its 16 checks.

- **AL1. These cases are new since `4c7aea0`,** and tier 3 reports them as added until the baseline is captured again:
  - `utf_baselib_http2`: `HostSpelling_IPv4Tests`, `TcpBaseTasks_TheResolverGetsAPlainPortTests`,
    `TcpSslTask_ALateHandshakeExpiryLeavesTheShutdownAloneTests`, `TcpSslTask_WhichServerNameIsSentTests`,
    `TimerArming_OnlyTheLastOneCountsTests` and `TlsPeerVerification_NamesWhichMatchNothingTests`;
  - `utf_baselib_utils`: `HttpCommandHelpers_HeadersTests`;
  - `utf_baselib2`: `Uri_APathWhichLooksLikeAnAuthorityTests`;
  - `utf_baselib_tasks2`: `Tasks_TheBrokersTaskCanBeAskedAtAnyTimeTests`, since CS-44
    `Tasks_ControlTokenCancelsWithoutItsLockTests`, and since CS-45 `Tasks_NothingWaitsForTheHeartbeatTests` and
    `Tasks_NothingWaitsForTheConversationsTimerTests`.
- **AL2. And these came between the capture of the passes** (`cbbc2bb`, 2026-09-25) **and `4c7aea0`.** Tier 3 reports
  them as added too. The parts above count them, and name six of the twenty:
  - `utf_baselib_http2`, by the TLS isolation: `TlsShapedClientContext_MovableOptionBitsAreAcceptedTests`,
    `TlsShapedClientContext_ShaperIsHandedTheLibraryPolicyTests`,
    `TlsShapedClientContext_ShaperThatLeavesNoTls12SuiteIsRefusedTests`,
    `TlsShapedClientContext_ShaperThatMovesTheFloorIsRefusedTests` and
    `TlsShapedClientContext_UnshapedContextKeepsTheLibraryPolicyTests`;
  - `utf_baselib_utils`, by the ASCII fold: `StringUtilsAscii_FoldAndTrimTests` and
    `StringUtilsAscii_LocaleIndependenceTests`;
  - `utf_baselib_utils`, by CS-18: `ProcessDisposables_ProcessRegistryTests`, `ProcessDisposables_RulesTests`,
    `SimpleHttpResponseRules_CharsetAndDecodeTests`, `SimpleHttpResponseRules_ContentLengthTests`,
    `SimpleHttpResponseRules_FieldTests`, `SimpleHttpResponseRules_LocaleIndependenceTests` and
    `SimpleHttpResponseRules_RedirectUrlTests`;
  - `utf_baselib_utils`, by CS-20: `BaseLib_LoggingAnEmptyLineLoggerDropsTheLineTests`,
    `BaseLib_LoggingLineLoggerSwapWhileLoggingTests`, `UtfDebugLineLoggerFromOtherThreadsTests`,
    `UtfOtherThreadsLinesStayOutOfBoostTestTests`, `UtfOtherThreadsWarningFailsTheCaseTests` and
    `UtfOtherThreadsWarningChildTests`, which is skipped, so that the set of the skipped cases changes as well.

  `Client_SimpleHttpContentLengthValidationTests` (`utf_baselib_http`), which CS-18 changed, makes 55 checks, where the
  committed passes hold 37.

A line of tier 3 which names a case that neither of these two lists nor an earlier part of this file has is a finding.

### CS-45, 2026-12-31 — no message waits for a timer

It ends no connection in a new way, so nothing is owed beyond the matrix, but for:
- **AM1. The size** of `utf_baselib_tasks2` on both x86 debug flavors. It is about 34 MiB at a64 clang debug, which
  makes 39 to 42 there by the ratio measured so far, so it may be over the 40 MB target.

## The review of the branch `http2`, 2026-12-31 — what its change-sets owe Windows

**Run only from a tip the maintainer has pushed** that contains the change-set in question, and record the tip in the
result. The change-sets are those of `../http2-branch-review-implementation-plan.md`, CS-46 to CS-61, and CS-58 is the
first of them. Where a part and that plan's §7 differ, the part counts. CS-46, CS-48, CS-52 and CS-59 have none: they
owe nothing beyond the matrix. But CS-59 and CS-54a took care of one thing which shows on Windows alone. There each
`std::current_exception( )` is a copy, which may write into the original. On Linux the whole suite was run with that
imitated (`http2-l0-state/logs/tools/like-windows-suite.sh`, at CS-55). Three cases had red rows, in
`utf_baselib_http4`, `utf_baselib_tasks5` and `utf_baselib_tasks6`, and each of these rows is left out on Windows.

### CS-58, 2027-01-01 — a failure is not told as a success

- **AN1. That a failure with an error of the operating system reaches the client as one:** `utf_baselib_messaging2`,
  with `Messaging_AFailedMessageIsNotAcknowledgedTests`, `Messaging_AFailedCheckLetsNobodyInTests` and
  `Test_AsyncDataChunkStorageStatsUncodedException`. Few of these errors have a generic code there, so more failures
  take this way than on Linux. A client which is told of a success is the defect. And
  `IO_BlockTransferRemoveIgnoreIfNotFoundTests` (`utf_baselib_io`), whose part (e) relies on how Windows maps its codes
  2 and 5: the first one is "no such file" and is ignored, the second one is not.
- **AN2. The size** of `utf_baselib_messaging2` on both x86 debug flavors. It is 48.3 MB at a64 clang debug, which
  makes 56 to 60 there by the ratio measured so far. The maintainer has allowed the two new cases in it, and the
  ceiling of 75 is what counts.
- **AN3. Tier 3** reports the two `Messaging_…` cases as added, and other counts of checks for three cases:
  `Test_AsyncDataChunkStorageStatsUncodedException` makes 23, where the committed passes hold 18,
  `IO_BlockTransferRemoveIgnoreIfNotFoundTests` (`utf_baselib_io`) 25, where they hold 15, and
  `MessagingAsyncDispatcherWrapperContractTests` (`utf_baselib_messaging`) 10, where they hold 8.

### CS-47, 2027-01-01 — the HTTP server, the gateway and the REST server

It does not change how a transport ends, so nothing is owed beyond the matrix, but for:
- **AP1. The size** of `utf_baselib_rest3`, which is new, and of `utf_baselib_rest2` on both x86 debug flavors. They are
  28.9 and 30.4 MB at a64 clang debug.
- **AP2. Tier 3** reports another count for one case. `RestServiceSslBackendAssortedTests` (`utf_baselib_rest`) makes
  239 checks, where the committed passes hold 245 and CS-40 had 247. That is expected until the baseline is captured
  again. Every other case which it covers counts as before, and `utf_baselib_rest2` and `utf_baselib_rest3` are not
  among its modules.

### CS-49, 2027-01-01 — the library's texts do not follow the global locale

- **AQ1. The cases on the global locale:** `BaseLib_MessagesAreWrittenPlainlyTests`,
  `BaseLib_TheLineOfATimerIsWrittenPlainlyTests`, `BaseLib_TheLocalTimeIsIsoUnderEveryLocaleTests` and
  `BaseLib_JsonNumbersAreWrittenPlainlyTests` in `utf_baselib2`, and `Http2Globals_SettingsAndErrorCodesTests` in
  `utf_baselib_h2core`. The standard library is another one there.
- **AQ2. Tier 3** reports the four cases of `utf_baselib2` as added.

### CS-50, 2027-01-01 — why a connection ended

- **AR1. The reason behind the failure.** Run `utf_baselib_http4`, `utf_baselib_http2` and `utf_baselib_h2client19`. A
  forced shutdown ends what runs on the socket with another code there, and the reason has to stand behind it all the
  same. The cases on the HTTP server and on TLS also want `operation_aborted` as the code of the failure itself.
- **AR2. The size** of `utf_baselib_tasks5`, which is new, on both x86 debug flavors. It is 22.0 MB at a64 clang debug.
- **AR3. Tier 3** has only `utf_baselib_http2` of these modules. It reports `TimerArming_AnotherCodeIsThrownTests` as
  added. `TcpSslTask_ALateHandshakeExpiryLeavesTheShutdownAloneTests` goes through its steps twice now, but the
  committed passes do not have it either, so it stays one of the added ones (AL1).

### CS-51, 2027-01-01 — a cancel which fails, or which comes at the wrong moment

- **AS1. Is a cancel ever refused?** Only Windows can do that, and nobody has seen it. Run the modules of both drivers
  and those with a server, and look in every log for "The cancel of a socket was refused" and "The cancel of a task was
  refused". Each fails its case, since it is at level `error`. With a server's acceptor the server has to end all the
  same. Such a line beside a driver which hangs reverses P27 of `http2-branch-review-implementation-plan.md`, and such
  lines at all decide whether D5 stays.
- **AS2. Tier 3** reports another count for the two cases `Tasks_MultiOperationTaskSingleThreadedTests` and
  `Tasks_MultiOperationTaskMultiThreadedTests` (`utf_baselib_tasks2`), which lost the part on a throwing
  `initiateClose( )`: 68 checks each, where the committed passes hold 74.
  `Tasks_NothingWaitsForTheConversationsTimerTests` has a part more, and stays one of the added ones (AL1).
- **AS3. The size** of `utf_baselib_http4` on both x86 debug flavors. It has its first whole server now, and is 32.7 MB
  at a64 clang debug, where it was 29.8. That makes 38 to 41 there by the ratio measured so far, so it may be over the
  40 MB target.

### CS-53, 2027-01-02 — error handling in `core/` and `cmdline/`

- **AT1. What compiles there only:** `core/detail/OSImplWindows.h`, and the Windows half of `core/FsUtils.h`. Run
  `utf_baselib_setprio`.
- **AT2. What just went away is no failure:** `FsUtils_TestSafeRemove` (`utf_baselib`), whose new row is red there
  without the change, and `FsUtils_TestSafeRemoveAll`, whose junctions are removed another way now.
- **AT3. A process which ends on purpose:** `BaseLib_TheLastWordsAreWholeTests` (`utf_baselib_utils`) runs its own
  module as a child, four times. The first ends by an exception inside a `BL_NOEXCEPT` block, the second by one out of
  a function which may not throw, and the third by one in a thread of the pool. The fourth is the first once more,
  beside a thread which holds the lock of the log. Each has to end by itself and to open no dialog. In the second it is
  the library's terminate handler which speaks. It asks `std::current_exception( )`, and whether the runtime there has
  the exception for it is not known. If it has none, the case is red on the details.
- **AT4. Tier 3** reports other counts of checks for the cases of `utf_baselib`, `utf_baselib_cmdline` and
  `utf_baselib_data` which the work order names, and the cases of `utf_baselib_utils` as added. In `utf_baselib2`
  `DateTimeValidation_ValidateTime` makes 14 checks where the passes have 11, and `NetUtils_RemoteEndpointIdTests` 8
  where they have 4.

### CS-54a, 2027-01-02 — error handling in `messaging/`

- **AU1. A chunk which is just being deleted.** Two clients of one storage of files, of which one removes a chunk while
  the other one loads or removes it: the server goes on. Run `utf_baselib_io` and the modules of the block transfer. No
  run on Linux shows a mistake there, since the file system gives other codes on Windows.
- **AU2. What stands behind a cancel.** `utf_baselib_tasks5`. During a TLS handshake it is the code 10058 there, and the
  broker may not take that for an outage.
- **AU3. Tier 3** reports other counts of checks for the cases which got rows: `BackendTests` (`utf_baselib_messaging`),
  `IO_MessagingBackendProcessingHelpers` (`utf_baselib_io2`), `TestDataChunkStorageFilesystemMultiFiles`
  (`utf_baselib_data`), and those of `utf_baselib_security3` on the cache and on the service. And it reports
  `NetUtils_ABareCancelTests` (`utf_baselib2`) as added.
- **AU4. One failure for the messages of several senders.** When the connection of a recipient ends, each message which
  waits for it gets a copy of its failure, by the helper of AF2. There it matters at every level of the log, since
  `net::isBareCancel( )` rethrows each link of the chain. `Tasks_NothingWaitsForTheHeartbeatTests`
  (`utf_baselib_tasks2`), and `http2-l0-state/logs/reviewer/cs54a/probes/SharedFailureCrash.cpp` for 20 seconds, ten
  times with the log at debug level, and ten times with `--is-server`, which sets it to error. It has to end by itself.

### CS-54b, 2027-01-02 — error handling in `reactive/`, `tasks/`, `jni/` and the rest

- **AV1. A `ping` which fails.** `Tasks_ProcessPingerTellsWhyItFailedTests` (`utf_baselib_tasks6`): the failure has the
  command, the exit code and what `ping` has said. Its part with a `ping` of the case's own, which does not end in time,
  runs on POSIX only. So nothing there shows that such a one is terminated with its children and ends the reading.
- **AV2. A cancel which is a defect ends the process.** `TaskBase_AnotherFailureOfACancelEndsTheProcessTests` in the
  same module runs itself as a child. The child has to end by itself, without a dialog.
- **AV3. The callback from Java.** `utf_baselib_jni`, with `Jni_JavaBridgeCallback` and
  `Jni_ABufferWhichCannotBeReadIsToldTests`. The name of a type has `class` in front of it there.
- **AV4. The size** of `utf_baselib_tasks6`, which is new, on both x86 debug flavors. It is 30 MB at a64 clang debug.
- **AV5. Tier 3** reports `Jni_ABufferWhichCannotBeReadIsToldTests` as added where it covers that module, and other
  counts of checks for `Tasks_ReactiveInputConnectorTests` (`utf_baselib_tasks`), `Jni_JavaBridgeCallback`,
  `ForwardingBackendConnectFailureTests` (`utf_baselib_messaging`) and
  `AsioSslStreamWrapper_EnhanceExceptionNoVerifyFailureTests` (`utf_baselib_http2`).
- **AV6. A process which has ended by itself** is no failure of `os::terminateProcess( )` any more
  (`core/detail/OSImplWindows.h`). `TerminateProcess` answers `ERROR_ACCESS_DENIED` for one, and a program which runs in
  a job of somebody else's calls it, since its children have no job of their own. `ping` gets the same limit as the
  pinger's wait for it, so it can end just then, and the pinger's guard would end the program. It has to compile, and
  a child which has ended has to be terminated without a failure, also from inside a job.

### CS-55, 2027-01-02 — the tests

- **AW1. A cancel which a test needs, and which is refused.** `utf_baselib_h2core`, `utf_baselib_http`,
  `utf_baselib_http2`, `utf_baselib_h2client`, `utf_baselib_h2client13` and `utf_baselib_tasks2`: look in the logs for
  "A cancel was refused, and the socket is closed". A case which has that line has to end all the same.
- **AW2. The end of a peer's half of a connection.** `utf_baselib_h2client6`, `utf_baselib_h2client16`,
  `utf_baselib_h2client17` and `utf_baselib_h2client19`. A connection which the client has reset gives other codes
  there. "The directed peer could not end the connection" is the defect.
- **AW3. Tier 3** reports another count for two cases of `utf_baselib`, each of which shows now what its thread has
  failed with: `BaseLib_NamedMutexRobustnessTests` makes 8 checks where the passes have 7, and
  `BaseLib_MachineGlobalTestLockExcludesConcurrentAcquirerTests` 5 where they have 4.

### CS-56, 2027-01-02 — `bl-tool` and its standard output

- **AX1. Tier 3** reports another count for two cases of `utf_baselib_apps`: `BlTool_GenerateBase64ResourceTests` makes
  47 checks where the passes have 25, and `BlTool_HttpRequestSaveResponseTests` 11 where they have 5.

### CS-60, 2027-01-02 — room in `utf_baselib_io`

- **AY1. The sizes** of `utf_baselib_io` and `utf_baselib_io2` on both x86 debug flavors. In proportion to what they
  have at a64 clang debug they come to 72.5 and 66.8 MB on `win-x86-ccl16-debug`, where the ceiling is 75 and fails the
  build. Without this change-set the first one would be at 75.7. Record both, in
  `windows-matrix-2026-09-21-module-sizes-record.md`.
- **AY2. Two cases have moved** from the first module to the second:
  `IO_SimpleConnectAndTransmitDataMessageDispatcherOutgoingTests` and the same over TLS. Tier 3 compares them as before,
  since it matches the cases of all modules together.

### CS-61, 2027-01-02 — a failure of HTTP/2 keeps its type on its way to a client

- **AZ1. Tier 3** reports another count for `ErrorToJsonExceptionTypeMappingTests` (`utf_baselib_data`): 106 checks,
  where the passes have 98.
- **AZ2. The size** of `utf_baselib_messaging3` on both x86 debug flavors. It has grown by 0.5 MB at a64 clang debug, to
  54.7. In the proportion of 2026-09-21 that is 71.5 MB with vc143 and 69.4 with ccl16, and the ceiling is 75.
