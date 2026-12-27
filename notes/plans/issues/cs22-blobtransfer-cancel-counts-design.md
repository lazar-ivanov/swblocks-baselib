# CS-22 — the blob transfer cancel cases make the same checks on every run: design note

**Date:** 2026-12-27. **CS-22 is done: it landed 2026-12-27, in its one commit,** validated as §4 says, with its
evidence under `http2-l0-state/logs/l8/cs22/`:
- **the code,** agreed in two review rounds (`http2-l0-state/l8/reviews/cs22-unit-review.md`); both modules at gcc
  release, then clang debug, with no warning (`code/final-gccrel/`, `code/final-clangdbg/`);
- **the traces,** seven checks in every pass against the parent's two to six (`code/after2-*-trace.txt`), and **the
  comparison** at gcc debug with CS-21's whole-suite gate capture, in which only the three cancel cases moved
  (`gcc-debug/compare.txt`).

The Windows section is `issues/windows-matrix-handoff.md`'s "CS-22". **Status:** revision 2, **agreed** in review
Round 2 as it stood (`http2-l0-state/l8/reviews/cs22-unit-review.md`). It folded Round 1's C1-1 to C1-6 as worded:
the timer's repeating cancel, in §1 and in the loop's comment (C1-1); the records tier 3 and the next Linux gate need
(C1-2, C1-3); the removal case's account (C1-4); the after-deletion comment (C1-5); and the tier 1 line (C1-6).
Revision 1 was the first review's.

**Decided by the maintainer on 2026-12-27.** CS-21's records review found that the three blob transfer cancel cases
had now been recorded moving their assertion counts twice, on two platforms (its RR1-1), and `AGENTS.md` (v2.12) says
such a thing is decided, not recorded a third time. Put to the maintainer that day:
- the choice: (a) make the counts fixed, as CS-17 did for `BaseLib_Base64UrlTests`, or (b) list the three cases as
  unstable, so a comparison judges them on outcome alone;
- the maintainer: "I accept your recommendation which is option (a) ... you can go ahead and make the change now".

The tracing in §1 then showed that (a) as worded, one check for each of the two failures a cancel ends in, was only
the smaller part of the cause. So it was put again, with (a′): make every check run on every pass, cut short or not.
The maintainer: "Isn't option (a′) the correct, complete fix? if so why are you recommending (b)? (b) doesn't even
sound like a real fix to begin with". (a′) is what this change-set does. It changes test code only, so no whole-suite
gate applies: the L7 plan calls for one only where a unit's record or the core rule does (its §3, "Taken on
2026-12-20", the validation bullet), as for CS-17.

## 1. What is so

- **The cases.** `BlobTransfer_FilesPackagerInMemoryCancelUploadTests`, `...CancelDownloadTests` and
  `...CancelRemoveTests` (`utf_baselib_blobtransfer/TestBlobTransferFilesystem.h:33-73`) each run the whole transfer
  pipeline eight times. Each pass arms a timer when its phase starts (`TestBlobTransferUtils.h:1513-1556` at the
  parent). It cancels the whole pipeline after a growing delay, 0, 40, 160 ms and on to 1960 ms, and then again every
  100 or 500 ms, by a coin toss, until the pass ends (`tasks/TaskBase.h:1859-1866`, `:1883`), so it lands in
  whichever phase is running when it fires.
- **Where the count came from.** The pipeline (`executeTheFilesPackagerAndTransmitterPipelineInternal( )`, `:779-1478`
  at the parent) checks after each phase: two checks after the upload (`:1032-1033`), two after each download
  (`:1325`, `:1335-1342`), and one after the download which must fail once the chunks are deleted (`:1464-1472`).
  A cancel ends the pass where it lands, by an exception, so the checks of every later phase were skipped. And the
  pass's own failure was checked in one of two branches, with one check or two (`:1574-1631`), or in none when the
  cancel missed.
- **Measured** with the parent's clang release binary, one quiet run of each case
  (`http2-l0-state/logs/l8/cs22/upload-cancel-trace.txt`, `download-cancel-trace.txt`, `remove-cancel-trace.txt`,
  each with its `--log_level=all` log). The checks a pass made:
  - the upload case: 2, 2, 2, 4, 4, 6, 6 and 6, as its cancel landed in the upload, the download, the deletion or
    after the pipeline;
  - the download case: 4, 4, 4, 4, 6, 6, 6 and 6;
  - the removal case: 6 in every pass. It cancels only from the deletion on, after the upload's and the download's
    checks, so each pass made one check more either way: the outcome's when its cancel landed, the after-deletion
    one when it completed.
  - So each case's total follows where its timer lands, and machine load moves that: the download case was 44 in
    every quiet run and 42 in CS-21's loaded gate run (`logs/l8/cs21/gate/blobtransfer-reruns.txt`).
- **Since when.**
  - The timed cancel, and the check made only when it lands, are of the initial commit, `e3d98b3` (2017).
  - The fixture's files were one chunk or less until `be529b7` (2026-09-07), so a transfer ended before any cancel
    could land in it.
  - `351f5a0` (2026-09-05) made the unpackager fail an incomplete tree, the second failure a cancel can end in;
    `dd095b0` (2026-09-07) accepted it, checked twice; `924288a` (2026-09-08) gave the loop its eight passes and
    earlier cancels.
  - Recorded moving: the repository's list names the upload case as unstable since `91d5c2c` (2026-09-12) and the
    download case as observed since `cbbc2bb` (2026-09-25), on win-x86; and CS-21's gate on a64 clang release.

## 2. The design, in `utests/baselib/TestBlobTransferUtils.h`

- **A cancelling pass is cut short instead of unwound** (`:805-844`). Each phase of the pipeline now runs through
  `runPhase( )`:
  - for a case which does not cancel, it calls the phase, and an exception leaves as before;
  - for a cancelling pass, it catches a failure of the phase as a `std::exception`, keeps it, and marks the pass cut
    short; the phases after it are not run.
  - A failed check of Boost.Test's own is no `std::exception`, so it still ends the case at once.
- **Every check is made in every pass.**
  - After the cut, each check is made by its first operand, `isCutShort`, as CS-17 made its empty buffers' checks:
    the upload's two (`:1097-1101`), each download's two (`cbDownloadChecks( )`, `:1374-1427`), and the one after the
    deletion (`:1567-1590`).
  - The upload's chunk counts are taken inside the phase and checked after it (`:911-916`, `:1055-1090`), and each
    download is split from its checks (`cbDownload( )`, `cbDownloadChecks( )`), so that a check can be reached when
    its phase was cut short.
  - The download after the deletion is a phase a cancel can land in too, the removal case's latest one. So it runs
    as one, and the `ServerErrorException` it expects is caught there and judged by the same predicate as before
    (`isNotFound`). Any other exception from it propagates as before, out of a case which does not cancel.
- **The failure is thrown again at the end** (`:1596-1603`), so the cancel loop judges it as before.
- **One check of a pass's outcome** (`:1694-1797`). The loop names an outcome it does not accept in
  `unexpectedOutcome`, logs it, and makes one check, `unexpectedOutcome.empty( )`, whether the pass completed or
  failed in either branch.
- **What does not move.**
  - What a pass accepts: completing, `operation_aborted`, or the unpackager's incomplete content report; anything
    else fails the case.
  - The cancel points: the delays, the coin toss and the eight passes, so the cases sample the phases as before.
  - The two checks after the loop: that at least one cancel landed, and the download case's staging directory.
  - Every case which does not cancel: it runs each phase as before and makes each check as before, `isCutShort`
    staying false. Its count is unchanged (§4). Only the check after the deletion is spelled differently, as a
    `UTF_REQUIRE` of the same predicate in place of `UTF_REQUIRE_EXCEPTION`, and it still fails when no exception is
    thrown.

## 3. The cases

No case is added. The three cancel cases are their own pin: each now makes seven checks in every pass, wherever its
cancel lands, so its count is fixed. The upload and removal cases make 59 in all and the download case 60, one more,
for its staging directory.

## 4. Validation

As the L7 plan's §3 sets it for a change-set of test code alone, with the evidence under
`http2-l0-state/logs/l8/cs22/`:
- **Seven checks a pass, in every pass**, traced at clang debug (`code/after2-*-trace.txt`), against the parent's
  2, 4 and 6 (§1).
- **Both modules at clang debug**, `utf_baselib_blobtransfer` and `utf_baselib_blobtransfer2`, the two which compile
  the helper by the gcc debug tree's dependency files: no warning, 12 and 14 cases pass (`code/second/`).
- **Every other case's count unchanged.** Both modules at gcc debug, captured and compared with CS-21's whole-suite
  gate capture of the same cell, which is `39b01ba`'s tree (`gcc-debug/compare.txt`). Of their 26 cases only the
  three cancel cases moved: the upload case 35 to 59, the download case 44 to 60, and the removal case 51 to 59.
- **Fifty runs of each cancel case** at clang debug (`runs50/`): the upload case 59 in every run, the download case 60
  and the removal case 59. The runs were quiet ones, and a quiet run gave the parent's download case one count too
  (§1), so they are the regression check, not the evidence: that is the traces and the construction.
- **Before review Round 1:** both modules built and run once at gcc release, no warning, 12 and 14 cases passing
  (`validate.txt`, `gcc-release-*.log`).
- **Before the commit:** both modules at gcc release, then at clang debug, on the agreed tree: no warning, and every
  case passes, 12 and 14 (`code/final-gccrel/`, `code/final-clangdbg/`). Tier 1 is refreshed: the helper's one member
  and its include list, each CS-22's (`tier1-before-refresh.txt`, `tier1-before-refresh-2.txt`, `tier1-after.txt`).
- **Run counts.** The property is deterministic by construction: no check depends on where a cancel lands. So the red
  is one trace before and the green one trace after (`AGENTS.md`); the fifty runs of each case are the default
  regression check.

## 5. Records

- **`http2-l7-execution-plan.md`:** CS-22's landed line.
- **`issues/cs21-default-windows-and-bl-tool-failures-design.md` §4:** the blob transfer bullet gains a pointer here,
  as CS-21's records review asked.
- **`issues/windows-matrix-handoff.md`:** a CS-22 section.
- **Not changed: `notes/reviews/major/update_2026/baseline/nondeterministic.json`.** The win-x86 baseline's two
  passes (`runlog.json`, `runlog-pass2.json`) hold the old counts, 25, 38 and 51, so the two names stay until the
  refresh which re-captures both passes over a tip containing CS-22 (§6, L-a). The removal case is on no list, so
  until then tier 3 there reports its count, 51 to 59, which is CS-22's (the handoff's Y3).
- **The next Linux whole-suite gate takes `utf_baselib_blobtransfer` into its base from a tree containing CS-22.**
  CS-21's change captures, the latest, hold the three cases at 35, 44 and 51 at gcc debug, and at 35, 42 and 51 at
  clang release, so a base taken whole from them would report the moves to 59, 60 and 59 once, and they are CS-22's
  own. `gcc-debug/after.json` is such a capture at gcc debug. CS-15's base was composed the same way
  (`http2-l0-state/logs/l7/cs15/gate/base-compose.log`).

## 6. Choices taken under `AGENTS.md` v2.18

| # | Choice | Reverses if |
|---|---|---|
| C-a | The cut is handled in the pipeline helper, which owns the phases and their checks, and not in the cancel loop, which cannot reach them | none |
| C-b | `runPhase( )` catches `std::exception`, so a failed check of Boost.Test's own ends the case at once | a cancel is found to fail a phase with an exception which is no `std::exception` |
| C-c | The check after the deletion is a `UTF_REQUIRE` of its predicate, for every case, so that it can be made by its first operand | the reviewer wants `UTF_REQUIRE_EXCEPTION` kept for the cases which do not cancel, with a second spelling for the cut |
| C-d | One check of the outcome per pass, its reason logged when it fails, in place of a check in each branch | none |
| L-a | The win-x86 list keeps the two names until its passes are re-captured, as CS-17's did for its case | the maintainer wants them dropped now, tier 3 then reporting the two cases once on Windows |

## 7. Owed

- The Windows section, by host (`issues/windows-matrix-handoff.md`, "CS-22").
