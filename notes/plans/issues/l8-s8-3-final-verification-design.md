# L8, S8.3 — the final verification against the design: design note

**Date:** 2026-12-25. **S8.3 is done: it landed 2026-12-25, in its one commit, with its record,**
`issues/l8-s8-3-traceability-record.md`, which says what the verification found and what the maintainer decided on
it. **Status:** revision 3, **agreed** in review Round 2 on the condition of R2-1 and R2-2, folded
as worded: the control's bullet names the control as run, and the D14 bullet points to its set. Revision 2 folded
Round 1, N1-1 to N1-11 and P1 (`http2-l0-state/l8/reviews/s8-3-unit-review.md`): the `PreCompiled.h` invariant
scoped, the §2.2 placement and capability checks added, the new-header set named, the `boost::` and Beast checks
widened, the evidence standard for four kinds of row, D25 in its own words with §12's parity table, the verdict's
module count and skips, the re-runs, and the `h2core` split. Nothing in it needs the maintainer: every choice is
taken in §7, each with what would reverse it, under `AGENTS.md` v2.18. The maintainer took the breadth on
2026-12-24: the whole suite on Linux a64 in all four cells, Windows through the handoff, x86-64 Linux deferred.

**Why it exists:** S8.3 (`notes/plans/http2-implementation-plan.md` §10): "fill in the traceability matrix of §13
(every `D1`-`D26` and every design section → slice → evidence); confirm the security checklist (design §7) and the
non-goals (D25, design §12); run the whole suite on the matrix breadth the maintainer approves; confirm no
`boost::beast` name outside S1.5's layers and no OpenSSL include in a `PreCompiled.h`. Dep: all. Accept: the matrix
has no empty cell; §7 and §12 hold; grep invariants pass." The plan's §13 adds the final acceptance: "the two
whole-suite gates passed; ... the D15 verdict, the S7.1 spike results and any `h2core` split are recorded back into
the design". The row leaves open where the evidence is recorded, what counts as evidence, and how each check is
made. This note settles those.

**In plain terms.** S8.3 checks that everything the design decided was built, and is held by a test or a record, by
filling in one table with a link for every row. It checks the security promises and the "we do not do this" list
against the code, runs four mechanical searches over the tree, and runs every test of the project in four builds.

## 1. The goal

- **The matrix of the plan's §13, completed:** each of D1 to D26, and each design section the plan maps, against
  its slice or slices and the evidence that the slice delivered it.
- **Design §7 and §12 confirmed:** each security bullet and each non-goal against the code or a record.
- **The verification protocol's step 1, across the tree:** the grep invariants (§3.1).
- **Step 5's four decisions read in the code:** D11, D21, D22 and D23, which "improving" the code would break.
- **The whole suite in four cells,** judged absolutely (§3.5).
- **What the design owes back:** the D15 verdict and the S7.1 spike's results are recorded there already (D15's row
  and §5.5; §6.3). The `h2core` split is not, and this unit records it in §8.1: S3.1's probe needed none, and L7-D
  created `utf_baselib_h2core2` when `h2core` passed the target. The same line says, as P1 proposed, that §8.1's
  four modules are now numbered families, 35 modules in all.
- **What it does not do:** it changes no code. A check which finds a defect is handled as `AGENTS.md` says - a
  live defect that hands a caller a wrong answer is fixed on sight, in a change-set of its own, gated as its
  layer's rules require - and the record says what it found and where it went.

## 2. Where the evidence goes

- **A record of its own,** `notes/plans/issues/l8-s8-3-traceability-record.md`: the matrix with an evidence column,
  the §7 and §12 confirmations, the invariants' commands and results, step 5's readings, and the suite's verdicts.
- **The plan's §13** keeps its tables as they are, and its heading's "to be completed by S8.3" becomes a line
  naming the record. An evidence column would make its rows unreadably long, and the plan's other sections point
  to records the same way.
- **The design** gains a line only where §1's last bullet finds something unrecorded.

## 3. What counts as evidence, and how each check is made

### 3.1 The invariants

Each is a command whose output is logged before the record cites it (`http2-l0-state/logs/l8/s8-3/`):
- **Every deliverable at its §2.2 path, and nowhere else (D14).** The plan's new headers, from the
  `BL_DEVENV_VERSION` bullet's set below, each set against a row of the design's §2.2 or the record which placed it
  later. Today two need such a record: CS-18's `core/ProcessDisposables.h` and `http/SimpleHttpResponseRules.h`,
  placed by the S8.1 note.
- **Each new header guards itself on its capability (D1)**, with an `#error`, or includes one which does.
- **No `boost::beast` name outside S1.5's layers.** `git grep` for `boost/beast`, `boost::beast` and `beast::` over
  `src/`: today only `core/detail/BeastBoostImports.h`, the import header S1.5 delivered, and
  `httpclient/detail/Http1CodecBeastImpl.h`, the codec S2.5 put behind it. The record names both and why each is
  allowed; and, from the same `-M` listings as the next bullet, no `boost/beast/` file is reachable from
  `core/BaseIncludes.h` or any `PreCompiled.h` (design §5.5).
- **No OpenSSL header in any `PreCompiled.h`.** By name across the tree: none of the eight includes an `openssl/`
  header. By reach, with the project's clang debug command line (`-M`): the plan's two, `http2/` and `httpclient/`,
  reach none, and nor do `core/`, `http/` and `tasks/`. `data/`, `messaging/` and the test harness's reach OpenSSL
  through includes of 2017 and 2018 which no slice touched. The record names each chain, as found and outside the
  plan.
- **No `BL_DEVENV_VERSION` in a new header.** Every header the plan added under `src/`, from
  `git log --no-renames --diff-filter=A 1bcde00..HEAD`, that is still in the tree, with each hit read. Today 173 are
  in the tree, and the three hits are comments which state the rule.
  - *Corrected in the record's first round:* revision 2 began at `ea1f700`, the parent of S0.1's merge. But S0.4's
    two commits, `5f33d25` and `7ade120`, come before it, and `1bcde00`, the design and plan's own commit, is the
    plan's first, with notes alone. S0.4 adds no header, no `boost::` name and no `BL_DEVENV_VERSION`, so both
    results stand.
- **No `boost::` name outside an import header** in what the plan added to production code: the code lines of
  `git diff 1bcde00 HEAD -- src/include`, with comments read apart (one of step 2's idiom checks). Today the only
  names are `core/detail/BeastBoostImports.h`'s using-declarations.
- **Nothing generic under `http2/` or `httpclient/` (D7)** is a reading, not a search: the record lists what the
  design calls generic (§3 of the design) and where each piece lives.

### 3.2 The matrix

- **A decision's evidence** is the commit or commits which delivered it, by subject and hash from `git log`; the
  test module and cases which pin it, from tier 1's inventory; and the record where it was decided or verified.
- **A design section's evidence** is its slice's commit and the module of its acceptance cases.
- **A row with no empty cell** has at least one commit and one test or record. A row whose evidence is owed by
  another host - the Windows matrix, the 1.1.1w flavor - names the record which owes it, as the plan's "Still owed"
  lines do; that is the plan's own state, not an empty cell.
- **A row whose slice is "all"** (D1, D14) is evidenced by its check across the tree (§3.1).
- **A decision with a negative half** (D9's "no decompressor ships", D3's confinement) is evidenced by a search,
  logged, as §3.3 does for D25.
- **A row whose implementation departs from the design's words** names the record of the departure, and says what
  departs: D2's 1.1.1w half, D3, D14 and D21.
- **A row whose gate names a sanitizer** (§5.2's TSan) cites that run's record.

### 3.3 Design §7 and §12

- **Each security bullet** against the case which pins it, or the record which decided it, read at the source.
- **Each non-goal (D25)** against the tree, in D25's words: authentication schemes beyond caller-supplied headers,
  proxy Basic and SOCKS5 username/password; HSTS and Alt-Svc caches; a DNS cache or Happy Eyeballs beyond the
  sequential connect; a multipart form builder; WebSockets and extended `CONNECT`; HTTP/3. Each is a search for what
  would implement it, logged, and read where it hits.
- **§12's parity table:** each "yes" row against the case which pins it. Each "no" row is a search like a
  non-goal's: push and `Upgrade` (D11), and HTTPS proxies and HTTP/2 to a proxy (D5).

### 3.4 Step 5's decisions

D11 (no push, no `h2c` upgrade), D21 (coalescing off by default), D22 (TLS resumption advertised only) and D23
(the custom-extension workarounds off, and `delegated_credentials` never emulated) are each read in the code, with
the lines cited, and with the cases which pin them where there are any. `bl-tool httpclient request --h2c` speaks
HTTP/2 by prior knowledge (RFC 9113 §3.3), which the design's §12 lists as supported; it is not the `Upgrade` D11
excludes, and the record says so.

### 3.5 The whole suite

- **Four cells:** clang debug, gcc debug, clang release, gcc release, at HEAD, clean, in that order, the fastest
  first. Each built whole, incrementally over `bld/`'s objects, at `-j1` through the build slot; each run by
  `utf_runlog.py --run`, captured (`http2-l0-state/l8/s8-3/s83-suite.sh`, launched 2026-12-25 10:29).
- **Judged absolutely,** since there is no baseline to differ from: every module exits 0 and is clean, names no
  failure, leaves no case incomplete, and every case it registered has an outcome, passed or skipped by its own
  guard, and the capture holds every module of the cell, 69 today. Each skip is named with its reason, and one which
  is not a manual or performance guard is a finding. CS-18's captures are the reference for the skipped set.
  `utf_baselib_jni`'s exit of 200 after every case passes is this host's, a recorded property, and the verdict names
  it every time rather than hiding it.
  - *As revised, revision 2:* the suite's own verdict, `s83-verdict.py`, read neither the module count nor a skip's
    reason, so the judgement is `s83-verdict2.py`'s, applied to each capture after its cell's run; the running
    suite's script is not edited. Each cell's `bld/<cell>/tier3-failed/`, where `utf_runlog.py` keeps a failed
    module's output, is copied into `logs/l8/s8-3/suite/` after its run.
- **The verdict has a control:** on this run's own clang debug capture it is a PASS, 69 of 69, and on six copies
  with defects injected - a failed case, a module exiting 1, an incomplete case, a case with no outcome, a module
  removed, and a skip of another reason - it names each one and fails
  (`http2-l0-state/logs/l8/s8-3/verdict2-control.txt`; the copies and the edit which made each are in
  `verdict-control/` beside it, made by `l8/s8-3/verdict2-control.py`). CS-18's capture, the first control's
  base, predates four of the 69 modules.
- **A failure is read before it is judged:** the case is re-run alone 50 times, the default for a regression check,
  and the record gives the first run and the 50. A case the project records as flaky, in `nondeterministic.json`'s
  unstable list or in a record such as the blob transfer cancel cases', is judged on the 50. Any other failure is a
  finding (§1).
- **This is the plan's second whole-suite gate.** The first, S0.5's (G1), passed on 2026-09-18 (the plan's §12).

## 4. Out of scope

Windows, through its handoff; x86-64 Linux, deferred by the maintainer; the 1.1.1w flavor, deferred
(`issues/openssl-1x-flavor-deferral.md`). The record lists each as owed, where the plan already does.

## 5. The steps, and their validation

One unit and one commit, of records alone: the record, §13's line, and the design's §8.1 line for the `h2core` split.
The suite, the invariants and the readings are its validation; nothing is built for it beyond the suite.

## 6. What is reviewed

The note first, then the record in one round or more, as every unit's. The reviewer checks each cell at its source.

## 7. Decisions taken

| # | Taken | Reverses if |
|---|---|---|
| T1 | A record of its own, with §13 pointing to it (§2) | the maintainer wants the evidence column in §13 itself |
| T2 | The evidence standard of §3.2: a commit, and a test or a record, and the check, search or departure's record a row needs (§3.2) | the reviewer shows a row this cannot evidence |
| T3 | The `PreCompiled.h` invariant by name across the tree, and by reach for the plan's two and the three others which hold it (§3.1) | a slice of the plan is shown to have changed what `data/`, `messaging/` or the harness reach |
| T4 | Four cells, fastest first; judged absolutely, with the verdict's control (§3.5) | the maintainer changes the breadth |
| T5 | A failure re-run alone 50 times before it is judged; a recorded flaky case judged on the 50; any other failure a finding (§3.5) | none |
