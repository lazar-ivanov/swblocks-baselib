# The full review of 2026-12-27: implementation plan

**Status:** PLAN, 2026-12-28, revised after each of Astra's four reviews of it, once on the same day and three times on
2026-12-29, and on that day after a review of Carbon's as well. The last two times brought short corrections only
(Appendix C.5 and C.6). The maintainer gave the word to start on 2026-12-29, for all of it (§5). **All of it has landed,
from 2026-12-29 to 31;** §3's status column has the days, and the record's §1 the commits. What is open is the Windows
matrix. Its list is in `issues/windows-matrix-handoff.md`, "The full review of 2026-12-27", and has more than §7
foresaw. The finished branch has been reviewed since then. What was found is in
`issues/http2-branch-review-2026-12-31-record.md`, which is closed since 2027-01-02.
**Input:** `issues/http2-full-review-2026-12-27-record.md`, "the record" below: 46 findings, 34 nits and four decisions;
and Astra's reviews of this plan, `http2-full-review-implementation-plan-review-by-astra-2026-12-28.md`,
`http2-full-review-implementation-plan-second-review-by-astra-2026-12-28.md`, which has a follow-up as well, and
`http2-full-review-implementation-plan-third-review-by-astra-2026-12-29.md`. Astra's fourth one and Carbon's are not
filed. Appendix C says what became of each point.
**Code:** the record cites lines at `3be8e36`. Up to `0c33900`, the commit this plan was written on, nothing under
`src/include/` or `scripts/` has changed, so its line numbers still hold. The first change-sets will move them.

**What it is.** One work order for each change-set, CS-23 to CS-45. Each says which files it owns, what to read first,
what to change and in what order, what goes wrong easily, which tests prove it, and which existing tests and documents
change with it. The design decisions are taken. An implementer who finds that one does not hold stops and asks.

**What it covers.** Every finding and nit of the record, and what became of it, is in Appendix A. The two High findings
are in CS-24 and CS-25, right after the guard and one small correction which the tests need.

**How it was checked.** The library code it names was read for this plan, at `0c33900`, by one author. So were the
existing tests which each change-set moves: they are named with their lines, and "none" means that they were looked for.
What CS-35 says of the browsers was read again in their public source, and its test vectors were computed by a script
(Appendix B). Nothing of the library was built or run, and no probe of the review was repeated. A test which turns red
and is not named in its work order is a sign that something was overlooked, not a line to correct.

For the second revision each cell under "Red today because" was traced through the code as it will be right before its
change-set: whether the set-up reaches the defect, what the old code does there, whether that is certain, and what the
case has to wait for. Rows which are green before the change are now called controls. Fourteen set-ups would not have
shown their defect, or not for certain (Appendix C.3).

That tracing was not good enough: Astra's third review has nine more points of the kind. So for the third revision every
case which depends on a timer, a retry or the end of a connection was traced once more, and eight more had to be
corrected (Appendix C.4). All of it was done by reading, so some will still be wrong. §1, "The kinds of test", says what
to do with a case which is green where its table says red.

## 1. What holds for every change-set

### The standing condition

Nothing may lower the fidelity of browser impersonation (the record, first page). So:
- CS-23 lands first. It pins what each built-in profile sends for ordinary requests.
- Each work order has a line **Browser profiles**, which says what a profiled session sends differently. Where that is
  "nothing", the files of CS-23 must not change. Where it is something, the changed lines are committed with the change,
  and the message names the source for each.

### Who does the work

One agent, in the main session, in the order of §3. **No other agent is started** without the maintainer's word: no
lane, no reviewer, no background agent. It shows a test red before it is green. If the word to start allows commits, it
commits after each step, with one kind of change in each commit.

*Reviews of the code, by the maintainer, 2026-12-29:* the changes are reviewed by another agent, in a review loop, and
not by Astra. `parallel-implementation-workflow.md` is not used for this plan.

*The word to start, by the maintainer, 2026-12-29.* Where it differs from the rest of this plan, it holds:
- The work covers every change-set, one after another, on the branch `http2`, which starts at `4c7aea0`. Nothing is
  pushed.
- **A change-set is one commit,** and the unit of review. CS-42a is a unit of its own. So a work order's "Commits" are
  its steps, the tier 1 refresh goes into the same commit, and the records name the change-set where §1 asks for the
  commit: `git log --grep` finds it.
- One reviewer agent reviews each change-set before its gate, until nothing more is found, and is kept for the next one.
- **The gate has two cells, clang debug and gcc release:** every affected module, or the whole library when a header
  outside `http2/` and `httpclient/` changes. That takes the place of the cells in "The gate" below, of each part's own
  gate, and of P16's three runs.
- Builds run at `-j5` for clang debug and at `-j3` for gcc release, and tests at `-j8`.

### The loop for one change-set

1. **Read** what the work order names. If a line number has moved, find the place by the name beside it.
2. **Tests first.** Write each case, and show before the change what its kind asks for (below). Keep every output, red
   and green, in a log directory outside the repository which outlives the session, and cite it from there.
3. **Change** what the work order lists, in its order, and nothing else. Use the Edit tool for existing files.
4. **Develop at clang debug**, one module at a time: `make -k -j1 utf_baselib_<name>` builds,
   `make -k -j1 test_utf_baselib_<name>` builds and runs.
5. **The split gate:** `scripts/utests/check_split.sh`. On this host it compares the sources and the line endings, and
   says that it skips the rest, which needs a Windows tree. Explain each line it reports. A refresh of the baseline is a
   commit of its own.
6. **Gate** (below).
7. **Records.** In the same change-set:
   - the documents which the work order names;
   - a dated line at each finding and nit in the record ("Fixed 2026-…, `<commit>`"). One which several change-sets
     share is fixed when its last part has landed. Until then its line names the part;
   - the status column of §3;
   - what the change-set owes Windows, in `issues/windows-matrix-handoff.md`;
   - the consolidated owed list, `issues/astra-remediation-owed-work.md`: read it against what has just landed;
   - search `notes/plans/` for the items' numbers, and bring every statement about the present in line.
8. **Report, and go on only as far as the word to start reaches.** That word says which change-sets it covers, and
   whether the work may be committed and on which branch (§5). Commit only if it allows that, and never push. As long as
   nothing is committed, the log directory gets a patch for each step of the work order's list of commits, and the
   records say "in the tree, 2026-…" where they would name a commit.

Something found on the way which belongs to the files at hand is fixed there. A decision which is not taken here goes to
the maintainer at once, in the shape `AGENTS.md` asks for. A finding which does not hold after all is reported, not
worked around.

### The kinds of test

The last column of each table of tests says which kind a case is.

| Kind | How the table says it | What has to be shown |
|---|---|---|
| a defect | what the old code does wrong | red against the old code, and for that reason; if it is green, see below. Then green |
| something new | "does not exist", "new" | red with a stub which gives the old result. Then green |
| a control | "a control", "green before and after" | green on both sides. It holds what must not move |
| a race | "regression only" | green, 50 runs at clang debug. No red is asked for, and the case proves nothing about how often the old code failed |
| a description | the work order says that it describes what is there | green from the start, and shown once to be able to fail |

- *A case which is green where its table says red* (the maintainer, 2026-12-29). Find out why, before anything else
  changes:
  - *Its set-up is wrong,* and it never reaches the defect. Correct it, and show that it is red now, for the reason
    which the table gives. Note in the journal, a file in the log directory, what was wrong and what was changed;
    correct the row here; and go on. Whoever reviews the change-set gets these notes.
  - *The defect is not there.* Stop, and ask the maintainer. Do the same when it stays unclear which of the two it is,
    or when the case turns red for another reason only.

  Either way no fix goes in without a case which was red first.
- *A case may hold rows of two kinds.* Then the cell names the ones which are red today. The others are controls.
- *A case which calls something that does not exist yet,* such as a handler with a number or an `acquire( )` with a
  token, gets the new signature first, with the old behaviour behind it: the new argument is ignored. The red run is the
  one against that stub.
- *"Today" is the code right before the change-set,* not in the middle of it. Where an earlier step of the same work
  order moves the result already, the cell says so.
- *A case whose old code never ends* has to end its red run all the same. It waits with a bound, notes the failure, and
  then lets the old code go: a probe completes it, or the peer closes. Where the old code offers no such way, run the
  red one by itself under `timeout`, and say so in the log.

### A new property of a browser profile

CS-26, CS-28 and CS-35 add some. Each is optional, and a profile without it behaves as before. For the HTTP/2 layer it
touches all of these:
- `http2/Http2Profile.h`: the field and its default;
- `data/models/HttpClientProfiles.h`: the declaration, the line in the list, and the definition;
- `httpclient/impersonation/BrowserProfiles.h`: the loader reads and checks it;
- `httpclient/ClientSession.h:2469`, `canonicalTextOf( )`: two profiles which differ in it must not share a connection;
- `httpclient/impersonation/FidelityReport.h:1421`, `ruleHttp2( )`: a line, unless the report reads it from the wire;
- `scripts/impersonation/builtin_profiles.py`: the value of each family with its source. Then run `generate`. Never edit
  `BuiltinProfileDocuments.h` by hand;
- the tests which hold these: `utf_baselib_h2profiles2/TestSessionProfileRegistry.h` (the count at `:278`, a variation
  at `:327-369`), `utf_baselib_h2profiles5/TestFidelityReport.h:386`, `TestHttpClientProfiles.h` and
  `TestBrowserProfiles.h` in `utf_baselib_h2profiles`, `utf_baselib_h2profiles3/TestBuiltinProfileSources.h`, and
  `scripts/tests/test_impersonation_builtin_profiles_unit.py`.

One of the header layer has its field in `httpclient/HeaderProfile.h`, and neither a canonical text nor a line in
`ruleHttp2( )`: that layer is no part of what tells connections apart.

### Rules which bite in this code

- `noexcept` handlers: an exception which leaves one ends the process. Use the handler macros which stand beside it.
- *Exceptions and error codes* follow the section "Error Handling" of the root `AGENTS.md`, which the maintainer added
  on 2026-12-29. It covers every file which a change-set changes, not only the lines it adds. The work orders below
  were written before it: where one still asks for something which the section forbids, the section wins.
- Every operation which is begun is completed or abandoned exactly once (`tasks/MultiOperationTask.h:255-460`).
- The pool's lock is a leaf (rule L4): under it, call nothing which can call back.
- C++11 only; `fn( argument )` with spaces; `BL_CHK`-style checks with the wrong value first. The style of the file at
  hand wins.
- Text of a protocol never goes through a locale: `std::to_string`, `str::ascii`, `SimpleHttpResponseRules`.
- Comments say what the code does now. The history goes into the commit message and the records.
- A test waits for the thing it asserts, with a bounded wait, and never sleeps before an assertion.
- *A test does not count on an HTTP/1.1 connection taking a second request.* The driver gives a connection up when a
  response is complete before it has learned that its own write of the request is, and a peer on loopback brings that
  about in up to one exchange of a hundred. So give each request a connection of its own, as `exchangeAlone( )` in
  `utf_baselib_httpclient11` does. Where using a connection again is the subject, ask several, as
  `runReusableExchange( )` in `utf_baselib_httpclient3` does, or hold the order with the stream seam of
  `utf_baselib_httpclient7/TestHttp1DriverStrandSeam.h`.
- *Defaults which a test has to know.* These are off until a case switches them on: that a session follows redirects
  (`redirectPolicy( ).isEnabled( true )`), the timeout for a response's headers, the idle timeout of a stream, the
  keepalive, and the idle timeout of an HTTP/2 driver which no session has made. These are on: 30 minutes for a request,
  also while it waits in the pool; 15 seconds for the answer to a `PING`; 10 for the acknowledgement of our `SETTINGS`.
  A session tries a request up to four times when its failure proves that nobody processed it. When a connection was
  lost under a request it does not try again.
- *Two thread pools.* Tasks with a socket run on `ThreadPoolId::NonBlocking`, with their timers. The request task, its
  timers and the connection pool's maintenance run on `GeneralPurpose`. `HeldIoThreads.h` holds the threads of either,
  all of them or all but some (`HeldThreads`, since CS-31).

### Test modules

- 40 MB on `win-x86-*-debug` is the target. Here, at clang debug on a64, an object is smaller: about 33 MB corresponds
  to it.
- Eleven new modules are reserved for this plan. Each is made by the first change-set in its row, or by whichever comes
  first if the order changes:

  | Module | For | Change-sets |
  |---|---|---|
  | `utf_baselib_h2profiles6` | what each profile sends, over TLS | CS-23, CS-29, CS-32, CS-34, CS-35 |
  | `utf_baselib_h2client16` | the HTTP/2 driver, with the request task over it | CS-24, CS-30 |
  | `utf_baselib_h2client17` | the HTTP/2 driver: how a connection ends, the upload's queue, the pool over it, timers | CS-24, CS-25, CS-27 |
  | `utf_baselib_httpclient15` | the request task | CS-25, CS-28, CS-31, CS-33 |
  | `utf_baselib_http4` | the HTTP server | CS-27, CS-39 |
  | `utf_baselib_h2client19` | a silent connection, and why a request failed | CS-28, CS-33 |
  | `utf_baselib_httpclient14` | the client session | CS-28, CS-30, CS-31, CS-32, CS-34, CS-35 |
  | `utf_baselib_httpclient16` | the HTTP/1.1 driver, over cleartext and over TLS, and its codec | CS-32, CS-33 |
  | `utf_baselib_h2client18` | the facade | CS-33, CS-37 |
  | `utf_baselib_http5` | the old client | CS-38 |
  | `utf_baselib_rest2` | the gateway and the REST backend, without a broker | CS-39, CS-40 |

- *Which of them are over the target from the start.* A module is as large as what it includes: the HTTP/2 driver with
  its peer about 35 MB, a client session 41 to 50, a whole client over TLS 49 to 54. The project accepts such modules
  today, with the reason in the `…Main.cpp`. Do the same, and keep each to about a dozen cases. When one is 5 MB over
  what it began with, start a sibling with the next free number.
- A module which includes the new client, or `TlsEndingPeer.h`, needs the empty file `devenv7_only` in its directory, as
  its siblings have. Of the eleven only `utf_baselib_http4` and `utf_baselib_rest2` do without.
- Room today, in MB at clang debug: `utils` 22.3 and `httpclient11` 32.1 (since CS-37), `h2core2` 25.3 and
  `h2profiles3` 25.2 (since CS-35), `httpclient2` 26.9 (since CS-36), `baselib2` 27.2, `h2client4` 29.8, `http2` 31.0
  (since CS-29). Take no new case into any other module there is. Rows in a case which a module has already are fine, as
  in `apps4` (CS-33, CS-37).

### The gate

A change-set is done when all of this is green:

| Step | What |
|---|---|
| 1 | clang debug: the modules with new or changed cases, and every module which includes a changed header |
| 2 | clang release and gcc debug: the same modules |
| 3 | `scripts/utests/check_split.sh`, and `scripts/utests/utf_objsize.py` on the clang debug tree |
| 4 | for a change marked "shared core": every module there is, in all three cells. Where a work order names parts, each part has a gate for itself: this one, or the smaller one which the work order names for it (CS-27, CS-42) |
| 5 | 50 runs of each new case which has more than one thread, at clang debug. That is a regression check and not a rate |
| 6 | for a change to the client: `utf_baselib_h2profiles5` and `utf_baselib_h2profiles6`, which pin what each browser profile sends |
| 7 | when a command of `bl-tool` changed: the program itself, `make -k -j1 bl-tool` |
| 8 | the Python tests, `make pytest`, when `scripts/` or a generated file changed |

The modules which a header reaches come from the dependency files of the last build. There is no build tree on this host
now, so they come with the first one (§2):

```bash
grep -l "baselib/httpclient/ConnectionPool.h" bld/ub24-a64-clang2010-debug/utests/*/*.d | cut -d/ -f4 | sort -u
```

The counts of 2026-12-28, out of 70 modules: the pool 16, the driver 25, the engine 28, the session 14,
`ClientConnection.h` and `ClientTypes.h` 36, the HTTP/1.1 driver and codec 20, `CookieJar.h` 30, `TcpTunnelStage.h` 32,
`TcpSslBaseTasks.h` 52, `HttpServer.h` 8, `Response.h` 11, `SimpleHttpTask.h`, `TcpBaseTasks.h` and
`TlsPeerVerification.h` 69.

`AGENTS.md` asks for `-j1` whenever more than one module is built, and for at most five test modules running at once.
That holds here too, until the maintainer says otherwise (§5).

*gcc release.* `AGENTS.md` leaves this cell uncovered as the price of dividing the work between lanes. Here one agent
does everything, so the reason is gone. The whole suite is built and run at gcc release three times: after CS-25, after
CS-35 and at the end (P16).

What each change-set owes Windows is in its last line, and together in §7.

## 2. Before the first change-set

This is the state of 2026-12-28. Look at each point again on the day the work starts.

| What | Why | Who |
|---|---|---|
| **The first build,** the whole suite at clang debug, and a green run of it, on the commit the work starts from. `bld/` was deleted on 2026-12-28 | otherwise nobody knows whose failure a red one is; and the dependency files come from it | the implementer |
| **Disk.** 24 GB are free. The whole suite took 6.3 GB at clang debug and 11 GB at gcc release. The other two trees were not measured | all four may not fit. Delete the gcc debug tree before a run at gcc release, and that one after it | the implementer |
| **A log directory** outside the repository. On the other host it is `http2-l0-state/logs/`, beside the repository. Here there is none | every red and green output, and every patch, goes there (§1) | the implementer makes the same one, unless the maintainer names another place |
| **The review's evidence,** `http2-l0-state/logs/full-review-2026-12-27/`, is not on this host | its probes would save some work, and `browsers_seen` is the best check of CS-35. The plan does not depend on it: every test table says how to build the case anew | the maintainer, if it is easy to copy |
| **`.venv`** is there (`make pytest-install` makes it) | the scripts | the implementer |

## 3. The change-sets, in order

| | Change-set | Items | Size | Core | Needs | Status |
|---|---|---|---|---|---|---|
| CS-23 | What each profile sends is pinned | N34 | M | | – | done 2026-12-29 |
| CS-42a | The resolver's port | 7 (resolver) | S | yes | – | done 2026-12-29 |
| CS-24 | The HTTP/2 driver | **22**, 3, 4, 12, 25, 21 (strand), N5, N21 | L | | CS-23 | done 2026-12-29 |
| CS-25 | The pool | **21**, 1, 5, 30, 42, N18, N25 (§5.4), N26, N33 | L | | CS-24 | done 2026-12-29 |
| CS-26 | The HTTP/2 engine | 13, 17, 26, 27, 16 (PING), N8, N9, N10, N11, N25 (first), N29 | M | | CS-23 | done 2026-12-30 |
| CS-27 | Late timers | 29 (connect, TLS, server) | S | yes | – | done 2026-12-30 |
| CS-28 | A silent connection | 2, 29 (PING) | M | | CS-24 to CS-27 | done 2026-12-30 |
| CS-29 | The name a certificate is asked for | 16 (dot), N28 (check) | S | yes | CS-23 | done 2026-12-30 |
| CS-30 | A request's fields | 7 (client), 10, 11, 14, 18, 24, N1 | M | | CS-23, CS-24, CS-42a | done 2026-12-30 |
| CS-31 | A request's life | 6, 28, 29 (request), 32, N3, N6, N7, N13, N28 (session) | M | | CS-25, CS-27 to CS-30 | done 2026-12-30 |
| CS-32 | HTTP/1.1 | 45, 16 (status line), N5, N8, N14, N19 | M | | CS-23, CS-26, CS-42a | done 2026-12-30 |
| CS-33 | Why a request failed | 9, 16 (spaces), 41 (the server's text) | M | | CS-24, CS-26, CS-31, CS-32 | done 2026-12-30 |
| CS-34 | One set of rules for profiles | 31, N22 | M | | CS-23, CS-31 | done 2026-12-30 |
| CS-35 | A fetch and an image like the browser's | 43, 44, 10 (browsers) | L | | CS-23, CS-26, CS-30, CS-34 | done 2026-12-30 |
| CS-36 | The cookie jar | 15, 33, N32 | M | | – | done 2026-12-30 |
| CS-37 | The facade and `bl-tool` | 1 (its note), 7 (facade), 34, 41 (facade), N20, N31 | M | | CS-30, CS-33, CS-42a | done 2026-12-30 |
| CS-38 | The old client | 7 (its part), 19, 40, 41 (its half) | M | yes | CS-42a | done 2026-12-30 |
| CS-39 | The HTTP server | 7 (server), 20, 23, 35, 36, 39, 46, N15, N27 | M | | CS-27, CS-42a | done 2026-12-30 |
| CS-40 | The gateway, REST, the echo example | 23 (502), 37, 38, N23, N24 | M | | CS-39 | done 2026-12-30 |
| CS-41 | The tunnel | 7 (tunnel), N12, N16 with M33 | S | | CS-33, CS-42a | done 2026-12-31 |
| CS-42b, c | Two corrections in shared code | N30, N2 | S | yes | – | done 2026-12-31 |
| CS-43 | The texts, and the sweep | 8, 16 (proxy), N25 (rest) | S | | all | done 2026-12-31 |
| CS-44 | A server and its control token stop together | none: found by CS-43's review | S | yes | – | done 2026-12-31 |
| CS-45 | No message waits for a timer | none: found by CS-44's review | S | yes | – | done 2026-12-31 |

Bold: the two High findings. *Core:* the change is in code which most modules build, so the whole suite is its gate.
*Size:* S touches one or two places, M a few files with about ten tests, L more than that. *Needs* names code and
shared test helpers. A new module is made by whichever change-set comes first in its row (§1).

**Why this order.** The guard makes the standing condition checkable, so it comes first. CS-42a is one line, and
without it no test under a locale which groups digits can connect. Then the two High findings with what lies in the same
files. CS-27 and CS-29 are small changes in shared code which later ones use. From CS-30 to CS-35 each change-set builds
on the one before in the same files. The rest is independent and can move, but for the needs in the table.

**Where one can stop.** After CS-25 no ordinary use loses a request or sends one which was given up. After CS-35
everything is done which the client's users and the standing condition touch most. Each change-set leaves the tree no
worse than it found it. Where that takes two steps together, the work order says so: CS-25 (6 and 8), CS-33 (4 and 7)
and CS-39 (the gateway's check before 5). Whether such a tree is released is the maintainer's word.

**What is done.** 1, 7, 10, 16, 21, 23, 29, 41, N5, N8, N25 and N28 are spread over several change-sets. Such an item is
done when its last part has landed.

## 4. Decisions taken while planning

Each has a clear answer, so none was put to the maintainer, who can overrule any of them. The one exception is P13: it
goes against a choice which the record had made, and the maintainer took it. P1, P2 and P14 differ from what the record
proposes. The others settle what it leaves open.

| # | Decision | Reason | What would reverse it | In |
|---|---|---|---|---|
| P1 | A request over the server's stream limit waits in the driver. The record has it go back as retryable | A request which goes back is lost when retries are switched off or its body cannot be read again. Waiting loses nothing, and the pool holds it back anyway, so it is rare | keys which regularly hold several HTTP/2 connections, where another one could take it | CS-24 |
| P2 | A late timer is recognised by a number for each arming. The record asks whether the deadline still lies ahead | the same size, and right when the wall clock is set back between the expiry and its handler | nothing foreseen | CS-27 |
| P3 | The reason of a failure travels by a new call of the event sink, with an empty default | the contract was frozen with an error code only. A default keeps every implementer valid | a second need of the kind: then an end-of-stream structure | CS-33 |
| P4 | Three small gaps of the browser profiles are closed too: how the pseudo-headers go into the HPACK table (Chrome and Edge put in `:authority` alone, and Firefox never writes `:path` by an index), Firefox's `Connection`, and the empty `DATA` frame which ends an empty `POST` of Firefox | each is a line of data once the rest is there; the source is read. The third is not in the record: this plan's reading found it | a server which is seen to look at one of the gaps which stay, or at one of these done wrongly | CS-35 |
| P5 | The legacy client refuses control characters in a path, and lets a space pass, which its class note says. A `Content-Length` of the caller's has to agree with the body, and a `Transfer-Encoding` of theirs is refused | a space adds no header and no request, and the design keeps this client's behaviour. A wrong length, or a coding which nobody applies, moves the end of the request | a server which reads a second request out of a space, or the maintainer's word that no program passes a path which is not encoded: Astra would refuse the space | CS-38 |
| P6 | 10,000 PINGs a second are allowed, 100 SETTINGS as today | 170 KB/s each way, and room for a peer which measures with one PING for each round trip of 0.1 ms or longer | a peer which needs more | CS-26 |
| P7 | A JSON profile which does not say how it treats credentials keeps indexing them, as today; a session without a profile never does | a profile is a statement about bytes, and must not change by itself | the loader requiring the property | CS-26 |
| P8 | A silent connection is checked only when the PING's reply deadline is on, which is the default | without a deadline an unanswered PING proves nothing | none | CS-28 |
| P9 | The size limits of a JSON profile do not apply to one which a program builds | they guard against untrusted input | a program which passes untrusted values on | CS-34 |
| P10 | The server joins repeated fields of unknown names, and refuses a fixed list. Whether a joined value makes sense is for whoever reads the field: `If-None-Match: *` beside an entity tag gives a value which no grammar allows | RFC 9110 §5.3; `X-Forwarded-For` is in no registry. The server reads neither `If-Match` nor `If-None-Match`, and the client had sent something invalid already, so joining hides nothing | a field which must not be joined and is not on the list | CS-39 |
| P11 | A status travels from the gateway to the server on an `HttpServerException` only | an `HttpException` with a status is a failed request of the backend's own, and stays a 500 | none | CS-39 |
| P12 | A timeout of zero makes a facade task fail without sending anything | the old task's timer ends it at once, before or after the request left | a caller who relies on the request leaving | CS-37 |
| P13 | The pool drops a request which was cancelled while it waited, on its next pass. While a request waits, the passes are planned at most 250 ms apart; a busy thread pool can delay them. *By the maintainer, 2026-12-28.* The record's §6 had left it in the queue until its 30 minutes were over | it holds its body and its place that long; and since a request without a timeout loses that bound in the same change-set (N18), it would hold them for good | a request which has to outlive its caller's cancel | CS-25 |
| P14 | Whether a connection has gone silent is judged by what came since the last event of the stream which timed out, and any read ends the check. The record has it since the request was sent | a server which goes silent in the middle of a response is silent too, and one which sends anything is alive | a server which is slow within a response and does not answer a `PING` | CS-28 |
| P15 | Of the JSON loader's rules only those hold for a program's profile whose breach sends a credential where it does not belong, or makes requests which no server may accept | the others catch a slip in a document. CS-12 pins a case where a program goes further on purpose | a program's profile which does harm by a rule which was left out | CS-34 |
| P16 | gcc release is built and run three times over the whole suite | the reason for leaving it out was the division between lanes, and here there are none. At every gate it would cost a whole tree each time: 11 GB, and 24 minutes to build | a failure which only that cell shows: then at every gate | §1 |
| P17 | A session's request runs once, whatever became of the first run, a cancel before its start included | a second run would store the old response's cookies again, and today it never ends | a caller who needs to run one again: then a new task from the same request is the way | CS-31 |
| P18 | The gateway's table holds its own requests only, each from before its send. A message for any other id is dropped at once; today it is kept for 30 seconds | such a message is late, or not for this gateway, and must not use up places. A limit which is only looked at, without a place being reserved, would lose an early reply at the limit | someone who registers for an id only after its message has come. Nobody does | CS-40 |
| P19 | A REST server which fails for a reason nobody named answers 500. Today it is 400. *Decided by the maintainer, 2026-12-30* | a 400 blames the client for running out of memory, or for a bug of the server's, and hides both from whoever counts the 5xx | existing clients which rely on a 400 for other failures than the five types of step 8 | CS-40 |

## 5. Questions for the maintainer

Both were answered on 2026-12-29 with the word to start (§1, "Who does the work"): the work is committed, one commit for
each change-set, on the branch `http2`; and the builds run in parallel. What follows is how they were put.

1. **May the work be committed, step by step?**
   - *What it is.* `AGENTS.md` allows no commit without the maintainer's word. The work orders are written in small
     commits, each with its test, and the records name the commit which fixed a finding.
   - *If it is not allowed.* The log directory gets a patch for each step (§1, step 8). If the word to start covers
     several change-sets, they lie in one working tree on top of each other, which is harder to review and to take back.
   - *Risk and reach.* None beyond the branch: nothing is pushed.
   - *What has to be decided.* Whether, and on which branch.
   - *Recommendation.* Yes, on a branch of its own which starts at `lazari2`, without a push. Reverse: the maintainer
     wants to look at each change-set before it is committed.
2. **May the gates build with more than `-j1`?** *The maintainer, 2026-12-28: not relevant yet.* Asked again before the
   first gate; until then `-j1` holds.
   - *What it is.* `AGENTS.md` forbids parallel builds of several modules. It was written for hosts with 2 cores and 7
     GB. This one has 10 cores and 23 GB, and built the whole suite at clang debug with `-j5` in under four minutes on
     2026-12-28.
   - *If it stays.* The gates take longer. Nothing else changes.
   - *Risk and reach.* A gcc release module can take several GB of memory to compile; the cells of the usual gate take
     less. It touches nothing but this host's gates.
   - *What has to be decided.* Whether, and up to what number, for this plan.
   - *Recommendation.* `-j4` for clang and `-j2` for gcc. Reverse: a build which runs out of memory.

Whether `bld/ub24-a64-gcc1520-release` may be deleted has been answered: the maintainer deleted the whole of `bld/`.

## 6. The work orders

Paths are relative to `src/include/baselib/`, unless they begin with `src/` or `scripts/`. `…Tests (module)` names the
module without `utf_baselib_`. "Red today because" says what the case shows against the code as it is right before its
change-set, and names the rows which are controls.

### CS-23 — what each built-in profile sends is pinned for ordinary requests too

**Items:** N34. Beyond that it is how every later change-set keeps the standing condition. **Size:** M.
**Shared core:** no; tests, one document and no library code. **Depends on:** nothing. It lands first.

**Owns:** `src/utests/include/utests/baselib/TlsWirePeer.h`; the new
`src/utests/include/utests/baselib/ProfileVectorTestUtils.h`; the new module `utf_baselib_h2profiles6` with its `data/`;
in `utf_baselib_h2profiles5`, what moves out of `TestProfileVectors.h` and `TestFidelityReport.h`.

**Read first:** `TlsWirePeer.h` whole; `src/utests/utf_baselib_h2profiles5/TestProfileVectors.h:49-100`, `:209-640`,
`:767-900`, `:1320-1482`; `TestFidelityReport.h:500-640`;
`src/utests/include/utests/baselib/Http1DriverTlsTestUtils.h:359-407`;
`scripts/impersonation/refreshing-the-builtin-profiles.md`.

**Today.** `ProfileVectors_*` pins, for each family, the ClientHello, the HTTP/2 opening, the first `HEADERS` frame down
to its HPACK representation, and the field lists of three bare `GET` requests on both protocols. Nothing pins a request
with a body, a cookie, a credential or a field of the caller's, a second request on a connection, or what follows a
cancel. Those are the requests which the fixes below touch.

The wire peer cannot serve them yet. It answers every request with an empty 200 as soon as it has read it. Over HTTP/1.1
it takes a request's body for the beginning of the next head. And it does not say how a connection ended.

**The change**

1. *The wire peer learns three things.* For a case which does not ask for them nothing changes: the modules which use
   the peer today (`utf_baselib_h2profiles2`, `…4`, `…5` and `utf_baselib_h2client13`) are not touched and stay green.
   - **What to answer.** The constructor takes one more, optional argument: a function of a request's method and path,
     which returns an empty 200, a 303 with a `location`, or nothing at all. Over HTTP/2 the peer reads method and path
     from the request's fields, with one `HpackDecoder` for the life of the connection. It writes a 303 by hand, as it
     writes the 200 today: two literals without indexing, `:status` by name index 8 and `location` by 46.
   - **Where a request ends.** Over HTTP/1.1 it reads the body which `Content-Length` announces into the new
     `WireConnection::bodies`, one entry for each head, and keeps what came behind it for the next request.
   - **What it saw, and when.** `waitForRead( count )`, beside `waitForAnswered( )`: signalled once a request has been
     read to its end, before it is answered. `WireConnection::ending` with `waitForEnded( index )` has two values, which
     say whether our side said goodbye and nothing more, because a data file holds them: `close_notify` when
     `net::isCleanEndOfStreamErrorCode( )` says yes to the code with which the last read ended; `none` when it was the
     stream truncation, or when `net::isPeerClosedErrorCode( )` says yes. Ask in this order, since the second function
     says yes to a clean end too. Which of these codes comes depends on the platform and on timing. Any other code fails
     the case. `Http1DriverTlsTestUtils.h:359-407` tells the two apart. The judgement is one function,
     `endingOf( errorCode )`, in `TlsWirePeer.h`, since CS-32 asks the same of another peer.
2. *The readers move into the shared header, as they are:* `openingOf`, `fieldsOf`, `hasField`, `valueOf` and `joined`
   from `TestFidelityReport.h`; the line and section types, `withPortWritten`, `hexOf`, `octetsOf`, `stringCodingAt`,
   `sectionsOf`, `findSection` and `differencesOf` from `TestProfileVectors.h`.
3. *Three helpers become general,* in a commit of its own. Its proof is that `ProfileVectors_*` passes with its data
   files unchanged:
   - `firstHeadersLines( connection )` becomes `headersLinesOf( connection )`, one entry for each `HEADERS` frame. The
     old case takes the first;
   - `vectorFileText( )` is given the comment at the head of the file;
   - the second half of `requireVectors( )`, the pin mode and the comparison, becomes
     `holdToFile( file, text, sections, tail )`.

   What is about a recording, or looks for one `GET` by its path, stays where it is: `vectorsOf`, `browserOf`,
   `statedMismatches`, `besideText`, `http2FieldLines`, `http11FieldLines`. The new cases read a connection's requests
   by their position.
4. *New cases* `ProfileShapes_ChromeTests`, `…Edge…`, `…Firefox…` and `…Safari…`. Each holds what arrives to
   `data/shapes-<family>.txt`. The sessions use strict content encoding, so that `accept-encoding` is there without a
   decoder, and follow redirects, which is off by default. A case runs eight sessions, one after another, each against a
   wire peer of its own: for each protocol one for each of the three request kinds, and one for step 5.

   A session of a kind sends these requests, each after the answer to the one before. At the end the case asserts that
   the peer saw nine requests, and over HTTP/2 that they came on one connection:

   | | Section | Request | Path |
   |---|---|---|---|
   | 1 | `plain` | `GET` | `/<kind>/plain` |
   | 2 | `post-body` | `POST`, 5 octets, `content-type: text/plain` | `/<kind>/post-body` |
   | 3, 4, 5 | `post-empty`, `put-empty`, `patch-empty` | no body | `/<kind>/post-empty`, … |
   | 6 | `cookies` | `GET` with two cookies from the jar, one piece under 20 octets and one over | `/<kind>/cookies` |
   | 7 | `caller-fields` | `GET` with `origin`, `referer`, `authorization` and `x-own: 1` | `/<kind>/caller-fields` |
   | 8 | `redirected-post` | `POST` with a body and `content-language: en`, answered 303 | `/<kind>/redirected-post` |
   | 9 | the same section | the request which follows it, answered 200 | `/<kind>/after` |

   For HTTP/2 a section holds, for each of its requests: the frame's flags and priority, the representation of each
   field, the fields, and each `DATA` frame of the stream by its length and flags. For HTTP/1.1 it holds the head as it
   came, one line for each of its lines but not the empty one at its end, and then `body: ` with the number of octets
   and the octets in hex, which is `body: 0` for none: the writer takes no empty line, and no line break within one.
   `SETTINGS`, its acknowledgement, `WINDOW_UPDATE` and `PING` are left out: where they fall between the requests
   depends on timing.

   A section's name in the file says the protocol and the kind as well, such as `http2.fetch.post-body`, since
   `findSection( )` returns the first one of a name.
5. *The last section, `cancelled`,* one session for each protocol. A `Fetch` to `/cancelled` is not answered; the case
   cancels it on `waitForRead( 1 )`. Over HTTP/2 it then sends `/after` on the same connection, and once that is
   answered writes every frame which came for the cancelled stream, and any `PING` or `GOAWAY`. Over HTTP/1.1 it only
   holds that the connection ends, with a `close_notify` or without one. CS-32 makes that certain, and adds the section.
6. `--output-path` writes the files and fails, as in `ProfileVectors_*`.
7. `refreshing-the-builtin-profiles.md` gains the second set of files. N34 goes with it: the gate it names in its step
   on gcc becomes what `AGENTS.md` names, clang release and gcc debug.

**Traps**
- The connection is reused on purpose, so that the state of the HPACK table shows. Keep the order of the requests fixed,
  and decode every block of a connection, in order: a decoder which skips one reads the next one wrongly.
- Put the two cookies into the jar just before their request and clear the jar after it. The other sections stay
  without.
- Write the peer's port as `{port}`, and no value which changes from run to run.

**How the later change-sets use it.** A change-set whose section says "nothing changes" leaves these files and
`vectors-<family>.txt` untouched. Any other one commits the new files in the same commit as the change and names, in the
message, each line which moved and the source for it. A line which moves without a source stops the work.

**Tests.** The module is the test: it describes what is there, so it is green from the start (§1, "The kinds of test").
To show that it can fail, change one weight in a scratch copy of a data file and run it.

**Existing tests which change:** none in what they assert. `utf_baselib_h2profiles5`'s two headers lose what moves.

**Done when:** the four cases pass twice in a row, and the four modules which use the wire peer today pass unchanged;
the module's size and the reason for it (a profiled TLS session is about 48 MB by itself, as in
`utf_baselib_h2profiles4`) are in its `…Main.cpp`; tier 1 is refreshed.

**Commits:** 1; 2; 3; 4 to 6 with the data; 7; the tier 1 refresh.

**What the implementation found, 2026-12-29.** The first two were otherwise in this work order, which is corrected
above:
- *How a cancelled HTTP/1.1 connection ends is not certain today.* It had said `none`. A `close_notify` went out in 8 of
  400 cancels, when the cancel came before the driver had learned that its write was complete, and in none of 400 when it
  came 50 ms later (`http2-l0-state/logs/cs23/h1-cancel-ending-probe.txt`). A file cannot hold that, so the section
  waits for CS-32, whose fix makes the ending certain. Reverse: CS-32 is dropped, or its fix leaves the ending open.
- *The nine requests over HTTP/1.1 can take more than one connection.* The driver gives a connection up when a response
  is complete while its own write still counts as running (`finishStream( )`). `h01-reuse-verdict-design.md` made that
  rare, and measured and accepted what is left. A peer on loopback is quick enough for it now and then. Nothing of a
  request depends on it, so the case reads the requests in the order of the connections, of which the pool may hold one
  at a time.
- `kinds( )` moved into the shared header with the readers, since both modules need it.

### CS-24 — the HTTP/2 driver: a request is encoded only when a write takes it

**Items:** 22, and with it 25, 12, 4, 3, N5 (its HTTP/2 half), N21 and the strand's half of 21. **Size:** L.
**Shared core:** no. **Depends on:** CS-23.

**Owns:** `http2/Http2ConnectionTask.h`; in `http2/Session.h` the new `isRequestWellFormed( )`, one comment (`:1218`)
and the error without a stream in `feed( )`; the error code in `onMaintenance( )` and one comment in
`httpclient/ConnectionPool.h`; one sentence each in `httpclient/ClientTypes.h` (`body( )`) and
`httpclient/ClientConnection.h` (`provideBody( )`). Tests: the new modules `utf_baselib_h2client16` and
`utf_baselib_h2client17`, and the shared fixture of step 0.

**Read first:** `Http2ConnectionTask.h:370-420` (`Command`, `StreamState`), `:560-1050` (the mailbox and the commands),
`:1230-1330` (closing streams), `:1360-1600` (events), `:1933-2010` (`pumpWrites( )`), `:2370-2410` (the PING deadline),
`:2720-2950` (closing, slots), `:2968-3090` (`onProtocolNegotiated( )`), `:3160-3235` (`onTaskStoppedNothrow( )`);
`http2/Session.h:953-1060` and `:1223-1250`; design §4.5, §5.1, §5.7.

**Today.** `applySubmit( )` hands a request to the engine at once, and the engine encodes its headers there and then. A
cancel which comes before the next write is therefore held back (`isCancelPending`), the write takes the whole request,
and the reset follows it (22). The same early hand-over is why the driver cannot say what was never written (12), and
why it can open more streams than the server allows (21).

**The idea.** The driver keeps an accepted request in its own table without a stream until a write is about to take it.
From then on there are two states and nothing between them:
- *waiting*: `StreamState::streamId` is 0. Nothing was encoded and nothing was sent;
- *open*: the stream exists, and the `produce( )` which follows in the same handler puts its headers into the write
  buffer.

*Where a request is opened.* In four handlers, and nowhere else: `onCommandsPosted( )`, `onRead( )`, `onWrite( )` after
a write which went well, and `onProtocolNegotiated( )`. Each of them empties the mailbox with `applyCommands( )`, opens
what may be opened, and calls `pumpWrites( )`. `pumpWrites( )` itself opens nothing: three timers call it as well
(`:2267`, `:2338`, `:2554`) and do not empty the mailbox, so a cancel could lie in there unread. A request waits only
while a write runs or the server's limit is reached, and from CS-28 on while the connection is being checked, and each
of these ends in one of the four.

*Where the line is.* It is the swap in `takeCommands( )`. A cancel which is in the mailbox by then is applied before
anything is opened, and the server never hears of the request. One which comes later, while the same handler is still at
work, is the cancel of an open request: the server gets the request, and then its reset. That is the most which a
mailbox can promise. Say so in the class note, and lock nothing for it.

**The change**

0. *Commit of its own, no behaviour:* move `HalfClosingPeer`, `BlockedWriteProbeT`, `waitForTaskEnd( )`,
   `describeWrites( )` and their constants from `src/utests/utf_baselib_h2client6/TestHttp2DriverWriteBarrier.h` into
   `src/utests/include/utests/baselib/Http2BlockedWriteTestUtils.h`, as they are, and include it from the old place. The
   new module needs them, and a test header is never included across modules. A second commit adds `StalledPeer` beside
   them: it keeps the small receive buffer of `HalfClosingPeer`, sends its `SETTINGS`, and reads nothing until
   `release( )`. From then on it reads and records every frame, as `WirePeer::serveHttp2( )` does, gives the credit back
   for what it reads, on the stream and on the connection, and answers with a 200 each request which it has read to its
   end. While it is stalled it cannot acknowledge our `SETTINGS`, and the engine gives a server 10 seconds for that: the
   waits before `release( )` stay well below, or the case raises `SessionLimits::settingsTimeoutInSeconds`.
1. `StreamState`: add `http2::SessionRequest request`, `cpp::ScalarTypeIniter< bool > isResponseEnded`, and
   `UploadQueue upload` in place of `std::string pendingUpload`. Remove `isCancelPending`. Add the member
   `std::deque< stream_handle_t > m_waiting`: exactly the handles whose `streamId` is 0, oldest first.
2. `UploadQueue` (a small class above the task, in `bl::tasks::detail`): a `std::deque` of blocks and the offset into
   the first one. Of a block it counts what lies between `offset1( )` and `size( )`. `push( block )` ignores a null or
   empty block; `front( )` gives pointer and size of what is left of the first block; `consume( n )` moves the offset
   and drops a spent block; `size( )` is what is left in all of them. It never copies and never writes to a block: the
   caller's own body block is shared with the request, which may be sent again (3).
3. `applySubmit( )`: keep the refusal when `! canOpenStream( )`. Otherwise put the request, the sink and the body into
   the table with `streamId` 0, push the handle onto `m_waiting`, `cancelIdleTimer( )`, `publishFreeStreamSlots( )`. It
   no longer calls the engine.
4. New `openWaitingStreams( )`, called by the four handlers named above, each time right before `pumpWrites( )`:
   ```cpp
   if( m_isWriteInFlight || base_type::isClosing() || ! m_session ) { return; }   /* as in pumpWrites() */

   bool isAnyClosed = false;

   while( ! m_waiting.empty() )
   {
       if( ! canOpenStream() ) { chkPublishDraining(); failWaitingStreams(); isAnyClosed = true; break; }
       if( m_handles.size() >= peerStreamLimit() ) { break; }       /* they wait here - decision P1 */

       const auto handle = m_waiting.front();
       auto& state = m_streams.find( handle ) -> second;
       /* if not Session::isRequestWellFormed( state.request ): closeStream( handle, invalid_argument, false ), */
       /*     isAnyClosed = true, and go on with the next one */
       /* streamId = m_session -> submitRequest( state.request ), which is not caught here */
       /* then: pop m_waiting, set streamId, m_handles[ streamId ] = handle, drop state.request, pumpBody( handle ) */
   }

   chkPublishDraining();
   publishFreeStreamSlots();

   if( isAnyClosed ) { chkStreamsDrained(); }                       /* step 9: or no idle timer is armed */
   ```
   `m_handles` holds one entry for each open stream, so its size is the number the server counts. `peerStreamLimit( )`
   is `m_session -> peerMaxConcurrentStreams( )` once the server has set a limit, and no limit otherwise.

   *Which failure is the request's.* `submitRequest( )` begins with four checks. Three are about the connection, and
   `canOpenStream( )` has asked them already. The fourth, that there is a method, a scheme and a path, is about the
   request: take it out into a public static predicate, `Session::isRequestWellFormed( )`, which `submitRequest( )` checks
   as well. The driver asks it and catches nothing. What `submitRequest( )` throws after that is a lack of memory or a
   broken invariant, with a stream half opened or a header block which the encoder has committed and nobody has sent. The
   connection is no longer usable: the handler's macro fails it, and every request is answered as at any other end.

   *After a write which the peer's close ended, nothing is opened any more.* `onWrite( )` leaves that ending to the read
   (`:2084-2100`): it clears `m_isWriteInFlight` and pumps nothing. A command which comes before that read would open a
   waiting request onto a dead connection, and it would lose its right to a retry. So this branch sets a new flag,
   `m_isPeerGoneOnWrite`, with which `canOpenStream( )` says no, and calls `publishFreeStreamSlots( )`: the pool must
   not hand out this connection again before the read has ended it.
5. `pumpWrites( )`: right after `produce( )`, set `isHeadersProduced` on every stream whose `streamId` is not 0. That
   replaces `onHeaderBlocksProduced( )`, whose resets go away with `isCancelPending`.
6. `applyCancel( )`: a waiting request is closed at once with `closeStream( handle, operation_aborted, true )`, and then
   `chkStreamsDrained( )` runs. An open one is reset exactly as today.
7. `closeStream( )` also takes the handle out of `m_waiting` when `streamId` is 0.
8. New `failWaitingStreams( )`: closes every waiting request with `connection_aborted`, retryable. Call it in
   `onGoAwayReceived( )` and in `onConnectionErrorEvent( )`, each after `publishState( Draining )` and before the test
   for an empty table, and at the end of `closeSubmissions( )`.
9. New `chkStreamsDrained( )`: what `onStreamClosedEvent( )` does today after closing a stream (`chkArmIdleTimer( )`,
   and `closeGracefully( )` when the table is empty and the state is `Draining`). Call it from there, and from steps 4
   and 6.
10. `pumpBody( )`, `raiseBodyWanted( )` and `applyConsumed( )` return at once for a waiting request.
    `applyProvideBody( )` does not: it stores what it was given. `pumpBody( )` takes at most what is left of the queue's
    first block, and its loop goes round again for the next one. Whether a piece is the last one is judged over the
    whole queue, as it is over the whole string today: `state.uploadEnded && take == state.upload.size( )`. The engine
    joins the pieces into the same frames as before. An end which comes without data only sets `uploadEnded`: the loop
    then sends an empty last frame if nothing is left, and otherwise ends with the last octet.
11. `applyCommands( )` (25): when `applyCommand( )` throws, publish `Draining`, answer the submits which are left in the
    batch as `closeSubmissions( )` answers those in the mailbox, and rethrow. The submit which threw is one of them,
    unless its handle is in `m_streams` already. The exception ends the connection in any case, so nothing goes back
    into the mailbox. Take the loop which answers them out of `closeSubmissions( )` into a function which both call.
12. `closeAllStreamsUnwrittenRetryable( )` (4): a stream whose `isResponseEnded` is set is closed with no error and not
    retryable. Set the flag when the event carries `endStream`, after the sink was told, in all three places: at the end
    of `onHeadersEvent( )`, in its branch for trailers, which returns early, and in `onDataEvent( )`. For an empty final
    `DATA` frame set it before the early return.
13. `onPingDeadline( )` and `chkFinishClose( )` call `closeAllStreamsUnwrittenRetryable( )` (12). `closeAllStreams( )`
    then has no caller: remove it.
14. `submit( )` (N21): mint the handle inside `postCommand( )`'s critical section, so that handles and queue agree as
    the comment at `Http2ConnectionTask.h:3250` says.
15. Comments: the class note on the opening write, `applyCancel( )`'s, `closeAllStreamsUnwrittenRetryable( )`'s, and
    `Http2ConnectionTask.h:1615`, which names `isHeadersProduced` as what holds a cancel back. In `Session.h:1218` say
    that the engine does not order a reset after its stream's own headers and that its caller has to (M20).

**What each ending answers,** once the steps are in. Each request is answered exactly once.

| Ending | A waiting request | An open one whose response is not complete | One whose response is complete |
|---|---|---|---|
| its caller cancels it | `operation_aborted`, at once | reset; `operation_aborted` | the same |
| `GOAWAY` | `connection_aborted`, retryable | above the last id: as the engine says, retryable. Otherwise it goes on | it goes on |
| the server breaks the protocol | `connection_aborted`, retryable | as the engine says, not retryable | the same: a failure |
| the server closes | `connection_aborted`, retryable | `connection_aborted`, not retryable | no error |
| no answer to a `PING` | `timed_out`, retryable | `timed_out`, not retryable | no error |
| the task ends with an error or by a cancel | `connection_aborted`, retryable: `closeSubmissions( )` answers it before the task's code is chosen (`:3209-3215`) | `operation_aborted`, not retryable | no error |

A drain which takes too long has nobody left to answer. It begins with an empty table, or after the engine has closed
every stream.

**Traps**
- The opening write stays one write: `onProtocolNegotiated( )` calls `applyCommands( )`, then opens the first request,
  then calls `pumpWrites( )`, which sends its headers with the preface.
- Tell the driver "the response is complete" from the event it delivered, not from the engine's `messageComplete`. After
  an exception in the middle of `drainSessionEvents( )` the engine can know about data which the sink never got, and a
  cut body would then be reported as a success.
- `publishFreeStreamSlots( )` subtracts `m_streams.size( )`, which now counts waiting requests too. That is wanted.
- A request whose stream the engine closes in a connection error stays a failure, even with a complete response: the
  server broke the protocol. Only the routes of step 12 change.

**Browser profiles:** nothing changes in what is sent. One order changes: when a request is submitted while a write
runs, and the server's `SETTINGS` arrive before that write ends, their acknowledgement now goes out ahead of the request
instead of behind it. The engine keeps both in one queue, in the order in which they came (`Session.h:2540-2565`), and
the request now comes later. The CS-23 guard and `H2Driver_OpeningWriteIsOneWriteTests` must stay as they are.

**Tests.** `utf_baselib_h2client16` holds the first ten and `utf_baselib_h2client17` the rest. Both are over the target
on Windows x86 from the start (§1, "Test modules"), so each `…Main.cpp` says why, as `utf_baselib_httpclient6` does.

| Case | Set-up | Red today because |
|---|---|---|
| `H2Driver_ACancelBeforeTheConnectionIsUpSendsNothingTests` | submit and cancel a `POST` with a body and a `DELETE` without one before the task is scheduled; then a `GET`, which the peer answers | the peer records the cancelled requests; after, the `GET` is on stream 1 and is the only `HEADERS` |
| `H2Driver_ACancelBehindAStalledWriteSendsNothingTests` | `BlockedWriteProbe` and `StalledPeer`: a 1 MB upload stalls the write; submit and cancel a `POST` with a body and a `DELETE`; wait for both sinks and for the slots to come back; only then `release( )`, and send a `GET` | neither sink is told until the write ends (bounded wait). After: both are told while it is stalled, the `GET` is served, and the peer's record holds no frame of the two |
| `H2Driver_ACancelBehindTheMailboxResetsTests` | submit two requests and cancel the first, all before the connection is up. The first one's sink cancels the second from its `onClosed( )`, which runs inside `applyCommands( )`, behind the swap | *a description* of where the line is: the server gets the second one's `HEADERS` and then its reset. Today a held-back cancel tells its sink later, so the case does not arise |
| `H2Driver_AWaitingRequestIsRetryableOnEveryEndingTests` | peer allows one stream; one open, one waiting; then in turn GOAWAY, a malformed frame, an unanswered PING, a peer close | the second one is on the wire in every row, and after all but the GOAWAY it is not retryable |
| `H2Driver_StreamLimitOfThePeerIsKeptTests` | raw peer; limits 1, 0, then raised to 2, then lowered to 1 while three requests are queued; then 20 requests at once against a limit of 2. Submit only after the peer has seen our acknowledgement of the limit which the row is about | more `HEADERS` are open at once than the limit allows |
| `H2Driver_ACommandWhichThrowsLosesNoRequestTests` | a first request whose response is under way; from `onWriteScheduled( )`, on the strand: `consumed( )` on its handle for octets which never came, then two submits. An unknown handle would be passed over in silence | neither of the two sinks is ever closed (bounded wait) |
| `H2Driver_HandlesFollowTheQueueTests` | two threads submit 1,000 requests each before the task is scheduled; the peer records the order | *regression only:* the old order can differ, but not on every run |
| `H2Driver_AMalformedRequestIsNotRetryableTests` | a request with an empty scheme, put into the mailbox by a probe once the connection is up, with an idle timeout of 1 second | the sink reads retryable. The connection has to end by its idle timer, before and after |
| `H2Driver_AnUploadOfSeveralBlocksArrivesWholeTests` | three blocks pushed unasked, each with an `offset1( )` which is not 0, an empty one between them, windows which end inside the second; the end once with the last block and once alone | *a control,* green before and after: the peer records every octet in order, and one `END_STREAM`, on the last frame |
| `HttpClientRequestTask_ATimeoutBehindAStalledWriteSendsNothingTests` | request tasks over the real pool, whose factory makes a `BlockedWriteProbe` against `StalledPeer`. A session cannot do this: it has no way to make the send buffer small. An upload stalls the write, a `POST` with a body and a timeout of 500 ms fails; then `release( )` and a `GET`. Make the `POST` only when the driver offers a second slot, and see that the pool's `dispatched` reads 2 before its time is over: a request which times out in the pool's own queue never gets as far as the write | the peer records the `POST` which had timed out, body and all |
| `H2Driver_ACompleteResponseSurvivesThePeersCloseTests` | a streamed upload which never ends, and a complete 200. Only when the sink has all of it, the peer closes in order, or resets, or stops answering the keepalive's `PING`s, each of which it has answered until then. The response ends in turn with data, with an empty `DATA` frame, with trailers and with its `HEADERS` | closed with `connection_aborted`, and behind the `PING` with `timed_out` |
| `H2Driver_ACutResponseStaysAFailureTests` | the same with half of the declared body | green before and after: the control for the one above |
| `H2Driver_UploadQueueNeverCopiesTests` | pure: two blocks, consumed in steps across the boundary | the class does not exist; it checks pointer identity into the caller's own blocks |

For 3 also record, in the journal and not as an assertion, the time of one 100 MB upload over loopback before and after.

**Existing tests which change,** all in `utf_baselib_h2client2/TestHttp2ConnectionTask.h`, and none in what it asserts:
- `H2Driver_UnwrittenStreamIsRetryableOnPeerCloseTests` still counts two live streams and one `HEADERS`. Its comments
  (`:202-212`, `:1376-1388`) say that the second one sits in the engine's queue. It waits in the driver now;
- `H2Driver_CancelResetsOneStreamOnlyTests` can now meet either route. Let it wait for the peer's record of `/slow`
  before it cancels, so that it goes on testing the reset;
- the comment of `H2Driver_DrainingReserveIsPublishedToThePoolTests` (`:1519`) names `applySubmit( )` as what takes the
  stream's number. That is `openWaitingStreams( )` now.

**Documents:** design §4.5 "Early responses" (add the close), §5.7's last part (the held-back cancel is gone, and why).

**Commits:** step 0, in two; 1 to 10 with 15, but with the upload still in a string (22, N5, 21); 11 (25); 12 (4);
13 (12); then the queue of 2 in the string's place, in 1, 3 and 10 (3); 14 (N21). The tests go with the change they
prove.

**Windows:** owed. 4 and 12 change what a peer's close means for a request.

**What the implementation adds, 2026-12-29.**
- `StalledPeer` is a small class over a new one, `DirectedPeer` (`utests/baselib/Http2DirectedPeer.h`): a raw peer which
  does what its case says, when it says so, and counts open streams as a server does. Its case can change the limit, say
  `GOAWAY`, stop answering `PING`s, close or reset. Later change-sets can use it, with the helpers behind it.
- `openWaitingStreams( )` first caught every exception of a throwing check and answered the request with
  `invalid_argument`, as this work order had it. The maintainer refused that: the check is a predicate now. The rules
  for it are in `AGENTS.md` since (§1), and they changed the rest of the unit's files too. What undoes something when an
  exception passes is a scope guard. A timer of the driver's or the pool's takes only its cancel for one. The cancel
  which has to wake the last read no longer ignores its error code. *(But the failure which it threw was only logged at
  debug level. Since CS-51 of the plan for the branch review, 2027-01-01, the line is at level `error`, and nothing is
  thrown.)* A stream error which names no stream, which only a mistake of our own can cause, is no longer dropped.
- Two older defects of the same file, which the review found, are fixed with it: a cancel of the connection's task could
  get lost behind a completed read, and on a connection error the requests were answered before the state was published.
  The record says more, under finding 4.
- Five more cases than the table has, and new rows in three others: each holds a step whose loss no other case would
  show.
- An upload of 100 MB over loopback took 13 s before and takes 0.3 s at gcc release, 0.8 s at clang debug
  (`http2-l0-state/logs/cs24/`).

### CS-25 — the pool dispatches by the server's own limit, and looks after its waiters

**Items:** 21 (the pool's half, with M08 and the two-stream case), 1, 5, 30, 42, N18, N25 (what it says of the pool),
N26, N33.
**Size:** L. **Shared core:** no. **Depends on:** CS-24.

**Owns:** `httpclient/ConnectionPool.h`, `httpclient/ClientConnection.h`; the publishing half in
`http2/Http2ConnectionTask.h`; the constructor, `applyStart( )` and `cancelStream( )` in
`httpclient/HttpClientRequestTask.h` (30), and there, for the rules on error handling, `applyAcquired( )`,
`runDeferred( )` and `offerToSink( )`; a sentence each in `httpclient/ClientTypes.h` (`canRewind( )` and
`totalTimeout( )`). Tests: `utf_baselib_h2client4` (28.4 MB; it may grow to about 33, then a sibling),
`utf_baselib_h2client17`, `utf_baselib_h2client5`'s one case, and the new module `utf_baselib_httpclient15` with its
shared header (step 0).

**Read first:** `ConnectionPool.h` whole; `ClientConnection.h:340-380`, `:455-480`, `:689-752`;
`HttpClientRequestTask.h:826-915`, `:2144-2175`; `tasks/TaskControlToken.h` and `SimpleTaskControlToken.h`;
`Http2ConnectionTask.h:320-350`, `:2905-2955`; `notes/plans/issues/http2-peer-limit-sentinel-record.md`; design §5.4.

**Today.** The pool works out the server's limit from `freeStreamSlots( )` plus its own count (`learnPeerLimit( )`,
`ConnectionPool.h:1225`). The driver counts a request only once its strand has seen it, so a request on its way is
counted twice. The same guess lets the limit only fall while requests run, and mistakes a limit of 2 for "not known
yet". The other items are separate defects of `examineKey( )` and of the pool's edges.

**The change**

0. *Commit of its own, no behaviour:* the request task's stubs move from
   `src/utests/utf_baselib_httpclient/TestHttpClientRequestTask.h` into the new
   `src/utests/include/utests/baselib/HttpClientRequestTaskTestUtils.h`, as they are: `ProbeConnectionT`, `ProbePoolT`,
   `makeRequest( )`, `makeKey( )`, `runTask( )`, `messageOf( )`, `requireSucceeded( )`, `requireTrue( )` and the wait
   constant. `utf_baselib_httpclient` is full (37.2 MB), so `utf_baselib_httpclient15` is made here for the new cases of
   this change-set, of CS-28, CS-31 and CS-33.
1. **The limit is stated, not worked out (21).** In `ClientConnection.h`, beside `ConnectionOpeningSource`, add an
   interface which the pool finds with `om::tryQI`:
   ```cpp
   class ConnectionStreamLimitSource : public om::Object
   {
       BL_DECLARE_INTERFACE( ConnectionStreamLimitSource )
   public:
       /* how many requests the server lets this connection carry at once; LIMIT_UNKNOWN until it has said. */
       /* A limit as large as that is stated one lower, which only a 32-bit build can meet */
       virtual std::size_t streamLimit() const NOEXCEPT = 0;
   };
   ```
   `LIMIT_UNKNOWN` is `std::numeric_limits< std::size_t >::max( )`. Zero is a limit like any other. It is safe from any
   thread at any time, like `freeStreamSlots( )`. It needs a `BL_IID_DECLARE` with an id of its own at the head of the
   file, and a line in the driver's query table (`Http2ConnectionTask.h:297-301`), as `ConnectionOpeningSource` has.
2. **The HTTP/2 driver implements it** from one more atomic, written in `publishFreeStreamSlots( )` beside the slots:
   the server's number, `ASSUMED_MAX_CONCURRENT_STREAMS` for a server which has spoken and set none, `LIMIT_UNKNOWN`
   before that and while there is no session. A server may state 2^32 - 1, which is `LIMIT_UNKNOWN` itself on a 32-bit
   build, so the driver never states more than `LIMIT_UNKNOWN - 1`. The number must also be written when the function
   takes its early return, so compute it first. The HTTP/1.1 driver does not implement the interface.
3. **The pool uses only that.** `Entry` gets `om::ObjPtrCopyable< ConnectionStreamLimitSource > limitSource`, set where
   the entry's connection is set: in `startConnection( )` from the task, and in `refreshEntry( )` from an adopted
   driver. `capacityOf( )` becomes: no source, 1; `LIMIT_UNKNOWN`, `UNCONFIRMED_MAX_CONCURRENT_STREAMS`; otherwise the
   smaller of the limit and `maxStreamsPerConnection`. `learnPeerLimit( )`, `markPeerLimitKnown( )` and
   `Entry::peerLimit` go. `isPeerLimitKnown` had a second use, "a response completed here" (`ConnectionPool.h:1549`,
   `:2657`): keep that as `hasServed`. `findDispatchable( )` goes on asking for `freeStreamSlots( ) > 0`: that is how a
   driver says "nothing now".
4. **An idle connection makes room (1).** Split `canStartConnection( )` in two: whether the key may have another
   connection, and whether the total has room. When only the total stands in the way, `evictIdleConnection( )` looks
   through all keys for an entry which is ready, not retired and holds no slot, takes the one used longest ago, forgets
   it (`forgetConnection( )`, erase, lower the total) and lets the start go on. "Used" is a counter which the pool
   raises when an entry becomes ready, which is once, and when a slot comes back, never a clock. An entry whose key has
   waiters of its own is never taken: they are about to use it, or they wait for its check (CS-28) or for a limit of 0
   to rise. That also keeps two keys from taking the last connection from each other in turn.
5. **One connection for each waiter, not more (5).** Start only while fewer entries of the key are free and still being
   set up (not ready, not retired, no slot in use) than requests wait for it. An entry which a request rides already
   does not count, since it takes no other one before it is ready. If it did, several requests at once to a server
   which speaks HTTP/1.1 only would open their connections partly one after another, where today all are opened at
   once.
6. **A waiter which is over leaves the queue (30).** `examineKey( )` first answers and removes every waiter which is
   over, wherever it stands in the queue. The check at the head goes. A waiter is over when
   - its deadline has passed: it gets the `TimeoutException`, as today;
   - its request was cancelled: it gets `operation_aborted`, as at the pool's disposal, but with a text of its own: that
     of `makeAbortedException( )` says that the pool was disposed. For this `acquire( )` takes one more argument,
     `SAA_in_opt const om::ObjPtrCopyable< tasks::TaskControlToken >& controlToken = nullptr`, and keeps it in the
     `Waiter`.

   *What the token promises.* The pool asks `isCanceled( )` under its lock, and the function is virtual, so a program's
   own token can come in. The comment at `acquire( )` asks of it what `state( )` and `freeStreamSlots( )` promise: it
   reads an atomic, takes no lock and calls nothing back. The same goes for its destructor, since the pool may hold the
   last reference to it. `SimpleTaskControlTokenImpl` does just that.

   *Nobody tells the pool* that a request was cancelled. The request task marks the token when it takes the cancel out
   of its own mailbox, and the pool sees that on its next pass. While a request waits, the passes are planned at most
   250 ms apart. Both run on the thread pool and can come late when it is busy, so this is no promise of a time (P13).

   *The request task* makes a `SimpleTaskControlTokenImpl` in its constructor, gives it to `acquire( )`, and calls
   `requestCancel( )` on it in `cancelStream( )` when it has no connection yet. That covers the caller's cancel and the
   total timeout, the only timer which runs by then. Since the token is there from the beginning, a cancel which comes
   ahead of the start marks it as well. No case is made of that here: from CS-31, step 4, on such a request does not ask
   the pool at all, and the case is there. The contract stays as it is: each `acquire( )` is answered exactly once. If
   the pool has just handed out a connection, the task gives the slot back, as `applyAcquired( )` does today.
7. **`canRewind( )` once, before the lock (42).** `Waiter` gets `isReplayable`, filled in `acquire( )` before the lock
   is taken; `findDispatchable( )` reads it. `ClientTypes.h` says of `canRewind( )` that it is called on the thread
   which makes the request or replays it, and must not block.

   Nothing else reads the waiter's copy of the request (`ConnectionPool.h:1761`), so the copy goes, and with it the
   sentence on it in the comment at `Waiter`. Otherwise the pool could destroy a caller's body source under its lock.
   With the library's own request task that does not happen, because the callback holds the request too.
8. **No timeout means none (N18).** `acquire( )` takes the pool's default only for a special duration, as
   `HttpClientRequestTaskT::effectiveTimeout( )` does; one which is zero or negative gives the waiter no deadline. In
   `HttpClientRequestTaskT::applyStart( )` a request without a total timeout gets a zero for the pool, so that the pool
   does not put its 30 minutes back. This step must not land without step 6: the 30 minutes are what bounds a cancelled
   waiter today.
9. **The factory's two edges (N26).** When it is back, `startConnection( )` takes the lock, and the first line which
   fits decides:
   - *the pool was disposed, or a tick has retired the entry meanwhile:* cancel the attempt, and nothing else. That tick
     has reported the failure and forgotten the entry, so do not put the connection into `m_byConnection` either;
   - *the factory threw, or `establishBy` has passed,* whatever the connection says of itself: a failed attempt. Cancel
     the task if there is one. Keep the reason on the entry (`startFailure`: the exception, or the one for an
     establishment which took too long), set `isRetired` and `hasUnreportedFailure`, and let `examineKey( )` decide who
     is charged, as for any other failed attempt; `refreshEntry( )` reports `startFailure` first. One which took too
     long counts in `establishmentTimeouts` and `connectionsRetired`, as when a tick gives it up.
     `markAttemptFailed( )` goes. The key starts nothing more until the next maintenance tick
     (`KeyState::isStartHeld`, cleared in `onMaintenance( )`): without that an uncharged failure would start again at
     once, on the same stack;
   - *otherwise* as today, but call `examineAll( )` first, and put the task on the schedule only behind it, if the entry
     is still not retired. Today it goes there first, and `runActions( )` schedules before it cancels: a connection
     which came too late is started, and cancelled after that.
10. **Disposal reaches the adopted driver (N33).** The sweep in `disposeInternal( )` also takes the task of
    `driverConnection`. Rewrite the last part of the comment there, which describes this as open.
11. Rewrite the class note "THE PEER'S CONCURRENCY LIMIT" to say what is true now in about ten lines, and the comments
    at `UNCONFIRMED_MAX_CONCURRENT_STREAMS` in both files and at `freeStreamSlots( )`: nothing is inferred from them any
    more.

**Traps**
- Rule L4 stands: under the pool's lock nothing is called which can call back. `streamLimit( )` and `isCanceled( )` are
  atomic loads, and the query for the first is made once for each connection, not in every pass.
- `evictIdleConnection( )` erases from another key's vector while `examineAll( )` walks the map of keys. That is safe
  for the map, but only while no one is iterating that vector: call it from the waiter loop, never from the loop over
  entries.
- An evicted entry must leave the total before the placeholder is counted.
- A connection which the driver marks suspect in CS-28 reports no free slot. Nothing is to be written for it here. With
  one connection for each HTTP/2 key, the default, `canStartConnection( )` says no, and the waiters wait for the check.
  Where a program allows more, another one is started, which is right too.
- Five stubs in the tests implement `ConnectionPool`, and each has to take the new argument of `acquire( )`:
  `utf_baselib_httpclient/TestClientContracts.h:685`, `ProbePoolT` (step 0),
  `utf_baselib_httpclient8/TestHttp1DriverTlsTruncation.h:163`,
  `utf_baselib_h2client11/TestNegotiatedPublication.h:627` and `utf_baselib_h2client13/TestConnectionOpening.h:938`.
  Callers need no change.

**Browser profiles:** nothing in what a connection sends. More requests run side by side on one connection after a
server raises its limit, as in a browser.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `H2Pool_DispatchesByTheStatedLimitTests` (h2client4) | a stub with a settable limit whose free slots do not move. The first request goes out while the connection is silent, and then the stub states 2, 3 or 100. On a connection which has stated its limit while it was idle: 3, raised to 100 with three requests out; and 100, lowered to 2 with one out. As controls 0 and 1 in the first set-up, and each limit in the second without a change. Retries 0; a body which cannot rewind | the pool takes the free slots plus its own count for the limit: it hands out 3, 4 and 101, stays at 3 after the raise, and hands out 3 after the lowering |
| `H2Pool_ABusyClientStaysUnderTheLimitTests` (h2client17) | real driver, and a peer which allows 2. One `acquire( )` is answered while the connection is silent; its callback keeps the connection and submits nothing until it is told. When the peer has seen our acknowledgement of its `SETTINGS`, 19 more of the same kind. Once more with a limit of 2^32 - 1 | the driver offers two slots, and the pool adds the one which is out: `slotsInUse( )` reads 3 and `waiterCount( )` 17. After: 2 and 18, then all 20 are served. With the large limit it is 20 and 0 on both sides, a control, but for a 32-bit build, where today's sum overflows. The wire itself is right since CS-24, and has its case there |
| `H2Pool_AnIdleConnectionMakesRoomTests` (h2client4) | total of 2; two idle keys, used in a known order; a third key asks. Then again with both busy; and with a total of 1 and one key, whose waiter stands behind a limit of 0 | no third connection is ever started. In the last two set-ups none may be, before and after |
| `H2Pool_ACancelledWaiterLeavesTheQueueTests` (h2client4) | a server which allows 0; three requests without a timeout, the middle one with a body source which notes its own end, and with a callback which holds another object of that kind. The case lets the request go, and then cancels its token | the pool holds the source for as long as the request waits, and the interface has no token. After: the source is gone once `acquire( )` has returned; the answer is `operation_aborted`, and the other two still wait. Then the callback's object goes too: wait for its end, since the thread which made the call can hold it a little longer |
| `H2Pool_ACancelWhichMeetsTheDispatchTests` (h2client4) | 1,000 rounds: one thread raises the limit, another cancels the token | *regression only:* one answer for each `acquire( )`, and `slotsInUse( )` 0 at the end |
| `HttpClientRequestTask_AWaitingRequestIsWithdrawnTests` (httpclient15) | a stub pool which keeps the token and does not answer; a cancel, once the pool was asked; and the total timeout, the only one which runs while a request waits. Then the late answer with a connection | the token does not exist; after, it reads cancelled, and the slot comes back once |
| `H2Pool_OneWaiterStartsOneConnectionTests` (h2client4) | HTTP/1.1 stubs, `ridePreface` off; the first is busy, the second stays `Connecting` for several passes, and one request waits | every pass starts another: the factory is called six times in all, not twice |
| `H2Pool_SeveralRequestsOpenConnectionsSideBySideTests` (h2client4) | HTTP/1.1 stubs, `ridePreface` on; the first is busy, and every other one stays `Connecting`; five requests which can be sent again, one after another | *a control,* green before and after: the factory has been called six times in all, and each of the five has a connection of its own, before any of these is ready |
| `H2Pool_AnExpiredWaiterLeavesAtOnceTests` (h2client4) | first, a waiter with a long deadline at the head and one with a short one behind it, and no connection for either; then, by itself, a waiter which asks for no timeout, under a pool whose default is 300 ms | the short one is not answered when its time is over. The other is failed by the pool's default; after, it still waits |
| `H2Pool_CanRewindIsAskedOnceTests` (h2client4) | a stub which stays `Connecting`, `ridePreface` on, and a source which counts the calls and says no; wait until the stub's `state( )` was read in several more passes | it is asked again in every pass |
| `H2Pool_AFactoryWhichReturnsLateTests` (h2client4) | the factory comes back after the establishment bound; no retries, or the tick would call the factory a second time while the first call is still out. *a:* behind a tick, once `establishmentTimeouts` reads 1. *b:* ahead of any tick: it runs on the case's own thread, and that blocks every thread of the pool which runs the maintenance timer (`ThreadPoolId::GeneralPurpose`). *c:* as *b*, with a stub which says `Ready` at once | *a:* the connection is scheduled, and nobody ever cancels it. *b:* it is scheduled, and cancelled after that. *c:* it is used. After: each is cancelled, none is ever scheduled, and `establishmentTimeouts` reads 1 in each |
| `H2Pool_AFactoryWhichThrowsChargesNobodyWithALiveSiblingTests` (h2client4) | HTTP/1.1, one busy, retries 0, the factory throws for the second | the waiter is failed although the live connection can serve it |
| `H2Pool_AFallbackDriverWaitsForItsRequestTests` (h2client4) | a total of 1; a request rides a task which then falls back to HTTP/1.1, and another key waits for room. The request gives the task back, as bounced and as refused, and asks again; once it does not come back, and a derived pool lets the time pass | *red against steps 1 to 11 as they stand, green before them:* the other key gets the connection in between |
| `H2Pool_AnUnchargedFailureWaitsForTheTickTests` (h2client4) | HTTP/1.1, one busy, and every further connection is closed at the pool's first look | the pool starts one after another on the same stack, until that overflows |
| `H2Pool_DisposalReachesAnAdoptedDriverTests` (h2client4) | a derived pool collects a batch which adopts a driver, and runs it only when `dispose( )` has made its sweep. Until then a second stub, whose task ends only when the case says so and not by a cancel, keeps `dispose( )` in its flush | disposal waits for the driver's own end (bounded wait) |

**Existing tests which change,** in `utf_baselib_h2client4` unless named. `StubConnectionTaskT` implements the new
interface: its constructor and `setReady( n )` state the limit `n` as well, and a new `setSilent( )` keeps it unknown.
- `H2Pool_AssumedLimitIsNotDispatchedAgainstTests`: silent first, then `setReady( 3U )` in place of `2U`.
- `H2Pool_PeerLimitLearnedFromACompletedResponseTests`: a completed response no longer proves anything about the limit.
  It becomes `H2Pool_ASilentConnectionCarriesOneRequestAtATimeTests`, with the numbers it has.
- `H2Pool_PeerLimitIsTakenFreshOnceItIsKnownTests` asserted 251, the defect itself. It becomes 250.
- `H2Pool_PolicyDefaultsTests`: its `static_assert` on the two constants stays, its reason changes
  (`TestConnectionPool.h:1964-1976`).
- The comments which name `isPeerLimitKnown` or "the peer's limit known" say `hasServed`: `TestConnectionPool.h:2587`,
  `TestConnectionPoolRetiredEntry.h:48`, `:282`.
- `utf_baselib_h2client5`'s case keeps its numbers. Its notes on what the pool infers go
  (`TestConnectionPoolConcurrency.h:47-92`, `:122-134`, `:593-612`).
- The five stubs of the pool (Traps).

No other case counts connections in a way which moves: the session cases which read `connectionsCreated` make their
requests one after another, or fail each attempt.

**Documents:** design §5.4 (dispatch, "never over-dispatch", the knobs' list, how a cancelled request leaves the queue,
N25's points on M29 and D05), the sentinel record (closed: the cost it accepts is gone), `ConnectionPool.h:348` (ORIGIN
frames are not parsed, N25), and in the record the choice on 30 in its §6: what reversed it, dated.

**Commits:** 0; 2 with its interface; 3; 4; 5; 6 with 8; 7; 9; 10; 11.

**Windows:** the row with a limit of 2^32 - 1 proves its point on `win-x86` only.

**What the implementation adds, 2026-12-29.**
- `H2Pool_ABusyClientStaysUnderTheLimitTests` is in `utf_baselib_h2client17`, since `utf_baselib_h2client16` is at
  39.4 MB. `utf_baselib_h2client17` is at 38.0 MB with it. CS-27 looks at that before it adds its case there.
- The second half of step 8 was planned for the session's `startHop( )`. In the request task it holds for a program which
  uses that without a session as well, and CS-31 wants it there anyway.
- Cases more than the table has, in `utf_baselib_httpclient15`:
  `HttpClientRequestTask_ARequestWithoutATimeoutSaysSoToThePoolTests` holds the point above, and
  `HttpClientRequestTask_OnlyARequestAtFaultSparesTheConnectionTests` the change below.
- The rules on error handling (§1) changed three places in `HttpClientRequestTask.h`. A `submit( )` which throws spares
  the connection only for the two types with which a driver blames the request, `ArgumentException` and
  `NotSupportedException`; after any other exception the pool gives the connection no more requests. A second failure
  behind the one a request fails with goes to the log. And a sink which throws is noted by a scope guard.
- A pass is as cheap as before, although it does more under the pool's lock. It looks for an idle connection once, and not
  for each key which waits. And it looks through a whole queue at most every 10 ms, since each `acquire( )` is a pass; a
  request which comes to the head is looked at in any case, so that none which is over gets a connection.
- *Left as it is:* a connection which is still being set up, and which nobody waits for any more, keeps its place until
  the establishment bound, 120 s at most. Step 4 gives up only a ready one. To take one which is on its way means to
  know that no bounced request is coming back for it, which is where the point on ALPN below went wrong. What would
  reverse it: a program whose cancelled requests keep a full pool busy with connections of this kind.
- An evicted connection counts in `connectionsRetired`, and a request which was cancelled in no number of the pool's: it
  is no failure of the pool.
- *A full pool and servers which speak HTTP/1.1 behind ALPN.* The request which rides the preface is bounced by the
  fallback and comes back through a fresh `acquire( )`. In between, the new driver is ready, holds no slot, and its key
  has no waiter, so step 4 gave it up, and the request rode and was bounced again until its attempts were spent. With
  300 servers and the default 64 connections, 270 to 295 of 300 requests failed, and none before. The pool now keeps
  such a driver for its request (`Entry::keptUntil`). And a request which reaches the task just after the fallback, and
  is refused there, no longer costs the driver (`isFallenBackTask( )`), which was so before.
- A failed attempt which nobody is charged for waits for the tick, whatever failed, and not only a factory (step 9).
- A `submit( )` which throws is the request's own failure. Otherwise a session which sends an idempotent request again
  after a lost connection would do so here, and the exception would be gone without a trace.
- The comments which counted three attempts of an establishment where four are made say four (D05).

### CS-26 — the HTTP/2 engine: flow control, HPACK and its limits

**Items:** 13, 17, 26, 27, 16 (the PING limit), N8 (its HTTP/2 half), N9, N10, N11, N29, and the first point of N25.
**Size:** M. **Shared core:** no. **Depends on:** CS-23.

**Owns:** `http2/Session.h`, `http2/FlowControlWindow.h`, `http2/HpackEncoder.h`, `http2/Http2Profile.h`,
`http2/Globals.h`, the new `http/TrailerFields.h`; one new property of an HTTP/2 profile, in all the places which §1
lists for one. Tests: `utf_baselib_h2core2` (24.0 MB). `utf_baselib_h2core` is at 35.4 MB and takes no new case.

**Read first:** `Session.h:470-640`, `:838-905`, `:1287-1410`, `:1770-1840`, `:2694-2715`, `:2730-2950`, `:2996-3290`,
`:3410-3520`; `FlowControlWindow.h` whole; `HpackEncoder.h` whole; RFC 9113 §4.3.1, §6.5.3, §6.8, §6.9.2; RFC 7541 §4.2,
§7.1.3.

**The change**

1. **An error text is built only for an error (17).** `FlowControlWindowT::setSizeChecked( )` takes `const char* cause`
   in place of a finished `std::string`, and builds `cause + " would drive " + where( ) + " past 2^31-1"` where it
   throws. Both callers pass a literal. The texts stay as they are.
2. **A window change looks at the credit owed (26).** `applyLocalInitialWindowSize( )` calls
   `flushStreamWindowUpdate( id, context, false )` for each stream after it has moved that stream's window.
   `shouldSendWindowUpdate( )` already says yes for an empty or negative window with credit pending.
3. **A small table is announced once the server needs it (27).** `HpackEncoderT` remembers what the server's decoder
   holds, in `m_announcedCapacity`: 4,096 at first.
   - *It moves only when a block has announced a size.* In `encode( )`, behind the transaction's `commit( )`
     (`HpackEncoder.h:212`): when `m_sizeUpdatePending` is set, take `m_pendingFinal` over and clear the flag; otherwise
     touch neither. An ordinary block announces nothing, and `m_pendingFinal` is 0 until the first update. The first
     request usually goes out before the server's `SETTINGS`: if it wrote that 0, the step below would never announce
     anything. A block which is rolled back has announced nothing either.
   - `setDynamicTableCapacity( capacity, peerMaximum )` returns early only when the capacity is unchanged **and**
     `m_announcedCapacity <= peerMaximum`. `peerMaximum` defaults to "no maximum known", so direct users are unaffected.
     `applyPeerSettings( )` passes the server's value.

   Correct the comment at `Session.h:560-572`, which says that a smaller table needs no announcement.
4. **Credentials stay out of the tables (13).** `Http2Profile.h` gets
   ```cpp
   enum class HpackSensitiveFields : std::uint8_t
   {
       NeverIndex,                 /* authorization and cookie always go out never-indexed - the default */
       NeverIndexShortCookies,     /* authorization always, a cookie or a piece of one under 20 octets */
       IndexAsAnyOther,            /* no field is treated differently */
   };
   ```
   and the member `hpackSensitiveFields`. The session's constructor hands it to `HpackEncoder::Policy`, and
   `encodeOneField( )` asks it, by lower-case name and by the value it is given, which is one piece when cookies are
   split. The encoder's own default stays `IndexAsAnyOther`, so who uses it alone sees no change.

   What decides, in this order: the field's own mark `neverIndexed( )`, or this policy, makes a never-indexed literal,
   also where a table holds the field whole; after that the general policy, which uses a whole match by its index. CS-35
   puts a rule for the pseudo-headers between the two.

   The built-in documents say `IndexAsAnyOther` for Chrome, Edge and Safari, which is what they send today, and
   `NeverIndexShortCookies` for Firefox. The property is optional in a JSON profile; without it the profile stays as it
   is today, `IndexAsAnyOther`. The note in each document that the "HPACK representation is not sourced"
   (`builtin_profiles.py:249-251`) then names what is, for Firefox.
5. **PING has a limit of its own (16).** Split `maxInboundPingAndSettingsPerSecond` into `maxInboundSettingsPerSecond`,
   100 as today, and `maxInboundPingsPerSecond`, 10,000, each with its own count and one-second window. Acknowledgements
   count as today, each to its own kind. 10,000 PINGs are 170 KB a second each way; what a server which does not read
   our answers can pile up is bounded by the control queue already.
6. **A clock set back starts a new second (N29):** also when `m_now` is before the window's start.
7. **Closed streams age without a timer (N10):** `feed( )` calls `forgetClosedStreamsOlderThan( now )` once, before it
   parses. It only looks at the oldest entry when nothing has expired.
8. **A later error is still announced (N11).** `queueGoAway( )` sends a second GOAWAY when the first one said `NO_ERROR`
   and this one does not. Its last stream id is never higher than the first one's.
9. **The decoded header limit is the larger one after the acknowledgement too (N25):**
   `m_localMaxHeaderListSize = max( value, m_limits.maxDecodedHeaderListSize )`. A profile which states a small list no
   longer lowers the limit. A caller who wants a lower one sets it in `SessionLimits`.
10. **A status below 100 is malformed (N8)**, as "`:status` is below 100 (RFC 9110 15)". One from 600 to 999 still
    reaches the caller, as the number it is: RFC 9110 §15 has a client treat it like a 5xx, and any caller which asks
    for success does. CS-31 says so at `ClientResponse::status( )`, with its other comments in that file.
11. **Trailers and `te` (N9).** `isForbiddenTrailerField( )` moves out of `Http1Codec.h` into `http/TrailerFields.h`, as
    it is. In a trailer section
    - `content-length` makes the message malformed, like any other broken rule of `judgeHeaderBlock( )`;
    - `transfer-encoding`, which is on the list too, does so already in any section, and so does a `te` with another
      value than `trailers` (`validateFields( )`, RFC 9113 §8.2.2). That stays;
    - the other names of the list, `te: trailers` among them, are left out of the event in `deliverHeaderBlock( )`,
      after the block was judged whole.

    In a response's header section `te` is refused, whatever its value: only a request may carry it.

**Traps**
- Step 2 runs inside `feed( )`. `checkControlQueueBound( )` may throw there, and `feed( )` already turns that into a
  connection error. Do not catch it.
- With two size changes before a block the smallest goes out first, as today. The new rule only adds a reason to start.
- Step 4 changes what a session **without** a profile sends. That is wanted.
- `Http2Profile` gains a field: the case which counts the struct's fields
  (`SessionProfileRegistry_EveryLayerFieldMakesANewEntryTests`) fails until its number is moved by hand, and passes then
  even if `canonicalTextOf( )` was forgotten. Add the variation beside it, which does not.
- Decision C stays: a field value with a space at either end is refused. `Session_MessageValidationTests` holds that.

**Browser profiles:** Firefox sends `Authorization`, and a cookie piece under 20 octets, as never-indexed literals. That
is the browser's own behaviour (the record's §7, seen in a real one). Chrome, Edge and Safari send what they send today.
The CS-23 guard changes for Firefox alone, in the representation of exactly those fields.

**Tests, all pure, in `utf_baselib_h2core2`**

| Case | Set-up | Red today because |
|---|---|---|
| `FlowControl_AWindowChangeBuildsNoTextTests` | 100 streams, one SETTINGS with 1,000 window entries; octets allocated around one `feed( )` (`AllocationCounter.cpp`) | about 100,000 texts are built |
| `Session_CreditOwedSurvivesAWindowChangeTests` | window 1,024; 1,024 octets arrive and are consumed ahead of the acknowledgement; again with 2,000, so that the window goes negative | no `WINDOW_UPDATE` is ever produced |
| `Session_ASmallTableIsAnnouncedWhenTheServerNeedsItTests` | table 1,024. First an ordinary request, as the one which goes out with the preface; then the server lowers to 2,048; two more requests; then it raises to 8,192, and lowers twice. Our decoder reads each block | the block behind the first lowering has no size update. After, it begins with one for 1,024, and the next one has none |
| `HpackEncoder_CredentialsAreNeverIndexedTests` | the three policies; `authorization`, a long and a short cookie, whole and in pieces; and a value which the table holds already, put there under another policy | they are inserted into the table, and the last one goes out by its index |
| `Session_PingAndSettingsAreCountedApartTests` | a session of its own for each row: 101 PINGs, 101 SETTINGS and 10,001 PINGs, each in one second; and a clock set back: 60 SETTINGS, then the clock an hour earlier, then 60 more, one second apart. Call `produce( )` after every 1,000 PINGs: the control queue holds 64 KiB, about 3,800 of our answers | the 101st PING ends the connection, in the row with 10,001 too, where only the last one may. Behind the clock all 120 SETTINGS are counted into one second, which ends it. 101 SETTINGS are a control: they end it on both sides |
| `Session_ClosedStreamsAgeWithoutATimerTests` | close a stream by `END_STREAM` on both sides, feed a `DATA` frame for it 31 seconds later, and never call `onTimer( )` | the stream is still remembered, so the frame is a connection error, `STREAM_CLOSED`. After, it is ignored, as for any forgotten stream |
| `Session_ALaterErrorIsAnnouncedTests` | `goAway( )`, then a malformed frame | one GOAWAY only |
| `Session_TheHeaderLimitIsTheLargerOneTests` | a profile which advertises 16,384 | 65,536 before the acknowledgement, 16,384 after |
| `Session_StatusAndTrailerRulesTests` | a session of its own for each row: `:status` 000, 099, 100, 600 and 999; trailers with `content-length`, with `set-cookie` beside `grpc-status`, and with each other name of the list; a response with `te: trailers`, and a request which carries it | 000 and 099 are accepted, and so is the response's `te`. The trailers are delivered, `te: trailers` among them, but for `transfer-encoding`: that one is refused today as well, a control. So are 100, 600, 999 and the request's `te` |

**Existing tests which change**
- `utf_baselib_h2core/TestSession.h`:
  - `Session_LocalSettingsTakeEffectOnAckTests` (`:1376-1398`) expects a limit of 200 after the acknowledgement. It is
    65,536 now, and its comment says why;
  - `Session_MessageValidationTests` (`:2039-2067`, `:2069-2100`) accepts a response with `te: trailers`, in two
    spellings. Both are malformed now. The block after them, with other values, stays;
  - `Session_LimitsTests`: three uses of the split limit (`:3066`, `:3159`, `:3188`). The last block counts the
    `SETTINGS` of `settle( )` into the budget of the PINGs, and its comment says so: that is over. The block at `:3234`
    relies on a stated list size of 80 taking effect: set `limits.maxDecodedHeaderListSize` to 80 as well.
- `utf_baselib_h2core/TestHttp2Globals.h:277`: the constant.
- `utf_baselib_h2profiles2/TestSessionProfileRegistry.h:278`: nine fields become ten, with a variation in the list.
- `utf_baselib_h2profiles5/TestFidelityReport.h:386`: one more line in `ruleHttp2Knobs( )`.
- `utf_baselib_h2profiles5`'s `vectors-firefox.txt` stays: its requests carry no credential.

`Session_DecodedHeaderListBoundTests`, `Session_PushPromiseAndPingTests` (the peer's table size) and the encoder's own
cases in `TestHpack.h` were read and stay as they are.

**Documents:** design §4.2 (the policy, the limit), §4.4, §4.6 (two rows in place of one), §6.4; `l7-e` profile notes
for Firefox's list of deviations.

**Commits:** 1; 2; 3; 4 with the generated documents; 5 with 6; 7; 8; 9; 10; 11.

**Windows:** not owed beyond the ordinary matrix.

**What the implementation adds, 2026-12-30.**
- The gate is the whole library, and not only the modules with the client: `http/TrailerFields.h` and
  `data/models/HttpClientProfiles.h` are outside `http2/` and `httpclient/`, and the maintainer's rule for the gate goes
  by that.
- A second GOAWAY's last stream is held to the first one's in a server's session as well, where it can matter: a client's
  is 0 each time.
- The count of a second begins with the first frame of its kind, and no longer with the session.
- The case-insensitive `te: Trailers` is held for a request now, in `Session_StatusAndTrailerRulesTests`: the block of
  `Session_MessageValidationTests` which held it was about a response.
- `shapes-firefox.txt` changes in exactly the lines on `authorization` and on the short cookie, and in the table indexes
  behind them, which move because the two no longer take a place. The other three families' files are the same.
- By the rules on error handling, `logOnce( )` in `FidelityReport.h` records a failure whole (§1). That it does not fail
  the request is the report's design. `FidelityReport_AFailureIsLoggedWholeAndFailsNobodyTests` (`utf_baselib_h2profiles`,
  28.2 MB with it) holds both, over a stub of a report.

### CS-27 — a timer which was met or armed again does nothing late

**Items:** 29, for the connect timer, the TLS timer and the server's receive timer. **Size:** S. **Shared core:** yes
(`tasks/TcpSslBaseTasks.h`): its own gated change-set. **Depends on:** nothing. CS-28 and CS-31 use its new type.

**Owns:** the new `tasks/TimerArming.h`; the timer parts of `tasks/TcpSslBaseTasks.h`,
`httpclient/ClientConnectionTaskBase.h` and `httpserver/HttpServer.h` (the receive task). Tests: `utf_baselib_http2`
(30.5 MB), `utf_baselib_h2client17` and the new module `utf_baselib_http4`.

**Read first:** the record's 29 and its reversal condition in §6; `TcpSslBaseTasks.h:100-175`, `:385-415`, `:553-630`;
`ClientConnectionTaskBase.h:525-600`, `:675-700`, `:868-895`; `Http2ConnectionTask.h:2105-2135`; `HttpServer.h:60-185`.

**Today.** Cancelling a timer, or arming it again, does not recall a handler which is already queued. That handler
carries no error, finds the task `Running`, and cancels it. So a TLS shutdown which has just begun, a connection which
has just been established, or a server's read which has just been started again can be ended by a deadline which was
met.

**The change**

1. `TimerArming`: a 32-bit count with `arm( )`, which raises it and returns it, `retire( )`, which raises it,
   `current( )`, which returns it and by which a test's probe learns the number of an armed timer, and
   `isCurrent( number )`. It is not thread safe and says so: its owner uses it where it already serializes the timer.
2. In each of the three classes: a `TimerArming` beside the timer; the handler is bound with `arm( )`'s number and
   returns at once when that is no longer current; every place which cancels the timer calls `retire( )`.

   | Timer | Armed in | Cancelled in |
   |---|---|---|
   | TLS | `scheduleProtocolTimer( )` | `onTaskStoppedNothrow( )` |
   | connect | `armConnectDeadline( )` | `cancelConnectDeadline( )` |
   | server's receive | `scheduleTimer( )` | `onTaskStoppedNothrow( )` |

   The check comes first in the handler, under the task lock it takes already. All of these places hold that lock, by
   reading on 2026-12-28; check it again for any which was added since.

   Returning at once is right in these three, because none of them is a counted operation: they take the task lock
   themselves and are not one of the task's handler macros. The deadline of a `PING` is one, and CS-28 says what that
   changes.
3. *The connect deadline ends with its attempt.* A handshake which fails can start the whole transaction again
   (`TcpBaseTasks.h:1609-1622`), and today the first attempt's deadline runs on until the second one has connected. So
   `ClientConnectionTaskBase` overrides `scheduleTaskFinishContinuation( )`: it calls `cancelConnectDeadline( )` and
   then the base. That function runs under the task lock whenever an attempt or the task ends. A TLS shutdown which
   follows has a timer of its own.

**Decided while planning.** The record suggests asking whether the deadline still lies ahead. A number is as small and
does not ask the clock: these timers run on the wall clock, and if it is set back between the expiry and its handler,
the deadline looks ahead although it has passed, and the timer is lost. Reverse: nothing foreseen.

**Not in it:** both drivers' idle timers check that the connection is idle; the pool's timer only looks again. *Corrected
2026-12-30:* the server's send timer was named here too, as one whose task is over when the write ends. That is so over
cleartext only (see below).

**Browser profiles:** nothing is sent differently, except that a `close_notify` which such a timer cut off now goes out.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `TimerArming_OnlyTheLastOneCountsTests` (http2) | pure | the class does not exist |
| `TcpSslTask_ALateHandshakeExpiryLeavesTheShutdownAloneTests` (http2) | a derived task arms the timer twice, as the handshake and then the shutdown do, and calls the handler with the first number, then the second | with a number which nobody looks at the first call cancels the task. The second has to, before and after |
| `H2Driver_ALateConnectExpiryIsIgnoredTests` (h2client17) | over cleartext; a probe calls the handler with the old number once the preface is away; the connection then serves a request. On a connection of its own the probe arms the deadline again and calls `scheduleTaskFinishContinuation( )`, both under the task lock, as the end of an attempt does | the first connection is cancelled; on the other one the new number still counts behind that call |
| `HttpServer_ALateReceiveExpiryIsIgnoredTests` (http4) | the same with a task derived from the receive task, which the case makes and runs by itself over a connected socket: the server's connection makes a type of its own, which no test can replace. Give it a timeout of a minute, since by default it has none and arms nothing. The late expiry has the number of the first read and comes when the second one has begun | the task is cancelled |

**Existing tests which change:** none. No test overrides or calls one of the three handlers.

**Documents:** design §5.7, one sentence.

**Commits:** 1; one for each timer.

**Windows:** not owed beyond the ordinary matrix. **Gate:** three parts, each gated by itself: 1 with the TLS timer, the
whole suite, since 52 modules include `TcpSslBaseTasks.h`; the connect timer, the modules of the driver; the server's
timer, those of `HttpServer.h`.

**What the implementation adds, 2026-12-30.**
- One commit and one gate, the whole library, as for every change-set since the work started.
- By the rules on error handling (§1), the handlers of the three timers, and that of the server's send timer beside
  them, name `operation_aborted` as the end they expect and throw on any other code, as the pool's timer does. They
  took every code for a cancel before. *Since CS-50 of the plan for the branch review (2027-01-01)* one function does it
  for all, `tasks::isTimerExpired( )`. In these handlers, which are `BL_NOEXCEPT` blocks, such a code ends the process.
  That is on purpose (D3 of `issues/http2-branch-review-2026-12-31-record.md`).
- `chainCancelReason( )` says why its last handler is empty. The exception which its comment makes, a cancel during the
  TLS shutdown of a task which failed by itself, is gone for the connect deadline with step 3. The pool's bound can
  still come there.
- *The server's send timer has the gap over TLS,* found in the review. The send task goes on with the stream's shutdown
  while it is still running, and the timer of the write stayed armed, though the client had the response. With the
  defaults, 60 seconds for both, it came before the shutdown's own, ended the task as cancelled, and the log said that
  the client had not accepted the response. It ends with the write now, as the connect deadline does with its attempt:
  `HttpServer_TheResponsesDeadlineEndsWithTheWriteTests` (http4).
- `utf_baselib_http4` has no `devenv7_only`: nothing in it needs one. It is 27.3 MB, `utf_baselib_http2` 30.8 MB and
  `utf_baselib_h2client17` 38.1 MB, all at clang debug (a64).

### CS-28 — a connection which has gone silent is checked, and not used meanwhile

**Items:** 2, and 29 for the deadline of a PING. **Size:** M. **Shared core:** no.
**Depends on:** CS-24, CS-25, CS-26, CS-27.

**Owns:** the keepalive part and `canOpenStream( )` in `http2/Http2ConnectionTask.h`; `cancelStream( )` and
`applyStopped( )` in `httpclient/HttpClientRequestTask.h`; one new property of an HTTP/2 profile, in all the places
which §1 lists for one; a sentence in `httpclient/ClientConnection.h` (`cancel( )`). Tests: the new modules
`utf_baselib_h2client19` and `utf_baselib_httpclient14`, which is the session's; `utf_baselib_httpclient15`.

**Read first:** `Http2ConnectionTask.h:178-188`, `:2255-2470`, `:2905-2955`; `HttpClientRequestTask.h:1808-1860`,
`:2145-2175`; `Session.h:2565-2600`; the record's 2, 29 and §7.

**The change**

1. **The request task says why.** For an `Expired` event `cancelStream( )` passes `eh::errc::timed_out` instead of
   `operation_aborted`. `ClientConnection::cancel( )` documents it: a timeout tells the connection that it may be dead.
   The HTTP/1.1 driver hands this code to the sink, as it hands on the other, and does nothing else with it: every
   cancel ends its connection.
2. **The driver knows whether it heard anything since.** It counts successful reads (`m_reads`, in `onRead( )`). Each
   stream keeps in `readsSeen` the count at the moment its headers were first produced, and again each time an event is
   delivered to it. CS-24, step 5 passes over every open stream after every `produce( )`: write `readsSeen` there only
   where `isHeadersProduced` turns true. If it were written each time, a write for another stream would make a
   connection look silent which has spoken since the request went out.
3. **The check.** There are three states, and an ordinary keepalive is not a check:

   | The connection | `m_isPingOutstanding` | `m_isSuspect` | A new request |
   |---|---|---|---|
   | nothing is out | no | no | goes out |
   | a keepalive `PING` is out | yes | no | goes out |
   | it is being checked | yes | yes | waits |

   In `applyCancel( )`, for an open stream, when the code is `timed_out`, `readsSeen == m_reads` and `m_isSuspect` is
   not set yet, do what the profile's `Http2Profile::livenessCheck` says:
   - `CountingPing`, the default: set `m_isSuspect`, publish no free slot, reset the stream as usual, and `sendPing( )`
     with the counter which the keepalive uses. If a keepalive `PING` is out already, that one becomes the check: no
     second one is sent, and its deadline does not move;
   - `ZeroPing`: the same with eight zero octets;
   - `NoPing`: give the connection up, whether a keepalive `PING` is out or not. Publish `Draining`, call
     `failWaitingStreams( )`, and only then reset the stream. Whatever is still open goes on to its end, and
     `chkStreamsDrained( )` closes the connection with the last one, which may be the very stream that was reset.
     `m_isSuspect` stays unset: nothing would ever clear it. The pool sees `Draining` and opens another connection.

   `canOpenStream( )` also answers no once the published state is `Draining` or `Closed`. Without that a request which
   the pool sent on its way before it saw the state would be accepted and never opened. With it the request comes back
   retryable, as from any connection which is on its way out.

   While `m_isSuspect` is set, `publishFreeStreamSlots( )` stores 0 and `openWaitingStreams( )` returns at once: a
   request which has not been sent stays retryable. If `keepAlivePingReplyTimeout` is switched off, there is no deadline
   and therefore no `PING` check, also when a keepalive `PING` is out: the stream is reset, and nothing else happens.
   `NoPing` waits for no answer, so it gives the connection up with that timeout or without it. A waiting request starts
   no check either: nothing of it was sent, so its timeout says nothing about the server.
4. **One PING at a time, and any read ends the check.**
   - `sendPing( )` is what `onKeepAlive( )` does today, with a new flag `m_isPingOutstanding`: it returns at once when
     that is set, and sets it otherwise. So a second timeout within the same silence moves no deadline, and neither
     does a keepalive whose handler was queued when the check began: `onKeepAlive( )` calls `sendPing( )` too, and has
     nothing else to do. The deadline runs from the moment the PING is queued, also when a write is stalled.
   - New `endLivenessCheck( )`: when a PING is outstanding, cancel its deadline and retire the number (step 5), clear
     `m_isPingOutstanding` and `m_isSuspect`, publish the slots, and arm the keepalive, once. A successful read calls it
     first of all, whatever it brought. `onPingAcknowledged( )` calls it too, and finds nothing left to do.
   - `onPingDeadline( )` therefore runs only when nothing at all was read since the PING, and closes the connection.

   The two flags are cleared together, here and nowhere else. If a read cleared `m_isSuspect` alone, the next timeout
   would set it again, `sendPing( )` would return since the old PING is still out, and the old deadline would find that
   something was read and go home: the connection would stay suspect for good, without a slot and without a check.

   So a server which is busy with a large upload, and whose answer waits behind it, is not taken for a dead one. And a
   server which speaks once and then falls silent gets a new PING, with a deadline of its own.
5. **A late deadline (29).** The deadline's handler is bound with a number from a `TimerArming` (CS-27).
   `cancelPingDeadline( )`, `cancelKeepAliveTimers( )` and `cancelTimers( )` retire it: all three cancel that timer
   today. An expiry which was queued before the answer came then does nothing. This handler is a counted operation, so
   it must not return early: put the question into the condition which stands there,
   `if( ! ec && m_pingArming.isCurrent( number ) && ! base_type::isClosing( ) )`, and let `BL_TASKS_HANDLER_END_MULTIOP`
   complete the operation in any case.

   The keepalive's own timer gets a `TimerArming` in the same way: `chkArmKeepAlive( )` arms it, `onKeepAlive( )` asks
   it, and `cancelKeepAliveTimers( )` retires it. Otherwise a handler which was queued before a check, and runs when
   that is over, would send a `PING` at once although the interval has just begun anew.
6. **The profiles.** Chrome and Edge say `CountingPing`, Firefox `ZeroPing`, Safari `NoPing`. The JSON property is
   optional; without it a profile counts up, which is what a keepalive under it does today.
7. A comment at `keepAliveInterval`: this check needs no keepalive, and sends nothing until a request has timed out.

**Decided while planning; what would reverse each**
- *The check looks at what came since the stream's last event* (step 2). The record has it look at what came since the
  request was sent. A server which sends the head and half of the body and then goes silent would escape that. Reverse:
  a server which is slow within a response and does not answer a PING.
- *The octets of an answer are not compared with those of the PING.* The comment at `onPingAcknowledged( )` gives the
  reason: the question is only whether the other side is alive. Firefox's PING is all zeros anyway. Reverse: a second
  use of the PING, such as measuring a round trip.

**Traps**
- Publish "no slot", or `Draining`, before the stream is reset. The sink's `onClosed( )` gives the place back to the
  pool, which looks at the connection in the same breath.
- A caller's own cancel never starts a check.
- Requests which run on the suspect connection are left alone. If the PING goes unanswered they fail as they do today,
  and the waiting ones come back retryable (CS-24, step 13).

**Browser profiles:** after a request has timed out on a connection which said nothing since, a PING goes out: a counter
under Chrome and Edge, zeros under Firefox, both as those browsers send it (the record's §7). Under Safari nothing is
sent. Nothing changes otherwise, so the CS-23 files stay.

**Tests**

| Case (h2client19 unless named) | Set-up | Red today because |
|---|---|---|
| `H2Driver_ATimeoutOnASilentConnectionIsCheckedTests` | the peer answers one request and then says nothing; cancel the second with `timed_out` | no PING arrives, and the connection keeps offering slots |
| `H2Driver_AnAnswerEndsTheCheckTests` | the same, but the peer answers the PING; a waiting request then goes out. Once more with a `WINDOW_UPDATE` in place of the answer: the connection must outlive the deadline | no check at all |
| `H2Driver_NoCheckWhenTheConnectionSpokeTests` | a frame for another stream arrives after the request was sent; also a plain `operation_aborted`, and the timeout of a waiting request | green before and after: the control |
| `H2Driver_AResponseWhichStopsHalfwayIsCheckedTests` | head and half of the body, then silence and a timeout | no check at all |
| `H2Driver_ASecondTimeoutMovesNoDeadlineTests` | reply timeout 500 ms. The peer answers one request, two more go out, and from then on it is silent. Both have to be out by then, since none is opened during a check. One times out, and the other one after the first PING was seen. Once more with `onKeepAlive( )` in place of the second timeout: a probe begins an operation and posts it, with the current number, while the check runs | *new:* one PING, and the end after its deadline |
| `H2Driver_ATimeoutTurnsAKeepaliveIntoACheckTests` | the keepalive is on, and the peer answers no PING. A request goes out while a keepalive PING is out already, and times out ahead of that PING's deadline | the connection goes on offering slots until the deadline. After, it offers none from the timeout on. On both sides the request does go out, the peer sees one PING, and the connection ends by that one's deadline |
| `H2Driver_ACheckWhichEndedCanBeginAgainTests` | a request times out; the peer sends a `WINDOW_UPDATE`; a request which goes out after that times out too, ahead of the first PING's deadline; then nothing more comes | *new:* the connection offers slots in between, a second PING goes out, and the connection ends by the second one's deadline and not by the first one's |
| `H2Driver_ALateDeadlineIsIgnoredTests` | a probe begins an operation and posts `onPingDeadline( )` with no error and the old number to the strand, after the acknowledgement was applied; then the connection serves a request and closes. On a connection of its own the same with `onKeepAlive( )` | the first connection is closed, and on the other one the peer sees a `PING` at once |
| `H2Driver_TheCheckFollowsTheProfileTests` | the three settings; the peer records the PING's octets, or a GOAWAY | *new:* the property does not exist |
| `H2Driver_WithoutAPingTheConnectionIsGivenUpTests` | `NoPing`, in three rows: another stream is open, it is served to its end and then the GOAWAY comes; the timed-out stream was the last one, and the connection closes at once; a request which was submitted after the state became `Draining` | *new.* In the last row the request must come back, retryable |
| `HttpClientRequestTask_ATimeoutNamesItselfTests` (httpclient15) | stub connection; each timeout kind, two of which the case has to switch on (§1); then a caller's cancel as a control | every code is `operation_aborted` |
| `ClientSession_ASilentConnectionIsReplacedTests` (httpclient14) | the record's own scenario: the peer goes silent, five requests in a row with a timeout of 1 s, and a reply timeout of 300 ms; once more with `NoPing` | the peer sees one connection; after, the second or third request is served on another |

**Existing tests which change**
- `H2Driver_KeepAliveAndIdleCloseTests` and `H2Driver_KeepAlivePingDeadlineTests` stay as they are: the peer of the
  second one says nothing at all after its opening.
- `ProbeConnectionT` ignores the code of a `cancel( )` today. It keeps it for the new case (`cancelCode( )`); its trace
  stays `cancel:42`, which other cases wait for.
- `TestSessionProfileRegistry.h:278` (the count of fields, and a variation) and `TestFidelityReport.h:386` (one line),
  as in CS-26.

**Documents:** design §5.7 (the PING row: when it is sent, and what counts as an answer), §6.4.

**Commits:** 1; 2 to 4 with 7, for `CountingPing` alone; 5; 6 with the other two settings and the generated documents.

**Windows:** not owed beyond the ordinary matrix.

**What the implementation adds, 2026-12-30.**
- The gate is the whole library, for the reason which CS-26 gives: `data/models/HttpClientProfiles.h` has the new property.
- Three cases more than the table has, each for a step which no other one held: the waiting requests are answered when
  the connection is given up (`H2Driver_WhatWaitsBehindAStuckWriteGoesBackTests`), no `PING` goes out behind our own
  `GOAWAY` (`H2Driver_NoPingGoesOutBehindOurGoAwayTests`), and a graceful close retires the `PING`'s deadline
  (`H2Driver_ALateDeadlineSparesAGracefulCloseTests`).
- *What P14 costs.* A total timeout which cuts a response that is still coming in starts a check too, since nothing can
  have come behind its last event. That is one `PING`, and one pass of the pool for the next request. Under `NoPing` a
  live connection is replaced. It stays: the record's rule, "since the request was sent", would let the next request run
  into a connection which died within a response, and a request is worth more than a handshake. Reverse for `NoPing`: a
  program under Safari's profile which lets many downloads run into their timeout.
- `onPingAcknowledged( )` is gone. Step 4 has it call `endLivenessCheck( )` and find nothing left to do, since the read
  which brought the answer has called it already.
- `sendPing( )` asks itself whether the connection is closing, since the reset ahead of it can end the last stream of a
  connection which is on its way out.
- A generated document says for Safari that no source tells whether it sends a `PING`: one more of its deviations.
- `DirectedPeer` closes its acceptor once it has its connection, and takes a port to listen on. So a second peer can
  stand where the first one has gone silent, which the case in `utf_baselib_httpclient14` needs.
- `utf_baselib_h2client19` is 37.2 MB at clang debug (a64) and `utf_baselib_httpclient15` 28.5 MB.
  `utf_baselib_httpclient14` is 42.3 MB with one case, over the target: a session names both drivers, the pool and the
  request task, and a split would pay for them twice. Its main file says so.

### CS-29 — which peer a certificate is asked for

**Items:** 16 (the trailing dot), N28 (the certificate check, and the helper which CS-31 uses). **Size:** S.
**Shared core:** yes, in two parts, each gated by itself: *a,* the check (`crypto/TlsPeerVerification.h`), steps 1 and
2; *b,* the server name (`tasks/TcpSslBaseTasks.h`), step 3. **Depends on:** CS-23, for the peer of the case over TLS.

**Owns:** the new `core/HostSpelling.h`; `certificateMatchesPeerName( )`; `configureClientStream( )` in
`tasks/TcpSslBaseTasks.h` and its two callers. Tests: `utf_baselib_http2` (30.5 MB); the case over TLS in
`utf_baselib_h2profiles6`, which has the wire peer and a session over TLS already.

**Read first:** `TlsPeerVerification.h:40-165`; `TcpSslBaseTasks.h:233-280`; `TcpSslStrandedStreams.h:100-195`;
`ClientSession.h:3015-3045`; RFC 6066 §3; the manual page of `inet_aton`.

**The change**

1. `net::ipv4SpellingOf( const char* begin, const char* end ) NOEXCEPT`, pure and without an allocation, in
   `core/HostSpelling.h`. A host which is made of numbers alone is an IPv4 address or nothing. Made of numbers alone
   means that every label is a number: decimal digits, or `0x` in either case with hexadecimal digits behind it. One
   dot at the end is passed over. The function answers
   - `None`: not made of numbers alone, such as `node.1`, `1e100.net`, `1..2`, `.` and an empty text;
   - `Plain`: four decimal numbers up to 255, no zero ahead of any of them, and no dot at the end: `10.0.0.1`;
   - `Unusual`: every other one. The C library's resolver reads most of these as an address, such as `127.1`,
     `0x7f000001`, `010.0.0.1`, `16909060` and `1.2.3`. It hands the others to the DNS, `10.08.0.1`, `127.0.0.1.` and
     `256.1.1.1` among them, and some servers answer the first two with an address as well.

   No public name is lost: no top-level domain is made of digits alone (RFC 3696 §2). Reverse: a private network which
   has such a name. Beside it `net::isUnusualIPv4Spelling( const std::string& )`, for CS-31.
2. `certificateMatchesPeerName( )`, in this order. "The rest" is the name without one trailing dot, as a range into the
   same string, so that the function stays `NOEXCEPT` without a copy:
   - a zero octet anywhere in the name, or an empty rest: no match;
   - the name is an unusual spelling (`010.0.0.1`, `127.1.`, `10.0.0.1.`): no match. OpenSSL 3.0 and older read
     `010.0.0.1` as 10.0.0.1, while the connection went to 8.0.0.1;
   - the address check on the whole name, as today;
   - the name check on the rest: `X509_check_host( )` takes a length.
3. `configureClientStream( hostName, isNameSentAsWritten )`:
   - when the rest is empty, for an IPv6 address, and for a host which step 1 does not call `None`, no server name is
     sent. Today only an address which is written plainly is left out, and `10.0.0.1.` goes out;
   - otherwise the rest goes out, as RFC 6066 §3 asks, or the name as it was written when the flag is set. The stranded
     policy passes `nullptr != m_clientContext`: a context of its own means a browser profile, and Chromium sends the
     name as it is.

**Traps**
- Only one dot. The rest of `example.com..` is `example.com.`, which is no host name: the check must go on refusing it.
- `Host`, `:authority`, the pool's key and the cookie jar keep the dot: a browser sends the host as it was written.
- The new address rule applies to the legacy client too, whose URLs nobody checks. That is wanted (N28).
- Do not put the helper into `core/NetUtils.h`, which 69 modules include.

**Browser profiles:** nothing is sent differently. The certificate check sends nothing.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `HostSpelling_IPv4Tests` (http2) | pure: every example of step 1, and `0`, `00`, `255` and `256` in each of the four places | the function does not exist |
| `TlsPeerVerification_NamesWhichMatchNothingTests` (http2) | certificates made in the case (`addSubjectAltName( )` is there), one for `example.com` and one for the address 10.0.0.1. No match: `example.com` with one zero octet as its last, `10.0.0.1` with a zero octet and an `x` behind it, `010.0.0.1`. A match: `example.com.` and `EXAMPLE.com.`. As controls, which match nothing on either side: `example.com` with a zero octet and an `x`, `127.1.`, `10.0.0.1.`, `.`, `example.com..` | OpenSSL takes one zero octet at the end for the end of the name, and the address check reads up to the first one: both match. The two with a dot do not. `010.0.0.1` is red with OpenSSL 3.0 and older only: say so in the case |
| `TcpSslTask_WhichServerNameIsSentTests` (http2) | a derived task calls `configureClientStream( )` and reads `SSL_get_servername( )` from its own stream: `example.com.`, `.`, `10.0.0.1.`, `127.1`, with and without the flag | all four go out as they are written. `example.com.` with the flag is a control: there it has to |
| `ClientSession_ATrailingDotIsServedTests` (h2profiles6) | `https://localhost./` against the wire peer, which gets a `serverName` in its record, read from `SSL_get_servername( )` after the handshake: `localhost` without a profile, `localhost.` with one | the certificate is refused |

The last case needs a resolver which knows `localhost.`, as this host's does. Where there is none, it says so and
passes: ask the resolver first.

**Existing tests which change:** none. No case has a name with a trailing dot; the names in `TestTlsPeerVerification.h`
and `utf_baselib_http/TestTlsHandshakeVerification.h` were read.

**Documents:** design §3 (the server name and the check), the class note of `TlsPeerVerification`.

**Commits:** 1 with 2; 3.

**Windows:** the resolver there reads the same spellings; add `127.1` to the matrix run. **Gate:** the whole suite, for
each of the two parts.

**What the implementation adds, 2026-12-30.**
- One commit and one gate, the whole library, in place of the two parts.
- `127.1` no longer matches a certificate whose DNS name is `127.1`, nor `10.0.0.1.` one whose DNS name is `10.0.0.1`.
  The second would have become possible with step 2, which leaves the dot out of the comparison. Both are rows of
  `TlsPeerVerification_NamesWhichMatchNothingTests`. The rule of step 2 for unusual spellings themselves can be red with
  OpenSSL 3.0 and older only, as the table says: a later one reads none of them.
- The check decides itself whether a name is an address (`net::isAddressLiteral( )`), in place of step 2's "the address
  check on the whole name, as today". The review found that OpenSSL up to 1.1.1l takes `10.0.0.1.example.com` for
  10.0.0.1, so that this host matched the certificate of that address, and its own did not. That is the OpenSSL of
  devenv2 to devenv5; it was measured with a 1.1.1k, devenv5's version. The server name follows the same rule. So an
  IPv6 address with a dot behind it is not sent either, and does not match a DNS name of the same text.
- A name which begins with a dot matches nothing. OpenSSL takes it for a pattern, and `.com` matched the certificate of
  `www.example.com`.
- An empty host stays OpenSSL's error. The resolver takes it for this machine, and a connection would go there.
- `utf_baselib_http2` is 31.0 MB at clang debug (a64) and `utf_baselib_h2profiles6` 50.5 MB, over the target from its
  first case, for the reason in its main file.

### CS-30 — what a request says is decided by one rule on both protocols

**Items:** 24, 10 (sessions without a profile), 11, 14, 18, N1, and the client's two parts of 7. **Size:** M.
**Shared core:** no. **Depends on:** CS-23, CS-24 (same file), CS-42a (without it, no test under a locale which groups
digits gets a connection).

**Owns:** `http/RequestFields.h`, `httpclient/RedirectPolicy.h`; `buildRequestHeaders( )`, `prepareRequest( )` and
`chkPrepareNextHop( )` in `httpclient/ClientSession.h`; `serializeRequestHead( )` in `httpclient/Http1ConnectionTask.h`;
`hostHeaderValue( )` in `httpclient/Http1Codec.h`; `normalizeHeaders( )` and `toSessionRequest( )` in
`http2/Http2ConnectionTask.h`; one text and one name in `httpclient/impersonation/FidelityReport.h` (step 5). Tests:
`utf_baselib_httpclient11` (31.6 MB) for the pure rules and the HTTP/1.1 wire, `utf_baselib_h2client16` for HTTP/2,
`utf_baselib_httpclient14` for the session.

**Read first:** `RequestFields.h` whole; `ClientSession.h:835-975`, `:1060-1160`, `:1530-1585`, `:1986-2070`;
`Http1ConnectionTask.h:520-615`; `Http2ConnectionTask.h:3430-3625`; design §5.5, §5.6, §6.5.

**The change**

1. `RequestFields::requestAuthority( url )` (18): the host, in brackets when it is an IP literal, and the port only when
   the URL carries one which is not its scheme's default. `Http1RequestSerializer::hostHeaderValue( )` returns it, and
   `toSessionRequest( )` uses it for `:authority` in place of `url.authority( )`. `net::Uri::authority( )` stays as it
   is, because `toString( )` needs the port as written.
2. `RequestFields::setBodyFields( request, headers )` (7, 10), called by both drivers in place of their two copies. The
   length first:

   | The request | What goes out |
   |---|---|
   | a buffered body | one field with its size, by `set( "Content-Length", std::to_string( size ) )`: in the place of the caller's first one, in place of all of them |
   | a streamed body | the caller's field, as today: how long it is, only the caller can know. More than one is refused with an `ArgumentException` |
   | no body, `POST`, `PUT` or `PATCH`, and the field is there with the value `0` | one field, `0` |
   | no body, anything else | none |

   HTTP/2 lower-cases the name when it encodes it, so one spelling serves both.

   Then `Expect`, whatever it says: it goes from a request without content, whoever gave it, the caller or a profile.
   Without content means no body, or one of size 0. RFC 9110 §10.1.1 forbids `100-continue` there, which is the only
   expectation it knows. Dropping any other one as well is this client's own rule.
3. `prepareRequest( )` (10): when no header profile has an entry for the request's kind, as in a session without one, a
   request with `POST`, `PUT` or `PATCH` and no body gets `Content-Length: 0`, by `set( )`: also when the caller wrote
   another number, which step 2 would only remove. When there is such an entry nothing is added here; CS-35 adds what
   each browser sends. The drivers never add it by themselves: they do not know whether a profile shapes the request.
4. `chkRequestMethod( )` (14) also refuses the method `CONNECT`, compared exactly, with a `NotSupportedException` which
   says that proxies are configured on the session. Both drivers call it already. `tasks/TcpTunnelStage.h` writes its
   own request line and does not.
5. `serializeRequestHead( )` (N1): when the caller gave no `Host`, put it first instead of last. Build the list as
   `Host`, then the caller's fields; `HeaderList` needs no new member. A `Host` which a profile or the caller placed
   keeps its place. The fidelity report says of a profile without a mark for it that "Host goes last, where the driver
   adds it" (`FidelityReport.h:1547`). It goes first now, and the fact `isHostAppended` becomes `isHostPutByTheDriver`.
6. `buildRequestHeaders( )` (24):
   - the caller's cookies are all its `Cookie` fields joined with `; `, before the merge with the jar;
   - where a profile places a field which the caller also gave, every value of the caller goes to that place, in the
     caller's order, one field each. `Host` needs no rule of its own: two of them now reach the drivers, which refuse
     them.
7. `RedirectPolicy::dropContentHeaders( headers )` (11): removes `Content-Encoding`, `Content-Language`,
   `Content-Location`, `Content-Type`, `Content-Length`, `Digest`, `Last-Modified` and `Expect` (RFC 9110 §15.4). It is
   called twice:
   - `chkPrepareNextHop( )` calls it for the caller's fields where it drops the body, and sets `m_isContentDropped`.
     Nothing clears that: the hops behind it, and their retries, have no body either;
   - `prepareRequest( )` calls it again when the flag is set, behind the merge with the profile. A program's profile may
     have a default for one of these fields, and the merge would bring it back.

   A direct request keeps such a default, with or without a body: a profile says what is sent, and none of the four
   built-in ones has one.

**Traps**
- `accept-encoding` stays the session's alone under a profile, whatever the caller gave (CS-15). Step 6 does not touch
  it.
- `fidelityFacts( )` reads the same rules as `buildRequestHeaders( )`. Its results must not change here, but for the
  name in step 5.
- An empty body block which is not null is a body of size 0 and keeps sending the zero, for any method.
- A header profile which a program built itself counts as a profile in step 3.

**Browser profiles:** 11 and 18 bring a session closer to the browser: the Fetch standard drops the same content fields,
and the URL standard leaves a default port out. 10 adds nothing under a profile. 24 changes only what a caller repeats.
N1 does not apply, because every built-in profile places `host` itself. In the files of CS-23 only the section
`redirected-post` changes: the content fields go. That a default port goes is held by the pure case below and by a row
of `utf_baselib_h2client8`: no test's peer listens on such a port.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `RequestFields_AuthorityLeavesOutADefaultPortTests` (httpclient11) | pure: `https://h:443/`, `http://h:80/`, `https://h:8443/`, `https://[::1]:443/` | the function does not exist; `hostHeaderValue( )` gives `h:443` |
| `RequestFields_ContentLengthFollowsTheBodyTests` (httpclient11) | pure: each row of step 2, under a global locale whose `numpunct` groups digits, set and restored in the case; `Expect` with a body, with an empty one and without | the function does not exist. The drivers' own copies write `12,345`, remove a zero, let two lengths of a streamed body through, and leave every `Expect` |
| `Http1Driver_HostGoesFirstTests` (httpclient11) | the driver against a peer which records the head | `Host` is last |
| `RequestFields_ConnectIsRefusedTests` (httpclient11), and one row each through both drivers | pure, then `submit( )` | accepted |
| `H2Driver_LocaleDoesNotReachTheRequestTests` (h2client16) | the same locale, a body of 12,345 octets | the peer sees `12,345` |
| `ClientSession_RepeatedCallerFieldsAllGoOutTests` (httpclient14) | two `Cookie`, with and without a header profile; two `X-A` under one which names `x-a`; two `Host` under one which has a mark for it. As controls two `X-A` and two `Host` without a profile | only the first `Cookie` and the first `X-A` go out, and the two `Host` as one. After, the two `Host` are refused. Without a profile both `X-A` go out and two `Host` are refused, on both sides |
| `ClientSession_ABodilessPostSaysItsLengthTests` (httpclient14) | `POST`, `PUT` and `PATCH` without a body, over both protocols, and a `POST` whose caller wrote `Content-Length: 5`; `DELETE` and `GET` as controls | the first four have no such field. After, each says `0` |
| `RedirectPolicy_ARewriteDropsTheContentFieldsTests` (httpclient14) | 303 to a `POST` with all eight fields; count what arrives with the `GET` | seven: the driver takes `Content-Length` away already. Once step 2 is in there are six, since that takes `Expect` |
| `ClientSession_ARewriteDropsAProfilesContentFieldsTooTests` (httpclient14) | HTTP/2, and a program's profile with a `Content-Type` default; 303 to a `POST`, then a second redirect, whose request the peer refuses once with `REFUSED_STREAM`, so that it is tried again; and a direct `GET` as a control | the field goes out with every `GET`. After, only with the direct one |

**Existing tests which change**
- `utf_baselib_httpclient11/TestRequestFields.h`, `Http1Driver_AnAgreeingHostGoesOutAsTheUrlsAuthorityTests`: the row
  `http://example.com:80/spelled` (`:804`) sends `example.com` without the port, and the row without a `Host` (`:807`)
  sends the names in the order `Host|Accept|X-After|`. So does its comment (`:770`).
- `utf_baselib_h2client8/TestHttp2RequestBoundary.h:573`, in `H2Driver_HostFieldIsParsedAsAnAuthorityTests`:
  `https://example.com:443/p` has the `:authority` `example.com`.
- `utf_baselib_h2profiles2/TestSessionHeaderWire.h:203-209`: the driver's `Host` comes first, and the comment of the
  case says so (`:109-112`).
- `utf_baselib_h2profiles5/TestFidelityReport.h:111-116`: the report's text of step 5.

Read, and stay: both rows for `hostHeaderValue( )` in `utf_baselib_httpclient/TestHttp1Codec.h:1262-1277` (add one with
a default port written out); item 5 of `H2Driver_RequestHeadersAreNormalizedTests`, whose removed length is `4`;
`ClientSession_CrossOriginRedirectDropsCredentialsTests`; `SimpleHttp2_TypesOverHttp1Tests`.

**Documents:** design §5.5 (Host, the zero), §5.6 (the content fields), §6.5 (repeated fields).

**Commits:** 1; 2 with 3; 4; 5; 6; 7.

**Windows:** not owed beyond the ordinary matrix.

**What the implementation adds, 2026-12-30.**
- The gate is the whole library, since `http/RequestFields.h` is outside `http2/` and `httpclient/`.
- `setBodyFields( request, headers )` of step 2 is `setContentFields( method, content, bufferedSize, headers )`. The
  header is in `http/`, which does not know `ClientRequest`, so the driver says which of the three kinds of body it has.
- `dropContentHeaders( )` is called once, behind the merge with the profile, and not in `chkPrepareNextHop( )` as well
  (step 7). The flag alone does it: with the first call or without it the same fields go out.
- `H2Driver_LocaleDoesNotReachTheRequestTests` is in `utf_baselib_h2client8`, which reads the header block that a request
  becomes. `utf_baselib_h2client16` is at 40.1 MB.
- `ClientSession_ABodilessPostSaysItsLengthTests` has rows for a streamed body, without a length of the caller's and
  with one, for the caller's zero under a profile, and for a profile which has nothing for the request's kind.
- `RedirectPolicy_ARewriteDropsTheContentFieldsTests` has a 307 as its control: no other case follows one.
- A profile built in code can name a field twice. The caller's values go to its first place only (step 6).
- One more existing case changes: `Http1Driver_TeGoesOutOnlyBesideAConnectionFieldNamingItTests` (httpclient11) had
  `Host` last in each row.
- In the files of CS-23 the request behind each `redirected-post` loses its `content-language`, and nothing else moves
  but the index of that field.
- `utf_baselib_httpclient14` is 43.4 MB at clang debug (a64), `utf_baselib_httpclient11` 31.9 MB and
  `utf_baselib_h2client8` 35.0 MB.
- *Not of this change-set:* the maintainer's decision of this day on the status of an unknown failure in a REST server
  is in CS-40, step 8, and in P19.

### CS-31 — how long a request lives, and what it may be asked for

**Items:** 6, 28, 29 (the request task's timers), 32 and N28 (the session's part), N3, N6, N7, N13. **Size:** M.
**Shared core:** no. **Depends on:** CS-25 (the token, the stubs and `utf_baselib_httpclient15`); CS-27 and CS-29 for
one helper each; CS-28 and CS-30 (same files).

**Owns:** `httpclient/HttpClientRequestTask.h`; `SessionRequestTaskT` and `createRequestTask( )` in
`httpclient/ClientSession.h`; comments in `httpclient/ClientTypes.h`. Tests: `utf_baselib_httpclient14`, and
`utf_baselib_httpclient15` for the request task, with the stubs which CS-25 moved into the shared tree.

**Read first:** `HttpClientRequestTask.h:826-860`, `:1040-1135`, `:1808-1860`, `:1935-1970`, `:2231-2330`;
`ClientSession.h:1390-1500`, `:1589-1640`, `:1986-2070`, `:2126-2225`, `:3085-3125`; `tasks/TaskBase.h:1207-1275`,
`:428-505`.

**The change**

1. **The budget starts when the task is first scheduled (6).** `m_deadline` loses its `const`. The constructor works out
   the *budget* (a duration) and gives it to `startHop( budget )`, which stamps it on the first hop.
   `SessionRequestTaskT` overrides `scheduleNothrow( )`: the first call takes the wrapper's `m_lock`, sets `m_deadline`
   to now plus the budget, and lets the lock go; every call then goes to the base. The lock must be free by then: the
   base takes it in `getTargetTask( )`, and it is not recursive. Later hops pass `chkRemainingBudget( )` to
   `startHop( )`, evaluated before anything moves, as today. A request without a budget is stamped with zero, which
   means "none" to the hop and to the pool (N18). A budget which has run out never gets there: `chkRemainingBudget( )`
   throws first.

   *One deadline for the whole chain.* A duration which is handed on starts anew wherever it is picked up: when the
   mailbox is first emptied, which can be long after the start on a busy thread pool; in the connection pool; and at the
   next hop, which goes to the back of its queue and waits there when the queue runs only so many tasks at once
   (`tasks/ExecutionQueueImpl.h:466`). So the request task works by a point in time:
   - `HttpClientRequestTaskT::deadline( ptime )`, to be called before the task is scheduled. The session calls it for
     every hop: for the first one in `scheduleNothrow( )`, when it has just set its own, and for each later one in
     `startHop( )`. A request task which was given none works it out in `scheduleTask( )` from its total timeout, and
     keeps it beside `m_threadPool`, under the same lock. No total timeout means no deadline;
   - `timeLeft( deadline, now )`, a small static function, is the only place which subtracts; `chkRemainingBudget( )`
     calls it too. It returns `neg_infin` for "no deadline", and zero for "nothing left": these two must not be mixed
     up. A rest of less than a millisecond is rounded up to one. No timer is armed for less (`isArmed( )`), so the
     request would run without any limit. And no request ends ahead of its deadline this way: one which did would not be
     a timeout to the facade, which measures by itself (`SimpleHttp2Task.h:786`);
   - `applyStart( )`: when nothing is left, the request ends as the expired timer would end it, and the pool is not
     asked. Otherwise the timer and the request which `acquire( )` gets have what is left. Without a deadline there is
     no timer, and the pool gets a zero, which means "none" to it: for `neg_infin` it would take its own 30 minutes
     (N18);
   - `applyAcquired( )`: when nothing is left, the same ending. Nothing is submitted, and the slot goes back once, as
     for a request which is over already.

   What a hop's request is stamped with stays as above: `request( )` shows it.
2. **A finished request does not run again (28).** `HttpClientRequestTaskT::scheduleTask( )` throws an
   `UnexpectedException`, "An HTTP client request can be executed only once", when it was scheduled before; the flag is
   set under the mailbox lock beside `m_threadPool`. `TaskBase::scheduleNothrow( )` turns the throw into the task's
   failure.

   The session's task runs once whatever became of the first run, also when that was cancelled before it began and its
   hop has therefore never run. It notes the end of its chain on every way out of `continuationTask( )` but two: the hop
   itself goes on, which is the first `return`, or a next hop was started. One way out is an exception: `decodeBody( )`
   can throw, after `storeCookies( )` has run, and the queue makes that the task's failure
   (`tasks/ExecutionQueueImpl.h:497-534`). So let a `BL_SCOPE_GUARD` note it, made behind that first `return` and
   dismissed only when `startHop( )` has come back.

   Once the chain is over, `continuationTask( )` returns null at once, since a second pass through `absorbResponse( )`
   would store the old response's cookies again; and `scheduleNothrow( )` puts a `SimpleTaskImpl` which only throws the
   same exception in the hop's place before it calls the base. `m_hop` and the response stay those of the first run.
3. **An expiry is checked where it is applied (29).** Each of the three timers gets a `TimerArming` (CS-27).
   `armTimer( )` takes a number from it and binds the handler with it, `cancelTimer( )` retires it, and
   `onTimerExpired( )` puts the number into the event, in the member `bytes`, which only `BodyWanted` uses today.
   `applyStopped( )` returns at once for an `Expired` event whose number is no longer the current one of its timer. That
   covers the headers which have just come, the data which has armed the idle timer again, and a request which is
   complete. The check belongs there and not in the handler, which only queues the expiry behind the other events.
4. **A cancel ahead of the start (N6):** `applyStart( )` returns at once when a completion is decided, like its
   siblings.
5. **The body is held once (N3):** `completeResponse( )` swaps `m_responseBody` with an empty string after the copy.
6. **Two kinds of host nothing here can connect to (32, N28).** `createRequestTask( )` refuses, with a
   `NotSupportedException` which does not echo the URL, a host in brackets which is not an IPv6 address, and one made of
   numbers alone which is not a plain IPv4 address (`net::isUnusualIPv4Spelling( )`, CS-29). `chkPrepareNextHop( )`
   answers `false` for such a target, so that the caller gets the 3xx, as for a target of another scheme.
7. **The fragment (N13):** when a redirect's target has none, it takes the fragment of the URL it came from. Build it
   from `toString( )` and `net::Uri::parse( )`; `core/Uri.h` stays as it is.
8. **N7:** the comments of `responseHeadersTimeout`, here and in `ClientTypes.h`, say that it runs from the submission
   and so counts the upload. With them, at `ClientResponse::status( )`: a number from 600 to 999 is handed over as it
   came (N8, CS-26), and the priority's text of CS-43.

**Traps**
- `scheduleNothrow( )` runs once for each hop, not once for each request. Only the first call may set the deadline, and
  only one after the chain's end is a second run.
- `m_next.totalTimeout( )` is the caller's own and stays unstamped. The budget is read from it once.
- The `Expired` event of a timer which was armed again must not cancel the new wait: return before `cancelAllTimers( )`.
- A test of 2 has to use one queue for both runs; a task belongs to one queue at a time.

**Browser profiles:** nothing. A URL which step 6 refuses was sent in a way no browser sends it.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `ClientSession_TheBudgetStartsWithTheRunTests` (httpclient14) | budget 1 s; wait on a steady clock until 1.2 s have passed since `createRequestTask( )`; then run a redirect | the second hop fails with a `TimeoutException` |
| `ClientSession_AQueuedHopKeepsTheDeadlineTests` (httpclient14) | a queue which runs one task at a time (`setThrottleLimit( 1 )`): a request with a budget of 1 s which is redirected at once, and behind it a task which ends 1.5 s after the request has started | the second hop begins with all which was left when the first one ended, and is served. After: a `TimeoutException`, and the peer never sees the second hop |
| `HttpClientRequestTask_WhatIsLeftTests` (httpclient15) | pure, `timeLeft( )`: 5 ms, 1 ms, 999 microseconds, nothing, a deadline which has passed, and none at all | the function does not exist. After, 999 microseconds give 1 ms, the next two zero, and the last one `neg_infin` |
| `HttpClientRequestTask_TheTotalTimeoutCountsFromTheStartTests` (httpclient15) | every thread of the pool which runs the drain (`ThreadPoolId::GeneralPurpose`) is held for longer than the request's timeout, and once more for half of it; a stub pool which notes the request it gets. As a control a request whose timeout is zero, which means none | the stub pool is asked in the first two, and the request and the timer have the whole time again. After: first a `TimeoutException`, and the pool was never asked; then the pool gets what is left. For the control it gets a zero on both sides |
| `HttpClientRequestTask_ALateAcquisitionIsNotSubmittedTests` (httpclient15) | a stub pool which keeps its answer. Hold the same threads; let the stub answer on the case's own thread, so that the answer is in the mailbox before any expiry can be; let the deadline pass; let the threads go | the stub connection gets the request. After: nothing is submitted, a `TimeoutException`, and the slot comes back once |
| `HttpClientRequestTask_ASecondRunIsRefusedTests` (httpclient15) | run, then push the same task again with a 1 s timeout | it never ends (bounded wait). A probe's `notifyReady( )` lets the red run finish |
| `ClientSession_ASecondRunIsRefusedTests` (httpclient14) | push the task again after a first run which succeeded and set a cookie, after one which failed, after one whose response set a cookie and had a body which the decoder threw on, and after one which was cancelled before it was pushed. Clear the jar in between. Write the four as cases of their own, with this name and a suffix | the first three never end, and nothing can end them: run each red one by itself under `timeout` (§1). With the first half of step 2 alone they would end, and put the old cookie back into the jar. The last fails as cancelled a second time, after it has asked for a connection. After: each second run fails with "only once", the jar stays empty, and the peer sees nothing new |
| `HttpClientRequestTask_AnExpiryBehindTheAnswerIsIgnoredTests` (httpclient15) | both timeouts are switched on, and so long that no timer fires by itself. When the stub connection has the request, a probe reads, under the task lock, the number with which the headers timer is armed: it is armed only behind `submit( )`. Then the case queues the final headers, and behind them an expiry with that number. The same with a block of data and the idle timer, whose number the probe reads behind the headers. As a control each expiry by itself, with the number which is current: it has to end the request | the request fails with a timeout, although its answer was there first |
| `HttpClientRequestTask_ACancelAheadOfTheStartTests` (httpclient15) | a probe's `scheduleTask( )` posts the cancel and then calls the base, so that the mailbox holds the cancel first and the start behind it | the stub pool is asked for a connection, and the total timer stays armed |
| `ClientSession_HostsNothingCanConnectToTests` (httpclient14) | `[v1.example]`, `127.1`, `0x7f000001`, `010.0.0.1`, `127.0.0.1.`, directly and as a redirect target; `node.1` and `1e100.net` pass | accepted |
| `ClientSession_ARedirectKeepsTheFragmentTests` (httpclient14) | `/a#frag` redirected to `/b`, and to `/b#new` | the fragment is lost |

**Existing tests which change:** none. `ClientSession_RequestBudgetIsChainedAcrossHopsTests` runs its task at once. No
case can run a request twice, because the second run never ends today, and none uses a host which step 6 refuses.

**Documents:** design §5.7 (the request-total row: when the clock starts); finding 3 of `http2-l6-review-record.md` (a
dated note that the deadline is set at the first scheduling, not in the constructor).

**Commits:** 1; 2; 3; 4; 5; 6; 7; 8.

**Windows:** not owed beyond the ordinary matrix.

**What the implementation adds, 2026-12-30.**
- A request without a budget is not stamped with zero (step 1). The hop has the deadline, which says "none", and tells
  the pool so. A stamp would change nothing but what `request( )` shows.
- One existing case changes: the last row of `HttpClientRequestTask_ARequestWithoutATimeoutSaysSoToThePoolTests`
  (httpclient15). A request by itself now tells the pool what is left of its time, as a session does. Before, it left
  the wait to the pool's default.
- `HeldIoThreads.h` can hold any of the thread pools now, and all of its threads (`HeldThreads`). Its first class and
  the cases on it in `utf_baselib_tasks3` and `utf_baselib_tasks4` stay as they are. `ProbePool` has `answerHere( )`.
- `HttpClientRequestTask_AnExpiryBehindTheAnswerIsIgnoredTests` holds step 5 as well: behind the answer the task has
  no second copy of its content.
- `ClientSession_TheBudgetStartsWithTheRunTests` has a budget of 2 s and waits 2.2 s, so that a loaded machine does not
  turn it red.
- What a hop's request is stamped with ends no hop any more, so `ClientSession_RequestBudgetIsChainedAcrossHopsTests`
  (httpclient4) looks at it now.
- `ClientSession_ARedirectKeepsTheFragmentTests` has a chain of two redirects, and a target with an empty fragment,
  which is one of its own.
- The four cases on a second run are `ClientSession_ASecondRunIsRefusedAfter…`: `AnAnswer`, `AFailure`, `ABadDecoder`
  and `ACancel`.
- *Found by the review, and fixed here:* a facade task which was cancelled before its first run succeeded in a second
  one, with the status 0 and without a request. It refuses it now, by P17, as every other second run
  (`httpclient/SimpleHttp2Task.h`; rows in `SimpleHttp2_SslCancelTests`).
- By the rules on error handling, `onTimerExpired( )` no longer takes a timer's failure for its expiry.
- `utf_baselib_httpclient14` is 44.0 MB at clang debug (a64), and `utf_baselib_httpclient15` 29.1 MB.

### CS-32 — HTTP/1.1: a cancel ends the connection, and a status line may lack its last space

**Items:** 45, 16 (the status line, decision B), N5 (its HTTP/1.1 half), N8 (likewise), N14, N19. **Size:** M.
**Shared core:** no. **Depends on:** CS-26 (`http/TrailerFields.h`); for the tests CS-23 (`endingOf( )`) and CS-42a (the
shared locale helper).

**Owns:** `httpclient/Http1ConnectionTask.h`, `httpclient/Http1Codec.h`. Tests: the new module
`utf_baselib_httpclient16` for the codec and for the driver, over cleartext and over TLS (`utf_baselib_httpclient12`,
which has the driver's other cases over TLS, is full); `utf_baselib_httpclient14` (one case which moves);
`utf_baselib_h2profiles6/TestProfileShapes.h` and its four data files (the section on a cancel).

**Read first:** `Http1Codec.h:480-625`, `:782-860`, `:1015-1045`; `Http1ConnectionTask.h:328-360`, `:634-790`,
`:1802-1925`, `:2026-2040`, `:2164-2230`, `:2355-2400`, `:2549-2590`, `:2670-2700`;
`tasks/MultiOperationTask.h:255-460`; the two cases named in the record's 45; `utests/baselib/Http1DriverStartupHook.h`.

**The change**

1. **A cancel after the start ends the connection (45).** `cancel( )` stays as it is. `onCancelStream( )`, on the
   strand, after its check of the handle, reads `m_started` under `m_stateLock`:
   - *not started:* `finishStream( )` as today. The start handler finds the connection no longer `Ready` and closes it,
     over TLS with our `close_notify`. Both existing cases stay green;
   - *started:*
     ```cpp
     base_type::beginOperation();                     /* so that the close below is carried out */
     finishStream( errorCode, false, false );         /* the sink is told, then beginClose() */
     if( base_type::isChannelOpen() )
     {
         TcpSocketCommonBase::m_wasSocketShutdownForcefully = true;
         TcpSocketCommonBase::shutdownSocket( base_type::getSocket(), true /* force */ );
     }
     base_type::onOperationCompleted( nullptr, false );
     ```
     This is what the pool's cancel does to the socket (`shutdownOnStreamExecutor( )`), and it comes before the task's
     own close can start a TLS shutdown.
2. **A request which cannot be written is not retried (N5), and only its own fault is laid to it.** Today
   `onStartRequest( )` catches every exception while it writes out the head, and answers with `invalid_argument` and a
   retry. The `try` goes around `serializeRequestHead( )` alone and catches `InvalidDataFormatException`, which is what
   the serializer throws for a method, a target or a field that may not be sent. That arm passes `false` for
   `isRetryable`, logs the exception whole, and the connection stays usable. Any other exception is no fault of the
   request's and fails the connection, through the accounting as when a write cannot be started. *Since 2027-01-01,
   CS-48 of `http2-branch-review-implementation-plan.md`:* that arm is gone. Nothing which the serializer checks could
   fail behind `submit( )`, and now `submit( )` also refuses a URL without a scheme or a host.
3. **The read buffer follows the limit (N19):** its size is the larger of `DEFAULT_READ_BUFFER_SIZE` and
   `m_limits.maxHeadersSize`. `m_limits` is declared before `m_readBuffer`, so the initialiser may read it. The comment
   at the constant says so.
4. **A status line without its last space (16, decision B).** Beast's parser wants `HTTP/1.1 200 ` and then a reason,
   which may be empty; without the space it refuses the line as soon as it sees the `CR`. In the loop of `parse( )`,
   ahead of `m_backend -> put( )`, while the status line of the current message has not been parsed (a new flag, set in
   `onStatusLine( )` and cleared in `resetPerMessageState( )`), look at the bytes at hand:
   - `HTTP/1.0` or `HTTP/1.1`, a space, three digits, `CR`, `LF`: give the backend a copy of the line with the space put
     in. If it took all 15 octets and says that it needs more (`isNeedMore( )`), advance the fold scanner and
     `consumed` by the 14 which really came, clear the error code and `continue`. Any other answer is a refusal and
     stays one: it goes through `classifyBackendError( )` as below, with nothing consumed. Step 5's refusal comes back
     this way;
   - the same without the `LF`, at the end of what is at hand: `break`, and wait for more;
   - anything else goes on as today: another version, a bare `LF` and the rest are the backend's to refuse.

   The backend counts the added space into its limit on the head, so such a head may be one octet shorter than another.
   Leave it so.
5. **A status below 100 is refused (N8)** in `onStatusLine( )`, as `MalformedMessage`. 600 and above reach the caller,
   as over HTTP/2 (CS-26, step 10).
6. **`orderHeaders( )`, `merge( )` and the serializer's `appendAll( )` go (N14).** The session has placed the fields
   since L7-F, by `SessionHeaders::buildRequestHeaders( )`, and nothing but two cases calls them.

**Traps**
- In step 4 do not `break` after the repaired line: the rest of the head is usually in the same buffer, and the driver
  would wait for octets which have already come. And do not ask `gotSome( )`: Beast answers yes after a line it only saw
  in part.
- `onCancelStream( )` is a plain post, not one of the task's handler macros. `onOperationCompleted( )` must be called
  with no task lock held, which is so there.
- Without the count the connection stays open. Without the shutdown the server gets a `close_notify` in some runs.
  Without the condition a cancel before the start ends a task which was never scheduled, and crashes. The record tried
  all three.
- Leave `cancelTask( )`, `initiateClose( )` and the deferred verdict alone: a cancel in that window still wins, as
  `Http1Driver_StrandSeamCancelInTheWindowWinsTests` has it.

**Browser profiles:** a cancelled connection must end without a TLS `close_notify`. Through the pool it does so today but
for a rare case, which this change-set ends as well (CS-23, "What the implementation found"). Chromium never sends one.
The TLS case below checks it, and the four files of `ProfileShapes_*` gain a section `http11.fetch.cancelled` with
`ending: none`, in place of `requireEndingKnown( )` in `utf_baselib_h2profiles6/TestProfileShapes.h`: 50 runs of that
module.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `Http1Driver_ACancelAfterTheStartEndsTheConnectionTests` (httpclient16) | the driver alone; the peer reads the request, says so and never answers; cancel on that signal | the task is still running at the bound |
| `Http1DriverTls_ACancelAfterTheStartSendsNoCloseNotifyTests` (httpclient16) | the same over TLS; the peer records how its stream ended | still running. After, the ending has to be `none`, as `endingOf( )` of CS-23 judges it: which code says so depends on the platform. 50 runs, because the wrong shape shows in some runs only |
| `Http1Driver_AnUnwritableRequestIsNotRetryableTests` (httpclient16) | a derived driver puts a request with a line break in its target past `submit( )` | the sink reads retryable |
| `Http1Driver_ALongFieldLineFitsARaisedLimitTests` (httpclient16) | limit of 256 KB, one field line of 100 KB, sent in pieces | "exceeds the read buffer" |
| `Http1Codec_AStatusLineWithoutItsLastSpaceTests` (httpclient16) | pure: `HTTP/1.1 200` with fields and a body; `HTTP/1.0 204` with fields and five octets behind its head; each whole and split at every octet; `100` ahead of a final `200` | refused as malformed. After, the 200 is whole, and the 204 ends with its head: `parse( )` leaves the five octets unconsumed |
| `Http1Codec_WhatStaysAnErrorWithoutTheSpaceTests` (httpclient16) | pure, the same shape: versions `1.2`, `1.9` and `2.0`; statuses `099`, `20` and `2000`; a bare `LF`. And a head over the limit, and a folded line behind it, whole and cut right behind the status line | *a control:* each is refused before and after, the first group as malformed on both sides. For the others the reason can move, since the parser gets past the line now. The long head is malformed today, and `HeadersTooLarge` after. The fold is `ObsoleteLineFolding` on both sides when the head is whole, because the scanner for it runs ahead of the parser; cut, it is malformed today, and a fold after |
| `Http1Codec_AStatusBelow100IsRefusedTests` (httpclient16) | pure: 000, 099, 100, 599, 600, 999, with the last space and without it | with the space the first two are accepted, and the others are controls. Without it all six are refused today, for the missing space. After, only the first two are |
| `SessionHeaders_TheCaseMapIgnoresTheLocaleTests` (httpclient14) | the case-map half of `Http1Codec_LocaleIndependenceTests`, through `buildRequestHeaders( )` | *a control,* moved from there |
| `ProfileShapes_*` (h2profiles6) | CS-23's own cases, with the new section `http11.fetch.cancelled`, which holds `ending: none` | the committed files have no such section, and today the ending is `close_notify` in about one cancel of 50, with four cancels in a run of the module. 50 runs |

**Existing tests which change:** `ProfileShapes_*`, as above, and two in `utf_baselib_httpclient/TestHttp1Codec.h`:
- `Http1Codec_RequestSerializerTests` loses its four blocks on `orderHeaders( )` (`:1282-1340`);
- `Http1Codec_LocaleIndependenceTests` calls it too (`:1493`, `:1523`) and would no longer compile. Its case-map half
  moves into the new case above; its half on `Transfer-Encoding` stays.

No existing row holds today's refusal of the missing space.

**Documents:** design §5.5 (what Beast is too strict for, beside what it is too lenient for). The comment at `cancel( )`
becomes true. `refreshing-the-builtin-profiles.md`, step 10: the ending joins the lines which must not move.

**Commits:** 1; 2; 3; 4; 5; 6.

**Windows:** owed, for 1: it changes how a connection ends.

**What the implementation adds, 2026-12-30.**
- Step 1: the counted operation stays, although no case holds it. With the socket shut down the pending read ends, and
  the close is carried out behind that as well: 50 runs over each transport were green without the count. It is there so
  that the close does not hang on what a platform makes of a read whose socket was shut down.
- *Found by the review, and fixed here:* a cancel in the middle of a content ended the connection as well, but as a
  failure, "The peer sent data on an idle HTTP/1.1 connection": a read which was complete already found no request any
  more. While the connection closes, such octets are dropped (`Http1Driver_ACancelInTheMiddleOfTheContentTests`).
- *Found by the review:* the forced shutdown is noted under the task lock, as `cancelTask( )` does it, and only once.
  ThreadSanitizer saw the pool's cancel write the same flag at the same moment.
- Step 2: `tryRenderRequestHead( )` has the `try`. No case holds the arm for any other exception, since only a lack of
  memory gets there. The case on an unwritable request has the line break in the method, since no `net::Uri` takes one
  in a target, and it sends the next request over the same connection.
- Step 3: the buffer grows up to the limit when a line needs it, and is not made as large at once. Under a limit of
  2^32 - 1 every connection would take 4 GB. The codec has no limit on the line of a chunk, so this one holds there
  too (`Http1Driver_ALineWithoutAnEndIsRefusedTests`).
- Step 4 asks only where the line ends, at the thirteenth octet. With the space put in, the backend refuses every line
  but the ones which are meant, so a check of the version and of the digits would decide nothing. Where the `LF` is
  still to come, the backend gets what is ahead of the `CR`: so a server which closes there has begun a response, and
  what is refused anyway is refused at once.
- `Http1Codec_AStatusLineWithoutItsLastSpaceTests` has a content which looks like such a line: the flag of step 4 is
  what keeps it as it is.
- The facet and the profile which only the moved half of `Http1Codec_LocaleIndependenceTests` used went with it.
- `utf_baselib_httpclient16` is 38.2 MB at clang debug (a64), and `utf_baselib_httpclient14` 44.2 MB.

### CS-33 — a failed request says why

**Items:** 9; and with it what 41 says of the server's text, and the reason which 16 asks for when a field is refused
for a space (decision C). **Size:** M. **Shared core:** a new header, `core/PeerText.h`, which nothing else includes
yet.
**Depends on:** CS-24, CS-26, CS-31, CS-32 (same files).

**Owns:** the new `core/PeerText.h`; `ClientStreamEventSink` in `httpclient/ClientConnection.h`; the closing paths of
`http2/Session.h`, `http2/Http2ConnectionTask.h`, `httpclient/Http1ConnectionTask.h`; one text function in
`httpclient/Http1Codec.h`; `answerOnClosed( )` and the sink's half in `httpclient/HttpClientRequestTask.h`;
`rethrowEnhanced( )` in `httpclient/SimpleHttp2Task.h`. Tests: `utf_baselib_h2core2`, `utf_baselib_h2client19`,
`utf_baselib_httpclient15`, `utf_baselib_httpclient16`; the new module `utf_baselib_h2client18` for the facade, with one
case, to which CS-37 adds; one row in `utf_baselib_apps4`.

**Read first:** `ClientConnection.h:100-275`; `Session.h:1622-1690`, `:2458-2500`, `:2604-2650`, `:3559-3750`;
`Http2ConnectionTask.h:1205-1290`, `:1518-1585`, `:2756-2805`; `HttpClientRequestTask.h:1660-1780`, `:2400-2430`;
`Http1Codec.h:127-210`, `:888-932`; `core/ErrorHandling.h:481-497`, `:519-545`; RFC 9113 §6.8 (what it says of debug
data).

**Today.** The stream's end reaches the request as an `eh::error_code` and nothing else, and the driver maps every code
but three to `protocol_error`. The GOAWAY's code and text, the engine's own reason and the HTTP/1.1 codec's reason are
all known at that moment, and all dropped. `core/ErrorHandling.h` has had the types for them since the first layer, but
nothing outside a test sets `errinfo_http2_goaway_last_stream_id`, `errinfo_http2_debug_data` or
`errinfo_http2_is_retryable`.

**The change**

1. `core/PeerText.h`: `PeerText::printable( text, maxSize )` returns the text with every octet outside 0x20 to 0x7E
   replaced by `?`, cut at `maxSize` with `...` behind it. The callers here pass 256.
2. The sink gets one more call, with an empty body so that no other implementer has to change:
   ```cpp
   /* why the stream which is about to be closed failed; at most once, right before its onClosed( ) */
   virtual void onFailure(
       SAA_in const stream_handle_t handle, SAA_in const std::exception_ptr& cause ) NOEXCEPT { ... }
   ```
   The ordering text at the head of the interface gets a line for it.
3. The engine fills `SessionEvent::reason` for every stream which does not end well:
   - `handleRstStream( )`: "the server reset the stream", unless the message was complete;
   - `closeStreamsAbove( )`: "the server had not processed the stream when it sent GOAWAY";
   - `closeEveryStream( )` takes the connection error's reason, and gives "the connection failed: <reason>" to each
     stream which has none of its own. These events come before the one for the connection error, so each has to carry
     its reason itself.

   The event of a connection error also carries the engine's exception, when there was one:
   `raiseConnectionErrorFromException( )` keeps it with `std::current_exception( )`. The exceptions which the driver
   makes from that event chain it, the one in `chkFinishClose( )` as well. Today only its text and its code go on.
4. The HTTP/2 driver builds the cause. One helper, `makeStreamCause( errorCode, streamId, reason )`, returns an
   `Http2StreamException` with `errinfo_http2_error_code` and `errinfo_http2_stream_id`, and the text
   `The HTTP/2 stream was closed with REFUSED_STREAM: <reason>`, from `Globals::errorCodeToString( )`.

   `onGoAwayReceived( )` is given the event, and keeps two things apart:
   - the last stream id, always that of the latest event. The engine has taken the smaller one of two already
     (`Session.h:2616`), and the table below judges by what holds now;
   - `m_goAwayCause`, an `Http2ProtocolException` with `errinfo_http2_error_code`, `errinfo_http2_goaway_last_stream_id`
     and, if there is any, `errinfo_http2_debug_data` through `printable( )`. Its message names the code and never holds
     the server's text. A later GOAWAY takes its place, but one with `NO_ERROR` does not replace one with an error. If
     such a one lowers the last id, the cause which stays takes the lower id over: it is what closed the stream.

   `closeStream( )` takes the cause as one more argument and calls `onFailure( )` before `onClosed( )` when there is
   one. `failSubmission( )` does the same, for a request which `applySubmit( )` refuses or which `closeSubmissions( )`
   finds in the mailbox: it gets what a waiting one would get. One which is left over because a command threw (CS-24,
   step 11) gets that exception. The first row which fits decides:

   | How the request ended | Its cause |
   |---|---|
   | with a complete response, or by its caller's cancel or timeout | none |
   | an open one: the engine closed its stream, and its number is above the last id of a GOAWAY | `m_goAwayCause` |
   | an open one: the engine closed its stream otherwise: a reset, a response which breaks the rules, a connection error | `makeStreamCause( )` with the event's code and reason |
   | a waiting one, behind the engine's connection error | an `Http2ProtocolException` with that error's code and reason |
   | any other end of a connection which has had a GOAWAY, the server's close among them | `m_goAwayCause` |
   | the server closed the connection | an `Http2ProtocolException`: "the server closed the connection before it answered", or "in the middle of the response" |
   | no answer to a `PING` | the same type, with a sentence which says so |
   | anything else | none: the request task then chains the connection task's own failure, as today |

   A `REFUSED_STREAM` or a GOAWAY with `NO_ERROR` gets a cause too. Whether to retry is still decided by the flag alone.

   What the table needs to know:
   - `StreamState` gets two flags. One is set in `applyCancel( )`: the event which our own reset brings looks like the
     server's. The other is set by the final header block: an interim answer is none, as over HTTP/1.1;
   - `onConnectionErrorEvent( )` keeps the error's code and reason before it calls `failWaitingStreams( )`. Today it
     does so behind `publishState( )`.
5. The HTTP/1.1 driver keeps `m_streamFailure`, cleared in `onStartRequest( )` for each request, set where the reason is
   known, and handed over in `publishStreamEnd( )` and in the ending of `onTaskStoppedNothrow( )`. The reasons are:
   - what `parse( )` refuses: the codec's error, through a new `Http1ResponseParser::errorText( Http1CodecError )` with
     one plain sentence for each value;
   - the server's close, in `onPeerClosed( )`: "the server closed the connection before it answered" when `parseEof( )`
     says `NoResponse`, and otherwise "the server closed the connection in the middle of the response". Do not take the
     codec's text there: to it a message which was cut is a malformed one;
   - a request which cannot be written: the serializer's own exception. *Since 2027-01-01, CS-48 of
     `http2-branch-review-implementation-plan.md`, there is none: `submit( )` refuses it, with the reason. The same goes
     for HTTP/2, where such a request ended late and without a cause, which this list did not name.*

   For the first two the exception is an `HttpException`.
6. The request task: `onFailure( )` posts an event of a new kind, `Failed`, with the member `exception` which `Event`
   already has. Applied, it is kept in `m_streamFailure`. `answerOnClosed( )` chains that when it is there, and
   `connectionFailureCause( )` otherwise. Its own message and code stay as they are.
7. **The server's text stays out of what is shown (41, 9).** It is on the exception as an `errinfo`, so a program which
   prints the whole chain with `eh::diagnostic_information( )` prints it too. The library itself does not: `TaskBase`
   dumps the failure of a task only when the task has a name (`tasks/TaskBase.h:617`). The request task and the facade
   have none, and the connection task, which can have one, never fails with this text. Secure mode is there for the
   program which prints. So in the same change-set `rethrowEnhanced( )` of the facade, in secure mode, chains another
   exception in place of a cause which carries `errinfo_http2_debug_data`: of the same type, with the same message, code
   and stream or last stream id, and without that text. `bl-tool` needs no change: `causeOf( )` prints the innermost
   message, which now names the code, and never the server's text.
8. The comments which call the sink's contract frozen (`HttpClientRequestTask.h:1674`) and which say that the reason
   reaches the caller (`Session.h:3564`) are brought in line.

**Traps**
- The code which the request sees must not change. `errorCodeOf( )` stays, and tests and callers compare against it.
- Never chain a null pointer: `diagnostic_information( )` rethrows whatever it finds in `errinfo_nested_exception_ptr`.
- The server's text goes into `errinfo_http2_debug_data` only, through `printable( )`, and never into a message or a log
  line of its own. RFC 9113 §6.8 warns that it can be sensitive. Step 7 depends on that.
- `Event` must not grow: `OUTSTANDING_BLOCK_ALLOWANCE` is worked out from its size. That is why step 6 reuses
  `exception`.
- `onFailure( )` runs on the connection's strand. It posts and does nothing else.

**Browser profiles:** nothing is sent differently.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `Session_AClosedStreamSaysWhyTests` (h2core2) | a reset; a GOAWAY below the stream; a connection error with three streams open; a refused response | the reason is empty in the first three. The last is a control |
| `H2Driver_AGoAwayIsNamedTests` (h2client19) | GOAWAY with code 0xb, the text `too_many_requests_from_your_address` and one control character, last id 0, with one request open and one waiting; once more with the last id of the open stream, one request submitted behind it, and then a close; one with `NO_ERROR` before and behind it; and one with last id 3 and an error, then one with last id 1 and `NO_ERROR`, with streams 1 and 3 open: stream 3 has to name the error, and 1 as the last id | the chain has no code and no text |
| `H2Driver_AResetIsNamedTests` (h2client19) | `RST_STREAM` with `INTERNAL_ERROR`; once more behind a GOAWAY which leaves the stream alone: its own cause wins | "Protocol error" and nothing else |
| `H2Driver_ARefusedResponseIsExplainedTests` (h2client19) | a response with `connection: close`, and one whose value ends in a space (decision C) | the same |
| `H2Driver_ACompleteResponseHasNoCauseTests` (h2client19) | a complete response, then a GOAWAY and a close; and a caller's cancel | *a control:* neither gets an `onFailure( )` |
| `Http1Driver_ABadResponseIsExplainedTests` (httpclient16) | one response for each codec error; a close before the answer; a close in the middle of the body; a request which cannot be written, and behind it on the same connection one which is cut | the same. The last one has to give its own cause |
| `HttpClientRequestTask_TheStreamsReasonIsChainedTests` (httpclient15) | stub: `onFailure( )` then `onClosed( )`; then `onClosed( )` alone with a failed connection task | the first has no nested exception |
| `SimpleHttp2_SecureModeKeepsTheServersTextOutTests` (h2client18) | from end to end: an HTTP/2 peer over TLS answers with a GOAWAY whose text stands nowhere else; the facade asks it in both modes. The GOAWAY covers the stream which is open, and then the peer closes: so there is one attempt and one cause. Below the stream, the default session would try three times more. Take the log at debug level while it runs, and print the task's exception with `diagnostic_information( )` | once step 4 is in and step 7 is not, the chain has the text in secure mode too. Without secure mode it is there and stays. The log has it in neither mode |
| `PeerText_PrintableTests` (h2core2) | pure | the function does not exist |

**Existing tests which change:** none. The only case which requires that a failure chains nothing is about a timeout in
secure mode (`utf_baselib_h2client14/TestSimpleHttp2SslTask.h:538`), which is the task's own failure. The rows of
`HttpClient_FailureCauseRuleTests` (`utf_baselib_apps4/TestHttpClientCommandTcp.h:690`) stay, and gain one: a cause with
debug data, whose text must not be in the line.

**Documents:** design §5.7 (what an exception carries, and where the server's text ends up), §7(i) of
`http2-l4-review-record.md` (closed, dated).

**Commits:** 1; 3; 2 with 6; 4 with 7, never one without the other; 5; 8.

**Windows:** not owed beyond the ordinary matrix.

**What the implementation adds, 2026-12-30.**
- Step 3: a stream error which the engine answers with a reset of its own has its reason too, whether an exception
  says it or the state of the stream. The engine's texts say "the peer", as all of them do, since it has both roles. A
  value with a space at its end was explained by its octets, because the header list refuses it as well: the space is
  asked for first now.
- Step 3: a reset behind a whole response, while the request still goes up, has its reason too, unless its code is
  `NO_ERROR`. With any other code the request fails, and its cause ended behind the colon.
- Step 4: the rest of the connection error's handling moves into its own event. When the last open stream ended with
  the error, the driver closed the mailbox before it knew the reason, and a request which was in there would not have
  been told. `H2Driver_ARefusedResponseIsExplainedTests` has that row.
- Step 4: `chkFinishClose( )` throws what the requests are told, made by the same function.
- Step 4: each request gets an exception of its own, all links of its chain included (`core/OwnFailure.h` by now). The
  engine's exception, and the one which a command threw, were one object for several of them. Each request prints its
  chain on a thread of its own, which writes into every link; and the connection adds to what the command threw, while
  the requests behind it read that already. ThreadSanitizer shows both. `reactive/InputConnector.h` has the same rule.
- The same defect was there before, where requests fail with their connection. The pool gave its last error, one object,
  to everybody who had waited for the connection, and `connectionFailureCause( )` chained the failure of the
  connection's task to every request on it. The facade writes its URL and its request's content into the exception, so
  each of several requests to a server which is not there said another one's; and two of them on two queues corrupted
  the heap within some tens of tries. Both give copies now. `H2Pool_FailedEstablishmentRetriesQueuedRequestsTests`
  (`utf_baselib_h2client4`) and `HttpClientRequestTask_TheStreamsReasonIsChainedTests` hold it.
- Step 4: a request which is refused between a write which the server's close ended and the read which says so is told
  of the close.
- Still without a cause, by the table's last row: what waits on a connection which is given up without a `PING`, or
  which we close ourselves, as idle or since its stream numbers run out. All of it goes to another connection.
- Step 5: `onTaskStoppedNothrow( )` hands over nothing. Whatever sets the reason ends the stream in the same handler,
  and the ending is put off only behind a request which succeeded.
- Two of the codec's reasons cannot be provoked today, since Beast refuses these responses by itself:
  `ConflictingFraming` and `InvalidFieldSyntax`. The case checks that they have a sentence.
- `H2Driver_AnEndWithoutAWordIsExplainedTests` is a case more: the server's close and the unanswered `PING`. The case
  on a command which throws (`utf_baselib_h2client16`) holds that the requests behind it get copies of that exception.
  `OwnFailure_ACopyIsWholeAndApartTests` (`utf_baselib_tasks6` by now) is another.
- `HttpClientRequestTask_TheStreamsReasonIsChainedTests` has a connection which is a task as well, so it holds which of
  the two causes goes first.
- At clang debug (a64) `utf_baselib_h2client18` is 51.2 MB with its one case, `utf_baselib_h2client19` 38.7 MB,
  `utf_baselib_httpclient16` 38.6 MB, `utf_baselib_httpclient15` 29.5 MB and `utf_baselib_h2core2` 24.6 MB.

### CS-34 — a profile is held to the same rules whichever way it comes in

**Items:** 31, N22. **Size:** M. **Shared core:** no. **Depends on:** CS-23, CS-31 (same file).

**Owns:** the new `httpclient/HeaderProfileRules.h`; `chkClientProfile( )` in `http2/Session.h`; the header half of
`httpclient/impersonation/BrowserProfiles.h`; the constructor, both `profile( )` overloads and `fidelityFacts( )` in
`httpclient/ClientSession.h`; `httpclient/impersonation/FidelityReport.h`. Tests: `utf_baselib_h2core2`,
`utf_baselib_h2profiles3` (24.0 MB), `utf_baselib_httpclient14`, `utf_baselib_h2profiles6`.

**Read first:** `BrowserProfiles.h:60-180` (the rules, in words), `:1040-1130`, `:1137-1190`, `:1275-1290`,
`:1468-1590`; `Session.h:596-645`, `:3864-3920`; `ClientSession.h:99`, `:2740-2820`, `:3189-3205`, `:3315-3375`;
`FidelityReport.h:244-280`, `:1020-1065`, `:1445-1600`.

**Today.** The JSON loader checks a document as it converts it. A profile which a program builds goes round all of that:
`config( ).headerProfile`, `profile( HeaderProfile )` and `profile( BrowserProfile )` take it as it is, and the engine
makes three checks of its own. So an `authorization` default is sent to every origin, the target of a redirect included.

**The change**

*Which rules are shared.* A rule holds for a program's profile when breaking it sends a credential where it does not
belong, or makes requests which no server may accept. The other rules of the loader are there to catch a slip in a
document, or because a document is untrusted input. A program's profile may go further than a document: CS-12 pins one
such case on purpose (step 4, the first row).

1. `HeaderProfileRules::chkHeaderProfile( const HeaderProfile& )`, in a header which needs only `HeaderProfile.h` and
   `http/HeaderList.h`. It throws an `ArgumentException` which names the request kind and the field, never the value.
   For each kind it checks:
   - every name is a token and every value a field value, by `HeaderList`'s own two tests;
   - no name is one which the session or the transport owns: `isOwnedByTheSessionOrTransport( )` moves here from the
     loader, and compares without case. It gets one name more, `expect`: it announces a body, and a default goes out
     with every request of its kind. No document and no test has one;
   - no name appears twice, compared without case;
   - each value of the case map spells its own key.

   And once for the profile: each coding of `acceptEncoding` is a token, and each step of `acceptLanguageQValues` a
   qvalue. `isQValue( )` moves here too. Both lists end up in a field's value.
2. `http2::Session::chkClientProfile( )` also refuses: a pseudo-header order which is neither empty nor all four, once
   each; `SETTINGS_INITIAL_WINDOW_SIZE` above 2^31-1 and `SETTINGS_MAX_FRAME_SIZE` outside its range; a
   `windowUpdateThreshold` above 2^31-1, which the receive windows would read as negative; a PRIORITY on stream 0 or on
   itself. The engine's constructor calls it when its role is the client's, in place of the two helpers it calls today.
3. Who calls them, always before anything changes:
   - the session's constructor, for `config.headerProfile` and `config.http2Config.profile`;
   - `profile( HeaderProfile )`; `profile( BrowserProfile )`, beside the call to `chkClientProfile( )` which is there;
   - the loader, on its finished result. Its own refusals come first and stay as they are, with the path in the
     document.
4. **What stays the loader's alone,** and why. The class note of `HeaderProfileRules` carries this list:

   | The loader refuses | What a program's profile gets |
   |---|---|
   | a `HEADERS` dependency which is neither 0 nor one of the idle streams | it is sent, and the first request opens above it. `Http2ProfileStreamIds_EveryNamedIdentifierCountsTests` and `ClientSessionTls_BrowserProfileRefusalsChangeNothingTests` hold that (CS-12) |
   | two PRIORITY frames for one stream | both are sent, which is legal |
   | priority fields while `isSet` is false | the engine ignores them |
   | `host` with a value, or not marked as computed | the value goes out as it is; both drivers refuse one which does not name the URL's authority (CS-13) |
   | `accept-encoding` with a value | the session computes it all the same. A profile in `utf_baselib_httpclient4` does this |
   | `connection`, `te` or `sec-ch-ua-mobile` with another value, a mark on a name which the session does not compute, a marked name without its literal | what `HeaderProfile.h` and the drivers say of each |
   | an anchor which names no default | the caller's fields are appended, as `HeaderProfile.h` promises |
   | a case-map key which is not in lower case | it never matches |
   | a marked `accept-language` without a ladder, a coding twice | the literal goes out; the coding twice |
   | 65,536 for the header table, 262,144 for the header list, the counts, the sizes of strings (P9) | what the program chooses |
5. The fidelity report (N22) gets two facts and two deviations:
   - `FidelityRequestFacts::replacedDefaults`: the names of the profile's defaults which the caller's own fields
     replaced. The text is "headers: the caller's own accept and user-agent went out in place of the profile's";
   - when what was sent has an id which the profile does not list (`FidelityReport.h:1056`), the ALPN deviation says
     "tls: the ALPN offer was h2, which the profile does not list: the session offers h2 alone for a streaming body
     (F11)".

**Traps**
- Do not demand lower case in step 1. The session compares names without case, and code-built profiles in the tests and
  in programs write `Accept`.
- Leave the anchor alone: `HeaderProfile.h` promises that a missing one means "appended".
- `SessionProfileRegistry_…` builds layers which break step 2 on purpose, and hands them to the registry only. The
  registry must not call the checks.

**Browser profiles:** nothing changes. All four pass, which the loader's own call shows.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `HeaderProfileRules_EveryRuleTests` (h2profiles3) | pure: one row for each rule of step 1, in lower and in mixed case, and the four built-in profiles; one row for each line of step 4 which is about the header layer, accepted | the class does not exist |
| `Session_AClientProfileIsCheckedWholeTests` (h2core2) | pure: one row for each rule of step 2; the same through the constructor; and the first three lines of step 4, accepted | `chkClientProfile( )` accepts all of step 2. The constructor accepts a wrong order and a wrong PRIORITY; the ranges of the two SETTINGS and the threshold it refuses already, so these are controls there, as the lines of step 4 are |
| `ClientSession_ACodeBuiltHeaderProfileIsCheckedTests` (httpclient14) | an `Authorization` default through the configuration and through `profile( HeaderProfile )`; the session keeps its old profile after a refusal | accepted; against two origins the second one receives the field |
| `ClientSession_ACodeBuiltBrowserProfileIsCheckedTests` (h2profiles6) | `chrome` with a pseudo-header order of three; `chrome` with a `cookie` default; the session still carries its former profile | accepted |
| `ProfileFidelity_ReplacedDefaultsAreNamedTests` (h2profiles6) | a request with its own `accept`; a streaming body under a profile which lists `http/1.1` alone, with `ridePreface` off | the report says neither |

**Existing tests which change:** none. Every profile which a test builds in code was read against steps 1 and 2: those
in `utf_baselib_httpclient4`, `utf_baselib_h2profiles2`, `utf_baselib_h2core` and `utf_baselib_h2core2` pass, and the
refusals which `ClientSessionTls_BrowserProfileRefusalsChangeNothingTests` expects keep their type and their texts. The
list of refused names in `utf_baselib_h2profiles/TestBrowserProfiles.h:1988-1998` gets `expect`.

**Documents:** design §6.2 (where a profile is checked), `HeaderProfile.h`'s class note, the loader's class note (one
line: the rules a program's profile is held to as well).

**Commits:** 1 with its callers; 2; 5.

**Windows:** not owed beyond the ordinary matrix.

**What the implementation adds, 2026-12-30.**
- A profile which names a field twice is refused now, so what CS-30 did with one goes: its check in
  `buildRequestHeaders( )`, and the row in `ClientSession_RepeatedCallerFieldsAllGoOutTests`.
- A refusal says that a name is not a token, or that a value is not a field value, and shows neither.
- One existing case changes: in `FidelityReport_TheRequestsRulesAreReportedTests` (h2profiles5) a caller's own
  `accept-language` gets the new deviation. A caller's `Host` gets none, since both drivers write the URL's authority.
- The loader's two calls on its result can refuse nothing today, since it has looked at all of it by then. They are
  there in case the rules come apart, and no case holds them.
- What stays the loader's alone has a case of its own, `HeaderProfileRules_WhatIsTheLoadersAloneTests`, with the four
  built-in profiles.
- Step 4's table has two lines which are not quite right: a marked `host` sends the URL's authority whatever value it
  has, and a marked `accept-language` without a ladder sends a single language by itself. The class note says so, and
  has what the table leaves out. The lines about the HTTP/2 layer are in the note of `chkClientProfile( )`.
- Step 2: the ranges of the two SETTINGS stay in one place, `checkLocalSettingsAreInRange( )`, and the engine's second
  check of push goes, since a client's constructor asks `chkClientProfile( )` first.
- Step 5: a field with the value which would have gone out anyway has replaced nothing, and is no deviation. Nor is a
  `connection` over HTTP/2, which the driver drops whoever wrote it. The text is "headers: the caller's own accept and
  user-agent replaced the profile's", since not every field of a caller's goes out: the HTTP/2 driver drops a `te` which
  does not list `trailers`. Where `profile( HeaderProfile )` replaced the layer, it ends in "the header layer's".
- At clang debug (a64) `utf_baselib_h2core2` is 25.2 MB, `utf_baselib_h2profiles3` 24.7 MB, `utf_baselib_h2profiles6`
  51.2 MB and `utf_baselib_httpclient14` 44.6 MB.

### CS-35 — a fetch and an image look like the browser's

**Items:** 43, 44, and the browser halves of 10 (decision D). **Size:** L. **Shared core:** no.
**Depends on:** CS-23, CS-26, CS-30, CS-34.

**Owns:** the new `httpclient/impersonation/ChromiumHeaderOrder.h`; `httpclient/HeaderProfile.h`;
`buildRequestHeaders( )`, `prepareRequest( )` and `fidelityFacts( )` in `httpclient/ClientSession.h`; one member of
`ClientRequest` (`httpclient/ClientTypes.h`); one member of `SessionRequest` and two lines in `submitRequest( )`
(`http2/Session.h`), filled in `toSessionRequest( )` (`http2/Http2ConnectionTask.h`); one member of `ConnectionOpening`
(`httpclient/ClientConnection.h`); one new property of an HTTP/2 profile and four of a header profile, in all the places
which §1 lists for one; the rules of CS-34; `FidelityReport.h`; `scripts/impersonation/builtin_profiles.py`, its tests
and everything it generates; the data files of `utf_baselib_h2profiles5` and `…6`. Tests: `utf_baselib_h2profiles3`
(24.0 MB), `utf_baselib_h2core2` (24.0 MB), `utf_baselib_httpclient14`, `utf_baselib_h2profiles6`.

**Read first:** the record's 43, 44, D and §7; `scripts/impersonation/builtin_profiles.py:255-300`, `:878-968`,
`:1054-1080`; `refreshing-the-builtin-profiles.md` whole; `ClientSession.h:820-985`; `BrowserProfiles.h:1275-1590`;
`Http2ConnectionTask.h:3540-3625`; Appendix B of this plan.

#### What the browsers send

Source: Chromium 150.0.7871.127 and Firefox 144.0, read for this plan on 2026-12-28; the record saw both in real
browsers. The places in the source are in Appendix B. `[ ]` marks a field which goes out only when the request has one.

*Chrome and Edge, every kind:* `host`, `connection`, `[content-length]`, the kind's own first fields, `accept`,
`[origin]` (a fetch or an image only), `sec-fetch-site`, `sec-fetch-mode`, (`sec-fetch-user`), `sec-fetch-dest`,
`[referer]`, `accept-encoding`, `accept-language`, `[cookie]`, `priority`.
- A page load's first fields are as recorded: `sec-ch-ua`, `sec-ch-ua-mobile`, `sec-ch-ua-platform`,
  `upgrade-insecure-requests`, `user-agent`.
- A fetch's and an image's are `sec-ch-ua`, `sec-ch-ua-mobile`, `sec-ch-ua-platform`, `user-agent` and all the caller's
  own fields, in the order of a hash table (Appendix B).
- The length is there for a `POST` or `PUT` without a body too, as `0`, in the same place.

*Firefox, every kind:* `host`, `user-agent`, `accept`, `accept-language`, `accept-encoding`, `[referer]`, the caller's
own, `[content-length]`, `[origin]`, `connection`, `[cookie]`, (`upgrade-insecure-requests`), `sec-fetch-dest`,
`sec-fetch-mode`, `sec-fetch-site`, (`sec-fetch-user`), `priority`, `[content-length: 0]`, `te`.
- The zero of a `POST` or `PUT` without a body has a place of its own, behind `priority`.
- Over HTTP/2 such a request's `HEADERS` frame does not end the stream. An empty `DATA` frame does.

| | Chrome, Edge | Firefox |
|---|---|---|
| fetch: `priority`; weight octet | `u=1, i`; 219 | `u=4`; 21 |
| image: `priority`; weight octet | `i`; 146 | `u=5, i`; 11 |
| image: `accept` | `image/avif,image/webp,image/apng,image/svg+xml,image/*,*/*;q=0.8` | `image/avif,image/webp,image/png,image/svg+xml,image/*;q=0.8,*/*;q=0.5` |
| page load | as recorded: `u=0, i`; 255 | as recorded: `u=0, i`; 41 |

The octet on the wire is the weight less one. Safari keeps everything it has.

#### The change

1. **`HeaderProfile.h`.** `ProfileHeader` gets a `place`:
   ```cpp
   enum class ProfileHeaderPlace : std::uint8_t
   {
       None,           /* an ordinary default: it has a value and is always sent */
       Field,          /* where the request's own field of this name goes; without one, nothing */
       Body,           /* content-length only: where the length of a body goes */
       EmptyBody,      /* content-length only: where the zero of a POST or PUT without a body goes */
   };
   ```
   `HeaderProfileForKind` gets `CallerHeaderPlacement::ChromiumMap`, `std::vector< std::string > headerMap` (the
   defaults which share the table with the caller's fields), `std::uint8_t http2HeadersWeight` (an octet; 0 means the
   HTTP/2 layer's own), and `bool isEmptyBodySentAsData`.

   *Two orders which are not the same.* `headerMap` holds the order in which the browser **inserts** its own fields:
   `sec-ch-ua`, `sec-ch-ua-mobile`, `sec-ch-ua-platform`, `user-agent`. The list of defaults holds the order which
   **comes out** of the table when the caller has no field of its own: `sec-ch-ua-platform`, `user-agent`, `sec-ch-ua`,
   `sec-ch-ua-mobile`. Inserting them in the second order gives the same result for most callers and a wrong one for
   some; Appendix B.2 has the vectors which tell the two apart.
2. **`ChromiumHeaderOrder.h`:** a pure function `order( callerNames, mapNames ) -> std::vector< std::string >`, as
   Appendix B describes it, with its test vectors. It inserts the caller's names first, sorted without case, and then
   `mapNames` in the order given. The hash carries the notice of its BSD-2-Clause licence.
3. **`buildRequestHeaders( )`** learns the places. Work out the names which the kind places anywhere first, then walk
   the list once and insert the caller's remaining fields when the anchor or the map's first member is reached.
   `spliceCallerHeaders( )` goes: an anchor can now be a mark which sends nothing. What decides over a field of the
   caller's, in this order:
   1. `proxy-authorization` is dropped, and `accept-encoding` is always the session's, as today;
   2. `cookie`: one field with the merged value, at its mark. Without a mark it goes last, as today;
   3. `content-length`: from two new members of `ComputedValues`, `bodyLength` (text; empty for none) and
      `isEmptyBodyLengthDue`. A caller's own value is used only for a streaming body;
   4. `accept` and `accept-language` of the caller's, but only under `ChromiumMap`: they go into the map (6), and their
      defaults are not sent. Chromium adds these two only when they are missing;
   5. a name with a mark (`origin`, `referer`), or a default outside the map: every value of the caller goes there, one
      field each (CS-30, step 6). `host` is one of these;
   6. `ChromiumMap`: everything which is left, and the map's members, in the order of step 2. A caller's own value for a
      member goes out in its place. A name which the caller repeats is joined with `, `, whatever field it is: the table
      holds each name once, and Chromium joins them all;
   7. any other placement: the rest goes at the anchor, in front, or last, as today. Last is also where it goes when the
      anchor names no default.
4. **`prepareRequest( )`** fills these from the request: a buffered body's size; a streaming body's length when the
   caller wrote one; a due zero for `POST` and `PUT` without a body, never for `PATCH`. Two lengths for a streaming body
   are refused here, since the merge would hide the second one from the driver's own check (CS-30, step 2). If the kind
   says `isEmptyBodySentAsData`, such a request gets an empty body block, which is not null: both drivers then do the
   rest as they do today. It also puts the kind's `http2HeadersWeight` on the request it sends
   (`ClientRequest::http2HeadersWeight( )`).
5. **The engine.** `SessionRequest::headersWeight`, filled in `toSessionRequest( )`. `submitRequest( )` takes a copy of
   `headersPriority` and puts this octet in when it is not 0 and `headersPriority.isSet` holds. And `Http2Profile` gets
   `hpackPseudoHeaders`, which `encodeOneField( )` asks after the sensitive fields and before the general policy
   (CS-26, step 4):
   - `IndexAsAnyOther`, the default: as today;
   - `OnlyAuthority`, Chrome and Edge: `:method`, `:scheme` and `:path` never enter the table. A whole match is still
     written by its index, as `:method: GET` is; anything else as a literal without indexing;
   - `PathIsLiteral`, Firefox: `:path` is always a literal without indexing, also `/`, which the static table holds.
6. **The model and the loader:** `place` (`"field"`, `"body"`, `"empty-body"`), `headerMap`, `http2HeadersWeight`,
   `isEmptyBodySentAsData`, `hpackPseudoHeaders`, all optional; a document without them loads and behaves as before.
   Rules, in the loader and in CS-34's class alike, since no program uses these members yet:
   - a mark has no value and is not computed; `field` is for `cookie`, `origin` and `referer`, the other two for
     `content-length`. These are the only ways to name `cookie` or `content-length`;
   - a name with a value has no mark, and a mark is not repeated. `content-length` may have both of its marks;
   - `ChromiumMap` needs a `headerMap` whose members are defaults with values and stand next to each other in the list,
     in the order which `order( {}, headerMap )` gives. Any other placement needs it empty.
7. **The data.** `builtin_profiles.py` gets the values and orders above as constants beside `FETCH` and `SUBRESOURCE`,
   one set for each family, each with a comment naming the browser's release and source file. `derive_headers( )` builds
   the three kinds from them. The recorded names of a page load stay checked against the recording; the marks are added
   around them. The case maps get `Content-Length`, `Origin` and `Referer`. `derive_headers( )` keeps only the spellings
   of names which a page load has: take the names of all three kinds there, or Chrome and Edge lose `Origin`. For
   Firefox `connection` moves behind `origin`. `common_header_deviations( )` drops what is no longer true. What is left
   for these three families is:
   - the values of a fetch and an image come from the browser's source at that release, not from a recording;
   - an image can have another priority by its place on the page;
   - a page load's `origin` and `content-type`, which a form would send, go with the caller's own;
   - Chrome sends no `priority` over HTTP/1.1, and we do;
   - Chrome names an earlier open request as a new one's parent, and Firefox opens stream 3 first;
   - Firefox names a field by the last entry of that name in the HPACK tables (`:path` by 5), and we by the first (4).

   Then run `generate`, never editing the header by hand.
8. **The fidelity report.** The knob for `headersPriority` has to know which weight was asked for, and a later request
   on the connection cannot say it. So `ConnectionOpening` gets `askedHeadersWeight`: the driver notes there what the
   first request it opens carries, in `openWaitingStreams( )`, while the opening is under way. The report puts it into
   the profile's `headersPriority` before it compares; 0 means the profile's own. The note that `Content-Length` goes
   last over HTTP/1.1 is given only when the kind has no mark for it. What the report says of `Host` stays as CS-30 left
   it.

**Decided while planning; what would reverse each**
- *Two small gaps which the record lists are closed as well,* `:path` in the HPACK table and Firefox's `Connection`,
  because each is a line of data once the rest is there. So is the empty `DATA` frame, which the reading for this plan
  found. The others stay listed (the last two of step 7, and `close_notify`): each needs a new mechanism. Reverse: a
  server which is seen to look at one.
- *The hash is worked out at run time* and not stored as an order, because the caller's own fields change it. Reverse: a
  Chromium release which stops using that table. The refresh procedure gets a step which compares.
- *A caller's own field in a page load stays last,* as today. A browser has none there.

**Traps**
- *To look up first, from the review of CS-26 (2026-12-30), from memory there and not checked:* Firefox's
  `ProcessHeader( )` is said to send a field which is larger than half its table without indexing. If the source says
  so, a cookie piece of about 2,000 octets or more differs from ours, and Appendix B gets the line.
- Both drivers call `HeaderList::set( "Content-Length", … )`, which keeps the place it finds and takes the spelling it
  is given. That is the spelling of all three families over HTTP/1.1. Do not add another way to place it.
- `placed` is compared without case, and `content-length` is there twice for Firefox.
- The two marks of `content-length` never both apply. A body block of size 0 which is not null and which the *caller*
  gave is a body: its zero goes to `Body`.
- A streaming body goes out over HTTP/2 only, since the HTTP/1.1 driver refuses one. Where its caller named no length,
  none is sent, as today.
- The HTTP/2 layer's text goes into the connection key, the header layer's does not. The weight belongs to the header
  layer, so a page load and a fetch share a connection, as in the browser.
- Under a header profile which a program built, all of this is off unless it uses the new members.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `ChromiumHeaderOrder_VectorsTests` (h2profiles3) | pure: Appendix B's hashes and orders, the last two of which fail when the map's members are inserted in the order of the list | the class does not exist |
| `HeaderProfileRules_…` and `HttpClientProfiles_…` rows (h2profiles3) | each new rule, a `headerMap` in the wrong order among them, and the four texts loaded | the properties are unknown |
| `SessionHeaders_PlacesAreFilledTests` (httpclient14) | pure, `buildRequestHeaders( )`: every mark, with and without the field; one row for each line of step 3's list; under `ChromiumMap` a caller's `Accept`, `Accept-Language`, both, and `Accept` twice, against the orders of Appendix B.2 and with no default of theirs beside them; the anchor on a mark, and an anchor which names nothing | the marks do not exist |
| `Session_TheWeightFollowsTheRequestTests` (h2core2) | with `headersPriority.isSet`: three requests with weights 219, 146 and 0, the last of which gets the profile's own; without it: the same three carry no priority at all | one weight for all. The second half is a control |
| `HpackEncoder_PseudoHeadersTests` (h2core2) | `:path` `/` and `/x`, `:method` `GET` and `PUT`, twice each, under the three settings | `/x` and `PUT` are inserted, and `/` goes out by its index under each |
| `ProfileFidelity_TheOpeningsWeightIsTheAskedOneTests` (h2profiles6) | under `chrome`: a fetch opens the connection, then a page load on it; both reports say "Honored" for `headersPriority` | *a control* across the change-set, green today. Show once that it can fail, before step 8 is written: the weights come with the data of step 7, and then 220 is sent where the profile says 256 |
| `ProfileShapes_*` (h2profiles6) | CS-23's own cases, with their new data | the committed files hold the old shape |
| `ProfileVectors_*` (h2profiles5) | likewise | likewise |
| `ProfileShapes_FetchMatchesTheBrowserTests` (h2profiles6) | the fields of a fetch, an image and a page load, each with a cookie, `referer`, `origin`, `x-own` and a body, against the orders of this section, written out in the case | every row differs |

The last case is the one the standing condition asks for: it compares with the browser, not with what was sent before.
Write its expected lists by hand from this section, not from the program's output. If the maintainer brings the evidence
directory over (see the preconditions), compare them with `browsers_seen` as well, and say in the journal that it was
done.

**Existing tests which change.** Each changed expectation names its line of this section. For Safari none moves.
- `utf_baselib_h2profiles3/TestBuiltinProfileSources.h`, the match of each document with its source:
  - the page load (`:1262-1322`): the number of fields, `connection` in the second place, which Firefox no longer has,
    and the comparison by position, which has to pass over the marks;
  - the notes it requires (`:1408-1413`): five of the six are no longer true for these three families;
  - the values of a fetch and an image (`:1434-1460`): `accept`, `priority` and the names a kind carries.
- `utf_baselib_h2profiles4/TestBuiltinProfileComposition.h`: `expectedFields( )` (`:171-235`) leaves the marks out, and
  the weight it expects is the kind's.
- `utf_baselib_h2profiles5`: `contentLengthDeviation( )` (`TestFidelityReport.h:104`, `:1265`) is expected for a kind
  without the mark only, `ruleHttp2Knobs( )` gets one more line, and three `vectors-<family>.txt` move.
- `utf_baselib_h2profiles2/TestSessionProfileRegistry.h:278`: the count of fields, and two variations.
- `scripts/tests/test_impersonation_builtin_profiles_unit.py`: the cases on the header lists.

`utf_baselib_h2profiles/TestBrowserProfiles.h` goes on refusing `cookie` and `content-length` as ordinary defaults
(`:1993`), and gets the rows for the new properties; so does `TestHttpClientProfiles.h`.

**Documents:** Q8 of `l7-f-wiring-design.md` and Q3 of `l7-e-builtin-profiles-design.md` (reversed by decision D,
dated); D-L7-1 of `http2-l7-execution-plan.md` (the browser's own source counts where the recordings have nothing);
design §6.2, §6.5 and §6.7; `refreshing-the-builtin-profiles.md`: which files of each browser to read again at a
refresh, and the order's vectors.

**Commits:** 1 and 2; 3 and 4; 5; 6; 7 with 8 and all data files; the documents.

**Windows:** not owed beyond the ordinary matrix.

**What the implementation adds, 2026-12-30.**
- *The trap to look up is looked up:* Firefox 144.0 writes a field whose name, value and 32 octets come to more than
  half its table as a literal without indexing, and puts nothing into a table of less than 128 octets
  (`Http2Compression.cpp:1392`). Appendix B has the line. It is listed as a deviation and not built: it takes a cookie
  piece of about 2,000 octets to show, and a rule of its own in the encoder. Reverse: a server which is seen to look.
- The caller's own fields in a page load: last for Chrome and Edge, as decided. For Firefox they go ahead of the
  length, as in its other kinds, since its source has one order for all of them.
- Step 3 is one walk over the profile's list, and what goes where is decided by one question, whether a name is in the
  table (`isInTheTable( )`). `fidelityFacts( )` passes over the marks, and tells the report of the length's place.
  - An empty value among those which the table joins leaves its comma, as in Chromium.
  - The caller's own `priority` stays where the list has it, though Chromium and Firefox leave a page's own among its
    fields, and add theirs only if it is missing: a page hardly gives one, and a program has it from a browser's
    request, where it is last. Listed. Reverse: a page which is seen to give one.
  - An anchor counts where the list has it, also when its default does not go out, since there is nothing to compute it
    from. The caller's fields were last then, so this is a change for a program's profile without the new members.
- Step 4: `POST` and `PUT` have a due zero, never `PATCH`. The length of a streamed body goes through
  `RequestFields::setContentFields( )`, which refuses a second one as the drivers do.
- Step 6: the rules on marks and on the `headerMap` are three functions of `HeaderProfileRules`, which the loader asks
  as well, so each rule is written once. Two marks for `content-length` are the only entries which may share a name.
  The loader holds the names of a `headerMap` to its rules for names first.
- Step 7: `ENGINES` in `builtin_profiles.py` has the browsers' orders whole, marks included. A page load's order without
  its marks is held to the recording, so a refresh whose recording disagrees with the source stops the script.
- Two deviations of Firefox's go beside those which step 7 lists: `te` is no longer one, since the source shows that
  Firefox adds it for HTTP/2 alone, and the place of `connection` is the browser's.
- Three deviations come which step 7 does not list, read in the same sources (Appendix B has the places): the one on
  `priority`; that Chromium sends `sec-fetch-storage-access` with a cross-site request which has credentials, an image
  for example; and that Firefox joins a field which the page repeats.
- Step 8: the note on the length's place is given over HTTP/2 as well, since the driver does the same there and
  Safari's profile has no place for it. It says "the header layer" now, and not "a profile".
- `ProfileShapes_FetchMatchesTheBrowserTests` is two cases, `…MatchesChromeTests` and `…MatchesFirefoxTests`, each with
  a body and without one and over both protocols, and `ProfileShapes_AStreamedBodysLengthTests` stands beside them.
  `SessionHeaders_PlacesAreFilledTests` has the marks and the anchor, and
  `SessionHeaders_ChromiumsTableTakesTheCallersFieldsTests` the table. The weight in the record of an opening has a row
  in `utf_baselib_h2client13`.
- `FidelityReport_ARefusedOpeningReadsNotAvailableTests` (h2profiles5) asks for a page load now: a fetch joins the
  repeated fields it is made of, and the block would take more than one frame.
- At clang debug (a64) `utf_baselib_h2core2` is 25.3 MB, `utf_baselib_h2profiles3` 25.2 MB, `utf_baselib_h2profiles6`
  51.6 MB, `utf_baselib_httpclient14` 45.0 MB and `utf_baselib_h2profiles` 28.6 MB.

### CS-36 — the cookie jar keeps what a browser keeps

**Items:** 15, 33, N32. **Size:** M. **Shared core:** no. **Depends on:** nothing.

**Owns:** `httpclient/CookieJar.h`. Tests: `utf_baselib_httpclient2` (26.3 MB), in a new header beside its own; the
jar's existing cases are in `utf_baselib_httpclient`, which is full.

**Read first:** `CookieJar.h:200-310`, `:660-880`, `:1185-1300`, `:1328-1400`; RFC 6265 §5.1.1; RFC 6265bis §4.1.3, §5.6
and §5.7 (the draft which browsers follow).

**The change**

1. **A size limit (15).** A cookie whose name and value together hold more than 4,096 octets is refused with a new
   `CookieStoreResult::RejectedSize`. An attribute whose value is longer than 1,024 octets is ignored, and the cookie
   kept.
2. **The name prefixes (15),** with a new `RejectedPrefix`, compared without case as RFC 6265bis has it:
   - `__Secure-`: only with `Secure`, and only from an `https` URL;
   - `__Host-`: that, and no `Domain` attribute, and a `Path` attribute which is exactly `/`.

   Judge the attributes as `parseSetCookie( )` hands them over, before `setCookie( )` puts the default path in: a
   missing `Path` is refused, also where the default would be `/`. An empty `Domain=` counts as none, as it does today
   for every cookie.

   Nothing else changes for `http`: that it may replace a `Secure` cookie is a known limit (design §5.6).
3. **Control characters (N32).** A `Set-Cookie` text with an octet below 0x20 other than a tab, or with 0x7F, is refused
   whole, as `RejectedMalformed`.
4. **The limits (33).** `maxCookiesPerDomain( )` and `maxCookiesTotal( )`, both the getters and the setters, take the
   lock, and a setter applies the new limit at once: expired cookies first, then the least recently used. The one for a
   domain goes over every domain which is stored, not over one as `enforceCaps( )` does. The setters take an optional
   `now`, as `setCookie( )` and `removeExpired( )` do. The four lose their `NOEXCEPT`, like `size( )`.
5. **Dates (33).** RFC 6265 §5.1.1 ends a number with a character which is not a digit. `readNumberPrefix( )` and the
   seconds in `tryParseTimeToken( )` refuse one which a further digit follows. `2026 Dec 27 10:00:00 GMT` is then read
   as it is meant.
6. **`Max-Age` (33).** `tryParseSignedInteger( )` goes on through the rest of the text after it has reached its maximum,
   and refuses the value if something other than a digit follows.
7. **An expired cookie is gone (33).** `setCookie( )` drops the expired ones, under the lock, before it looks for the
   cookie it replaces. An expired `HttpOnly` cookie then no longer keeps a new one out, and does not hand on its
   creation time.

**Traps**
- Step 1 counts octets of the name and the value after trimming, without the `=`.
- `maxCookiesTotal( 0 )` is how the facade keeps no cookies at all. It has to go on meaning that.
- `Max-Age=-99999999999999999999` is still "delete it".
- A cookie without `=` and one with an empty name stay refused (RFC 6265, and the record's NEW-10).

**Browser profiles:** closer to the browser. Chromium holds a cookie to the same 4,096 octets and enforces the prefixes.

**Tests,** all pure, in `utf_baselib_httpclient2`

| Case | Set-up | Red today because |
|---|---|---|
| `CookieJar_SizeLimitTests` | 4,096 and 4,097 octets of name and value; a `Path` of 1,025 | all stored |
| `CookieJar_NamePrefixTests` | each rule of step 2, met and broken, in lower and in upper case, over `http` and `https`; `__Host-` without a `Path` for a URL whose default path is `/`, and with an empty `Domain=` | all stored. The last one stays stored |
| `CookieJar_ControlCharactersTests` | a line break, a zero octet, 0x7F and a tab, in name, value and attribute | the first three are stored. The tab is a control: it stays allowed |
| `CookieJar_LimitsApplyAtOnceTests` | ten cookies for each of two domains, one of them short-lived; then lower each limit, with a `now` at which that one has expired, and look at both domains | all are still there |
| `CookieJar_LimitsUnderTheLockTests` | one thread stores, another sets the limits, 1,000 rounds | *regression only;* ThreadSanitizer would show today's race |
| `CookieJar_DateNumbersEndTests` | the date above, `10:00:000`, a five-digit year; as controls the three ordinary formats | the first is read as 20 December 2027, and the next two are taken with their last digit cut off |
| `CookieJar_MaxAgeTailTests` | 20 digits with `junk` behind them; as controls 20 digits, `60junk`, and the negative one | the first is taken for the longest age there is. After, it is no number, as `60junk` is none today |
| `CookieJar_AnExpiredHttpOnlyCookieDoesNotBlockTests` | an expired `HttpOnly` cookie, then a new one through the non-HTTP entry; its creation time | `RejectedHttpOnly` |

**Existing tests which change:** none. The eleven cases in `utf_baselib_httpclient/TestCookieJar.h` were read: none has
a long cookie, a prefix or a control character, the limits are set before anything is stored, and the three which expect
`Removed` still get it, since the cookie they delete has not expired by itself.

**Documents:** design §5.6 (the caps, the prefixes), the class note.

**Commits:** 1 with 2; 3; 4; 5 with 6; 7.

**Windows:** not owed beyond the ordinary matrix.

**What the implementation adds, 2026-12-30.**
- `tryParseCookieDate( )` caught every exception to find a day which its month does not have, and took a lack of memory
  for one. It asks the calendar now ("Error Handling" in `AGENTS.md`).
- Step 2: a prefixed cookie which breaks its promise is refused ahead of the check on `HttpOnly` and on the domain.
- Two newer prefixes are enforced as well: `__Http-`, which asks for `Secure`, `https` and `HttpOnly`, and
  `__Host-Http-`, which asks for that and for all that `__Host-` does (draft-ietf-httpbis-layered-cookies-02 §4.1.3).
  Chromium 150 refuses a cookie which breaks either (`net/cookies/cookie_util.cc:342`). Firefox 144 has both
  (`netwerk/cookie/CookiePrefixes.cpp:37`), but takes the first prefix which fits, so that it holds a `__Host-Http-`
  cookie to `__Host-` alone. A browser which stores such a cookie would be a reason to take the two back.
- Step 6: the value stops growing once it is over the longest age, where it cannot overflow, and the caller cuts it
  down to that as before.
- An expired cookie is dropped now with every cookie which is stored, so the ones behind it move up without a copy: one
  which failed for lack of memory left the value of one cookie under the domain of another.
- *Found by the gate, and fixed here, since it was the open change-set:* the HTTP/2 driver could end a connection which
  had failed as one which was done. It throws the connection error once its GOAWAY is out (`chkFinishClose( )`). Where
  the server closed before that, or the write failed with its close, `onPeerClosed( )` ended the task without the error.
  Where the server read nothing, so that the GOAWAY never went out, the deadline of the drain ended it as a task which
  was cancelled (`http2-l4-review-record.md`, departure 2). All of them go through `closeNow( )` now. It is as old as
  the driver, and a row of CS-33 found the first, once in some hundreds of runs.
  `H2Driver_ARefusedResponseIsExplainedTests` (`utf_baselib_h2client19`) has each on every run now. The requests were
  told the right cause in every case.
- At clang debug (a64) `utf_baselib_httpclient2` is 26.9 MB and `utf_baselib_h2client19` 39.0 MB.

### CS-37 — the facade and `bl-tool` build a request with care

**Items:** 41 (the facade's half), N31, N20, 34, the facade's part of 7, and the note which 1 asks for. **Size:** M.
**Shared core:** no.
**Depends on:** CS-30 (same file), CS-33, CS-42a (the shared locale helper).

**Owns:** `httpclient/SimpleHttp2Task.h`; one function in `http/RequestFields.h`;
`src/local/apps/bl-tool/commands/HttpClient.h`, `HttpRequest.h` and the new `HttpCommandHelpers.h` beside them. Tests:
`utf_baselib_h2client18` (made in CS-33) for the facade; for the pure rules `utf_baselib_httpclient11`, which has the
other cases on `RequestFields`, and `utf_baselib_utils` (22.2 MB) for the tool's. The modules which have the tool's own
cases are full.

**Read first:** `SimpleHttp2Task.h:455-560`, `:560-600`, `:675-735`, `:762-900`; `HttpClient.h:285-335`, `:500-575`,
`:707-770`; `HttpRequest.h:105-200`; §3.3 and §3.6 of `l8-s8-1-compatibility-facade-design.md`; `core/Uri.h:640-760`.

**The change**

1. **Secure mode (41).** In secure mode `createHttpException( )` attaches `[REDACTED]` as the redirect's target. What a
   server says in its GOAWAY is kept out since CS-33.
2. **A timeout of zero (N31).** `createWrappedTask( )` looks at `m_timeout`, right after its question whether the task
   was cancelled before it was scheduled, which stays the first:
   - a millisecond or more, or `not_a_date_time`: as today;
   - less than a millisecond, zero, negative or `neg_infin`: a task which fails at once, as the old task's timer does,
     with the facade's own `TimeoutException` and `isTimedOut( )` set. No request is made. The session arms no timer
     for less than a millisecond (`HttpClientRequestConfig::isArmed( )`), so such a request would run without a limit;
   - `pos_infin`: `createRequest( )` gives the request a `totalTimeout( )` of zero, which means none.
3. **One way to build the URL (N20, 7).** `RequestFields::makeRequestUrl( scheme, host, port, path )`:
   - the path has to begin with `/`, and the host must not be empty: `net::Uri` can hold an empty one;
   - a host in brackets is taken as it is, and one with a colon gets them;
   - the port, by `std::to_string( )`, only when it is not the scheme's default;
   - first the text up to there, with `/` for the path, goes through `net::Uri::tryParse( )`. The result has to have
     this host, compared without case and without brackets, this port by `effectivePort( )`, and no user information.
     Otherwise, and when the text does not parse, an `ArgumentException` says that the host is not a host name,
     without echoing it;
   - then the whole text is parsed. What is wrong with a path is said by `parse( )` itself, as today, and does not blame
     the host.

   The facade's `createRequestUrl( )` and `bl-tool`'s `requestUrl( )` call it, the second with its message for the user.
   `m_remoteEndpointId` is written with `std::to_string( )` too.
4. **The tool's headers (34).** `HttpCommandHelpers::requestHeaders( headers, cookies, agent, hasContent )`, for both
   commands. It looks names up without regard to case:
   - `--cookies` and `--agent` replace a field of theirs, however it is spelled;
   - the content type is set only when there is content and the caller gave none.

   The old command goes on setting the process's default user agent for `--agent`, and drops a `user-agent` of the
   caller's in that case.

   The new header includes `http/Globals.h` and the string functions, and nothing of the new client or of `bl-tool`'s
   own options: `utf_baselib_utils` builds with every toolchain there is.

**Traps**
- In step 3 compare after parsing. A list of forbidden characters would miss one.
- `net::Uri::host( )` returns an IPv6 address without its brackets and in lower case.
- The facade's own timeout is measured from its scheduling. Step 2 returns before a session is asked for.

**Browser profiles:** not concerned; neither the facade nor the tool changes what a profile sends.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `SimpleHttp2_SecureModeHidesTheRedirectTests` (h2client18) | a 302 with a query in its target, once in `location` and once in the body's `href`, in both modes | the target is attached in the secure mode too |
| `SimpleHttp2_ATimeoutOfZeroTests` (h2client18) | a peer which answers at once: zero, 500 microseconds, negative and `neg_infin`; one with zero which was cancelled first, and has to fail as cancelled; beside the old task with zero. For `pos_infin` a probe derived from the facade reads `createRequest( ).totalTimeout( )` | the first four are sent and answered: three of them have no limit at all, and `neg_infin` gets the session's 30 minutes. After, they fail with a `TimeoutException`, and the peer sees nothing. `pos_infin` is handed on as it is and gets the 30 minutes too; after, the probe reads a zero |
| `RequestFields_RequestUrlTests` (httpclient11) | pure: `h`, `h/x`, `u@h`, `h?x`, `h#x`, `::1`, `[::1]`, `h:1`, an empty host, ports 80, 443 and 8443 under the grouping locale; and a path with a space, whose message must not speak of the host | the function does not exist; the first four of the odd ones are read as another host or path |
| `HttpCommandHelpers_HeadersTests` (utils) | pure: each rule of step 4, in two spellings | the function does not exist |

**Existing tests which change:** none. `HttpClient_TlsPostTests` (`utf_baselib_apps3`) posts without a content type of
its own and goes on seeing `text/plain; charset=UTF-8`; `HttpClient_RequestUrlTests` (`utf_baselib_apps4`) keeps its
rows; the redirect which `SimpleHttp2_SslStatusTests` reads is not in secure mode.

**Documents:** §3.6 of the facade's note: the default session's limits, 64 connections for each transport and 6 for each
HTTP/1.1 host, and that an idle connection makes room (1); a host which is not a host name is refused.

**Commits:** 3; 1; 2; 4.

**Windows:** not owed beyond the ordinary matrix.

**What the implementation adds, 2026-12-30.**
- The gate is the whole library, since `http/RequestFields.h` is outside `http2/` and `httpclient/`.
- Step 3: the check is on the host alone. With user information in it, a host does not come out of the parser as it went
  in, and a port which is added as digits to a host that parsed cannot change what it is.
- Step 3: the failure of a request in `bl-tool` names the endpoint from the URL too. A host which comes in brackets, as
  it may now, got a second pair there.
- Step 3: the port in the URL which the facade's failures name is plain digits as well, by `m_remoteEndpointId`.
- Step 4: the old command takes the caller's `user-agent` out by `HttpCommandHelpers::removeHeader( )`, and goes on
  setting the process's default.
- `HttpClient.h` caught every exception in three places and made each a mistake of the user's, a lack of memory
  included. It catches what the user can be at fault for, and keeps it behind the message ("Error Handling" in
  `AGENTS.md`).
- `SimpleHttp2_ATimeoutOfZeroTests` runs the old task against a server which never says anything. The one of the case
  speaks HTTP/2 alone and closes on the old task, at times before its timer, so 2 of 50 runs were red.
- At clang debug (a64) `utf_baselib_h2client18` is 54.4 MB, `utf_baselib_httpclient11` 32.1 MB and `utf_baselib_utils`
  22.3 MB.

### CS-38 — the old client checks what it writes, and judges three responses rightly

**Items:** 19, 40, 41 (its half), and its part of 7. **Size:** M. **Shared core:** yes, 69 modules include it: its own
gated change-set. **Depends on:** CS-42a. Without it, a task under a locale which groups digits cannot reach a test's
port at all.

**Owns:** `http/SimpleHttpTask.h`, one function of `http/SimpleHttpResponseRules.h`. Tests: the new module
`utf_baselib_http5`, and the new `src/utests/include/utests/baselib/RawHttpResponder.h`.

**Read first:** `SimpleHttpTask.h:95-165`, `:630-930`, `:905-960`; `SimpleHttpResponseRules.h:140-245`; the client's
own cases, `src/utests/utf_baselib_http/TestClientHttpTasks.h`, whole;
`notes/plans/issues/simplehttptask-locale-dependent-framing-record.md`; RFC 9112 §4, §6.3; the design's non-goals (this
client's behaviour stays as it is, but for what is wrong).

**The change**

0. *(tests only, a commit of its own)* `RawHttpResponder`, the peer which records one request and answers with given
   octets, moves unchanged from `TestClientHttpTasks.h` into the shared header. The scripted peer which
   `Http1DriverTestUtils.h` has would bring the new client's driver into the module.
1. **What goes into the request (19).** `initRequest( )` first checks, and throws an `ArgumentException` whose message
   names the part and does not echo it:
   - the method and each header's name are tokens, by `HeaderList::isValidHeaderName( )`;
   - the path holds no octet below 0x20 and no 0x7F, and the host none below 0x21 and no 0x7F;
   - each header's value and the user agent hold no octet below 0x20 but a tab, and no 0x7F;
   - a `Content-Length` of the caller's, in any spelling, is made of digits and names the size of the content. The task
     then writes one field, its own, and none of the caller's. It writes it also for an empty content when the caller
     gave a `0`, which goes out today;
   - there is no `Transfer-Encoding` of the caller's, in any spelling: nobody here applies one to the content, and an
     HTTP/1.0 request must not have one (RFC 9112 §6.1).

   `scheduleNothrow( )` turns the throw into the task's failure, before anything is resolved.
2. **`Host` (19)** gets brackets around an IPv6 address, and the port when it is not 80 for `http` or 443 for `https`.
   The port is `m_query.service_name( )`, which CS-42a has made plain. A small protected function returns the value, so
   that a derived probe can show it: no test can listen on port 80.
3. **The length (7)** is written with `std::to_string( )`.
4. **A response without header fields (40).** After the status line, read up to the next `CR LF` first. If that comes at
   once, the head is over. Otherwise read up to `CR LF CR LF` as today. Look at the line without taking it out of
   `m_response`: when a response has one field only, the end of that line is the beginning of what is read for next.
5. **No body can follow (40)** an answer to `HEAD`, or a 204 or a 304. Then
   - the length it states is not compared with what came, on both paths of `doReadContent( )`, the orderly end and the
     truncated TLS stream;
   - octets which come behind the head all the same, at once or later, count against the largest size and are dropped.
     `getResponse( )` is empty;
   - the getters go on giving the fields.

   So a `HEAD` which is answered with 200 succeeds. A 204 and a 304 fail as every status but 200 does in this client,
   with an `HttpException` which carries the status, and no longer as "truncated".
6. **Lengths which disagree (40).** Each `Content-Length` field has to be a number, and all of them the same one.
   Otherwise the request fails as "returned invalid response", as it does for one bad length today.
7. **Secure mode (41):** `createHttpException( )` attaches `[REDACTED]` in place of the redirect's target. A caller who
   needs it reads `tryGetResponseHeader( "location" )`.

**Decided while planning.** This client keeps its behaviour where nothing is wrong, as the design says:
- a space in the path stays allowed, and the class note says so (P5). It cannot add a header or a request, and the
  facade's note says that the old task writes a path as it was given. In this repository nobody passes one: `bl-tool`
  and the authorization service encode what they put into a path. Reverse: P5;
- a caller's own `Host`, `User-Agent` or `Connection` still goes out beside the task's. The length is another matter
  (step 1): a second one which differs moves the end of the request.

**Traps**
- The status line has been taken out of `m_response` when step 4 starts, its line break too. What is left there may be
  the whole response already.
- `m_responseLength` uses its largest value for "no length". Step 5 needs a flag of its own, not another special value.
- `foldField( )` is shared with the facade. Do step 6 in `doReadHeaders( )`, not there.
- After step 5 the task still waits for the server's close, which it asks for with `Connection: close`.
- A task can be run again, and then `initRequest( )` runs again. The checks belong inside it.

**Browser profiles:** not concerned.

**Tests,** all in `utf_baselib_http5`, against `RawHttpResponder`, and over TLS against `TlsEndingPeer`

| Case | Set-up | Red today because |
|---|---|---|
| `SimpleHttp_LineBreaksAreRefusedTests` | a line break, a zero octet and 0x7F in the method, the path, the host, a name, a value and the user agent; the responder must have read nothing | they are sent. The host fails too, but only in the resolver |
| `SimpleHttp_TheCallersFramingHasToAgreeTests` | a content of 5 octets with a `Content-Length` of the caller's: `5`, `4`, `abc`, `+5`, empty, in two spellings, and `5` in both spellings at once; no content with `0`, which is a control, and with `5`; a `Transfer-Encoding: chunked` | each goes out as it was given, beside the task's own. After, `5` and `0` go out once, and the others fail before anything is sent |
| `SimpleHttp_HostNamesThePortTests` | the responder's port, on the wire; by the probe: 80, 443 and 8443 for both protocols, and `::1` | the port and the brackets are missing |
| `SimpleHttp_NoLocaleReachesTheRequestTests` | the grouping locale, a body of 1,234 octets | `1,234` |
| `SimpleHttp_AResponseWithoutFieldsTests` | `HTTP/1.0 200 OK`, an empty line and a body; whole, and in pieces of every size from one octet to the length of the head | "End of file" |
| `SimpleHttp_NoBodyCanFollowTests` | `HEAD` with a length of 5; a 204 and a 304 with one; each with nothing behind the head and with five octets; over TLS with and without `close_notify` | with nothing behind the head each fails: after an orderly end with "The HTTP response was truncated", and over TLS without `close_notify` with the stream's own error (`SimpleHttpTask.h:849-889`). The five octets are taken for the content: `getResponse( )` has them |
| `SimpleHttp_LengthsWhichDisagreeTests` | 5 and 2, 2 and 5, 5 and `x`, the name in two spellings, and a body of the first length; 5 and 5 as a control | the first length is taken, and the request succeeds |
| `SimpleHttp_SecureModeHidesTheRedirectTests` | a 302 whose body has an `href` with a query, in both modes | the target is attached in the secure mode too |

**Existing tests which change,** both in `utf_baselib_http/TestClientHttpTasks.h`:
- `Client_SimpleHttpRequestFramingTests`: its first block pins a `Host` without the port (`:1809-1816`). Two comments
  say what is no longer so: that nothing is validated (`:1755-1757`), and that a caller's `Content-Length` would go out
  as a second one (`:1886-1888`). No block of it tests that;
- `Client_SimpleHttpSecureModeRedactionTests`: its opening comment counts four redactions, and there are five.

The two cases on a redirect's target (`:547`, `:592`) are not in the secure mode and stay.

**Documents:** a dated line in the locale record, whose subject is this client: its part of 7 is done, and other parts
are in CS-39 and CS-41; the class note of `SimpleHttpTaskT`, which today is nothing but its name: what is checked, that
a path is written as it was given and has to be encoded by the caller, a space included, and what becomes of a field
which the caller gives and the task writes too.

**Commits:** 0; 1; 2 with 3; 4; 5; 6; 7.

**Windows:** owed: 5 is about how a stream ends. **Gate:** the whole suite.

**What the implementation adds, 2026-12-30.**
- Step 5 has no flag. Whether a response can have content follows from the method and the status, which the task keeps,
  so there is nothing to reset. Step 4 has none either: what the read of the first line gives is its size, and 2 is the
  line break alone.
- `SimpleHttpResponseRules.h` does not change. Step 6 needs its parser as it is, and is in `doReadHeaders( )`.
- The status code went through the global locale as well, which neither step 3 nor finding 7 has. Where digits are
  grouped by a space, as in a French, a Russian or a Polish locale, "200 OK" is no number, and the client refused every
  response with a reason phrase. It reads the status line by the classic locale now
  (`SimpleHttp_NoLocaleReachesTheResponseTests`), and the grouping locale of the shared helper takes a separator.
- `net::formatEndpointId( )` writes the port in plain digits (`core/NetUtils.h`). Where the global locale groups
  digits, the client's `getRemoteEndpointId( )` said `127.0.0.1:46,487`, and so did the log. With it that file is one
  which this change-set changes, and one place there broke the rules on errors: `net::tryParseEndpoint( )` asked
  `std::stoul( )` in a `try` whether a port is one. It reads digits now, and nothing else. That ends a defect which
  `NetUtils_tryParseEndpointTest` had pinned: `host:12ab` was port 12.
- Where there is no host, `Host` stays empty, as it was. A port alone names no server (RFC 9112 §3.2), and CS-39
  refuses `:80`.
- A request for which there is not enough memory fails with `std::bad_alloc`. The stream kept that to itself, so the
  request went out cut short, and ended with a timeout. No case has it, since it takes a process without memory.
- A task cannot be run again, as the last trap has it: its base refuses the second run, before this change-set too. Only
  one whose request was refused can, and it has nothing to reset.
- `RawHttpResponder` moved unchanged, and then got one change: it looks at the codes of its socket. So do
  `RawFrameScriptPeer` and the fake proxy, by the same function, `utest::isClientGone( )`, and what a script of theirs
  throws is kept whole. All by the rules on errors in `AGENTS.md`, since these files change here.
- An IPv6 address goes into `Host` without its zone (`fe80::1%eth0`), which means something on the sending machine only
  (RFC 6874 §1).
- The caller's `Content-Length` has to be right for an empty content too: `abc` or nothing at all is refused there, not
  only a number which is not 0.
- `issues/devenv7-breaking-changes-release-notes.md` has an entry, since a server sees another `Host`, and requests
  which went out are refused.
- `utf_baselib_http5` is 33.9 MB at clang debug (a64).

### CS-39 — the HTTP server reads a request, and answers, by the RFC

**Items:** 20, 23 (the check), 35, 36, 39, 46, N15, N27, and the server's part of 7. **Size:** M.
**Shared core:** no code outside `httpserver/` but one check in the gateway (step 5). Eleven modules build the server:
its own gated change-set. **Depends on:** CS-27 (same file), CS-42a (the shared locale helper).

**Owns:** `httpserver/HttpServer.h` (the connection and the send task), `httpserver/Parser.h`, `httpserver/Response.h`,
`httpserver/detail/ParserHelpers.h`, and one check in `rest/HttpServerBackendMessagingBridge.h`. Tests:
`utf_baselib_http4` (made in CS-27), and the new module `utf_baselib_rest2` with one case. `utf_baselib_http` (44.5 MB)
holds today's cases and takes no new one.

**Read first:** the four files whole; `http/SimpleHttpResponseRules.h:58-245`;
`HttpServerBackendMessagingBridge.h:770-900`; `src/utests/utf_baselib_http/TestHttpServer.h:155-370`, `:578-1205`,
`:1312-1500`, `:2830-3085`; RFC 9110 §5.3, §5.5, §8.6, §15.3.5, §15.4.5; RFC 9112 §3.2.

**The change**

1. **Names and lengths without a locale (20).** `parseHeader( )` lower-cases the name with `str::ascii::to_lower_copy`,
   looks for white space around it with `str::ascii::is_ws`, and trims the value with `str::ascii::trim_ws_copy`. What
   the RFC allows around a value is the space and the tab. So a value which begins or ends in another control octet is
   refused, and no longer trimmed. The `Content-Length` goes through
   `SimpleHttpResponseRules::tryParseContentLength( )`: digits only. The two searches in `parse( )` become a `find( )`
   of the lower-cased constant: the constants of `HttpHeader` are in mixed case, and the map's names are not.
2. **`Host` (39).** The context keeps whether the request said `HTTP/1.1`. After the head has been parsed, such a
   request without a `Host` field gets a 400. HTTP/1.0 may leave the field out. In both versions the value has to be
   empty, or a host with or without a port; anything else gets a 400 too (RFC 9112 §3.2). The library's own parser
   judges that, not a list of characters: `net::Uri::tryParse( "http://" + value, uri )` has to say yes, and `uri` must
   have a host, which the parser does not ask for, and no user information, no path, no query and no fragment. So `h`,
   `h:8080`, `my_host` and `[::1]:80` pass, and `h/x`, `u@h`, `h?x`, `h#x`, `h:x`, `h:99999`, `[::1`, `a b`, `:80` and
   `:` do not. A comma passes, since RFC 3986 allows one in a name.
3. **The request target (39)** may hold only octets from 0x21 to 0x7E: a function of its own, since `isValidValue( )`
   lets a tab through, which a field value may have.
4. **Repeated fields (46).** A second field of the same name is
   - refused for every field of RFC 9110 which a request may carry and which holds one value, whether the server looks
     at it or not: `host`, `content-length`, `content-type`, `content-location`, `content-range`, `authorization`,
     `proxy-authorization`, `from`, `date`, `etag`, `last-modified`, `if-modified-since`, `if-unmodified-since`,
     `if-range`, `max-forwards`, `range`, `referer`, `user-agent`. And for `origin` and `transfer-encoding`;
   - joined with `; ` for `cookie`;
   - joined with `, ` for every other name. RFC 9110 §5.3 lets a recipient do so, and `X-Forwarded-For` needs it.

   An empty value adds nothing to the joined one, and no separator either, also when it comes first. Whether a joined
   value makes sense is for whoever reads the field (P10).
5. **Octets above 127 (46)** are accepted in the value of a received field. `isValidValue( )` stays strict and goes on
   judging what the server sends; the parser gets `isValidReceivedValue( )`.

   *The gateway's check comes first,* in the commit before: it writes the request's fields into a JSON document, and
   JSON is UTF-8. `prepareMessageDataBlock( )` refuses a value which is not valid UTF-8 with an `HttpServerException`
   which is user friendly and carries `errinfo_http_status_code( 400 )`; step 10 makes that the answer. The code base
   has no test for UTF-8, so write a small static one beside it: complete sequences only, no overlong form, no
   surrogate, nothing above U+10FFFF (RFC 3629 §4). Today the server refuses every such octet itself, so nobody loses
   anything. Without the check a backend would get a document which it cannot read: our writer copies the octets, and
   our reader refuses the whole document (`JsonParseInvalidUtf8IsRejected` in `utf_baselib_data`).
6. **The limits (N27).** While the blank line has not arrived, the last one to three octets at hand do not count if they
   could be its beginning (`CR`, `CR LF`, `CR LF CR`). The limit on head and body together (`Parser.h:112`) forgets the
   four octets of the blank line: a head and a body which are each exactly at their limit are refused. Add them. The
   record does not have this one; it was found while planning.
7. **The content type (23)** is checked in `getRequiredHeaders( )` as the custom headers are, by `isValidValue( )`, with
   a message which does not echo it. `Response.h` writes the length with `std::to_string( )` (7), and so needs neither
   `utils::lexical_cast` nor `core/Utils.h` (N15).
8. **No body where none may be (35).** A 204 and a 304 go out without content, and without `Content-Length` and
   `Content-Type`: for a 304 the server does not know the length which a 200 would have had. `headers( )` shows what is
   sent. `content( )` still returns what was given. An answer to `HEAD` keeps its fields and loses its body: `Response`
   remembers where its content begins (`headSize( )`), and the send task gets a flag and writes only that much. Both
   places which make a send task set it, `scheduleStdErrorResponse( )` too.
9. **An answer in any case (36).** In `continuationTask( )`, what `getProcessingTask( )` and `getResponse( )` throw is
   kept with `std::current_exception( )` and handed to `scheduleStdErrorResponse( )`, with the status of
   `getProcessingErrorStatusCode( )`. Both run the backend's code, which may throw anything, so this is one of the
   places where a broad catch is right. Get the response into a local variable before `detachStream( )` is called, so
   that the stream is still there: today both are arguments of one call, in an order which the language leaves open. A
   failure of the error response itself ends the connection, as today.
10. `getProcessingErrorStatusCode( )` honours a status from 400 to 599 which an `HttpServerException` carries as
    `errinfo_http_status_code`. Step 5 needs it, and CS-40 for its 413 and 503. Any other exception with such a status
    stays a 500: it came from a request of the backend's own (P11).

**Traps**
- `continuationTask( )` runs under the caller's queue lock: nothing in step 9 may block.
- A request which could not be parsed has no method: answer it with a body.
- Step 2 refuses requests which today work. It is the RFC's "MUST", and the legacy client, the new client and the
  examples all send `Host`. No test in the tree sends a raw HTTP/1.1 request without one.
- `str::is_space( )`, `str::trim( )`, `str::to_lower( )` and `str::iequals( )` take the global locale: step 1 leaves
  none of them in the two parser files.
- `utf_baselib_rest2` needs no broker. Its case runs the bridge against a stub messaging backend, as
  `RestServiceGatewayShutsDownWhenBackendDisconnectedTests` does. So it takes no `ImplTestMessagingUtils.cpp`, whose
  object alone is 44 MB.

**Browser profiles:** not concerned.

**Tests,** in `utf_baselib_http4` unless named

| Case | Set-up | Red today because |
|---|---|---|
| `HttpServerParser_NoLocaleReachesTheRequestTests` | the grouping and the hostile locale of the shared helper; the lengths `1,000`, `+5` and ` 5 `; a name in capitals which has an `I`; a value which ends in a comma | `+5` is accepted under every locale, and `1,000` under the first. Under the second the name is not found, and the comma is cut off. ` 5 ` is a control |
| `HttpServerParser_WhiteSpaceAroundAValueTests` | a vertical tab, a form feed and a `CR` at either end; as controls spaces and tabs | all are trimmed |
| `HttpServerParser_HostIsRequiredTests` | HTTP/1.1 without `Host`; the examples of step 2; as controls an empty one, two of them, and HTTP/1.0 without | the first is accepted, and so are the examples which are no host with a port |
| `HttpServerParser_TargetTests` | a tab; as controls 0x7F, 0x80 and an ordinary target | the tab is accepted |
| `HttpServerParser_RepeatedFieldsTests` | each row of step 4, in one spelling and in two; and an empty value, in the first place and in the second | all are refused. For the first row that stays so |
| `HttpServerParser_ReceivedOctetsTests` | 0x80 to 0xFF in a value; as a control a control character | refused |
| `HttpServerParser_TheLimitsTests` | a head of the limit, less one, and plus one as a control, whole and split at each of the last four octets; then with a body of its limit | split within the blank line the exact one is refused, and in two of the three splits the shorter one too. With the largest body both are refused |
| `HttpServerResponse_ContentTypeIsCheckedTests` | a line break in the content type | it adds a header |
| `HttpServerResponse_NoBodyWhereNoneMayBeTests` | 204 and 304, and 200 as a control: the octets, `headers( )`, `content( )` and `headSize( )` | a body and a length |
| `HttpServer_HeadIsAnsweredWithoutABodyTests` | `HEAD` and `GET` against a running server, one whose backend fails too, and the octets which arrive | the body follows |
| `HttpServer_AThrowingBackendIsAnsweredTests` | a backend whose `getProcessingTask( )` throws, then its `getResponse( )`; then an `HttpServerException` with 413, and an `HttpException` with 404 | the connection closes without an answer, and a 413 is a 500. The last is a control: a 500 before and after |
| `RestBridge_AValueWhichIsNotUtf8Tests` (rest2) | a request made by hand: 0xE9 alone, a sequence cut short, an overlong one, a surrogate; as a control `é` in UTF-8 | all go to the backend |

**Existing tests which change,** in `utf_baselib_http/TestHttpServer.h` unless named:
- `BaseLib_ParserHelpersParseHeader`, the block with 0xE9 (`:843-861`): the value is accepted now;
- `BaseLib_ResponseHeaderValidationTest`, the block with the same octet (`:1154-1166`): it stays refused, but the
  comment says that both directions share one rule and cannot part. Now they do, on purpose;
- `BaseLib_HttpServerBackendResponseHeadersTest`, part (a): the invalid header now gets a 500. Assert it, and correct
  the comment, which says that no response is written at all;
- `RestServiceSslGatewayResponseMetadataTests` (`utf_baselib_rest/TestRestDefault2.h:237-271`): the block on
  `/badcontenttype` pins a dropped connection. With step 9 it gets a 500, and with CS-40 a 502.

Those which repeat a field (`Authorization`, `Content-Length`) stay: both names are on the list of step 4. The block of
`BaseLib_ParserTest` on headers which are too large stays green with step 6: it passes the limit by six octets.

**Documents:** none in the design; the class notes.

**Commits:** 1; 2 with 3; 6; 7; 8; 9 with 10; the gateway's check; 4 with 5. **Check for N15:** compile a file which
includes only `Response.h`.

**Windows:** owed: the server's endings are among the cases which have failed there before.

**What the implementation adds, 2026-12-30.**
- Step 7 checks the names of custom headers against the server's own four by `HeaderList::equalsIgnoreCase( )`. That
  comparison went through the global locale as well, and there a name with an `I` would have got past it.
- Step 8: a 204 and a 304 have no content type to check, since none goes out.
- Step 9: `scheduleResponse( )` is the one place which makes a send task. What the backend throws is caught as a
  `std::exception`, as everywhere else in the tasks. Two more ways to go without an answer are closed: the continuation
  of the backend's task may throw, and a backend may return nothing, which ended the process.
- A failure which is answered ends in `scheduleStdErrorResponse( )`, and the log had only the redacted answer: "An
  unexpected error has occurred". It has the failure whole now (`HttpServer_AFailureIsLoggedWholeTests`).
- The text of a refusal no longer shows what was refused (`HttpServerParser_ARefusalDoesNotShowTheTextTests`). It showed
  a line without a colon, which can be a mistyped `Authorization`. And since step 5 an octet above 127 in a
  `Content-Length` would have got into the error document, which is JSON and could then not be read.
- The gateway reads the cookies by `str::ascii` as well (`RestBridge_NoLocaleReachesTheTokenTests`).
- `RestBridge_AValueWhichIsNotUtf8Tests` is the first case which cancels a request of the bridge without a broker, and
  ThreadSanitizer showed a race there, older than this change-set: the failure of a cancelled request was made among the
  arguments of the call which hands it to another thread, and the exception it is copied from counts the error infos
  which both share with a plain int. `makeCancelFailure( )` makes it first. And requests which were cancelled together,
  by the timeout or by the end of the bridge, shared one failure, into which the connection of each writes when it
  reports it, as with the requests of one connection in CS-33. Each gets one of its own
  (`RestBridge_EachCancelledRequestHasItsOwnFailureTests`).
- The cases on answers run the server's own connection task over a pair of sockets, without a server: it is the task
  which decides them. `HttpServer_AThrowingBackendIsAnsweredTests` has each exception in each of the three places, the
  processing task among them, and the statuses at both ends of the range.
- `RestBridge_AValueWhichIsNotUtf8Tests` has every boundary of RFC 3629's table, and looks at the message which the
  backend gets.
- `issues/devenv7-breaking-changes-release-notes.md` has an entry: some requests are refused now and others are taken,
  and some answers are others.
- The test helpers in the files which change here keep what they are told, by the rules on errors in `AGENTS.md`: a
  client's read ends with the peer's close and nothing else, and an exception in a thread is kept whole.
- At clang debug (a64) `utf_baselib_http4` is 29.3 MB, and `utf_baselib_rest2` 28.3 MB with its three cases.

### CS-40 — the gateway, the REST backend and the echo example

**Items:** 23 (the 502), 37, 38, N23, N24. **Size:** M. **Shared core:** no; its own gated change-set.
**Depends on:** CS-39.

**Owns:** `rest/HttpServerBackendMessagingBridge.h`, `rest/BaseRestServerProcessingContext.h`, two helpers in
`rest/RestUtils.h`, one predicate in `httpserver/Response.h`, `examples/echoserver/EchoServerProcessingContext.h`.
Tests: `utf_baselib_rest2` (made in CS-39; `utf_baselib_rest` is at 39.0 MB). No case there needs a broker: the bridge
and the server's contexts run against stubs.

**Read first:** `HttpServerBackendMessagingBridge.h:100-265`, `:345-460`, `:545-680`, `:770-1075`;
`BaseRestServerProcessingContext.h:175-280`, `:318-392`; `EchoServerProcessingContext.h:95-260`;
`src/utests/utf_baselib_rest/TestRestDefault2.h:43-335`, `:347-650`, `:815-880` (a stub backend), `:1206-1313`;
`TestRestDefault.h:500-575`.

**The change**

1. **A bad reply becomes a 502 (23, N23).** `getHttpResponse( )` answers one with the stock response for
   `HTTP_SERVER_ERROR_BAD_GATEWAY`, without anything of the backend's, and logs the reason at debug level. A reply is bad:
   - when its document does not read. A `try` goes around `deserializeBlockToObjects( )` and `castTo( )` alone, and
     catches what they throw for that: `JsonException` for a text which is no JSON and for a value of the wrong kind;
     `UserMessageException` for a property which has to be there and is not, such as `httpStatusCode` or `contentType`;
     `InvalidDataFormatException` and `BufferTooSmallException`. It logs the exception whole;
   - when what it says may not be sent. These are questions, asked before the `Response` is made: a content type or a
     header which the `Response` would refuse, a header which only the server may set, and two content types which
     contradict each other. The first two get a predicate in `Response`, which its own checks then use as well;
   - when its status is invalid. One below 200 is, as one above 599 is today: a 1xx is not a final answer. Today an
     invalid status becomes a 502 which carries the backend's body, content type and headers. A status of 0 goes on
     meaning that none was set.

   Any other exception is not the backend's fault, such as a lack of memory. It propagates and becomes a 500 (CS-39,
   step 9).
2. **A request which does not fit gets a 413 (37).** In `prepareMessageDataBlock( )` build the protocol part first. If
   it and the body together are larger than the block's capacity, throw an `HttpServerException` which is user friendly
   and carries `errinfo_http_status_code( 413 )`. Otherwise write the body, set the offset, and write the protocol part,
   as today. 413 has no name in `http/Globals.h`, which nearly every module includes: name it in the bridge. The status
   line then reads `413 Client Error`, as for every status which has no entry there.
3. **The table holds all of the gateway's own requests, and nothing else (N23, P18).**
   - *A place is reserved before the send.* `prepareMessageDataBlock( )` begins with a new `reserveRequest( id )`. Under
     the lock it throws the same kind of exception, with a 503, when the table already holds `MAX_REQUESTS_IN_FLIGHT`.
     Otherwise it puts in an entry which has no callback yet. So the limit is exact, and a request which is refused
     never reaches a backend. Under the same lock it asks `chkIfDisposed( )`, as `registerRequest( )` does. The check
     with which `prepareMessageDataBlock( )` begins today runs without the lock, and an entry which came in behind the
     disposal would stay.
   - *`registerRequest( )` finds that entry.* If the reply is there already it returns `false`, as today. If not, it
     stores the callback and the time, and sets `isRegistered`. When there is no entry an invariant is broken: throw an
     `UnexpectedException`.
   - *A message for any other id is dropped,* with a debug line: `completeRequestInternal( )` makes no entry any more.
     Each id of ours is in the table before its request leaves, so such a message is late, or not for us. Today it gets
     an entry which stays for 30 seconds and counts towards the limit. At the limit an early reply to a request of our
     own is thrown away: the backend has done its work, and the caller gets a timeout and may ask for it again. The test
     of the limit at `:398-421` goes, and so does `TIMEOUT_UNREGISTERED_REQUEST_IN_SECONDS`.
   - *The prune timer* looks only at entries which are registered and have no answer yet. One which is reserved lives as
     long as its task, whose destructor calls `closeRequest( )` and gives the place back, whatever has ended the
     request. An early reply is then no longer lost behind a send which takes more than 30 seconds.
4. **The first reply counts (N23).** `Info` gets `isCompleted`. `completeRequestInternal( )` serves both
   `completeRequest( )` and `closeRequest( )`, so the order in it matters. Behind the check for disposal, which stays
   where it is:
   - *first `discardInfo`, which is `closeRequest( )`:* it takes what is there, whether the entry is completed or not,
     and removes the entry. When there is none it does nothing and says nothing: the dispatching task's destructor
     calls it once more for every request whose reply was fetched;
   - *then an id which is not in the table:* step 3;
   - *then an entry which is completed:* a further reply or cancel is ignored, with a debug line;
   - *otherwise* the reply or the cancel is taken, and `isCompleted` set.
5. **The REST backend's own reply (37).** In `processingImpl( )` build the reply's protocol part first. If the two do
   not fit the block, make the reply anew: the error document for "the response is too large", as `processingImpl( )`
   makes its others, redacted or for GraphQL; and new metadata, with a status of 500, the JSON content type and none of
   the processor's headers, which may be what did not fit. Then build the protocol part again. Today the write throws
   and nothing is sent, so that the gateway's client waits for the timeout. A body which is by itself larger than the
   block throws a `BufferTooSmallException` in `processingSync( )` already, and is answered with a 400, as if the
   request were at fault. That type gets a 500 there. Its document stays the one which is made from the exception: a
   processor can overflow a block of its own too, so the type does not say that the response was too large.
6. **The content type which is required (38).** Compare the media type of the request with that of
   `m_requiredContentType`, both without their parameters, trimmed, and without regard to case. The message keeps its
   words and names the configured one. One small static helper in `rest/RestUtils.h` does the comparison.
7. **The echo example (N24).** Look the content type up without regard to case, and refuse a content type without a
   content whether the example is quiet or not. The pretty print of a JSON body stays in the part for the log, and a
   body which it cannot read is logged as it is: that is a `JsonException`, and with json-spirit a
   `UserMessageException` for a name which is there twice. For a request which came through the gateway the lookup finds
   the field for the first time, and none may fail because of what the log wants.
8. **An unknown failure is a 500 (P19).** `processingImpl( )` begins with a 400 for every exception which
   `updateHttpStatusFromException( )` does not know, one about a lack of memory included. The status is found in this
   order now, by one function in `rest/RestUtils.h` which only `processingImpl( )` calls:
   - the status which an `HttpServerException` carries as `errinfo_http_status_code`, from 400 to 599. So a processor can
     name it, for a `NotFoundException` without an error code for example. It is the rule of CS-39, step 10, and any
     other type with such a status does not count here either;
   - what `updateHttpStatusFromException( )` makes of the seven error codes it knows, unchanged;
   - a 400 for the types which the library throws when it reads or checks input, since in a processor that is mostly the
     request: `JsonException`, `UserMessageException` with what derives from it, `InvalidDataFormatException`,
     `ArgumentException` and `utils::bad_lexical_cast`. The type does not prove it: a processor which reads a broken file
     of its own answers 400 as well, unless it says otherwise;
   - a 500.

   The document in the body stays as it is. `BufferTooSmallException` (step 5) is one of the last kind.

**Traps**
- The block's layout must not change: payload, `offset1( )`, protocol part. `deserializeBlockToObjects( )` depends on
  it.
- An early reply, which comes before `registerRequest( )`, completes the reserved entry. It is the first reply and not a
  second one.
- The dispatching task goes only when its connection is over, after the answer has gone out. So a request which failed
  keeps its place until then. Leave it so: it is still an open connection of the server's.
- `Info::swap( )` names each member. A new one which it does not name is lost when an entry moves.
- `getHttpResponse( )` calls `closeRequest( )` first, and throws if there is no block at all. Leave both as they are: a
  missing block is the gateway's own fault, and a 500.
- `getProcessingTask( )` makes the send task at once and only the task before it decides whether it runs. A stub has to
  count the send tasks which ran, not those which were made.
- The health check goes round all of it. Leave it so.

**Browser profiles:** not concerned.

**Tests,** all in `utf_baselib_rest2`. The cases on the table use a probe derived from the bridge's shared state, which
the case makes by itself, without a bridge. So neither of the two timers runs unless the case calls it (`onTimer( )`,
`onCheckCancelRequestsTimer( )`), and the probe can read and change the entries. That has two consequences:
- *A request which gets no answer ends only by the case's own hand,* before the change and after it. Where the old code
  leaves one behind, the case waits, with a bound, until the request is over or its entry is registered. In the second
  case it sets the entry's time back by more than the request's timeout and calls `onTimer( )`.
- *The probe fills the table by itself,* straight in `m_requestsInFlight` and never through `reserveRequest( )`, so that
  the case means the same on both sides. The entries it puts in are registered ones with the present time: a timer call
  must not clear them away.

| Case | Set-up | Red today because |
|---|---|---|
| `RestBridge_ABadReplyIsABadGatewayTests` | the stub's reply has a line break in the content type, one in a header, two content types, no status, no content type, a string as its status, or 100, 199 or 600, each with a body; 0, 200 and 599 as controls | `getResponse( )` throws for the first six, for the first of them since CS-39. 100 and 199 go out as final answers, and the 502 for a 600 has the backend's body |
| `RestBridge_ARequestWhichDoesNotFitTests` | a body of the capacity less 16 octets; one of the capacity less 8 KB beside 48 KB of header fields; and one of 512 KB, as a control | the first two fail with `BufferTooSmallException`: a 500 |
| `RestBridge_TheTableHasOneLimitTests` | the probe fills all places but one. Two requests are prepared at the same time. The stub counts the sends which ran, answers each within its send, before it is registered, and lets no send end before each of the two was answered or refused. When both are over and their tasks gone, one request more | two sends, and the second one's answer is thrown away at the limit: it registers itself, and ends by its timeout. After: one send, whose request is served; the other request gets a 503; and the last one is served |
| `RestBridge_NothingIsKeptForAnUnknownIdTests` | a message for an id which nobody reserved; a reply to a request which has ended by its timeout; a cancel which was noted while its request waited, and is looked at when that has its answer. The last two come only when the request's task is gone: its destructor takes the entry with it | each leaves an entry in the table |
| `RestBridge_AnEarlyReplyIsKeptTests` | the stub answers within its send, and the send goes on; the probe sets the entry's time back by a minute and calls `onTimer( )`; then the send ends | the reply is pruned. Behind its send the request registers itself anew, and ends by its timeout. After, it has its reply |
| `RestBridge_APlaceComesBackTests` | a body which does not fit; a send which fails; a cancel while the request waits; a timeout; a reply which was fetched. The table's size is read twice: while the send runs and nobody has answered yet, in the first row behind the failure; and when the task is gone | 0 and 0, since nothing is reserved. After, 1 and 0 in each row |
| `RestBridge_DisposalAndASecondCleanupTests` | `reserveRequest( )` on a state which was disposed: it throws, and the table stays empty. As controls `closeRequest( )` a second time for a request whose reply was fetched, and for an id which never was there: no block, no entry, no line in the log | the function does not exist |
| `RestBridge_TheFirstReplyCountsTests` | two replies, a reply and a cancel, a cancel and a reply; and a reply before the registration, as a control | the last one counts |
| `RestServer_AReplyWhichDoesNotFitTests` | a processor which writes a reply of the capacity less 16 octets, one which sets a header of that size, and one which writes more than the capacity; as JSON and as GraphQL | no reply to the first two, and a 400 to the third |
| `RestServer_TheStatusSaysWhoseFaultItIsTests` | a processor which throws: each of the five types; a type derived from `UserMessageException`; `UnexpectedException`, `TimeoutException`, `std::bad_alloc`, a `SystemException` of another category; each of the seven error codes, one of them on a `JsonException`; an `HttpServerException` with 404, 503, 200 and none, and an `HttpException` with 404. As JSON and as GraphQL | 400 for all but the seven codes. After, 500 for the second group, for the `HttpException` and for an `HttpServerException` without a status from 400 to 599 |
| `RestServer_TheRequiredContentTypeTests` | `application/json`, `Application/JSON; charset=utf-8`, `application/json-patch+json`; and a server which requires `text/xml` | by prefix and by case, and always JSON |
| `EchoServer_ContentTypeWithoutContentTests` | quiet and not quiet, both spellings; and a body which is not JSON with a content type which says that it is | found in one spelling, and only when not quiet. The last fails in that spelling. In the lower-case one it is echoed today and has to stay so |

**Existing tests which change,** all in `utf_baselib_rest`; they pin today's behaviour on purpose, and say so:
- `RestServiceSslGatewayResponseMetadataTests` (`TestRestDefault2.h`): `/status/100` (`:233`) goes from
  `testForwardedVerbatim( )` to `testOutOfRange( )`, and the comment above it says that both ends are included; the
  block on `/badcontenttype` (`:237-271`), a 500 since CS-39, gets a 502. `/status/0`, 418 and 599 stay;
- `RestServiceSslRequestSizeEnvelopeTests`: 500 with `bl::BufferTooSmallException` becomes 413 with
  `bl::HttpServerException`. Its probes (`:564-593`) count a 413 as "refused before any messaging", and a 500 as a
  reply which did not fit, whose request the backend has seen;
- `EchoServerContentTypeHeaderLookupTests`: the second spelling now gives the 400 too, and its comment on the quiet mode
  goes;
- `RestServiceSslBackendAssortedTests`, the block at `TestRestDefault.h:503-571`. It says that the 400 cannot be reached
  through the gateway: now it is. What it says at its end about the lower-cased name needs a request with a content of
  its own;
- `RestUtils_HttpStatusMappingTests` (`TestRestDefault.h:36`) says that it mirrors `processingImpl( )`, with its 400. It
  mirrors `updateHttpStatusFromException( )` alone now: the comment goes, and its rows stay.

`RestServiceSslBackendRequestValidationTests` stays: it looks for "Unsupported" and "Content-Type" in the message, and
the server there requires JSON. No case holds that a message for an unknown id is kept (step 3).
`RestServiceSslGatewayInboundFilterTests` waits for the timeout of requests which are registered, and that stays.

**Documents:** an entry in `issues/devenv7-breaking-changes-release-notes.md`: a client of a REST server sees a 500 where a
400 came for a fault which was the server's own (step 8), and a client of the gateway a 413 where a 500 came for a
request which is too large (step 2).

**Commits:** 1; 2; 3 with 4; 5; 6; 7; 8.

**Windows:** not owed beyond the ordinary matrix.

**What the implementation adds, 2026-12-30.**
- Step 1: the `try` catches `JsonException` and `UserMessageException` alone. The other two types cannot come there:
  `processIncomingMessage( )` has read the same block with the same function before the reply gets into the table, so
  its offset and its broker protocol are good. What is left to go wrong is the reply's metadata.
- Step 1: a header which only the server may set is refused by the same predicate of `Response`,
  `isValidCustomHeader( )`, and the check of `Response` itself uses it as well.
- Steps 2 and 5: what has to fit is more than the sender writes. The broker puts the ids of both peers into the protocol
  part before it hands a message on, which takes 108 octets, and who the sender is in place of its token.
  `RestUtils::fitsBlock( )` leaves 1 KB of the block for that, on both sides. Without it, measured with a broker, a
  request which left 109 octets or less got a 500, and a reply like that was refused by the broker, so that the client
  waited until the timeout. A message which leaves between that and 1 KB is refused now although it would get through.
- Step 5: what a processor returns is checked within the `try` around it, so a reply which cannot be sent is a failure
  like any other. That covers two more ways in which the client was left to wait: metadata without a status or a content
  type, which the model does not write, and a header which is not UTF-8, which the broker does not read. A failure whose
  own text does not fit gets a document which says so, and keeps its status. `RestServer_AFailureWhichDoesNotFitTests`
  and `RestServer_AReplyWhichCannotBeSentTests` hold both.
- Step 7: the 400 of the example goes through the switch for redacted errors, like its other failures. Until now no
  client of the gateway could see it, and it had the whole dump.
- Step 8: a message without the metadata of its request stays a 400. The server's own check of it threw an
  `UnexpectedException` (`RestServer_ARequestWithoutItsMetadataTests`).
- The task of a request sets its next step under its lock, as the connection's task does. Without it, whoever asked the
  task itself for its state on another thread, as the cases here do, or cancelled it, could end the process
  (`RestBridge_ARequestCanBeAskedAtAnyTimeTests`). An execution queue does both under a lock of its own, so the gateway
  was safe. The broker's own dispatching task had the same gap (`messaging/BrokerDispatchingBackendProcessing.h`), and
  takes its lock too (`Tasks_TheBrokersTaskCanBeAskedAtAnyTimeTests`, in `utf_baselib_tasks2`, since the messaging
  modules are over the size target).
- Step 7: what the example logs of a request, unless it is quiet, no longer has the client's credentials: `Cookie`,
  `Authorization`, `Proxy-Authorization` and the token (`EchoServer_NoCredentialReachesTheLogTests`).
- Steps 3 and 4: `completeRequestInternal( )` is gone. `completeRequest( )` and `closeRequest( )` have nothing left in
  common but the lock and the look-up, and the order which step 4 asks for follows from that. `Info::swap( )` names
  `isCompleted`, although no entry moves today which has it set: an expired one is not completed, and a map which is
  swapped keeps its nodes.
- Step 7: the pretty print of a body goes through `json::` directly. The message model would also throw an
  `InvalidDataFormatException` for a body which is JSON and no message.
- `RestBridge_AnEarlyReplyIsKeptTests` has a reply more: one which is there and was not fetched yet when the timer
  comes. The timer must not take it.
- The cases on the table use a state without a bridge around it, `RestBridgeTestUtils.h`. A send of its backend does
  what the case says.
- At clang debug (a64) `utf_baselib_rest2` is 32.9 MB. `utf_baselib_rest` has come to 39.8 MB, just under the target,
  and takes no new case.

### CS-41 — a proxy's answer is read to its end and no further

**Items:** N16 with M33, N12, and the tunnel's part of 7. **Size:** S. **Shared core:** no: 32 modules, all of them the
client's.
**Depends on:** CS-33 (`core/PeerText.h`), CS-42a (the shared locale helper).

**Owns:** `HttpConnectNegotiationT` and one line of `TcpTunnelStageT` in `tasks/TcpTunnelStage.h`. Tests:
`utf_baselib_httpclient2` (26.3 MB).

**Read first:** `TcpTunnelStage.h:562-890`, `:1555-1590`; `TestTcpTunnelStage.h:840-1205`, `:1544-1760`; RFC 9110
§9.3.6, §15.2.

**The change**

1. **Read no octet too many (N16).** `nextRead( )` asks for as many octets as the end of the head still needs at least:
   4, less the number of octets at the end of `m_response` which already begin a `CR LF CR LF`. So a read never goes
   past the head, and what the origin sent behind it stays in the socket for whoever reads next: TLS, HTTP/1.1, or
   HTTP/2, whose server speaks first.
2. **Interim answers (M33).** A head with a status from 100 to 199 other than 101 is dropped, and the next one read.
   Eight of them, or `MAX_RESPONSE_SIZE` octets in all, are the limit: count these apart from `m_response`, which loses
   a dropped head. A 101 stays a failure. An interim head with octets behind it is refused as a 2xx with some is: after
   step 1 no read takes any.
3. **The refusal's text (N12)** goes through `PeerText::printable( reason, MAX_REASON_PHRASE_SIZE )`.
4. **The port (7)** in `renderAuthority( )` and in `m_originService` is written with `std::to_string( )`.
5. The class notes on "nothing past the header section" and on 1xx say the new rule and why. `READ_CHUNK_SIZE` has no
   user left and goes.

**Traps**
- `onDataRead( )` does not know how many octets it asked for, and must not begin to check: most of the pure cases feed
  it a whole answer at once. What it goes on refusing is octets behind the head of a 2xx. That is now a check on its
  caller, and the pure case for it stays.
- The number of reads grows to about a quarter of the head's octets. That is 10 to 50 small reads for each tunnel, once.
- `ReadSome` may return less than it was asked for. Work out the next number from what is there, never from what was
  asked.
- `CONNECT` names its port always, the default one too: that is the authority form (RFC 9112 §3.2.3). Do not use the
  rule of CS-30 for `Host` here.

**Browser profiles:** nothing is sent differently.

**Tests**

| Case | Set-up | Red today because |
|---|---|---|
| `TcpTunnelStage_ReadsNoOctetOfTheOriginTests` | the proxy writes its 200 and ten octets of the origin's in one piece; the task then reads them from the tunnel, in however many reads | *regression only:* the old code usually says "sent data past the end", but a read may stop before the ten octets. What is certain is in the third case |
| `TcpTunnelStage_InterimAnswersTests` | pure, and fed as the task does it, by the `length( )` of each step: 100 and then 200; 103, 103, 407; as controls nine times 100, two of 40 KB each, and 101 | a 1xx is taken for a refusal: the first one fails, and the second one names 103 in place of 407. The last three fail on both sides |
| `TcpTunnelStage_TheReadsAreExactTests` | pure: for a head cut after each octet, the `length( )` of the next step is what the end of the head still needs at least | 257, or what is left of the limit |
| `TcpTunnelStage_TheRefusalIsPrintableTests` | pure: a reason with a bare `LF` and an escape sequence, and one of 300 octets | the first two are in the message as they came. The long one is cut today as well, but nothing shows that it was |
| `TcpTunnelStage_NoLocaleReachesTheConnectTests` | pure: the grouping locale, port 8443 | `8,443` |

Also run the record's own case once by hand, HTTP/2 over cleartext through a `CONNECT` proxy which sends the origin's
SETTINGS with its 200, and note it in the journal.

**Existing tests which change:** in `TcpTunnelStage_HttpConnectNegotiationTests` the block on `100 Continue`
(`:1014-1034`): it now asks for more, and its comment, which says that a 1xx is a failure, goes. Two more comments say
what is no longer so: that octets behind a 200 cannot be legitimate (`:1061-1065`), and that the last read of a head
usually brings the beginning of the body (`:1084-1092`). Their blocks stay as they are, and so do the other whole
answers and the block on the limit, which asks only that `length( )` does not exceed what is left.

**Documents:** design §3.6 (the reader).

**Commits:** 1 with 2 and 5; 3; 4.

**Windows:** owed: the reads change size.

**What the implementation adds, 2026-12-31.**
- Step 1: the text of the refusal of octets behind the head names nobody any more. It said that the proxy had sent
  them, and now only a caller which hands over more than it was asked for can meet it.
- Step 2: the check of octets behind the head comes ahead of the count of the interim responses, for both kinds of
  response, so there is one such check.
- The five cases are in a file of their own, `TestTcpTunnelStageReads.h`. The pure ones feed the negotiation as the
  task does, with what it asks for and never more, and check how much of the answer was read. The probe of the module's
  other cases can read from the tunnel now.
- `TcpTunnelStage_NoLocaleReachesTheConnectTests` runs a tunnel, because the port which goes to `createSocket( )` is not
  seen in a pure case.
- Step 4: `ProxyConfig::proxyId( )` wrote the proxy's port through the locale as well. It is the identity by which the
  pool tells connections apart, so once the global locale had changed the same proxy was another one to it. The same
  case holds it. The two lines for the log which name the origin's port write its digits alone too.
- The record's own case was run by hand: HTTP/2 without TLS through a `CONNECT` proxy which sends the origin's SETTINGS
  in one piece with its 200. Before, the request failed each time, and now it is served. The review's probe is not on
  the host of this work, so it was written again.
- At clang debug (a64) `utf_baselib_httpclient2` is 27.2 MB.

### CS-42 — three small corrections in shared code

**Items:** 7 (the port given to the resolver), N30, N2. **Size:** S, in three parts. Each is in code which most modules
build, so each has a gate of its own, as the record's §7 asks. **Depends on:** nothing.

**CS-42a comes right after CS-23,** since five later change-sets (CS-30, CS-37, CS-38, CS-39, CS-41) test under a locale
which groups digits, and no task can connect to a test's port there today. The other two parts can go anywhere; their
place is at the end.

**Owns:** one line of `tasks/TcpBaseTasks.h`; `toString( )` in `core/Uri.h`; two comments. Tests: `utf_baselib_http2`,
`utf_baselib2` (27.2 MB), and the new `src/utests/include/utests/baselib/LocaleTestUtils.h`.

**The change**

- **CS-42a, the resolver's port (7).**
  1. *(tests only, a commit of its own)* `hostileLocale( )` and `GlobalLocaleGuard`, with the facet they use, move from
     `utf_baselib_utils/TestStringUtilsAscii.h` into the shared header, and `GroupingNumpunct` and `groupingLocale( )`
     from `TestSimpleHttpResponseRules.h` beside it, each in the namespace it has now. The copies which `utf_baselib2`
     and `utf_baselib_httpclient` have for themselves stay.
  2. `TcpBaseTasks.h:764`: `std::to_string( port )` in place of `utils::lexical_cast`. Under a locale which groups
     digits no connection to a port from 1000 up works today.
- **CS-42b, a path which looks like an authority (N30).** `Uri.h`, `toString( )`: when there is no authority and the
  path begins with two slashes, write `/.` before the path, as the URL standard does. `http:/.//a.example/p` then reads
  back as itself.
- **CS-42c, two comments (N2),** at `crypto/CryptoBase.h:664` and
  `src/utests/utf_baselib_h2profiles/TestTlsClientContext.h:527`, say that a root registered later is seen through a
  profile's context. It is not: `CryptoUtils_TrustedRootRegistrationOrdering` pins the opposite. Say what that case
  shows, and name it.

**Browser profiles:** nothing is sent differently.

**Tests**

| Case (module) | Set-up | Red today because |
|---|---|---|
| `TcpBaseTasks_TheResolverGetsAPlainPortTests` (http2) | a connector made under the grouping locale for port 8443 shows it in its `endpointId( )`, and another one connects to a listener on such a port | `8,443`, and "Service not found" |
| `Uri_APathWhichLooksLikeAnAuthorityTests` (baselib2) | `http:/.//a.example/p`, parsed; and `/.//a.example/p`, resolved against `http:/x`. `toString( )` of both is `http:/.//a.example/p`, and that parsed again has no host | it is `http://a.example/p`, which names a host |
| the same case, its controls | `/.//a.example/p` resolved against `http://h/x` is `http://h//a.example/p`; `/.//a.example/p` alone stays as it was written | green before and after: with an authority there is nothing to confuse, and `parse( )` removes dots only where there is a scheme or an authority |

**Existing tests which change:** none. The two headers of `utf_baselib_utils` which had the helpers include the shared
one.

**Documents:** a dated line in `simplehttptask-locale-dependent-framing-record.md`, with CS-42a.

**Commits:** one for each part, and one for the move in front of CS-42a.

**What the gate of CS-42a found, 2026-12-29.** `Http1Driver_TeGoesOutOnlyBesideAConnectionFieldNamingItTests` of
`utf_baselib_httpclient11` was red in that gate, at gcc release. It is older than CS-42a: at clang debug it was red in 19
of 800 runs with the old header and in 6 of 200 with the new one, and at gcc release in 41 of 800 with the new one
(`http2-l0-state/logs/cs42a/httpclient11/`). It sent six requests on one connection, and the driver gives a connection up
when a response is complete while its own write still counts as running (CS-23, "What the implementation found"). What
counted on such a connection was found in two modules, and is changed in both:
- in `utf_baselib_httpclient11` that case and `Http1Driver_AnAgreeingHostGoesOutAsTheUrlsAuthorityTests`, which are not
  about using a connection again. Each of their requests has a connection of its own now;
- in `utf_baselib_httpclient3` four cases which are about it, red in 29 of 1,400 runs at clang debug and in 43 of 1,400 at
  gcc release (`http2-l0-state/logs/cs42a/review3-evidence/httpclient3-as-it-is.txt`). They ask up to five connections
  now, and stop at the first which can be used again. A driver which reads the response wrongly says no on each.

The driver stays as it is: `h01-reuse-verdict-design.md` accepted what is left. The rule for new cases is in §1.

**What CS-42b and CS-42c add, 2026-12-31.** The case has a third way to such a path, `http:/x/..//a.example/p`, where
the dot segments stand elsewhere, and three more controls: an empty authority, one slash, and a URI without any. The
comments say when the store is filled, since that is why a root which comes later is not in it.

By the rule on errors, which covers every file a change-set changes (§1), three places beside the comments changed too.
The server's ALPN callback (`crypto/CryptoBase.h`), which only test peers use, answered "nothing selected" when
something in it failed. It gets its list as its argument now, so nothing in it can fail, and the cases of
`utf_baselib_h2client3` hold its three answers. In `TestTlsClientContext.h` one helper kept only the `what( )` of an
exception which it did not expect, and another one only that a handshake had failed. Both let the failure out whole.

**Windows:** not owed beyond the ordinary matrix. **Gate:** CS-42a, the whole suite. CS-42b, every module which includes
`core/Uri.h`, in all three cells. CS-42c, only text: the modules of the two files, at clang debug.

### CS-43 — the texts which say what is not so

**Items:** 8 (decision A), the rest of N25, 16 (the plain `http://` URL through a proxy), and the final sweep. **Size:**
S.
**Depends on:** every other change-set: it lands last.

Most texts change with the code they describe, in the change-set which owns that code. What is left is here. No code
changes, but for the comment which CS-31 takes along.

| Where | What it says | What it has to say |
|---|---|---|
| `httpclient/ClientTypes.h:212-218` (with CS-31's last commit) | HTTP/2 sends the priority in a `PRIORITY_UPDATE` frame | It orders this client's own uploads and is never sent. A caller who wants the server to know writes a `priority` field, which goes out as it is; under a browser profile that field takes the place of the browser's own value |
| `http2-design.md` §12, "Per-request priority" | yes; RFC 9218 | the client's own uploads only; the field and the weight of a profile |
| `l8-s8-3-traceability-record.md:148`, the Priority row | yes, by the upload scheduling | the same, dated |
| `http2-design.md` §4.7 | `ORIGIN` frames are parsed and recorded | they are ignored, as an unknown frame is |
| §5.3, "Backpressure" | a connection never holds more than its window | except what a finished stream left unread: its credit goes back while its data may still wait in the request's queue. Each request is held to `maxOutstandingResponseBodySize` |
| §5.4 | "never over-dispatch"; a retry goes to another connection; three attempts | with CS-25: the limit is stated, and a request over it waits in the driver; a retry may use the same healthy connection; four attempts, one and three retries |
| §5.7 | the pool's bound covers the preface | it ends at `Ready`, which is published before the preface is written. The connect deadline covers the preface |
| §12, "Proxies" | yes | and that a plain `http://` URL also goes through `CONNECT`, which Squid's default configuration refuses for any port but 443. The absolute form is not implemented until someone needs it |
| `http-content-decoders-deferral.md` | nothing of the review | the first decoder has to bring M27 (a 206 is not decoded), M28 (the ratio's rounding), and what is left of NEW-16: the decoders' own limit |

**The final sweep.** Search `notes/plans/` for every identifier of the record: findings 1 to 46, N1 to N34, decisions A
to D, the H, M, L and D numbers of Astra's review and the NEW numbers of Carbon's. Every statement about the present
either says what landed and in which commit, or is dated history. Then:
- the record's §1 gets a column with the commits of each finding, and its status line says that it is closed. A finding
  which several change-sets share is closed when the last of its parts has landed (Appendix A lists them);
- the consolidated owed list, `issues/astra-remediation-owed-work.md`, which every change-set has kept (§1), is read
  once more against what landed;
- the design's security summary (§7) is read once more against what changed;
- `windows-matrix-handoff.md` has everything this plan owes Windows (§7 of this plan), and each part stays open until
  the matrix has run and its results are there;
- this plan's status line and map say what has landed, and that the Windows part is open;
- what might become an item of the issue list, `issues/README.md`, is proposed to the maintainer, who alone adds to it.

**Test:** none. Read each changed paragraph beside the code it describes.

**Commits:** one for the texts, one for the sweep.

**What the implementation adds, 2026-12-31.** What the sweep found beyond the table:
- Every finding and nit of the record had its dated line already, but for N4 and N17, which only point to a finding. The
  statuses of the record and of this plan are new, and `http2-implementation-plan.md` names this plan now.
- Design §5.4 still said that nobody counts the attempts of a request which was dispatched, with the correction only in
  the paragraph behind it. Both are one text now, which also names the case that holds it: the control which it named
  asserts the opposite since 2026-09-24. §5.7's rule on a cancel is that of HTTP/2 alone, and says so. §7 has a bullet
  on what this plan changed.
- Design §7 and `issues/l8-s8-3-traceability-record.md` still called the Windows runs of R01 and R03 owed, and
  `http2-implementation-plan.md` those of L0 to L6. They were made on 2026-09-29.
- `issues/astra-remediation-owed-work.md` calls nothing open which this plan has done. Two of its rows leaned on code
  which this plan changed, and have a dated note: 9, since CS-24 encodes a request only when a write takes it, and 11,
  whose header four change-sets have touched.
- The Windows list named the changed cases for tier 3, and not all the new ones. They were found by comparing the
  inventory of `4c7aea0` with today's, and the number of checks of every case in the modules which changed with the
  committed passes. AL1 has them, and AL2 those which came between the capture of the passes and `4c7aea0`.
- Comments in seven headers said what is no longer so, and are corrected: `ClientConnection.h`,
  `ClientConnectionTaskBase.h`, `ClientTypes.h` and `ConnectionPool.h` under `httpclient/`, `HeaderList.h` and
  `SimpleHttpResponseRules.h` under `http/`, and `crypto/CryptoBase.h`. No line of code changes. Three of them are core
  headers, so the gate is the whole library.
- `getStatusLine( )` (`http/Globals.h`) writes a status which has no phrase of its own through the locale. A status has
  three digits, and one locale of glibc 2.39 groups fewer, `unm_US`: a program which installs it answers `4 13` for 413.
- ThreadSanitizer had 578 reports on the order of locks in one run of three cases of `utf_baselib_rest`, with a real
  server and broker (CS-40's review). In 491 of them one lock is that of a task which a queue is just starting, and in
  79 that of a task whose block has just been sent. Neither task waits for anything then, so these cannot close, like
  those of `issues/async-executor-tsan-inversion-record.md`.
- **The other 8 are a real deadlock,** in core and as old as the repository. An acceptor which starts, or which ends by
  itself, holds its own lock and waits for its control token's (`scheduleTask( )` and `continueAfterStoppedAccepting( )`
  of `TcpServerBase`), while the cancel of the token holds that one and waits for the acceptor's
  (`tasks/SimpleTaskControlToken.h`). If the end and the cancel begin within about 0.1 ms, as may happen when a gateway
  is told to stop just as its broker goes away, the server never stops. A probe which stops one server after the other
  hung in 12 of 12 runs, at the 48th server at the latest.
- Put to the maintainer: the deadlock and `getStatusLine( )` as a small core change-set of their own, or as items for
  `issues/README.md`. A patch with a case for each is ready (`http2-l0-state/logs/cs43/review2`). And for that list, the
  interface change of the owed list's row 11. *The first two were taken the same day:* CS-44.

### CS-44 — a server and its control token stop together

**Items:** none which the record lists. The review of CS-43 found the first one in ThreadSanitizer's reports, and the
second one, which is of finding 7's kind, beside it. The maintainer took both on 2026-12-31. **Size:** S. **Shared
core:** yes. **Depends on:** nothing.

**The change**

1. **`SimpleTaskControlToken::requestCancel( )` calls the tasks without its own lock.** It takes the list under the lock
   and cancels behind it. An acceptor which ends by itself holds its own lock while it takes itself off that list, and
   the cancel waits for the acceptor's lock, so with both held neither ended: the server never stopped. One which starts
   puts itself on the list in the same way. The broker's is on it already by then (`BrokerFacade`), so a cancel at that
   moment hung as well. One guarantee gets weaker. A task which takes itself off the list while the token is being
   cancelled can still get the cancel. For an acceptor that is a cancel like any other, and a task which has ended
   ignores it.
2. **The server writes a status by `std::to_string( )`:** in the status line where it has no phrase of its own
   (`getStatusLine( )`, `http/Globals.h`), and in the body of the stock response (`httpserver/Response.h`).

**Traps**
- `registerCancelableTask( )` goes on not asking whether the token was cancelled. `Tasks_SimpleTaskControlTokenTests`
  pins that on purpose.
- An acceptor cancels the token with its own lock held, and waits there for the locks of the others on the list. That
  stays, and cannot close, also when several end at once: each takes itself off the list before it takes the list, so it
  can wait only for one which takes it later, and no circle comes of that.
- The timers which cancel a token hold their own lock meanwhile. The proxy holds that of its state as well, and cancels
  also from the task which announces a new peer (`ProxyBrokerBackendProcessingFactory.h`). That cannot close either:
  nobody who holds the lock of an acceptor, or of one of its connections, waits for one of these. It has to stay so.

**Browser profiles:** not concerned.

**Tests**

| Case | Set-up | Red today because |
|---|---|---|
| `Tasks_ControlTokenCancelsWithoutItsLockTests` (`utf_baselib_tasks2`) | a task which, while the token cancels it, lets another thread take a task off the token's list, for ten seconds at most | the other thread gets there only behind the cancel |
| `HttpServerResponse_TheStatusIsPlainDigitsTests` (`utf_baselib_http4`) | 404 and 422 under a locale which groups digits by twos | `4,22` in place of 422, and `4,04` in the first one's body. Its status line is a control |

The race itself is not in a case, since red it would be a hang. A probe which stops one server after the other hung in
15 of 15 runs, at the 48th server at the latest, and ends 3,900 servers with the change
(`http2-l0-state/logs/cs43/review2`). Another one has a proxy lose its broker just as its server is told to stop, with
its clients busy: it hung, and has ended in 12 of 12 runs with the change (`http2-l0-state/logs/cs44/review2`).

**Documents:** design §7, section 19 of `issues/devenv7-breaking-changes-release-notes.md`.

**Windows:** not owed beyond the ordinary matrix.

### CS-45 — no message waits for a timer

**Items:** none of the record's. The review of CS-44 found the first one, and the second one has the same pattern. The
maintainer took both on 2026-12-31. **Size:** S. **Shared core:** yes: every messaging client and every broker uses the
first one. **Depends on:** nothing.

**What was wrong.** Two tasks take turns between work and a timer, and what is asked of them meanwhile cancels the
timer. A cancel does nothing to a timer which does not run yet, and a task which starts again forgets one which came
before (`tasks/TaskBase.h`, `scheduleNothrow( )`). So what came between the choice of the timer and its start waited for
the whole interval.
- *The connection which pushes messages* (`messaging/TcpBlockTransferClient.h`), of a client to its broker and of a
  broker to its clients, waits for its heartbeat, 30 seconds by default. It tells a sender that a message is sent in
  just that gap. So a sender which pushes its next message from the callback met it every time. The connection's own
  task forgot a cancel in the same way, and did one more exchange before it ended.
- *The task of a conversation* (`messaging/asyncrpc/ConversationProcessingTask.h`) waits for a second by default. The
  processing takes one message at a time, so the second of two which came together waited as well. So did an
  acknowledgment which came when the processing had looked for one already, and a message which had come while the
  conversation was busy with another, once it was done with that.

**The change**

1. **The connection** asks once more, when the timer has started, whether a message, a heartbeat or a cancel has come,
   and ends the wait if so. It repeats a cancel to its own task too, but not to the protocol shutdown.
2. **The conversation's task** does the same for a cancel, and for a message which the conversation would take now. It
   asks the conversation, which has a new function for that, `messagesToTake( )`
   (`messaging/asyncrpc/ConversationProcessingBaseImpl.h`).

**Traps**
- The connection chooses the timer only when it has no message, so what it finds behind the start came in the gap. A
  conversation leaves messages lying while it is busy with another, and then it has none to take. One with an
  `onProcessing( )` of its own can leave them lying at any time. So the timer waits where no message has come and none
  was taken since it was started last. Without that, such a task made 52,000 turns in a second.
- The messages cannot be counted from outside. One turn of the processing takes none where an acknowledgment has to be
  sent first, and two where the first is the acknowledgment which it waits for.
- A timer which has never run keeps an early cancel. A test has to let it run once.

**Browser profiles:** not concerned.

**Tests,** both in `utf_baselib_tasks2`, without a network: the case does what the task's queue does.

| Case | Set-up | Red today because |
|---|---|---|
| `Tasks_NothingWaitsForTheHeartbeatTests` | a message, a heartbeat and a cancel, each right before the timer starts, with an interval of two minutes, and a cancel right before the connection's own task starts; as controls a message while the timer runs, and the protocol shutdown | each waits for the interval, and the connection's own task does not know of its cancel |
| `Tasks_NothingWaitsForTheConversationsTimerTests` | the library's own conversation: a message right before the timer starts, two together, one while the processing starts, an acknowledgment while it runs, a second one behind the first, one while the conversation is busy with another, and a cancel; as controls a message while the timer runs, a timer with nothing to do, and a message which is left lying | each but the controls waits for the interval |

With a real broker and one client, every message which was sent from the callback of the one before took 30 seconds, and
takes a millisecond now (`http2-l0-state/logs/cs44/review2`).

**Documents:** section 20 of `issues/devenv7-breaking-changes-release-notes.md`.

**Windows:** the size of `utf_baselib_tasks2` on x86 debug, which is about at the target now
(`issues/windows-matrix-handoff.md`, AM1).

## 7. What this plan owes Windows

The rule of the project: a change to how a transport ends is not proved by a Linux run (`AGENTS.md`, "Networking Error
Codes Are Not Portable"). Put these into `issues/windows-matrix-handoff.md` as one section, each as its change-set
lands.

| From | Why | What to run, `win-x64` and `win-x86`, msvc and clang |
|---|---|---|
| CS-23 | the files hold on every flavor, and the code with which a cancelled connection ends there | `h2profiles5`, `h2profiles6`, 50 runs of `ProfileShapes_*` |
| CS-24 | a peer's close now decides between success and failure (4), and what is retryable (12) | `h2client2`, `h2client6`, `h2client16`, `h2client17`, 50 runs of `H2Driver_ACompleteResponseSurvivesThePeersCloseTests` |
| CS-25 | on `win-x86` a `std::size_t` has 32 bits, and a server may state a limit of 2^32 - 1 (step 2) | `h2client4`, `h2client17`; `win-x86` is the one which can show it |
| CS-29 | the resolver's own reading of `127.1` | `HostSpelling_…`, and one `getaddrinfo` of each spelling |
| CS-32 | a cancel shuts the socket down (45) | `httpclient16`, `httpclient12`, `h2profiles6`, 50 runs of the TLS case and of `ProfileShapes_*` |
| CS-38 | where a response without a body ends (40) | `http`, `http3`, `http5` |
| CS-39 | the answer after a backend's failure (36), the shorter answers (35) | `http`, `http3`, `http4`, `security3` |
| CS-41 | many small reads (N16) | `httpclient2` |
| all | the sizes of the eleven new modules on `win-x86-vc143-debug` and `win-x86-ccl16-debug` | `make utests-sizes` |

## Appendix A. What becomes of each item

| Item | In | Item | In |
|---|---|---|---|
| 1 | CS-25, CS-37 (its note) | 24 | CS-30 |
| 2 | CS-28 | 25 | CS-24 |
| 3 | CS-24 | 26 | CS-26 |
| 4 | CS-24 | 27 | CS-26 |
| 5 | CS-25 | 28 | CS-31 |
| 6 | CS-31 | 29 | CS-27, CS-28 (PING), CS-31 (request) |
| 7 | CS-42a (the resolver), CS-30 (both drivers), CS-37, CS-38, CS-39, CS-41, CS-44 (the server's status) | 30 | CS-25, by P13 |
| 8 | CS-31 (the type's comment), CS-43, by decision A | 31 | CS-34 |
| 9 | CS-33 | 32 | CS-31 |
| 10 | CS-30, CS-35 | 33 | CS-36 |
| 11 | CS-30 | 34 | CS-37 |
| 12 | CS-24 | 35 | CS-39 |
| 13 | CS-26 | 36 | CS-39 |
| 14 | CS-30 | 37 | CS-40 |
| 15 | CS-36 | 38 | CS-40 |
| 16, spaces in a field | stays as it is, by decision C; CS-33 says why it failed | 39 | CS-39 |
| 16, status line | CS-32, by decision B | 40 | CS-38 |
| 16, trailing dot | CS-29 | 41 | CS-38, CS-37, CS-33 (the server's text) |
| 16, `http://` by a proxy | CS-43 | 42 | CS-25 |
| 16, PING limit | CS-26 | 43 | CS-35, by decision D |
| 17 | CS-26 | 44 | CS-35, by decision D |
| 18 | CS-30 | 45 | CS-32 |
| 19 | CS-38 | 46 | CS-39 |
| 20 | CS-39 | | |
| 21 | CS-25, CS-24 | | |
| 22 | CS-24 | | |
| 23 | CS-39, CS-40 | | |

| Nit | In | Nit | In |
|---|---|---|---|
| N1 | CS-30 | N18 | CS-25 |
| N2 | CS-42c | N19 | CS-32 |
| N3 | CS-31 | N20 | CS-37 |
| N4 | is finding 24 | N21 | CS-24 |
| N5 | CS-24, CS-32 | N22 | CS-34 |
| N6 | CS-31 | N23 | CS-40 |
| N7 | CS-31 | N24 | CS-40 |
| N8 | CS-26, CS-32 | N25 | CS-26 (the first point), CS-25, CS-43 |
| N9 | CS-26 | N26 | CS-25 |
| N10 | CS-26 | N27 | CS-39 |
| N11 | CS-26 | N28 | CS-29, CS-31 |
| N12 | CS-41 | N29 | CS-26 |
| N13 | CS-31 | N30 | CS-42b |
| N14 | CS-32 | N31 | CS-37 |
| N15 | CS-39 | N32 | CS-36 |
| N16, with M33 | CS-41 | N33 | CS-25 |
| N17 | is finding 42 | N34 | CS-23 |

**Not planned, as the record decides** (its §9 and §10), and not taken up here:
- *real, without a fix:* M10, M15, M17, M47, L01, L03, L05, L09, L10, L11, L12, L15; NEW-09, NEW-12, NEW-13, NEW-17.
  Half of M47 is fixed on the way all the same: an early reply of the gateway's is no longer kept for 30 seconds only
  (CS-40, step 3);
- *with the first content decoder:* M27, M28, and NEW-16's second half (CS-43 writes all three into that decision's
  record);
- *do not hold:* NEW-03, NEW-04, NEW-16's first half;
- the parts of M36, M37, NEW-05, NEW-06, NEW-08 and NEW-10 which the record leaves out;
- the known limits of its §8.

**Found while planning, and not in the record.** Each is small, and lies in what a change-set touches anyway:
- a request whose head and body are each exactly at the server's limits is refused (CS-39, step 6);
- the gateway's 502 for an invalid status carries the backend's body and headers (CS-40, step 1), and a REST backend
  answers its own oversized reply with a 400 (CS-40, step 5);
- the old client sends a `Content-Length` of its caller's beside its own, whatever it says, and a `Transfer-Encoding`
  which it does not apply (CS-38, step 1; Astra's second review);
- Firefox ends an empty `POST` with an empty `DATA` frame (CS-35, P4), and Chromium joins a field which a page repeats
  (CS-35, step 3).

## Appendix B. The browsers' own source, for CS-35

Read on 2026-12-28 at the releases which the profiles name: Chromium 150.0.7871.127, with the QUICHE revision `997d6543`
which it pins, and Firefox 144.0 (`FIREFOX_144_0_RELEASE`). Both are public. Look here first when a profile is
refreshed.

**Chromium** (`blink/` stands for `third_party/blink/renderer/`)

| What | Where |
|---|---|
| the table which holds a fetch's first fields | `blink/platform/network/http_header_map.h` |
| what goes into it first: the page's fields, sorted by name without case | `blink/core/fetch/fetch_manager.cc:1128` |
| then `sec-ch-ua`, `sec-ch-ua-mobile`, `sec-ch-ua-platform` | `blink/core/loader/frame_fetch_context.cc:746-773` |
| then `user-agent` | `blink/platform/loader/fetch/resource_request_utils.cc:146-203`, `frame_fetch_context.cc:1008` |
| `accept`, behind the table and only if missing | `blink/platform/loader/fetch/url_loader/request_conversion.cc:399` |
| the `accept` of an image | `third_party/blink/common/loader/network_utils.cc:44` |
| `content-length` behind `Host` and `Connection`; the zero for `POST` and `PUT` | `net/http/http_network_transaction.cc:1373-1430` |
| `referer`, then `accept-encoding` and `accept-language` if missing, then `cookie` | `net/url_request/url_request_http_job.cc:539-551`, `:798-814`, `:887` |
| `priority`, last, over HTTP/2 only, and only if missing | `net/spdy/spdy_http_utils.cc`, `CreateSpdyHeadersFromHttpRequest( )` |
| of the pseudo-headers only `:authority` enters the HPACK table; a whole match is written by its index first | `quiche/http2/hpack/hpack_encoder.cc:72` |
| a name which the page repeats is joined with `, `, whatever field it is | `fetch_manager.cc:1128-1131`, `HTTPHeaderMap::Add( )` |
| *added 2026-12-30:* `sec-fetch-storage-access` behind `sec-fetch-dest`, for a cross-site request with credentials, an image for example. Listed, and not sent | `services/network/sec_header_helpers.cc:195-219` |
| *added 2026-12-30:* with the features `ReduceAcceptLanguage` or `ReduceAcceptLanguageHTTP` `accept-language` goes into the table behind the client hints. They are off in the source, and on in the configuration which tests the field trials (`testing/variations/`) | `blink/core/loader/frame_fetch_context.cc:923-950` |

**Firefox**, in the order in which one request passes through them

| What | Where |
|---|---|
| `user-agent`, `accept`, `accept-language`, `accept-encoding` | `netwerk/protocol/http/nsHttpHandler.cpp:652` |
| `referer`, then the page's own in the page's order, `content-type` among them, then `content-length` | `HttpChannelParent.cpp:541`, `:564-570`, `dom/fetch/FetchDriver.cpp:770`, `:856`, `HttpBaseChannel.cpp:1300-1325` |
| `origin`; `connection` | `nsHttpChannel.cpp:7283`; `:7483` |
| `cookie` | `nsHttpChannel.cpp:623-636` |
| `upgrade-insecure-requests`, then the `sec-fetch-*` fields | `nsHttpChannel.cpp:805-824` |
| `priority` | `nsHttpChannel.cpp:764-788`, `:1768` |
| the zero for `POST` and `PUT` without a body | `nsHttp.cpp:499-516` |
| such a request's end of stream goes into a `DATA` frame | `Http2Stream.cpp:121-133` |
| `:path` always a literal without indexing, also where the static table holds it; a name is given by the last table entry which has it | `Http2Compression.cpp:1055-1058`, `ProcessHeader( )` at `:1360-1405` |
| *added 2026-12-30:* a field of more than half the table goes out as a literal without indexing, and so does every field when the table has less than 128 octets | `Http2Compression.cpp:1392` |
| `te: trailers`, last; `authorization` and a cookie piece under 20 octets never-indexed | `Http2Compression.cpp:1135-1168` |
| *added 2026-12-30:* a field which the page repeats is joined with `, `. The page's own `priority` stays among its fields | `dom/fetch/FetchDriver.cpp:1868-1880`, `nsHttpHeaderArray.h:248-290`; `nsHttpChannel.cpp:764-770` |

### B.1 The order of Chromium's table

*The hash of a name.* Take the lower-cased name as UTF-16, little-endian, so *n* = 2 × its length in octets. Hash that
with rapidhash and keep the low 24 bits; 0 becomes 0x800000. Rapidhash is `third_party/rapidhash/rapidhash.h`, under the
BSD 2-Clause licence. Its seed is `0xbdd89aa982704029` and its secrets are `0x2d358dccaa6c78a5`, `0x8bb84b93962eacc9`
and `0x4b33a62ed433d4a3`. With `mix( a, b )` the two halves of the 128-bit product xor-ed, and `r32`, `r64`
little-endian reads:

```
seed ^= mix( seed ^ s0, s1 ) ^ n
n <= 16:  n >= 4:  last = n - 4;  d = ( n & 24 ) >> ( n >> 3 )
                   a = r32( 0 ) << 32 | r32( last );  b = r32( d ) << 32 | r32( last - d )
          n == 2:  a = the one UTF-16 unit;  b = 0
n > 16:   i = n, p = 0
          i > 48:  see1 = see2 = seed;  repeat while i >= 48 (at least once):
                       seed = mix( r64( p ) ^ s0, r64( p + 8 ) ^ seed )
                       see1 = mix( r64( p + 16 ) ^ s1, r64( p + 24 ) ^ see1 )
                       see2 = mix( r64( p + 32 ) ^ s2, r64( p + 40 ) ^ see2 );  p += 48;  i -= 48
                   seed ^= see1 ^ see2
          i > 16:  seed = mix( r64( p ) ^ s2, r64( p + 8 ) ^ seed ^ s1 )
          i > 32:  seed = mix( r64( p + 16 ) ^ s2, r64( p + 24 ) ^ seed )
          a = r64( p + i - 16 );  b = r64( p + i - 8 )
a ^= s1;  b ^= seed;  ( a, b ) = the low and high halves of a * b
hash = mix( a ^ s0 ^ n, b ^ s1 )
```

*The table.* It starts with 8 buckets. A name goes to bucket `hash & ( size - 1 )`; if that is taken, try 1, 2, 3, ...
further on from the last one tried, modulo the size. When, after an insertion, twice the number of names reaches the
size, the size doubles and the names are put into the new table in the order of the old buckets. The order of the fields
is the order of the buckets.

The loop in the hash goes on while `i >= 48`, and not only while `i > 48`: so Chromium's own copy has it at this release
(`rapidhash.h:295`). The names of 48 and 72 octets in B.2 come out differently with the other condition.

A 64 × 64 → 128-bit product needs `unsigned __int128` or the portable four-product form: MSVC has no 128-bit type.

### B.2 Test vectors

They come from a script which this plan's author wrote from that source. For the five names of a fetch it gives the
order which the record saw in a real browser, whatever order they are inserted in.

| Name | Hash | Name | Hash |
|---|---|---|---|
| `a` | 0x64635e | `authorization` | 0xb67284 |
| `te` | 0x951ffc | `accept-language` | 0x520828 |
| `x-a` | 0x3c604d | `sec-ch-ua-mobile` | 0x9b488d |
| `accept` | 0x592219 | `x-requested-with` | 0x0f8c57 |
| `x-own` | 0x720da6 | `sec-ch-ua-platform` | 0xffbec3 |
| `user-agent` | 0xc21178 | `x-forwarded-for-and-more` (24) | 0x516814 |
| `sec-ch-ua` | 0x33f009 | `x-a-name-of-twenty-five-c` (25) | 0xfa352c |
| `content-type` | 0x7cd99b | `x-a-header-name-which-takes-the-long-path-of-the-hash-function` (62) | 0xa109ce |
| `x-` and 46 times `a` (48) | 0x4864e8 | `x-` and 70 times `a` (72) | 0x9853fb |

| The caller's fields | The order |
|---|---|
| none | `sec-ch-ua-platform`, `user-agent`, `sec-ch-ua`, `sec-ch-ua-mobile` |
| `content-type` | `sec-ch-ua-platform`, `user-agent`, `sec-ch-ua`, `content-type`, `sec-ch-ua-mobile` |
| `content-type`, `x-own` | `sec-ch-ua-platform`, `x-own`, `user-agent`, `sec-ch-ua`, `content-type`, `sec-ch-ua-mobile` |
| `authorization`, `content-type`, `x-requested-with` | `sec-ch-ua-platform`, `authorization`, `x-requested-with`, `user-agent`, `sec-ch-ua`, `content-type`, `sec-ch-ua-mobile` |
| `accept` | `sec-ch-ua-platform`, `user-agent`, `accept`, `sec-ch-ua`, `sec-ch-ua-mobile` |
| `accept`, `content-type` | `sec-ch-ua-platform`, `user-agent`, `accept`, `sec-ch-ua`, `content-type`, `sec-ch-ua-mobile` |
| `accept`, `accept-language` | `sec-ch-ua-platform`, `accept-language`, `accept`, `sec-ch-ua`, `user-agent`, `sec-ch-ua-mobile` |
| `x-a`, `x-b`, `x-c`, `x-d` (32 buckets) | `x-d`, `sec-ch-ua-platform`, `x-c`, `sec-ch-ua`, `x-a`, `sec-ch-ua-mobile`, `user-agent`, `x-b` |
| `authorization`, `content-type`, `x-a` to `x-j` (64 buckets) | `x-g`, `sec-ch-ua-platform`, `authorization`, `sec-ch-ua`, `x-a`, `x-e`, `sec-ch-ua-mobile`, `content-type`, `x-b`, `x-h`, `x-d`, `x-c`, `x-f`, `x-i`, `x-j`, `user-agent` |
| `accept-language` | `sec-ch-ua-platform`, `accept-language`, `sec-ch-ua`, `user-agent`, `sec-ch-ua-mobile` |
| `x-26` | `sec-ch-ua-platform`, `x-26`, `sec-ch-ua`, `user-agent`, `sec-ch-ua-mobile` |

The last two tell the order of insertion from the order which comes out. If the browser's own four are inserted as
`sec-ch-ua-platform`, `user-agent`, `sec-ch-ua`, `sec-ch-ua-mobile`, `user-agent` comes out ahead of `sec-ch-ua` in both
rows, and all the rows above stay as they are. Astra's review of this plan found `x-26`.

## Appendix C. What became of the reviews of this plan

Each point was checked against the code. *Taken* means that the plan now says what the point asks for; *in part*, that
it does so by a smaller change or for a part of the point, with the reason.

### C.1 The first review, 2026-12-28

`http2-full-review-implementation-plan-review-by-astra-2026-12-28.md` is about the first version of this plan. The table
says what holds now, after all three revisions.

| Item | | What became of it |
|---|---|---|
| B01 | taken | CS-23, steps 1 to 5: the test server learns to answer, to read bodies and to say how a connection ended. The helpers which are about a recording stay where they are |
| B02 | in part | CS-24, "Where a request is opened" and "Where the line is". Only the four handlers which have just emptied the mailbox open requests, so a cancel which is there by then always wins. One which comes later resets an open request. There is no lock: it would move that moment and not remove it |
| B03 | in part | CS-24, step 4: `Session::isRequestWellFormed( )` takes the request's own faults out, and every exception ends the connection. No fault injection: such an exception is a lack of memory, which the record's M10 leaves out |
| B04 | taken | CS-25, step 6, and P13, by the maintainer. The pool looks on its next pass, which is no promise of a time |
| B05 | taken | CS-28, step 3 |
| B06 | taken | CS-31, steps 1 and 2: the lock, a task whose first run was cancelled, a chain which ends by an exception, and one deadline for the whole chain, from the moment the request starts |
| B07 | in part | CS-33, step 7: secure mode in the same change-set, and neither the tool nor the library's own log prints a text of the server's. Without secure mode the text stays on the exception, as the response's text does in the old task |
| B08 | taken | CS-40, step 3, and P18: a place in the table is reserved before the send. So the limit is exact, and no early reply is lost |
| H01 | taken | CS-24: `StalledPeer`, and the case with a real request task, the real pool and a timeout. A session cannot make the send buffer small, so nothing would stall there for certain |
| H02 | taken | CS-24, steps 2 and 10 |
| H03 | in part | CS-24, steps 9, 11 and 12, and the table "What each ending answers". Nothing is put back into the mailbox, so nothing can be lost on the way |
| H04 | taken | CS-25, step 2, by a clamp |
| H05 | in part | CS-25, step 4: an entry whose key has waiters is never taken. That covers a limit of 0, a check under way and two keys which would take a connection from each other. Another connection during a check is right where a program allows several |
| H06 | taken | CS-25, `H2Pool_ABusyClientStaysUnderTheLimitTests`: the first request goes out while the connection is silent. The first revision's set-up would have been green |
| H07 | taken | §1, "A new property of a browser profile" |
| H08 | taken | CS-26, steps 3 and 4, and CS-35, step 5 |
| H09 | in part | CS-28: a waiting request, a stalled write, a second timeout and a late deadline are settled, and any read ends the whole check (step 4). "Since the stream's last event" stays, now as a stated decision (P14). The octets of an answer are not compared: any read proves that the server is alive |
| H10 | taken | CS-30, steps 2 and 7: the table of lengths; `Expect` goes wherever there is no content; and behind a redirect which dropped the body a profile's content fields go too. CS-34 refuses `Expect` as a default |
| H11 | taken | CS-32, step 4 |
| H12 | taken | CS-33, step 4: a table of causes, the first row which fits. The last stream id is kept apart from the cause, and a refused submit gets a cause too |
| H13 | in part | CS-34 has a table of the rules which stay the loader's alone, with the reason for each. Complete equality is not the aim: CS-12 pins a case where a program goes further (P15) |
| M01 | taken | CS-23, step 4 |
| M02 | withdrawn | by Astra, in the second review: the engine keeps the acknowledgement and a request's header block in one queue. But the sentence was imprecise, and CS-24 now says exactly when the order changes |
| M03 | taken | CS-25, step 9: a connection which comes back too late is never started |
| M04 | taken | CS-26, `Session_PingAndSettingsAreCountedApartTests` |
| M05 | not taken | A client hands the number over, and a caller which asks for success gets "no". One sentence at `ClientResponse::status( )` (CS-31). Astra's second review accepts that |
| M06 | taken | CS-26, step 11 |
| M07 | taken | CS-27, and CS-28, step 5 |
| M08 | taken | CS-29, steps 1 to 3 |
| M09 | taken | CS-42a comes right after the guard |
| M10 | taken | CS-35, step 1, and two vectors in Appendix B.2 |
| M11 | taken | CS-35, step 3 |
| M12 | taken | CS-35, step 8 |
| M13 | in part | CS-36, steps 2 and 4. The attributes are judged as they were parsed, so an extra "is there" flag is not needed |
| M14 | taken | CS-37, steps 2 and 3 |
| M15 | in part | CS-38, step 1 checks the host, and holds a `Content-Length` and a `Transfer-Encoding` of the caller's to what goes out. A `Host`, `User-Agent` or `Connection` of theirs still goes out beside the task's, and a space in the path passes: the design keeps this client's behaviour, and the class note says both (P5) |
| L01 | taken | CS-35, traps and tests |
| L02 | taken | CS-38, step 5 |
| L03 | in part | CS-39, steps 1, 2, 4, 6 and 8: the URI parser judges `Host`, and every field of RFC 9110 which holds one value is refused a second time. Fields of unknown names are still joined (P10): RFC 9110 §5.3 lets a recipient do so |
| L04 | taken | CS-40, steps 1, 5 and 7; the check for UTF-8 is in CS-39, step 5 |
| L05 | in part | CS-41: the wrong sentence is gone, and the new pure cases feed by `length( )`. The old whole answers stay: `onDataRead( )` does not look at the length. A pure case on the length of each read fails for certain if the defect comes back, so the run through a real proxy can stay one by hand |
| L06 | taken | CS-42b |

**Its section 5, on existing tests.** Of its fourteen rows eleven are in the work orders. The two on CS-34 are not
needed, since the rule which would have broken those tests was dropped (H13), and neither is the one on CS-41 (L05).
Reading the tests found more which it does not name: in CS-30, CS-35, CS-38, CS-39 and CS-40.

**Its section 6, on how the work is done.** 6.1: "The kinds of test". 6.2: every module there is, dependency files from
the first build, the two browser guards and `bl-tool` in the gate. 6.3: `check_split.sh`. 6.4: eleven modules in place
of eight. 6.5: what to do while nothing is committed; one gate for each part of CS-42; gcc release three times; the
question about `-j`. 6.6: the owed list after every change-set, items which are done in parts, NEW-16, and Windows open
until its results are there. All in §1 to §5 and CS-43.

### C.2 The second review, 2026-12-28, and its follow-up, 2026-12-29

`http2-full-review-implementation-plan-second-review-by-astra-2026-12-28.md` has both. They are about the first revision
of this plan. All but one of their points are taken, some in a shape which the table names. Three of the answers were
not complete, and the third review went on from there: B06, H09 and B08 (C.4: H02, H03 and M03).

| Point | What became of it |
|---|---|
| B08, the limit of the gateway's table | CS-40, step 3, and P18. A place is reserved in the table which is there. The step says what is lost at the limit today: the answer to work which the backend has done. It goes one step further: a message for an id which the gateway did not reserve makes no entry any more |
| B04, the 250 ms and the token | P13 and CS-25, step 6: on the next pass, and no promise of a time; what a token has to promise, since it is asked under the pool's lock; and a token which exists before the start |
| B06, the first hop's budget, and an exception in the continuation | CS-31, steps 1 and 2, with a test for each |
| H09, the two flags of the check | CS-28, step 4, and `H2Driver_ACheckWhichEndedCanBeginAgainTests` |
| M03, a connection which comes too late | CS-25, step 9, with a test ahead of any tick and one with a connection which says `Ready` |
| H06, the pool's test | CS-25, `H2Pool_ABusyClientStaysUnderTheLimitTests`. `H2Pool_DispatchesByTheStatedLimitTests` had the same mistake |
| H10, `Expect` and the content fields of a profile | CS-30, steps 2 and 7, and CS-34, step 1, with a second redirect and a retry in the test |
| A streamed body: repeated lengths, and HTTP/1.1 | CS-30, step 2 refuses more than one. The trap in CS-35 now says that HTTP/1.1 refuses such a body |
| B02, writes which a timer starts, and both sides of the line | CS-24: only four handlers open a request; nothing is opened after a write which the peer's close ended; `H2Driver_ACancelBehindTheMailboxResetsTests` |
| H03, the task's own end | CS-24, the table of endings: a waiting request gets `connection_aborted`, since `closeSubmissions( )` comes first |
| H12, a second GOAWAY and a refused submit | CS-33, step 4: the last stream id apart from the cause, and a cause for `failSubmission( )` |
| B07, a test from end to end | CS-33, `SimpleHttp2_SecureModeKeepsTheServersTextOutTests`. The sentence on what `TaskBase` prints was wrong |
| H04, the interface's comment | CS-25, step 1 |
| CS-23, how a connection ended | two stable values, decided by `net::isPeerClosedErrorCode( )` and the stream's own predicate |
| CS-24, the stalled peer | it gives credit back, and `BlockedWriteProbe` makes the stall certain |
| CS-25, CS-28, CS-30: the timers of a waiting request, the HTTP/1.1 driver's code, the `:443` section | corrected; the last one is gone |
| CS-38, a caller's own framing | step 1: digits, equal to the body, one field; no `Transfer-Encoding` |
| CS-38, a space in the path | **not taken.** Astra would refuse it, because a request line with a space in its target is malformed (RFC 9112 §3.2). It stays allowed and is documented, as the maintainer agreed on 2026-12-29. P5 says what would reverse that. Astra's third review leaves the decision closed |
| CS-39, `Host` | step 2: the URI parser judges it |
| CS-39, repeated fields | step 4: every field of RFC 9110 with one value. Unknown names are joined, as P10 says |
| The test modules | `apps4` and `httpclient12` get no new case: CS-32, CS-37 |
| The loop without commits | §1, step 8, and §5: the word to start says how far it goes |
| `AGENTS.md` | the rule on agents now says that test modules may still run side by side |
| Every "Red today because", against the code right before its change-set | done, by reading (the head of this plan, and C.3). It was not good enough (C.4) |

### C.3 The set-ups which would not have shown their defect

The second revision corrected these.

| Change-set | Case | What was wrong |
|---|---|---|
| CS-24 | the case on a timeout behind a stalled write | a session has no way to make the send buffer small. It runs over the real pool now, with the probe |
| CS-24 | `H2Driver_ACompleteResponseSurvivesThePeersCloseTests` | its third row wanted a drain which takes too long, and a drain never has an open stream |
| CS-24 | `H2Driver_ACommandWhichThrowsLosesNoRequestTests` | octets credited to a handle which nobody knows are passed over in silence |
| CS-24 | `H2Driver_StreamLimitOfThePeerIsKeptTests` | nothing said that the limit has arrived before the requests are submitted |
| CS-25 | `H2Pool_ABusyClientStaysUnderTheLimitTests`, `H2Pool_DispatchesByTheStatedLimitTests` | a limit which an idle connection states is read rightly today |
| CS-25 | `HttpClientRequestTask_AWaitingRequestIsWithdrawnTests` | two of the three timers do not run while a request waits |
| CS-25 | `H2Pool_OneWaiterStartsOneConnectionTests` | with the default policy the waiter rides the second connection, and no third one is started |
| CS-25 | `H2Pool_AnExpiredWaiterLeavesAtOnceTests` | the pool's default is 30 minutes, longer than any test waits |
| CS-25 | `H2Pool_CanRewindIsAskedOnceTests` | the question is only asked while a connection is `Connecting` and may be ridden, and only until the answer is yes |
| CS-25 | `H2Pool_DisposalReachesAnAdoptedDriverTests` | without something which holds the flush open, disposal is over before the batch runs |
| CS-26 | `Session_ClosedStreamsAgeWithoutATimerTests` | nothing outside the engine shows which streams it remembers |
| CS-26 | `Session_PingAndSettingsAreCountedApartTests` | the row on the clock did not say what is counted, nor how many |
| CS-27 | `HttpServer_ALateReceiveExpiryIsIgnoredTests` | the server's connection makes its own receive task, which no test can replace |

### C.4 The third review, 2026-12-29

`http2-full-review-implementation-plan-third-review-by-astra-2026-12-29.md` is about the second revision of this plan.
It agrees with the change-sets, their order and the decisions, P18 among them, and leaves the one on a space in a path
closed (P5). Of its points one is not taken, T01, and two are taken in part. "Its §4" below is the review's own section.

**Instructions which were wrong or missing**

| Point | | What became of it |
|---|---|---|
| H01, the announced table size | taken | CS-26, step 3: the number moves only when a block has announced a size. The test begins with an ordinary request, which would have written a 0 |
| H02, a hop which waits in its queue | taken | CS-31, step 1: one deadline for the whole chain, handed on as a point in time. `ClientSession_AQueuedHopKeepsTheDeadlineTests` |
| H02, the pool's own deadline | taken | the pool gets what is left of the time. No defect would have come of the longer one: the request's own timer ends the request first, and its token tells the pool |
| H02, a connection which comes too late | taken | the same step, `applyAcquired( )`: nothing is submitted, and the slot goes back once. `HttpClientRequestTask_ALateAcquisitionIsNotSubmittedTests` |
| H02, less than a millisecond | taken | `timeLeft( )` rounds it up to one, so that a timer is armed (C.5, M02). `HttpClientRequestTask_WhatIsLeftTests` |
| H03, a keepalive is not a check | taken | CS-28, steps 2 to 4: a table of the three states; a keepalive `PING` which is out becomes the check; what holds without a reply timeout, under `NoPing`, and for a keepalive whose handler was queued; and `readsSeen` is written once. `H2Driver_ATimeoutTurnsAKeepaliveIntoACheckTests` |
| M01, a cancel ahead of the start | taken | the case is in CS-31 alone, and CS-31 names CS-25 as a need. The other work orders were looked through for the same, and CS-32 names CS-23 and CS-42a now |
| M02, `accept` and `accept-language` | taken | CS-35, step 3: a rule of their own ahead of the one for defaults, and two more orders in B.2 |
| M03, the gateway's reservations | taken | CS-40: disposal is asked under the lock which reserves (step 3); `closeRequest( )` comes before everything else, and a second one is silent (step 4). `RestBridge_DisposalAndASecondCleanupTests` |
| Its §4, `Expect` | taken | CS-30, step 2: what the RFC forbids, what is this client's own rule, and that a body of size 0 is no content |
| Its §4, `If-None-Match: *` beside a tag | in part | P10 says that a joined value need not make sense, and leaves that to whoever reads the field. The server reads neither `If-Match` nor `If-None-Match` |
| Its §4, the smaller gates of CS-42 | taken | §1, step 4 of the gate. CS-27 has some as well |
| Its §4, "7 is closed here" | taken | CS-38: its part of 7 |
| Its §4, "not applicable today" | taken | the kind "new" in §1, and in the four rows of CS-28 |

**Expectations of tests which were wrong or not certain**

| Point | | What became of it |
|---|---|---|
| T01, who closes the stream last | **not taken** | in both orders the stream is closed with `EndStreamReceived` (`StreamStateMachine.h:589`, `:698`), and the registry keeps the state machine with that cause. So the late frame is a connection error whoever was last, and the case in CS-26 stays |
| T02, trailers which are refused today | taken | CS-26, step 11 and its row: `transfer-encoding` is a control, and `te: trailers` is left out like the other names |
| T03, seven fields or six | in part | seven is right for the code before CS-30, which is what "today" means (§1 says so now). The row names the six behind step 2 as well |
| T04, the timer behind `submit( )` | taken | CS-31: the case reads the number of the armed timer and queues an expiry which carries it. An expiry by itself is the control |
| T05, a truncation by another name | taken | CS-32: the ending `none`, by the function of CS-23 |
| T06, a 204 with octets behind it, and a head over the limit | taken | CS-32: both rows say what is left unread and which reason moves |
| T07, the facade's retries | taken | CS-33: the GOAWAY covers the open stream, and then the peer closes |
| T08, when the weight is 220 | taken | CS-35: behind step 7 and before step 8 |
| T09, an end without `close_notify` | taken | CS-38: two outcomes, one for each way to end |
| T10, one write and two reads | taken | CS-41: the case over a socket is a regression check. What is certain is in the pure one |
| T11, two cases which never end, and one which is green today | taken | CS-40: the case ages the entry and calls the timer itself; the probe fills the table by itself; and the size of the table is read twice |

**What the new tracing found beside them.** It went over every case which depends on a timer, a retry or the end of a
connection. §1 has two new rules from it: how a red run comes to its end when the old code never does, and which
defaults a test has to know.

| Change-set | Case | What was wrong |
|---|---|---|
| CS-24 | `H2Driver_ACompleteResponseSurvivesThePeersCloseTests` | its peer answers no `PING` at all. With a short interval the first one goes out ahead of the response, and the connection ends too early |
| CS-25 | `H2Pool_AFactoryWhichReturnsLateTests` | with retries the tick calls the factory a second time while the first call is still out |
| CS-25 | `H2Pool_DisposalReachesAnAdoptedDriverTests` | disposal cancels the second stub too, and its task would end ahead of the batch |
| CS-28 | `H2Driver_ASecondTimeoutMovesNoDeadlineTests` | nothing is opened during a check, so both requests have to be out before the peer falls silent |
| CS-28 | `HttpClientRequestTask_ATimeoutNamesItselfTests` | two of the three timeouts are off by default |
| CS-30 | `ClientSession_ARewriteDropsAProfilesContentFieldsTooTests` | a request whose connection was lost is not tried again. One which was refused is |
| CS-37 | `SimpleHttp2_ATimeoutOfZeroTests` | `neg_infin` gets the session's 30 minutes and not "no limit" |
| CS-40 | `RestBridge_NothingIsKeptForAnUnknownIdTests` | as long as the request's task is there, its destructor takes the late entry with it |

### C.5 The fourth review, 2026-12-29

It is about the third revision, and it is not filed. It withdraws T01 of the third review and agrees with what C.4 says
of the other points. Its own 15 points hold, and all are taken. Each became a short correction in its work order; no
test was traced again for it.

| Point | What became of it |
|---|---|
| H01, a request without a deadline would get the pool's 30 minutes | CS-31, step 1, `applyStart( )`: the pool gets a zero. The control in `HttpClientRequestTask_TheTotalTimeoutCountsFromTheStartTests` |
| H02, the pool can destroy a caller's object under its lock | CS-25, step 7: the waiter keeps no copy of the request any more. Step 6 asks the same of a token's destructor as of its `isCanceled( )` |
| M01, a keepalive's handler which runs when the check is over | CS-28, step 5: that timer gets a number too. Step 3 says that `NoPing` does not depend on the reply timeout |
| M02, a request which ends just ahead of its deadline is no timeout to the facade | CS-31, step 1: `timeLeft( )` rounds up, so none ends ahead of it. The facade stays as it is |
| M03, the connect deadline of an attempt runs on into the next one | CS-27, step 3 |
| T01, redirects are off by default | §1, "Defaults which a test has to know", and CS-23, step 4 |
| T02, how HTTP/1.1 is written into the data files | CS-23, step 4 |
| T03, `eof` is not compared by hand | CS-23, step 1: `net::isCleanEndOfStreamErrorCode( )` |
| T04, a request has to reach the driver | CS-24, `HttpClientRequestTask_ATimeoutBehindAStalledWriteSendsNothingTests` |
| T05, an interval is no rendezvous | CS-24, `H2Driver_ACompleteResponseSurvivesThePeersCloseTests`: the peer answers each `PING` until the response is there |
| T06, the server's receive task has no timeout by default | CS-27, `HttpServer_ALateReceiveExpiryIsIgnoredTests` |
| T07, one red run which hangs hides the next | CS-31, `ClientSession_ASecondRunIsRefusedTests`: four cases |
| T08, a fold is found ahead of the status line when the head is whole | CS-32, `Http1Codec_WhatStaysAnErrorWithoutTheSpaceTests` |
| T09, behind a GOAWAY which ends the last stream a `submit( )` may be refused at once | CS-33, `H2Driver_AGoAwayIsNamedTests`: that row keeps a stream open |
| T10, a quick answer does not show that there is no limit | CS-37, `SimpleHttp2_ATimeoutOfZeroTests`: a probe reads the timeout |

### C.6 Carbon's review, 2026-12-29

It is about the plan as it was after C.5, and it is not filed. Each of its 22 points was checked against the code. One
is serious, F03: a rule of this plan which was wrong since its first version, and which no test would have shown. The
other corrections are small, and nothing was traced again for them.

| Point | | What became of it |
|---|---|---|
| F01, the loop in Chromium's hash | **not taken** | the plan is right: Chromium's copy at the release named here has `i >= 48`, fetched again on 2026-12-29. With `i > 48` some long names would go to a wrong place. B.1 says so now, and B.2 has two names which tell the two apart |
| F02, more spellings of an IPv4 address | in part | CS-29, step 1: one simple rule, that a host made of numbers alone is a plain address or refused. The reason is another one: it is not the C library which reads `10.08.0.1` or `127.0.0.1.` as an address, but the DNS server of some networks. A zero octet in the server name is not taken up: CS-38 refuses it in a host |
| F03, connections which are opened one after another | taken | CS-25, step 5: only a free connection counts. `H2Pool_SeveralRequestsOpenConnectionsSideBySideTests` |
| F04, a factory which comes back too late | in part | CS-25, step 9: the two counters. The exception is a `TimeoutException` already, and nobody waits on such a connection who could read a cancel's reason |
| F05, a server which sends 13 octets of its status line and closes | not taken | the request fails either way. A flag for the wording of its message is not worth it |
| F06, the reasons over HTTP/1.1 | taken | CS-33, step 5 |
| F07, the reasons over HTTP/2 | taken | CS-33, step 4 |
| F08, `Origin` in the case maps | taken | CS-35, step 7. That the weight is the first request's stands in step 8 already |
| F09, an early error in the gateway's table | not taken | it cannot come. A cancel is noted only for a request which is registered (`tasks/TaskBase.h:1693`), and a message from the backend never carries an error |
| F10, the size of all interim answers together | taken | CS-41, step 2, which had the limit already, and a control in `TcpTunnelStage_InterimAnswersTests` |
| F11, a bad path is not a bad host | taken | CS-37, step 3 |
| F12, the first line of a head | in part | CS-38, step 4. No flag has to be reset for a second run, which this task does not support in other ways either: it counts on from the first one's octets |
| F13, a `Host` without a host | taken | CS-39, steps 2 and 4 |
| F14, the cookie jar | in part | CS-36, step 4: a `now` for the setters. An empty `Domain` behind another one is not taken: the last one counts, also when it is empty (RFC 6265bis §5.7, step 7, and Chromium's `ParsedCookie`), as it does today |
| F15, "used", and the text for a cancel | taken | CS-25, steps 4 and 6 |
| F16, `te` in a response | already there | CS-26, step 11 says "header section" |
| F17, three edges | in part | CS-30, step 3: what "no header profile" means. A request task by itself which was cancelled before its first run fails as cancelled in a second one, which does no harm. The report's list of replaced defaults is left to its author |
| F18, two red runs on one connection | taken | CS-27, `H2Driver_ALateConnectExpiryIsIgnoredTests` |
| F19, an object which ends a little later | taken | CS-25, `H2Pool_ACancelledWaiterLeavesTheQueueTests` |
| F20, the wire peer | not taken | details which its author meets at once. That every header block is decoded in order is a trap of CS-23 already |
| F21, items missing in the tables | taken | §3, CS-33, CS-37 and Appendix A |
| F22, a request which is left over when a command throws | taken | CS-33, step 4 |
