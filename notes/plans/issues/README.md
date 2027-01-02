# Issue list

The bugs, design issues, improvements and features that baselib does not deal with right away. After the two lists and the
rules, each item has a section with its details.

## Open issues

| Item | Type | Title | Planned for |
|---|---|---|---|
| [ISSUE-2](#issue-2) | Improvement | The browser profile's fidelity report fills the debug log, and a program cannot turn it off | Done by CS-52 of [the plan for the branch review](../http2-branch-review-implementation-plan.md), `2dae10b`. To be closed by the maintainer |
| [ISSUE-3](#issue-3) | Bug | Error handling that hides a failure, or gives a wrong reason for it: to be found and fixed in the whole code base, the HTTP/2 code first | Done by CS-47 to CS-58 of [the same plan](../http2-branch-review-implementation-plan.md). To be closed by the maintainer |
| [ISSUE-4](#issue-4) | Bug | Failures with the wrong exception type, such as one of the network which looks like a defect: to be found and fixed in the whole code base, the HTTP/2 code first | Done by CS-59 and CS-61 of [the same plan](../http2-branch-review-implementation-plan.md), `4e8a5c1` and `de0e96d`. To be closed by the maintainer |

## Closed issues

| Item | Type | Title | Resolution | Commit |
|---|---|---|---|---|
| [ISSUE-1](#issue-1) | Bug | A TLS cancel test of `utf_baselib_h2client` sometimes hangs forever | Fixed | `d034915` |

## Rules

**Only the maintainer decides that an item is added, closed or reopened.** The rule "Fold what the implementation finds into
the implementation" in the root [AGENTS.md](../../../AGENTS.md) stays: an agent reports what it finds and never moves it here
on its own.

**To add an item,** give it the next number, a row in the list of open issues, and a section that says what is wrong or
wanted, why it matters, and when it is done. A new item is always open, also when nothing is planned for it. **To close
one,** move its row to the list of closed issues, where it stays, and add the date to its section with the reason, the commit
or the other item. The row of a reopened item moves back.

**Closing an item as deferred** is always an explicit decision of the maintainer. It usually gets a deferral record, a file of
its own in this folder (`*-deferral.md`). The record explains the reasons and, where there are any, the conditions for
reopening the item.

The list began on 2026-12-28. Work that was put off before that day, and that is not in the list, stands only in the document
where it came up, such as the deferral records here and [what the astra remediation leaves
owed](astra-remediation-owed-work.md). The other files in this folder are plans, designs, reviews and records.

| Column | What it says |
|---|---|
| Item | The numbers are given in order, across both lists, and never used again |
| Type | **Bug:** something works wrongly. **Design issue:** it works as built, but the design has a weakness. **Improvement:** something that works becomes better. **Feature:** something new |
| Planned for | When the item is to be done: **Now**, a named piece of work, or "Not chosen yet" |
| Resolution | **Fixed:** the commit in the last column has the change. **Deferred:** the maintainer has put it aside, and it can be reopened. **Won't fix:** it stays as it is. **Duplicate:** another item covers it. **Not an issue:** there is nothing to change |
| Commit | The commit that has the change, where there is one |

## ISSUE-1

**What was wrong.** `TcpSslStrandedStreams_TlsCancelPostsShutdownToStrandTests` in
[TestTcpSslStrandedStreams.h](../../../src/utests/utf_baselib_h2client/TestTcpSslStrandedStreams.h) sometimes never ended. The
process then slept with no CPU use, and nothing in the test or in `make` stopped it. Normally the case takes about 0.3 s.

**Why it mattered.** One hang stopped a whole `make test` from ever finishing, and the module's remaining cases did not run. It
said nothing new about the library, so a hang here cost time and hid other results.

**How often.** Measured on 2026-12-28 with clang debug on `ub24-arm64-base-m6`, on the case alone:

| Session tickets of the test's server | Runs that hung |
|---|---|
| On, as the test had it | 13 of 300 |
| Off, through an OpenSSL configuration file | 0 of 300 |

**The cause.** The test's server sends TLS 1.3 session tickets right after the handshake. The case assumes that its server has
sent nothing, so that the client's read stays registered until the cancel ends it. A ticket breaks that:

1. The ticket completes one step of the client's read, and Asio has to start another. In between, no read is registered.
2. If the forced cancel runs in that gap, it shuts the sending side down, but finds no read to end.
3. The next read then waits for a server that sends nothing more and, in this test, does not close either.

A probe proved this order. Its server sent no tickets at first, and then a single one right after the cancel was requested. The
case hung in 5 of 5 runs, and in none of 5 when the same program did not send that ticket.

**What it is not.** It is not a new defect of the library. A cancel lost in the gap of a TLS read is window W3 of the
[lost forced cancel design](astra2-cs6-lost-forced-cancel-design.md), and section 5 there records it as a known limit, which the
maintainer accepted on 2026-09-28. This item is only about the test, which hits that limit by accident.

**The solution.** The test's server sends no session tickets, as
[TlsEndingPeer.h](../../../src/utests/include/utests/baselib/TlsEndingPeer.h) already does for the same reason.

**Where it stands.** The change was made on 2026-12-28, in the commit that began this list. With it, all 300 runs of the case
ended, under the conditions in which 13 of 300 had hung, and so did 50 runs of the whole module. The whole test suite then
passed with gcc release and with clang debug. Three other modules also cancel tasks against servers that send tickets:
`utf_baselib_h2client13`, `utf_baselib_httpclient5` and `utf_baselib_httpclient8`. Each passed 50 of 50 runs, so they were left
as they are.

**Done when** the test's server sends no tickets, 300 runs of the case end without a hang, and the change is committed.

**Closed as fixed** by the maintainer on 2026-12-28, in `d034915`.

**Where it comes from.** Found on 2026-12-28, when a timed run of the whole test suite with clang debug hung. The stacks of the
hung process, the results of the runs and the probe (`after-fix/forced-ticket-probe.diff`) are in
`logs/build-timing-2026-12-28/h2client-hang`, on `ub24-arm64-base-m6` only. The maintainer added the item on the same day.

## ISSUE-2

**What is wrong.** When a session has a browser profile, the first response of each profile in a process writes its whole
fidelity report to the log, at debug level. The report says how closely the connection matched the browser. For Chrome 150 it is
53 lines long. `FidelityReportsT::logOnce( )` in
[FidelityReport.h](../../../src/include/baselib/httpclient/impersonation/FidelityReport.h) writes it, and
`attachFidelityReport( )` in [ClientSession.h](../../../src/include/baselib/httpclient/ClientSession.h) calls it for every
response. The level is fixed in the code, and nothing turns the report off.

**Why it matters.** The report hides the rest of the debug log. Test modules run at debug level by default, so every module that
uses a browser profile shows it. The only way to be rid of it is to raise the level of the whole log
(`--bl-logging-level=4` in a test module), which also hides the connection errors and everything else that debug is on for.

**What is wanted.**

1. The report is logged at trace level by default.
2. A program can set in its code whether the report is logged at all, and at which level.

**What to keep in mind**

- **The report on the response stays as it is.** `ClientResponse::impersonationReport( )` returns it whatever the log does, and
  `bl-tool httpclient request --report` prints that one.
- **What `logOnce( )` promises today has to hold for the level which is set.** While that level is off, or the report is turned
  off, nothing is computed and nothing is marked as logged, so that turning it on later still logs each profile once. The
  message that a report could not be computed goes to the same level.
- **Where the setting belongs is open.** What was logged is remembered for the whole process, by the profile's id and the TLS
  backend. If the setting is the session's (`ClientSessionConfig`), two sessions with the same profile can disagree, and the
  first one allowed to log writes the line. A setting for the process avoids that.
- **The tests expect debug level.** Cases in
  [TestFidelityReport.h](../../../src/utests/utf_baselib_h2profiles5/TestFidelityReport.h) set the log to debug and look for the
  report there, `FidelityReport_TheLogIsOncePerProfileAndBackendTests` among them.
- **Texts that say "at debug level":** the comments at `logOnce( )` and `attachFidelityReport( )`, [the HTTP/2
  design](../http2-design.md) (section 6.6) and [the report's design](l7-g-fidelity-report-design.md) (section 3.6).

**Done when** a session with a browser profile logs no report at debug level by default and logs it once at trace level, a
program can turn it off and choose its level, tests cover the default and both settings, and the change is committed.

**Where it comes from.** Found on 2026-12-29 in the fbl project, whose Yahoo Finance test module is the first there to use a
browser profile. The maintainer added the item on the same day.

**State.** *2027-01-02:* done on the branch `http2`, by CS-52 of [the plan for the branch
review](../http2-branch-review-implementation-plan.md), in `2dae10b`. The setting is one for the process (P28 there).
What "Done when" asks for is there: the report is logged at trace level, once, a program sets another level or none, and
cases in `utf_baselib_h2profiles5` cover all three. The item is open until the maintainer closes it.

## ISSUE-3

**What is wrong.** Some code catches every exception and then goes on, or answers with something else: `false`, a default,
or an error code which was made up. The failure is lost, and whoever sees the result is told a wrong reason. The HTTP/2
driver had the clearest case, which is fixed since. Anything that failed while it submitted a request, also running out of
memory, reached the caller as `invalid_argument`, and nothing was logged. The caller was told that the request was at
fault, and that it could be tried again.

**Why it matters.** Such a failure cannot be found from what it leaves behind. The program may also act on the wrong
reason, for example retry a request that can never succeed.

**How much there is.** Counted by a script at `4c7aea0`. A handler is broad when it catches `std::exception`,
`eh::exception` or `...`. The last column has the broad ones that neither rethrow, nor throw another exception, nor keep
the one they caught:

| Code | `catch` clauses | Broad | Broad, and the exception goes no further |
|---|---|---|---|
| The library, `src/include` | 156 | 89 | 32 |
| The programs, `src/apps`, `src/local` and `src/plugins` | 10 | 6 | 2 |
| The tests, `src/utests` | 318 | 126 | 86 |

The last column is where to look first, not a count of defects. About half of those in the library look into an exception
which somebody else still holds, and lose nothing. The script also cannot see an exception that is translated without its
cause, an error code that nobody checks, or a failure which a function returns as `false`. The script and its whole list are in
`logs/error-handling-2026-12-29`, on `ub24-arm64-base-m6` only.

**Found so far in the HTTP/2 code.** The line numbers are those of `4c7aea0`. The change-sets are those of [the plan for
the full HTTP/2 review](../http2-full-review-implementation-plan.md) which change the same file.

| Place | What it does | What to do | Change-set |
|---|---|---|---|
| [`applySubmit( )`](../../../src/include/baselib/http2/Http2ConnectionTask.h#L757) in `Http2ConnectionTask.h` | Any failure to submit a request becomes `invalid_argument` and may be retried. Nothing is logged | Ask first whether the request is well formed, and let every failure propagate. Changed so on the branch `http2`, in `a6b3f10`. Since 2027-01-01, CS-48 of the plan for the branch review, `submit( )` refuses one which is not, and nobody has to ask here | CS-24 |
| [`onStartRequest( )`](../../../src/include/baselib/httpclient/Http1ConnectionTask.h#L744) in `Http1ConnectionTask.h` | The same defect over HTTP/1.1: any failure to write out the request's head becomes `invalid_argument` and may be retried. Only `e.what( )` is logged | Done on the branch `http2`, in `c87189a`: only what the serializer throws for a bad request is caught, and it is logged in full. Every other failure fails the connection. Since 2027-01-01, CS-48 of the plan for the branch review, `submit( )` refuses such a request, and nothing is caught for it here | CS-32 |
| [`tryParseCookieDate( )`](../../../src/include/baselib/httpclient/CookieJar.h#L506) in `CookieJar.h` | Any exception means that the date is invalid. Only a day that the month does not have is meant | Done on the branch `http2`, in `76f932e`: the day is checked against the length of the month, without a `try` | CS-36 |
| [`applyAcquired( )`](../../../src/include/baselib/httpclient/HttpClientRequestTask.h#L952) in `HttpClientRequestTask.h` | Keeps the exception, but takes every one for the request's fault, so the connection goes back to the pool also after a failure inside the driver | Done on the branch `http2`, in `1d58de4`: only `ArgumentException` and `NotSupportedException` from `submit( )` leave the connection in the pool | CS-25 |
| [`runDeferred( )`](../../../src/include/baselib/httpclient/HttpClientRequestTask.h#L760) in `HttpClientRequestTask.h` | Keeps the first failure. Later ones leave no trace | Done on the branch `http2`, in `1d58de4`: each later one goes to the log in full | CS-25 |
| [`logOnce( )`](../../../src/include/baselib/httpclient/impersonation/FidelityReport.h#L1749) in `FidelityReport.h` | Any failure to write the report is logged with `e.what( )` only, and the response goes on | Done on the branch `http2`, in `aaef4ac`: the failure is logged in full. That the response goes on is the report's design. [ISSUE-2](#issue-2) changes the same function | CS-26 |
| [`verifyCertificate( )`](../../../src/include/baselib/tasks/AsioSslStreamWrapper.h#L279) in `AsioSslStreamWrapper.h` | An OpenSSL callback, which no exception may leave. The handshake fails, as it should, but only `e.what( )` is kept | Keep the full details. Done on the branch `http2`, 2027-01-02: the whole exception stands behind the failure of the handshake | CS-54b of the plan for the branch review |
| [`mapResponse( )`](../../../src/include/baselib/httpclient/SimpleHttp2Task.h#L805) in `SimpleHttp2Task.h` and [`chainCancelReason( )`](../../../src/include/baselib/httpclient/ClientConnectionTaskBase.h#L864) in `ClientConnectionTaskBase.h` | Empty handlers. Both look into an exception which is still held, so nothing is lost, but nothing says so | Say it in a comment. Done on the branch `http2`: `mapResponse( )` in `ffd0569`, `chainCancelReason( )` in `e963af2`. Since 2027-01-01, CS-50 of the plan for the branch review, the second one is `chainCancelReasonInternal( )` in `tasks/TcpBaseTasks.h` | CS-31 for `mapResponse( )`, CS-27 for the other |

`Http2ConnectionTask.h` also has nine broad handlers which undo something and rethrow. They hide nothing, and a scope
guard would say the same with less code.

**Found so far in the rest of the library:**

- `throw e;` in [JsonSpiritImpl.h](../../../src/include/baselib/core/detail/JsonSpiritImpl.h#L1083) throws a copy as
  `std::runtime_error`, so a more specific exception loses its type and its details. This one is a defect.
  *Done on the branch `http2`, 2027-01-02, by CS-53:* it was never reached, and is gone.
- `throw;` stands outside a handler in
  [ProxyDataChunkStorageImpl.h](../../../src/include/baselib/messaging/ProxyDataChunkStorageImpl.h#L580) and
  [ConversationProcessingBaseImpl.h](../../../src/include/baselib/messaging/asyncrpc/ConversationProcessingBaseImpl.h#L766),
  in callbacks which `tryCatchLog( )` calls from its own handler. It works, but the rules want it in the handler itself.
  *Done on the branch `http2`, 2027-01-02, by CS-54a.*
- `tryRetryOnAllErrors( )` in [Utils.h](../../../src/include/baselib/core/Utils.h#L205) answers `false` to every failure,
  and logs it only when the caller asks. In this repository only tests call it.
  *Done on the branch `http2`, 2027-01-02, by CS-53:* it is gone, by the maintainer's decision. `retryOnAllErrors( )`
  throws.
- `setAbstractPriority( )` in [OSImplWindows.h](../../../src/include/baselib/core/detail/OSImplWindows.h#L3172) says
  nothing when the old priority cannot be restored. *Done on the branch `http2`, 2027-01-02, by CS-53:* it is a warning.
- `copyForTarget( )` in [InputConnector.h](../../../src/include/baselib/reactive/InputConnector.h#L175) returns a null
  pointer when an exception cannot be copied. *Done on the branch `http2`, 2027-01-02, by CS-54b:* the target gets what
  such a one says, as the text of another exception.
- `javaCallback( )` in [JavaBridge.h](../../../src/include/baselib/jni/JavaBridge.h#L292) gives Java only `e.what( )`, and
  logs the rest at debug level. *Done on the branch `http2`, 2027-01-02, by CS-54b:* that stays, since the failure does
  not end there. Java gets it as an exception, and whoever handles that decides (P35 of the plan). But Java hears of one
  without a text now, and of one in the set-up of the buffers, which ended the process.
- `processingImpl( )` in [BaseRestServerProcessingContext.h](../../../src/include/baselib/rest/BaseRestServerProcessingContext.h#L355)
  logs a failure in full, but answers each one that it does not know with a 400, also running out of memory. So the REST
  client is told that its request is at fault.
  *Decided by the maintainer, 2026-12-30, for CS-40 on the branch `http2`:* 500 becomes the default. 400 stays for
  `JsonException`, `UserMessageException`, `InvalidDataFormatException`, `ArgumentException` and `bad_lexical_cast`, and a
  processor can name the status itself with an `HttpServerException`. *Done on the branch `http2`, in `43d16f2`.*
- `alpnSelectCallback( )` in [CryptoBase.h](../../../src/include/baselib/crypto/CryptoBase.h) told the client "no protocol
  selected" when something in it failed. Only test servers use it. *Done on the branch `http2`, in `e6a0d8e`:* it gets its
  list directly, and nothing in it can fail any more.
- `processException( )` in [EhUtils.h](../../../src/include/baselib/cmdline/EhUtils.h#L142) does not say why the file with
  the details could not be written. *Done on the branch `http2`, 2027-01-02, by CS-53.*
- A cancel which fails is logged at debug level and dropped, so what it had to wake goes on waiting and nobody is told:
  `requestCancelInternal( )` and `requestCancelOrReissueInternal( )` in
  [TaskBase.h](../../../src/include/baselib/tasks/TaskBase.h#L1050), and `shutdownSocket( )` in
  [TcpBaseTasks.h](../../../src/include/baselib/tasks/TcpBaseTasks.h#L373). None failed in the test runs of the branch
  `http2` on Linux. *Done on the branch `http2`, 2027-01-01, by CS-51:* the line is at level `error`.
- `remoteEndpointIdNoWait( )` in [NetUtils.h](../../../src/include/baselib/core/NetUtils.h#L167) answers `<unknown>` to every
  error code. Only log lines of the HTTP server use it. *Done on the branch `http2`, 2027-01-02, by CS-53:* it does so
  only where there is no connection, and names any other code.
- Three deadlines cancel their task and do not say so. It fails with "Operation canceled" and nothing more:
  `onProtocolTimer( )` in [TcpSslBaseTasks.h](../../../src/include/baselib/tasks/TcpSslBaseTasks.h#L151), for a TLS handshake
  or shutdown, and the two `onTimer( )` in [HttpServer.h](../../../src/include/baselib/httpserver/HttpServer.h#L119).
  *Done on the branch `http2`, 2027-01-01, by CS-50.*

The last three were found by the review of the branch `http2` on 2026-12-31 and its analysis. [The record of that
review](http2-branch-review-2026-12-31-record.md) has what concerns the branch itself. Its section 3 has more places in older
code. Those, and all which were found later, are in [the audit](error-handling-audit-record.md).

**What is wanted.** The error handling of the whole code base is read against the rules in "Error Handling" of the root
`AGENTS.md`, the HTTP/2 code first (`http2/`, `httpclient/` and what they use of `http/` and `tasks/`), then the rest of
the library, the programs and the tests:

1. Every broad handler is judged, not only those which the script found: it is right and says why, or it is a defect.
2. The same goes for what a search for `catch` does not show: causes that are cut off, error codes that are ignored, and
   functions that return a failure as an ordinary answer.
3. The defects are fixed, each kind in all its places, with a test where the failure can be provoked.

**What to keep in mind**

- **The rules are newer than most of the code.** They were written on 2026-12-29, and came into this branch with the merge
  of `http2` on 2026-12-31.
- **The change-sets came first in the HTTP/2 code.** Each one fixed what it found in the files that it changed. They are all
  done and merged. This item covers what is left.
- **Letting a failure propagate can change what a program sees.** In a connection's task it can end the connection and all
  its requests, where one request failed before. Where that is not clearly right, the maintainer decides.
- **In the tests**, a helper that answers `false` to every exception it does not know lets a case fail without saying
  which exception it was. `isTimeoutException( )` in
  [TestConnectionPool.h](../../../src/utests/utf_baselib_h2client4/TestConnectionPool.h#L1150) is one. *Done on the
  branch `http2`, 2027-01-02, by CS-55:* each of them writes the failure to the log of the test.

**Done when** every broad handler in `src` is judged and the list with the judgements is in this folder, the defects are
fixed or the maintainer has decided otherwise, and the changes are committed.

**State.** *2027-01-02:* done on the branch `http2`, by [the plan for the branch
review](../http2-branch-review-implementation-plan.md). What "Done when" asks for is there:

- *The judgements* are in [the audit](error-handling-audit-record.md): every broad handler of the library, the programs
  and the tests, and what the other searches gave. Its section 6 has the handlers which came in with the corrections.
- *The defects are fixed.* The commits are `8cc43ab` (CS-58), `1bb09f5` (CS-47), `dc10235` (CS-50), `dac9983` (CS-51),
  `7dd8f4e` (CS-53), `294556c` (CS-54a), `8fa03ca` (CS-54b), `66a957a` (CS-55) and `3be6823` (CS-56). Those of the plan
  before it stand at the places above.
- *What stays by the maintainer's decision* is in section 4 of the plan: a JSON text which cannot be parsed goes to the
  log at trace level (D9), a failure of the broker's own reaches the client as a refused authorization (D10), and the
  older JSON backend goes by the text of an exception (D12).

On Windows none of it has run yet ([what is owed there](windows-matrix-handoff.md)). The item is open until the
maintainer closes it.

**Where it comes from.** The maintainer found the handler in the HTTP/2 driver on 2026-12-29, while reading the change of
CS-24, and added the item on the same day.

## ISSUE-4

**What is wrong.** Some failures are thrown with a type which says something else than what happened. The worst kind is a
failure of the network, or of the other side, as an `UnexpectedException`. That type stands for a defect, for misuse and for
what nobody expects, and only the text of the exception tells such a failure from one of those. The branch `hotfixes` has
corrected five places of this kind in the new HTTP client. There are more, in that client and in the rest of the library.

**Why it matters.** A program decides by the type what it does next. When the network has failed it can try again. When it has
handed in something wrong, or has found a defect, it must not. Where the type does not tell, it can only repeat everything or
nothing, or look at the text, which the rules in "Error Handling" of the root `AGENTS.md` forbid.

**Found so far in the HTTP code.** The lines are those of `dac9983`:

| Place | What it does | What is wrong |
|---|---|---|
| [`onBytesRead( )`](../../../src/include/baselib/httpclient/Http1ConnectionTask.h#L1231) in `Http1ConnectionTask.h`, twice | `UnexpectedException` when the server sends data on an idle connection, and when a line of its response is too long | the server is at fault. Every other bad response of its is an `HttpException` |
| [`chkHttpResponse( )`](../../../src/include/baselib/http/SimpleHttpTask.h#L231) in `SimpleHttpTask.h`, and the check of a truncated response (`:1141`) | `UnexpectedException` for a response which cannot be read, and for one which ends too early | the same |
| [`chkResponseSize( )`](../../../src/include/baselib/http/SimpleHttpTask.h#L179) in `SimpleHttpTask.h`, and the sink of [`SimpleHttp2Task.h`](../../../src/include/baselib/httpclient/SimpleHttp2Task.h#L304) | `UnexpectedException` when a response is larger than the caller allows | it is the caller's own limit. `HttpClientRequestTask.h` throws a `BufferTooSmallException` for the same |
| [`chkClientProfile( )`](../../../src/include/baselib/http2/Session.h#L669) in `Session.h`, and the three functions which it calls | `UnexpectedException` for an HTTP/2 profile which cannot be used | the caller's input is at fault. For a header profile the same session throws an `ArgumentException` |
| The answers of a proxy in [`TcpTunnelStage.h`](../../../src/include/baselib/tasks/TcpTunnelStage.h#L742), at seven places | `InvalidDataFormatException` when a proxy answers something which cannot be read | the same client throws that type for a bad header of the caller's. So the REST server, for one, answers a 400 when its processor uses a proxy which is broken |

**Found so far in the rest of the library:** a messaging backend which cannot reach any broker
(`messaging/ForwardingBackendProcessingFactory.h`), and a `ping` which fails (`tasks/utils/Pinger.h`). Both throw an
`UnexpectedException`. `ServerNoConnectionException` and `ExternalCommandException` are there for such failures.

*Done on the branch `http2`, 2027-01-02, by CS-59,* all of them, in `4e8a5c1`. And by CS-61, in `de0e96d`, one more: a
client which made an exception of HTTP/2 again, of which a server had told it, got an `UnexpectedException`. What stays
is in §5 of [the audit](error-handling-audit-record.md), with the reasons.

**What is wanted.**

1. Every place which throws an exception or makes one is looked at, the HTTP/2 code first (`http2/`, `httpclient/`, `http/`,
   `httpserver/` and what they use of `tasks/` and `crypto/`), then the rest of the library and the programs. The question is
   whether the type says whose failure it is.
2. The wrong ones are fixed, each kind in all its places, with a test where the failure can be provoked.
3. What stays although another type would fit is named, with the reason.

**What to keep in mind**

- **A program may catch the old type.** Most of the HTTP client is new, and nobody can rely on its types yet. But
  `SimpleHttpTask.h` and the messaging code are older, so each change there goes into the release notes.
- **Some types travel.** A server sends the name of the type to its client (`data/eh/ServerErrorHelpers.h`), and the REST
  server chooses a status by the type (`rest/RestUtils.h`). There an `ArgumentException` or an `InvalidDataFormatException`
  becomes a 400, which blames the client. So neither may stand for a failure of a server which was asked.
- **A cancel of the new HTTP client stays an `UnexpectedException`** with the code `operation_aborted`. The design has it so, and
  callers ask for the code.

**Done when** every place has been looked at, the judgements are in [the audit](error-handling-audit-record.md), the wrong types
are fixed or the maintainer has decided otherwise, and the changes are committed.

**State.** *2027-01-02:* done on the branch `http2`, by CS-59 and CS-61 of [the plan for the branch
review](../http2-branch-review-implementation-plan.md), in `4e8a5c1` and `de0e96d`. What "Done when" asks for is there.
A script listed 1230 places, and section 5 of the audit says which had the wrong type and what stays, with the reason.
The item is open until the maintainer closes it.

**Where it comes from.** The fbl project met a server which drops its connections, and could not tell that failure from a defect.
The branch `hotfixes` corrected what it had found. The maintainer added this item on 2027-01-02, for the places like it.
