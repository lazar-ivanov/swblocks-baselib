# Fable on the branch `http2`: the review of 2026-12-31

*The text is as received. Only this heading and this paragraph were added, and the links were changed to work from this
file. Its line numbers are those of `2ccd3cf`. What became of each point is in
[the record](issues/http2-branch-review-2026-12-31-record.md).*

**Review of `http2` (`2ccd3cf`) against `lazari2` (`4c7aea0`): 28 commits, 267 files**

## Verdict

I found no defect that loses, repeats or wrongly sends a request, and none in the two High fixes (CS-24, CS-25). Every ISSUE-3 row marked "done on the branch" is done in the code. What I found is four error-handling residuals, none of them on ISSUE-3's list, and four small points. Nothing blocks a merge; finding 1 needs your decision.

Line numbers below are those of the `http2` worktree. Nothing was changed in either worktree.

## Findings, in the order to take them

### 1. An unexpected timer error has three different outcomes (decision)

- **What it is.** A timer handler expects two codes: expired or cancelled. The branch made handlers check for any other code, but not in one way:

| Outcome | Handlers |
|---|---|
| The process ends (`BL_CHK_EC` inside `BL_NOEXCEPT_*`) | [onConnectDeadline](../../src/include/baselib/httpclient/ClientConnectionTaskBase.h#L627), [onMaintenance](../../src/include/baselib/httpclient/ConnectionPool.h#L2537), [onTimerExpired](../../src/include/baselib/httpclient/HttpClientRequestTask.h#L2506), [onProtocolTimer](../../src/include/baselib/tasks/TcpSslBaseTasks.h#L177), the HTTP server's [read](../../src/include/baselib/httpserver/HttpServer.h#L141) and [write](../../src/include/baselib/httpserver/HttpServer.h#L413) timers |
| The task fails | the HTTP/2 driver's five timers, through [isExpired](../../src/include/baselib/http2/Http2ConnectionTask.h#L2884) |
| Ignored | the HTTP/1.1 driver's [onIdleDeadline](../../src/include/baselib/httpclient/Http1ConnectionTask.h#L2260) (silently) and the old client's [onTimer](../../src/include/baselib/http/SimpleHttpTask.h#L397) (a debug line) |

- **If it is not done.** Nothing today, since asio does not give a deadline timer another code. If one ever comes, a TLS handshake or an HTTP server connection ends the whole process with one line (`BL_NOEXCEPT_END` prints only `e.what()`). The same code on an idle HTTP/1.1 connection, or on the old client's timeout, is dropped, and that timer never fires.
- **Risk and blast radius.** [TcpSslBaseTasks.h](../../src/include/baselib/tasks/TcpSslBaseTasks.h) and [HttpServer.h](../../src/include/baselib/httpserver/HttpServer.h) are on every TLS connection and every HTTP server. There the branch changed "ignore" to "end the process", and I found no recorded decision for that.
- **The undecided part.** Which outcome is the rule: end the process, fail the owner, or ignore.
- **Recommendation.** Fail the owner where there is one (the task, or the request through an event). Keep the abort only for the pool's tick, which has no owner. Bring the two ignoring handlers in line. Reverse this if you regard such a code as a broken invariant of the process: then abort everywhere, those two included, and record that.

### 2. The HTTP/1.1 driver handles a refusal that cannot happen

- [tryRenderRequestHead](../../src/include/baselib/httpclient/Http1ConnectionTask.h#L649) catches the serializer's `InvalidDataFormatException` and answers `invalid_argument` ([line 816](../../src/include/baselib/httpclient/Http1ConnectionTask.h#L816)).
- Nothing the serializer checks can fail there:
  - `submit( )` has already checked the method with the same predicate ([line 2606](../../src/include/baselib/httpclient/Http1ConnectionTask.h#L2606));
  - a `net::Uri` cannot hold a bad target;
  - the driver always writes `Host`;
  - `HeaderList` validates on entry.
- The only way in is a test seam, [submitUnchecked](../../src/utests/utf_baselib_httpclient16/TestHttp1DriverRequestEndings.h#L111), which swaps the request behind the driver's lock.
- So this is the pattern the rules forbid (a throwing check in a `try`, turned into an error code), kept for a dead condition. ISSUE-3's row reads as if the path were live.
- The HTTP/2 driver has a reachable twin at [openWaitingStreams](../../src/include/baselib/http2/Http2ConnectionTask.h#L1146):
  - a URL without a scheme, given directly to the driver, is refused late with a bare `invalid_argument` and a debug line;
  - no `onFailure` is sent, so it is the one failure CS-33 left unexplained;
  - the HTTP/1.1 driver sends the same request.
- **Recommendation:** ask both at `submit( )` (for HTTP/2, `isRequestWellFormed` in `toSessionRequest( )`, throwing `ArgumentException`). Drop the HTTP/1.1 handler and the seam's rows.

### 3. The cancel in `initiateClose( )` is still swallowed

- The HTTP/2 driver uses the throwing [cancel](../../src/include/baselib/http2/Http2ConnectionTask.h#L3980), with a comment that a failure "would leave it waiting for good, without a word".
- Its only caller, [applyDecision](../../src/include/baselib/tasks/MultiOperationTask.h#L181), wraps `initiateClose( )` in `tryCatchLog( …, DEBUG_ONLY )`. The throw is logged at debug and dropped, and the task still waits.
- The HTTP/1.1 driver ignores the same code outright ([line 2339](../../src/include/baselib/httpclient/Http1ConnectionTask.h#L2339)).
- The plan's CS-24 note ("no longer ignores its error code") says more than is true.
- **Recommendation:** fix it in `applyDecision`, since the terminal path depends on that cancel. Until then, correct the comment.

### 4. Two deadlines cancel the connection without saying why

- [onPingDeadline](../../src/include/baselib/http2/Http2ConnectionTask.h#L3269) and [onDrainDeadline](../../src/include/baselib/http2/Http2ConnectionTask.h#L3568) call `requestCancelInternal( )` with no reason.
- The requests are told why, and the log has a debug line, but the connection task's own failure is a bare `operation_aborted`.
- The rule says a deadline reports a timeout. The base already has the mechanism: `onConnectDeadline` sets [m_cancelReason](../../src/include/baselib/httpclient/ClientConnectionTaskBase.h#L666).
- **Recommendation:** set a `TimeoutException` as the reason before the cancel.

### Small points

| # | Where | What |
|---|---|---|
| 5 | [Parser.h:296](../../src/include/baselib/httpserver/Parser.h#L296), [:325](../../src/include/baselib/httpserver/Parser.h#L325), [ParserHelpers.h:382](../../src/include/baselib/httpserver/detail/ParserHelpers.h#L382) | Three refusals still write numbers through the locale into the JSON error document. This is the residue of finding 7; a legacy 8-bit locale can put a non-UTF-8 octet there. |
| 6 | [Http2ConnectionTask.h:1699](../../src/include/baselib/http2/Http2ConnectionTask.h#L1699), [:3560](../../src/include/baselib/http2/Http2ConnectionTask.h#L3560), [:3646](../../src/include/baselib/http2/Http2ConnectionTask.h#L3646) | "Was there a connection error" is read from the reason text not being empty, and [Session.h:1753](../../src/include/baselib/http2/Session.h#L1753) can pass an empty one. A flag would be sturdier. |
| 7 | [BaseRestServerProcessingContext.h:463](../../src/include/baselib/rest/BaseRestServerProcessingContext.h#L463), [HttpServer.h:679](../../src/include/baselib/httpserver/HttpServer.h#L679) | Since P19 a 500 means the server's fault, but its cause is recorded only at debug level. |
| 8 | [Http2DirectedPeer.h:930](../../src/utests/include/utests/baselib/Http2DirectedPeer.h#L930), [TestHttpServerSendTimer.h:141](../../src/utests/utf_baselib_http4/TestHttpServerSendTimer.h#L141) | Two tests compare a transport code by hand. The first names only `not_connected` after a shutdown and may fail on Windows. |

## Older code outside the diff, for ISSUE-3

- [TaskBase::requestCancelInternal](../../src/include/baselib/tasks/TaskBase.h#L1050) logs a failed `cancelTask( )` at debug and drops it, like `applyDecision` in finding 3.
- `remoteEndpointIdNoWait` in [NetUtils.h](../../src/include/baselib/core/NetUtils.h#L167) answers `<unknown>` to every error code.

## How it was checked

- **Library and programs:** every changed file read in full diff; the HTTP/2 driver and the pool read whole. Every `catch` clause, timer handler and local `error_code` in those files was judged.
- **ISSUE-3's script, run again on the tip:** 161 clauses, 85 broad, 32 that go no further (156, 89 and 32 before). In the HTTP directories those that remain all look into a held exception and say so, except `logOnce` (by design) and `verifyCertificate` (still an open row).
- **Tests (about 35,000 lines):** swept for handlers, sleeps, by-hand codes, disabled cases and headers no module includes. The fixtures and a sample of cases were read, not every line.
- **Notes:** release notes sections 16 to 20, the Windows handoff, the record's table, the design's changes, and six work orders of the plan (CS-24, CS-25, CS-29, CS-32, CS-43 to CS-45).
- **Probes, all green:**
  - tier 1 of `check_split.sh`;
  - `builtin_profiles.py check`;
  - the generator's 73 unit tests;
  - a fingerprint check: the last commit is byte for byte the tree CS-45's gate ran on.
- **Evidence:** `/home/lazar/dev/github/http2-l0-state/logs/review-2026-12-31/`.
- **Not done:** no build and no test module was run, and nothing was checked on Windows.
