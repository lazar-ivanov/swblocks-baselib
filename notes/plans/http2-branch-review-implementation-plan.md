# The review of the branch `http2` and the open issues: implementation plan

**Status:** DONE. Every change-set landed on 2027-01-01 or 2027-01-02, on the branch `http2`. Open are the runs on
Windows (§7), and ISSUE-2, ISSUE-3 and ISSUE-4, which only the maintainer closes. Written on 2026-12-31, revised five
times on 2027-01-01, and once on 2027-01-02. The maintainer gave the word to start on 2027-01-01, for all of it (§5,
question 1).

**The first revision.** Fable reviewed the plan beside the code, without a build, and had 24 findings. Each was checked
at the source and is worked in. The maintainer took five decisions on them, D4 to D8 in §4, and then answered the two
other questions which the plan had, D9 and D10. A second look at the result agreed with it. What it asked for is worked
in as well: the words of D7 and D9, and an addition to CS-49 and to CS-50.

**The second revision.** Astra reviewed the result and had 42 findings. Each was checked at the source, and the
doubtful ones with a probe. In 30 of them something holds, and it is worked in. Fourteen corrected the plan. The most
important: one step would have let two clients end the blob server on Windows, by removing the same chunk. A pass over
the code for faults of the same kinds found some more places. No decision of the maintainer's has changed. But the
change-set on the error handling behind `core/` had grown too large for one review. It is two now, CS-54a and CS-54b.

**The third revision.** Astra reviewed that result too, and had 31 findings. Each was checked at the source, many with
a probe. None is wrong, and four hold in part only. The first is a defect of the library which no list had, and which
is as old as its first commit: a broker can tell a client that its message was delivered when it was not, and a server
of blocks can let a client in whose sign-in has failed. It has a change-set of its own, CS-58, which is done first. Six
others were in text which the second revision had brought in. The maintainer took one more decision, D11. What looked
most likely to go wrong was tried as a sketch this time (see "How it was checked").

**The fourth revision,** while the work was under way. Astra reviewed the third one, and had 16 findings and a remark
on the gate. All of them hold but for a part of one, which took the loop of the pinger for endless. One is not taken
(P40). None changes the order, or a change-set which has landed. Two would have stopped the work: an include in a
circle (CS-53, step 1), and a case of CS-58 which CS-54a turns red. Two were gaps in the audit: three tasks whose
failure nobody hears of (CS-54b, step 4), and ten cancels in the tests (CS-55, step 8). Most of the others are about a
failure behind a failure, and cost a line or two each. The gate's script deleted more than the maintainer had allowed.
The maintainer has allowed that since (§5, question 1). Fable reviewed this revision before it went in, and found the
false part in it and some remedies which stopped short. And what Astra wanted for an exception which cannot be copied,
the maintainer has turned down (D13).

**The fifth revision,** also while the work was under way. Carbon reviewed the third one, and was done when the fourth
was in. Of its 14 findings eight are worth a change here, and each is small. The first one matters most. The cancel of a
connection goes around whatever its task has failed with, which is another cancel most of the time. So a nested cause
does not show that a cancel has a reason, and there is a predicate for that now (CS-54a, step 4). A reviewer of its own
went through this revision before it went in. It kept the plan from asking the same predicate for D8, where a broker
which stops would have been taken for one whose service cannot be asked. And it found a defect which the record had as
harmless: such a broker can lose a cancel, and then waits for a check (CS-54a, step 4). What was not taken, and why, is
in `~/dev/github/http2-l0-state/logs/plan-review-carbon-2027-01-01/verdicts.md`.

**The sixth revision,** on 2027-01-02, by the maintainer's word. The branch `hotfixes` was merged right behind
CS-51. It has corrected five failures of the network that looked like defects. The maintainer has added ISSUE-4, which
asks for the others of this kind in the whole code base. They have a change-set of their own, CS-59, right behind that
merge.

**Two more change-sets** were added on 2027-01-02. CS-60 came by the maintainer's word: the measuring for the closing
sweep had shown that a test module would probably not build on Windows any more. CS-61 corrects what the review of the
closing sweep found: one more place of ISSUE-4.

**Input:**
- `issues/http2-branch-review-2026-12-31-record.md`, "the record" below: 28 points, the decisions D1 to D3, and the
  list of older code in its §3.
- The open items of the issue list, `issues/README.md`: ISSUE-2 (the fidelity report in the log), ISSUE-3 (error
  handling in the whole code base), and since 2027-01-02 ISSUE-4 (failures with the wrong exception type).

**Code:** the lines are those of `7443a33`, which the branches `http2` and `lazari2` both have. The code is the one of
`2ccd3cf`, which the record cites. The first change-sets will move the lines, so each comes with the name of what
stands there.

**What it is.** One work order for each change-set: CS-46 to CS-61, of which CS-54 is two. CS-58 to CS-61 came later
than the others. The first of them is done first, the second behind CS-51, and the two others ahead of CS-57. The
numbers go on from `http2-full-review-implementation-plan.md`, "the last plan" below. Each work order says which files
it owns, what to read first, what the code does today, what to change and in what order, what goes wrong easily, which
tests prove it, and which existing tests and documents change with it. The design decisions are taken. An implementer
who finds that one does not hold stops and asks.

**The documents which the work orders name,** all under `notes/plans/`:

| Name | File |
|---|---|
| the last plan | `http2-full-review-implementation-plan.md` |
| the design | `http2-design.md` |
| the release notes | `issues/devenv7-breaking-changes-release-notes.md` |
| the handoff to Windows | `issues/windows-matrix-handoff.md` |

**What it covers.** Appendix A has every point of the record, every place of ISSUE-3's list and ISSUE-2, and says in
which change-set each is done, or why nothing is done about it. ISSUE-3 also asks for a list of every broad handler
with a judgement. That list is a file of its own, `issues/error-handling-audit-record.md`, "the audit" below.

**How it was checked.** One author read the code which each work order names, with the tests that cover it. Most of the
record's points were shown by a probe which runs the real class. Those probes are still there, and Appendix B says
which one fits which new case. For the audit a script listed all 518 handlers. Each of the 218 broad ones was read, and
of the narrower ones in the library and in the programs those which neither rethrow nor keep what they caught. Further
scripts looked for what a list of handlers does not show (Appendix C). Seventeen test modules were built to measure how
much room they have, and the two new ones were tried out with the headers which they will include. For the reviews
of this plan some classes were run as they are today; *tried* stands where that is the ground for a statement. Of the
change itself these parts were tried, as sketches in copies of the headers: CS-58, the last words of a process (CS-53,
step 1, as far as the headers go), the REST server's request (CS-47, step 4), the two lines of the gateway (CS-47, step
6), the authorization answer which cannot be read (CS-54a, step 6), and the failures which would be lost (CS-54b, steps
1, 2 and 4). Appendix B names the sketches. A sketch shows that the idea works. It is no finished code, and it has no
cases. The record says what else was tried: the three functions of D2, and the fixes of points 9 and 10. So some line
of a work order will be wrong. §1, "The kinds of test", says what to do with a case which does not behave as its table
says.

## 1. What holds for every change-set

### The standing condition

Nothing may lower the fidelity of browser impersonation. Each work order has a line **Browser profiles**, which says
what a profiled session sends differently. Where that is "nothing", the cases of `utf_baselib_h2profiles5` and
`utf_baselib_h2profiles6`, which pin what each built-in profile sends, must pass without a change. Of this plan only
CS-46 changes what a session with a built-in profile sends, and only the value of a cookie. For two kinds of profile
which a program brings along CS-52 changes something as well, and says what.

### Who does the work

One agent, in the main session, in the order of the table in §3, one change-set after another. **This plan authorizes
no other agent.** The root `AGENTS.md` wants the maintainer's word for each task. For this one it came on 2027-01-01,
and it allows the reviewer below (§5, question 1). Two more were allowed for this plan alone: one on Fable 5.2, for one
review, that of the fourth revision, and one on Opus 5.6, for the fifth.

The work orders are written for the workflow of the last plan, which the maintainer set on 2026-12-29 and has given
again for this one:
- A change-set is one commit and the unit of review. It is committed once it is reviewed and its gate is green. Nothing
  is pushed.
- One reviewer agent reviews each change-set before its gate, again and again until nothing more is found, and is kept
  for the next one. Where the two agents cannot agree, the maintainer decides.
- The gate has two cells, clang debug and gcc release.

### The loop for one change-set

1. **Read** what the work order names, the audit's rows for the files it owns, and "Error Handling" in the root
   `AGENTS.md`.
2. **Write the tests first.** Show each red, for the reason which its table gives ("The kinds of test"). Keep every
   output in the log directory and cite it from there.
3. **Change** what the work order lists, in its order, and nothing else. Use the Edit tool for existing files.
4. **Develop at clang debug,** one module at a time:
   - `make -k -j1 TOOLCHAIN=clang2010 VARIANT=debug test_utf_baselib_<name>` builds a module and runs it. The short
     names `clang` and `gcc` are not accepted.
5. **Before the review:**
   - compile the changed test modules with gcc as well, at release. gcc warns where clang does not, and a warning is an
     error;
   - run `scripts/utests/check_split.sh` and explain each line which it reports. Cases which were added or changed need
     a new capture of `inventory.json` (`src/utests/AGENTS.md`). It goes into the commit of the change-set, as in the
     last plan, and not into one of its own;
   - run each touched test module 50 times at clang debug. Where a module takes the machine's test lock, that would
     take hours, so there the new and the changed cases are run 50 times, and the whole module once.
6. **Review,** until both agents agree that nothing more has to change.
7. **Gate** (below).
8. **Records,** in the same change-set:
   - a dated line at each point of the record ("Done 2027-…, CS-46"), and the same at the places of ISSUE-3 in
     `issues/README.md` and at the rows of the audit;
   - the status column of §3;
   - what the work order names under "Documents", and what it owes Windows, in `issues/windows-matrix-handoff.md`;
   - `issues/astra-remediation-owed-work.md`, read against what has landed;
   - a search of `notes/plans/` for the items' numbers. Every statement about the present is brought in line.
9. **Report,** with what was decided on the way, and go on with the next one.

On the host of this plan the scripts of the last plan are in `~/dev/github/http2-l0-state/logs/tools/`: `gate.sh`,
`round.sh` (a round with its independent parts side by side), `quick.sh`, `gcccheck.sh`, `verify-gate.sh` and
`reach.py`, which says which modules a header reaches. The journal is `~/dev/github/http2-l0-state/journal.md`.

What is found on the way and belongs to the files at hand is fixed there. A decision which is not taken here goes to
the maintainer at once, in the shape which `AGENTS.md` asks for.

### The kinds of test

The last column of each table of tests says which kind a case is.

| Kind | How the table says it | What has to be shown |
|---|---|---|
| a defect | what the old code does wrong | red against the old code, and for that reason. Then green |
| something new | "new" | red with a stub which gives the old result. Then green |
| a control | "a control" | green on both sides. It holds what must not move |

- *A case which is green where its table says red.* Find out why before anything else changes. If its set-up never
  reaches the defect, correct the set-up and the row here, and note it in the journal. If the defect is not there, or
  it stays unclear which of the two it is, stop and ask the maintainer.
- *No fix goes in without a case which was red first,* but for the changes which a work order names as having none.
  Those are read beside the code, by both agents, and the report of the change-set lists them.
- *A case whose old code never ends* waits with a bound, notes the failure, and then lets the old code go.
- *"Today" is the code right before the change-set.*

### Rules which bite in this code

- **A log line at `warning` or `error` fails the test case which runs at that moment,** whichever thread writes it
  (`src/utests/include/utests/baselib/UtfMain.h:211-262`). So a change-set which raises the level of a line turns every
  case red which provokes it. Such a case gets
  `const bl::Logging::LineLoggerPusher pushLogger( &utest::errorToDebugLineLogger );`, or the one for warnings
  (`utests/baselib/LoggerUtils.h`), for just as long as it provokes the failure. The work orders name the cases which
  the logs of the last gate show. A red which is not among them has to be understood, and not silenced.
- **A function which becomes `NOEXCEPT` takes its overrides along.** C++ refuses an override which promises less.
- **The error infos of an exception are counted with a plain `int`.** An exception which two threads may hold is copied
  with `OwnFailure::copyOf( )`, and nothing is added to one which another thread may read.
- **The rules on errors cover the whole file which a change-set changes,** not only its lines. The audit has the
  judgement of every broad handler, and each defect there names the change-set which corrects it. That one does it. An
  earlier one which changes the same file leaves it, since the functions which some corrections need do not exist yet.
  What is found in a file and is not in the audit is corrected where it is found.
- **The pool's lock is a leaf.** Under it, call nothing which can call back.
- **The older JSON backend** is built with `make BL_USE_JSON_SPIRIT=1`. make does not see that this setting has
  changed: it does nothing for a module which is built already (*tried*, by a dry run), and a case would be green for
  the wrong backend. So delete the module's directory under `bld/<tree>/utests/` ahead of such a build, and again
  behind it.
- C++11 only; `fn( argument )` with spaces; `BL_CHK`-style checks with the wrong value first. The style of the file at
  hand wins.
- Comments say what the code does now. The history goes into the commit message and the records.
- A test waits for the thing it asserts, and never sleeps before an assertion.
- What the last plan says in its §1 of HTTP/1.1 connections which take a second request, of the defaults which a test
  has to know, and of the two thread pools holds here too (`http2-full-review-implementation-plan.md:164-178`).

### Test modules

The target is 40 MB on `win-x86-*-debug`. An object there has been 1.15 to 1.25 times as large as at clang debug on
a64, so about 33 MB here correspond to it. Measured at `7443a33`, in MB at clang debug (a64):

| Module | Size | Takes the cases of |
|---|---|---|
| `utf_baselib_utils` | 22.3 | CS-53 |
| `utf_baselib_jni` | 23.6 | CS-54b |
| `utf_baselib_tasks5`, **new** | 26.8, tried out | CS-50, CS-51, CS-54a |
| `utf_baselib_httpclient2` | 26.9 | CS-48 |
| `utf_baselib2` | 27.3 | CS-49, CS-53, CS-54a |
| `utf_baselib_rest3`, **new** | 27.3, tried out | CS-47 |
| `utf_baselib_h2profiles` | 28.6 | CS-52 |
| `utf_baselib_http4` | 29.3 | CS-47, CS-50, CS-51, CS-54b |
| `utf_baselib_httpclient15` | 29.7 | CS-46 |
| `utf_baselib_tasks6`, **new**, added by CS-54b | 30.0 | CS-54b |
| `utf_baselib_rest2`, without what goes to `rest3` | 30.1, tried out | CS-47 |
| `utf_baselib_tasks4` | 30.7 | CS-51 |
| `utf_baselib_http2` | 31.0 | CS-50 |

- *Why `tasks5`.* `utf_baselib_basictask` has room as well (23.0), but it runs without the two default thread pools,
  and some of its cases count on that. Nothing which makes a queue of its own can run there, and no task with a socket.
- *Why `rest3`.* `utf_baselib_rest2` has 32.9 now. With the six cases of CS-47 it would be at the target.

These are over the target already, and take eleven cases more between them, since no other module pays for what they
include: `utf_baselib_httpclient14` (45.0), `utf_baselib_h2client19` (39.0), `utf_baselib_h2client15` (51.0) and
`utf_baselib_messaging2` (44.8). The reason stands in the mains of the first two. The two others get it with CS-48 and
CS-58. `src/utests/AGENTS.md` says not to add to such a module. But a sibling would begin above the target too: the two
cases of CS-58 by themselves are 39.0. So the maintainer was asked, and said yes on 2027-01-01 (§5, question 1). The
question spoke of ten: one which CS-46 had as a part of another case became a case of its own. `utf_baselib_h2client4`
was 29.8 when it was measured last. Rows in a case which a module has already are fine everywhere. No other module
takes a new case. If one grows by more than 5 MB, start a sibling: the next free numbers are `tasks7`, `messaging5`,
`httpclient17`, `h2client20`, `h2profiles7`, `http6` and `rest4`.

A module which includes the new client needs the empty file `devenv7_only` in its directory. All of the above which
need it have it.

Cases move between modules three times, in CS-47, in CS-54b and in CS-60. That they still do the same work is shown by
comparing a run before the move with one behind it, over all modules which take part:

```bash
.venv/bin/python scripts/utests/utf_runlog.py --run --bld <tree> --only <modules> --capture before.json
# the move and the build, and the same command again with after.json. Then:
.venv/bin/python scripts/utests/utf_runlog.py --compare before.json --against after.json
```

### The gate

| Step | What |
|---|---|
| 1 | clang debug and gcc release: every module which includes a changed header. When a header outside `http2/` and `httpclient/` changes, that is the whole library. §3 says for each change-set which of the two it is |
| 2 | `scripts/utests/check_split.sh` |
| 3 | for a change to the client: `utf_baselib_h2profiles5` and `utf_baselib_h2profiles6` |
| 4 | when a command of `bl-tool` changed, or the client, which `commands/HttpClient.h` includes: the program itself, `make -k -j1 bl-tool` |
| 5 | the Python tests, `make pytest`, when `scripts/` changed |

The maintainer allows to build with `-j5` at clang debug and `-j3` at gcc release, and to run the tests with `-j8`, as
for the last plan (§5, question 1). Its last gate of the whole library took 45 minutes that way.

What each change-set owes Windows is in its last line, and together in §7.

## 2. Before the first change-set

| What | Why |
|---|---|
| **The first build,** the whole suite at clang debug, with a green run of it, on the commit from which the work starts. The worktree of `http2` has only the seventeen modules which were built for this plan | otherwise nobody knows whose failure a red one is |
| **The Python environment.** The worktree of `http2` has no `.venv`. `make pytest-install` makes one | the root `AGENTS.md` wants it for every script and for the Python tests |
| **Disk.** 17 GB are free. The whole suite took 4 to 6 GB at clang debug and 10 to 11 at gcc release | both trees do not fit at the same time for long. `logs/tools/gate2.sh` deletes each one, which it has built itself, when its tests have passed and their logs are copied (§5, question 1) |
| **The log directory** `~/dev/github/http2-l0-state/logs/`, with a folder for each change-set | every output goes there |
| **Pointers.** With the word to start, the status line of the record names this plan, and so does the column "Planned for" of ISSUE-2 and ISSUE-3 in `issues/README.md` | a reader of either finds the work |
| **The evidence of the review,** `logs/review-2026-12-31/analysis/` in the same place, with a `README.txt` | its probes are ready-made set-ups for the cases (Appendix B). They build against the worktree in about 8 seconds each |

All of it was done on 2027-01-01. The whole suite was built at clang debug on `0e9b21e` and ran green.

## 3. The change-sets, in order

| | Change-set | Items | Size | Gate | Needs | Status |
|---|---|---|---|---|---|---|
| CS-58 | A failure is not told as a success | **the first finding of Astra's second review** | S | library | – | done 2027-01-01 |
| CS-46 | A request leaves with the cookies of its start, and a limit is a limit | **26**, 21, 25, 15, a sentence for Astra's 22 | M | client (24 modules) | – | done 2027-01-01 |
| CS-47 | The HTTP server, the gateway and the REST server | **17**, 7 (D1), 16, 32, 36, 37, 38, D4 | M | library | – | done 2027-01-01 |
| CS-48 | What a request may say | 2, 27, 31 | M | library | – | done 2027-01-01 |
| CS-49 | The library's texts do not follow the global locale | 5 (D2) | S | library | – | done 2027-01-01 |
| CS-50 | Why a connection ended | 1 (D3), 4, 6, 28, the three deadlines of the record's §3 | L | library | – | done 2027-01-01 |
| CS-51 | A cancel which fails, or which comes at the wrong moment | 3, 9, 10, failed cancels (§3, D5), a sentence for Astra's 19, row 2.2 | M | library | CS-50 | done 2027-01-01 |
| CS-59 | The type says whose failure it is | **ISSUE-4** | M | library | CS-51 and the merge of `hotfixes` | done 2027-01-02 |
| CS-52 | Profiles made by a program, and the fidelity report | 11 with Astra's 44, 14, 41, **ISSUE-2** | M | client (38) | – | done 2027-01-02 |
| CS-53 | Error handling in `core/` and `cmdline/` | **ISSUE-3**, D6, D9 | L | library | – | done 2027-01-02 |
| CS-54a | Error handling in `messaging/` | 13, **ISSUE-3**, D8, D10, D11, the broker's part of row 2.2 | M | library | CS-50, CS-53, CS-58 | done 2027-01-02 |
| CS-54b | Error handling in `reactive/`, `tasks/`, `jni/` and the rest | **ISSUE-3**, a sentence for Astra's 33 | L | library | CS-50, CS-51, CS-53, CS-54a | done 2027-01-02 |
| CS-55 | The tests | 8, 12, **ISSUE-3**, D7 | M | the modules touched | all above | done 2027-01-02 |
| CS-56 | `bl-tool` and its standard output | §3 (Astra's 54) | S | 1 module and the program | – | done 2027-01-02 |
| CS-60 | Room in `utf_baselib_io` | found while CS-57 was prepared | S | 2 modules | – | done 2027-01-02 |
| CS-61 | A failure of HTTP/2 keeps its type on its way to a client | **ISSUE-4**, found by the review of CS-57 | S | library | CS-59 | done 2027-01-02 |
| CS-57 | The closing sweep | the statuses of everything above | S | – | all | done 2027-01-02 |

Bold: what weighs most, which is the finding behind CS-58, the two points which the record rates Medium, and the three
open issues. *Size:* S touches one or two places, M a few files with up to ten tests, L more than that.

**Why this order.** First the defect which gives a caller a wrong answer today. Then the two Medium points, each with
what lies in the same files. Then what the maintainer has decided about the record (D1 is in CS-47, D2 in CS-49, D3 in
CS-50). Then ISSUE-4, which goes on where the hotfixes have ended. Then the older code of ISSUE-3, whose HTTP/2 part
comes first, as the issue asks. The tests come behind the code which they cover. But for the needs in the table, any
change-set can move.

**Where one can stop.** After each. CS-46 and CS-47 have what an ordinary program can meet, and CS-58 what a program
with a broker or a block server of its own can.

## 4. Decisions

### The maintainer's

Taken on 2027-01-01: D4 to D8 on the findings of Fable's review, D9 to D11 on the questions 2 to 4 of §5, and D12 with
the word to start. D13 came on the evening of that day, out of the fourth revision of this plan. The numbers go on from
D1 to D3 of the record. As with D3, each which shows in the code goes there as well, in a comment which names it, so
that no later review raises it again.

| # | Decision | Reason | What would reverse it | In |
|---|---|---|---|---|
| D4 | A full queue of the broker is answered with a 503, where it was a 500 | it is an overload. The gateway answers a 503 already when its own table is full, and by D1 each 500 puts a page into the log | a client which relies on the 500 | CS-47 |
| D5 | A cancel which the system refuses is logged at `error`, and the task goes on. Only a system error is taken so, and every step of a cancel is tried | the task may still end by itself. Only Windows can refuse a cancel, and nothing is known from there yet | such a line in the log beside a task which hangs | CS-51 |
| D6 | `tryRetryOnAllErrors( )` goes, both of them | it answers `false` to every failure, which the rules on errors forbid. Nobody calls it, in this repository, in fbl or in FtApp | a program which needs it | CS-53 |
| D7 | The rule on polling in `src/utests/AGENTS.md` gets an exception, and says when a case may let time pass | for some of its states the library has no event which a case can wait for with a bound | such a loop makes a case fail without a defect | CS-55, step 7 |
| D8 | When the authorization service cannot be asked, the broker logs it at `error`, once, and again only after a check has succeeded in between | everybody is told that the sign-in was refused, and today the broker's log has no word of the reason at any level | the wish to have each failed request in the log | CS-54a, step 4 |
| D9 | The JSON reader of `core/` goes on writing a text which it cannot parse to the log at trace level. The rule "Keep secrets out" in the root `AGENTS.md` names that as its one exception, and nothing else may do it | the text is often the only trace of what the other side sent. Trace is off everywhere, so nobody meets it by accident | logs at trace level which leave the machine | CS-53, step 10 |
| D10 | A failure of the broker's own which has no code stays `AuthorizationFailed` for the client, and the broker logs it whole at `error` | every client survives this code, while one of an older version ends its connection on a code which it does not know. And a failure while the sender is being checked must never let anybody in | brokers and clients which are always of the same version | CS-58, and CS-54a, step 4 |
| D11 | An answer of the authorization service which cannot be read is logged at `error`, by the rule of D8: once, and again only after an answer which has let somebody in | as long as the service answers so, everybody is refused, as with a service which cannot be asked. Only the debug log says why today | a service which often gives such answers in the ordinary course of things | CS-54a, step 6 |
| D12 | The older JSON backend goes on telling a value of the wrong type by the text of an exception. That is the one exception from the rule "never detect a condition by the text of a message" | json-spirit gives nothing but the text. It decides the wording of the new message and whether a user sees it, and the cause goes along in either case. Only the toolchains before devenv7 build that backend | a version of json-spirit whose text differs, or one which gives a type | CS-53, step 13 |
| D13 | An exception which cannot be copied ends the process, and so does a `std::bad_exception`, which is what the language leaves in the place of one. Also where the failure is only read, to write it to the log or to ask for its code. So `cpp::safeRethrowException( )`, `eh::diagnostic_information( )` and `eh::errorCodeFromExceptionPtr( )` stay as they are in this | in practice a copy fails for want of memory. The code does not expect that and cannot handle it, and nobody knows what has failed. So the process ends, as it does wherever an exception meets a block which may not throw. Astra's third review of this plan wanted the process to go on there, and the first versions of the fourth revision had it so | a case in which a copy fails for another reason, and the code knows what to do then | CS-53, step 1; CS-54b, step 1 |

P28 below was put to the maintainer too, since ISSUE-2 leaves it open. It holds.

### Taken while planning

Each has a clear answer, so none of the others was put to the maintainer, who can overrule any of them. The numbers go
on from the last plan's P19.

| # | Decision | Reason | What would reverse it | In |
|---|---|---|---|---|
| P20 | A session's request task makes its first hop twice: at `createRequestTask( )` without the cookies of the jar, to refuse what cannot be sent, and for good when it is scheduled | the task has to have a hop before it runs, since every question about its state goes to the hop | a request whose making costs so much that twice is too often | CS-46 |
| P21 | `isArmed( )` and the pool's `isEnabled( )` ask whether a duration is above zero. The six other tests of this kind, which count whole milliseconds, stay (`TcpSslBaseTasks.h:133`, `ClientConnectionTaskBase.h:544`, `Http1ConnectionTask.h:2166`, `HttpServer.h:97` and `:349`, `Http2ConnectionTask.h:798`) | those are settings which somebody writes down. Nobody hands the rest of a limit to them. `isEnabled( )` also serves one such setting, the pool's `establishmentTimeout`, and does no harm there | a program which hands on a rest | CS-46 |
| P22 | The pool refuses a zero among its four limits, with an `ArgumentException` | the alternative, to take zero for "no limit", would make two meanings of the same number: `maxRetriesPerRequest` has a zero which means none | – | CS-46 |
| P23 | The gateway's 504 and every 4xx stay at debug level, also where the text of the failure is new | D1 says so | – | CS-47 |
| P24 | A 205 goes out with `Content-Length: 0` | a client cannot know from this status that no content follows (RFC 9112 6.3) | – | CS-47 |
| P25 | A request's URL needs a scheme and a host over both protocols, and a `TRACE` may have neither content nor `Authorization`, `Cookie` or `Proxy-Authorization`. The method as such stays allowed | one rule for both drivers, as CS-13 decided for the method and the host. Browsers refuse `TRACE`, but a program may need it | a user of the HTTP/1.1 driver alone with a URL such as `//example.com/p`, which works today | CS-48 |
| P26 | One function in `TcpSocketCommonBaseT` gives a cancel its reason, for every deadline of a connection, and that class chains it to the failure. `ClientConnectionTaskBase` gives up its own | all six deadlines belong to tasks which derive from it, so the root of every task stays as it is | a deadline of a task without a socket | CS-50 |
| P27 | Where the cancel of a server's acceptor is refused, the acceptor is closed. Everywhere else D5 holds, also in the two drivers: the line in the log, and no close | a close ends every operation, on every platform, and each use of an acceptor is under the task lock. In the drivers a close on the strand would write the socket's handle while the thread which cancels reads it without a common lock (`tasks/TcpStrandedStreams.h:227`, `tasks/TcpSslStrandedStreams.h:276`) | such a line in the log of a driver whose connection hangs | CS-51 |
| P28 | At which level the fidelity report is logged is a setting of the process and not of a session | what was logged already is remembered for the process, so two sessions could otherwise disagree | two parts of one program which want different levels | CS-52 |
| P29 | `BL_NOEXCEPT_END( )` ends the process with `what( )` in the first line, as it does today, and with the whole diagnostics of the exception behind it | these are the last words of the process, and nothing else is left of the failure. Who looks for the line of today still finds it | a program which the added lines disturb | CS-53 |
| P30 | The thread pool loses its setting `abortIfUnhandled` | it never did what its name says, and its only effect was to drop a failure of the destructor | a program which sets it to `true`: the compiler shows it | CS-53 |
| P31 | The file storage of chunks goes by the error code. "No such file" means that the chunk is gone. So does "access denied" on Windows while a chunk is looked for or loaded, and there a real one still reads as "the chunk does not exist", as it does today | on Windows a file which is just being deleted gives "access denied", and its code does not tell it from a real one. Any other answer would end the server over an ordinary race | a chunk on Windows which is there and cannot be read | CS-54a, step 3 |
| P32 | The library gets no hooks for tests. A loop which asks the library for a state stays, by D7, where no event for it can be waited for with a bound | the alternative is code in the library which only tests call | as D7 | CS-55 |
| P33 | The failure of a fan-out's last flush is logged as a warning | so does every cleanup in the library on which nothing depends | – | CS-54b, step 3 |
| P34 | `bl-tool http request` goes on ending its output with a line break | the maintainer decided on 2026-12-25 that the newer command writes a body exactly as it came, and the older one kept its routine (`issues/l8-s8-2-bl-tool-command-design.md`, §3.5) | somebody who saves binary content with the older command | CS-56 |
| P35 | Java goes on getting only the message of a failed callback. The log has the whole, at debug level | the failure does not end there. Java gets it as an exception, and whoever handles that decides | a Java program whose operators cannot switch debug on | CS-54b, step 7 |
| P36 | The text for an HTTP/2 error code without a name is written plainly as well, and so are the line of `utils::ExecutionTimer` and the version of a plug-in. The two functions which write a size and a percentage for people still follow the locale | D2 is about messages and the log | – | CS-49 |
| P37 | Where several things fail together and one failure goes on, each of the others goes to the log, whole and at debug level. So does that of a task which a queue throws away before anybody has asked for it. No line is needed for a cancel with nothing behind it but cancels (`net::isBareCancel( )`, CS-54a), for a failure which the task itself calls expected, for one which another try follows, and for that of a task with a name, which writes it itself unless it calls it expected. A deadline which cancels a task writes a line of its own (CS-50), so nothing is lost there either. The text which a server has sent with its `GOAWAY` is left out of each such line | the rules on errors want each failure to stay diagnosable. A bare cancel is what the first failure brings about, but one with a reason behind it is the reason's only trace (CS-50). A failure which is tried again is handled, as the rules have it. And the design promises that the client never logs that text (`http2-design.md:1589`) | debug logs in which such lines get in the way | CS-54b, step 4 |
| P38 | Where a failure has no code which a client can be told, the client of a messaging server hears `AuthorizationFailed`, and that of a storage hears only that the server has failed. *Changed while CS-58 was done:* no code was to be made up anywhere | in messaging one connection carries the messages of many, and a client ends it over a failure without a code. It is the reason of D10, and it holds just as well where the callback of a recipient fails. A storage's client has its connection for itself, and a code would say something which nobody knows | a proxy of chunks which cannot be updated and stands in front of a newer server. It takes a failure without a code for a success, as it does today | CS-58 |
| P40 | The fidelity report counts as logged when its line was handed to the log, whether or not a line logger was there to take it. P39 was dropped, and its number is not used again | to take the mark back would need an answer of `BL_LOG( )`, or a second way into the log beside it, for a program which has taken its line logger away and puts it back later. All that such a program misses is one line for each profile, and `FidelityReport::render( )` gives it the report at any time | a program which swaps its loggers and needs that line | CS-52, step 6 |
| P41 | The type of an exception says whose failure it is. *The network or the other side:* an `HttpException` in the HTTP clients, a `SystemException` where there is a code, a `TimeoutException`, and a `ServerNoConnectionException` where nobody can be reached. Not an `InvalidDataFormatException`, of which the REST server makes a 400. *What the caller hands in:* an `ArgumentException` or a `NotSupportedException`. *A limit which the caller has set:* a `BufferTooSmallException`. *Misuse, a broken invariant, and what nobody expects:* an `UnexpectedException` | a program decides by the type whether to try again. These are the types which most of the code uses so already | a type of its own for failures of the network, which all of them would share | CS-59 |
| P42 | In code which is older than the devenv7 work a type changes only where a failure of the network or of the other side looks like a defect. A wrong argument there stays the `UnexpectedException` of `BL_CHK( )` | the first is what ISSUE-4 is about. The second would change what programs catch in some hundred places, and nobody tries again after a wrong argument | a program which has to tell its own wrong arguments from defects | CS-59 |

## 5. Questions for the maintainer

All four are answered.

1. **The word to start.** *Given by the maintainer on 2027-01-01, as recommended: for all of it, by the workflow of the
   last plan, on the branch `http2`, one commit for each change-set, with a fresh reviewer. The four permissions below
   were asked for one by one, and each got a yes. The last one is D12.*
   - *What it is.* This plan allows nothing by itself. It needs the word for the work, for the reviewer agent, for
     commits, and for the branch.
   - *Risk and reach.* None beyond the branch. Nothing is pushed. But the plan changes headers which every program with
     the library runs through. `core/CPP.h` and `core/ErrorHandling.h` have the widest reach: the last words of every
     such process change, and the function which writes out a failure no longer ends the process over a broken chain
     (CS-53). Next are the base classes of every connection, `tasks/TcpBaseTasks.h` and `tasks/TcpSslBaseTasks.h`
     (CS-50, CS-51), that of every task, `tasks/TaskBase.h`, in which two log lines change (CS-51), and the queue,
     which writes to the log what it dropped (CS-54b).
   - *What a client of a program can notice,* beyond better texts. The sender of a message hears that its processing
     has failed, where it was told of a success (CS-58). And where the broker cannot dispatch a message, the sender
     hears `AuthorizationFailed` and keeps its connection, which it loses today (CS-54a, by D10).
   - *What had to be decided.* Whether the workflow of the last plan holds here too (§1, "Who does the work"); which
     change-sets the word covers; whether it covers those headers; the branch, since `http2` and `lazari2` have the
     same code now; and whether the reviewer of the last plan goes on or a fresh one begins. And four things for
     which the rules of the repository want the maintainer's word:
     - *cases in test modules which are over the size target* (§1, "Test modules"). There are ten;
     - *the gate:* `-j5` at clang debug, `-j3` at gcc release and the tests with `-j8`, as for the last plan. And that
       its script deletes the build tree of the first cell, which it has made itself, when that cell has passed. *The
       second tree as well since the evening of 2027-01-01, by the maintainer's word, once the logs of its tests are
       copied;*
     - *the words "a span which it measures"* in the rule on waiting (D7). They are not the maintainer's own, and
       CS-55, step 7, says what they are for;
     - *an exception from the rule "never detect a condition by the text of a message"* for the older JSON backend,
       which the toolchains before devenv7 build. It tells a value of the wrong type by the text which json-spirit
       throws, and that library gives nothing else. The text decides the wording of the new message and whether a user
       gets to see it, and the cause goes along in either case. Without the exception the accessors of that backend
       have to check the type themselves (CS-53, step 13).
   - *What was recommended.* The same workflow, for all of it, on the branch `http2` in its worktree, with one commit
     for each change-set, its new `inventory.json` included, and a yes to the four. It gives those headers what the
     design asks for its core base classes (`http2-design.md`, §3.8): each change lands with its tests, and the whole
     suite is its gate. And a fresh reviewer, since the context of the old one is nearly used up. Reverse: you want to
     look at each change-set before it is committed, or to have those headers by themselves.
2. **May a JSON text which cannot be parsed go to the log at trace level?** *Answered by the maintainer on 2027-01-01,
   as recommended: yes. It is D9.*
   - *What it was about.* Both JSON backends write such a text to the log, up to a limit, whatever is in it
     (`core/detail/BoostJsonImpl.h:367`, `core/detail/JsonSpiritImpl.h:747`). It can be a message with a token in it.
     The maintainer had decided on 2026-09-04 that trace level is right for it. The rules on errors, which are newer,
     allow no credential in a log of any level. So one of the two had to give way.
   - *What it costs.* Whoever switches trace on can find a token in the log, if a message which has one is broken.
   - *What was not taken.* To log the size of the text and the place of the fault, and no more.
   - *The messages of a conversation* are another matter, and D9 allows nothing there. The record had put the same
     question for them. But the operator which writes them leaves the sender's identity out, and has a placeholder for
     the payload (`messaging/MessagingUtils.h:1287-1345`). `IO_MessagingSecretsNeverReachTheLogTests` (messaging3)
     holds that.
3. **Does an internal failure of the broker stay a refused authorization?** *Answered by the maintainer on 2027-01-01,
   as recommended: yes, and it is logged. It is D10.*
   - *What it was about.* When something fails in the broker and the failure has no code of its own, such as a lack of
     memory or a defect, the client is told `AuthorizationFailed` (`messaging/BrokerBackendProcessing.h:526`,
     `messaging/BrokerDispatchingBackendProcessing.h:384`). A client of the gateway sees a 401. A comment says that it
     is meant so, and not why.
   - *What it costs.* A user is told to sign in again, which cannot help. Whoever looks for the cause finds it in the
     broker's log from now on, whole and at level `error`, as D1 has it for a server.
   - *What was not taken.* A new code. The broker has four (`messaging/BrokerErrorCodes.h:39-58`), and none of them
     means a failure of its own. A client of an older version does not know a new one, and ends its connection on it,
     where it goes on after a refused authorization (`messaging/TcpBlockTransferClient.h:1646`).
   - *How it tells its own failure from a refusal,* which has no code either and is ordinary. Not by the state of its
     task, as this plan had it first: a sender is refused in three of them, by the cache (`Preparation`), by the
     authorization task (`Authorization`), and behind it, when the answer of the service is read (`Dispatch`). So the
     calls which check the sender are marked, and what comes from anywhere else is the broker's own (CS-54a, step 4).
     When the service cannot be asked at all, D8 holds.
4. **Is an answer of the authorization service which cannot be read logged as well?** *Answered by the maintainer on
   2027-01-01, as recommended: yes, at `error`, by the rule of D8. It is D11.*
   - *What it was about.* The service answers, but not in the way which its configuration expects: the error page of a
     proxy with status 200, for instance. D8 is about a service which cannot be asked. This plan had taken such an
     answer for an ordinary refusal, of which only the debug log has a word.
   - *What it costs.* A line at `error` each time this begins. Three cases of the tests get the logger for errors.
   - *What was not taken.* To have the broker tell the two apart. Only the library's own service gives a refusal a mark
     of its own (`errinfo_service_status`, `security/AuthorizationServiceRest.h:784`). One of a program's own may
     refuse with the same exception as for an answer which it cannot read.

## 6. The work orders

Paths are relative to `src/include/baselib/`, unless they begin with `src/`. `…Tests (module)` names the module without
`utf_baselib_`. "Red today because" says what the case shows against the code as it is right before its change-set.

### CS-58 — a failure is not told as a success

**Items:** the first finding of Astra's second review, which is on no list and belongs to ISSUE-3. **Size:** S.
**Gate:** library. **Depends on:** nothing. Its number is the next free one, and it is done first.

**Owns:** `chk4ServerErrors( )` in `messaging/TcpBlockTransferServer.h`; one function each in
`async/AsyncExecutorWrapperBase.h` and `messaging/AsyncMessageDispatcherWrapper.h`. Tests: `utf_baselib_messaging2`,
and rows in `utf_baselib_io` and `utf_baselib_messaging`.

**Read first:** `messaging/TcpBlockTransferServer.h:255-395`, `:1355-1385`;
`messaging/TcpBlockTransferCommon.h:140-163`; `messaging/TcpBlockTransferClient.h:272-318`;
`messaging/BackendProcessingBase.h:143-290`; `messaging/BrokerDispatchingBackendProcessing.h:72-140`, `:305-390`;
`src/utests/utf_baselib_messaging2/TestServerMonitoring.h:239-420`; the probe `AckProbe.cpp` with what it printed, and
the sketch `ack-fix.sketch.diff` (Appendix B).

**Today.** A block server tells its client of a failure by a bit in its answer and a code beside that. For a
`ServerErrorException` it sets the bit only where it has a code to send: an errno, or an error code of the generic
category (`messaging/TcpBlockTransferServer.h:275-356`). Where the exception has neither, the answer leaves without the
bit, and the client takes it for a success (*tried*, `logs/plan-review-astra2-2027-01-01/ack.txt`):
- *A message.* A program can bring a processing backend of its own and leave the dispatching to the broker, as
  `BackendProcessingBase` does unless it is told otherwise (`messaging/BackendProcessingBase.h:304`). When its task
  fails with an exception without a code, or with a code of the operating system's, the sender is told that the message
  was delivered. By the code, so is one whose message was processed well and could not be sent on, because the
  connection to the recipient broke.
- *A sign-in.* When the callback which checks a client throws a `ServerErrorException` without such a code, the client
  counts as signed in, and the server takes its chunks. Every other exception gets a code on the way
  (`messaging/AsyncExecutorWrapperBlocks.h:455`), and refuses the client.
- *The state of a server.* The client gets a broken connection and no reason.
  `Test_AsyncDataChunkStorageStatsUncodedException` describes that, and names the defect.
- *A chunk,* by the code, where a storage of a program's own refuses it with such an exception.

The broker's own backend dispatches by itself, and what it throws has a code. The one behind a messaging client hands
on what the client's callback for incoming messages throws. So a program is exposed only by a backend, a callback or a
storage of its own. No program on the host of this plan has one.

**The change**

1. **Each failure sets the bit.** In `chk4ServerErrors( )` a `bool isFailed` says whether a `ServerErrorException` was
   caught. It is set at the top of that handler, and cleared where the failure is ignored on purpose
   (`IgnoreIfNotFound`, `messaging/TcpBlockTransferServer.h:313`). At the end `if( isFailed )` takes the place of
   `if( errorValue )`. The code goes along as now, and is zero where there is none. The protocol has that case, and the
   client says "Unexpected server error has occurred" to it. The note at the top of the function says all this.
2. **In messaging each failure has a code (P38).** Where the exception has none which a client can be told,
   `chk4ServerErrors( )` asks the async wrapper, which says already how its server treats failures
   (`stopServerOnUnexpectedBackendError( )`). `defaultServerError( )` is new in `AsyncExecutorWrapperBase`, where it
   answers `eh::errc::success` for "none". `AsyncMessageDispatcherWrapper` answers
   `BrokerErrorCodes::AuthorizationFailed`.
3. **A remove which ignores what is not there goes by the condition.** A storage can hand on the code of the operating
   system. Until now the client was told of a success for every such code, also for "no such file", which it has asked
   to ignore. So where there is no value to compare, the error code itself is compared with the condition.

**What the implementation adds.** Step 2 was another one at first: the third place of the broker
(`messaging/BrokerDispatchingBackendProcessing.h:116`) was to give the default code, and a `ServerErrorException`
without one was to go out as the bit alone. The review of the change showed by runs what comes of that
(`logs/reviewer/cs58/proxy.txt`, `peer.txt`). The messaging client which hears it ends its connection
(`messaging/TcpBlockTransferClient.h:1646`), and fails all which waits in it with the same exception. Where that client
belongs to a broker or a proxy of an older version, each of those senders is told of a success. So one message which
fails would have cost others theirs. With the server itself giving the code, the third place needs none.

**Traps**
- A proxy of an older version stands between a client and a storage in some deployments. It takes an answer without a
  code for a success, as it does today, since its own server has the same gap. So these proxies have to be updated as
  well. The release notes say so. In messaging nothing of the kind is needed.
- Each code beside the bit goes out as it did, and so does the code for a chunk which is not there. Nothing changes for
  a failure which has one.
- The cases use the fixed ports of the suite, so they take the machine's global test lock.

**Browser profiles:** not concerned.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `Messaging_AFailedMessageIsNotAcknowledgedTests` (messaging2, a new file `TestBlockServerFailures.h`) | as the first part of `AckProbe.cpp`: the real broker over cleartext, with a backend whose task throws. Rows: with an errno; with a generic error code and no errno; without a code; with a code of the system's; a `ServerErrorException` without one. For each, what the sender's transfer gives, whether a messaging client goes on after it (`BrokerErrorCodes::isExpectedException( )`), and that a second message on the same connection gets an answer of its own | the last three have succeeded. The first two are controls |
| `Messaging_AFailedCheckLetsNobodyInTests` (messaging2, the same file) | as its second part: a server which takes chunks only from a client who has signed in, and a callback which throws nothing, `permission_denied`, an exception without a code, a `ServerErrorException` without one, and one with a code of the system's. Whether the client is signed in, and what becomes of a chunk behind that | the last two are let in, and the chunk is stored. The others are controls |
| `Test_AsyncDataChunkStorageStatsUncodedException` (messaging2), changed | its parts (1) and (2): the client gets a `ServerErrorException` which says "Unexpected server error has occurred", without an errno. And a part (2b), where the callback has written something before it fails | it gets a failure of the transport, and in (2b) what was written, as a success |
| `IO_BlockTransferRemoveIgnoreIfNotFoundTests` (io), a part more | a storage whose `remove( )` fails with "no such file" of the generic category and of the system's, with another code of the system's, and without one | the last two are told as a success. The others are controls: the second one is red with step 1 alone |
| `MessagingAsyncDispatcherWrapperContractTests` (messaging), two rows more | `defaultServerError( )` of both wrappers | new |

**Existing tests which change:** the first two parts of `Test_AsyncDataChunkStorageStatsUncodedException`, with its
note on the defect. The sketch for steps 1 and 2, as the plan had them, was run with `utf_baselib_messaging`,
`utf_baselib_messaging2`, `utf_baselib_messaging3`, `utf_baselib_io`, `utf_baselib_io2` and `utf_baselib_rest`, and no
other case turned red.

The main of `utf_baselib_messaging2` has no word on its size yet. It gets one: 48.3 MB at clang debug (a64) with the
two cases, 44.8 without them, for the broker, a block server and their client together. A sibling with these two cases
alone would have 39.

**Documents:** the audit; a new section of the release notes: who is concerned, what the sender of a message hears now,
that a client without a valid sign-in is not let in any more, and the proxies.

**Windows:** run `utf_baselib_messaging2` and `utf_baselib_io`. Nearly every error of the operating system is one without
a generic code there, so more failures take this way than on Linux. And the second one relies on how Windows maps its
codes 2 and 5.

### CS-46 — a request leaves with the cookies of its start, and a limit is a limit

**Items:** 26 (Medium), 21, 25, 15, and the sentence for Astra's 22. **Size:** M. **Gate:** the modules of the client
(24), since only headers of `httpclient/` change. **Depends on:** nothing.

**Owns:** in `httpclient/`: `SessionRequestTaskT` and the documentation of `createRequestTask( )` in `ClientSession.h`;
`isArmed( )`, `timeLeft( )` and `failWith( )` in `HttpClientRequestTask.h`; the constructor, `isEnabled( )` and two
comments in `ConnectionPool.h`; one comment in `SimpleHttp2Task.h`. Tests: `utf_baselib_httpclient14`,
`utf_baselib_httpclient15`, `utf_baselib_h2client4`.

**Read first:** `ClientSession.h:1540-1660`, `:1743-1860`, `:1883-1945`, `:2453-2640`; `tasks/TaskBase.h:430-500` (the
wrapper, and its lock); `HttpClientRequestTask.h:130-150`, `:705-835`, `:2130-2200`, `:2590-2615`;
`ConnectionPool.h:185-235`, `:390-450`, `:965-1040`;
`src/utests/utf_baselib_httpclient14/TestClientSessionRequestLife.h`, all of it.

**Today**
- The constructor of `SessionRequestTaskT` makes the first hop (`startHop( m_budget )`, `ClientSession.h:1666`).
  `startHop( )` calls `prepareRequest( )`, which reads the cookie jar (`:1777`). So the cookies are those of
  `createRequestTask( )`. The budget had the same fault until CS-31, which moved its start into `scheduleNothrow( )`
  (`:2453`).
- `isArmed( )` (`HttpClientRequestTask.h:146`) and the pool's `isEnabled( )` (`ConnectionPool.h:1037`) ask whether a
  duration has a whole millisecond. So one of 500 microseconds is no limit.
- The pool takes a zero in each of its four limits (`ConnectionPool.h:976`), and then never opens a connection, or
  never a second stream.
- `failWith( )` (`HttpClientRequestTask.h:2144`) returns without a word when the request has ended, or has a failure
  already.

**The change**

1. **The jar is read when the task starts.** `prepareRequest( )` gets the value of the jar as an argument, and no
   longer reads it. `startHop( )` gets a second argument, which says whether the jar is read:

   ```cpp
   void startHop(
       SAA_in      const time::time_duration&      remaining,
       SAA_in      const bool                      isJarRead
       )
   {
       advanceFetchSite( m_next.url() );

       m_request = prepareRequest(
           m_next,
           isJarRead ? m_plan.state -> cookieJar.cookieHeaderValue( m_next.url() ) : std::string()
           );
       // the rest as it is
   ```

   The constructor says `false`, and everybody else `true`. The comment on `isHttpApi` (`ClientSession.h:1772`) moves
   along with the read.

2. **The first hop is made when the task is scheduled for the first time,** in the branch of `scheduleNothrow( )` which
   starts the clock, under the lock which is held there already:

   ```cpp
   m_wasScheduled = true;

   if( ! m_budget.is_special() )
   {
       m_deadline = time::microsec_clock::universal_time() + m_budget;
   }

   try
   {
       /*
        * The hop which the constructor made has shown that the request can be sent, and stood in until now. It was
        * made without the cookies of the jar, and it is no attempt
        */

       m_attempts = 0U;

       startHop( m_budget, true /* isJarRead */ );

       if( m_cancelRequested )
       {
           m_hop -> requestCancel();
       }
   }
   catch( std::exception& )
   {
       /*
        * Nothing may be thrown from here, so the task fails with it, in place of the hop
        */

       failInPlaceOfTheHop( std::current_exception() );
   }
   ```

   `failInPlaceOfTheHop( )` is new and private. It sets `m_isChainOver` and wraps a `SimpleTaskImpl` which rethrows the
   exception. The branch for a second run (`ClientSession.h:2468`) uses the same function, with its
   `UnexpectedException`. `startHop( )` gives the hop its deadline itself, so the line
   `m_hop -> deadline( m_deadline )` goes.

3. **The texts.** The documentation of `createRequestTask( )` (`ClientSession.h:190-213`) says that the request is
   checked there and that its cookies are those of the moment when it starts. That of `ClientRequestTask::request( )`
   says that the request has no cookie of the jar before that. The class note of `SessionRequestTaskT` and the comments
   at the constructor and at `m_attempts` are brought in line.

4. **A limit below a millisecond is one.** Both functions become
   `return ! duration.is_special() && duration > time::time_duration( );`. The timers take microseconds. The comment at
   `isTimedOutAtOnce( )` of the facade (`SimpleHttp2Task.h:859`) says that the session would not arm a timer for less
   than a millisecond. Afterwards it says: a session takes a zero for no limit. The function stays as it is, since the
   old task's timer fires at once for such a timeout. `isEnabled( )` also serves the pool's `establishmentTimeout`
   (`ConnectionPool.h:1930`), where nobody writes down less than a millisecond.

   `timeLeft( )` (`HttpClientRequestTask.h:2598`) rounds a rest up to a millisecond, because a smaller one would have
   armed no timer. That reason is gone. It returns `deadline - now`, and its note loses the sentence on it.

5. **The pool refuses a zero** among `maxConnectionsPerKey`, `maxConnectionsPerKeyHttp11`, `maxTotalConnections` and
   `maxStreamsPerConnection`, with an `ArgumentException` which names the four and says that a zero does not mean "no
   limit". The check stands beside the two others of the constructor. The comment at the four members
   (`ConnectionPool.h:218`) says so too.

6. **What `failWith( )` cannot take goes to the log,** whole and at debug level, as in `runDeferred( )`
   (`HttpClientRequestTask.h:801`). Only where `isExpected` is false: a cancel or a timeout behind the end of a request
   is ordinary and says nothing new. Both early returns do it.

7. **A sentence at `ConnectionAttempt::driver`** (`ConnectionPool.h:417`): the pool calls it under its own lock, so it
   may neither throw nor call the pool.

**Traps**
- *A cancel can come before the first schedule, or during it.* `requestCancel( )` sets `m_cancelRequested` and then
  hands the cancel to the wrapped task, for which it takes the same lock. So either it waits for the lock and reaches
  the new hop, or it came before and the flag says so. Ask the flag behind `startHop( )`, and not ahead of it. Both may
  happen, and a second cancel does nothing.
- *`startHop( )` counts an attempt.* Without the reset a request would have one try fewer. No case counts the tries of
  a session's request today, so the table has one.
- *The constructor must not read the jar in any way.* Each read counts as a use of every cookie which it gives out
  (`CookieJar.h:1059`), and decides which cookie goes when the jar is full.
- `scheduleNothrow( )` runs under the lock of the caller's queue. Nothing in `startHop( )` may reach the pool, and
  nothing does: making a request task only stores the pool. The jar's lock is a leaf. The registry of the decoders has
  none, on purpose: it is only read once its session has been made (`ContentDecoder.h:444`).
- `advanceFetchSite( )` runs twice for the first URL. It leaves the value where it was for a hop which it has seen.
- `eh::diagnostic_information( )` writes into the exception which it prints. What `failWith( )` gets is the request's
  own.
- The line of step 6 may not have the text which a server has sent with its `GOAWAY` (`errinfo_http2_debug_data`),
  since the design promises that the client never logs it (`http2-design.md:1589`). It cannot: behind the end of a
  request nothing of the connection's or of the pool's reaches `failWith( )`, because `answerOnClosed( )` and
  `applyAcquired( )` return first. Keep it so.

**Browser profiles:** the value of `cookie` can differ for a request which waited between its making and its start. Its
place, and everything else, stays. `utf_baselib_h2profiles5` and `utf_baselib_h2profiles6` must pass unchanged.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `ClientSession_TheCookiesAreThoseOfTheStartTests` (httpclient14) | an `Http1Peer` which answers `/login` with `Set-Cookie: login=1; Path=/`. Two requests are made first and then run, one after the other: `/login` and `/behind-the-login`. Two more are made while the jar has the cookie: one runs at once, the other after `cookieJar( ).clear( )`. Read the `cookie` fields which the peer received | `/behind-the-login` has none, and the one behind the `clear( )` still has it. The one which runs at once is a control |
| `ClientSession_EachTryReadsTheJarTests` (httpclient14) | a `DirectedPeer` which refuses the first stream (`REFUSED_STREAM`), and a jar which changes before it does | a control: each try has read the jar for itself |
| `ClientSession_ARequestWhichDoesNotRunLeavesTheJarAloneTests` (httpclient14) | a jar with `maxCookiesPerDomain( 2U )` and the cookies `a` for `/a`, ten seconds old, and `b` for `/b`, five seconds old (`setCookie( )` takes the time). Make a request to `/a` and do not run it. Add `c` | `b` is gone and `a` is there, since making the request had used `a` |
| `ClientSession_ARefusedRequestHasFourTriesTests` (httpclient14) | a `DirectedPeer` which answers each request with `RST_STREAM( REFUSED_STREAM )`, and the default policy. Count the requests which reach it | a control, which catches the second trap: four |
| `ClientSession_ACancelAheadOfTheStartTests` (httpclient14) | `requestCancel( )`, then the run | a control, which catches the first trap: the task fails with `operation_aborted`, and the peer hears nothing |
| `HttpClientRequestTask_ATimeoutBelowAMillisecondTests` (httpclient15) | a pool stub which never answers, and a total timeout of 1, 500, 999 and 1,000 microseconds | the first three never end. Wait with a bound, and cancel then. The last is a control |
| `H2Pool_ATimeoutBelowAMillisecondTests` (h2client4) | a factory whose connection never becomes usable, a waiting request with 500 microseconds | it waits until the test gives up |
| `H2Pool_AZeroAmongTheLimitsIsRefusedTests` (h2client4) | a pool with a zero in each of the four, one after the other | the constructor accepts it |
| `HttpClientRequestTask_ALaterFailureIsLoggedTests` (httpclient15) | as probe A15: with the threads of the general pool held, the connection asks for more of the upload and then ends; the source throws. And the source alone, as a control | the source's failure is neither in the task's exception nor in the log |

No case can make `startHop( )` fail at the start only: what it checks was checked at `createRequestTask( )`. So the
handler in step 2 has none.

**Existing tests which change:** `HttpClientRequestTask_WhatIsLeftTests` (httpclient15,
`TestHttpClientRequestTaskLife.h:436-460`). Of 999 microseconds and of one, that much is left, and no millisecond. Its
note loses the word on rounding. No test reads the cookies of a request which has not run.
`SimpleHttp2_ATimeoutOfZeroTests` (h2client18) holds the facade's own rule.

**Documents:** design §5.6 gets a dated line on when the jar is read, and §5.7 one on limits below a millisecond. The
release notes get nothing: the client is new.

**Windows:** nothing beyond the matrix.

### CS-47 — the HTTP server, the gateway and the REST server

**Items:** 17 (Medium), 7 with D1, 16, 32, 36, 37, 38, and D4. **Size:** M. **Gate:** library. **Depends on:** nothing.

**Owns:** `httpserver/HttpServer.h` (`scheduleStdErrorResponse( )` only), `httpserver/Response.h`; `rest/RestUtils.h`,
`rest/BaseRestServerProcessingContext.h`, `rest/HttpServerBackendMessagingBridge.h`;
`examples/echoserver/EchoServerProcessingContext.h`. Tests: `utf_baselib_rest2`, the new `utf_baselib_rest3`,
`utf_baselib_http4`, and a row in `utf_baselib_rest`.

**Read first:** the files above as far as the steps name them; `src/utests/utf_baselib_rest2/RestBridgeTestUtils.h` and
`TestRestServerReplies.h`; `src/utests/utf_baselib_http4/TestHttpServerAnswers.h:505-680`; section 18 of the release
notes.

**Today**
- `scheduleStdErrorResponse( )` (`HttpServer.h:655`) logs each failure at debug level, before it asks the backend for
  the answer. `processingImpl( )` of the REST server logs its failures at debug level too
  (`BaseRestServerProcessingContext.h:460`), and so does `getHttpResponse( )` of the gateway for a reply which it
  answers with a 502 (`HttpServerBackendMessagingBridge.h:1182`).
- The task which sends the REST server's reply follows the processing in every case
  (`BaseRestServerProcessingContext.h:527`).
- A request in the REST server is a chain of tasks: one reads the message, one processes it, and one sends the reply.
  None has a name, and a task without a name writes no failure to the log. Their queue keeps none of them (`:121`), and
  nobody asks for what has become of them. So a message which cannot be read, and a reply which cannot be sent, leave
  no word in any log, whatever its level (*tried*, `logs/plan-review-astra2-2027-01-01/rest.txt`).
- The echo server shows its own protocol part, token included, for `/responseMetadata` and `/cookie/…`
  (`EchoServerProcessingContext.h:450`).
- The gateway writes the protocol part of a rejected reply to the log as it came
  (`HttpServerBackendMessagingBridge.h:766`, `:797`).
- The gateway's time limit and its own end fail a request with the same exception (`:326`, `:703`).
- `updateHttpStatusFromException( )` (`RestUtils.h:74`) changes the status also where an `HttpServerException` names
  it, when both formatters call it (`:339`, `:369`).
- `canHaveContent( )` (`Response.h:67`) knows the 204 and the 304 only.
- A full queue of the broker is a 500 (`RestUtils.h:118`), as is a message which the broker cannot read. An unknown
  peer is a 503, and so is the gateway's own full table.

**The new test module comes first.** `utf_baselib_rest3` is made out of `utf_baselib_rest2`, as `src/utests/AGENTS.md`
has it:
- `TestRestServerReplies.h` goes there with `git mv`, with its eight cases and their recipes in `notes.txt`.
- `RestBridgeTestUtils.h` goes to `src/utests/include/utests/baselib/`, since both modules use it. Only the lines which
  include it change.
- Show both modules green, with the same cases and the same numbers of checks as before, ahead of everything else. §1,
  "Test modules", has the two commands for it. Then capture `inventory.json` anew.

**The change**

1. **D1 in the HTTP server.** The level depends on the status which really goes out, and the formatter can change it:
   the gateway makes a 503 of an unknown peer, for example. So the answer is made first, and the failure is logged
   behind it: at `error` when the answer is a 500, and at debug level otherwise. When the answer cannot be made, the
   failure would be lost. So a scope guard logs it at `error` in that case, and is dismissed when the answer is there:

   ```cpp
   const auto logFailure = [ & ]( SAA_in Logging::Channel& channel ) -> void { /* the text of today */ };

   auto guard = BL_SCOPE_GUARD( { logFailure( Logging::error() ); } );

   auto response = m_backend -> getStdErrorResponse( httpStatusCode, eptr );

   chkReturned( response );

   guard.dismiss();

   logFailure( http::Parameters::HTTP_SERVER_ERROR_INTERNAL == response -> status() ?
       Logging::error() : Logging::debug() );
   ```

   The line with the answer itself stays at debug level. A comment at the last statement says why a 500 alone is an
   error, and names D1 of the record. The places of the steps 2 and 3 refer to it.

2. **D1 in the REST server.** `processingImpl( )` works out the status first. The line goes to `error` when it is a
   500, and stays at debug level otherwise.

3. **D1 in the gateway.** The line on a reply which cannot be used goes to `error`.

4. **No reply where there is none (16), and no failure of which nobody hears.**
   - The chain goes into a small class of the REST server, `RequestTask`, which is a `tasks::WrapperTaskBase` as
     `DispatchingTaskT` of the broker is one. Its `continuationTask( )` goes along the chain with
     `handleContinuationForward( )` and remembers whether the message is being read, processed or answered. At the end
     of the chain it writes the failure to the log, whole, if there is one. `scheduleIncomingRequest( )`
     (`BaseRestServerProcessingContext.h:547`) wraps the task which it pushes today. `rest.sketch.diff` beside
     `rest.txt` has all of it.
   - The continuation of the processing returns null when `finishedTask -> isFailed( )`. Then nothing is sent, and the
     chain ends there. There are two ways to get there: not even the document of the first failure could be made, or
     the processing was cancelled before it began. The second is what happens to the requests which still wait when a
     server is shut down, and it is no failure of the server's.
   - The level is `error` where the processing has failed and it is no cancel (`asio::error::operation_aborted`, by
     `eh::errorCodeFromExceptionPtr( )`). It is debug for everything else: anybody can send a message which cannot be
     read, and for a reply which cannot be sent the gateway has its 504 (P23).

5. **The status which a backend names stays (37).** When the exception is an `HttpServerException` with a status from
   400 to 599, `updateHttpStatusFromException( )` sets this status and returns. To return alone would not do: what the
   argument has then is what the caller had assumed, a 400 for instance. The test for such a status exists in
   `httpStatusFromException( )`. It becomes a function of its own, and both use it.

6. **Credentials (17, 32).**
   - *The gateway's two lines on a rejected message.* They show a new message, into which the named fields of the
     protocol part are copied: the type, the two ids, the two peers, and the `sid` of the principal where there is one.
     Nothing else goes into it. Not a copy of the message with something taken out: the data model keeps each property
     which it does not know and writes it out again, at the top, in the identity and in the token, and anybody can send
     such a message (*tried*, `logs/plan-review-astra2-2027-01-01/gateway-line.txt`; `GatewayLineProbe.cpp` beside it
     has the code for both ways). The line says that the rest was left out. One private function of the gateway makes
     the text for both lines, and its comment names point 32 of the record.
   - *What the echo server shows of itself.* `getResponseBrokerProtocolString( )` of the REST base
     (`BaseRestServerProcessingContext.h:286`) is divided in two: one function which makes the message, and the old
     one, which writes it out. The echo server makes the message, takes `principalIdentityInfo( nullptr )`, and shows
     that.
   - `protocolForLog( )` of the echo example stays as it is. It is about requests, and hides what these can have.

7. **The time limit says so (36).** `cancelRequestsNoThrow( )` gets a second argument, a function which makes the
   failure of one request. `onTimer( )` passes one which makes a `SystemException` with `asio::error::timed_out` and
   the text "The backend did not answer within" and the limit. The two ends of the gateway pass `makeCancelFailure( )`.
   The comment there says why each request gets an exception of its own, and why it is made in a function: that holds
   for the new one as well.

8. **A 205 (38).** `canHaveContent( )` answers `false` for it, and `getRequiredHeaders( )` gives it
   `Content-Length: 0`, with the reason in a comment: a client does not know from this status that no content follows
   (RFC 9112 6.3). The class note names the three. The enumeration of the statuses has no 205, and does not get one:
   compare the number.

9. **A full queue is an overload (D4).** `updateHttpStatusFromException( )` gives `TargetPeerQueueFull` the 503 which
   `TargetPeerNotFound` has: both are a state of the other side which passes, and the library takes both for worth
   another try (`messaging/MessagingUtils.h:97`). By D1 it then stays at debug level. `ProtocolValidationFailed` keeps
   its 500, since the gateway wrote that message itself. A comment there names D4 and says why the two differ.

**Traps**
- **Every line which goes to `error` fails a test case which provokes it** (§1). The logs of the last gate show these.
  Each gets the logger which turns an error into a debug line:
  - `utf_baselib_http`: `BaseLib_HttpServerBackendFailureStatusTest`, `BaseLib_HttpServerBackendResponseHeadersTest`;
  - `utf_baselib_http4`: `HttpServer_AThrowingBackendIsAnsweredTests`, `HttpServer_HeadIsAnsweredWithoutABodyTests`;
  - `utf_baselib_rest3`: `RestServer_AReplyWhichDoesNotFitTests`, `RestServer_AFailureWhichDoesNotFitTests`,
    `RestServer_AReplyWhichCannotBeSentTests`, `RestServer_TheStatusSaysWhoseFaultItIsTests`;
  - `utf_baselib_rest`: `RestServiceSslGatewayResponseMetadataTests`;
  - `utf_baselib_security3`: `AuthorizationCacheRestImplFullTests`.

  The servers of these cases log on other threads, so the logger has to be there until they have stopped.
- `continuationTask( )` runs under the lock of the queue. A log line is fine there, a call into the queue is not.
- `BL_SCOPE_GUARD` ends the process when its body throws. Only a lack of memory can do that here.
- The endpoint's name has to be asked before the stream is detached, as now (`remoteEndpointIdNoWait( )`).
- `status( )` of a response can be one which the backend made up. Only the number 500 counts.
- The gateway's own 401, 413, 503 and 504 stay at debug level (P23).

**Browser profiles:** not concerned.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `HttpServer_TheLevelSaysWhoseFailureItIsTests` (http4) | the scripted backend of `TestHttpServerAnswers.h` throws: an `UnexpectedException`; the same while its formatter makes a 404 of it; an `HttpServerException` with 429; an `asio::error::timed_out`; and the formatter throws as well. A logger collects text and level | the first and the last are at debug level. The others are controls |
| `RestServer_TheLevelSaysWhoseFailureItIsTests` (rest3) | `processingSync( )` throws an `UnexpectedException`, a `UserMessageException` and an `HttpServerException` with 503 | the first is at debug level. The others are controls |
| `RestBridge_ABadReplyIsABadGatewayTests` (rest2), a row more | the level of the line which says why | debug |
| `RestServer_NoReplyIsSentWhereNoneCanBeMadeTests` (rest3) | as probe A16: a block with no room, and one with plenty as a control. And a processing which is cancelled before it is scheduled: a probe of the server takes its task from `createProcessingAndResponseTask( )`. Count what the scripted backend sends | for the first an empty message goes out, and for the cancelled one the request itself |
| `RestServer_EachFailureOfARequestIsLoggedTests` (rest3) | as `RestProbe.cpp` (Appendix B), through `scheduleIncomingRequest( )`: a message which is no protocol, a processing for whose failure the block has no room, a reply whose sending fails, a request which is cancelled ahead of its processing, and a good request as a control. One line for each of the first four, whole, and its level | the log has no word of any of them |
| `RestUtils_ANamedStatusStaysTests` (rest3) | as probe A37: 429 with and without `no_such_file_or_directory`, through both formatters | with the code it is a 404 in both. Without it, a control |
| `RestServer_TheStatusSaysWhoseFaultItIsTests` (rest3) and `RestUtils_HttpStatusMappingTests` (rest), a row changed in each | `TargetPeerQueueFull`. The row with `ProtocolValidationFailed` beside it is a control | 500 |
| `EchoServer_ShowsNoCredentialOfItsOwnTests` (rest3) | as probe A17: an echo server with a token, asked for `/responseMetadata`, `/cookie/a=b`, `/requestMetadata` and `/other` | the first two have the token |
| `RestBridge_ARejectedReplyIsLoggedWithoutCookiesTests` (rest2) | as probe A32, without an identity and with another one than expected: a reply with `Set-Cookie`, a message with the metadata of a request which has `Cookie` and `Authorization`, and one without any pass-through data. One of them has a token, and properties which the model does not know at the top, in the identity, in the principal and in the token, each with a marker. The ids are in the line, and the message itself is unchanged | the cookies, the credentials, the token and the markers are in the log. The message without pass-through data is a control |
| `RestBridge_TheTimeLimitSaysSoTests` (rest2) | as probe A36: a request whose time is over, and one which ends with the gateway | the first fails with "Operation canceled", like the second |
| `HttpServerResponse_NoBodyWhereNoneMayBeTests` (http4), a part more | 205, with a content and as a stock response. It needs checks of its own, since the case expects no length wherever there is no content (`TestHttpServerAnswers.h:429`): no content, no `Content-Type`, and `Content-Length: 0` exactly once | the content goes out |

**Existing tests which change**
- Those of the first trap.
- `endOf( )` in `RestBridgeTestUtils.h:433` goes on answering -1 for a request which was cancelled or whose time is
  over, as its note says. So it takes `timed_out` beside `operation_aborted`. Without that
  `RestBridge_NothingIsKeptForAnUnknownIdTests` and `RestBridge_APlaceComesBackTests` fail, in which the time runs out.
- The two rows on a full queue: `TestRestServerReplies.h:594` and `utf_baselib_rest/TestRestDefault.h:95`.
- `RestServiceSslBackendAssortedTests` (rest) asked for the server's own token in what the echo server shows. It asks
  now that no identity is there.

`RestServiceSslGatewayInboundFilterTests` (rest) stays as it is. It asks for the 504 and for the type of the exception
in the document, `bl::SystemException`, and both stay.

**Documents:** section 18 of the release notes, or a new one behind section 20: the level of the three lines, the
status which a backend names, the 205, the text of the gateway's 504, the 503 for a full queue, and that a server sends
nothing where it cannot make an answer, and logs each request which it cannot read or answer. ISSUE-3's paragraph on
`processingImpl( )` stays as it is.

**Windows:** nothing beyond the matrix.

### CS-48 — what a request may say

**Items:** 2, 27, 31. **Size:** M. **Gate:** library, since `http/RequestFields.h` changes (39 modules include it).
**Depends on:** nothing.

**Owns:** `http/RequestFields.h`; `ClientRequest` in `httpclient/ClientTypes.h` (one function); in
`httpclient/Http1ConnectionTask.h` `submit( )`, `tryRenderRequestHead( )` and `onStartRequest( )`; in
`http2/Http2ConnectionTask.h` `toSessionRequest( )` and `openWaitingStreams( )`; in `httpclient/ClientSession.h` the
line which reads the jar; in `httpclient/SimpleHttp2Task.h` `createWrappedTask( )`, `createRequest( )` and
`chk2EnhanceException( )`. Tests: `utf_baselib_httpclient2` for the rules by themselves, rows in
`utf_baselib_httpclient11` and `utf_baselib_h2client8`, `utf_baselib_httpclient16`, `utf_baselib_h2client16`,
`utf_baselib_httpclient14`, `utf_baselib_h2client15`.

**Read first:** `RequestFields.h:60-80`, `:155-270`; `Http1ConnectionTask.h:640-850`, `:2577-2650`;
`Http2ConnectionTask.h:1100-1210`, `:4088-4125`, `:4462-4500`; `SimpleHttp2Task.h:465-620`, `:838-960`;
`TestRequestFields.h:583-880` (httpclient11); `TestHttp2RequestFields.h` (h2client8).

**Today**
- Both drivers ask the method and the `Host` in `submit( )`, and not the URL. So a request without a scheme or without
  a host goes out over HTTP/1.1 with an empty `Host`. Over HTTP/2 one without a scheme gets a handle and is refused
  late, without a reason (`Http2ConnectionTask.h:1146`), and one without a host goes out without `:authority`.
- Over HTTP/1.1 nothing which the serializer checks can fail. So `tryRenderRequestHead( )`
  (`Http1ConnectionTask.h:649`) and the ending behind it (`:816`) are dead code, which only a test reaches, through a
  door of its own.
- A `TRACE` goes out with content, and with the cookies of the jar.
- When the facade refuses a host, it adds the URL with that host to the exception (`SimpleHttp2Task.h:554`), in secure
  mode too. And for a timeout which is over at once the message names the host as it was given
  (`createTimeoutMessage( )`, `:481`).

**The change**

1. **Two rules more in `RequestFields`,** beside `chkRequestMethod( )`:
   - `chkRequestUrl( url )` refuses a URL without a scheme or without a host, with an `ArgumentException` and "The URL
     of a request has no scheme or no host". Its note names RFC 9110 4.2.1 and 4.2.2, and RFC 9113 8.3.1.
   - `chkTraceRequest( method, headers, hasContent )` does nothing unless the method is `TRACE`, in exactly these
     letters. Then it refuses content, and each of `Authorization`, `Cookie` and `Proxy-Authorization`, with an
     `ArgumentException` which names the field and never its value. Its note names RFC 9110 9.3.8 and says why: a
     server answers with the request as it came.

   As for the other rules, no message names a version of HTTP or repeats what was refused. The class note says "the
   method, the URL, the Host field, and the fields on its content".
2. **`ClientRequest::hasContent( )`,** beside `hasBody( )`: whether there is a streamed body, or a buffered one with at
   least one octet.
3. **Both drivers ask them** in `submit( )`, ahead of every other return and in the same order: method, URL, `TRACE`,
   `Host`. A request which breaks two rules is then refused for the same one over both protocols. Over HTTP/1.1 the two
   new calls stand between `chkRequestMethod( )` and `chkRequestHost( )` (`Http1ConnectionTask.h:2606`). Over HTTP/2
   they stand at the top of `toSessionRequest( )`, behind the one on the method. `normalizeHeaders( )` asks the `Host`
   there, behind them, and stays. So the `TRACE` rule sees the caller's own fields.
4. **The session puts no cookie of its jar on a `TRACE`.** The place is the line which reads the jar: since CS-46 in
   `startHop( )`, before that in `prepareRequest( )`. A `Cookie` of the caller's own on a `TRACE` is refused by the
   driver.
5. **HTTP/1.1 loses its dead code.** `tryRenderRequestHead( )` goes. `onStartRequest( )` calls
   `serializeRequestHead( )` in its `try`, whose handler fails the connection whole. `isRendered` and the branch behind
   it go. The comments which speak of "a request which cannot be written" are brought in line
   (`Http1ConnectionTask.h:680`, `:847`, and the one in `submit( )`).
6. **HTTP/2 loses its late refusal.** The branch in `openWaitingStreams( )` goes, with its log line and the paragraph
   of the note above it (`Http2ConnectionTask.h:1107`). `isAnyClosed` stays for the other use.
   `Session::isRequestWellFormed( )` and the check in `Session::submitRequest( )` stay: what fails there is a broken
   invariant, and it fails the connection.
7. **The facade makes the URL first.** `createWrappedTask( )` calls `createRequestUrl( )` at the top of its `try`, and
   the check for a timeout which is over at once moves behind it, into the same `try`. The URL goes into a member,
   which `createRequest( )` uses. A flag says that the URL was refused: it is set ahead of the call and taken back
   behind it. `createUrl( )` (`SimpleHttp2Task.h:469`) asks it, and gives `[REFUSED]` in place of the URL then. That
   covers all three which use it: `errinfo_http_url`, the message of a timeout, and the one of the public
   `throwHttpException( )` (`SimpleHttp2Task.h:1228`). So a host which was refused stands neither in the error infos
   nor in a message.

**Traps**
- `submit( )` of the HTTP/1.1 driver refuses a streamed body by returning `INVALID_STREAM_HANDLE`, behind the rules. So
  a `TRACE` with one gets the exception first. That is meant so.
- A body of no octets is no content. `hasBody( )` would refuse a `TRACE` with an empty block, which a caller may have
  by habit.
- The URL of a request with `net::Uri::parse( "http:///p" )` has an authority and no host. Ask the host.
- `createRequestUrl( )` throws `InvalidDataFormatException` for a path which is not well formed. The flag is set then
  too, and the exception says `[REFUSED]` in place of its URL. Nothing else is lost than what secure mode hides anyway:
  outside it `errinfo_http_request_details` has the path. *As it was done (2027-01-01):* the host is asked by itself
  first, and the flag stands for it alone. The host would have been lost too, and secure mode does not hide that one. So
  a space in a path would have left a failure which names no server, and in secure mode nothing of the request at all.
- The pool gives a request to a driver only behind its key, which needs a scheme and a host. So the new refusal reaches
  only a program which uses a driver or the request task by itself, and there `submit( )` throws: the request task
  takes an `ArgumentException` for the request's own fault (CS-25).

**Browser profiles:** nothing is sent differently. No browser sends a `TRACE`.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `RequestFields_TheUrlNeedsASchemeAndAHostTests` (httpclient2, a new file) | pure: `/p`, `//example.com/p`, `http:/p`, `http:///p`, `http:p`; as controls `http://h/p`, `https://[::1]:8443/` | new: the function does not exist |
| `RequestFields_ATraceCarriesNothingSensitiveTests` (httpclient2) | pure: `TRACE` with content, with each of the three fields in any case, with other fields, and alone; `trace` and `POST` with all of it | new |
| `Http1Driver_SubmitRefusesARequestAtFaultTests` (httpclient11), rows more | `http:/no-host`, `/no-scheme`, and a `TRACE` with a body. The peer hears nothing, and the next request on the connection is served | the first two go out with an empty `Host`, and the third with its body |
| `H2Driver_RequestFieldsAreRefusedAsOnEveryProtocolTests` (h2client8), rows more | the same three, through `toSessionRequest( )` | each gives a request |
| `H2Driver_AMalformedRequestIsNotRetryableTests` (h2client16), changed | the same three go to `submit( )` of a driver with a real connection. Each time it throws an `ArgumentException`, the peer hears nothing, and the next request is served | the one without a scheme gets a handle and is refused late, without a reason. The two others go out |
| `ClientSession_ATraceHasNoCookieTests` (httpclient14) | a jar with a cookie; a `TRACE` and a `GET` to the same URL | the `TRACE` has the cookie. The `GET` is a control |
| `SimpleHttp2_ARefusedHostStaysOutTests` (h2client15) | as probe A31, over cleartext and without a peer: `user:THE-PASSWORD@example.com`, with and without secure mode, and with a timeout of zero. Behind the run, `throwHttpException( )` of the same request. Search `eh::diagnostic_information( )` of each failure | the password is in the error info, and with the timeout and in `throwHttpException( )` in the message |

**Existing tests which change**
- `utf_baselib_httpclient16`: `Http1Driver_AnUnwritableRequestIsNotRetryableTests` goes, and so does the class
  `UncheckedDriver` with `submitUnchecked( )` (`TestHttp1DriverRequestEndings.h:77-135`). In
  `TestHttp1DriverFailureCauses.h` the helper which sends requests (`:127`) uses `submit( )`, and the two rows on a
  request which cannot be written go (`:352`, and the one in `Http1Driver_ABadResponseIsExplainedTests`). The recipe of
  the case goes from `notes.txt` (line 12), and the heading above it no longer speaks of a head which cannot be
  written.
- `utf_baselib_h2client16`: `H2Driver_AMalformedRequestIsNotRetryableTests` (`TestHttp2DriverWaitingRequests.h:1081`)
  shows the early refusal in place of the late one (the table). The class `MalformedRequestProbeT` (`:222-276`), which
  brought a request past `submit( )`, goes.
- None which looks for the URL in a failure. Of the facade's cases three do (`TestSimpleHttp2SslTask.h:407` and `:953`
  in h2client14, `TestSimpleHttp2Task.h:440` in h2client15), and all three have a request which was sent.

The main of `utf_baselib_h2client15` has no word on its size yet. It gets one: 51.0 MB at clang debug (a64), for a
whole client with both drivers, which a split would pay for twice. `utf_baselib_h2client18` has 54.4.

**Documents:** ISSUE-3's row for `onStartRequest( )` in `issues/README.md`; in the last plan CS-32's step 2 and CS-33's
list of what ends without a cause, each with a dated line; design §5.1 or §5.3, where the drivers' refusals are
described. The release notes get nothing: the client is new.

**Windows:** nothing beyond the matrix.

### CS-49 — the library's texts do not follow the global locale

**Items:** 5, by D2. **Size:** S. **Gate:** library. **Depends on:** nothing.

**Owns:** `core/MessageBuffer.h`, `core/TimeUtils.h`, `core/detail/JsonSpiritImpl.h`, and `errorCodeToString( )` in
`http2/Globals.h`. Tests: `utf_baselib2`, and a row in `utf_baselib_h2core`.

**Read first:** point 5 and D2 of the record; `TimeUtils.h:60-140`; `JsonSpiritImpl.h:905-985`;
`src/utests/include/utests/baselib/LocaleTestUtils.h`; `src/utests/utf_baselib2/TestTimeZoneData.h:376-500`; the
sketches `MessageBuffer.sketch.h` and `TimeUtils.sketch.h` in the evidence of the review, which were compiled with both
compilers and tried under five locales.

**Today.** Three functions write through a stream which has the global locale: the message buffer
(`MessageBuffer.h:83`), `getLocalTimeISO( )` (`TimeUtils.h:99`), and the writer of the older JSON backend
(`JsonSpiritImpl.h:970`). Under a locale which groups digits a port is `8,443`, the fraction of a second is `979,890`,
and a JSON document has `2,000,000` in it, which cannot be read back. A fourth one writes the code of an HTTP/2 error
which has no name, in hexadecimal digits, and these are grouped as well (`http2/Globals.h:438`).

**The change**

1. **`MessageBuffer.h`:** behind `m_buffer.reset( new … )` comes `m_buffer -> imbue( std::locale::classic( ) )`, and
   the include of `<locale>`. A comment says that what the library writes does not depend on the program's locale:
   decided by the maintainer on 2026-12-31, with the record named.
2. **`getLocalTimeISO( )`** writes the whole text itself. The stream gets the classic locale, and then:

   ```cpp
   const auto timeOfDay = localTime.time_of_day();

   out
       << to_iso_extended_string( localTime.date() )
       << 'T'
       << std::setfill( fillChar )
       << std::setw( 2 )
       << timeOfDay.hours()
       << ':'
       << std::setw( 2 )
       << timeOfDay.minutes()
       << ':'
       << std::setw( 2 )
       << timeOfDay.seconds()
       << '.'
       << std::setw( time_duration::num_fractional_digits() )
       << timeOfDay.fractional_seconds()
       // the offset from UTC, as it is today
   ```

   The repair for a fraction of zero, with its comment, goes: the fraction is always written now.
3. **The older JSON backend:** in place of `write_string( val, options )`, `write_stream( val, os, options )` into a
   `cpp::SafeOutputStringStream` with the classic locale, and `os.str( )` goes to `escapeControlCharacters( )`.
4. **The HTTP/2 error without a name:** the stream in `http2::Globals::errorCodeToString( )` gets the classic locale
   (P36). Its text goes into messages and into the log.
5. *Found by the review, 2027-01-01:* **three more texts,** which were written the same way. How long something took,
   in the line of `utils::ExecutionTimer` (`core/Utils.h:351`), and the version of a plug-in (`loader/Version.h:45`) go
   into the log, and a version whose digits are grouped cannot be read back either. `TimeUtils::isoToSimpleString( )`
   stands beside `getLocalTimeISO( )`, and nobody calls it.

**Traps**
- Boost's `to_iso_extended_string( )` of a whole time writes the fraction through a stream of its own with the global
  locale. That of the date does not, and the sketch showed it.
- `getLocalTimeISO( )` runs for every line of the log and for every exception. It must go on giving an empty text for a
  special value, and `std::out_of_range` before 1970. `TestISOTimeFormat` pins both.
- Messages which are written with a width or a precision of their own stay what they are. Nothing but the locale of the
  stream changes.
- A few comments in the library say why a number is written without a stream: `tasks/TcpBaseTasks.h:764`,
  `tasks/TcpTunnelStage.h:410`, `:675`, `core/NetUtils.h:196`, `http/Globals.h:487`, `http/SimpleHttpTask.h:858`,
  `http/RequestFields.h:345`. They are about other streams or about `lexical_cast`, and stay true.
- What is not covered, and is not meant to be:
  - the texts which Boost makes of the error infos of an exception, and the error texts of the operating system;
  - `str::dataRateFormatter( )` and `str::formatPercent( )` (`core/StringUtils.h:555`, `:663`), which write sizes and
    percentages for people (P36);
  - `str::dataRateParser( )` (`core/StringUtils.h:598`), which reads such a size and takes its number as the locale
    writes it, like the formatter. Only tests call it;
  - the number of an error code in `eh::errorCodeToString( )` with an older Boost, which writes it through the stream.
    Boost 1.90 does not (*tried*, `logs/plan-review-2027-01-01/analysis/locale-of-the-other-texts.txt`);
  - numbers which `lexical_cast` writes. The client session has some in the keys by which it tells profiles apart,
    which nobody reads.

**Browser profiles:** nothing is sent differently.

**Tests,** in a new file `TestGlobalLocale.h` of `utf_baselib2`. Each makes its texts while
`utest::ascii::GlobalLocaleGuard` has a grouping locale installed, and compares them behind that: the macros of
Boost.Test write numbers as well.

| Case | Set-up | Red today because |
|---|---|---|
| `BaseLib_MessagesAreWrittenPlainlyTests` | `resolveMessage( BL_MSG( ) << 8443 << ' ' << 1234.5 << ' ' << std::size_t( 2000000U ) )`, under `groupingLocale( )`, `groupingLocale( ' ' )` and `groupingLocale( '.', 2 )`, and under one which has a comma in a fraction | `8,443 1,234.5 2,000,000`, and the like |
| `BaseLib_TheLocalTimeIsIsoUnderEveryLocaleTests` | `getLocalTimeISO( )` of a time with the fraction `.000159`, of one with `.979890`, and of one with none. Each is the same text as without the locale, and matches `regexLocalTimeISO( )`. *Since the review* it is also compared with Boost's own text, at times whose minutes and seconds differ | `…:07.979,890`. The fraction `.000159` is grouped only by a locale which groups in twos |
| `BaseLib_TheLineOfATimerIsWrittenPlainlyTests`, *added by the review* | the line of an `ExecutionTimer` which ran for 2 milliseconds | `00:00:00.02,343` |
| `BaseLib_JsonNumbersAreWrittenPlainlyTests` | `json::saveToString( )` of an object with 2000000 and 1234.5, read back | with Boost.JSON a control. Red with the older backend: build the module once with that one (§1, "Rules which bite in this code"), show the case red and then green, and keep both outputs. The gate does not build that |
| `Http2Globals_SettingsAndErrorCodesTests` (h2core), a row more | `errorCodeToString( 0xbeefU )` under the same three locales | `UNKNOWN_ERROR_CODE(0x000b,eef)` |

Run `TestISOTimeFormat` with both compilers by hand.

**Existing tests which change:** none.

**Documents:** a new section of the release notes. Without a locale of the program's own nothing changes. With one,
`8,443` becomes `8443` in messages and in the log, `1,5` becomes `1.5`, and the times are ISO times again. The section
says in a sentence what still follows the locale, as the last trap lists it. The record's point 5 and D2.

**Windows:** run the three cases there. The fraction has six digits on every platform which the library supports
(`num_fractional_digits( )`).

### CS-50 — why a connection ended

**Items:** 1 with D3, 4, 6, 28, and the three deadlines of the record's §3 (TLS handshake and shutdown, the HTTP
server's read and write). **Size:** L. **Gate:** library. **Depends on:** nothing.

**Owns:** `tasks/TimerArming.h`, `TcpSocketCommonBaseT` in `tasks/TcpBaseTasks.h`, `onProtocolTimer( )` in
`tasks/TcpSslBaseTasks.h`; the two `onTimer( )` in `httpserver/HttpServer.h`; `onTimer( )` in `http/SimpleHttpTask.h`;
`httpclient/ClientConnectionTaskBase.h`, and the timer handlers of `Http1ConnectionTask.h`, `HttpClientRequestTask.h`
and `ConnectionPool.h` there; `http2/Session.h` and `http2/Http2ConnectionTask.h`. Tests: the new
`utf_baselib_tasks5`, `utf_baselib_http2`, `utf_baselib_http4`, `utf_baselib_h2client19`.

**Read first:** D3 and the points 1, 4, 6 and 28 of the record; `TaskBase.h:545-745`, `:1021-1110`, `:1195-1295`;
`TcpBaseTasks.h:45-150`; `TcpSslBaseTasks.h:125-205`, `:585-790`; `ClientConnectionTaskBase.h:470-480`, `:590-700`,
`:832-990`; `Http2ConnectionTask.h:1600-1740`, `:2139-2180`, `:2244-2285`, `:2880-2900`, `:3225-3290`, `:3535-3660`;
`Session.h:355-400`, `:840-950`, `:1745-1845`, `:3765-3950`; `httpclient/OwnFailure.h`;
`src/utests/utf_baselib_h2client19/TestHttp2FailureCauses.h`.

**Today**
- The library has 17 handlers of timers. Most throw on any code but `operation_aborted`. Two ignore every code
  (`onIdleDeadline( )` of the HTTP/1.1 driver, `Http1ConnectionTask.h:2260`, and `onTimer( )` of the old client,
  `SimpleHttpTask.h:397`). D3: the code stays so, the two get the check, and the decision goes into the code.
- Six deadlines cancel their task. Only the one of the connect gives a reason (`ClientConnectionTaskBase.h:604-694`),
  in a member and a function of that class. The failure of the other five says "Operation canceled" and nothing more.
- Whether there was a connection error is read from its text (`! m_connectionErrorReason.empty( )`,
  `Http2ConnectionTask.h:1699`, `:3560`, `:3646`).
- When the engine ends a connection by an error, it closes every stream with the code and the text, and the driver
  makes the failure of each request from these (`makeStreamCause( )`, `:1609`). The exception goes only to those which
  waited.

**The change**

*A. The result of a timer (1, D3)*

1. In `TimerArming.h`, which includes `core/NetUtils.h` from now on, since it names a code of Asio's:

   ```cpp
   /**
    * @brief Whether the wait of a timer has ended by its expiry
    *
    * It has two results only: success, when the time is over, and operation_aborted, when the timer was
    * cancelled or armed again. Boost.Asio documents these two, and has no other. Any other one would be a
    * defect, and is thrown: a handler with the task macros fails its task by it, and one which is a BL_NOEXCEPT
    * block ends the process, as it does for any other exception. That is on purpose, decided by the maintainer on
    * 2026-12-31 (D3 of notes/plans/issues/http2-branch-review-2026-12-31-record.md)
    */

   inline bool isTimerExpired( SAA_in const eh::error_code& ec )
   {
       if( asio::error::operation_aborted == ec )
       {
           return false;
       }

       BL_CHK_EC( ec, BL_MSG() << "The wait of a timer has failed" );

       return true;
   }
   ```

2. It takes the place of the comparison and the `BL_CHK_EC` in: `onTimer( )` twice in `HttpServer.h` (`:131`, `:403`),
   `onProtocolTimer( )` (`TcpSslBaseTasks.h:167`), `onConnectDeadline( )` (`ClientConnectionTaskBase.h:617`),
   `onTimerExpired( )` (`HttpClientRequestTask.h:2501`), `onMaintenance( )` (`ConnectionPool.h:2526`), and of the
   HTTP/2 driver's own `isExpired( )` (`Http2ConnectionTask.h:2884`), which goes. So the condition reads
   `! isTimerExpired( ec ) || ! m_arming.isCurrent( number )`, with the code asked first.
3. The two without a check get it. In `onIdleDeadline( )` of the HTTP/1.1 driver it takes the place of `! ec`.
   `onTimer( )` of the old client returns early for `operation_aborted` today, ahead of its `BL_NOEXCEPT` block
   (`SimpleHttpTask.h:399`). The check takes the place of that return, and stands inside the block: outside it the
   exception would end the process without the library's last words.
4. Each of these handlers which is a `BL_NOEXCEPT` block gets one line more:
   `/* Another code ends the process, on purpose - see isTimerExpired( ) */`. These are the two of the server, the TLS
   one, the connect's, the request task's, the pool's and the old client's.
5. Left as they are, by the record's point 1: `TaskBase.h:1851`, whose comment says why; `TcpBaseTasks.h:1051` and
   `Pinger.h:892`, whose task fails; and `TcpBaseTasks.h:2388`, which asks again.

*B. A deadline gives its reason (4, §3)*

6. `TcpSocketCommonBaseT` (`tasks/TcpBaseTasks.h:45`) gets a member `std::exception_ptr m_cancelReason`, protected like
   the two flags beside it, and three protected functions. All of them are for the task lock only:

   ```cpp
   /**
    * @brief What a deadline does with its task: it cancels it, as requestCancelOrReissueInternal( ) does, and the
    * failure of the task has a TimeoutException with this text as its nested cause, unless it has a cause already
    *
    * A deadline which comes on a task which somebody has cancelled before gives no reason, since that cancel is
    * not its own. A reason which is there already stays
    */

   void cancelOnDeadlineInternal( SAA_in const std::string& message )
   {
       BL_LOG( Logging::debug(), BL_MSG() << message );

       const bool isOwnCancel = ! base_type::isCanceled();

       base_type::requestCancelOrReissueInternal();

       if( isOwnCancel )
       {
           giveCancelReasonInternal(
               std::make_exception_ptr( BL_EXCEPTION( TimeoutException(), message ) )
               );
       }
   }
   ```

   `giveCancelReasonInternal( reason )` keeps the first reason. `chainCancelReasonInternal( eptr )` is
   `chainCancelReason( )` of `ClientConnectionTaskBase.h:872`, moved with its note.

7. `TcpSocketCommonBaseT::onTaskStoppedNothrow( )` (`TcpBaseTasks.h:111`) uses them:
   - at the top it calls `chainCancelReasonInternal( eptrIn )`;
   - where it makes an `operation_aborted` of its own and has no `eptr` to chain, it chains the reason;
   - at the end it clears the reason, so that a task which runs again begins without one.

   Every override in the library calls its base, so this reaches all of them. Only the old client returns early where
   its own timer has expired (`SimpleHttpTask.h:290`), and makes a `TimeoutException` of its own there. It clears the
   reason itself on that way out: the deadline of TLS may have given one, and a later run of the same task would begin
   with it.
8. `tasks/TaskBase.h` does not change here (P26). All six deadlines are of tasks which derive from
   `TcpSocketCommonBaseT`: those of the client through `ClientConnectionTaskBaseT`, the one of TLS as its stream
   policy, and the two of the HTTP server through the stream which they have as their base.
9. `ClientConnectionTaskBase.h` loses `m_cancelReason`, `chainCancelReason( )` and the call of it. `cancelReason( )`,
   by which the pool gives its reason, takes the lock and calls `giveCancelReasonInternal( )`. `onConnectDeadline( )`
   builds its text and calls `cancelOnDeadlineInternal( )`. The words "did not establish within" stay: two tests look
   for them.
10. The other five call the same function:
    - `onProtocolTimer( )`: "A TLS connection did not complete its handshake within …", or "its shutdown".
      `m_scheduledForShutdown` says which.
    - The HTTP server: "An HTTP connection was idle for longer than …", and "An HTTP connection did not accept the
      response within …".
    - `onPingDeadline( )` of the HTTP/2 driver: "An HTTP/2 connection to '…' did not answer a PING within …". It is
      called where `requestCancelInternal( )` is now, behind the answers to the requests.
    - `onDrainDeadline( )`: "An HTTP/2 connection to '…' did not drain within …", in the branch which cancels. The
      other branch, behind a connection error, writes the same text to the log by itself.

    `cancelOnDeadlineInternal( )` writes the line. So the one goes which a handler writes ahead of its cancel today, as
    `onProtocolTimer( )` and `onPingDeadline( )` do.

*C. The flag and the exception of a connection error (6, 28)*

11. `m_hasConnectionError`, a `cpp::ScalarTypeIniter< bool >` beside `m_connectionErrorReason`.
    `onConnectionErrorEvent( )` sets it, and the three places ask it. The comment at the members says what each is for.
12. In the engine, `StreamContext` gets `std::exception_ptr closeException` beside `closeReason`, and
    `emitStreamClosed( )` copies it into the event. It comes from two places:
    - `closeEveryStream( )` gets the exception of `raiseConnectionError( )`, and sets it where it sets the reason;
    - `answerStreamError( )` and `rejectStream( )` get one as an optional argument, and the handler in `feed( )`
      (`Session.h:914`) passes `std::current_exception( )`.

    The note at `SessionEvent` (`Session.h:177`) says that `StreamClosed` has it where the engine threw one. It also
    says that all events of one connection error share one exception, so whoever hands it to another thread copies it.
13. `makeStreamCause( )` of the driver gets it as well, and nests `OwnFailure::copyOf( exception )` where there is one,
    as `makeConnectionErrorCause( )` does.

**Traps**
- *The reason is added in place,* to the exception which the task is about to record. That is safe at this point only:
  nobody has it yet. Do not add it later, and not to an exception which a request was given.
- *`onTaskStoppedNothrow( )` can run twice* for a task which calls `notifyReady( )` more than once. The second time
  there is a nested cause already and no reason any more, and nothing is added.
- *The overrides of both drivers answer the requests before they call their base.* They hand on a code and not the
  exception, so the reason is in time for whoever reads the task's `exception( )` later, as it is today.
- *A task which fails by itself over TLS still shuts its session down,* and the deadline can come during that. Its
  reason then goes onto the task's own failure, and reads as what happened on the way. That is so for the pool's reason
  today, and the note says it. Since the text names the shutdown, nobody takes it for the cause.
- `m_cancelReason` is read and written under the task lock. `m_cancelRequested` is atomic, and a cancel can come
  without the lock (`requestCancelInternalMarkOnlyNoLock( )`).
- *For two of the six deadlines the second cancel is new.* The connect's, the TLS one and the two of the server call
  `requestCancelOrReissueInternal( )` today. The PING's and the drain's call `requestCancelInternal( )`
  (`Http2ConnectionTask.h:3269`, `:3568`), which does nothing for a task which was cancelled before. From now on they
  issue the cancel again in that case. That does no harm: `cancelTask( )` posts the shutdown of the socket to the
  strand, and a second one finds it shut down. The connect's deadline does the same today, through the same
  `cancelTask( )` (`ClientConnectionTaskBase.h:642-654`).
- The PING's deadline publishes the state, answers the requests, and cancels then. That order is a contract (the
  comment there), and stays.
- What the tasks of the server fail with decides what the client gets. The code of the outer exception stays
  `operation_aborted`, so the mapping to a 504 and `isExpectedException( )` see what they saw.
- `chkApart( )` in the tests of h2client19 wants no two requests to share a link of their chains. So each stream gets a
  copy.
- The facade chains a failure too, and in secure mode takes the server's text out (`SimpleHttp2Task.h`, CS-33). The
  engine's exception has words of the library's own. Run `SimpleHttp2_SecureModeKeepsTheServersTextOutTests`
  (h2client18).

**Browser profiles:** nothing is sent differently.

**The new test module,** `utf_baselib_tasks5`: a sibling after the checklist of `src/utests/AGENTS.md`. Its main says
why it is there: the cases need the two default thread pools, which `utf_baselib_basictask` switches off, and the other
modules for tasks are at the target or near it. CS-51, CS-54a and CS-54b add to it.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `TimerArming_AnotherCodeIsThrownTests` (http2, `TestTimerArming.h`) | pure: success, `operation_aborted`, and `connection_reset` | new |
| `TcpSocketCommonBase_ADeadlineGivesItsReasonTests` (tasks5) | a task derived from `TcpSocketCommonBase`, without a socket, which ends when it is cancelled and lets the case call `cancelOnDeadlineInternal( )` under its lock. Rows: the deadline alone; a cancel ahead of it; a reason ahead of it; a failure which has a nested cause; the flag of a forced shutdown set and no failure; a second run behind a first one which had a reason | new. The last row shows that the end of a run clears the reason |
| `TcpSslTask_ALateHandshakeExpiryLeavesTheShutdownAloneTests` (http2), rows more | the failure of the probe has a `TimeoutException` behind it, which names the handshake. And once more with `m_scheduledForShutdown` set by the probe: it names the shutdown | there is none |
| `HttpServer_TheReadsDeadlineSaysSoTests` (http4, `TestHttpServerReceiveTimer.h`) | the probe there; the case lets the current deadline expire | the failure is `operation_aborted` with nothing behind it |
| `HttpServer_TheWritesDeadlineSaysSoTests` (http4, `TestHttpServerSendTimer.h`) | the probe there over cleartext, with a peer which reads nothing and a response larger than the socket takes | the same |
| `H2Driver_ADeadlineNamesItselfTests` (h2client19) | as the probes `Probe_F4_ThePingDeadline` and `Probe_F4_TheDrainDeadline`: the failure of the connection's own task | the same |
| `H2Driver_ARefusedResponseIsExplainedTests` (h2client19), changed | `streamText( )` gets an argument which adds the mark for a chained cause, as `infoOf( )` writes it, and every row for an error which the engine threw has it. A row more: a `WINDOW_UPDATE` with an increment of zero on an open stream, which is a stream error by an exception (`FlowControlWindow.h`, `applyWindowUpdate( )`) | nothing is chained |

The check in the handlers themselves has no case, since it ends the process there. Read that change.

Rows of h2client19 for a reset or for a response which breaks a rule have no exception behind them, and stay as they
are. The engine finds those faults without throwing.

**Existing tests which change:** `H2Driver_ARefusedResponseIsExplainedTests`.
`H2Connect_SilentProxyHitsTheConnectDeadlineTests` (h2client),
`ConnectDeadline_ALostCancelIsIssuedAgainWithoutAReasonTests` and `ConnectDeadline_ALostCancelKeepsThePoolsReasonTests`
(h2client10) must pass as they are. They look for the text and the chain.

**Documents:** design §5.7, which lists the deadlines; in the last plan CS-27's note that the handlers "throw on any
other code", which now says what that leads to; ISSUE-3's entry on the three deadlines; the release notes, one line: a
connection of the HTTP server or a TLS handshake which ran out of time says so in its failure.

**Windows:** run `utf_baselib_http4`, `utf_baselib_http2` and `utf_baselib_h2client19`. A forced shutdown during the
handshake ends the read with another code there, and the reason has to be behind it all the same.

### CS-51 — a cancel which fails, or which comes at the wrong moment

**Items:** 3, 9, 10, the failed cancels of the record's §3 with D5, a sentence for Astra's 19, and Carbon's row 2.2.
**Size:** M. **Gate:** library. **Depends on:** CS-50, which changes the same class in `TcpBaseTasks.h` and makes the
test module.

**Owns:** `tasks/TaskBase.h` (two calls); in `tasks/TcpBaseTasks.h` `TcpSocketCommonBaseT`, `cancelTask( )` of the
acceptor and `TcpServerBase::scheduleTask( )`; `tasks/MultiOperationTask.h`; `initiateClose( )` in
`httpclient/Http1ConnectionTask.h` and `http2/Http2ConnectionTask.h`, with the comment at `postCommand( )` in the
latter; `messaging/asyncrpc/ConversationProcessingTask.h`. Tests: `utf_baselib_tasks4`, `utf_baselib_tasks5`,
`utf_baselib_http4`, and rows in `utf_baselib_tasks2`.

**Read first:** the points 3, 9 and 10 of the record; `TaskBase.h:1021-1130`; `TcpBaseTasks.h:55-70`, `:243-390`,
`:950-1145`, `:1185-1205`, `:2340-2395`, `:2475-2490`; `MultiOperationTask.h:155-200`, `:340-370`;
`Http1ConnectionTask.h:2284-2350`; `Http2ConnectionTask.h:862-895`, `:3930-3980`; `tasks/SimpleTaskControlToken.h`;
`ConversationProcessingTask.h:110-175`; `messaging/TcpBlockTransferClient.h:1538-1600`.

**Today**
- `initiateClose( )` of the HTTP/2 driver uses the cancel which throws (`Http2ConnectionTask.h:3979`).
  `applyDecision( )` (`MultiOperationTask.h:181`) logs what it throws at debug level and drops it. The HTTP/1.1 driver
  ignores the code (`Http1ConnectionTask.h:2339`). The task then waits for a read which nothing wakes.
- `requestCancelInternal( )` and `requestCancelOrReissueInternal( )` (`TaskBase.h:1050`, `:1097`) and
  `shutdownSocket( )` (`TcpBaseTasks.h:372`) log a cancel which fails at debug level and drop it.
- `m_wasSocketShutdownForcefully` (`TcpBaseTasks.h:69`) is written by two threads without a common lock.
- A server which starts on a control token which was cancelled before goes on accepting (`TcpBaseTasks.h:2384`).
- The acceptor of a server cancels in three steps (`TcpBaseTasks.h:1188`). When the first one throws, the other two do
  not run, and the server goes on waiting for a connection.

**Can a cancel fail?** Not on Linux or macOS, for an open socket. On Windows the error of `CancelIoEx` is handed on.
None has been seen. Asio's cancel of a timer, of a resolver and of a signal set cannot fail anywhere. So of the fifteen
`cancelTask( )` in the library only the acceptor's can throw a system error, and the rest throw nothing but a lack of
memory.

**The change**

1. **A cancel which the system refuses is seen.** In `TcpSocketCommonBaseT`, beside `shutdownSocket( )`:

   ```cpp
   /**
    * @brief Cancels what runs on the socket. Where the system refuses that, the log has a line at level error, and
    * the answer is false. The task goes on then, since it may still end by itself. Only Windows can refuse a cancel.
    * Decided by the maintainer on 2027-01-01 (D5 of notes/plans/http2-branch-review-implementation-plan.md)
    */

   template
   <
       typename T
   >
   static bool tryCancel( SAA_inout T& socket ) NOEXCEPT
   {
       BL_NOEXCEPT_BEGIN()

       if( ! socket.is_open() )
       {
           /* nothing runs on it, and asio would answer bad_descriptor */

           return true;
       }

       eh::error_code ec;

       socket.cancel( ec );

       if( ! ec )
       {
           return true;
       }

       /* one line at level error, with eh::errorCodeToString( ec ) and the message of the code */

       BL_NOEXCEPT_END()

       return false;
   }
   ```

2. **Who calls it.**
   - Both drivers, in `initiateClose( )`, and the HTTP/2 peer of the tests (`Http2TestServer.h:1893`). Where the answer
     is false they do nothing more. A comment says why they do not close the socket: on the strand that would write its
     handle while the thread which cancels reads it (P27). The comment at the throwing overload of the HTTP/2 driver
     (`Http2ConnectionTask.h:3974`) goes.
   - `shutdownSocket( )`, for its cancel. Its shutdown goes on as it is, since a shutdown of a socket which the other
     side has closed fails in the ordinary course of things. A bad descriptor still ends the process: the shutdown
     comes first, and its own check does that.
   - The acceptor, in its `cancelTask( )`, in place of `m_acceptor -> cancel( )`. Where the answer is false, it closes
     `m_acceptor` with the overload which gives a code, and the handle is gone whatever that says. Then no step is
     skipped, and a server ends also where its cancel was refused. Each use of `m_acceptor` is under the task lock, and
     the server closes it a moment later in any case (`continueAfterStoppedAccepting( )`, `TcpBaseTasks.h:2485`). A
     comment says both, and names P27.
3. **`initiateClose( )` becomes `NOEXCEPT`,** in `MultiOperationTaskT` and in every override. Nothing in it throws any
   more. `applyDecision( )` calls it plainly, and its handler and the comment there go. The note at the declaration
   (`MultiOperationTask.h:345-358`) loses "an exception thrown out of it is logged and discarded".
4. **The other failed cancels are seen (D5).** `requestCancelInternal( )` and `requestCancelOrReissueInternal( )` both
   call one private function of `TaskBase`:

   ```cpp
   /**
    * @brief Calls cancelTask( ). A cancel which the system refuses is logged, and the task goes on: it may still end
    * by itself. Only Windows can refuse one. Decided by the maintainer on 2027-01-01 (D5 of
    * notes/plans/http2-branch-review-implementation-plan.md)
    *
    * Anything else which cancelTask( ) throws is a defect of the task, and ends the process. One with several steps
    * has to try each of them
    */

   void cancelTaskAndLogRefusal() NOEXCEPT
   {
       BL_NOEXCEPT_BEGIN()

       try
       {
           cancelTask();
       }
       catch( eh::system_error& e )
       {
           /* a line at level error: the name of the task, that it may go on waiting, and the whole exception */
       }

       BL_NOEXCEPT_END()
   }
   ```

5. **The flag is atomic.** `std::atomic< bool > m_wasSocketShutdownForcefully`. Then the class needs a constructor
   which sets it, in place of `BL_CTR_DEFAULT`. A comment says who writes it: the strand, in `initiateClose( )`, and
   the thread which cancels, under the task lock. Both write `true`.
6. **The server asks the token.** In `TcpServerBase::scheduleTask( )`, behind `registerCancelableTask( )`:

   ```cpp
   if( m_controlToken -> isCanceled() )
   {
       /*
        * It was cancelled before the server was on its list, and a token does not cancel what comes later
        */

       TaskBase::requestCancelInternal();
   }
   ```

   The task lock is held there, which `requestCancelInternal( )` wants.
7. **The conversation hands its cancel to the turn which starts** (Carbon's row 2.2).
   `ConversationProcessingTask::scheduleNothrow( )` (`ConversationProcessingTask.h:136`) does it for the timer only. It
   does what the block transfer client does since CS-45 (`TcpBlockTransferClient.h:1556`): when `m_stopWasRequested` is
   set, it cancels whichever task is wrapped. Today a cancelled conversation runs one turn more and ends then.
8. **The comment at `postCommand( )`** of the HTTP/2 driver (`Http2ConnectionTask.h:884`) names what the two threads
   share: the timers and the socket. It names the two numbers of `TimerArming` as well, which `cancelTimers( )` changes
   (Astra's 19), and says that this takes a post which throws, so a lack of memory.

**Traps**
- Every override of `initiateClose( )` has to become `NOEXCEPT` with it: `Http1ConnectionTask.h:2284`,
  `Http2ConnectionTask.h:3940`, and in the tests `utf_baselib_h2client/TestTcpStrandedStreams.h:835`,
  `include/utests/baselib/Http2TestServer.h:1885`, `utf_baselib_tasks2/TestMultiOperationTaskComposition.h:210` and
  `TestMultiOperationTask.h:681`, `:1513`.
- A raised level fails the test case which provokes it. The logs of the last gate have failed cancels in two cases
  only, which step 3 changes anyway.
- In step 4 a task of a program whose `cancelTask( )` throws something else than a system error ends the process now,
  where it was logged and dropped. The fifteen of the library and the ten of the tests were read, and none does. fbl
  and FtApp have none of their own. The release notes say it.
- In step 7 the processing task is posted to the pool before the cancel reaches it. So it may have begun already, and
  then the turn runs to its end, as for a cancel which comes at that moment. The case has to hold the pool's threads.
- Step 7 is about a task which runs again. That is what forgets an earlier cancel, and the first run does not
  (`TaskBase.h:1222-1232`). So the processing has to have run once before the case cancels, or the old code passes.
- In step 6 something of the server's has just been started when `cancelTask( )` comes. On the first run that is the
  resolver, and on a later one, which finds the acceptor there, the accept (`TcpBaseTasks.h:1203`). Either ends with
  `operation_aborted` on an I/O thread, which waits for the task lock until `scheduleTask( )` returns.
- The token's own rule stays: `registerCancelableTask( )` does not ask whether it was cancelled.
  `Tasks_SimpleTaskControlTokenTests` pins it on purpose.

**Browser profiles:** nothing is sent differently.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `TcpSocketCommonBase_ARefusedCancelIsSeenTests` (tasks4, a new file above `TestTcpConnectOpenFailure.h`) | a type with a `cancel( ec )` which fails on demand, since no real socket can fail here on Linux. `tryCancel( )` answers false, and one line at level `error` has the code. Where the cancel does not fail, or the socket is not open, it answers true, and there is no line. With the logger for errors | new |
| the same case, its second part | `shutdownSocket( )` with the same type: the line is at level `error` | debug |
| `TaskBase_AFailedCancelIsSeenTests` (tasks5) | a task whose `cancelTask( )` throws a `SystemException`, cancelled while it runs, and once more by `requestCancelOrReissueInternal( )`. Then the case lets it end, and it does. With the logger for errors | both lines are at debug level |
| `HttpServer_ACancelledTokenStopsTheServerTests` (http4) | as the probe for Carbon's 2.7 (`CarbonProbe.cpp`): the token is cancelled first, then the server starts. Wait for the end of its task | it goes on accepting. Cancel the token a second time to end the red run |
| `Tasks_NothingWaitsForTheConversationsTimerTests` (tasks2), a row more | the processing has run once and is next again, as one turn of the timer behind `begin( )` leaves it. The case holds all threads of the general pool (`HeldIoThreads.h`), cancels, starts the turn, and lets the threads go. Whether the processing looked for a message says `aheadOfTheLook` | it did, for one turn more |
| the race of point 9 | none in the suite. Build `FlagRaceProbe.cpp` with `build-tsan.sh` before the change and behind it, and run each 50 times, as `src/utests/AGENTS.md` has it for a race (`:293-309`). The runs before are the positive control. Judge them by the two frames of the report, and keep the outputs | one to three reports in each run |

Nothing on Linux can show that the acceptor is closed where its cancel is refused, nor what the drivers do then. Read
those changes. That another exception of `cancelTask( )` ends the process is shown by a case of CS-54b, since it needs
the child process which CS-53 brings.

**Existing tests which change:** `Tasks_MultiOperationTaskSingleThreadedTests` and its twin with more threads
(`utf_baselib_tasks2/TestMultiOperationTask.h`) lose the part in which `initiateClose( )` throws (`:1176-1215`), with
the option `initiateCloseThrows`.

**Documents:** CS-24's note in the last plan, which says that the throwing overload makes a failure seen; ISSUE-3's
entry on failed cancels; the release notes, three lines: a server stops also when its token was cancelled before it
started (section 19); a task whose `cancelTask( )` throws anything but a system error ends the process; and an override
of `initiateClose( )` in a program's own task has to become `NOEXCEPT`, or it does not compile.

**What the implementation adds** (2027-01-01): `cancelReceive( )` of the pinger (`tasks/utils/Pinger.h:933`) calls
`tryCancel( )` as well. It was the last cancel of a socket in the library whose code nobody looked at, and the audit had
taken it for a best effort. It has no case, since no real socket refuses a cancel on Linux. And a cancel of this pinger
reaches its `cancelTask( )` now, which nobody had called: its base class only marks the task, so it ended only when the
time of the ping was over. `Tasks_ACancelReachesTheIcmpPingerTests` (tasks5) shows it without a socket, since that takes
the rights of an administrator.

**Windows:** owed. The only platform on which a cancel can fail. Run the modules of both drivers and those with a
server, and look for the new lines in the logs. What they show decides whether D5 and P27 stay.

### CS-59 — the type says whose failure it is

**Items:** ISSUE-4. **Size:** M. **Gate:** library. **Depends on:** the merge of the branch `hotfixes`, whose sentence
in the design this makes true ("a caller can tell every failure of the network from an `UnexpectedException`"), and
CS-51.

**Owns:** the files named in the steps. Tests: `utf_baselib_http`, `utf_baselib_http2`, `utf_baselib_http5`,
`utf_baselib_httpclient2`, `utf_baselib_httpclient9`, `utf_baselib_httpclient14` to `utf_baselib_httpclient16`,
`utf_baselib_h2client2`, `utf_baselib_h2client4`, `utf_baselib_h2client12`, `utf_baselib_h2client14`,
`utf_baselib_h2client17`, `utf_baselib_h2core`, `utf_baselib_h2core2`, `utf_baselib_h2profiles`,
`utf_baselib_h2profiles2`, `utf_baselib_h2profiles6`, `utf_baselib_messaging`, `utf_baselib_apps4`.

**Read first:** ISSUE-4; "Error Handling" in the root `AGENTS.md`; P41 and P42; `data/eh/ServerErrorHelpers.h:360-460`;
`rest/RestUtils.h:60-210`, which chooses a status by the type; `httpserver/HttpServer.h:593`.

**Today.** `logs/cs59/list-throws.py` lists every place which makes an exception, with its type and its text. There are
about 290 in the HTTP code and 1230 in the whole library. Those with an `UnexpectedException` were read for this work
order, and the code around those in the table of ISSUE-4.

**The change**

1. **The HTTP/1.1 driver** (`httpclient/Http1ConnectionTask.h:1231`, `:1305`): both become an `HttpException`. The first
   one reaches a caller too: whoever waits for that connection is told the failure of its task.
2. **`SimpleHttpTask`** (`http/SimpleHttpTask.h`): `chkHttpResponse( )` (`:231`) and the truncated response (`:1141`)
   become an `HttpException`, and `chkResponseSize( )` (`:179`) a `BufferTooSmallException` which a user may see, as
   now. The sink of the facade (`httpclient/SimpleHttp2Task.h:304`) does the same as the last one. None of them gets a
   status: nobody gave one, or it is that of a response which was cut off.
3. **A client's HTTP/2 profile** (`http2/Session.h:668-715`, `:1464`, `:1564`, `:3071-3095`): an `ArgumentException`, as
   for a header profile. The checks on how the engine is used stay as they are.
4. **What an ALPN offer may have in it** (`tasks/AsioSslStreamWrapper.h:920`, `:938`, `crypto/CryptoBase.h:1057`,
   `:1072`), **and two contexts for one stream** (`tasks/TcpSslStrandedStreams.h:168`): an `ArgumentException`. All of
   it is newer than the devenv7 work.
5. **The answers of a proxy** (`tasks/TcpTunnelStage.h`): what cannot be read has the type which the same proxy's
   refusal has. That is an `HttpException` for `CONNECT` (`:804`, `:831`, `:893`), and a `ServerErrorException` for
   SOCKS5 (`:1301`, `:1355`). Four are no failure of the proxy, and become an `UnexpectedException`. Three are checks on
   whoever feeds these classes: a read which brought nothing (`:742`) or too little (`:1158`), and data past the end of
   the response (`:789`). `chkFullTransfer( )` (`:1946`) is never reached.
6. **The rest of the library.** `messaging/ForwardingBackendProcessingFactory.h` (`:203`, `:313`) throws a
   `ServerNoConnectionException` where no broker can be reached, and the pinger (`tasks/utils/Pinger.h:379`) an
   `ExternalCommandException`. Both stay as a user may see them, or may not.
7. **The judgements** go into the audit, as a section of its own: what was looked at, what has changed, and by kind what
   stays and why. These stay, and the section says so:
   - a cancel in the new client, whose code says what it is;
   - "can be executed only once", a pool which was disposed, a sink which does not take what it has asked for: misuse;
   - the engine's checks on its own use;
   - what a backend hands to a response (`httpserver/Response.h:105`, `:200-218`, `:282`). An `ArgumentException` would
     make a 400 of it in the REST server, and the client is not at fault;
   - a broken message in the block transfer and in a conversation, and a chunk which is damaged or missing. Both ends
     are this library, so that is a defect of one of them, or a damaged store, and it does not help to try again;
   - a wrong argument, and a file which is missing or cannot be read, in the older code (P42).
8. **The rule** goes into "Error Handling" of the root `AGENTS.md`, behind "A failure is never an answer", in these
   words. The maintainer has approved them on 2027-01-02:

   > **The type says whose failure it is.** A failure of the network, or of a server or program which is not ours, is
   > never an `UnexpectedException`, and never a type which stands for bad input of the caller's. An
   > `UnexpectedException` is for misuse, a broken invariant and what nobody expects.

**Traps**
- *Steps 2 and 6.* `SimpleHttpTask`, the backend and the pinger have been public for long. Each change has its line in
  the release notes.
- *Step 2.* The REST server takes a `BufferTooSmallException` for a failure of its own, and answers a 500, as now.
- *Step 6.* `ServerNoConnectionException` has a meaning for the block transfer's clients, which look for it. Read those
  who catch it first.
- *The change-sets behind this one* name the old types in two places: the row on two endpoints in CS-54b, and its
  pinger (step 6). They follow.

**What the implementation adds** (2027-01-02):
- From the review of the merge:
  - a request which its connection refuses, since that has failed, says why: the failure of the connection's task is
    chained (`httpclient/HttpClientRequestTask.h:1178`). The design had it so, and under load a refused connect
    came out without a reason in up to 79 of 200 requests. `HttpClientRequestTask_ARefusedRequestSaysWhyTests`
    (httpclient15) holds it;
  - *a cancel nobody asked for.* When the connection went away between `submit( )` and the start of a request, the
    HTTP/1.1 driver ended that with `operation_aborted` (`Http1ConnectionTask.h:714`), by which a caller knows its own
    cancel. It is `connection_aborted` now, and `Http1Driver_ABadResponseIsExplainedTests`
    (httpclient16) has a part for it. That case also holds that nothing in the chain of such a failure is an
    `UnexpectedException`.
- The HTTP/2 driver did the same in two places: for each request on a connection whose task had failed, and for a stream
  which the server gives up with `CANCEL`. Both are corrected, and `H2Driver_ACutResponseStaysAFailureTests` has a row
  for each.
- `setUpdateThreshold( )` (`http2/FlowControlWindow.h:519`) throws an `ArgumentException` as well. It sees a profile's
  threshold before `chkClientProfile( )` does.
- "The HTTP stream ended before any response header block" stays an `HttpException`, as the hotfix has it. No driver of
  the library gets there.
- From the first review of this change-set:
  - *a waiter is not told of a cancel either.* A deadline ends a connection by a cancel, so the failure of that
    connection has the code `operation_aborted`, and a request which waited for it in the pool got it as it was. It
    gets a `TimeoutException` now, with that failure behind it (`taskFailure( )` in `httpclient/ConnectionPool.h`), as
    where the bound of the pool expires. So an HTTP server whose backend uses this client answers a 500 to it and no
    504, as for the other timeouts of this client;
  - the contract of `ContentDecoder::finish( )` asks for an `HttpException` where a body was cut short, and the
    contract of a stream's sink says what `operation_aborted` stands for;
  - `bl-tool` reports a request which failed as an `HttpException`. The line which the user sees is the same;
  - the audit covers the programs too, and names five more kinds which stay as they are.

**Browser profiles:** nothing is sent differently.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `Http1Driver_ALineWithoutAnEndIsRefusedTests` (httpclient16), a row more, and the case on octets behind a complete response | the connection's task fails with an `HttpException` and the text of today. Rows only, since that module is over the target | both are an `UnexpectedException` |
| `H2Pool_…` (h2client4), a part more in the case of the hotfix | a connection which ends with such a failure while a request waits for it: the request gets that type | a control |
| the cases on a truncated, an unreadable and a too large response (http, http5, h2client14) | as they are, with the new type | they pin the old one |
| the cases on a client's profile and settings (h2core, h2core2, h2profiles2, h2profiles6, httpclient14) | the same | the same |
| the cases on an ALPN offer (http2), and on a request of `bl-tool` which fails (apps4) | the same | the same |
| the cases on the tunnel (httpclient2) | the same | the same |
| `ForwardingBackendConnectFailureTests` (messaging) | the same | the same |
| `Tasks_ProcessPingerTellsWhyItFailedTests` comes with CS-54b, and wants this type then | – | – |

**Existing tests which change:** those which the table names, in the type and nowhere else. A case which has to change
in any other way has found something.

**Documents:** `AGENTS.md` (step 8); the audit (step 7); ISSUE-4; the design, where it says which failure is an
`HttpException` (§5.6, and the sentence of the hotfix); the release notes: a table of what had another type before.

**Windows:** nothing beyond the matrix.

### CS-52 — profiles made by a program, and the fidelity report

**Items:** 11 with Astra's 44, 14, 41, and ISSUE-2. **Size:** M. **Gate:** the modules of the client (38), since only
headers of `httpclient/` change. **Depends on:** nothing.

**Owns:** `faultOfHeaderMap( )` in `httpclient/HeaderProfileRules.h`; `buildRequestHeaders( )` and `fidelityFacts( )`
in `httpclient/ClientSession.h`; `FidelityRequestFacts`, the rules on the request and `FidelityReportsT` in
`httpclient/impersonation/FidelityReport.h`. Tests: `utf_baselib_h2profiles3`, `utf_baselib_httpclient14`,
`utf_baselib_h2profiles`, `utf_baselib_h2profiles5`.

**Read first:** `HeaderProfileRules.h:36-70`, `:185-255`; `ClientSession.h:820-1070`, `:1085-1210`, `:1340-1375`,
`:1777-1850`; `FidelityReport.h:240-300`, `:1555-1625`, `:1745-1880`; `core/Logging.h:88-125`, `:410-425`, `:470-565`;
ISSUE-2 in `issues/README.md`; `TestHeaderProfileRules.h:279-475` (h2profiles3), `TestSessionHeaderPlaces.h`
(httpclient14), `TestFidelityReportLog.h` (h2profiles), `TestFidelityReport.h:540-600`, `:1380-1470`, `:1498-1590`,
`:1777-1962` (h2profiles5).

**Today**
- `faultOfHeaderMap( )` lets `accept-encoding` into a `headerMap`. Then `isInTheTable( )` (`ClientSession.h:1357`) is
  true for it, and the profile's own text or the caller's goes out past the session. And it compares names as C strings
  (`HeaderProfileRules.h:215`, `:230`), so only up to a zero octet.
- A mark for `content-length` of either kind puts the name among the placed ones (`ClientSession.h:913`). With the mark
  for the empty body alone, the caller's length of a streamed body is taken out and written nowhere.
- The report speaks of the place of the length for a buffered body only (`:1205`), and never of the zero which is
  missing.
- The first report of a profile goes to the log at debug level, and nothing turns it off (`FidelityReport.h:1799`,
  `:1833`, `:1853`).

**The change**

1. **`accept-encoding` has no place in a `headerMap` (11).** `faultOfHeaderMap( )` refuses it: "a headerMap with
   accept-encoding, which the session computes". The check stands ahead of the one on the order. The list in the class
   note of what a program's profile may do says that this one it may not.
2. **Whole names (44).** The two comparisons in that function use `http::HeaderList::equalsIgnoreCase( )`.
3. **A length without a place goes with the rest (41).** In `buildRequestHeaders( )`:

   ```cpp
   /*
    * A place for the zero of an empty body is no place for the length of one. Without one of its own, the length
    * which the caller gave goes with the rest of the caller's fields. The drivers write it for a buffered body
    */

   bool hasPlaceForLength = false;   // whether defaultHeaders has a ProfileHeaderPlace::Body

   const bool isLengthWithTheRest = ! hasPlaceForLength && ! computed.bodyLength.empty();
   ```

   The loop over the caller's fields then lets `content-length` through where `isLengthWithTheRest` is true. The note
   on the marks (`ClientSession.h:855`) says: with a place for the length, the caller's own goes nowhere; with the
   place for the zero alone it goes with the rest.
4. **The report knows a streamed body, and a missing zero (14).**
   - `facts.hasBody` becomes `facts.isLengthSent`, since the rule is about the place of a length which went out. That
     is so for each buffered body, whose length the driver writes, and for a streamed one where `content-length` is
     among the sent fields. A streamed body without a length has no place to speak of.
   - A new fact, `isEmptyBodyLengthMissing`: there is a profile for the kind, the method is `POST` or `PUT`, there is
     no body of either kind, and the sent fields have no `content-length: 0`. Any other length which a caller wrote
     there is taken out by the driver (`http/RequestFields.h:377`). Ask `sent`, not the plan.
   - Its text, behind the one on the place of the length: "headers: a POST or PUT without a body goes out without
     content-length: 0, which browsers send, since the header layer has no place for it".
5. **The level of the report's log is a setting (ISSUE-2).** In `FidelityReportsT`:

   ```cpp
   /**
    * @brief At which level the first report of each profile and backend goes to the log, or LL_NONE for not at all.
    * LL_TRACE by default
    *
    * One setting for the process, since what was logged already is remembered for the process too. A session with
    * the same profile as another one could otherwise want something else
    */

   static Logging::Level logLevel() NOEXCEPT;

   /**
    * @throw ArgumentException for a value which is no level
    */

   static void logLevel( SAA_in const Logging::Level level );
   ```

   Behind it stands a `static std::atomic< int >`, which begins as `LL_TRACE`. `logOnce( )` reads it once at the top.
   With `LL_NONE`, or while `Logging::levelToChannel( level ).isEnabled( )` is false, it returns before anything is
   computed or marked. Both lines, the report and the one on a report which could not be computed, go to that channel.
6. **The texts which say "debug".** The notes at `logOnce( )` and at `attachFidelityReport( )`
   (`ClientSession.h:2063`), and the documents below. Two of them also say that a pair is marked only when its line is
   written (the note at `logOnce( )`, and §3.6 of `issues/l7-g-fidelity-report-design.md`). It is marked right ahead of
   its line. So a line which nobody takes, because no line logger is set, counts as written (*tried*,
   `logs/plan-review-astra2-2027-01-01/second-probes.txt`). Both say that from now on, and name P40, by which it stays
   so. No code changes for it, and no case holds it.

**Traps**
- `BL_LOG( )` asks the channel by itself whether it is on. The check at the top is there so that nothing is computed.
- A level between `LL_NOTIFY` and `LL_TRACE` is a level. `LL_DEFAULT` is -1 and `LL_LAST` is none.
- A case which changes the setting puts it back with a scope guard, since it is the process's.
- Test modules run at debug level. So after this change no module shows the report by itself, and a case which wants it
  raises the level to `LL_TRACE`, which shows every other trace line as well.
- In step 3 the caller's `Content-Length: 0` of a `POST` without a body must not go with the rest:
  `computed.bodyLength` is empty then, and the mark writes the zero. (Without that mark it does go with the rest: see
  below.)
- No built-in profile changes. All of them have both marks or none, and none has `accept-encoding` in its table.

**Browser profiles:** nothing is sent differently by a built-in profile, and the cases which pin them must pass
unchanged. Two kinds of profile which a program brings along, in code or as a JSON document, do change. One which has
the place for the zero of an empty body and none for a length sends the caller's length of a streamed body now. And one
with `accept-encoding` in a `headerMap` is refused. A document which has that was refused before, with another text,
since it can give this field no value.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `HeaderProfileRules_MarksAndTheTableTests` (h2profiles3), rows more | a `headerMap` with `accept-encoding`, also in upper case, and one with a name which has a zero octet and equals a default up to there | both are accepted |
| `SessionHeaders_ALengthWithoutAPlaceGoesWithTheRestTests` (httpclient14, `TestSessionHeaderPlaces.h`) | a kind with the mark for the empty body alone: a streamed body with `Content-Length: 1234`, a buffered one, and a `POST` without a body whose caller wrote a zero. And with the other mark alone, with both, and with none | the first has no length, and with the other mark alone the zero is lost. The others are controls |
| `FidelityReport_TheRequestsRulesAreReportedTests` (h2profiles5), rows more | Safari and Chrome: a `POST` with a `StringBodySource` (`HttpClientSessionTlsTestUtils.h:192`) with and without a length, and a `POST` without a body | Safari's report has no word of the length, nor of the missing zero. That it has none where no length is sent is a control, and so are Chrome's rows |
| `FidelityReport_WhereItsLogGoesTests` (h2profiles, `TestFidelityReportLog.h`) | the stub there, which gets a counter of how often it is rendered. The process's log at debug level and the default setting: no line and no rendering. At trace level: one line. Then `LL_INFO` with another id: one line, whose level the logger gets, and for a report which cannot be computed the same level. `LL_NONE`: nothing, and nothing marked, so that a later setting still logs it. And `Logging::LL_LAST`, which is no level | the first: the report is there at debug level. The rest is new |

**Existing tests which change**
- `FidelityReport_AFailureIsLoggedWholeAndFailsNobodyTests` (h2profiles): `LL_DEBUG` becomes `LL_TRACE`
  (`TestFidelityReportLog.h:122`).
- `FidelityReport_NeverShowsTheOpeningsBytesTests` (h2profiles5): the first `LevelPusher` (`TestFidelityReport.h:1395`)
  becomes `LL_TRACE`. The one of the canary stays.
- `FidelityReport_TheLogIsOncePerProfileAndBackendTests` (h2profiles5): the part in which the log is off runs at
  `LL_DEBUG` (`TestFidelityReport.h:1539`), and the other at `LL_TRACE` (`:1547`). The comments there and at
  `suppliedProfile( )` (`:628`) say "trace".

**Documents:** design §6.6, its first paragraph and the amended one (`http2-design.md:1862`, `:1870`);
`issues/l7-g-fidelity-report-design.md:16`, §3.6 (`:274-282`) and `:495`; the class note of `HeaderProfileRules.h`.
ISSUE-2 in `issues/README.md` gets a dated line that it is done and in which commit. To close it is the maintainer's.

**What the implementation adds** (2027-01-02), all from its first review:
- *Step 3 goes both ways.* With the mark for a length alone, the zero which a caller wrote for a `POST` or `PUT` without
  a body was taken out and written nowhere, and a server may answer a 411 to that. What the caller gave goes with the
  rest wherever the place which this request needs is missing. That was so before this change-set too.
- *The report asks for that place as well,* by whether the caller gave a body. For a request whose empty body goes out
  as data, as for Firefox, it said something untrue with the mark for the zero alone, and nothing of a zero which went
  last with the mark for a length alone. And it names a zero which the caller wrote where the profile has no place for
  it. The rule for a due zero is one function, `isEmptyBodyLengthDue( )`, for the builder and the report.

**Windows:** nothing beyond the matrix.

### CS-53 — error handling in `core/` and `cmdline/`

**Items:** ISSUE-3, the places of `core/` and `cmdline/`, D6 and D9. **Size:** L, of small steps. **Gate:** library.
**Depends on:** nothing.

**Owns:** the files named in the steps, and the root `AGENTS.md` for one sentence (step 10). Tests: a new shared
header, `utf_baselib_utils`, `utf_baselib2`, and rows in `utf_baselib`, `utf_baselib_cmdline` and `utf_baselib_data`.

**Read first:** "Error Handling" in the root `AGENTS.md`; the audit, its part on the library; `core/CPP.h:48-130`,
`:300-350`; `core/ErrorHandling.h:505-575`; `core/FsUtils.h:366-390`, `:650-660`, `:853-885`; and each place.

**Today, and the change.** The places do not depend on each other. Each is a step.

1. **The last words of a process** (`core/CPP.h:104`, `BL_NOEXCEPT_END( )`). They are `e.what( )`, the file and the
   line. The type, the code, the error infos and the nested causes are lost, and nobody is left to ask. The macro
   prints the whole diagnostics behind that (P29):
   - `CPP.h` declares `inline std::string unrecoverableErrorText( SAA_in const std::exception& exception ) NOEXCEPT;`
     in `bl::eh`, with the include of `<string>`, and the macro says
     `BL_RIP_MSG( e.what() << "\n" << bl::eh::unrecoverableErrorText( e ) )`.
   - A new header, `core/detail/DiagnosticInformation.h`, defines it. Both functions `diagnostic_information( )` and
     the type `errinfo_nested_exception_ptr` move there from `ErrorHandling.h`, with the names of Boost which they use.
     It needs `CPP.h` and `boost/exception` and nothing else. `ErrorHandling.h` includes it, so nobody has to change an
     include.
   - The last line of `CPP.h` includes it too, with a comment which says why: `CPP.h` has functions of its own which
     use the macro, such as `secureWipe( )`. Without the definition a unit which includes `CPP.h` alone does not
     compile any more. And not `ErrorHandling.h` in its place, as this plan had it first: that one includes
     `MessageBuffer.h`, so a unit which begins with `MessageBuffer.h` would meet `ErrorHandling.h` ahead of the class
     which it uses. (*All three tried* with both compilers and with each of seven headers first,
     `logs/plan-review-astra3-2027-01-01/header/`.)
   - `unrecoverableErrorText( )` answers with `diagnostic_information( )`, and with nothing where that throws. This is
     a broad handler which is allowed: the process ends in any case, `what( )` has been said, and the comment says
     both.
   - `diagnostic_information( )` itself must not end the process first, nor throw what it finds. Today it ends the
     process for a chain in which a link is null (*tried*, `logs/plan-review-astra-2027-01-01/small-probes.txt`), and
     its text then speaks of a null pointer and not of the failure. For a chain which comes back to itself it never
     ends. So the walk stops at a null link and behind 32 links, which is the depth of `OwnFailure`, and says that it
     has stopped. It also means that nobody writes into a link which `OwnFailure` has left shared. A
     `std::bad_exception` in the chain goes on ending the process (D13). The comment at `cpp::safeRethrowException( )`
     (`core/CPP.h:646`) names the decision, and says that it holds for a failure which is only read as well.
   - The same text goes into the two places of the thread pool (step 3).
2. **The file with the details** (`cmdline/EhUtils.h:142`). When it cannot be written, the error line goes out without
   a word on why. The handler takes the exception by name. The error line gets "The technical details could not be
   written to a file: " and its `what( )`, and a second line, at debug level, has it whole. The comment says why the
   handler is broad: what has to be reported is the first failure.
3. **The thread pool** (`core/ThreadPoolImpl.h`). `abortIfUnhandled` goes, with the member, the constructor's argument
   and both tests of it (`:112`, `:291`; P30). A failure in a thread of the pool which nobody handles ends the process,
   as it does today whatever the setting says, and the last words have it whole. The destructor becomes
   `BL_NOEXCEPT_BEGIN( ) disposeInternal( true ); BL_NOEXCEPT_END( )`.
4. **`tryRetryOnAllErrors( )` goes (D6),** both of them (`core/Utils.h:192`, `:244`). They answer `false` to every
   failure, and say what it was only when the caller asks. `retryOnAllErrors( )` takes the same arguments and throws
   the last failure. It stays: it loses nothing, and its caller has asked for all errors by its name.
5. **The priority on Windows** (`core/detail/OSImplWindows.h:3160-3180`). When the old priority cannot be restored,
   nothing is said. `BL_SCOPE_GUARD_WARN_ON_FAILURE( )` takes the place of the guard with the empty handler.
6. **Causes which are cut off:**
   - a command line which cannot be split (`core/detail/OSImplUNIX.h:1518`) gets the exception of the tokenizer as its
     nested cause. That one says what is wrong with an escape and quotes nothing;
   - `JsonException` of the Boost.JSON backend, at both places (`core/detail/BoostJsonImpl.h:385`, `:457`), gets the
     parser's. Its text has a code and a place in Boost's source, and nothing of the input.

     The second place, the one for a stream, has more wrong with it. The parser is asked for a code there, and the
     exceptions which are made of that (`:424`, `:441`) pass by the handler (*tried*,
     `logs/plan-review-2027-01-01/analysis/json-stream.txt`). What does reach the handler is a failure of the stream
     itself, and that is told as a fault of the text: a file on a broken disk is a "JSON parser error" (*tried*,
     `small-probes.txt`). So `write( )` and `finish( )` are called without the code, and throw. And the `try` stands
     around these two calls alone, for instance in a small function which takes the call, and no longer around
     `input.read( )`. Then a fault of the text has its cause and its line in the log, as with the older backend, and a
     failure of the stream goes on as what it is.

   json-spirit throws an `Error_position`, which is no `std::exception`. Its line, its column and its reason are in the
   error infos already. Do not chain it: `eh::diagnostic_information( )` would fail on such a link.

   For a stream these three are wrong, whatever the fault is: "not a value", at line 1 and column 1 (*tried*,
   `json-spirit-stream.txt` beside `small-probes.txt`). A first pass over the stream only says whether it is well
   formed, and the second one, which is there to say what is wrong, finds the stream at its end
   (`core/detail/JsonSpiritImpl.h:764`). So `readFromStream( )` of that backend reads the stream into a text first, and
   both passes get the text. Three things stay as they are: the stream throws by itself when it cannot be read
   (`badbit`, `:766`), and that failure comes out as what it is; the log has the one line of today at debug level, and
   not the text, since D9 is about `readFromString( )`; and the whole document is in memory while it is parsed, now as
   a text beside what is made of it.
7. **`throw e;`** in `remapIncorrectValueTypeException( )` (`core/detail/JsonSpiritImpl.h:1083`) is never reached,
   because each branch above throws. It goes.
8. **`validateTime( )`** (`core/DateTimeValidationUtils.h:66-82`) finds out by a conversion which throws whether a text
   is a number. Each of the three parts has to be two characters from `0` to `9`, and the value is worked out from
   these. So `+1:00:00` is refused, which passes today.
9. **The name of an endpoint** (`core/NetUtils.h:167`, `remoteEndpointIdNoWait( )`). It answers `<unknown>` to every
   error code. It goes on doing so for the three which say that there is no connection: `not_connected`,
   `invalid_argument` (macOS says this) and `bad_descriptor`. For any other code it answers `<unknown: ` with the code
   and `>`. Its note says that it is for a line of the log.
10. **The JSON parser's log line stays (D9).** No code changes.
    - The comment at both places (`core/detail/BoostJsonImpl.h:367`, `core/detail/JsonSpiritImpl.h:743`) names D9.
    - "Keep secrets out" in the root `AGENTS.md` gets the exception, in these words, which the maintainer has approved.
      The file gets its next version and a line in its changelog with it:

      > One exception: the JSON reader of `core/` writes a text which it cannot parse to the log at trace level, up to
      > a limit, since that is often the only trace of what the other side sent. Nothing else may.

11. **A failure which looks like success** (`core/EcUtils.h:65-84`, `getErrorCode( )`). It makes a number out of a
    failure, which the functions of a plug-in return to the program (`core/PluginDefs.h:373`, `loader/Resolver.h:69`).
    For one whose error code is a zero of the generic category it answers 0, which means success (*tried*,
    `small-probes.txt`). It answers `eh::errc::no_message` there, as it does for a failure without a code. *(Corrected
    2027-01-02: this plan took it for the exit code of a program.)*
12. **Two places of `core/FsUtils.h`.**
    - *Removing a file which has just gone* (`trySafeRemove( )`, `:371`). On Windows it asks `isDirectoryJunction( )`
      first, and that throws an `UnexpectedException` for a path which is not there (`:855`), past a function whose
      answer is a code. So it asks `fs::symlink_status( path, ec )` first. Only for a `symlink_file` or a
      `reparse_file` it asks `os::isJunction( path )`, and for a junction it calls `os::deleteJunction( path )`. Both
      stand inside the `try` which has a handler for `eh::system_error`, since the path can go at either moment. Where
      `eh::errc::no_such_file_or_directory == e.code( )` there is nothing left to do here, and any other code is the
      answer. (Not by `eh::isErrorCondition( )`, which does not know the numbers 2 and 3 of Windows. Nothing on Linux
      shows a mistake there. CS-54a, second trap of step 3, has more.) Not `deleteDirectoryJunction( )` as today: it
      asks once more whether the path is a junction, and throws an `UnexpectedException` too where that has gone in
      between. Behind all this, and for every other answer of the first question, an error among them, the removal
      follows, and its code is the answer. What is gone is then removed without an error there as well, as on Linux.
      CS-54a counts on that (its step 3).

      `trySafeRemoveAll( )` has the same question twice (`:442`, `:456`), for a path whose status it has just read, and
      answers with a code too. There it asks `os::isJunction( path )` in such a `try` as well. Where the path has gone,
      the removal behind it follows. Any other code is the answer.
    - *A rename which cannot be undone* (`makeHidden( )`, `:653`) throws its code away. The directory then has a name
      which nobody knows. A line at level `warning` names both paths and the code.
13. **A value of the wrong type in the older JSON backend** (`remapIncorrectValueTypeException( )`,
    `core/detail/JsonSpiritImpl.h:1033`) is told by the text of json-spirit's exception. That decides more than the
    wording: only a text which fits makes the new exception one for users, and a server shows such a text to its client
    where it says "unexpected error" otherwise (`data/eh/ServerErrorHelpers.h:171`). It stays, by D12. The comment
    there names the decision and says that json-spirit gives nothing but the text. What was not taken: accessors of
    `value_wrapper` (`core/detail/JsonSpiritImpl.h:114`) which ask for the type first.

    *Found while it was done (2027-01-02):* where that backend does not know the text, its new exception left out which
    property it was about, and `JsonExceptionRemappingAndContext` (data), which wants the same of both backends, is red
    with it. It says so now, in the words of the other backend.

**What the implementation adds** (2027-01-02), all from its first review, and all about step 1:
- A cause which is no `std::exception` came out of `diagnostic_information( )`, and ended the process ahead of its last
  words. It is a sentence in the text now.
- *The terminate handler* (`core/detail/OSImplPlatformCommon.h:661`) said "Exception handling failure" and nothing of
  the exception. That is the end of each process which an exception leaves by a thread, by `main( )` or by a function
  which may not throw. It has the whole text behind that line now, as the other two places have.
- *While another thread writes* (the stdio lock is not free then, and nobody may wait for it here), the last words were
  the name of the file alone. They are whole now too, but for the number of the line: `BL_RIP_FAILURE( )` says them, in
  all three places.
- The first has a row in `BaseLib_TestNestedExceptionDiagnostics` (`utf_baselib`). `BaseLib_TheLastWordsAreWholeTests`
  has a child for each of the other two, and one for a thread of the pool.

**Traps**
- *Step 1.* The macro is used in headers which come ahead of `ErrorHandling.h` (`MessageBuffer.h`, `Logging.h`,
  `OS.h`), so the declaration has to stand in `CPP.h`, in front of the macros' first use. And the include has to stand
  at its end: the new header includes `CPP.h` and uses what is in it. Build the whole library before the review, with
  both compilers, and run `heads.sh` beside the evidence once more. It compiles a unit for each header which can come
  first.
- *Step 1.* The text is made while the stdio lock is held (`tryStdioText( )`), and that function is `noexcept`. So
  nothing may leave the new function.
- *Step 1.* The text has several lines now. Its first one is what it was, so whoever watches a program for the line
  beginning with "ERROR: RIP" still finds it, with the same words.
- *Step 1, its case.* The reading of the child's output ends only with the child. So the wait with the bound cannot
  stand behind it. The two run side by side, as in the pinger (`tasks/utils/Pinger.h:249-266`): when the bound is
  reached, the child is terminated, and that ends the reading.
- *Step 1, its case.* The child ends by `SIGABRT`, and on Windows by an exception which nobody handles. No other case
  ends a process so on purpose, and the harness does not catch it (`--catch_system_errors=no`, `Utf.h:170`). So the
  child first keeps the system from making something of it. On Linux that is `::prctl( PR_SET_DUMPABLE, 0 )`: where
  `core_pattern` is a pipe, as on the host of this plan, the program behind it is started for each crash, whatever the
  limit on core files says. On Windows it is `::SetErrorMode( SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX )`: a
  dialog would hold the child until somebody answers it.
- *Step 3.* Whoever passes the argument gets a compile error. In the repository that is one test
  (`utf_baselib/TestBaselibDefault6.h:123`), which passes `false` and goes on without it.
- *Step 7.* `e` is still used above it. Build `utf_baselib_data` once with the older backend (§1, "Rules which bite in
  this code"), and run it. That also shows the rows of step 6 with it.
- *Step 9.* `NetUtils_RemoteEndpointIdTests` asks a socket which was never opened and expects `<unknown>`. That is
  `bad_descriptor`.

**Browser profiles:** nothing is sent differently.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `BaseLib_TheLastWordsAreWholeTests` (utils, a new file) | first `eh::unrecoverableErrorText( )` by itself, with a chained exception which has a code. Then the module runs itself as a child, as `UtfOtherThreadsWarningFailsTheCaseTests` does (`TestLoggingOtherThreads.h:290`), whose case throws that exception inside a `BL_NOEXCEPT` block. The parent looks in the output for the outer text, the type, the code and the text of the nested cause, and checks that the child did not end well. It waits for the child for 60 seconds at most (`os::tryTimedAwaitTermination( )`), which the model does not, and then terminates it and fails. The child's case is skipped unless it is asked for with `--is-client`. The function which runs a case as a child goes into a header of its own, `src/utests/include/utests/baselib/ChildProcessTestUtils.h`, since CS-54b uses it too | the first part is new. The output of the child has the outer text alone |
| `BaseLib_TestNestedExceptionDiagnostics` (`utf_baselib/TestBaselibDefault3.h:479`), rows more | a chain whose inner link is null, and one of 40 links. Both come out as far as they go, with the word that the rest is left out | the first ends the process, so show its red once by hand. The second has all 40 |
| `CmdLineEhUtils_ProcessExceptionWritesPrivateDumpFile` (cmdline), a part more | the directory for temporary files does not exist, as in its last part. A logger collects what goes out | nothing says why |
| `BaseLib_OSSplitCommandLineArgumentsTests` (`utf_baselib/TestBaselibDefault9.h:127`), a row more | `foo bar\`: the exception has a nested one | none |
| `JsonParseMalformed` (data, `TestJsonAbstraction.h:662`), a row more | a text which is no JSON, as a text and as a stream: the exception has a nested one. Only with Boost.JSON | none |
| the same case, another row | a stream whose buffer throws a `SystemException`, as `BrokenSource` of `SmallProbes.cpp` does (Appendix B) | it comes out as a `JsonException`. With the older backend a control |
| the same case, with the older backend only | a malformed stream: the line and the column of the fault are the same as for the text | line 1, column 1 |
| `DateTimeValidation_ValidateTime` (baselib2), rows more | `+1:00:00`, `00:+1:00`, `1 :00:00` | the first two are accepted. The third is a control |
| `NetUtils_RemoteEndpointIdTests` (baselib2), rows more | a type with a `remote_endpoint( ec )` which gives the code of the row: the three above, and `access_denied` | all are `<unknown>` |
| `BaseLib_EcUtilsGetErrorCodeMapping` (`utf_baselib/TestBaselibDefault6.h:281`), its row on the zero | a failure with an error code of zero in the generic category. The row had the 0 as what is expected, and asked for a deliberate edit | 0 |
| `FsUtils_TestSafeRemove` (`utf_baselib/TestBaselibDefault.h:5977`), a row more | `trySafeRemove( )` and `safeRemove( )` of a path which is not there: no error and no exception | red on Windows only. Here a control |

These have no case: step 4 takes something away; step 5 and the second half of step 12 need a failure of the system;
step 7 changes nothing; step 10 is about a text; and step 13 is about a comment, and has a case already.

**Existing tests which change:** `BaseLib_ThreadPoolExceptionHandlingTests` (`utf_baselib`), by its argument and the
comment on what happens without the callback. `BaseLib_RetryOnErrorTests` loses its three parts on
`tryRetryOnAllErrors( )` (`utf_baselib/TestBaselibDefault.h:7519-7549`). What they check beside the answer is checked
for the functions which stay. `BaseLib_EcUtilsGetErrorCodeMapping` by the row above.

**Documents:** the audit; the root `AGENTS.md` (step 10); the entries of ISSUE-3 in `issues/README.md`; the release
notes: the last words of a process, the thread pool's argument, `tryRetryOnAllErrors( )` with the function to take in
its place, the time which is refused, a broken stream which is no JSON error any more, and the code of a plug-in.

**Windows:** step 5 compiles there only. Run `utf_baselib_setprio`; the first case, whose child must end by itself
there and open no dialog; `FsUtils_TestSafeRemove`, which shows the first half of step 12 there alone; and
`FsUtils_TestSafeRemoveAll` (`utf_baselib/TestBaselibDefault.h:6040`), whose junctions are removed another way now.

### CS-54a — error handling in `messaging/`

**Items:** 13, D8, D10, D11, the broker's part of row 2.2, and ISSUE-3: what is left of `messaging/`, and two places in
`security/`. **Size:** M.
**Gate:** library. **Depends on:** CS-50, which makes the test module; CS-53, on whose step 12 the storage counts; and
CS-58, since when the server gives the code of a failure without one.

**Owns:** in `messaging/`: `BrokerBackendProcessing.h`, `BackendProcessingBase.h`,
`BrokerDispatchingBackendProcessing.h`, `ProxyDataChunkStorageImpl.h`, `DataChunkStorageFilesystem.h`,
`checkToPrintExceptionInfo( )` in `TcpBlockTransferServer.h` and `asyncrpc/ConversationProcessingBaseImpl.h`; in
`security/`: `AuthorizationCacheImpl.h`, `AuthorizationServiceRest.h`, and a comment in `SecurityInterfaces.h`; and one
function in `core/NetUtils.h`. Tests: `utf_baselib_tasks5`, a case in `utf_baselib2`, and rows in
`utf_baselib_messaging`, `utf_baselib_messaging2`, `utf_baselib_data`, `utf_baselib_io`, `utf_baselib_io2` and
`utf_baselib_security3`.

**Read first:** "Error Handling" in the root `AGENTS.md`; the audit; each place with its callers;
`messaging/TcpBlockTransferServer.h:165-365`; the probes `AuthServiceProbe.cpp` and `BrokerContinuationProbe.cpp` with
what they printed (Appendix B).

**What becomes of a message which fails.** The block server tells two kinds of failure apart (`chk4ServerErrors( )`,
`messaging/TcpBlockTransferServer.h:255`). A `ServerErrorException` goes to the client, and the server's connection goes
on. Where it has no code for the client, a messaging server says `AuthorizationFailed` since CS-58, and a storage's
server only that it has failed. Any other exception ends the connection, and a storage's server too
(`async/AsyncExecutorWrapperBase.h:287`). A broker's goes on (`messaging/AsyncMessageDispatcherWrapper.h:245`). Both
kinds go to the server's log, whole and at debug level (`messaging/TcpBlockTransferServer.h:230`), but for those which
are marked as expected or which are the ordinary end of a socket.

**Today, and the change.** The steps do not depend on each other, but for 4 on 1. Step 6 begins where D8 in step 4
ends.

1. **The parser of the broker's protocol part** (`messaging/BrokerBackendProcessing.h:217-300`) makes a new exception
   in place of the one which it caught, and takes every exception for a bad UUID. And a message without one of its
   three required properties is no bad message for it: the data model throws a `UserMessageException` then, which has
   no code, and the client is told `AuthorizationFailed`.
   - *The JSON.* A `try` of its own takes the place of `tryCatchLog( )`. Its handlers for `JsonException` and
     `UserMessageException` throw the same `ServerErrorException` as now, `ProtocolValidationFailed`, with the caught
     one as its nested cause. The gateway's reader of such a message takes the same two
     (`rest/HttpServerBackendMessagingBridge.h:1161`).
   - *The UUIDs.* `BL_CHK_SERVER_ERROR( false, uuids::isUuid( id ), … )` with the same code and text, and then
     `string2uuid( id )`. So nothing is caught. The comment on GCC 5 and 6 goes with the handler: `string2uuid( )` has
     not thrown `std::ios_base::failure` since it checks by itself (`core/Uuid.h:88`).
2. **`throw;` outside its handler (13),** in `messaging/asyncrpc/ConversationProcessingBaseImpl.h:775-790` and
   `messaging/ProxyDataChunkStorageImpl.h:556-590`. Each gets a `try` and a handler of its own, which logs as
   `tryCatchLog( )` does (a warning with the text, and the whole at debug level) and has the `throw;` in it. The
   comment in the second one, on why the failure is not swallowed, stays.
3. **The storage which keeps chunks as files** (`messaging/DataChunkStorageFilesystem.h`) goes by the error code (P31).
   Another client can remove a chunk at any time. So "no such file" gives "the chunk does not exist". Every other
   failure goes on as it is, and ends the server, as the comment there wants it for a broken disk. On Windows a file
   which is just being deleted gives "access denied", and for that code each call keeps the answer which it has today,
   but for the first one, which has none:
   - `:198`, the first look of `load( )` and `remove( )` (`getExistingChunkPath( )`), uses the overload of
     `path_exists( )` which throws. So on Windows a chunk which is just being deleted ends the server here, ahead of
     everything below. It asks `fs::path_exists( path, ec )`. The chunk does not exist where the answer is no and the
     code is none or "no such file", and on Windows also where it is "access denied". Any other code is thrown.
   - `:233`, `file_size( )`: every code means "the chunk does not exist" today. Now "no such file" does, and on Windows
     "access denied". A real one cannot be told from it there.
   - `:257`, `fopen( )`, and `:309`, `safeRemove( )`: the handlers catch `eh::system_error` in place of
     `std::exception`. Nothing else comes from these two calls, from the second one since CS-53. Behind "no such file"
     the chunk is gone. Behind "access denied" on Windows they ask the file system once more, as they do now.
   - *That second question* is `fs::path_exists( path, ec )`. The other overload can throw, and its failure would take
     the place of the first one. For a file which is gone it answers no and **sets the code as well**, to "no such
     file" (*tried*, `logs/plan-review-astra-2027-01-01/small-probes.txt`). So the chunk is gone where the answer is no
     and the code is none or this one. With any other code nothing is known, and the first failure goes on.
   - The comparisons stand in two private functions, one for a code alone and one for a failure with its second
     question. Their comment says all this and names P31.
4. **The broker's own failures (D10), and an authorization service which cannot be asked (D8).** The codes which the
   client gets stay as they are. What changes is the broker's log, and that a failure of the continuation gets such a
   code too. All of it is about `BrokerBackendTaskT` in `messaging/BrokerBackendProcessing.h`, unless another file is
   named.
   - *What checks the sender is marked.* The calls into the authorization cache are wrapped where they stand, by
     `chkToWrapInServerErrorAndThrow( )` with `AuthorizationFailed`: in `parseAndProcessProtocolData( )` from
     `createAuthenticationToken( )` to the end (`:475-487`), and `update( )` in `postAuthorization( )` (`:499`). So
     what they throw is a `ServerErrorException` from there on, with the code, the text and the cause which it has
     today. The third is the authorization task itself, which `continuationTask( )` knows by its state
     `Authorization`.
   - *Not everything which these calls throw is about the sender.* The cache keeps a map, and checks what its service
     gives it. When something fails there, nobody can be checked, as when the service cannot be asked. So that is
     logged by the rule of D8 as well: whole, at level `error`, and once. It has a flag of its own beside the one of
     D8, and both go back at the same place. A cache of a program's own which refuses by another type would take the
     one line of an outage which follows otherwise. It is a failure which has neither an errno nor an error code and is
     none of the types which say that a token is no good: `SecurityException`
     (`security/AuthorizationServiceRest.h:369`), `ArgumentException` for one which is no Base64
     (`core/SerializationUtils.h:293`), and `InvalidDataFormatException` for a list of properties which cannot be read
     (`core/StringUtils.h:1405`). The comment in `security/SecurityInterfaces.h` at the functions of the cache names
     the three, and says what becomes of any other type. So do the release notes.
   - *What comes from anywhere else is the broker's own.* `chkToRemapToServerError( )` and
     `chkToWrapInServerErrorAndThrowT( )` (`messaging/BackendProcessingBase.h:259`, `:230`) get an argument, `false`
     unless it is given: whether a failure of the broker's own is logged, whole and at level `error`, before it gets
     the default code. Its own is one which is no `ServerErrorException` and has neither an errno nor an error code.
     One with a code is an ordinary end, such as a cancel or a peer which has gone. The dispatching backend says
     `true` in both of its places (`messaging/BrokerDispatchingBackendProcessing.h:384`, and `:116`, which gives no
     default code: the server does, since CS-58), and so does `continuationTask( )` (`BrokerBackendProcessing.h:517`)
     but for the state `Authorization`.
   - *A failure which is marked as expected* has no line in the broker's log at any level today, since the server
     leaves it out. One with the code of a socket gets that mark (`isExpectedSocketException( )`, in
     `wrapInServerError( )`). So when a backend of a program's own loses a connection, the sender hears
     `AuthorizationFailed` and nothing says why. So `checkToPrintExceptionInfo( )`
     (`messaging/TcpBlockTransferServer.h:198`) is told whether the client hears the failure's own code. Where it does
     not, the failure goes to the log, whole and at debug level, whatever its mark. Only a cancel with nothing behind
     it is left out, as P37 has it. *Found by the review of CS-58.*
   - *What a cancel with nothing behind it is.* To ask for a nested cause is not enough. A task whose socket the cancel
     has shut down puts a cancel around whatever it has failed with (`TcpSocketCommonBaseT::onTaskStoppedNothrow( )`,
     `tasks/TcpBaseTasks.h:111`), and that is another cancel most of the time. And `wrapInServerError( )` puts its own
     exception around every failure, with the code of that one (*tried*,
     `logs/plan-review-carbon-2027-01-01/bare-cancel.txt`). So `core/NetUtils.h` gets a predicate,
     `isBareCancel( eptr )`. It stands apart from those for a peer which has gone, since its question is another one. It
     says yes where the chain has at most 32 links, as far as the formatter goes, and each has the code
     `operation_aborted`. It says no for a null. The reason of a deadline has another code or none, so a cancel with a
     reason is no such cancel. Nor is that of a TLS handshake which was cut off, in some cases: up to a third of these
     have a truncated stream behind the cancel where many are cancelled at once (*tried*,
     `logs/reviewer-plan/carbon/cancel-chain.txt`), and on Windows it can be the code 10058. That is one line too many
     at debug level, and a real failure behind a cancel stays visible. The note says that such a cancel can have one.
   - *Two codes which contradict each other.* Where a failure has an errno and no error code, and the call gives a
     default, `wrapInServerError( )` adds the error code of the default (`messaging/BackendProcessingBase.h:192`). The
     log then has "errno 16" beside "Permission denied", and `isExpectedException( )` takes the failure for one of the
     broker's own. The error code is made from the errno there. *Found by the review of CS-58.*
   - *What the continuation throws itself* passes by all of that today. Where there is no dispatcher (`:586`), or the
     dispatcher throws (`:593`), the exception leaves `continuationTask( )` as it is, without an errno (*tried*,
     `logs/plan-review-astra-2027-01-01/broker-continuation.txt`). So the client is told nothing and loses its
     connection. From now on the whole body of `continuationTask( )` runs inside `chkToWrapInServerErrorAndThrowT( )`,
     with `AuthorizationFailed` and with the new argument. The lock of the task is taken inside, and nothing is logged
     under it.
   - *The same for a backend of a program's own.* Where the broker does the dispatching for it, `DispatchingTaskT` asks
     the backend's task for its continuation (`messaging/BrokerDispatchingBackendProcessing.h:106`), and what that one
     throws goes past the remap below (`:116`). So the body of that `continuationTask( )` runs inside the same
     function, with the new argument, and without a default code, as at `:116`. By D10 such a failure without a code
     has its line at level `error`.
   - *A dispatcher which returns no task* ends the process today: the null is in `m_wrappedTask` before it is checked,
     and the next one who asks the wrapper meets an assertion (*tried*). So the new task goes into a local first, is
     checked there, and becomes the wrapped one only then.
   - *A service which cannot be asked (D8).* When the authorization task has failed, a private function says what the
     failure means. A `SecurityException` and an `HttpException` with a status from 400 to 499 are refusals. A cancel
     is neither, by the code of the outermost exception, unless a `TimeoutException` stands behind it, within the
     same 32 links: that is the reason which each deadline of the library gives, and so no answer in time. Everything
     else means that nobody can be checked: no connection, no answer in time, a 5xx. That is logged whole at level
     `error`, also where the failure is marked as expected, as a refused connection is. It is logged once: a small
     object, which `BrokerBackendProcessingT` makes and hands to each of its tasks, has an atomic flag for it.
   - *The order.* `continuationTask( )` reads the state under the lock of the task and lets go of it again. Then the
     function of D8 looks at the failure, and only then the failure is remapped. Behind the remap it is a
     `ServerErrorException`, and its type and its status are to be found in the nested cause only.
   - *A cancel between two of its tasks* is lost today. The wrapper hands a cancel to the task which it has at that
     moment. The first one reads the message and asks the cache, and a cancel only marks such a simple task
     (`tasks/TaskBase.h:1411`). So the check starts behind the cancel, and nobody cancels it: the connection of the
     block server acts on the first cancel only, and gives its operation up with it
     (`messaging/TcpBlockTransferServer.h:1544`). A broker which stops then waits for the check, for 30 minutes by
     default where the service takes the connection and never answers (`http/Globals.h:187`). It is rare, 4 of 2000
     cancels (*tried*, `logs/reviewer-plan/carbon/lost-cancel.txt`, and with a whole broker `stop.txt`). So
     `requestCancel( )` remembers the cancel under the lock of the task, and `scheduleNothrow( )` hands it to whichever
     task starts, as `messaging/TcpBlockTransferClient.h:1556` does since CS-45. *Found by the review of the fifth
     revision. The record's row 2.2 had it as harmless.* `lost-cancel.sketch.diff` beside the probes has it, and with it
     none is lost.
   - *The flag of D8 goes back* when the service has let a sender in, and so behind `update( )` in
     `postAuthorization( )`. Not where the authorization task has succeeded: the library's own service reads a refusal
     out of the answer behind that (*tried*, `logs/plan-review-2027-01-01/analysis/auth-service.txt`, its second part).
     A refusal must not take the flag back, although the service has answered: a client with a bad token could bring the
     line back again and again, while the service answers only now and then. And a sender who is in the cache says
     nothing about the service.
   - The comments at the two default codes (`messaging/BrokerBackendProcessing.h:526`,
     `messaging/BrokerDispatchingBackendProcessing.h:384`) say why it is `AuthorizationFailed` whatever has failed, and
     name D10. The one at `defaultServerError( )` does so since CS-58. The one at the flag names D8.
5. **`tryUpdate( )` of the authorization cache** (`security/AuthorizationCacheImpl.h:254`) answers null to every
   failure of the authorization task, also where the service cannot be asked, and nobody hears why. To answer null is
   its contract (`security/SecurityInterfaces.h:215`), and stays. But it writes the failure to the log first, whole and
   at debug level.
6. **An answer of the authorization service which cannot be read (D11).** The library's own service reads it in
   `extractSecurityPrincipal( )` (`security/AuthorizationServiceRest.h:575`), which throws two kinds of failure. A
   refusal has the status which the service gave (`errinfo_service_status`, `:784`). Everything else means that nobody
   can be let in as long as the service answers so: a `SecurityException` without that status, for a property which is
   not there or a pattern of the configuration which does not fit (`chkProperty( )`, `:244`, and four checks of the
   function), and an `ArgumentException`, for a token which is no Base64 (`:856`).
   - Today's function becomes a protected one. The public one calls it in a `try` with a handler for each of the two
     types, which logs the second kind and has the `throw;` in it. The broker sees a refusal, as before.
   - The line is at level `error`, and has the failure whole and the host of the service. It does not have the answer,
     in which there can be a new token. The failure names the property, and never its value.
   - It is logged once: an atomic flag of the service says that it was, and goes back when the protected function has
     returned a principal. A refusal does not take it back, for the reason which step 4 gives for the flag of D8.
   - Its note names D11. `d11.sketch.diff` (Appendix B) has all of it.

**Traps**
- *Step 1.* A nested cause which quotes its input could show a credential. Boost.JSON's text has a code and a place in
  its own source, and `JsonException` from the data model names properties. Check both against a message with a token
  in it.
- *Step 1.* `uuids::isUuid( )` is stricter than `string2uuid( )` in one thing: the latter skips white space ahead of
  the digits (*tried*, `logs/plan-review-astra2-2027-01-01/second-probes.txt`). So an identifier with a space in front
  is refused from now on, as one with a space behind it is today. That is meant so: what goes on to other peers is the
  text, and not what was read out of it. The release notes say it.
- *Step 2.* Whoever takes a conversation's failure sees the same exception as before.
- *Step 3.* A storage which throws anything but "the chunk does not exist" takes the server down, by the comment there.
  That is meant so for a broken disk. Today such a disk would say that the chunks are gone.
- *Step 3.* So nothing of an ordinary race between two clients may get past these handlers. The worst case is two which
  remove the same chunk. On Windows `safeRemove( )` throws an `UnexpectedException` for a file which has just gone, and
  the handler as it is today takes that. The narrower one would not, and the server would end. CS-53 mends
  `safeRemove( )` itself (its step 12), and no run on Linux shows either. Do not change the handler ahead of CS-53.
- *Step 3.* Compare with the condition, `eh::errc::no_such_file_or_directory == ec`, and not by
  `eh::isErrorCondition( )`. Despite its name that one compares codes. On Windows the functions of the file system give
  the numbers of the system (2, 3 and 5), which it does not know, and a chunk which another client has removed would
  take the server down. `os::fopen( )` gives an `errno` there, and the condition covers both. Boost maps 2 and 3 to
  "no such file", and 5 to `permission_denied`, as it does a sharing violation
  (`boost/system/detail/system_category_condition_win32.hpp`).
- *Step 4.* The line at level `error` fails a test case which provokes it. In the logs of the last gate one does:
  `IO_BrokerDispatchingBackendTaskSelectionTests` (`utf_baselib_io/TestIO.h:5559`), by an `ArgumentException` which has
  no code. It gets the logger for errors. A second one has come since, with CS-58: the row "no code" of
  `Messaging_AFailedMessageIsNotAcknowledgedTests` (messaging2). It gets the logger too, and asks for the line. The
  cases with bad cookies stay as they are: what the cache of the tests throws for the token `unauthorized` has a code.
  For any other one it throws an `UnexpectedException` without a code (`TestMessagingUtils.h:340`), and no case gives
  one.
- *Step 4.* Every failure which gets the default code has the errno of a refusal, a cancel too. It is the error code
  which tells them apart: that of a cancel stays `operation_aborted` (*tried*).
- *Step 4.* D8 does not ask `net::isBareCancel( )`. When a broker stops while its checks are in their TLS handshakes,
  some of these end with a truncated stream behind the cancel. By that question 6 of 20 stops would say that nobody can
  be checked (*tried*, `logs/reviewer-plan/carbon/broker-stop.txt`). A cancel with a `TimeoutException` behind it comes
  from a task of a program's own only. A handshake of the library's own service is ended by the time limit of the
  request, and the `TimeoutException` of that is the outermost one (the same file).
- *Step 4.* Nobody outside may be able to fill the log. A malformed message is `ProtocolValidationFailed` since step 1,
  and a token which cannot be read fails ahead of the authorization task, in a call which is marked, by one of the
  three types which have no line. What another type says there is logged once.
- *Step 4.* An answer which the library's own service cannot read is a `SecurityException` as well
  (`security/AuthorizationServiceRest.h:253`), and so a refusal for the broker. It cannot tell the two apart, since a
  service of a program's own may refuse with the same exception. The service writes the line itself (step 6).
- *Step 4.* The failure of an authorization task goes into the ordinary log now. The one of `AuthorizationServiceRest`
  runs in secure mode, so no token is in it. A service of a program's own has to see to that itself, and the comment at
  `AuthorizationCache::createAuthorizationTask( )` (`security/SecurityInterfaces.h:210`) says so. That holds for step 5
  too.

**Browser profiles:** not concerned.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `BackendTests` (messaging), rows more | the "invalid json test" and the invalid UUIDs: what comes back for the first has the `JsonException` behind it. The UUIDs are controls. Neither block fails today when nothing is thrown (`TestMessagingDefault.h:1107`, `:1131`): add the `UTF_FAIL( )`. An identifier with a space in front of it: `ProtocolValidationFailed`. And a text which is JSON and has no `messageId`: the same, with the `UserMessageException` behind it | nothing is behind the first. The one with the space is accepted. The last one is `AuthorizationFailed` |
| `TestDataChunkStorageFilesystemMultiFiles` (data), a part more | a directory stands where the file of a chunk belongs (`getChunkPath( )`), and `load( )` asks for that chunk. A chunk which was never saved is a control | "the chunk does not exist" in both |
| `Messaging_AFailedMessageIsNotAcknowledgedTests` (messaging2), its row "a code of the system's" | the log has the failure, whole and at debug level | no line |
| the same case, its row "no code", and a row more | the log has a line at `error` with the failure whole. The new row: the processing ends well, and its continuation throws an exception without a code. The client hears `AuthorizationFailed`, its connection goes on, and the log has the same kind of line | no such line. The client of the new row loses its connection |
| the same case, a second row more | the processing ends by a cancel with nothing behind it. The log has no line on it | a control, which catches a check for a nested cause |
| `NetUtils_ABareCancelTests` (baselib2, `TestNetUtils.h`) | pure. Yes: a cancel; one around another; a `ServerErrorException` with the code of a cancel around these two; and 32 cancels in a chain. No: a `TimeoutException` behind a cancel, and behind two; a truncated stream (`asio.ssl.stream:1`) behind a cancel; `connection_reset` around one; a null; and 33 cancels | new |
| `Messaging_AFailedCheckLetsNobodyInTests` (messaging2), two things more | at the end of each row `storage -> assertions( ).requireNone( )`, which the stub asks of whoever uses it (`TestTaskUtils.h:104`), and which CS-58 left out. And a client who was let in signs in once more and is refused: the server takes no chunk from it any more | controls |
| `IO_MessagingBackendProcessingHelpers` (io2), a part more | a failure with an errno and no error code, wrapped with a default: the error code is that of the errno | it is that of the default |
| `Tasks_TheBrokerTellsItsFailureFromARefusalTests` (tasks5, a new file) | the broker's own task, as in `AuthServiceProbe.cpp` and `BrokerContinuationProbe.cpp` (Appendix B), with a stub for the service, the cache or the dispatcher. *Refused:* in the cache; in making the authorization task; in that task, by a `SecurityException` and by an `HttpException` with 401; in reading the answer. *Cancelled:* the authorization task, once by a cancel alone and once by one with a truncated stream behind it. *The broker's own:* no dispatcher, a dispatcher which throws, and one which returns no task. Each has the errno of `AuthorizationFailed`, and the code of the cancel says `operation_aborted`. Only the last three have a line at `error` | the last three: the first two have no errno and no line, and the third ends the process, so show that red once by hand. The others are controls, which catch a check by state |
| `Tasks_AnOutageOfTheAuthorizationIsLoggedOnceTests` (tasks5) | the same with an authorization task which fails by a refused connection, by a `TimeoutException`, by a cancel with a `TimeoutException` behind it and by an `HttpException` with 503, and with a cache whose `update( )` throws an `UnexpectedException`. Three messages each, and between them one whose answer refuses the sender, and one whose token cannot be read (`InvalidDataFormatException` where the task is made). Then one which is let in, and one more which fails | no line at any level. Afterwards two at `error`: neither refusal in between brings a third |
| `Tasks_ACancelledMessageWaitsForNoCheckTests` (tasks5) | the broker's own task, with a cache which holds the question for the sender until the task was cancelled, and an authorization task which ends only by a cancel. Part A of `LostCancelProbe.cpp` has the set-up, without any timing. The message ends, with the code of a cancel | the check waits for good. Wait with a bound, and cancel once more behind it |
| `AuthorizationCacheImplFullTests` and `AuthorizationCacheRestImplFullTests` (security3), a part more in the `fullTests( )` which both run | behind the task which has failed (`TestAuthorizationCacheImplUtils.h:375`): `tryUpdate( )` answers null as before, and the log has the failure, whole | it has nothing |
| `AuthorizationServiceRest_ResponseParsingGuards` (security3), a part more | one service, configured for binary tokens, which is given these answers by `extractFromResponse( )`: the error page of a proxy, twice; a refusal; the page again; one which lets somebody in; and one whose token is no Base64. Collect the log with the levels. Each but the fifth throws as before | no line at `error`. Afterwards two: for the first page, and for the token. The refusal does not bring a third, and the text of no answer is in the log |

Step 2 has no case of its own, since the behaviour stays. Nor has the Windows half of step 3.

**Existing tests which change:** `IO_BrokerDispatchingBackendTaskSelectionTests` gets the logger for errors. So do
three of `utf_baselib_security3`, by step 6: `AuthorizationCacheRestImplBasicTests`,
`AuthorizationServiceRest_StatusCategoryGateTests` and `AuthorizationServiceRest_ResponseParsingGuards`. These are all
which the sketch of step 6 turned red there.

**Documents:** the audit; ISSUE-3's entries; the release notes: a storage whose disk fails says so, a message without a
required property is told so, an identifier with white space in front is refused, a client keeps its connection
where the broker's dispatching fails, a broker which stops does not wait for a check any more, and the three lines at
level `error`: two of the broker, and one of the authorization service.

**What the implementation adds** (2027-01-02):
- `eh::nestedExceptionFromExceptionPtr( )` (`core/ErrorHandling.h`), the cause behind a failure. Both walks use it:
  `net::isBareCancel( )`, and the one of D8 which looks for a `TimeoutException`.
- `messaging/BrokerBackendProcessing.h` includes what it uses. A unit which began with it did not compile.
- Step 4, "a failure which is marked as expected": a failure which ends the server's connection is treated as before.
  The line is for the one where the client is told a default code.

Four things more were found by its first review:
- *One failure for the messages of several senders.* When the connection of a recipient ends, each message which waits
  for it fails with the same exception (`messaging/TcpBlockTransferClient.h:1877`). Since step 4 the connection of each
  sender writes it to the debug log, on a thread of its own, and to write it out writes into the exception. A broker
  with such a log ended with a broken heap (*tried*). Each message gets a copy now, `OwnFailure::copyOf( )`.
- *An authorization task whose continuation throws.* Each request of `httpclient/SimpleHttp2Task.h` says so how it has
  failed. It went past the function of D8: a 401 had a line at level `error` for each message, as a failure of the
  broker's own, and a service which cannot be reached had none. What the continuation throws is the failure of the task
  now, as a queue has it.
- *A message with a number which no double can hold,* such as `1e999`, can be read and cannot be written again. Whoever
  could send a message, also without a token, put a whole failure at level `error` into the log with it. That is a bad
  message now: `ProtocolValidationFailed`.
- *A cancel with the type `HttpException`,* which a request of the new client has where its connection was cancelled. By
  step 4 the code is asked first, and the function of D8 went by the type alone.

And step 4 has another rule for three statuses: 407, 408 and 429 are no refusal of the sender. A proxy on the way asks
who the broker is, the service has not got the request in time, or it gets too many of them. While they last nobody can
be checked, which is what D8 wants to have in the log. The client hears the same. *What would reverse it:* a service
which answers a bad token with one of the three.

**Windows:** step 3 with a file which is being deleted, and two clients of which one removes a chunk while the other
one loads or removes it (`utf_baselib_io` and the blob transfer modules). And `utf_baselib_tasks5`, for the cancel of a
TLS handshake in step 4. There the code 10058 stands behind it (`issues/astra2-cs6-lost-forced-cancel-design.md:413`).

### CS-54b — error handling in `reactive/`, `tasks/`, `jni/` and the rest

**Items:** a sentence for Astra's 33, and ISSUE-3: what is left of the library behind CS-47 to CS-54a. **Size:** L.
**Gate:** library. **Depends on:** CS-50, which makes the test module; CS-51, whose step 4 has its case here; and
CS-53, since the log lines of step 4 need a formatter which a broken chain does not end, and that case its child
process; and CS-54a, which makes `net::isBareCancel( )`.

**Owns:** the files named in the steps, and `httpclient/OwnFailure.h`, which moves. Tests: `utf_baselib_tasks5`,
`utf_baselib_jni`, `utf_baselib_http4`, and rows in `utf_baselib_tasks` and `utf_baselib_messaging`.

**Read first:** "Error Handling" in the root `AGENTS.md`; the audit; and each place with its callers.

**Today, and the change.** The steps do not depend on each other, but for 2, 4 and 8 on 1, and 5 on 4.

1. **`OwnFailure` moves to `core/OwnFailure.h`,** with `git mv`, and from `bl::httpclient` to `bl`. The name is found
   from `bl::httpclient` all the same. The two calls in the HTTP/2 driver lose `httpclient::`, and the
   `using httpclient::OwnFailure;` in `TestOwnFailure.h:87` goes. The include in five headers changes
   (`HttpClientRequestTask.h`, `ConnectionPool.h`, `httpclient/PreCompiled.h`, `http2/Http2ConnectionTask.h`, the
   test). The note loses its last sentence, on `InputConnector`. The case moves to `utf_baselib_tasks5` with its recipe
   in `notes.txt`, and §1, "Test modules", has the two commands which show that it still does its work. The design
   (`http2-design.md:1585`) and the handoff to Windows (`issues/windows-matrix-handoff.md`, AF2) name the new path, and
   the latter the new module as well. Since CS-54a `messaging/TcpBlockTransferClient.h` uses the class too: one include
   more, and two calls which lose `httpclient::`. Three things are new in the class. The sketch `p37.sketch.diff`
   (Appendix B) has the last one, and the first one in another way:
   - *`copyOf( )` is a `NOEXCEPT` block.* So a copy which fails ends the process (D13), and the comment names the
     decision. Without this, step 2 would make an ordinary end of such a failure (*tried*,
     `logs/plan-review-astra2-2027-01-01/copy.txt`). A copy is made twice, by `e.clone( )` (`:95`) and by
     `copy -> rethrow( )` (`:104`). The handler of the second one takes everything today, and would hand on what a
     failing copy has thrown. From now on it catches `const clone_base_t&`, which is what a good copy is.
   - *A link which cannot be cloned becomes a text, and only that link.* That is no failure: an exception which was not
     thrown by the library's macros has no `clone( )`. The text goes into an `UnexpectedException`, and is what the one
     link says of itself: Boost's `diagnostic_information( )`, and not `eh::diagnostic_information( )`, which would
     take in all that stands behind it. What stands behind it is copied as the nested cause of the new one. Today its
     copy has the whole rest of the chain in the text and no cause, and a server's text in there can never be taken out
     again (*tried*, `logs/reviewer-plan/astra3/probe4.txt`).
   - *`copyForLog( )`* makes the same copy for a line of the library's log. In each link it puts `[REDACTED]` in place
     of the text which a server has sent with its `GOAWAY` (`errinfo_http2_debug_data`), since the design promises that
     the client never logs it (`http2-design.md:1589`, which names the function from now on). Of a link which cannot be
     cloned it takes `what( )` alone: the whole text could have that too.
2. **An upstream failure reaches the target, and nobody shares it** (`reactive/InputConnector.h:135-345`). Whoever
   writes out a failure, or adds to it, writes into the exception. So two threads may not hold the same one.
   - *One which cannot be copied.* `copyForTarget( )` answers null for it. Then the target is not told, and the
     `onCompleted( )` which follows looks like the ordinary end of the input: it finishes as if nothing were missing.
     `onError( )` hands on `OwnFailure::copyOf( eptr )` in every case, which makes a text of what it cannot clone.
     For a link further down the chain that is so too: the exception above it stays what it is, and only the link
     becomes a text. `copyForTarget( )`, its depth limit and the line at info level go. The note at `onError( )` says
     what is left.
   - *A failure of the connector's own callbacks.* `onCompleted( )` (`:308`) and `onNext( )` (`:347`) give the target
     the same exception which they then throw, and the two end on different threads. The target gets
     `OwnFailure::copyOf( eptr )`.
   - *Several observers of one observable.* `notifyOnErrorNothrow( )` (`reactive/ObservableBase.h:882`) hands one
     exception to all of them, and each has a queue of its own. Each gets a copy, made in the loop.
3. **`FanoutTasksObservable`** (`reactive/FanoutTasksObservable.h:232-260`) drops what `flushAllPendingTasks( )` throws
   while it shuts down, and asks again each time. The comment below says that it disconnects in that case. It does: the
   handler logs the failure whole, as a warning (P33), and sets `ready2Disconnect`. The observable has failed already
   then, or is being stopped. The variable `eptr`, which nobody uses, goes.
4. **A failure which would be lost leaves a trace (P37).** Where two things fail and one failure goes on, the other one
   is gone at the places below. No log has it at any level (*tried* for most of them,
   `logs/plan-review-astra2-2027-01-01/lost.txt`). `p37.sketch.diff` beside it has the whole step. Two functions in
   `tasks/TaskBase.h`:

   ```cpp
   /**
    * @brief A failure of which nobody would hear otherwise goes to the log, whole and at debug level (P37 of
    * notes/plans/http2-branch-review-implementation-plan.md). A cancel says nothing, unless something other than a
    * cancel stands behind it, as the reason of a deadline does ( net::isBareCancel( ) )
    */

   inline void logLostFailure(
       SAA_in_opt              const std::exception_ptr&                   eptr,
       SAA_in                  const char*                                 message
       );

   /**
    * @brief The same for the failure of a task which goes away. One with a name has written it itself, see
    * notifyReadyImpl( )
    */

   inline void logFailureOfDroppedTask( SAA_in_opt const om::ObjPtr< Task >& task );
   ```

   A null has no line. Then the first one asks whether the channel is on, since a copy for nothing is a waste. What it
   writes out is `OwnFailure::copyForLog( )` of what it is given. So it writes into nobody else's exception, and the
   text of a server stays out of the log. Of that copy it asks `net::isBareCancel( )` (CS-54a) ahead of the line, where
   `p37.sketch.diff` asks for a nested cause: that would write a line for nearly each connection which is cancelled. A
   failure which cannot be copied or read ends the process here as everywhere (D13).

   | Place | What is lost there | The call |
   |---|---|---|
   | `onReady( )`, `tasks/ExecutionQueueImpl.h:537` | a task has failed and its continuation throws: the second failure takes the place of the first. And the second one of a task with a name never gets into the log, since the task has written its own by then | the first function: with the failure of the task where it has no name, and with that of the continuation where the task has a name or the queue does not keep it |
   | `clearQueue( )`, `:830`, for the ready tasks. Not where `flush( )` discards the pending ones (`:901`): a task which runs again keeps the failure of its last run until it starts, and somebody has dealt with that | a task has failed, and nobody has asked for it when the queue is cleared. `flush( )`, `cancelAll( )`, `forceFlushNoThrow( )` and `dispose( )` end here, and so do `scheduleAndExecuteInParallel( )`, the fan-out, and the queues of the observers | the second function, but not for the task whose failure `flush( )` throws (`:957`) |
   | `executeQueueAndCancelOnFailure( )`, `tasks/TasksUtils.h:224` | once it has cancelled the rest it looks at no task any more | the second |
   | `onOperationTaskReady( )`, `async/AsyncExecutorImpl.h:471` | as in the first row | the second, ahead of the new exception |
   | `continueWithTheNextTask( )`, `messaging/BrokerBackendProcessing.h` | the same for the authorization task, whose continuation the broker's own task asks for since CS-54a | the first, with the failure of the task |
   | `onOperationCompleted( )`, `tasks/MultiOperationTask.h:415` | an operation fails behind the first which did | the first, outside the accounting lock, and not where its handler calls the failure expected |
   | `chk2WaitAllEvents2Flush( )`, `reactive/ObservableBase.h:1040` | an observer fails when the observable has a failure already | the first |
   | `dispatchException( )`, `reactive/ObservableBase.h:1258` | the observable is given a failure when it has one already. Or when it has ended, since nobody looks at it any more where `m_completed` or `m_notifyCompleteOnError` is set | the first. Such a failure is not kept |
   | `continuationTask( )`, `httpserver/HttpServer.h:749` | the processing has failed, and its continuation throws | the first |
   | the same function, `:766` | the response cannot be sent. The task which sends it has no name, and the server looks at no connection which has ended (`tasks/TcpBaseTasks.h:2253`) | the first, but not where the client has gone (`net::isPeerClosedErrorCode( )`) |
   | `continuationTask( )`, `httpclient/SimpleHttp2Task.h:1080` | a try of the request has failed, and the next one cannot start because the time is over | the first |
   | `stop( )` of `SimpleTimerT`, `tasks/TasksUtils.h:165` | the task of the timer has no name, and its queue keeps nothing. Where it has failed, the timer has stood still since, and `stop( )` does nothing, since the queue is empty. The gateway ends its expired requests by such a timer | the second. And where the task has failed, and only there, `stop( )` lets go of it: a timer which was never started can still be started behind a `stop( )`. The line comes at the stop, which can be long behind the failure |
   | `startAcceptor( )`, `tasks/TasksUtils.h:336` | the task which waits for the signals has failed, so the server could not be stopped by one. The comment there says that nobody cares | the second, behind the wait. The comment says so |
   | `messaging/ForwardingBackendProcessingFactory.h:194` | none of several endpoints can be reached, and the exception has one failure. Only there: where one of them can be reached, the others are tried again | the first, for each failure but that one |

   Of a task without a name which fails by itself a queue which keeps none goes on saying nothing. Whoever chose such a
   queue looks at the task: the messaging client, for instance, logs a broker which is out of reach once for each error
   and not at each attempt, on purpose (`messaging/MessagingClientImpl.h:283`). Each queue of this kind in the library
   was gone through, twice by now. Nobody looked at the tasks of the REST server (CS-47, step 4), nor at the
   connections of the HTTP server and at the two rows on `tasks/TasksUtils.h`, which are in the table. And one place
   needs more than a line: `waitOnForwardingBackend( )` (`rest/BaseRestServerProcessingContext.h:613`) waits for the
   signals too, and ends when that task ends. Where it has failed, the server goes down as if somebody had asked for
   it. So it calls `tasks::waitForSuccessOrCancel( eq, shutdownWatcher )` in place of `eq -> wait( … )`, and its caller
   gets the failure.
5. **`ObservableBase`**, `checkSubscribersQueues( )` (`reactive/ObservableBase.h:475`):
   - an observer which has gone (`:515`) is logged with its whole exception, and the line says what it is about;
   - of several observers which fail at the same time only the first one's exception goes on, and the others leave no
     trace (`:528`). Each which is not the one thrown goes to the log by the first function of step 4. That goes for
     the first one too where something else is thrown in its place, or where the observable ignores such failures.
6. **The pinger** (`tasks/utils/Pinger.h:185-395`) reports the exit code alone, and a `ping` which hangs without a word
   on what it had said. The two tasks which wait and read now hand over what they found, and the failure is made behind
   them:

   ```cpp
   bool hasEnded = false;
   int exitCode = -1;              // stays so where the process did not end by itself
   std::string output;

   const auto cbStdIo = [ & ]( /* as it is */ ) -> void
   {
       scheduleAndExecuteInParallel(
           [ & ]( SAA_in const om::ObjPtr< tasks::ExecutionQueue >& eq ) -> void
           {
               eq -> push_back( [ & ]() -> void { hasEnded = timedWait( process, exitCode ); } );
               eq -> push_back( [ & ]() -> void { parseData( out, output /* keeps the first 4 KB */ ); } );
           }
           );
   };

   // the command line, and the process with it, as they are

   BL_CHK_T(
       false,
       hasEnded && 0 == exitCode,
       ExternalCommandException()
           << eh::errinfo_external_command_exit_code( exitCode )
           << eh::errinfo_external_command_output( output ),
       BL_MSG()
           << "The command " << str::joinQuoteFormatted( cmdLine, " ", " " )
           << ( hasEnded ? " has failed" : " did not end in time, and was terminated" )
       );
   ```

   `timedWait( )` asks `os::tryTimedAwaitTermination( process, &exitCode, m_timeoutMs )`, whose answer is whether the
   process has ended. Ahead of that stands a `BL_SCOPE_GUARD( )` which terminates the process, and which is dismissed
   when the process has ended by itself. So it is terminated when the time is over, and also when the wait itself
   fails. Either ends the reading. Nothing is caught any more, so no failure can take the place of another one.
   `parseData( )` reads to the end, also behind the 4 KB and behind the line which it looks for, with
   `while( std::getline( out, line ) )`. A read which fails throws by itself: the stream which the library makes for a
   child's output has `badbit` in its exception mask (`core/detail/OSImplUNIX.h:1368`,
   `core/detail/OSImplWindows.h:1191`).

   *The termination* takes the subprocesses along, `os::terminateProcess( process, true, true )`. A child of the child
   which has the pipe keeps the reading open otherwise (*tried*, `logs/reviewer-plan/astra3/probe3.txt`), and nothing
   else is hit, since each child leads a session of its own (`core/detail/OSImplUNIX.h:1110`). And the guard is a plain
   `BL_SCOPE_GUARD( )`: the end of the reading depends on it, so by the rules its failure may not be a warning.

   *What was not taken:* a bound on the reading for a child which outlives its termination. `os::terminateProcess( )`
   ends the process of the caller when a killed child is still there after two minutes. That is how the library treats
   such a child everywhere, and the pinger needs no rule of its own.
7. **The callback from Java** (`jni/JavaBridge.h:217-335`). Whatever throws in the set-up of the buffers ends the Java
   process today. And Java hears of a failure only if its text is not empty. The handler of today becomes a function,
   and a second `try` stands around the whole block which has the buffers:

   ```cpp
   std::string exceptionText;
   bool hasFailed = false;

   const auto onFailure = [ & ]( SAA_in const std::exception& e ) -> void
   {
       /* the log line of today, with the whole exception. Then, for the first failure only: */
       hasFailed = true;
       exceptionText = e.what();
       /* where that is empty: "The native callback failed with " and the type of the exception */
   };

   try
   {
       /* the buffers, the callback in its own try, and prepareForJavaRead( ), as they are */
   }
   catch( std::exception& e )
   {
       onFailure( e );
   }

   if( hasFailed ) { /* throwNew( ), as it is */ }
   ```

   The type is `errinfo_full_type_name` where the exception has one, and `boost::core::demangle( typeid( e ).name( ) )`
   (`boost/core/demangle.hpp`) where it has none: `typeid` alone says `St13runtime_error` with gcc and clang. msvc says
   `class std::runtime_error`, so the case looks for `runtime_error`.

   The block still ends ahead of `throwNew( )`, which has to be the last JNI call of the function. Java goes on getting
   the message alone, and the log the whole at debug level (P35). The comment says so. The two checks of a direct
   buffer which end the process (`:97`, `:104`) stay: they stand for a JVM which breaks its word.
8. **The certificate's callback** (`tasks/AsioSslStreamWrapper.h:279`) logs an exception whole and keeps its text only.
   It keeps the exception as well, in a member which is cleared where the others are (`:778`). `enhanceException( )`
   (`:724`) is `const` and can be asked for several failures of one connection. So it adds `OwnFailure::copyOf( )` of
   it (step 1) as the nested cause, where there is none.
9. **A request of the facade which has failed can be repeated** (`httpclient/SimpleHttp2Task.h`, `continuationTask( )`).
   *Found by the review of CS-54a.* Its failure is thrown by the continuation today. A queue takes that for the failure
   of the task. But a wrapper asks the task itself, so a `RetryableWrapperTask` never repeats such a request: with
   nobody listening it makes the task of the old client four times, and that of the facade once (*tried*,
   `logs/reviewer/cs54a/facade.diff` and the probe beside it). What `mapResponse( )` throws is put where the failures of
   the request are, as the function does already where the next try cannot start.
10. **A sentence at the two comparisons** of `crypto/TlsPeerVerification.h` (`:134`, `:162`): OpenSSL answers 1 for a
   match, 0 for none, and -2 for a name which is no address or no host name. No certificate can have that, so all but 1
   is "does not match". It answers -1 only where the name in the certificate is asked for, which is not done here.

**Traps**
- *Step 1.* `core/OwnFailure.h` may include only what is in `core/`. It needs `ErrorHandling.h` and `OS.h`.
- *Step 2.* The copies are made under a lock of the process now. An observable which fails does it once for each of its
  observers.
- *Step 2.* A chain of more than 32 links is copied down to there, and what is behind stays shared. That is meant so,
  and the note of `OwnFailure` says it. Nobody writes into those links, since the formatter stops there too (CS-53,
  step 1).
- *Step 3.* A line at level `warning` fails the case which provokes it. It gets `utest::warningToDebugLineLogger`.
- *Step 4.* A continuation can throw again what its task has failed with. Where the two pointers are equal, nothing
  gives way, and there is nothing to log.
- *Step 4.* Most of these places hold the lock of a queue or of a task. A log line is fine there, and so is asking the
  task for its failure and its name under the lock of the queue. A call into the queue is not.
- *Step 4.* A failure which is followed by another try is no such place, since it is handled: `RetryableWrapperTaskT`
  (`tasks/TaskBase.h:2274`), a TLS handshake which is started over (`tasks/TcpBaseTasks.h:1599`), and a request of the
  session which is sent again (`httpclient/ClientSession.h:2557`).
- *Step 4.* A task whose failure somebody has seen through a pointer of their own, and which then goes away with its
  queue, is logged all the same. That is one line too many at debug level, and not one too few.
- *Step 4.* What a failure holds gets into the log now where nobody saw it before. To keep secrets out of it stays the
  business of whoever throws, as the rules have it. The server's text is the one thing which the library itself puts
  into an exception and keeps out of its log.
- *Step 6.* A host which does not answer is an exit code of 1, and has always been a failure of this task.
- *Step 7.* With a Java exception pending, JNI allows almost no call. `JniEnvironment` clears each which it turns into
  a C++ exception. So a failure of the set-up leaves none.
- *Step 7.* Where the callback has failed, `prepareForJavaRead( )` still runs behind it, as now.

**Browser profiles:** nothing is sent differently. Step 8 adds to a failure only.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `OwnFailure_ACopyIsWholeAndApartTests` | moves to `utf_baselib_tasks5` with the class | a control |
| the same case, a part more | an exception which cannot be cloned, as a nested link between two others: its copy is a text with what the original says of itself and nothing of its cause, and the links above and below are there. And `copyForLog( )` of a chain with the server's text in its second link, and once more with the one which cannot be cloned in front of it: everything else is there, the text is not, and the original still has it | new. Today the text of such a link has the whole rest of the chain |
| `Tasks_ReactiveInputConnectorTests` (tasks), the rows (11) and (15) | a boost exception which cannot be cloned, alone and as a nested link | it is not dispatched. Now it is, alone as an `UnexpectedException` whose text has the original. As a nested link it leaves the exception above it as it is, and only the link becomes such a one |
| the same case, its rows (3) and (6) | `onNext( )` and `onCompleted( )` whose callback throws: what the target gets and what comes out say the same, and are two exceptions | they are one |
| `Reactive_EachObserverIsToldByItsOwnExceptionTests` (tasks5) | an observable with two observers which keep what `onError( )` gives them. It fails with an exception of the library's, since others are shared on purpose: nobody writes into them. | both have the same one. |
| `Reactive_AFailureOfTheLastFlushEndsTheObservableTests` (tasks5, a new file) | a fan-out whose `flushAllPendingTasks( )` throws, stopped while it runs. Wait with a bound. With the logger for warnings | it asks again and again, and never ends. End the red run by letting the flush succeed |
| `Reactive_EveryFailedObserverIsLoggedTests` (tasks5) | an observer which throws an `ObjectDisconnectedException` with an error info. And two which fail in the same turn, each with an exception of its own, held until both have failed. Collect the log | of the first the text alone, and of the last one nothing |
| `Tasks_NoFailureIsLostTests` (tasks5) | as `LostFailureProbe.cpp` (Appendix B), whose rows become those of the case. Each has two failures with an error info, and the log has the one which does not go on, whole: two tasks of one `scheduleAndExecuteInParallel( )`; a task and the scheduling behind it, which throws; two tasks of one `executeQueueAndCancelOnFailure( )`, both ready, and one which fails during the cancel; a task and its continuation, with a name, without one, in a queue which keeps nothing, and as the task of an operation which an `AsyncExecutor` runs (`createTask( )`); and a failure which is given to an observable that has one, or has ended. Beside them two operations of one `MultiOperationTask` | the log has nothing of the other one |
| the same case, what may not be there and what must | a bare cancel in place of the lost one, and that of a connection, which has another one behind it; a cancel with a reason behind it; and a request whose cause has a server's text | no line for the first two, as today. The reason of the third is new, and so is the last, whose line has everything but the text |
| the same case, a control | the log at info level: nothing is copied, as an exception which counts its copies shows | catches a copy ahead of the question |
| the same case, a control | a task which has failed runs again and waits in the queue when that is flushed with `discardPending`: no line for its old failure | catches a `clearQueue( )` which looks at every queue |
| `SimpleHttp2_EquivalenceTests` (h2client15), a part more, since that module is over the target | a `RetryableWrapperTask` whose task is one of the facade, with nobody listening: it makes as many as it may, and its failure is that of the last one. The old client's task is a control | it makes one |
| `Tasks_TheBrokerTellsItsFailureFromARefusalTests` (tasks5), a row more | an authorization task which fails, and whose continuation throws another failure: the log has the first one too, whole and at debug level | it has the second one only |
| `HttpServer_TheSecondFailureOfARequestIsLoggedTests` (http4) | the scripted backend of `TestHttpServerAnswers.h` throws in the task and behind it, with the logger for errors, since the second one is answered with a 500. And the set-up of `HttpServer_TheWritesDeadlineSaysSoTests` (CS-50), through the connection's own task: a response which nobody reads | the log has nothing of the first failure, and of the second part nothing but the line of the deadline |
| `ForwardingBackendConnectFailureTests` (messaging), a row more | two endpoints at which nobody listens: the log has a failure for each connection but the one which the exception has | none of them |
| `TaskBase_AnotherFailureOfACancelEndsTheProcessTests` (tasks5) | a task whose `cancelTask( )` throws an `UnexpectedException` is cancelled, in a child process (`ChildProcessTestUtils.h`, CS-53). The child ends, and its last words have the exception whole | a control, which holds step 4 of CS-51 |
| `Tasks_ProcessPingerTellsWhyItFailedTests` (tasks5) | a host which no `ping` takes, `a b`, which ends within a few milliseconds: the failure has the command line, the exit code and the output. Skipped where there is no `ping` | the failure has the exit code alone |
| the same case, a part more, on POSIX only | the module runs itself as a child (`ChildProcessTestUtils.h`), which puts a directory with a `ping` of the case's own at the front of `PATH`. That one writes a line and sleeps. With a limit of half a second the failure says that it did not end in time, and has the command and the line. It comes long before the sleep is over | the failure is that of the wait, without the command and without the line |
| `Jni_JavaBridgeCallback` (jni), a part more | a callback which throws `std::runtime_error( "" )` for one word, through `JavaBridgeCallbackException` of the test's Java classes, which takes that for a failure of the test. So `dispatch( )` throws either way, and the case looks at the text | Java hears of no failure, and complains of what it found in the buffer |
| `Jni_ABufferWhichCannotBeReadIsToldTests` (jni) | in C++ alone: `JavaBridge::javaCallback( )` with a read-only buffer, as `TestJni.h:1005` makes one, and with an object of `JavaBridgeCallbackException` (`getInstance( )`), whose `JniException` is what the function looks for. Behind the call a Java exception is pending, and its message says that such a buffer is not supported | the process ends. Show that red once by hand |

Step 10 has no case, since it changes nothing. Step 8 was to have none either, and got a part (below). Of step 4 these
places have none, and their change is read: an observer which fails when the observable has a failure already; the
timer and the two tasks which wait for the signals, since nothing in a test makes one fail; and the facade. What the
facade hands over is a row of `Tasks_NoFailureIsLostTests`, the request whose cause has a server's text. Nor has a
`ping` whose wait fails.

**Existing tests which change:** the four rows of `Tasks_ReactiveInputConnectorTests` which the table names, and
`TestOwnFailure.h`, which moves. The sketch of the steps 1, 2 and 4 was run with 24 test modules, of the tasks, the two
servers, messaging and the client, and no case turned red (`existing-tests.txt` beside it).

**Documents:** the audit; ISSUE-3's entries, where the one on `javaCallback( )` says with P35 why Java goes on getting
the message alone; the design, at the two places which step 1 names; the release notes: an `InputConnector` hands on
every failure, a Java callback which fails with an empty text or in its set-up throws, `waitOnForwardingBackend( )`
throws where its wait for the signals fails, and the debug log has each of several failures, and that of a task which
its queue throws away.

**What the implementation adds** (2027-01-02):
- *A module of its own,* `utf_baselib_tasks6` (30 MB), for every case which the table has in `tasks5`, and for
  `TestOwnFailure.h`. Together they would have put `utf_baselib_tasks5` at the target, and §1 has this number for that.
- `Reactive_EveryFailedObserverIsLoggedTests` has a part for an observable which ignores such failures, and
  `HttpServer_TheSecondFailureOfARequestIsLoggedTests` one for a client which has gone: no line.
- *The server asks `net::isPeerClosedOnWriteErrorCode( )`,* and not the predicate which the table in step 4 names. The
  write to a client which has gone ends by a broken pipe as well: where the client had ended its own side before, and
  over TLS (*tried*, `logs/reviewer/cs54b/out/tls.txt`).
- *Step 8 has a part* in `AsioSslStreamWrapper_EnhanceExceptionNoVerifyFailureTests` (`utf_baselib_http2`): a store
  context which OpenSSL has just made has no certificate, and the callback throws over it.
- *The case on `ping` has no skip.* `ping` is among the prerequisites
  (`scripts/devenv7/linux/check-prerequisites.sh`).
- *A process which has ended is no failure of `os::terminateProcess( )` on Windows,* as on POSIX. The guard of step 6
  would end the program where a `ping` ends just as its time is over (`core/detail/OSImplWindows.h:1261`, AV6).

**Windows:** step 6, and `utf_baselib_jni`. As far as we know the runtime of msvc copies an exception where it is
caught into a pointer and once more where it is rethrown, so it is there that D13 can be met, when the memory runs out.
*Not tried.*

### CS-55 — the tests

**Items:** 8, 12, D7, and the part of ISSUE-3 on `src/utests`. **Size:** M. **Gate:** the modules which include a
changed file. Several are shared headers of the clients, so these are about half of all modules. Ask `reach.py`.
**Depends on:** CS-46 to CS-54b, which change some of the same files.

**Owns:** the files named in the steps, a new shared header, `src/utests/include/utests/baselib/FailureTestUtils.h`,
and one rule in `src/utests/AGENTS.md`.

**Read first:** `src/utests/AGENTS.md`; the audit, its part on the tests;
`src/utests/include/utests/baselib/UtfConcurrent.h:28-95`.

Paths are relative to `src/utests/`, and those without a directory are in `include/utests/baselib/`.

**The change**

1. **A transport code which is compared by hand (8).** `shutdownSend( )` of `Http2DirectedPeer.h:930` asks
   `TcpSocketCommonBase::isExpectedSocketException( true /* isCancelExpected */, &ec )`, and throws on any other code.
2. **A peer keeps its failure whole.** Seven keep only `e.what( )`, and a case which fails by that shows one line. They
   keep `bl::eh::diagnostic_information( e )`, as `RawFrameScriptPeer.h:569` does: `Http1DriverTestUtils.h:773`,
   `Http1DriverTlsTestUtils.h:473`, `Http2TestServer.h:1329`, `TlsEndingPeer.h:523`, `TlsWirePeer.h:657`,
   `utf_baselib_h2client6/TestHttp2DriverWritePeerClose.h:544` and
   `utf_baselib_httpclient6/TestClientSessionIdle.h:216`. Search for cases which compare a peer's `failure( )` with a
   text: all but the empty one have to look for a part of it.
3. **A helper which answers "no" says what the failure was.** Twelve helpers look for one type, one code or one text in
   a failure, and answer "no" to everything else. A case then fails without saying what came.
   - `FailureTestUtils.h` has two functions. `logFailure( failure )` writes one to the test's log, whole, with
     `UTF_MESSAGE`. It also takes a null, and something which is no `std::exception`, and says which of the two it was
     given: the library's formatter can do neither.
     `template< typename EXCEPTION > bool isFailureOf( SAA_in const std::exception_ptr& failure )` is true for the
     type, and calls the first one for any other failure.
   - Four become a call of the second: `utf_baselib_h2client4/TestConnectionPool.h:1233`,
     `utf_baselib_httpclient/TestHttpClientRequestTaskOutstandingCap.h:82`,
     `utf_baselib_httpclient4/TestClientSession.h:202` and
     `utf_baselib_httpclient9/TestClientSessionOutstandingCap.h:71`.
   - Eight read something out of the failure. They keep their handlers, and call the first function with the whole
     failure right ahead of each "no" which they answer, whatever the reason for it. One of the right type with the
     wrong code is as silent today as one of another type. They are
     `utf_baselib_h2client/TestClientConnectionTaskBase.h:809`, `utf_baselib_h2client10/TestHttpClientLostCancel.h:291`
     (whose last handler stays `catch( ... )`, since the one above it has `std::exception`),
     `utf_baselib_h2client14/TestSimpleHttp2SslTask.h:447`, `utf_baselib_h2client4/TestConnectionPool.h:1213`,
     `utf_baselib_httpclient6/TestClientSessionCancel.h:313` and
     `utf_baselib_httpclient9/TestClientSessionEstablishmentFailure.h:156`, `:192`, `:226`. Where a case wants the
     "no", as the one behind `TestHttpClientLostCancel.h:409` does, this adds a message and nothing else.
   - Two of the three in `TestClientSessionEstablishmentFailure.h` go from link to link by the third one,
     `nestedCauseOf( )` (`:141`). It would write a line of its own at the end of each chain, for the last link alone. So
     the step becomes a function which says nothing, `nextCauseOf( )`, which all three call, and each of the three
     writes the whole failure once.
   - One of the eight answers with a code, `errorCodeOf( )` (`TestConnectionPool.h:1198`), and only who asked knows
     whether it is the wrong one. So its three callers call `logFailure( )` where the code is not the one which they
     expect: `utf_baselib_h2client4/TestConnectionPool.h:1989`, `TestConnectionPoolWaiters.h:904` and `:1052` there.
   - A thirteenth gets a code and no exception: `pump( )` of the small peer
     (`utf_baselib_h2core/TestHttp2TestPeer.h:214`) answers "no" when its bound expires, when the other side has
     closed, and when the read fails for any other reason. The last one goes to the log with its code. Ask
     `net::isPeerClosedErrorCode( )` for the second.
4. **"It threw, whatever it was."** Eleven places set a flag for any exception, or leave it out. The case then cannot
   say what came.

   | Place | What it gets |
   |---|---|
   | `utf_baselib/TestBaselibDefault.h:5921` | the type which is expected, `eh::system_error` |
   | `utf_baselib/TestBaselibDefault.h:5935` | nothing may be thrown there. A scope guard gives the directory its permissions back, the handler goes, and the exception fails the case by itself |
   | `utf_baselib/TestBaselibDefault5.h:533`, `:702` | the entry of a thread, so the handler stays broad. It keeps the whole text of the exception, and the check behind the thread's end shows it |
   | `utf_baselib/TestBaselibDefault5.h:2337` | the code which is expected: `bl::eh::system_error`, and a `throw;` where `bl::eh::errc::broken_pipe != e.code( )`. What comes is the library's own `SystemException`. Its sink for a pipe throws it (`core/detail/OSImplPlatformCommon.h:285`), and the stream hands it on as it is, since `badbit` is in its mask (`core/detail/OSImplUNIX.h:1385`). The comment of the case, which speaks of an ordinary stream failure, says so |
   | `utf_baselib/TestBaselibDefault9.h:268` | the case asks for a `BaseException` already: catch that |
   | `utf_baselib/TestObjModel.h:811` | `UnexpectedException`, which `om::unregisterClass( )` throws for a class which is not registered |
   | `utf_baselib_h2client7/TestHttp2DriverAccounting.h:374` | `UnexpectedException`, which the case's own hook throws (`:110`) |
   | `utf_baselib_rest/TestRestDefault.h:1905`, `:2137` | `JsonException` and `UserMessageException` |
   | `utf_baselib_tasks/TestTasks.h:3143` | nothing may be thrown there. The handler goes, as does the flag |

5. **Loops which poll (12, D7).** Where the case or its harness owns the state, a rendezvous takes the place of the
   loop. In five it is a `utest::TestSignal`. It has no way back to "not signalled", so each start gets a new one:
   - `utf_baselib_httpclient16/TestHttp1DriverRequestEndings.h:372`: the peer's script signals when it has recorded the
     request;
   - `utf_baselib_tasks2/TestAutoPushConnection.h:179` and `TestConversationTask.h:359`: the callback which says that
     the task is ready signals;
   - `utf_baselib_tasks2/TestControlToken.h:132`: the other thread signals behind `unregisterCancelableTask( )`;
   - `utf_baselib_rest2/TestRestBridgeRequests.h:380`: the stub signals with the second message which it is given.

   Six waits more go through loops which stay for others (step 7), and ask for something of the case's own:
   - `utf_baselib_h2client19/TestHttp2SilentConnection.h:864`, `:1207` and `:1400` ask the sink for its body or its
     status. `RecordingSinkT` (`Http2DriverTestUtils.h:116`) gets two bounded waits, `waitForBody( text )` and
     `waitForStatus( status )`, which fail as its `waitForClosed( )` does. `onData( )` and `onHeaders( )` notify behind
     the last thing which they change, under the lock. `onHeaders( )` records first and sets the status then
     (`:273-284`), so a notice with the record would come too early;
   - `TestHttp2SilentConnection.h:919` and `:1118` ask the probe of the driver how many late expiries it has counted
     (`countLateExpiry( )`, `:158`). It gets a bounded wait for a count, and notifies where it counts;
   - `utf_baselib_rest2/TestRestBridgeTable.h:294` asks for the case's own flag `isSettled`, which becomes a signal.

   And one loop runs turns of a task until the timer is next, without a bound: `goToTheTimer( )`
   (`utf_baselib_tasks2/TestConversationTask.h:407`). It gets the one of `process( )` below it, 20 turns, and the case
   fails behind that.
6. **The pause of 50 ms** in `H2Driver_AnAnswerEndsTheCheckTests`
   (`utf_baselib_h2client19/TestHttp2SilentConnection.h:672`) shows nothing on a slow machine. The probe of that module
   gets a function which posts to the strand and returns how many requests wait in the driver then (`m_waiting`). The
   mailbox was posted for before, so the request has been looked at by that time. The case asks for 1, and for no
   stream at the peer.
7. **The other loops stay (P32), and the rule says when one may (D7).** In `src/utests/AGENTS.md`, behind "Wait for the
   thing the assertion is about", in these words. The maintainer has approved them, and "a span which it measures"
   with the word to start. That part is there for `TestHttpClientRequestTaskLife.h:308` below:

   > Where the state is the library's own, and the library has no event for it which a case can wait for with a bound,
   > a case may wait for it in a loop, if the loop asks for exactly what the case then asserts, has a bound, and the
   > case fails when the bound is reached. A state which the case or its harness owns is still met by a rendezvous. A
   > case lets time pass only where time is what it tests: a deadline which has to go by, a span which it measures, or
   > one in which something must not happen. It says which.

   *The loops.* Each which stays asks the library for such a state: free slots, the numbers of the pool, an entry in
   the gateway's table, or the end of a task, for which `ExecutionQueue::wait( )` has no bound. Each gets one line
   which says so, where it has none: `Http2BlockedWriteTestUtils.h:141`, `Http2DirectedPeer.h:1156`,
   `utf_baselib_h2client16/TestRequestTimeoutBehindAStalledWrite.h:133`,
   `utf_baselib_h2client19/TestHttp2SilentConnection.h:362`, `utf_baselib_h2client4/TestConnectionPoolWaiters.h:533`,
   `utf_baselib_httpclient15/TestHttpClientRequestTaskLife.h:206`,
   `utf_baselib_http4/TestHttpServerReceiveTimer.h:222`, `RestBridgeTestUtils.h:80` (shared since CS-47),
   `utf_baselib_rest2/TestRestBridgeRequests.h:219` and `:383`, `utf_baselib_tasks2/TestBrokerDispatchingTask.h:125`.
   - `TestBrokerDispatchingTask.h:125`: its line says that to ask for the state from another thread is what the case is
     about.
   - `TestRestBridgeRequests.h:383` is the pause of a loop whose rounds grow. It waits for two requests to have begun
     to wait, which shows only in how they end. It has its bound, and its comment says all this.
   - Two of the waits ask for the stub's state as well: `TestRestBridgeRequests.h:219`, and
     `TestRestBridgeTable.h:306`, which goes through the shared loop. Both wait for that or for the end of a task,
     whichever comes first, and there is no event for the two together. So they stay. The first has no bound today, and
     gets the one of `waitUntil( )`.

   *The pauses.* Six pauses of the branch stay, by the last sentence of the rule. Each gets a line which says what the
   time is for, where it has none:

   | Pause | What the time is for |
   |---|---|
   | `utf_baselib_h2client19/TestHttp2SilentConnection.h:693` | something must not happen: the deadline of the check does not end the connection. Its comment says so |
   | `utf_baselib_httpclient14/TestClientSessionRequestLife.h:237` | the same: the budget does not begin before the run |
   | `utf_baselib_httpclient14/TestClientSessionRequestLife.h:281` | a deadline goes by while the hop is queued |
   | `utf_baselib_h2client4/TestConnectionPoolWaiters.h:1321` | a deadline goes by inside the factory, the one of the establishment |
   | `utf_baselib_httpclient15/TestHttpClientRequestTaskLife.h:538` | a deadline goes by while the answer stands in the mailbox |
   | `utf_baselib_httpclient15/TestHttpClientRequestTaskLife.h:308` | by its rows: a deadline goes by, or the case measures what the span has left of one |

   With these all 23 places are named at which the branch has added a pause. The 163 older ones in `src/utests` are not
   gone through here.
8. **A cancel which holds a bound.** Thirteen cancels of a socket or an acceptor in the tests are no teardown: only
   they end a wait. Each throws its code away, so where the system refuses it the case waits for good. Each looks at
   the code from now on, and closes what it could not cancel, which ends what runs on it.
   - Twelve are in peers which run on one thread: the handler of a timer, in the same `io_service` as what it ends.
     They call a third function of `FailureTestUtils.h`, `cancelOrClose( cancelable )`, which writes the code to the
     log at debug level ahead of the close. What the close answers does not matter, since the handle is gone whatever
     it says. They are `utf_baselib_h2core/TestHttp2TestPeer.h:231`, the bound of `pump( )`;
     `utf_baselib_http/TestHttpServer.h:1913` and `TestTlsHandshakeVerification.h:663` and `:716` there;
     `armDeadline( )` in `utf_baselib_h2client/TestClientConnectionTaskBase.h:132`, `TestTcpStrandedStreams.h:149`
     there, `utf_baselib_h2client13/TestConnectionOpening.h:837`, `utf_baselib_http2/TestTcpPreHandshakeStageTls.h:217`
     and `utf_baselib_tasks2/TestTcpPreHandshakeStage.h:184`; and the three in
     `utf_baselib_http2/TestPeerCloseErrorCodes.h:275-277`, each by itself.
   - The thirteenth is `cancelOperationsOnStrand( )` (`utf_baselib_h2client/TestTcpStrandedStreams.h:786`), which is
     part of a task on many threads. `cancelTask( )` reads the socket there from whichever thread asks, under the lock
     of the task, and a close on the strand without that lock is what P27 keeps out of the drivers. So the whole
     function takes the lock. The strand keeps it apart from the handlers of the probe, which take no lock on purpose
     (`:58`, `:388`) and stay as they are, and the lock keeps it apart from `cancelTask( )`. It asks `tryCancel( )`
     (CS-51), and closes the socket where the answer is false. The line of `tryCancel( )` is at level `error` and fails
     the case. That is meant so: it is the library's own cancel which was refused there.

**Traps**
- These files are in shared headers, so a change reaches many modules. `UTF_MESSAGE` from another thread than the
  test's is not allowed: use it only where the helper runs on the test's thread, and `BL_LOG( Logging::debug( ), … )`
  elsewhere.
- Tier 1 of `check_split.sh` reports every changed helper. The new capture of `inventory.json` goes into the same
  change-set.
- Step 4 can turn a case red: then the code under test throws something else than was thought. Find out which of the
  two is right.

**Tests:** the cases themselves. For each step show once that the helper does what it is for: break the peer of one
module by hand, and keep the output. Run each touched module 50 times.

**Documents:** `src/utests/AGENTS.md` (step 7), the audit, ISSUE-3's last paragraph on the tests, point 12 of the
record.

**What the implementation adds** (2027-01-02): `chkCodeOf( )` in `TestConnectionPool.h`, which the three callers of
`errorCodeOf( )` share, and one wait of `RecordingSinkT` from which its three bounded ones are made. And the other half
of step 2: 44 checks asked only whether the failure of a peer is empty, so a case which failed there did not show it at
all. They compare it with an empty text, and the log then has the whole failure. `logFailure( )` is simpler than step 3
has it, since the formatter deals with something which is no `std::exception` itself since CS-53. The cases which CS-54b
has added to `utf_baselib_tasks6` are gone through as well: two pauses and a loop on the case's own flag became a
rendezvous, one pause became a loop which asks the queue, and a loop which stays says why. Two functions of step 3 are
the library's own: `nextCauseOf( )` is `eh::nestedExceptionFromExceptionPtr( )`, which came with CS-54a, and
`errorCodeOf( )` is `eh::errorCodeFromExceptionPtr( )`. And five helpers more are of the kind of step 3, and say now
what the failure was: `deadlineTextOf( )` (`DeadlineTestUtils.h`, since CS-50), `exceptionCodeOf( )` in
`utf_baselib_h2client/TestTcpStrandedStreams.h` and in `utf_baselib_tasks2/TestTcpPreHandshakeStage.h`, and one each
in `utf_baselib_h2client14/TestSimpleHttp2SslTask.h` and `utf_baselib_h2client15/TestSimpleHttp2RefusedHost.h`. The
two places of step 4 in `TestRestDefault.h` get no type: nothing is thrown there, since the body of the one envelope
loads as the other one, without a `result`. So the handlers go, as do the flags.

**Windows:** steps 1 and 8 are for Windows, the only platform on which a cancel can be refused. Run for step 1
`utf_baselib_h2client6`, `utf_baselib_h2client16`, `utf_baselib_h2client17` and `utf_baselib_h2client19` there, and for
step 8 `utf_baselib_h2core`, `utf_baselib_http`, `utf_baselib_http2`, `utf_baselib_h2client`, `utf_baselib_h2client13`
and `utf_baselib_tasks2`.

### CS-56 — `bl-tool` and its standard output

**Items:** the last entry of the record's §3 (Astra's 54), and a second command with the same defect. **Size:** S.
**Gate:** `utf_baselib_apps`, and the program itself. **Depends on:** nothing.

**Owns:** `HttpRequest.h` and `GenerateBase64Resource.h` in `src/local/apps/bl-tool/commands/`. Tests: rows in
`utf_baselib_apps`.

**Read first:** `HttpRequest.h:194-270`; `GenerateBase64Resource.h:250-275`; the newer command in
`HttpClient.h:405-440`, `:935-955`; `src/utests/utf_baselib_apps/TestBlTool.h:571-825`; the class `CoutFailure` in
`src/utests/utf_baselib_apps4/TestHttpClientCommandTcp.h:144`.

**Today.** `http request` and `generate base64resource` write their result to `std::cout` when no file is named, and
nobody looks whether that took it (`HttpRequest.h:261`, `GenerateBase64Resource.h:266`). So one which goes to a full
disk gives an exit code of 0. For a file the wrapper of the stream throws. No other command of the programs writes a
result there. The rest are help texts.

**The change**

1. Behind what it writes to `std::cout`, each of the two flushes and checks `std::cout.fail( )` with `BL_CHK_USER( )`,
   as the newer command does: "The response could not be written to standard output", and "The resource could not be
   written to standard output". In `HttpRequest.h` the writing and the check go into a static function, which a case
   can call without a server.
2. That `saveResponse( )` ends its output with a line break stays (P34). Its comment says so, and why: the newer
   command is the one which writes a body exactly as it came.

**Traps**
- The log of a test module goes to `std::cout` as well. The case breaks it for as short as it can, and a scope guard
  clears it again.

**Browser profiles:** not concerned.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `BlTool_HttpRequestSaveResponseTests` (apps), a part more | the new function with `std::cout` in the state which `CoutFailure` gives it (`std::ios::badbit`), and with a stream buffer which takes everything and whose `sync( )` fails, as a full disk does behind a buffer. As a control with a `std::cout` which works, with an empty response too | new. Only the second of the two needs the flush |
| `BlTool_GenerateBase64ResourceTests` (apps), a part more | the command without `--outputfile`, with `std::cout` in the same two states | it returns 0 |

Once by hand as well, on Linux: `bl-tool generate base64resource … > /dev/full` has an exit code other than 0.

**Existing tests which change:** none. The row which expects the added line break (`TestBlTool.h:811`) stays.

**Documents:** the release notes, one line: the exit code of the two commands.

**What the implementation adds** (2027-01-02): five commands more write their result to standard output, by the log,
which goes there: `generate uuids`, `crypto rsakeygenerate` and `crypto rsakeyexport` without a path, `path spaceused`
and `processfiles printfilesbysize`. They returned 0 as well, also with half of a new private key in the file. So the
check is one function, `chkStandardOutput( )` in `commands/StandardOutput.h`, and all seven call it, as does
`httpclient request`. That had a check of its own for the body, and none for the report of `--report`. So the gate has
`utf_baselib_apps3` and `utf_baselib_apps4` as well. And nobody could read why such a command had failed, since its
error went to standard output too. Where that is gone, an error and a warning go to standard error now. No other line
does, since a result can be a key (`logLine( )` there, which `BaselibToolApp.h` installs).

**Windows:** nothing beyond the matrix. Tier 3 reports other counts for the two cases.

### CS-60 — room in `utf_baselib_io`

**Items:** none of the lists. It was found while CS-57 was prepared. **Size:** S. **Gate:** `utf_baselib_io` and
`utf_baselib_io2`, both whole. **Depends on:** nothing. The maintainer said yes to it on 2027-01-02, as a commit of its
own.

**Owns:** `src/utests/utf_baselib_io/` and `src/utests/utf_baselib_io2/`, and a new header for both,
`utests/baselib/DispatchingBackendTestUtils.h`.

**Read first:** `src/utests/AGENTS.md`; `issues/windows-matrix-2026-09-21-module-sizes-record.md`.

**Today.** On `win-x86-*-debug` the build fails on an object over 75 MB. `utf_baselib_io` had 74.34 MB there when it was
measured last, on 2026-09-21, and 57,686,584 bytes at clang debug (a64). It has 58,776,880 here now, of which this plan
has brought 707,040. In the same proportion that is 75.7 MB there, so the module would probably not build.

**The change**

1. `IO_SimpleConnectAndTransmitDataMessageDispatcherOutgoingTests` and
   `IO_SslSimpleConnectAndTransmitDataMessageDispatcherOutgoingTests` move to `utf_baselib_io2`, with the function which
   does their work and with what only that needs: a new header there, `TestOutgoingConnection.h`.
2. What other cases of `utf_baselib_io` need as well goes to the header for both: `chkTaskCompletedOkOrRunning( )` and
   the backend `LocalBackendProcessing`.
3. Their two lines in `notes.txt` go along.

Nothing else changes: no check, no name, and no line of what moves but for the `bl::` which the shared header needs.

| At clang debug (a64), in MB | Before | After | After, on `win-x86-ccl16-debug`, in proportion |
|---|---|---|---|
| `utf_baselib_io` | 56.05 | 53.68 | 72.5 |
| `utf_baselib_io2` | 45.46 | 52.20 | 66.8 |

**What was not taken**
- *A third module.* It would begin with about 52 MB before its first case, by the record of the sizes.
- *To move less.* Without the case over TLS alone it would be 73.8 MB there, and without
  `IO_BlockTransferRemoveIgnoreIfNotFoundTests` alone 74.9. The case over TLS alone would add only 1.7 MB to
  `utf_baselib_io2`, which has most of what it needs. The one over TCP adds the other 5.
- *To build what both modules share once,* in a source file of its own, as the record of the sizes recommends. It is the
  only way to make them smaller together, and it is more work. `utf_baselib_io2` has 8 MB left until it is needed.

**Tests:** none is new. `utf_runlog.py` compares both modules before and behind the move: the same cases, each with the
same number of checks. And a script compares the lines of the old file with those of the new ones: none is lost.

**Windows:** the sizes of both modules on both x86 debug flavors. Both cases run there as before.

### CS-61 — a failure of HTTP/2 keeps its type on its way to a client

**Items:** ISSUE-4, one more place, found by the review of CS-57. **Size:** S. **Gate:** library. **Depends on:** CS-59,
whose rule it follows (P41).

**Owns:** `createExceptionFromObject( )` in `data/eh/ServerErrorHelpers.h`. Tests: rows in `utf_baselib_data`.

**Read first:** `issues/http2-exceptions-server-error-mapping-deferral.md`.

**Today.** A server of this library tells its client of a failure by a document, which has the name of the exception's
type. The client makes the exception again from that, by a list of names. `Http2ProtocolException` and
`Http2StreamException` are not in the list, so both come back as an `UnexpectedException`. That was left so on purpose
on 2026-09-18, since no server could send them. By now one can: it is enough that its own work uses the new HTTP client
and passes on what that has failed with. Design §5.7 names an `Http2ProtocolException` for a request which waited for a
connection. All other types of that client's failures come back as they were (*tried*,
`logs/reviewer/cs57/out/probe_types.txt`).

**The change.** Two branches more, beside the one of `HttpServerException`.

**Traps:** none. An older client goes on making an `UnexpectedException` of both.

**Browser profiles:** not concerned.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `ErrorToJsonExceptionTypeMappingTests` (data), two rows | both types, out and back | each comes back as an `UnexpectedException` |

**Documents:** the release notes, a row. The audit, its §5. The deferral is closed.

**Windows:** the size of `utf_baselib_messaging3`, which has grown by 0.5 MB. Tier 3 reports another count for the case.

### CS-57 — the closing sweep

**Items:** the statuses of everything above. **Size:** S. **Gate:** none. **Depends on:** every other change-set.

No code changes. What the sweep finds in the code goes back to the change-set it belongs to, or is a new one.

1. **The record.** Each of its points and each place of its §3 has its dated line, or gets it. What its text has to
   take back or to add:
   - §3 says that ISSUE-3's list "is not committed yet". It is, since `7443a33`.
   - The last entry of §3, on `bl-tool http request`: the output is checked, and the line break stays, with the reason
     of P34.
   - §7, its row 5.3: the record of 2026-12-27 (`issues/http2-full-review-2026-12-27-record.md`) names the commit of
     CS-44, `c809f23`.

   Its status line says that it is closed.
2. **The audit** is complete. Run the four scripts of Appendix C again and compare the numbers. Every broad handler,
   and every call and macro which stands for one, has its row. The ones which this plan brought in get a judgement. The
   same goes for the queues which keep no task: each has somebody who looks at a failure.
3. **The issue list.** ISSUE-2, ISSUE-3 and ISSUE-4 get a dated line which says what was done and in which commits.
   Whether their "Done when" is fulfilled is looked up there, and not assumed: for ISSUE-3 each defect of the audit has
   been corrected then, or the maintainer has said that it stays. What is still open is named. To close them is the
   maintainer's. The searches which ISSUE-3 asks for besides `catch` are in the audit too, with how each was made and
   what it gave.
4. **The owed list,** `issues/astra-remediation-owed-work.md`, read against what landed.
5. **The Windows list** has a part for each change-set, and §7 is brought in line with it.
6. **The design:** its §5.6, §5.7 and §6.6 are read beside the code.
7. **The release notes** are read once as a whole, as somebody would who does not know this plan. That is a reading
   and no work for another agent.
8. **This plan:** its status, the column in §3, and a paragraph "What the implementation adds" in each work order which
   has something.
9. A search of `notes/plans/` for the identifiers of the record, D1 to D13, ISSUE-2 to ISSUE-4, CS-46 to CS-56, and
   CS-58 to CS-61. Every statement about the present says what landed, or is dated history. And a search of `src` for D1
   to D13: each has its comment in the code, but for D6, which only takes functions away, and D7, which is a rule.

**Tests:** none. Read each changed paragraph beside the code which it describes.

**What the implementation adds** (2027-01-02):
- CS-61, which its review found.
- The audit has a section 6, with the numbers of today and a judgement of each handler which is new since `7443a33`.
- A sentence in `src/utests/AGENTS.md`, by the maintainer's yes of the same day: a helper which looks for something in a
  failure and does not find it writes the whole failure to the log of the test.
- *Left as it is:* a request which waits for a connection can be told that it "became unusable", and not why. The pool
  looks before the connection's task has ended, so it does not know the failure yet. The debug log has it. To tell it,
  the pool would need a way to ask a connection which has not ended. Design §5.7 says so now.
- Three cases of `utf_baselib2` were missing in the Windows list (AT4, AU3).
- The release notes have the 500 which an HTTP server answers where its backend's request ran out of time (section 26).
- A comment of `executeCommand( )` (`messaging/ProxyDataChunkStorageImpl.h:539`) said that a failure to fill the cache
  is ignored. It is logged, and ends the server, as the comment at its handler says and as it has always been.

## 7. What this plan owes Windows

Nothing of the branch has run on Windows yet, and the matrix of the last plan is open
(`issues/windows-matrix-handoff.md`). What this plan adds goes into the same file, a part for each change-set. Both can
be run together.

| Change-set | What has to be looked at there |
|---|---|
| CS-58 | that a failure with an error of the operating system reaches the client as one: `utf_baselib_messaging2`. Few of these errors have a generic code there. And that "no such file" in the system's own code is ignored where a client asks for that: `utf_baselib_io` |
| CS-49 | the cases on the global locale: four in `utf_baselib2`, and a row in `utf_baselib_h2core` |
| CS-50 | that a deadline's reason stands behind the failure, whatever code the forced shutdown gives: `utf_baselib_http4`, `utf_baselib_http2`, `utf_baselib_h2client19` |
| CS-51 | the one thing which Linux cannot show: a cancel which fails. Look for its line, at level `error`, in the logs of every module which has sockets. Where it is a server's acceptor, the server has to end all the same. Such a line in the log of a driver whose connection hangs reverses P27, and such lines at all decide whether D5 stays |
| CS-53 | `OSImplWindows.h` compiles; `utf_baselib_setprio`; the case of `utf_baselib_utils` which runs itself as a child, where the child ends by itself and opens no dialog; and `FsUtils_TestSafeRemove` (`utf_baselib`), whose new row is red there without step 12, and `FsUtils_TestSafeRemoveAll` beside it, whose junctions are removed another way now |
| CS-54a | a chunk file which is just being deleted while another client loads or removes it: the server goes on (`utf_baselib_io` and the blob transfer modules). And `utf_baselib_tasks5`, for the cancel of a TLS handshake. And the copies which the messages get of the failure of a connection, each of which rethrows the original there |
| CS-54b | the pinger (`utf_baselib_tasks6`), `utf_baselib_jni`, and `os::terminateProcess( )` for a process which has ended by itself, also from inside a job |
| CS-55 | the thirteen cancels of its step 8 (`utf_baselib_h2core`, `utf_baselib_http`, `utf_baselib_http2`, `utf_baselib_h2client`, `utf_baselib_h2client13`, `utf_baselib_tasks2`). And the peer's `shutdownSend( )`, which is there for Windows: `utf_baselib_h2client6`, `utf_baselib_h2client16`, `utf_baselib_h2client17`, `utf_baselib_h2client19` |
| CS-47, CS-50, CS-54b | the object sizes of the new modules `utf_baselib_rest3`, `utf_baselib_tasks5` and `utf_baselib_tasks6` (`make utests-sizes`), where the ceiling is enforced |
| CS-58, CS-51, CS-61 | the sizes of `utf_baselib_messaging2`, `utf_baselib_http4` and `utf_baselib_messaging3`, which have grown |
| CS-60 | the sizes of `utf_baselib_io` and `utf_baselib_io2`. Without this change-set the first one would probably not build on `win-x86-ccl16-debug` |

Tier 3 reports the new cases of the modules which the committed passes cover as added, until those are captured again.
List them in the handoff, as the last plan did (AL1 there).

## Appendix A. What becomes of each item

*The points of the record*

| # | Rating | In | What is done |
|---|---|---|---|
| 1 | Low | CS-50 | one function for the result of a timer, with D3 in its comment; two handlers get the check |
| 2 | Low | CS-48 | a request's URL needs a scheme and a host over both protocols; both late handlers go |
| 3 | Low | CS-51 | a cancel which fails is logged at `error`, and not dropped. The socket is not closed (P27) |
| 4 | Low | CS-50 | both deadlines give their reason |
| 5 | Low | CS-49 | the three functions of D2 |
| 6 | Nit | CS-50 | a flag |
| 7 | Low | CS-47 | D1. And D4, which goes with it: a full queue of the broker is no 500 |
| 8 | Nit | CS-55 | the first half. The second needs no change, as the record says |
| 9 | Low | CS-51 | the flag is atomic |
| 10 | Low | CS-51 | the server asks the token |
| 11 | Low | CS-52 | refused by the rules, with Astra's 44 |
| 12 | Low | CS-55 | eleven waits get a rendezvous, one pause an answer of the driver's, and the others stay (P32, D7). The peers keep their failures whole |
| 13 | Nit | CS-54a | a handler of its own |
| 14 | Nit | CS-52 | the report knows the length of a streamed body, and names the missing zero |
| 15 | Low | CS-46 | a line in the log |
| 16 | Nit | CS-47 | nothing is sent, and the log says why. So it does for the two other ends which a request can come to |
| 17 | **Medium** | CS-47 | what is shown has no identity |
| 21 | Low | CS-46 | above zero is a limit |
| 25 | Low | CS-46 | refused |
| 26 | **Medium** | CS-46 | the jar is read at the start |
| 27 | Low | CS-48 | refused by a rule, and no cookie of the jar |
| 28 | Nit | CS-50 | the exception goes along |
| 31 | Low | CS-48 | the host is asked first, and one which was refused is named nowhere |
| 32 | Low | CS-47 | the gateway's log lines show a few named fields, and nothing else |
| 36 | Low | CS-47 | the time limit says so |
| 37 | Low | CS-47 | the status which a backend names stays |
| 38 | Low | CS-47 | no content, and a length of zero |
| 41 | Low | CS-52 | the length goes with the rest |
| D1, D2, D3 | – | CS-47, CS-49, CS-50 | as decided |

*The rest of the record*

| Place | In | What is done |
|---|---|---|
| Row 2.2 of its §7, which is optional | CS-51, step 7, and CS-54a, step 4 | taken: for the conversation three lines, in a function which the same change-set changes. For the broker it is a defect after all, which the review of the fifth revision found |
| Astra's 19, its comment | CS-51, step 8 | a sentence |
| Astra's 22, its comment | CS-46, step 7 | a sentence |
| Astra's 33, its comment | CS-54b, step 10 | a sentence |
| Everything else which its §7 and §8 call "no memory", "no effect", "meant so" or "does not hold" | – | nothing, for the reasons there |

*The older code of the record's §3, and the list of ISSUE-3*

| Place | In |
|---|---|
| A failed cancel in `TaskBase.h` and `shutdownSocket( )` | CS-51, steps 4 and 2 (D5). In step 2 a server's acceptor too, which neither list has |
| `remoteEndpointIdNoWait( )` | CS-53, step 9 |
| Three deadlines without a reason: TLS, and the HTTP server's two | CS-50, step 10 |
| `parseAndProcessProtocolData( )` of the broker | CS-54a, step 1 |
| The JSON parser's own exception, and a command line which cannot be split | CS-53, step 6 |
| `ObservableBase.h`, only `e.what( )` | CS-54b, step 5 |
| `javaCallback( )` | CS-54b, step 7. Java goes on getting the message alone (P35) |
| A JSON text which cannot be parsed in the log | it stays (D9). CS-53, step 10 |
| The messages of a conversation in the log | does not hold (§5, question 2), as the record says since 2027-01-01 |
| An internal failure of the broker as a refused authorization | the code stays, and the broker logs the failure (D10). CS-54a, step 4 |
| The storage which keeps chunks as files | CS-54a, step 3 (P31) |
| `FanoutTasksObservable` | CS-54b, step 3 |
| The thread pool's `abortIfUnhandled` | CS-53, step 3 |
| The pinger | CS-54b, step 6 |
| `validateTime( )` | CS-53, step 8 |
| `bl-tool http request` | CS-56. Its output is checked, and the line break stays (P34) |
| `applySubmit( )`, `tryParseCookieDate( )`, `applyAcquired( )`, `runDeferred( )`, `logOnce( )`, `mapResponse( )`, `chainCancelReason( )`, `processingImpl( )`, `alpnSelectCallback( )` | done by the last plan, as the issue says |
| `onStartRequest( )` | done by the last plan. CS-48 takes out what is left of it |
| `verifyCertificate( )` | CS-54b, step 8 |
| `throw e;` in `JsonSpiritImpl.h` | CS-53, step 7. It is never reached |
| `throw;` outside a handler, two places | CS-54a, step 2 |
| `tryRetryOnAllErrors( )` | CS-53, step 4. It goes (D6) |
| `setAbstractPriority( )` | CS-53, step 5 |
| `copyForTarget( )` | CS-54b, steps 1 and 2 |
| `processException( )` | CS-53, step 2 |
| The nine broad handlers of `Http2ConnectionTask.h` which undo something | done by the last plan: one is left, and it is right (the audit) |
| The tests, such as `isTimeoutException( )` | CS-55, steps 2 to 4 |

*On neither list.* Found by the audit, by the reviews of this plan, and while these were worked in:

| Place | In |
|---|---|
| A message, a chunk or a sign-in which has failed without a code, and is told as a success | CS-58 |
| The last words of a process | CS-53, step 1 |
| A server's acceptor, whose cancel stops at the first step which fails | CS-51, step 2 |
| Observers of one observable which fail together: all but the first leave no trace | CS-54b, step 5 |
| Other failures of which nobody hears, since another one takes their place or a queue throws their task away, at fourteen places | CS-54b, step 4 (P37) |
| A server which goes down since its wait for the signals has failed, and does not say so | CS-54b, step 4 |
| What the continuation of a backend's own task throws, which ends the client's connection | CS-54a, step 4 |
| A failure of the authorization cache itself, which looks like a refusal | CS-54a, step 4 |
| A junction on Windows which goes while it is removed, where an exception comes out of a function that answers with a code | CS-53, step 12 |
| A request in the REST server which cannot be read, and a reply which cannot be sent: no log has a word of either | CS-47, step 4 |
| A copy of a failure which fails itself. The plan would have made an ordinary end of it | it ends the process (D13). CS-54b, step 1 |
| One exception which two threads hold: an input connector and its target, and the observers of one observable | CS-54b, step 2 |
| A message of the broker without a required property, which is told that its sign-in was refused | CS-54a, step 1 |
| An authorization service which cannot be asked, of which the broker's log has no word | CS-54a, step 4 (D8) |
| An answer of that service which cannot be read, and which looks like a refusal | CS-54a, step 6 (D11) |
| The first look of the storage which keeps chunks as files. On Windows it ends the server over a chunk which is just being deleted | CS-54a, step 3 |
| A failure which the broker's continuation throws itself, which ends the client's connection, and a dispatcher which returns no task, which ends the process | CS-54a, step 4 (D10) |
| `tryUpdate( )` of the authorization cache, which says nothing of a failure | CS-54a, step 5 |
| A chain of causes with a null link, which ends the process that wants to write it out | CS-53, step 1. One with a `std::bad_exception` goes on doing so (D13) |
| A JSON stream which cannot be read, told as a fault of the text. And with the older backend a malformed stream, whose place is always told as its beginning | CS-53, step 6 |
| A failure which a plug-in tells its program as success | CS-53, step 11 |
| `safeRemove( )` on Windows, which fails for a file that has just gone, and a rename which cannot be undone and says nothing | CS-53, step 12 |
| An HTTP/2 error code without a name, whose text follows the locale | CS-49, step 4 (P36) |
| `bl-tool generate base64resource`, which has the defect of `http request` | CS-56 |
| Two loops in the tests which have no bound (`TestRestBridgeRequests.h:219`, `TestConversationTask.h:407`) | CS-55, steps 7 and 5 |
| `pump( )` of the small HTTP/2 peer of the tests, which answers the same "no" to every code | CS-55, step 3 |
| Thirteen cancels in the tests which hold a bound, and whose failure nobody sees | CS-55, step 8 |
| The terminate handler, which says nothing of the exception that ends the process, and last words which are cut short while another thread writes | CS-53, step 1 |
| One exception for all the messages which wait for a connection that ends. It could end a broker | CS-54a |
| A `RetryableWrapperTask`, which does not repeat a failed request of the facade | CS-54b, step 9 |
| On Windows, `os::terminateProcess( )`, which fails for a process that has ended by itself | CS-54b, step 6 |
| A cancel of the ICMP pinger, which never reaches it | CS-51 |
| Five more commands of `bl-tool` whose result goes to standard output, and the report of `httpclient request` | CS-56 |
| `utf_baselib_io`, over the ceiling for its size on one platform | CS-60 |
| The two types of HTTP/2, which a client could not make again when a server told it of such a failure | CS-61 |

*ISSUE-2:* CS-52, step 5. *ISSUE-4:* CS-59 and CS-61.

## Appendix B. The evidence of the review, as set-ups for the cases

`~/dev/github/http2-l0-state/logs/review-2026-12-31/analysis/`, with its `README.txt`. Each probe runs the real classes
with the helpers of the test modules, and prints what happens. Its checks become the case's. The rows below the first
line which names a folder are in that folder of `~/dev/github/http2-l0-state/logs/`. A `.sketch.diff` shows a change as
it was tried in a copy of the headers. It is a help, and no finished code.

| Probe | For |
|---|---|
| `AstraProbe.cpp`, A15 | CS-46, a later failure in the log |
| A21, and `PoolWaitProbe.cpp` | CS-46, limits below a millisecond |
| A25 | CS-46, a zero among the pool's limits |
| A26 | CS-46, the cookies. CS-48, the `TRACE` |
| A31 | CS-48, the refused host |
| A41 | CS-52, half a pair of marks |
| `AstraServerProbe.cpp`, A16, A17, A32, A36, A37, A38 | CS-47 |
| A54 | CS-56 |
| `CarbonProbe.cpp`, C2.3 | CS-52, `accept-encoding` in a `headerMap` |
| C2.7 | CS-51, a server on a cancelled token |
| `ProbeMain.cpp`, `Probe_F2_Http2` and `Probe_F2_Http1` | CS-48, the URL |
| `Probe_F4_ThePingDeadline`, `Probe_F4_TheDrainDeadline` | CS-50 |
| `Probe_P5_NumbersInARefusal`, `LocaleProbe.cpp`, `JsonLocaleProbe.cpp`, `MessageBuffer.sketch.h`, `TimeUtils.sketch.h` | CS-49 |
| `Probe_F1_AForeignCode` | CS-50: how a process ends by such a code |
| `FlagRaceProbe.cpp`, `build-tsan.sh` | CS-51, the flag |
| `CloneProbe.cpp` | CS-54b, which failures can be copied |
| *in `plan-review-2027-01-01/analysis/`* | |
| `JsonStreamProbe.cpp`, `build-json-stream.sh` | CS-53, step 6: what a malformed JSON text leaves behind, read from a text and from a stream |
| `AuthServiceProbe.cpp`, `build-auth.sh` | CS-54a, step 4: the broker's own task with an authorization service which cannot be asked, and with one which refuses |
| *in `plan-review-astra-2027-01-01/`* | |
| `BrokerContinuationProbe.cpp`, `build-broker.sh` | CS-54a, step 4: the same task without a dispatcher, with one which throws, with one which returns no task, and with a cancel |
| `SmallProbes.cpp`, `build-small.sh` | CS-53, steps 1, 6 and 11: a null link, a stream which cannot be read, a failure which a plug-in tells as success. CS-54a, step 3: the code for a file which is gone. CS-54b, step 4: a failure which is lost to the one of the continuation |
| `JsonSpiritStreamProbe.cpp`, `build-spirit.sh` | CS-53, step 6: the same stream, a malformed one and a malformed text, with either JSON backend |
| *in `plan-review-astra2-2027-01-01/`, all built with `build-probe.sh` there* | |
| `AckProbe.cpp`, `ack-fix.sketch.diff` | CS-58: a real broker and a real block server, whose processing and whose sign-in fail with and without a code. Before the change and with it |
| `RestProbe.cpp`, `rest.sketch.diff` | CS-47, step 4: what the log has of a request which cannot be read, and of a reply which cannot be sent |
| `GatewayLineProbe.cpp` | CS-47, step 6: the line on a rejected message, as a copy of it and made of named fields |
| `header/try-header.sh`, with two diffs | CS-53, step 1, as it was first. The second diff is the circle which the fourth revision took out |
| `SecondProbes.cpp` | CS-54a, step 1: what the two checks of a UUID take. CS-52, step 6: a report whose line nobody takes |
| `d11.sketch.diff`, `d11-existing-cases.txt` | CS-54a, step 6: the line on an answer which cannot be read, and the cases which it turns red |
| `LostFailureProbe.cpp`, `p37.sketch.diff` | CS-54b, steps 1, 2 and 4: which failures leave a trace, before the change and with it |
| `CopyProbe.cpp` | CS-54b, steps 1 and 2: why a copy which fails may not simply throw there. What its third part shows was not taken (D13) |
| *in `plan-review-astra3-2027-01-01/`* | |
| `header/heads.sh`, `no-cycle.sketch.diff` | CS-53, step 1: a unit for each header which can come first, with both compilers, against the code of today, the plan as it was and the new header |
| `DiagProbe.cpp` | D13: what becomes of a chain with a `std::bad_exception` or an `int` in it, and of a link whose copy throws. It stays so, but for the last one |
| *in `plan-review-carbon-2027-01-01/`, built with `build-probe.sh` there* | |
| `BareCancelProbe.cpp` | CS-54a, step 4, and CS-54b, step 4: the chain of an ordinary cancel, as Asio reports it, as a connection's task has it and as the broker wraps it, and what the two ways to ask say of it. And the name of a type, for CS-54b, step 7 |
| *in `reviewer-plan/carbon/`* | |
| `CancelChainProbe.cpp`, `BrokerStopProbe.cpp`, `D8RuleProbe.cpp` | CS-54a, step 4: what stands behind the cancel of a TLS handshake, and what each way to ask for a cancel makes of a broker which stops |
| `LostCancelProbe.cpp`, `StopProbe.cpp` | CS-54a, step 4: a cancel which comes while the message is read, for the broker's own task and for a whole broker. `lost-cancel.sketch.diff` has the remedy |
| *in `reviewer-plan/astra3/`* | |
| `Probe1.cpp`, `Probe4.cpp` | D13, and CS-54b, step 1: what the functions which take a pointer do with such a failure, and what the copy of a link says which cannot be cloned |
| `Probe3.cpp` | CS-54b, step 6: the stream of a child's output, and how long it stays open behind a termination |

## Appendix C. How the lists of the audit were made

Four scripts, each of which is given the root of the repository first. CS-57 has run them again, and §6 of the audit
compares the numbers. Those below are of `7443a33`. No script shows that the lists are complete: what a handler keeps
can be lost later, and that was found by reading.

| Script, in `~/dev/github/http2-l0-state/logs/` | What it prints | What it found |
|---|---|---|
| `plan-2026-12-31/handlers.py <root> <library\|programs\|tests> [<from> <to>]` | every broad handler with its code; with `NARROW=1` ahead of it the others which neither rethrow nor keep what they caught | 518 handlers, of which 218 are broad |
| `plan-review-2027-01-01/analysis/other-searches.py <root>` | handlers which throw something of their own without the cause, or answer and say nothing; `throw <name>;`; calls of `tryCatchLog( )`; cleanup which only warns | in the library 9, 7, 1, 16 and 13 |
| `plan-review-2027-01-01/analysis/ignored-codes.py <root>` | variables for an error code which the rest of their block does not read; functions which are given a code and do not look at it, in the library | 16 of 43, and 3 of 96 |
| `plan-review-astra-2027-01-01/ignored-codes-all.py <root> <folders …>` | the same in other folders | in the programs 0 of 1, and 0 of 0. In the tests 71 of 216, and 1 of 20 |

In the first folder `audit.py` names the function of each broad handler, and `make_audit.py` wrote the first tables of
the audit from the judgements. The audit was edited by hand since.
