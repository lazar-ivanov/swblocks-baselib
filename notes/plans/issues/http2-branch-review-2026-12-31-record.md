# Review of the branch `http2`, 2026-12-31: record

**Date:** 2026-12-31. **Status:** RECORD, revision 5, which takes in the reviews of Carbon and of Astra, and the answer
of each to this record. Two decisions on older code were added to §3 on 2027-01-01. **Closed 2027-01-02:** each point,
and each place of §3, was corrected by `../http2-branch-review-implementation-plan.md`, CS-46 to CS-56, or stays by a
decision which stands there. Each says so, with the day and the change-set. Open are only the runs on Windows
(`windows-matrix-handoff.md`).

**What was reviewed.** `2ccd3cf`, the tip of `http2`, against `4c7aea0`: 28 commits, with CS-23 to CS-45 of
`../http2-full-review-implementation-plan.md`.

**Input.** Fable's review, kept as received in `../http2-branch-review-by-fable-2026-12-31.md`, and the reviews of the
same commit and day by Carbon and by Astra, which are not filed. This record is the one list to work from. It has each
of Fable's points with what the check at the source gave, and what was found beside it. §7 says what became of each of
Carbon's points, and §8 of each of Astra's.

**The result so far.**
- Every point of Fable's holds, but for one half of point 8, which needs no change.
- Of Carbon's 22 points, six are new and hold, in whole or in part: 9 to 14 here. Four more are about older code (§3).
  One is Fable's point 3, and the others were known, have no effect, or do not hold (§7). Carbon rates four points
  High, and none of them is.
- Of Astra's 41 points, 14 are new and hold, in whole or in part. They are the points from 15 on. Eight more are about
  older code (§3). The other 19 need a lack of memory, have no effect, are meant so, or do not hold (§8). Astra had
  rated three points High and two more High by their consequence, and none of them is.
- Two points are Medium (17 and 26), and nothing is High. Nothing here stops a merge. Astra had recommended holding it,
  and has withdrawn that (§8). The runs on Windows are still open, as before (`windows-matrix-handoff.md`).
- The most useful points are 7 and 26. On a server with the default settings, the cause of a 500 is found neither in
  the answer nor in the log. And a request goes out with the cookies of the moment when it was made, however much later
  it runs.
- Points 1, 2, 5 and 7 turned out wider than Fable has them, and so did the list of older code (§3).
- The maintainer has taken all three decisions (§4). In D3 that is the opposite of what Fable recommends.

**How to read it.**
- Points 1 to 8 have Fable's numbers, and 9 to 14 come from Carbon. Those from 15 on have Astra's own numbers, so some
  are missing: §8 has them all. A later round goes on with 56.
- *Medium*: an ordinary program can meet it, and nothing tells it so. *Low*: it needs unusual settings or a misbehaving
  peer, or it costs little. *Nit*: nothing goes wrong by it.
- *Confirmed* means that the real class was run and showed it. *Read* means that it comes from the code alone.
- Source paths are relative to `src/include/baselib/`, except those which begin with `src/`. Lines are those of
  `2ccd3cf`.
- The evidence is under `http2-l0-state/logs/review-2026-12-31/`: Fable's own, and in `analysis/` the probes with their
  results, the list of all timers, and what the logs of the gates say about failed cancels.

## 1. The points at a glance

| # | Severity | Point | Basis | What the check gave |
|---|---|---|---|---|
| 1 | Low | An unexpected code from a timer has three different outcomes | Read; confirmed that the process ends | Holds. Four of the library's timer handlers are missing in the table, and one of them ends the process on purpose. Decision D3, taken |
| 2 | Low | One driver handles a refusal which cannot happen, the other refuses a request late and without a reason | Confirmed | Holds, and is wider: both send a request whose URL has no host |
| 3 | Low | A failed cancel at the end of a connection is swallowed | Read | Holds. It has never happened in a gate |
| 4 | Low | Two deadlines end a connection without saying why | Confirmed | Holds |
| 5 | Low | Refusals of the HTTP server write numbers through the global locale | Confirmed | Holds, and is much wider: the time in every error document and in every log line follows the locale too. Decision D2, taken |
| 6 | Nit | Whether there was a connection error is read from its text | Read | Holds. The text cannot be empty today |
| 7 | Low | The cause of a 500 is logged only at debug level | Read | Holds. There is a third place. Decision D1, taken |
| 8 | Nit | Two tests compare a transport code by hand | Read | The first holds. The second is right as it is |
| 9 | Low | Two threads write the flag of a forced shutdown without a common lock | Confirmed | Holds, older than the branch. Nothing goes wrong by it |
| 10 | Low | A server which starts on a cancelled control token goes on accepting | Confirmed | Holds, older than the branch. It was known |
| 11 | Low | With a header profile made in code, `accept-encoding` can go out past the session | Confirmed | Holds |
| 12 | Low | New tests poll where the rules for tests want a rendezvous | Read | Holds, in about three times as many places as Carbon names |
| 13 | Nit | `throw;` stands outside a handler in a file which CS-45 changed | Read | Holds. ISSUE-3 has the place |
| 14 | Nit | The fidelity report does not say where the length of a streamed body goes | Read | Holds in part |
| 15 | Low | Why an upload's source failed is lost when the connection fails at the same moment | Confirmed | Holds in part: the failure leaves no trace. That the request may be sent again is decided |
| 16 | Nit | A REST server sends an empty message when it cannot make its answer | Confirmed | Holds, older than the branch. It takes a very small block |
| 17 | **Medium** | The echo example shows its own token | Confirmed | Holds, older than the branch. In the ordinary set-up it has one |
| 21 | Low | A timeout of less than a millisecond is no limit at all | Confirmed | Holds, older than the branch, which has made it worse: the wait for a connection has no limit any more either |
| 25 | Low | With a zero among the pool's limits, requests wait until their time is over | Confirmed | Holds, older than the branch |
| 26 | **Medium** | A request has the cookies of the moment when it was made, not of when it runs | Confirmed | Holds, older than the branch |
| 27 | Low | A `TRACE` goes out with content, and with the cookies of the jar | Confirmed | Holds, older than the branch |
| 28 | Nit | When a connection fails, its requests are told the reason, but not the exception behind it | Read | Holds. Before the branch they were told nothing |
| 31 | Low | A host which was refused stands in the error info, also in secure mode | Confirmed | Holds, older than the branch |
| 32 | Low | The gateway writes the cookies of a reply which it rejects into its log | Confirmed | Holds in part, older than the branch. It does so only when it is told to |
| 36 | Low | The gateway's time limit ends a request with "Operation canceled" | Confirmed | Holds in part, older than the branch. The status is right |
| 37 | Low | An error code changes the status which a backend names | Confirmed | Holds, older than the branch |
| 38 | Low | A 205 goes out with content | Confirmed | Holds, older than the branch |
| 41 | Low | With a header profile of one's own, the length of a streamed body can be lost | Confirmed | Holds. CS-35 brought it in |

## 2. The points

### 1. An unexpected code from a timer has three different outcomes

Fable's table is right. Asio ends the wait of a timer in two ways only: it has expired, or it was cancelled. Its
documentation says so, and in Boost 1.90.0 nothing else writes the code (`boost/asio/detail/timer_queue.hpp`, lines
159, 192 and 215). So nothing comes of it today. If another code did come, a handler outside the task macros would end
the process with one line, which names the file, the message and the code (*confirmed*).

**What the table lacks.** The library has 17 handlers of timers, and the table has 13. The other four:

| Handler | Another code |
|---|---|
| `TimerTaskBase::onTimer( )`, the base of all timer tasks and observables (`tasks/TaskBase.h:1851`) | ends the process, on purpose. Its comment says why: nothing else can be done there, and it should not happen but for a bug |
| the acceptor's back-off (`tasks/TcpBaseTasks.h:1051`), the pinger's timeout (`tasks/utils/Pinger.h:892`) | their task fails |
| the server's wait for its connections to end (`tasks/TcpBaseTasks.h:2388`) | is taken for an expiry, and it looks again. This is harmless |

So there is one rule in most of the code already: another code is thrown. In a handler with the task macros the task
fails, and in one without them the process ends, as with any other exception. Only the two handlers which ignore the
code break the rules on errors.

**What was recorded.** CS-27's note in the plan says that the handlers "throw on any other code". It does not say that
this ends the process, and the maintainer was told so only of the pool's timer. Fable is right that this had never been
decided. It is now (D3).

**The fix.** The code stays as it is, but for the two handlers which ignore the code: they get the same check. One
shared function in `tasks/` takes the place of the HTTP/2 driver's `isExpired( )`, and every handler of the HTTP code
asks it. So there is one place for the comment which D3 asks for.

*Done 2027-01-01, CS-50:* `tasks::isTimerExpired( )`, and its note names D3.

### 2. One driver handles a refusal which cannot happen, the other refuses late and without a reason

**Over HTTP/1.1** nothing which the serializer checks can fail. `submit( )` asks the method with the same predicate,
only the parser and `resolve( )` write the parts of a `net::Uri`, and a header list checks what goes in. So
`tryRenderRequestHead( )` (`httpclient/Http1ConnectionTask.h:649`) and the ending behind it (`:816`) are dead code.
Only a test reaches them, by a door of its own.

**Over HTTP/2** the late refusal is real (*confirmed*). The URL `/no-scheme`, given to `submit( )`, gets a handle. Then
the request ends with `invalid_argument` and no reason, and the server never hears of it. Over HTTP/1.1 the same
request goes out, with an empty `Host`.
- CS-33's review had seen this ending (`logs/cs33/review1/ends-without-a-reason.txt`, P2). CS-33's note in the plan
  lists what still ends without a cause, and does not name it.
- A comment says that `submit( )` would never make such a request
  (`src/utests/utf_baselib_h2client16/TestHttp2DriverWaitingRequests.h:223`). It does.

**It is wider.** Both drivers send a request whose URL has a scheme and no host, such as `http:/no-host` (*confirmed*):
HTTP/1.1 with an empty `Host`, HTTP/2 without `:authority`. RFC 9110 4.2.1 and 4.2.2 have such a URL rejected, and RFC
9113 8.3.1 wants an authority for `http` and `https`.

**Whom it reaches.** Only a program which uses a driver or the request task by itself. The session, the facade and the
pool's key need a scheme and a host.

**The fix.** A third rule beside `chkRequestMethod( )` and `chkRequestHost( )` in `http/RequestFields.h`: the URL of a
request has a scheme and a host, or it is an `ArgumentException`. Both drivers ask it in `submit( )`. Then both late
handlers go. The serializer and `Session::submitRequest( )` keep their checks, and what fails there is a broken
invariant, which fails the connection.

Fable asks for the check over HTTP/2 only. One rule for both is what CS-13 decided for the method and the host, so that
the outcome does not depend on the protocol. *Reverse:* somebody uses the HTTP/1.1 driver by itself with a URL such as
`//example.com/p`, which works today.

**What changes with it.** `Http1Driver_AnUnwritableRequestIsNotRetryableTests`, two rows of
`Http1Driver_ABadResponseIsExplainedTests` and the door `submitUnchecked( )` go (`utf_baselib_httpclient16`), and
`H2Driver_AMalformedRequestIsNotRetryableTests` becomes a refusal at `submit( )` (`utf_baselib_h2client16`). The new
rule gets its rows in `utf_baselib_httpclient11/TestRequestFields.h`. No other test gives a driver such a URL. In the
texts: ISSUE-3's row for `onStartRequest( )`, CS-32's step 2 and CS-33's note in the plan, and a line in the release
notes.

*Done 2027-01-01, CS-48.* The release notes have no line, since the client is new.

### 3. A failed cancel at the end of a connection is swallowed

It is as Fable says. The HTTP/2 driver uses the cancel which throws, and `applyDecision( )`
(`tasks/MultiOperationTask.h:181`) logs what it throws at debug level and drops it. The task then waits for a read
which nothing wakes. The HTTP/1.1 driver ignores the same code (`httpclient/Http1ConnectionTask.h:2339`). The comment
at the cancel (`http2/Http2ConnectionTask.h:3976`) and CS-24's note in the plan say more than is so.

**Can it happen?** Not on Linux or macOS: there the cancel of an open socket cannot fail. On Windows it goes through
`CancelIoEx`, whose error asio hands on. It has not been seen: in 3,629 logs of test modules from the gates of CS-24 to
CS-45, all on Linux, the only failures are those of a case which provokes them.

**The fix.** Fable leaves the shape open. Proposed:
1. In both drivers, a cancel which fails goes to the log whole, and the socket is closed. That ends every pending
   operation on every platform. It is safe there, since `initiateClose( )` runs on the strand. The driver also sets
   `m_wasSocketShutdownForcefully`, as it does beside its shutdown, or a TLS shutdown would start on a closed socket.
2. `initiateClose( )` becomes `NOEXCEPT`. Nothing in it throws any more, and `applyDecision( )` needs no handler.

The other shape is to end the process. It is less code, but on Windows the failure is at least possible, and here there
is a way to reach the goal all the same.

**What changes with it.** Only the two drivers and tests use this base class. In `utf_baselib_tasks2`,
`Tasks_MultiOperationTaskSingleThreadedTests` and its twin with more threads lose the part which throws out of
`initiateClose( )`. No case can provoke a failed cancel on Linux.

*Done 2027-01-01, CS-51,* in another way than proposed. The drivers write the refusal to the log and do not close the
socket, since a close on the strand would write its handle while the thread which cancels reads it (P27 of the plan).
The acceptor of a server is closed.

### 4. Two deadlines end a connection without saying why

*Confirmed* for both: the connection's task ends with "Operation canceled" and nothing behind it. A request which is on
the connection when its `PING` is not answered is told so. When the drain's deadline comes, no request is left on it.

**Whom it reaches.** Only who reads the failure of the connection's own task. The pool does so for a connection which
was never usable, and these two deadlines come on one which was. So it costs little.

**The fix.** A function in `httpclient/ClientConnectionTaskBase.h` which cancels with a reason, as
`onConnectDeadline( )` does it today: only where nobody has cancelled yet, and a reason which is there already stays.
All three deadlines call it, each with a `TimeoutException` that has the text of its log line. The rows for it go to
`utf_baselib_h2client19`, whose helper `causesAfter( )` can already return the task's failure.

The TLS handshake's deadline and the HTTP server's two do the same, in older code (§3).

*Done 2027-01-01, CS-50,* for all six deadlines, and further down: in the base class of every task with a socket.

### 5. Refusals of the HTTP server write numbers through the global locale

*Confirmed.* The global locale is the one which a program sets for itself with `std::locale::global( )`. Neither the
library nor a program in this repository sets one, so all of this concerns only a program which uses the library and
does. Then the numbers in the three texts are grouped: `2,000,000` under an American one. That alone is harmless.

**It is wider than Fable has it.** A fourth such text is the refusal of a response which is too large
(`rest/BaseRestServerProcessingContext.h:354`). And three functions of `core/`, all older than the branch, follow the
locale as well (*confirmed* with gcc and clang, `analysis/locale-results.txt`):

| What writes | What it gives under an American locale | Where it goes |
|---|---|---|
| `BL_MSG( )` (`core/MessageBuffer.h:83`) | `Listening on port 8,443` | all messages: the log, exceptions, error documents |
| `time::getLocalTimeISO( )` (`core/TimeUtils.h:99`) | `2026-12-31T18:48:20.979,890-05:00`, which is no ISO time, also not for the library's own `regexLocalTimeISO( )` | every log line, every exception, `timeThrown` in every error document |
| the older JSON backend, which devenv2 to 6 use (`core/detail/JsonSpiritImpl.h`) | `{"whole":2,000,000}`, which cannot be read back | every JSON document with a number from 1,000 on |

Boost.JSON, the backend of devenv7, does not follow the locale.

**When a document becomes unreadable.** With devenv7 only under a locale with an 8-bit character set and a separator
above 127, such as `fr_FR.ISO-8859-1`. The document is then not valid UTF-8. Correcting the four texts does not cure
that, nor does correcting `BL_MSG( )` alone, since the time in the same document has the octet too.

What is done is D2.

*Done 2027-01-01, CS-49,* as D2 has it, for all messages, the time and the older JSON backend. So were the text for an
HTTP/2 error code without a name, and two more which go into the log: how long something took, in the line of
`utils::ExecutionTimer`, and the version of a plug-in.

### 6. Whether there was a connection error is read from its text

It holds. It cannot go wrong today: the engine throws every such error with a text, and most of them through
`throwConnectionError( )`, which puts words of its own ahead of it. If an empty text came, the connection would end as
a success, and the requests would be told nothing.

**The fix.** A flag which `onConnectionErrorEvent( )` sets, and which the three places ask.

*Done 2027-01-01, CS-50.*

### 7. The cause of a 500 is logged only at debug level

It holds, and it belongs further up. When a REST server fails for a reason which nobody foresaw, the client gets a 500
with a general sentence, because errors are redacted by default. The cause goes to the log at debug level, and the
default level is info. So nothing is left by which such a failure can be found. This is not new: before CS-40 the
answer was a 400, and the log was the same.

**A third place:** the gateway answers 502 for a reply which it cannot use, and logs why at debug level
(`rest/HttpServerBackendMessagingBridge.h:1182`).

At which level these belong is D1.

*Done 2027-01-01, CS-47,* at all three places. What counts is the status which goes out.

### 8. Two tests compare a transport code by hand

**The first holds.** The test peer's `shutdownSend( )` (`src/utests/include/utests/baselib/Http2DirectedPeer.h:930`)
names only `not_connected`. On Windows, a connection which the other side has reset can give two other codes there, and
the case would fail. *The fix:* ask `TcpSocketCommonBase::isExpectedSocketException( )`, which the library's own
teardown asks after the same call and which knows the codes of Windows.

**The second needs no change** (`src/utests/utf_baselib_http4/TestHttpServerSendTimer.h:141`). Over TLS this `eof` is
no code of the transport. Asio gives it only when the `close_notify` has come, and "stream truncated" otherwise, on
every platform. That is exactly what the case has to see.

*Done 2027-01-02, CS-55.*

### 9. Two threads write the flag of a forced shutdown without a common lock

*Confirmed* with ThreadSanitizer: one to three reports in each of four runs. `initiateClose( )` of both drivers sets
`m_wasSocketShutdownForcefully` on the strand (`http2/Http2ConnectionTask.h:3970`,
`httpclient/Http1ConnectionTask.h:2332`), and may not take the task lock. `cancelTask( )` sets it under that lock on
the thread which cancels (`tasks/TcpStrandedStreams.h:232`). The pool does that as soon as it hears of the stream's
end, so at the same moment.

Both write `true`, and whoever reads it does so later and under the lock. So nothing goes wrong by it, and it is a race
only by the letter of the language. Carbon rates it High. It is older than the branch. CS-32 had found and corrected
the same for a cancelled stream, and left this one.

**The fix.** The flag becomes atomic (`tasks/TcpBaseTasks.h:69`). Tried: no report in three runs.

*Done 2027-01-01, CS-51.*

### 10. A server which starts on a cancelled control token goes on accepting

*Confirmed.* The token was cancelled first and the server started then. After 1.5 seconds it still accepted, and a
second cancel of the token ended it. `TcpServerBase::scheduleTask( )` puts the server on the token's list
(`tasks/TcpBaseTasks.h:2384`), and the token does not cancel what comes onto its list later.

That was known: `Tasks_SimpleTaskControlTokenTests` holds it on purpose, and CS-44 left it. It takes a cancel in the
moment before the server starts, as when a gateway loses its broker just then.

**The fix.** Once it is on the list, the server asks the token, and cancels itself. Tried: it ends at once. The token
and its case stay as they are.

*Done 2027-01-01, CS-51.*

### 11. With a header profile made in code, `accept-encoding` can go out past the session

*Confirmed.* The rules say that the session computes this field whatever the profile has for it
(`httpclient/HeaderProfileRules.h:53`), since it offers only codings which it can decode. That is not so when the
profile names the field in the `headerMap` of a kind (`isInTheTable( )`, `httpclient/ClientSession.h:1357`). Then the
profile's own text goes out, although the session has no decoder, or the caller's.

Only a program which makes its own profile can do that. No built-in profile does, a JSON profile cannot, and Chromium
does not have the field in this table either.

**The fix.** `faultOfHeaderMap( )` refuses it, with a row in the tests of the rules. The same function compares the
names of a `headerMap` only up to a zero octet (`httpclient/HeaderProfileRules.h:230`), which Astra found (its 44). It
compares the whole names then.

*Done 2027-01-02, CS-52,* with the names up to their end.

### 12. New tests poll where the rules for tests want a rendezvous

`src/utests/AGENTS.md` says: "Never poll or sleep before an assertion — a poll loop before an assertion is a missing
rendezvous, and the fix belongs in the harness, not the case." The branch has fourteen new loops which ask for a state
every few milliseconds. Carbon names five of them.

Each waits for the very thing which the case then checks, and has a limit, or ends with its task. No red of a gate or
of the rounds of 50 runs came from one of them. So they break the rule, and are no flaky tests.

**The fix.** Where the case itself owns the state, `utest::TestSignal` takes the place of the loop, as in
`TestControlToken.h`, `TestAutoPushConnection.h` and `TestConversationTask.h` (`utf_baselib_tasks2`). Where a loop asks
the library for a state which has no event, the plan decides whether it is worth a hook.

**Two things more in the tests,** from Astra's review. A case waits 50 ms and then checks that nothing was sent
(`src/utests/utf_baselib_h2client19/TestHttp2SilentConnection.h:672`): when the machine is slow, it passes without
having seen anything. And five of the test peers keep only `e.what( )` of what went wrong in them, where the rules on
errors want the failure whole: `Http1DriverTestUtils.h:773`, `Http1DriverTlsTestUtils.h:473`, `Http2TestServer.h:1329`,
`TlsWirePeer.h:657` and `TlsEndingPeer.h:523`, all in `src/utests/include/utests/baselib/`.

*Done 2027-01-02, CS-55.* Eleven loops ask for something of the case's own, and wait for a signal now. Those which ask
for a state of the library stay, and `src/utests/AGENTS.md` says when one may (D7). The 50 ms are gone: the case asks
the driver whether the request waits. The peers keep their failure whole.

### 13. `throw;` stands outside a handler in a file which CS-45 changed

It is at `messaging/asyncrpc/ConversationProcessingBaseImpl.h:783`, in a callback of `tryCatchLog( )`. It works, and
ISSUE-3 has it. But by the rules on errors a place in a file which a change-set touches is corrected with it, and CS-45
did not.

**The fix.** The handler stands there itself, logs and rethrows.

*Done 2027-01-02, CS-54a,* and in the proxy of the chunks as well.

### 14. The fidelity report does not say where the length of a streamed body goes

The report says where the driver puts `content-length` when the profile has no place for it, which is so for Safari's.
It asks for a buffered body only (`fidelityFacts( )`, `httpclient/ClientSession.h:1205`), so for a streamed one with a
length it says nothing. Nor does it say that a `POST` or a `PUT` without a body goes out without the
`content-length: 0` which browsers send. Carbon has it that this zero is sent there, which is not so. The third case
which it names needs a profile made in code with one of the two marks and not the other. More than the report is wrong
there: point 41.

**The fix.** The report asks whether the request has a body of either kind, and names the missing zero where one is
due, which is what `isEmptyBodyLengthDue` says (`httpclient/ClientSession.h:1794`).

*Done 2027-01-02, CS-52.*

### 15. Why an upload's source failed is lost when the connection fails at the same moment

*Confirmed.* The request task takes its events in batches. When one batch has both a call for more of the upload and
the end of the connection, the end decides how the request fails, and the caller's source is read behind that. If that
read throws, `applyEvents( )` hands the exception to `failWith( )`, which has a failure already and returns without a
word (`httpclient/HttpClientRequestTask.h:767`, `:2168`). So it is neither in the request's failure nor in the log.
CS-25 had seen to it that a second failure is logged, but only for one among the deferred calls.

**What does not hold.** Astra rates it High because the request may then be sent again. That was decided so (row I5 of
`astra-remediation-owed-work.md`), and the comment at `isOwnFailure( )` says why
(`httpclient/HttpClientRequestTask.h:2861`): the connection failed by itself, and a source is rewound for the next try.
One which goes on failing ends the request there, with its own failure.

**The fix.** What `failWith( )` cannot take goes to the log whole, as in `runDeferred( )`.

*Done 2027-01-01, CS-46.* But for a cancel or a timeout, which says nothing new behind the end of a request.

### 16. A REST server sends an empty message when it cannot make its answer

*Confirmed,* with a block which is too small. When `processingImpl( )` throws, the reply is sent all the same, because
the continuation does not ask how the task before it ended (`rest/BaseRestServerProcessingContext.h:527`). What goes
out is what the block has in it then: here, nothing.

CS-40 sees to it that an answer fits. What is left is a block of less than about 1 KB, where the library's blocks have
1 MB, and a lack of memory. The broker refuses such a message. So the client waits until its time is over, as it would
if nothing were sent.

**The fix.** The continuation returns nothing when the task before it has failed.

*Done 2027-01-01, CS-47.* There was more to it. A request which was cancelled while it waited, as when the server
stops, sent the request itself back. And nobody heard of a request which could not be read, or of a reply which could
not be sent. The log has each of them now.

### 17. The echo example shows its own token

*Confirmed.* To `GET /responseMetadata` and `GET /cookie/...` the echo server answers with the protocol part of its own
reply (`examples/echoserver/EchoServerProcessingContext.h:450`). That has the token in it by which the server makes
itself known to the broker. So whoever can send a request through the gateway can read the token.

It is no unusual set-up. The gateway drops the replies of a server which is not authenticated, unless it is started
with `--no-server-authentication-required`. So the echo server behind it has to have a token, and gets it on its
command line. This is older than the branch. But CS-40 took the credentials out of this example's log
(`protocolForLog( )`, `:123`), and should have seen this.

**The fix.** What is shown is made without the identity of the sender.

*Done 2027-01-01, CS-47.*

### 21. A timeout of less than a millisecond is no limit at all

*Confirmed.* With a timeout of 500 microseconds, a request to a server which never answers still runs after two
seconds. With 1,000 it ends at once. `isArmed( )` counts whole milliseconds (`httpclient/HttpClientRequestTask.h:146`),
while the contract says: "A duration of zero or less means no deadline" (`httpclient/ClientTypes.h:523`).

Nobody writes down such a timeout. But a program which hands on what is left of a limit of its own can come to one, and
then has none. CS-31 had met this inside the request task, and CS-37 in the facade. The timeout which a caller gives to
a session was left.

**The branch has made it worse,** which Astra found (*confirmed* on both branches). On `lazari2` the pool gave such a
request its own default, so that the wait for a connection ended after 30 minutes. Since CS-25 a request which says
zero waits without a limit, which is right, and since CS-31 the request task says zero for a timeout which it takes for
none (`httpclient/HttpClientRequestTask.h:923`). So now nothing ends that wait.

**The fix.** `isArmed( )` asks whether the duration is above zero, and so does the pool's `isEnabled( )`
(`httpclient/ConnectionPool.h:1037`). The timers can take microseconds.

*Done 2027-01-01, CS-46.* What is left of a deadline is no longer rounded up to a millisecond either.

### 25. With a zero among the pool's limits, requests wait until their time is over

*Confirmed* for `maxTotalConnections`. The pool accepts the zero, never opens a connection, and each request fails with
"has timed out", which takes 30 minutes by default. By the code, the same happens with `maxConnectionsPerKey`, and over
HTTP/2 with `maxStreamsPerConnection` to every request but the first one of a connection. A program can well mean "no
limit" by a zero, and nothing tells it that this is not so.

**The fix.** The constructor refuses a zero in the four limits, beside its two other checks
(`httpclient/ConnectionPool.h:984`).

*Done 2027-01-01, CS-46.*

### 26. A request has the cookies of the moment when it was made

*Confirmed.* The session reads its cookie jar in `createRequestTask( )`, together with the request's other fields
(`httpclient/ClientSession.h:1666`, `:1777`). So:
- a request which was made before the login has run goes out without the cookie of the login;
- one which was made before the jar was cleared still sends what was in it then. The same goes for a cookie which has
  expired meanwhile, or was replaced.

Nothing tells the program: the request goes out, and only the server sees what is missing. No unusual setting is
needed. It is enough to make several requests and to put them into a queue which runs them one after the other.

A browser reads its jar when a request leaves. And the time limit of a request had the same fault: it began when the
request was made, until CS-31 moved it to the start of the run (finding 6 of the record of 2026-12-27, rated Medium).
Redirects and further tries are not affected, since each is made when its turn comes. Nor are the facade, which keeps
no cookies, and `bl-tool`, which makes one request and runs it.

**The fix.** The jar is read when the task is scheduled for the first time, and the first hop is made then.
`createRequestTask( )` goes on checking the request, because that is where one which cannot be sent is refused. But it
leaves the jar alone. Reading it counts as a use of every cookie which it gives out (`httpclient/CookieJar.h:1059`),
and when the jar is full, the cookie which was used longest ago goes first. So today a request which never runs has a
say in that too. Three traps:
- a cancel which came before must reach the new hop;
- making a hop counts as an attempt;
- `scheduleNothrow( )` may not throw, so what goes wrong there has to become the failure of the task.

That the jar is left alone, and the third trap, come from Astra's answer.

*Reverse:* a program which relies on a request keeping the cookies of the moment when it was made. Then the
documentation of `createRequestTask( )` says so instead.

*Done 2027-01-01, CS-46.*

### 27. A `TRACE` goes out with content, and with the cookies of the jar

*Confirmed.* RFC 9110 9.3.8 forbids both to a client. A server answers a `TRACE` with the request as it came, so its
fields can be read in the answer. It takes a program which asks for this method by itself.

**The fix.** The rules in `http/RequestFields.h` refuse a `TRACE` which has content, or a field with credentials
(`Authorization`, `Cookie`, `Proxy-Authorization`), for both drivers. The session puts no cookie of its jar on one. It
goes with point 2, which changes the same file. To refuse the method altogether, as browsers do, would be less code.
But it would take a valid request away from whoever sends one today.

*Done 2027-01-01, CS-48.*

### 28. When a connection fails, its requests are told the reason, but not the exception behind it

When the engine ends a connection by an error, it closes every stream with the error's code and text
(`http2/Session.h:3919`), and the failure of each request is made from these two (`makeStreamCause( )`,
`http2/Http2ConnectionTask.h:1609`). The exception itself, with its type and the line which threw it, is told only to
the requests which still waited for a stream (`makeConnectionErrorCause( )`, `:1666`). The rules on errors want a cause
to be chained. Little is missing, since the code and the text say what was wrong.

**The fix.** The event of such a stream carries the exception as well, and the driver chains a copy of it.

*Done 2027-01-01, CS-50,* and for a stream which the engine ends by an exception of its own as well.

### 31. A host which was refused stands in the error info, also in secure mode

*Confirmed.* When the facade gets `user:password@example.com` as its host, it refuses it with a text which leaves the
host out on purpose. Then it adds the request's URL to the exception, with the host as it was given
(`httpclient/SimpleHttp2Task.h:554`). Secure mode hides the path there, but not the host. It takes a program which
writes a password where only the name of a host belongs.

**The fix.** When it is the URL which was refused, the exception gets none.

*Done 2027-01-01, CS-48.* Where the host was refused, the error info says `[REFUSED]`, and so does each message which
names the URL. Two did, for a timeout which is over at once and in `throwHttpException( )`. Where only the path was
refused, the host stays in.

### 32. The gateway writes the cookies of a reply which it rejects into its log

*Confirmed.* With `--log-unauthorized-messages` the gateway logs each reply of a server which is not authenticated, or
is not the one which it expects, at debug level (`rest/HttpServerBackendMessagingBridge.h:766`, `:797`). It writes the
whole protocol part, and the reply's header fields are in it, `Set-Cookie` too. The rules on errors allow no cookie in
a log of any level. The sender's token is not there, since the broker has taken it out by then.

CS-40 changed this file, and took the credentials out of the same text in the echo example. So it should have done that
here.

**The fix.** `protocolForLog( )` moves from the echo example to `rest/RestUtils.h`, takes out a reply's `Set-Cookie` as
well, and both use it.

*Done 2027-01-01, CS-47,* in another way. Whoever sends such a message can put anything into it, and the data model
writes out again what it does not know. So the gateway's line has a few fields by their names, and nothing else.

### 36. The gateway's time limit ends a request with "Operation canceled"

*Confirmed.* When a backend does not answer in time, the gateway fails the request with the same exception as when it
stops itself (`rest/HttpServerBackendMessagingBridge.h:703`, `:326`). The client gets the right answer, a 504. But the
failure, and with it the log, says "Operation canceled" in both cases, and never that a time limit was reached. It is
point 4 in another place: only the code which cancels can say why.

**What does not hold.** That a cancel is answered with a 504 too is meant so, as the comment at
`getProcessingErrorStatusCode( )` says. When the gateway stops, nobody gets that answer any more.

**The fix.** The time limit fails the request with `timed_out`, and with a text which names the limit. The server makes
a 504 of this code already (`httpserver/HttpServer.h:612`).

*Done 2027-01-01, CS-47.*

### 37. An error code changes the status which a backend names

*Confirmed.* Since CS-39 an `HttpServerException` with a status from 400 to 599 says by itself what the answer is. But
the two functions which write the answer look at the exception once more, and when it also has an error code which they
know, that code decides (`rest/RestUtils.h:339`, `:369`). So 429 together with `no_such_file_or_directory` is answered
with a 404. A REST server behind the gateway answers the same exception with the 429, as it should.

**The fix.** Both functions leave the status alone when such an exception names it.

*Done 2027-01-01, CS-47.*

### 38. A 205 goes out with content

*Confirmed.* RFC 9110 15.3.6 says that "a server MUST NOT generate content in a 205 response". CS-39 took the content
away from the 204 and the 304 only (`canHaveContent( )`, `httpserver/Response.h:67`). A 205 has the one which it was
given, or `{"statusCode" : 205}`.

**The fix.** A 205 goes out without content. But it keeps its `Content-Length`, with a zero, since a client does not
know from this status that no content follows (RFC 9112 6.3).

*Done 2027-01-01, CS-47.*

### 41. With a header profile of one's own, the length of a streamed body can be lost

*Confirmed.* A header profile can have two places for `content-length`: one for the length of a body, and one for the
zero of a `POST` or `PUT` without a body. The rules accept a profile which has only one of them. With only the second,
the session takes the length which the caller gave for a streamed body to be placed, and then writes it nowhere
(`httpclient/ClientSession.h:913`, `:1022`). The request goes out without a length. Every built-in profile has both
places or none.

**The fix.** When the profile has no place for the length of a body, the caller's field goes where the rest of its
fields goes.

*Done 2027-01-02, CS-52,* and the other way round as well, which its review found: with only the first of the two
places, the zero which a caller gives for a `POST` or `PUT` without a body was lost in the same way.

## 3. Older code, for ISSUE-3

This code is not in the branch's changes. The first three places were added to ISSUE-3's list, in the `README.md` of
this folder, which is committed since `7443a33`. The others are in the audit, `error-handling-audit-record.md`.

- **A failed cancel is logged at debug level and dropped** in `TaskBase::requestCancelInternal( )` and
  `requestCancelOrReissueInternal( )` (`tasks/TaskBase.h:1050`, `:1097`). Beside Fable's point: also in
  `TcpSocketCommonBase::shutdownSocket( )` (`tasks/TcpBaseTasks.h:373`), through which every forced cancel of a TCP
  task goes. The logs of the gates have none of these either.
  *Done 2027-01-01, CS-51:* the line is at level `error` (D5).
- **`net::remoteEndpointIdNoWait( )`** (`core/NetUtils.h:167`) answers `<unknown>` to every error code. Only log lines
  of the HTTP server use it. *Done 2027-01-02, CS-53.*
- **Three more deadlines cancel without a reason** (beside Fable's point 4): the one of the TLS handshake and shutdown
  (`tasks/TcpSslBaseTasks.h:159`), and those of the HTTP server's read and write. Only
  `httpclient/ClientConnectionTaskBase.h` has a way to give a reason. *Done 2027-01-01, CS-50.*

From Carbon's review, checked at the source:

- **Causes which are cut off.** `parseAndProcessProtocolData( )` (`messaging/BrokerBackendProcessing.h:217`, `:273`)
  makes a new exception in place of the parser's, and takes every exception for a bad UUID. A comment there explains
  the second with a defect of GCC 5 and 6. *Done 2027-01-02, CS-54a.* The same goes for the JSON parser's own exception
  (`core/detail/BoostJsonImpl.h:385`, `:457`) and for a command line which cannot be split
  (`core/detail/OSImplUNIX.h:1518`). *These two: done 2027-01-02, CS-53.*
- **Only `e.what( )` is logged** where an observer has gone (`reactive/ObservableBase.h:515`). *Done 2027-01-02,
  CS-54b.*
- **`javaCallback( )`** (`jni/JavaBridge.h:292`), which ISSUE-3 has, tells Java nothing at all when the exception has
  an empty text. Java then takes what the callback had written so far for the answer (`:304`). And whatever throws
  outside the `try` there, such as the set-up of the buffers, ends the Java process. *Done 2027-01-02, CS-54b:* Java
  hears of both.
- **A JSON text which cannot be parsed goes to the log at trace level** (`core/detail/BoostJsonImpl.h:367`, and the
  older backend). It may have a credential in it, as its comment says. That was decided so on 2026-09-04. The rules on
  errors, which are newer, allow no credential in a log of any level. *Decided by the maintainer, 2027-01-01, as
  recommended:* it stays, and the rule names it as its one exception (D9 of
  `../http2-branch-review-implementation-plan.md`), since CS-53 (2027-01-02). This record had put the same question for
  a conversation, which writes each message that it sends to the log at trace level
  (`messaging/asyncrpc/ConversationProcessingBaseImpl.h:329`). It does not arise there: what is written leaves out the
  sender's identity, which has the token, and the payload (`messaging/MessagingUtils.h:1287-1345`).

From Astra's review, checked at the source:

- **An internal failure of the broker reads as a refused authorization.** A failure which has no code of its own gets
  `AuthorizationFailed` (`messaging/BrokerBackendProcessing.h:526`,
  `messaging/BrokerDispatchingBackendProcessing.h:384`), and a client of the gateway sees a 401. A comment says that it
  is meant so. *Decided by the maintainer, 2027-01-01, as recommended:* it stays, and the broker logs such a failure
  whole at level `error` (D10 of the same plan). *Done 2027-01-02, CS-54a.*
- **The storage which keeps chunks as files** answers "the chunk does not exist" to every error of `file_size( )`, and
  asks the file system a second time to find out what another failure was
  (`messaging/DataChunkStorageFilesystem.h:233`, `:257`, `:309`). *Done 2027-01-02, CS-54a:* it goes by the error
  code.
- **`FanoutTasksObservable`** drops what `flushAllPendingTasks( )` throws while it shuts down, and then asks again and
  again (`reactive/FanoutTasksObservable.h:245`). The comment below says that it disconnects. No class of the library
  gets there, because none of their flushes throws once the observable has failed. *Done 2027-01-02, CS-54b:* it is
  logged as a warning, and the observable disconnects.
- **The thread pool's `abortIfUnhandled`** changes nothing for a thread: the process ends either way
  (`core/ThreadPoolImpl.h:112`). In the destructor it decides whether a failure is dropped without a word (`:291`).
  Nobody in this repository sets it. *Done 2027-01-02, CS-53:* it is gone.
- **The pinger** reports only the exit code of a `ping` which has failed, without the command and its output
  (`tasks/utils/Pinger.h:363`). *Done 2027-01-02, CS-54b.*
- **`validateTime( )`** finds out by a conversion which throws whether a text is a number
  (`core/DateTimeValidationUtils.h:75`). *Done 2027-01-02, CS-53.*
- **`bl-tool http request`** does not notice when its response cannot be written to the standard output
  (`src/local/apps/bl-tool/commands/HttpRequest.h:261`), and adds a line break to a last line which had none. For a
  file it does notice (*confirmed*), other than Astra has it. *Done 2027-01-02, CS-56:* it fails then, and so do
  `generate base64resource` and five commands whose result goes there by the log, which had the same defect. The line
  break stays (P34).

## 4. The decisions

They are the maintainer's, and all three were taken on 2026-12-31.

### D1. At which level a server logs a failure of its own (point 7)

**Decided by the maintainer, 2026-12-31, as recommended:** the level `error`, with the whole failure, for the 500s of
the REST server and of the HTTP server and for the gateway's 502 for a reply which it cannot use. Everything else stays
at debug: the 4xx, and the 504 of a backend which is too slow.

- **What it is.** A server which fails for an unforeseen reason answers 500, and writes the cause to its log at debug
  level, which is off by default. The gateway does the same for its 502. So somebody who runs such a server sees the
  500s and cannot find out why.
- **What it costs.** Three log lines change. Each such failure adds about a page to the log, and a client which can
  provoke one can repeat it. And what an application puts into its exceptions then stands in the ordinary log.
- **What stays at debug as well:** the answer itself, which the HTTP server logs beside the failure
  (`httpserver/HttpServer.h:695`). It can have header fields in it, when a program formats its errors by itself.
- *Reverse:* a server on which such failures are ordinary. Then one line at `error`, and the rest at debug.
- *Done 2027-01-01, CS-47.* The comment in `scheduleStdErrorResponse( )` of `httpserver/HttpServer.h` names this
  decision, and the two other places point to it.

### D2. Whether the library's texts follow the locale of the program (point 5)

**Decided by the maintainer, 2026-12-31, as recommended:** they do not. Three functions of `core/` write plainly,
whatever the global locale is: `BL_MSG( )`, `getLocalTimeISO( )` and the writer of the older JSON backend.

- **What it is.** Point 5 has the table. Under a global locale which groups digits, the messages and the times which
  the library writes are grouped as well, and with the older JSON backend the numbers in JSON documents too. That
  reaches only programs which call `std::locale::global( )` with such a locale. The sign of one is a comma, a dot or a
  space within the fraction of the second in each line of its log.
- **What it takes.** The first is one line, the others about ten and five. All three were tried in a scratch copy:
  everything is right under each of the locales tried, and a message costs 75 ns in place of 70. They are core headers,
  so the gate is that of the whole library.
- **What changes for a program.** Without such a locale, nothing. With one, `8,443` becomes `8443` in its messages and
  log lines, `1,5` becomes `1.5`, and the times are ISO times again. This belongs into the release notes.
- **What was not taken.** To correct only the four texts of point 5: the times would stay wrong, and the documents
  which cannot be read would stay unreadable. To repair the finished error document: the times and the log would stay
  as they are. It would cover one thing more, the error texts of the operating system in an 8-bit character set (not
  tried), and can be added when somebody needs it. To say only that a program must not set such a locale.
- *Reverse:* a program which wants the numbers in its log written in its own way.
- *Done 2027-01-01, CS-49.* The comment in `core/MessageBuffer.h` names this decision.

### D3. What a timer's handler does with a result which a timer never has (point 1)

**Decided by the maintainer, 2026-12-31, as recommended:** nothing is done about it. Such a result is thrown, and where
the handler is a `BL_NOEXCEPT` block the process ends. The two handlers which have no check yet get the same one.

**This goes into the code as well, in comments, when it is implemented,** so that no later review raises it again (the
maintainer, on the same day). The comment stands at the shared function of point 1, and says:
- that the wait of a timer has two results only, and which;
- that any other one is thrown, and ends the process where the handler is a `BL_NOEXCEPT` block;
- that this is on purpose, decided by the maintainer on 2026-12-31, with this record named.

Each handler which is a `BL_NOEXCEPT` block has one line more, which points there: a reviewer who reads only the
handler has to find it.

- **What it is.** Asio hands the result of every operation to a handler in the same general type, `error_code`: a
  number and its category. A read can end in many ways, and needs that. The wait of a timer has two: success, when the
  time is over, and `operation_aborted`, when it was cancelled. So the type allows other values, and a timer does not
  give any.
- **Can it happen?** Not in ordinary operation, whatever goes wrong:
  - *No memory:* Asio allocates when a wait is started, and throws from there (`boost/asio/detail/timer_queue.hpp:93`).
    So it is an ordinary exception in the code which starts the wait, and never a result of the timer.
  - *The timer of the operating system fails:* Asio falls back to another way of waiting, or does not notice. The
    handler is not told.
  - What is left is a defect of Asio, memory which was overwritten, a later Asio with another contract, and a test
    which calls the handler by hand.
- **What the check does.** `BL_CHK_EC` throws. The rules on errors ask for that: a handler names the codes which it
  expects, and throws on the others. What the exception leads to is decided by the block around it:
  - Six handlers are `BL_NOEXCEPT` blocks, whose end prints the message and ends the process. So there the two together
    act as a runtime assertion, as they do for any other exception in these handlers. The old client's handler, which
    gets the check, is such a block too.
  - The HTTP/2 driver's five are blocks of the task macros, which catch it and fail the task. So there only the
    connection ends. The HTTP/1.1 driver's handler, which gets the check, is one of these.
- **Why.** A timer needs no rule of its own then, and nothing is designed for what does not happen. That a process ends
  by such a value is nothing new in the library: the timer under all timer tasks does so since the first commit,
  although it has the task macros (`tasks/TaskBase.h:1851`). Should a later Asio have a third result, the tests which
  use timers would fail by it, and show it.
- **What was not taken.**
  - *Only the connection or the request ends, everywhere,* which Fable recommends: more code and tests in five more
    handlers, and in the timer under all timer tasks for one rule in the whole library.
  - *To ignore it,* as most of these handlers did before the branch: the time limit would be lost without a word, and
    the rules on errors forbid it.
  - *To take it for "the time is over":* the caller would be told of a timeout which there was not.
  - *`BL_RT_ASSERT` in place of the throw:* it would end the process in the two drivers' handlers as well, where only a
    connection ends.
- *Reverse:* the principle that the library never ends a process over a single connection, whatever is wrong.
- *Done 2027-01-01, CS-50.* The note of `isTimerExpired( )` in `tasks/TimerArming.h` names this decision, and each of
  the seven handlers which are `BL_NOEXCEPT` blocks points to it.

## 5. How this may fall into change-sets

*Written for the plan, which has decided it: its §3 and its Appendix A.* The client's side is points 2, 3, 4, 6, 9, 11,
14, 15, 21, 25 to 28, 31 and 41, with the timers of point 1 and the comments of D3. The server's side is points 5, 7,
10, 13, 16, 17, 32 and 36 to 38, with the three functions of `core/` (D2). Points 8 and 12, which are about tests, go
with either. Both sides change headers outside `http2/` and `httpclient/`, so each needs the gate of the whole library.
Of the points from 15 on only 26 and 32 are more than a few lines and a case.

## 6. What this round did not look at

- **The tests**, about 35,000 lines, were swept for certain patterns. Of their cases only a sample was read.
- **Fable built nothing and ran no test module.** The analysis ran one probe with six cases, on Linux.
- **The work orders** of the other change-sets were not held against the code: CS-23, CS-26 to CS-28, CS-30, CS-31 and
  CS-33 to CS-42.
- **Windows.** Nothing of the branch has run there.

Carbon read more of the tests, and built nothing either. It ran the checks of the test tree and the 73 unit tests of
the profiles, as Fable did. The analysis ran probes for five of its points, one of them with ThreadSanitizer.

Astra read more of the library than the other two, older code included, and built nothing either. The analysis ran
probes for 16 of its points, on Linux.

## 7. What became of Carbon's points

The numbers are Carbon's. *No effect* means that the code is as described, and nothing follows from it.

| Carbon | Its rating | What became of it |
|---|---|---|
| 2.1 The flag of a forced shutdown | High | Point 9. Low: both threads write the same value |
| 2.2 A cancel is lost between the stages of a task | Medium | No effect. The gateway's task is the one which can wait for long, and only a server which stops cancels it, which does so again every 50 ms. The broker's two go on to send one block, and end. `m_state` of the server's connection is used by one thread at a time. The 504 after a cancel is meant so, since a backend's time limit is a cancel. A cancelled conversation runs one turn more, and ends. Carbon suggests in its answer to hand the cancel to that turn as well (`messaging/asyncrpc/ConversationProcessingTask.h:136`), as the block transfer client does since the same change-set (`messaging/TcpBlockTransferClient.h:1556`). That moves three lines. Nothing goes wrong without it, so it is optional, and can go with point 13. *Corrected 2027-01-01:* for one of the broker's two it does have an effect. A cancel which comes while the message is read does not reach the check of its sender, and a broker which stops waits for that, as long as the request may take. It is rare, and CS-54a of the plan has mended it (2027-01-02). *Done 2027-01-01, CS-51,* for the conversation |
| 2.3 `accept-encoding` in a `headerMap` | Medium | Point 11. Low: only a profile made in code can do it |
| 2.4 The fidelity report on `content-length` | Low | Point 14, in part |
| 2.5 An overflow in `fitsBlock( )` | Low | Cannot happen: the sizes are those of a block and a string in memory, and together they would have to pass 4 GB in a 32-bit process |
| 2.6 The server's text deeper in a chain | Low | Cannot happen today: the exception with that text is always the first cause |
| 2.7 A server on a cancelled token | Low | Point 10 |
| 3.1 The end of a TLS shutdown | Medium | Does not hold. `net::isOrderlyPeerCloseErrorCode( )`, which it asks for, is the same comparison with `eof`. Over TLS Asio gives a success when the other side has answered, and "stream truncated" when it has not, on every platform. A shutdown which takes too long is not reported as a success: the time limit cancels the task, which fails with that |
| 3.2 `net::Uri::tryParse( )` catches an exception | Medium | Does not hold. It is the `try…` function which the rules ask for, and it catches the one type which the parser throws for a bad text. A malformed `Host` costs 2 microseconds more by it. To write the parser anew for that is not worth it |
| 3.3 The cancel in the HTTP/1.1 driver | Low | Fable's point 3. Carbon takes the HTTP/2 driver for right, where the exception is swallowed |
| 3.4 `throw;` outside a handler | Low | Point 13 |
| 3.5 `eof` in `isExpectedSocketException( )` | Low | No effect, as it says itself |
| 4.1 `verifyCertificate( )` | High | No defect. `allowUntrustedCertificates( )` accepts every certificate which could not be verified, and a check which failed is one of these. Nothing there throws what is no `std::exception`. That the exception keeps only `e.what( )` is known in ISSUE-3 |
| 4.1 `javaCallback( )` | High | Known in ISSUE-3, with one detail more (§3) |
| 4.1 `copyForTarget( )` | Medium | Known in ISSUE-3. It does not hold that no `SystemException` can be copied: those of `BL_THROW_EC`, `BL_CHK_EC` and the file functions are (*confirmed*). Only the one of a cancelled TCP task is not |
| 4.1 The other five | Low | Known in ISSUE-3 |
| 4.2.1 `eof` in the block server | High | No effect. The predicate is the same comparison again. And a connection which ends with a reset fails on every platform, which nobody sees: the task is dropped, and such a code is not even logged |
| 4.2.2 A bad JSON text in the log | Medium | §3 |
| 4.2.3, 4.2.4 Causes which are cut off | Medium, Low | §3 |
| 5.1 Tests which poll | Medium | Point 12 |
| 5.2 `isTimeoutException( )` and its like | Low | Known in ISSUE-3 |
| 5.3 Nits | Nit | The earlier record can name CS-44's commit now, `c809f23`. *Done 2027-01-02, CS-57.* That it does not name CS-45 is right, since that closed none of its items |

**What its references are worth.** Three of the rules which it quotes do not stand in `AGENTS.md` or
`src/utests/AGENTS.md` in these words. On `try…` functions the file says that they are the way to ask. It names the
wrong change-set for four changes, and four of the seven items which it confirms as done are not in ISSUE-3. So each of
its points has to be read at the source before it is taken in.

**Carbon's answer to revision 2,** of the same day. It agrees with all of it, also with what is said of its references.
Three details come from it: the `PUT` in point 14, the optional change in row 2.2, and the second half of what §3 says
of `javaCallback( )`.

## 8. What became of Astra's points

The numbers are Astra's. It goes on from this record's 14. *No memory* means that it takes a lack of memory, and
nothing else can bring it about. Such cases were left out by M10 of the record of 2026-12-27. *No effect* is as in §7.

| Astra | Its rating | What became of it |
|---|---|---|
| 15 An upload's source which throws behind the connection's failure | High | Point 15. Low: a line in the log is missing. That the request may be sent again is decided |
| 16 The REST server's answer to a failure fails too | High | Point 16. Nit: it takes a block of less than about 1 KB |
| 17 The echo example's token | High | Point 17. Medium: it is an example, but in the ordinary set-up it has a token |
| 18 The HTTP/2 task ends while operations are open | High, exceptional | No memory: nothing else throws once the first operation has begun. The comment which it names describes this route |
| 19 Two threads change the numbers of the timers | High, exceptional | No memory: it takes a post to the strand which throws. Nothing waits for a timer then, so the numbers decide nothing. Astra still counts it as Low, since a race is undefined behaviour whatever comes of it. That is so, and M10 left such cases out all the same: they are real, and not planned. The comment at that place (`http2/Http2ConnectionTask.h:874`) names what the two threads share, and can name these two numbers too. *It does since 2027-01-01, CS-51* |
| 20 The gateway's sweep loses the callbacks | Medium-High | No memory |
| 21 A timeout of less than a millisecond | Medium | Point 21. Low: it takes a rest which happens to be that short, and a server which does not answer |
| 22 The pool calls the factory's accessor under its lock | Medium | No effect. The session's accessor only returns a member of the connection's task, and outside the tests there is no other factory. A sentence at `ConnectionAttempt::driver` (`httpclient/ConnectionPool.h:417`) can say that it must neither throw nor call the pool. *It does since 2027-01-01, CS-46* |
| 23 The HTTP/1.1 driver copies the request ahead of its `try` | Medium | No memory |
| 24 A late expiry of the idle time | Low-Medium | No effect, and CS-27 left it out for that reason. It takes a request which comes and is cancelled while the expiry stands in the queue. The connection then closes as it was about to, and the next request opens another |
| 25 A pool with a capacity of zero | Medium | Point 25 |
| 26 The cookies are read when the request is made | Medium | Point 26, rated as Astra does |
| 27 `TRACE` | Medium | Point 27 |
| 28 The engine's exception | Medium | Point 28 |
| 29 `OwnFailure` cannot copy everything | Medium | No effect. Every failure by which a connection of the library ends can be copied. Another one goes on as a text which has all of it. No chain is 32 links long or runs in a circle |
| 30 The text of a GOAWAY under `bl-tool --debug` | Medium | Meant so: whoever asks for `--debug` wants to see the whole failure. CS-33 keeps that text out of the library's own log lines, and in secure mode out of the exception |
| 31 The refused host | Medium | Point 31 |
| 32 Credentials in logs | Medium | Point 32, for the gateway. The rest stays. What the HTTP server logs is its own answer, which has no cookie in it unless a program formats its errors by itself. The echo example keeps the credentials which it knows of out of its log, and shows the rest of a request because it is there to show it. What the exception of a request has in it is what secure mode is for |
| 33 OpenSSL's answers -1 and -2 | Medium | No effect, which Astra still sees otherwise. With what the library passes, OpenSSL never answers -1. It does so only for the name of the subject, which is switched off, and when it cannot copy the name which matched, for which nobody asks (`do_check_string( )` in its `v3_utl.c`, read in 3.5.4 and 1.1.1w). A certificate whose names cannot be read, for a lack of memory too, gives a plain 0, so nothing could be told apart. And -2 is the answer to a text which is no address, such as `fe80::1%eth0` (*confirmed*). No certificate can have that, so "does not match" is right. A sentence at the two comparisons (`crypto/TlsPeerVerification.h:134`, `:162`) says so, because the question has come up twice |
| 34 `isPemCertificate( )` | Low-Medium | No memory |
| 35 A receive which fails is answered with a 400 | Medium | No effect (*confirmed*). When the time is over or the server stops, the socket is shut down first, and the client gets nothing. When the client stops sending in the middle of a request, a 400 is right (RFC 9112 8) |
| 36 A time limit and a cancel are both a 504 | Medium | Point 36, in part |
| 37 The formatter changes the status | Medium | Point 37 |
| 38 A 205 with content | Medium | Point 38 |
| 39 A backend which returns no task | Low-Medium | No effect: each backend of the library returns one for what the gateway asks of it, or throws |
| 40 A cancel between the stages of a task | Medium | Carbon's 2.2. One more send may start, as it says. Only a server which stops cancels here, and then nobody waits for the answer |
| 41 Half a pair of places for `content-length` | Medium | Point 41 |
| 42 A pseudo header which is none | Low | No effect: it takes a program which casts a number to the type |
| 43 More than 2,730 settings in a profile | Medium | Decided in CS-34: how many there are is checked for profiles which are loaded, and left to whoever makes one in code (`http2/Session.h:662`) |
| 44 A name with a zero octet in a `headerMap` | Low | Goes with point 11, in the same function |
| 45, 46, 47, 49, 50, 52, 53 Older code | Medium-High to Low | §3 |
| 48 The chunk storage tries again after every `system_error` | Medium | Meant so, as its comment says. The number of tries is limited, and the failure is chained at the end |
| 51 The pinger's loop over a broken stream | Medium | Does not hold: a read which fails throws there (`core/detail/OSImplUNIX.h:1368`) |
| 54 The older command of `bl-tool` | Medium | §3, in part |
| 55 The acceptor goes on after every failure | Low-Medium | Meant so: no failure to accept a connection may take the server down (`tasks/TcpBaseTasks.h:1021`) |

**On holding the merge.** Astra had recommended it until points 15 to 20 above all were settled, and has withdrawn
that. Of these, 18 to 20 need a lack of memory, 15 is a missing line in the log, and 16 and 17 are the same on
`lazari2`. Of the 14 points which hold, the branch brought in only 41, and made 21 worse. So a merge makes none of the
others worse, and waiting for them protects nobody.

**What its references are worth.** They are good: every place is there, and the code does what Astra says, but for 51
and one half of 54. What does not hold is mostly the weight. Often it does not say what has to happen for a case to
come about, and that is either a lack of memory or a program which nobody has written.

**Astra's answer to revision 3,** of the same day. Astra read the record and the results of the probes, and agrees with
most of it. Each of its objections was checked at the source again.
- *Taken over:* the ratings of 17, 27 and 31; what the branch changed in 21; in 26 that a request which is only made
  leaves the jar alone, and the third trap; in 27 the fields with credentials; and point 32.
- *Not taken over:* 19 and 33, for the reasons in the table, and the rest of 32. Astra rates 21 between Low and Medium.
- *Withdrawn by Astra:* the advice to hold the merge, the retry in 15, the wider reach of 16 and of 35, points 18, 20
  and 23 as reasons to wait, points 30 and 51, and one half of 54.
