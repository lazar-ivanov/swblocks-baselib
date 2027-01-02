# Full review of the HTTP design and implementation: record

**Date:** 2026-12-27, written up 2026-12-28. Revisions 2 to 4, all of 2026-12-28, take in Astra's review and Astra's two
replies to this record. Revision 5, of the same day, adds findings 43 and 44 and decision D. Revisions 6 to 8 take in
Carbon's review and Carbon's two replies. **Status:** RECORD of a read-only review of `3be8e36`, the tip of `lazari2`
and of `origin/lazari2`. The maintainer took all four of its decisions on 2026-12-28 (§6). **Closed 2026-12-31:** every
fix which it asks for was made by `../http2-full-review-implementation-plan.md`, CS-23 to CS-44. Each item has a dated
line of its own, which names the change-set, and §1 has the commits. Open are only the runs on Windows
(`windows-matrix-handoff.md`), and what waits for the first content decoder: M27, M28 and the second half of NEW-16
(`http-content-decoders-deferral.md`).

**What was asked.** One complete pass over the committed HTTP design and implementation which reports everything it
finds at once, so that later reviews find only residuals and regressions.

**A standing condition.** The maintainer, 2026-12-28: nothing may interfere with browser impersonation or lower its
fidelity. It holds for every fix in this record, and for every later update of it:
- For each fix, ask what a session with a browser profile would send differently: in the TLS hello, the frames, the
  fields, their order or their encoding.
- If the answer is not "nothing", it has to be what that browser itself sends, with a source: curl-impersonate's
  recordings, and where they have nothing, the browser's own source at the release which the profile names (decision D,
  §6). Where there is neither, sessions with that profile stay as they are, and the fix is only for sessions without a
  profile.
- Such a fix comes with a test which compares what each built-in profile sends before and after it.

§7 lists the fixes which this touches today.

**What it found.** Two High findings, both from Astra's review:
- a busy client can open more streams than the server allows, and a real server then closes the connection (21);
- a request which has timed out can still be sent whole (22).

There are also 13 Medium findings, 31 Low ones and 32 nits.

**Astra's review.** Astra reviewed the same commit independently. That review is kept unchanged in
`notes/plans/http2-full-review-by-astra-2026-12-28.md`, where links are relative to the repository root. This record is
the one list to work from, and §9 says what became of each of Astra's 82 items: 16 repeat what was here already, 52 are
added, 2 wait for the first content decoder, and for 12 no fix is planned. 38 of Astra's 75 findings were run, and all
of them behaved as Astra says.

**Carbon's review.** Carbon reviewed the same commit with revision 5 of this record at hand, and reported 18 items
beyond it. §10 says what became of each. Two are added as findings (45, 46) and seven as nits (N28 to N34), and two
extend 21 and N5. The other seven do not hold, or need no fix. None of the 18 stays High or Medium.

**What the earlier revisions had wrong.**
- Revision 1 said that there was no High finding, and that HPACK, flow control, cancellation and the pool had held up.
  Astra's review disproves both.
- Revision 2 said that the gateway leaves its client without an answer (37), that 38 affects nothing today, and that no
  `priority` field is ever sent (8). Its fixes for 22 and 29 would not have been enough. And it called 17 items
  declined, which reads as if they were not real.
- Revision 3 said that two lengths which disagree do the legacy client no harm (40), and that 26 always takes a server
  which breaks a rule.
- Revisions 2 to 5 blamed the design's text for the first point of N25. There it is the code which departs from the
  design.
- Revision 6 kept the fix of N28 to the certificate check, although other places read such an address in their own way
  too.
- Revisions 6 and 7 had the fix of 45 wrong. Both would have crashed on a cancel before the connection starts. And
  revision 6's would have let out, in some runs, a TLS `close_notify` which is not sent today.

Astra's review and two replies led to the first three corrections, and Carbon's review and two replies to the last
three. Each point was checked at the source before it was taken in.

**How to read it.**
- Findings 1 to 20 and nits N1 to N15 are revision 1's, with their numbers. The rest came later.
- *High*: ordinary use can lose requests, or send one its caller has given up on. *Medium*: ordinary use can meet a
  wrong result, a hang or a waste, or a security check has a hole. *Low*: it needs unusual settings or a misbehaving
  peer, or it costs little.
- Source paths are relative to `src/include/baselib/`, except those which begin with `src/` or `scripts/`. Lines are
  cited at `3be8e36`.
- *Confirmed* means that the real class or client was run and showed it. *Measured* means timed. *Read* means that it
  comes from the code alone.
- The evidence is under `http2-l0-state/logs/full-review-2026-12-27/`. Its `README.md` says which probe shows what. The
  probes for Astra's findings are in its `astra/` directory, and those for Carbon's in `carbon/`.

## 1. The findings at a glance

| # | Severity | Finding | Basis | Closed by |
|---|---|---|---|---|
| 21 | High | A busy client opens more streams than the server allows | Confirmed | CS-24 `a6b3f10`, CS-25 `1d58de4` |
| 22 | High | A request which has timed out is still sent, body and all | Confirmed | CS-24 `a6b3f10` |
| 1 | Medium | Idle connections hold the pool's total cap, and nothing closes one to make room | Confirmed | CS-25 `1d58de4`, CS-37 `0d779bb` |
| 2 | Medium | A silent HTTP/2 connection keeps being reused | Confirmed | CS-28 `ec0edac` |
| 3 | Medium | A large buffered upload over HTTP/2 costs quadratic time | Measured | CS-24 `a6b3f10` |
| 4 | Medium | A complete HTTP/2 response is lost when the connection ends during the upload | Confirmed | CS-24 `a6b3f10` |
| 5 | Medium | One waiting HTTP/1.1 request opens every connection its host may have | Confirmed | CS-25 `1d58de4` |
| 6 | Medium | The total timeout starts when the task is created, not when it runs | Confirmed | CS-31 `ffd0569` |
| 7 | Medium | `Content-Length` is written through the global C++ locale | Confirmed | CS-30 `81f9c04`, CS-37 `0d779bb`, CS-38 `9913c87`, CS-39 `264700e`, CS-41 `e0ed707`, CS-42a `eb1219e`, CS-44 |
| 23 | Medium | The HTTP server lets a backend's content type add headers | Confirmed | CS-39 `264700e`, CS-40 `43d16f2` |
| 24 | Medium | A caller's repeated header field is cut to its first value | Confirmed | CS-30 `81f9c04` |
| 31 | Medium | A profile built in code skips the checks the JSON loader makes | Confirmed (credentials), read (the rest) | CS-34 `96bad92` |
| 41 | Medium | In secure mode an exception still shows where a redirect goes | Confirmed | CS-33 `b389e34`, CS-37 `0d779bb`, CS-38 `9913c87` |
| 43 | Medium | Over HTTP/2 a browser profile sends `content-length` in the wrong place | Confirmed | CS-35 `33c123d` |
| 44 | Medium | Under a browser profile a fetch or an image has a page load's priority and field order | Confirmed | CS-35 `33c123d` |
| 8 | Low | Request priority never reaches the server | Confirmed | CS-31 `ffd0569`, CS-43 `864cc00` |
| 9 | Low | A failed request does not say why | Confirmed | CS-33 `b389e34` |
| 10 | Low | A bodiless `POST`, `PUT` or `PATCH` sends no `Content-Length` | Confirmed | CS-30 `81f9c04`, CS-35 `33c123d` |
| 11 | Low | A redirect which becomes a `GET` keeps the content fields | Confirmed | CS-30 `81f9c04` |
| 12 | Low | Some requests which were never written are not retried | Confirmed (one route), read (the other) | CS-24 `a6b3f10` |
| 13 | Low | `Authorization` and `Cookie` are stored in the HPACK tables | Confirmed | CS-26 `aaef4ac` |
| 14 | Low | The method `CONNECT` is accepted and sent as an ordinary request | Confirmed | CS-30 `81f9c04` |
| 15 | Low | Cookies have no size limit, and the `__Host-` and `__Secure-` rules are not enforced | Confirmed | CS-36 `76f932e` |
| 16 | Low | The client is stricter than curl and browsers in five places | Mixed, see §3 | CS-26 `aaef4ac`, CS-29 `e40554f`, CS-32 `c87189a`, CS-33 `b389e34`, CS-43 `864cc00` |
| 17 | Low | A hostile server can keep a CPU core busy with little traffic | Measured | CS-26 `aaef4ac` |
| 18 | Low | An explicit default port stays in `Host` and `:authority` | Confirmed | CS-30 `81f9c04` |
| 19 | Low | The legacy `SimpleHttpTask` does not check what it writes | Confirmed | CS-38 `9913c87` |
| 20 | Low | The HTTP server parses header names and lengths through the global locale | Confirmed (lengths), read (names) | CS-39 `264700e` |
| 25 | Low | Requests behind a failing command are never answered | Confirmed | CS-24 `a6b3f10` |
| 26 | Low | A download can stall when the receive window is small | Confirmed | CS-26 `aaef4ac` |
| 27 | Low | A small HPACK table is not announced, and the server closes the connection | Confirmed | CS-26 `aaef4ac` |
| 28 | Low | Running a finished request task again never ends | Confirmed | CS-31 `ffd0569` |
| 29 | Low | A timer can fail a request whose answer has just arrived | Read | CS-27 `e963af2`, CS-28 `ec0edac`, CS-31 `ffd0569` |
| 30 | Low | A waiting request stays in the pool past its deadline | Confirmed | CS-25 `1d58de4` |
| 32 | Low | Two kinds of host are taken for one | Confirmed | CS-31 `ffd0569` |
| 33 | Low | Four small defects in the cookie jar | Confirmed (three), read (one) | CS-36 `76f932e` |
| 34 | Low | `bl-tool` puts its own headers over the caller's | Confirmed | CS-37 `0d779bb` |
| 35 | Low | The HTTP server sends a body where HTTP allows none | Confirmed | CS-39 `264700e` |
| 36 | Low | A bad reply from a backend closes the connection without an answer | Confirmed | CS-39 `264700e` |
| 37 | Low | The gateway accepts bodies it cannot forward | Read (the gateway), confirmed (the answer) | CS-40 `43d16f2` |
| 38 | Low | The REST backend ignores which content type it is told to require | Read | CS-40 `43d16f2` |
| 39 | Low | The HTTP server accepts HTTP/1.1 without `Host` | Confirmed | CS-39 `264700e` |
| 40 | Low | The legacy client judges some responses wrongly | Confirmed | CS-38 `9913c87` |
| 42 | Low | The pool calls an application's method under its own lock | Read | CS-25 `1d58de4` |
| 45 | Low | Cancelling on the HTTP/1.1 driver alone leaves the connection open | Confirmed | CS-32 `c87189a` |
| 46 | Low | The HTTP server refuses any header field which is sent twice | Confirmed | CS-39 `264700e` |

The commits are those of the branch `http2`. CS-44 has none here, since its own commit writes this. The nits in §3 name
their change-sets as well, and two of these closed nits alone: CS-23 `361f709`, and CS-42b and c `e6a0d8e`.

## 2. High and Medium

### 21. A busy client opens more streams than the server allows (High, Astra's H01)

The pool works out the server's stream limit by adding two numbers: the free streams which the driver reports, and the
requests it has handed out itself (`learnPeerLimit( )`, `httpclient/ConnectionPool.h:1225`). The driver counts a request
only once its `submit( )` has reached the strand, so one which is still on its way is counted twice. The pool then puts
one request too many on the connection. Nothing after it checks: neither `canOpenStream( )`
(`http2/Http2ConnectionTask.h:720`) nor `submitRequest( )` (`http2/Session.h:1002`) looks at the server's limit.

A request is on its way for as long as the general thread pool takes to run it, so a busy application meets this, and an
idle one hardly ever. *Confirmed* (`burst`) against a real nghttp2 server with a limit of 100, in 20 rounds of 150
requests:

| General thread pool | Rounds in which the server closed the connection | Requests which failed |
|---|---|---|
| Idle | 0 | 0 of 3,000 |
| Busy with the application's own work | 20 | 2,000 of 3,000 |

RFC 9113 lets a server refuse only the extra stream (§5.1.2) or close the connection (§5.4.1). nghttp2 does the second,
with `GOAWAY( PROTOCOL_ERROR )`, and every request on the connection fails.

The learned limit also moves only down while requests are running. After a server raised it from 3 to 100, the pool went
on sending 3 at a time (M08, *confirmed*, `pool`). And a server which allows two streams gets one until the first
request has finished, a cost which `http2-peer-limit-sentinel-record.md` accepts.

**Fix.** Let the driver publish the server's limit itself, through a small optional interface which the pool finds with
`om::tryQI`, as the request task finds `ConnectionOpeningSource`, and let the pool dispatch by that limit. This covers
all three cases.

A limit of 0 is then a limit like any other. Today the pool stores 0 for "not known yet" as well
(`httpclient/ConnectionPool.h:1156`), and the fix must not mix the two. A request to such a server waits until the
server raises the limit or its own timeout ends it. That is what RFC 9113 §6.5.2 asks for and what the client does today
(*confirmed*, `c_client`).

Check the limit on the strand as well, for a server which lowers it while requests are on their way: one stream too many
goes back as retryable, as it already does while the connection drains (`http2/Http2ConnectionTask.h:732`). That check
is only a safety net. A request which goes back is not sent again when retries are set to zero or used up, or when its
body cannot be read again (`chkRequestMayBeReplayed( )`, `httpclient/ConnectionPool.h:504`).

*The strand's half is fixed: 2026-12-29, CS-24.* The driver opens no stream over the limit. A request which finds the limit
reached waits in the driver instead of going back (P1 of the plan). *The pool's half: 2026-12-29, CS-25.* The driver
states the server's limit, and the pool holds its own count against it. A raised limit counts at once, a server which
allows two gets two, and 0 is a limit like any other. Design §5.4 says so now, and no longer that the pool never
over-dispatches.

**Tests today.** `H2Pool_PeerLimitIsTakenFreshOnceItIsKnownTests` expects a capacity of 251 when the driver reports 250
free streams with one request out. That is right only if the request already has its stream.

**Tests to add.** Hold back the first request's submit, then cover limits of 0, 1, 2 and 100, raised and lowered, with
retries set to zero, and with a body which cannot be read again.

### 22. A request which has timed out is still sent, body and all (High, Astra's H03)

A cancel which reaches the driver before the request's headers are written is held back, so that the reset cannot get
ahead of them (`applyCancel( )`, `http2/Http2ConnectionTask.h:823`). The next write takes everything the engine has for
the stream (`pumpWrites( )`, `:1933`): its headers, and a small body with its `END_STREAM`. The reset goes out in the
write after that, when the server already has the whole request.

*Confirmed* (`h03`): a `POST` with a 300 ms timeout waited for a connection which took a second to set up. The caller
was told of the timeout after 305 ms. The server then received the headers, the whole body and the reset. A caller who
sends the request again has it carried out twice.

A request which waits behind a stalled write is sent in the same way once that write ends, and it keeps its place in the
pool until then.

**Fix.** Encode a request's headers only when the next write is about to take them, and keep the request waiting in the
driver until then. A cancel then finds it in one of two places:
- Still waiting. It is removed, nothing is sent, and its place in the pool comes back at once.
- In a write already. Its stream is reset, as today.

Dropping only the body, as revision 2 proposed, is not enough. The headers of a request without a body carry
`END_STREAM` themselves (`http2/Session.h:1050`), so a bodiless `POST` or `DELETE` would still be carried out.

Four things go with it:
- The first request's headers still have to leave in the opening write, as a browser's do (design §5.1).
- A waiting request has to count as a stream in use when the driver reports its free ones
  (`http2/Http2ConnectionTask.h:2947`).
- The held-back cancel goes away, and the comment at `http2/Http2ConnectionTask.h:1615`, which relies on it, has to
  follow.
- The comment on the engine's own `resetStream( )` (`http2/Session.h:1218`) should say that the order of a reset and its
  headers is its caller's business (M20).

*Fixed 2026-12-29, CS-24,* with all four.

**Tests today.** `H2Driver_CancelResetsOneStreamOnlyTests` cancels a `GET` and checks that the connection survives, not
what the server received.

**Tests to add.** Cancel a `POST` with a body and one without, each while the connection is being set up and while an
earlier write is stalled. The server must receive neither, and the request's place in the pool must come back before the
stalled write ends.

### 1. Idle connections hold the pool's total cap, and nothing closes one to make room

The pool allows 64 connections in total (`httpclient/ConnectionPool.h:74`), and an idle one lives for 5 minutes
(`:175`). `canStartConnection( )` (`:1769`) counts idle connections like busy ones, and nothing closes an idle one for
a request which is waiting. So a request to a 65th origin waits until some connection's idle time ends or its own
deadline passes. A client which visits many hosts is held to about 64 new hosts in 5 minutes. If the idle time is
switched off, nothing frees a place until a server closes one.

*Confirmed* (`pool_probe`): with 64 idle connections, a request with a 5-second deadline opened nothing and ended in a
`TimeoutException`.

The compatibility facade makes the limit process-wide. Its default sessions (`httpclient/SimpleHttp2Task.h:133`) use
the default policy, so callers who had no connection limit now share 64 connections for each transport, and 6 for each
HTTP/1.1 host. The list of what a caller sees change, §3.6 of `l8-s8-1-compatibility-facade-design.md`, does not say
so.

**Fix.** When the total cap blocks a waiter, retire the least recently used connection which holds no request, then
start the new one. curl and Go's `net/http` do the same. Add the two limits to the facade's §3.6.

*Fixed 2026-12-29, CS-25,* and the facade's §3.6 has the limits since 2026-12-30, CS-37. A connection whose own key
has waiters is not given up, and neither is an HTTP/1.1 driver which an ALPN fallback has just built, while the request
it was built for is on its way back.

**Tests today.** The cases which read `maxTotalConnections`, in
`src/utests/utf_baselib_h2client4/TestConnectionPoolRetiredEntry.h`, are about retired entries, not idle ones.

### 2. A silent HTTP/2 connection keeps being reused

The path to a server can die without a close: a NAT entry expires, a VPN drops, a server hangs. A request on that
connection then ends by its own timeout, which resets the stream and leaves the outcome at `Failed`
(`httpclient/HttpClientRequestTask.h:1812`). That tells the pool that the connection itself is sound, so the next
request to the host goes to the same connection. It goes on until the operating system gives up on the socket, by
default about 15 minutes on Linux.

*Confirmed* (`session_probe`): the peer went silent after its first answer. The next four requests each timed out, and
the peer saw one connection in all.

The PING which would notice it is off by default (`http2/Http2ConnectionTask.h:187`), and only two cases of
`utf_baselib_h2client2` turn it on. Design §5.4 lists the keepalive `PING` interval among the pool's policy knobs, but
`ConnectionPoolPolicy` has no such member. It is reachable only through `ClientSessionConfig::http2Config`. HTTP/1.1 is
not affected, because a cancelled request ends its connection.

**Fix.** After a request times out, send the PING the driver already has, with its reply deadline, and dispatch nothing
more to that connection until the answer comes. An unanswered PING already fails the connection. Send none if data has
arrived on the connection since the request was sent. This sends nothing on a healthy connection. A keepalive which is
on by default would also do it, at the price of regular traffic. Either way, add the knob §5.4 names, or correct §5.4.

Four details:
- Under a browser profile the PING has to be that browser's (§7).
- The driver has to learn that the request timed out. The request task gives a timeout and a caller's cancel the same
  code, `operation_aborted` (`httpclient/HttpClientRequestTask.h:2169`).
- The keepalive and this check share one PING. A second timeout does not push its deadline back, and an answer counts
  only while one is out, because the engine reports every PING which is marked as an answer (`http2/Session.h:2583`).
- A deadline which fires late must not close a connection which has just answered. The keepalive has this gap today
  (29).

*Fixed 2026-12-30, CS-28,* along these lines. Design §5.4 says since CS-25 that the interval is the driver's.

### 3. A large buffered upload over HTTP/2 costs quadratic time

`applySubmit( )` copies the whole body into a string (`http2/Http2ConnectionTask.h:790`), and `pumpBody( )` erases the
front of that string for each piece it gives the engine (`:1018`). A piece is at most the peer's largest frame, 16 KB
by default, so each one shifts all the rest of the body.

*Measured* (`upload_probe`, the same two operations at `-O2`): 63 ms for 10 MB, 16 s for 100 MB and 66 s for 200 MB,
against under 5 ms with an offset. All of it runs on the connection's strand, so every other request on that connection
waits as well. HTTP/1.1 writes the caller's block directly (`httpclient/Http1ConnectionTask.h:736`).

**Fix.** Keep the caller's block and an offset. The engine's own buffer has the same erase (`http2/Session.h:4197`), but
it holds one frame at most, so it matters only with a peer which allows very large frames.

*Fixed 2026-12-29, CS-24.* An upload of 100 MB over loopback takes 0.3 s in place of 13 s at gcc release, and 0.8 s in
place of 13 s at clang debug (`http2-l0-state/logs/cs24/upload-100mb-after.txt`).

### 4. A complete HTTP/2 response is lost when the connection ends during the upload

A server may answer before it has read the whole request, with a 401 or a 413 for example, and then close. If the close
arrives while the upload is open, the driver closes every live stream with an error and does not ask whether its
response was complete. That is `closeAllStreamsUnwrittenRetryable( )` (`http2/Http2ConnectionTask.h:1324`), reached from
`onPeerClosed( )` (`:1773`), from the drain deadline (`:2709`) and from `onTaskStoppedNothrow( )` (`:3215`). The request
task then fails on any error code (`httpclient/HttpClientRequestTask.h:1720`).

*Confirmed* (`session_probe`): a full 200 followed by an orderly close reached the caller as "Software caused
connection abort". In the same situation the HTTP/1.1 driver returns the response (`record_probe`).

**Fix.** Close a stream whose response is complete as a success on these routes. The engine knows it
(`messageComplete`, `http2/Session.h:3548`) but reports it only on its own stream-closed event, so the driver needs a
way to ask. Design §4.5's "Early responses" covers `RST_STREAM( NO_ERROR )` alone, and should gain the close.

**Tests today.** `Session_EarlyResponseTests` covers the `RST_STREAM( NO_ERROR )` form, in the engine.

*Fixed 2026-12-29, CS-24.* The driver remembers what it has delivered instead of asking the engine, whose answer is ahead
of the request's when an exception cuts the delivery short.

*Found by the review of CS-24, older than it, and fixed with it, 2026-12-29:*
- A cancel of the connection's own task could get lost. When a read had completed and its handler was still queued, the
  cancel found no read to end, and the handler armed the next one. Against a server which keeps sending, 10 of 300
  cancels did not end the task within a second (`http2-l0-state/logs/cs24/review1-evidence/a-lost-cancel.txt`). The pool
  cancels its connections this way, and its `dispose( )` waits for them. The read handler checks for a cancel now, as
  the write handler and the HTTP/1.1 driver do.
- On a connection error the open requests were answered while the connection still read `Ready`. The request task tells a
  lost connection from a failed request by that state, so `retryIdempotentOnConnectionLoss` depended on a race there. The
  state is published first now, as on every other ending.

### 5. One waiting HTTP/1.1 request opens every connection its host may have

Once an HTTP/1.1 connection to a host is ready, that host's limit is 6. When a second request finds the connection
busy, `examineKey( )` inserts a placeholder for a new one (`httpclient/ConnectionPool.h:1974`), and `startConnection( )`
examines the key again as soon as it has filled the placeholder (`:2210`). The request still cannot be served, because a
connection which is being set up takes no request here (`:1761`). So another placeholder goes in, up to the limit.

*Confirmed* (`pool_probe`): one running request and one waiting request opened 5 new connections, against 1 in the
control.

It needs one of two conditions:
- HTTP/1.1 is known beforehand, over cleartext or with no `h2` offered, because `ridePreface` is then off.
- The waiting request's body cannot be replayed.

**Fix.** Start a connection only while fewer are being set up for the key than requests are waiting.

*Fixed 2026-12-29, CS-25.* A connection which a request rides already does not count as one which is being set up, or
several requests at once would open theirs partly one after another.

### 6. The total timeout starts when the task is created, not when it runs

`SessionRequestTaskT` computes the chain's deadline in its constructor (`httpclient/ClientSession.h:1412`), which is to
say inside `createRequestTask( )`. The first hop gets the whole budget whenever it runs. Every later one, whether a
redirect, a retry or the fallback to HTTP/1.1, gets what is left since the creation (`:1491`). A task which waits in its
caller's queue for longer than its timeout therefore fails at its second hop, with a message which blames the hops and
attempts before it.

*Confirmed* (`session_probe`): with a 1-second budget, a task run 1.2 seconds after it was created completed its first
hop and failed at once on the redirect. Run immediately, the same request succeeded.

Finding 3 of `http2-l6-review-record.md` asked for the deadline to be computed once in the constructor, so this refines
that decision rather than contradicting its purpose. The facade is not affected: it creates its session task when it is
scheduled.

**Fix.** Compute the deadline once, when the task is first scheduled. *Fixed 2026-12-30, CS-31.* Every hop gets that
deadline itself, and not what is left of it, so the time which a hop waits before it runs counts as well.

### 7. `Content-Length` is written through the global C++ locale

Both drivers render the length with `utils::lexical_cast` (`httpclient/Http1ConnectionTask.h:603`,
`http2/Http2ConnectionTask.h:3561`), which applies the digit grouping of the global locale. An application which calls
`std::locale::global( std::locale( "" ) )` on an en_US system sends `Content-Length: 12,345`, which is not a valid
length. Bodies under 1,000 bytes work, so the failure looks random.

*Confirmed* on the wire, through the real client and on both protocols (`record_probe`).

The client's own rule is that the global locale reaches nothing it sends or accepts (`httpclient/Http1Codec.h:87`,
`simplehttptask-locale-dependent-framing-record.md`), and nearly all of it already uses `std::to_string`. The same
pattern is left in these places (`stream_probe` shows the first and the fourth):
- the tunnel's `CONNECT` line and `Host`, for ports from 1000 up (`tasks/TcpTunnelStage.h:649`);
- the facade's URL, for the same ports (`httpclient/SimpleHttp2Task.h:542`);
- the port given to the resolver, so that under such a locale no connection to those ports works at all
  (`tasks/TcpBaseTasks.h:764`);
- the server's own `Content-Length` (`httpserver/Response.h:72`);
- the legacy client's `Content-Length` (`http/SimpleHttpTask.h:674`).

**Fix.** Render them with `std::to_string`. The last three are shared core code, see §7.

*The port given to the resolver is fixed: 2026-12-29, CS-42a, both drivers' lengths: 2026-12-30, CS-30,
the URL of the facade and of `bl-tool`: 2026-12-30, CS-37, the legacy client's length: 2026-12-30, CS-38, the server's
length: 2026-12-30, CS-39, and the tunnel's port: 2026-12-31, CS-41.* *CS-38 found two which are not on the list, and
fixed them.* The legacy client read the status code through the locale: where digits are grouped by a space, as in a
French one, it refused every response with a reason phrase. And `net::formatEndpointId( )` (`core/NetUtils.h`) wrote a
port through it, for the log and for the client's `getRemoteEndpointId( )`. *CS-41 found one more, and fixed it:* the
identity of a proxy (`tasks::ProxyConfig::proxyId( )`), by which the pool tells connections apart. *And CS-44 two
more:* the server's status line where the status has no phrase of its own (`http/Globals.h`), and the status in the body
of its stock responses (`httpserver/Response.h`).

### 23. The HTTP server lets a backend's content type add headers (Medium, Astra's H07)

`httpserver::Response` checks every custom header, because they "may come from a remote backend" and a line break in one
would split the response (`httpserver/Response.h:180`). The content type comes from the same place and is not checked
(`:57`). The messaging gateway takes it from the backend's metadata
(`rest/HttpServerBackendMessagingBridge.h:1058`).

*Confirmed* (`server`): a line break in the content type put `X-Injected: 1` into the response.

**Fix.** Check it as the others are checked. The gateway should answer a bad one with a 502, as it does for a bad status
code (`rest/HttpServerBackendMessagingBridge.h:1041`).

*Fixed 2026-12-30, CS-39:* the response refuses it, and the client gets a 500. *And CS-40, the same
day:* the gateway answers it with a 502.

### 24. A caller's repeated header field is cut to its first value (Medium, Astra's M22)

`buildRequestHeaders( )` reads a field the caller gave with `tryGet( )`, which returns the first of that name, and skips
the others:
- `Cookie` loses them always, with a header profile or without one (`httpclient/ClientSession.h:857`, `:1159`).
- Any other field loses them when the session's header profile names it (`:910`, `:966`). For `Host` this also hides a
  second one from the drivers, which would refuse the request.

*Confirmed* (`misc`): of `Cookie: a=1` and `Cookie: b=2` the server saw only the first, and nothing told the caller.

**Fix.** Join the caller's cookies with `; `, keep every value of the other fields at the profile's place, and refuse a
second `Host`. *Fixed 2026-12-30, CS-30.*

### 31. A profile built in code skips the checks the JSON loader makes (Medium, Astra's H05, M18 and L06)

A session takes a header profile as it is (`httpclient/ClientSession.h:99`, `:3189`), and an HTTP/2 profile gets only
three checks (`http2/Session.h:626`). So a program can install what the loader refuses:
- An `Authorization` default, which then goes to every origin, the target of a cross-origin redirect included. The
  server chooses that target, and design §5.6 promises that such a redirect drops the field.
- A case map which turns one field into another (`httpclient/Http1Codec.h:1359`), or a pseudo-header order which leaves
  one out or repeats one (`http2/Session.h:3864`).

*Confirmed* for the credential (`h03`), *read* for the rest. No built-in profile does any of this.

**Fix.** One validator, called by the loader and wherever a session takes a profile.

*Fixed 2026-12-30, CS-34:* `HeaderProfileRules` for the header layer, and `http2::Session::chkClientProfile( )` for
the HTTP/2 one. A session asks both, with its configuration and later.

### 41. In secure mode an exception still shows where a redirect goes (Medium, Astra's M31)

Secure mode replaces the request's path, its details and the response's headers by `[REDACTED]`. The target of a
redirect is attached in full, query included, by the legacy task (`http/SimpleHttpTask.h:950`) and by the facade
(`httpclient/SimpleHttp2Task.h:706`). The authorization service runs in this mode so that its exceptions carry nothing
sensitive (`security/AuthorizationServiceRest.h:570`).

*Confirmed* for both (`secure`).

**Fix.** Redact it as the request's own URL is redacted. A caller who needs the target can read `Location` from the
task.

*Fixed 2026-12-30: for the facade in CS-37, for the legacy task in CS-38.* A failure of the facade's also says, since
CS-33, what the server gave as the reason in a `GOAWAY`, and in secure mode it does not.

### 43. Over HTTP/2 a browser profile sends `content-length` in the wrong place (Medium)

A profile may not name `content-length` (`httpclient/impersonation/BrowserProfiles.h:1281`), so the driver adds it to a
request with a body, behind all the other fields (`http2/Http2ConnectionTask.h:3559`). *Confirmed* under the Chrome and
the Firefox profile (`bodyorder`).

The browsers put it elsewhere. Chrome 150 sends it before all other fields. Firefox 144 sends it after the page's own
fields and ahead of `sec-fetch-dest`. This was *read* in their own source at the releases which the profiles name
(`browser_behaviour`), and then seen in real browsers (`browsers_seen`; decision D, §6).

Over HTTP/1.1 the same gap is known. The maintainer accepted it on 2026-12-22 (Q8 of `l7-f-wiring-design.md`), and the
fidelity report lists it. For HTTP/2 neither says anything (`httpclient/impersonation/FidelityReport.h:1536`).

**Fix.** Let a profile's list of fields mark the place, as P-5 of that note describes, and let both drivers fill it in.
Alone this does not make a request look right, so it goes with 44 (decided: D, §6). Until then the report should list
the gap for HTTP/2 too.

*Fixed 2026-12-30, CS-35,* for Chrome, Edge and Firefox over both protocols, the zero of a request without a body
included. Safari's place is not known, so its profile has none, and the report says so over both.

### 44. Under a browser profile a fetch or an image has a page load's priority and field order (Medium)

The recordings which our profiles come from hold only page loads. So each profile makes its other two kinds of request,
a fetch and an image, out of the page load's fields (`scripts/impersonation/builtin_profiles.py:260`), and the engine
puts the same weight in every `HEADERS` frame (`http2/Session.h:1051`). A request is a fetch unless its caller says
otherwise (`httpclient/ClientTypes.h:399`), so most requests look like this.

What we send is *confirmed* (`fetchshape`), and the maintainer's fingerprint run shows the same for a fetch on a real
connection. What the browsers send was *read* in their own source at the releases which the profiles name
(`browser_behaviour`), and then seen in real browsers (`browsers_seen`; decision D, §6):

| | We send | Chrome 150 | Firefox 144 |
|---|---|---|---|
| `priority` of a fetch | `u=0, i` | `u=1, i` | `u=4` |
| `priority` of an image | `u=0, i` | `i`, or another by its place on the page | `u=5, i`, or another likewise |
| Weight of a fetch | 256 as Chrome, 42 as Firefox | 220 | 22 |
| Weight of an image | the same | 147, or another likewise | 12, or another likewise |
| The first fields | in a page load's order | in another order | in a page load's order |
| The caller's own fields | last | among those first fields | after `referer` |
| `origin`, which a caller sets | last | after `accept` | after `content-length` |
| `referer`, which a caller sets | last | after `sec-fetch-dest` | after `accept-encoding` |
| The cookie, in a page load too | last | just before `priority` | ahead of `sec-fetch-dest` |
| An image's `accept` | the Fetch standard's | Chrome's own | Firefox's own |

Chrome keeps the fields of a fetch in a hash map and sends them in the map's order, which its source fixes:
`sec-ch-ua-platform`, `user-agent`, `sec-ch-ua`, `content-type`, `sec-ch-ua-mobile`. `chrome_fetch_order` works that
order out from the source, and what the browser sent is the same, a caller's own fields included. Our Chrome and Edge
profiles send `sec-ch-ua`, `sec-ch-ua-mobile`, `sec-ch-ua-platform`, `user-agent`. JA4H, a common fingerprint, hashes
the names in the order they arrive, so it tells every fetch of these two profiles from the browser's.

Every profile lists these gaps, except for the weight. On 2026-12-23 the maintainer chose to keep the page load's
`priority`, rather than add the browsers' own source to curl-impersonate's data (Q3 of
`l7-e-builtin-profiles-design.md`).

**Fix.** Give the Chrome, Edge and Firefox profiles these values and places for each kind. The weight has to change
together with `priority`: they say the same thing twice, and neither browser makes a request in which they disagree. For
an image take the first value in the table. Safari stays as it is, because its network code is not public. Decided: D,
§6.

*Fixed 2026-12-30, CS-35,* for Chrome, Edge and Firefox: every row of the table, and Firefox's empty `DATA` frame. What
is left is among each profile's deviations.

## 3. Low

### Protocol behaviour

**8. Request priority never reaches the server.** `ClientRequest::priority( )` only orders this client's own uploads
(`http2/Http2ConnectionTask.h:3621`). The type's comment says that HTTP/2 sends it in a `PRIORITY_UPDATE` frame
(`httpclient/ClientTypes.h:215`), and design §12 answers "yes; RFC 9218" for per-request priority. The client sends
neither that frame nor a field made from the request's priority. *Confirmed* (`session_probe2`). A browser profile does
send a `priority` field, but it is always the profile's own `u=0, i`, whatever the request says
(`httpclient/impersonation/BuiltinProfileDocuments.h:186`). The Priority row of `l8-s8-3-traceability-record.md` rests
on the upload scheduling. Decided: nothing is sent, and the texts are corrected (A, §6). *The type's comment is
corrected: 2026-12-30, CS-31, and the two documents: 2026-12-31, CS-43.*

**9. A failed request does not say why.** *Confirmed* (`session_probe2`): a GOAWAY which said
`too_many_requests_from_your_address` reached the caller as "Software caused connection abort".
- `errorCodeOf( )` turns every reset code but `NO_ERROR`, `CANCEL` and `REFUSED_STREAM` into "Protocol error"
  (`http2/Http2ConnectionTask.h:1205`). The L4 review noted it (its §7(i)) and left it to S5.1, which did not take it up.
- `onGoAwayReceived( )` is not given the GOAWAY's code or its debug text (`:1542`).
- The engine's own reason for refusing a response is neither logged nor attached when the stream closes (`:1518`),
  although the comment on `rejectStream( )` says that it gives the caller the diagnosis (`http2/Session.h:3564`).
- Over HTTP/1.1, nothing reads the codec's own error (`httpclient/Http1Codec.h:779`), and a server which hangs up
  without answering reads as "Protocol error" (`h1_matrix`).

*Fix:* attach the wire's code and the reason to the exception.
*Fixed 2026-12-30, CS-33.* The code which the request ends with stays as it is, and what explains it is chained to its
exception. The GOAWAY's text is an error info of its own, which the client itself never logs.

*Found by the review of CS-33, and fixed with it:* requests which failed with the same connection, or had waited for it
in the pool, shared one exception. The facade writes into it, and printing it writes too, so each of them could name
another one's URL, and two of them on two threads corrupted the heap. *Confirmed*
(`http2-l0-state/logs/cs33/review1/stress-own-runs.txt`): at `c87189a` nine of nine runs with up to 200 rounds against
a port on which nobody listens crashed or hung. Each request gets an exception of its own now
(`core/OwnFailure.h` by now).

*Found by the gate of CS-36, and fixed with it, 2026-12-30:* the connection's own task lost the error when the server
closed before our GOAWAY was out, and ended as one which was done. It lost it as well when the GOAWAY could not go out
at all, and ended as one which was cancelled.

**10. A bodiless `POST`, `PUT` or `PATCH` sends no `Content-Length`,** and a caller's explicit `Content-Length: 0` is
removed (`httpclient/Http1ConnectionTask.h:608`, `http2/Http2ConnectionTask.h:3553`). RFC 9110 §8.6 asks for the field
where the method gives a body a meaning, and some servers answer 411 without it. *Confirmed* on both protocols
(`wire_h1`, `record_probe`). The facade is the same, since it passes an empty content on as no body. An empty block
which is not null does send the zero. *Fix:* send it, but under a browser profile only where that browser does: for
`POST` and `PUT`, not for `PATCH`, and in that browser's place among the fields (§7). *Fixed for a session without a
profile: 2026-12-30, CS-30, and as each browser does it: 2026-12-30, CS-35.*

**11. A redirect which becomes a `GET` keeps the content fields.** After a 303, or a 301 or 302 to a `POST`, the body is
dropped (`httpclient/ClientSession.h:2050`) but `Content-Type`, `Content-Language` and the other content fields stay.
*Confirmed* (`session_probe`). RFC 9110 §15.4 says to remove them. `Expect: 100-continue` stays as well, which §10.1.1
forbids on a request without a body. *Fixed 2026-12-30, CS-30.*

**12. Some requests which were never written are not retried.** Design §5.4 calls a request retryable when nothing of it
was written. Finding 4 of the L4 review fixed that for a peer's close and for a stopped task. Two routes were left:
- A connection error the engine raises: the engine's `isRetryable( )` does not know what was written
  (`http2/Session.h:3661`), and the driver passes its answer on (`http2/Http2ConnectionTask.h:1527`). *Confirmed* in the
  engine (`engine_probe`).
- An unanswered keepalive PING, which closes every stream as not retryable (`:2396`). *Read.*

*Fix:* use the driver's `isHeadersProduced` on both, as the other routes do. Once 22 is fixed, an unwritten request is
one which still waits in the driver, and it goes back as retryable. *Fixed 2026-12-29, CS-24.*

**13. `Authorization` and `Cookie` are stored in the HPACK tables.** Both go out with incremental indexing, so their
values are kept in the tables at both ends. *Confirmed* (`session_probe2`, `record_probe`). nghttp2 and Firefox never index
`Authorization`, nor a cookie under 20 octets. A comment calls this the encoder's business (`http2/Http2Profile.h:101`),
but nothing marks a request's fields never-indexed (`http2/HpackDynamicTable.h:195`). *Fix:* never index them in
sessions without a profile. Under a browser profile do what that browser does: Chrome and Edge do index them (§7).
*Fixed 2026-12-30, CS-26,* as `Http2Profile::hpackSensitiveFields`.

**14. The method `CONNECT` is accepted** and sent as an ordinary request: `CONNECT / HTTP/1.1` over HTTP/1.1, and with
`:scheme` and `:path` over HTTP/2, which RFC 9113 §8.5 forbids. *Confirmed* on both (`wire_h1`, `record_probe`). It
should be refused, as the tunnel is what speaks `CONNECT` here. *Fixed 2026-12-30, CS-30.*

**15. Cookies have no size limit, and the name prefixes are not enforced.** The jar counts cookies
(`httpclient/CookieJar.h:201`) but not their octets. *Confirmed* (`cookie_probe`):
- 50 cookies of 60 KB set by one host for its parent domain were all stored. The next request to a sibling host would
  have carried a 3 MB `Cookie` field, which servers refuse. RFC 6265bis allows 4096 octets for a name and value.
- `__Host-` and `__Secure-` cookies set over `http://` with a `Domain` were stored and sent.

*Fixed 2026-12-30, CS-36.*

### Interoperability and robustness

**16. The client is stricter than curl and browsers in five places.**
- *A space at either end of an HTTP/2 field value* fails the request (`http2/Session.h:3135`). RFC 9113 §8.2.1 requires
  it, but curl turns the check off. *Confirmed* (`curl_tolerance`). Decided: it stays so (C, §6), and since
  CS-33 (2026-12-30) the failure says that it is the space.
- *`HTTP/1.1 200` with no space after the code* is refused by the parser. *Confirmed* (`h1_matrix`). Decided: accept it
  (B, §6). *Accepted since 2026-12-30, CS-32.*
- *A host with a trailing dot,* `https://example.com./`, can never pass the certificate check
  (`crypto/TlsPeerVerification.h:141`), because OpenSSL compares the dot. *Confirmed.* The server name also goes out with
  the dot (`tasks/TcpSslBaseTasks.h:251`), which RFC 6066 §3 forbids. *Read.* Strip the dot for both, but leave the
  server name as it is under a browser profile (§7). *Fixed 2026-12-30, CS-29.*
- *A plain `http://` URL through an HTTP proxy* always uses `CONNECT` (`tasks/TcpTunnelStage.h:669`). Squid's default
  configuration refuses `CONNECT` to any port but 443. *Read;* the design does not mention the case. State the limit in
  design §12 until someone needs the absolute form. *Stated there: 2026-12-31, CS-43.*
- *More than 100 PING and SETTINGS frames in a second* is a connection error (`http2/Session.h:2695`), acknowledgements
  included. *Confirmed* (`engine_probe`). A gRPC server which measures bandwidth on a fast local network can pass that
  during an upload. Once 17 makes SETTINGS cheap, give PING a higher limit of its own. *Fixed 2026-12-30, CS-26:*
  10,000 PINGs a second, and 100 SETTINGS as before.

**17. A hostile server can keep a CPU core busy with little traffic.** A `SETTINGS_INITIAL_WINDOW_SIZE` entry is applied
to every open stream, and each application builds the text of an error which has not happened
(`http2/FlowControlWindow.h:390`). *Measured* (`settings_probe`): 16 to 19 ms for a 16 KB frame with 100 streams open. At
the 100 frames a second the client accepts, that is more than 1.6 s of CPU a second for 1.6 MB/s of traffic.
`WINDOW_UPDATE` has the same shape (`:317`). *Fix:* build the text only once the check has failed. *Fixed 2026-12-30,
CS-26.*

**18. An explicit default port stays in `Host` and `:authority`,** as in `https://example.com:443/`. The comment on
`hostHeaderValue( )` says that the default port is omitted (`httpclient/Http1Codec.h:1236`), and browsers omit it.
*Confirmed* (`engine_probe`). The L2 review left it to S7 as a fidelity detail (its §5), and S7 did not take it up.
*Fixed 2026-12-30, CS-30.*

### Older code

**19. The legacy `SimpleHttpTask` does not check what it writes.** The method, the path and the headers go into the
request as they are (`http/SimpleHttpTask.h:638`), so a line break in one of them adds a header or a second request line.
*Confirmed* through `bl-tool http request` (`wire_h10`). It also leaves a port which is not the default out of `Host`,
and writes an IPv6 address there without brackets. The new client refuses or corrects all of it. S-2 of `notes/reviews/major/update_2026/whole-library-cxx-review-fable51-decisions.md`
fixed one caller, the authorization service, and not the task.
*Fixed 2026-12-30, CS-38.* A space in a path goes out as it is, which the task's class note says.

**20. The HTTP server parses header names and lengths through the global locale** (`httpserver/Parser.h:201`, `:232`,
`httpserver/detail/ParserHelpers.h:354`). Under a digit-grouping locale it accepts `Content-Length: 1,000`, and under any
it accepts `+5`. *Confirmed* (`cookie_probe`). It is harmless today, because the server takes one request for each
connection and refuses anything after it. CS-18 fixed the same defect in the legacy client.
*Fixed 2026-12-30, CS-39.*

### The HTTP/2 driver and engine, from Astra's review

**25. Requests behind a failing command are never answered** (H02). The driver takes the whole mailbox into a local
queue (`http2/Http2ConnectionTask.h:667`). If one command throws, those behind it are lost with that queue, because
`closeSubmissions( )` (`:2814`) answers only what is still in the mailbox. *Confirmed* on the real driver (`driver`),
with a command which the probe made fail by acknowledging data that never came: neither of two requests behind it was
told that the connection had ended. Such a request ends by its own timeout, and never if it has none. Its place in the
pool never comes back, so the dead connection goes on counting towards the pool's total. In real use it takes a server
which stops reading until 64 KB of control frames wait for it (`http2/Session.h:1800`), or an allocation failure; this
part is *read*. *Fix:* put the commands which were not applied back before the exception leaves, but not the one which
failed, since its request may have its stream already. Every request the driver accepted has to be answered exactly
once, that one included. *Fixed 2026-12-29, CS-24:* they are answered on the spot as retryable, and nothing goes back into
the mailbox.

**26. A download can stall when the receive window is small** (H08). When the server acknowledges our SETTINGS, every
open stream's window moves to the size we asked for (`http2/Session.h:2938`). Credit the caller gave back before that is
not looked at again. If the window is then empty, the server may send nothing more, and nothing here tells it to go on.
*Confirmed* (`engine`). The driver sends SETTINGS only when a connection starts, so through it this takes two things.
One is a profile built by the caller with a window below 65,535 octets: the default and the built-in ones have 128 KB or
more. The other is a server which sends data before it acknowledges our SETTINGS, which RFC 9113 §6.5.3 rules out. A
program which uses the engine itself meets it with a server which keeps every rule, if it lowers the window on a running
connection (`applyLocalSettings( )`, `http2/Session.h:1287`). *Confirmed* (`engine26`). Only tests do that today. *Fix:*
check for a due `WINDOW_UPDATE` after the change. *Fixed 2026-12-30, CS-26.*

**27. A small HPACK table is not announced** (M12). A profile may give our encoder a table of fewer than 4,096 octets.
The encoder starts at that size without telling the server, and a comment says that this is safe
(`http2/Session.h:566`). It is not safe once the server lowers its own table to a size between the two: RFC 9113 §4.3.1
then requires a size update in the next block, and none is sent, because our size has not changed
(`http2/HpackEncoder.h:148`). *Confirmed* (`engine`, `nghttp2_probe`): nghttp2 closes the connection with
`COMPRESSION_ERROR`. It takes a profile built by the caller. *Fix:* remember the size which the server takes our table
to have, 4,096 octets until we announce another, and send the update when the server lowers its own table below that.
The built-in profiles use the default size, so they send nothing new. *Fixed 2026-12-30, CS-26.*

### The client, from Astra's review

**28. Running a finished request task again never ends** (L17). The task keeps the first run's result and drops every
event of the second one, its own timeout included (`httpclient/HttpClientRequestTask.h:1817`, `:2308`). *Confirmed*
(`misc`): with a 1-second timeout it had not ended after 3 seconds. The legacy task refuses a second run
(`tasks/TcpBaseTasks.h:855`). *Fix:* refuse it here too. *Fixed 2026-12-30, CS-31,* for a session's task and the
facade's as well, also when the first run was cancelled before it began. There the facade's second run had succeeded
without a request (found by the review of CS-31).

**29. A timer can fail a request whose answer has just arrived** (H04). Cancelling a timer does not recall a handler
which is already queued, and the request task applies an expiry without asking whether it still matters
(`httpclient/HttpClientRequestTask.h:1812`, `:2286`). Four other timers have the same gap: the connect timer
(`httpclient/ClientConnectionTaskBase.h:595`), the TLS timer (`tasks/TcpSslBaseTasks.h:151`), the server's receive timer
(`httpserver/HttpServer.h:119`) and the deadline for the answer to a PING (`http2/Http2ConnectionTask.h:2396`). *Read.*
It takes an answer which arrives before its deadline by no more than the thread pool is behind. That is normally
milliseconds, but a busy pool can be far behind (21). The connect, TLS and server timers are on by default, at 60
seconds. The PING is off, and so are the two timeouts of the request task which this concerns
(`httpclient/HttpClientRequestTask.h:122`). *Fix:* check that the deadline still applies at the point where the expiry
is applied, which in the request task is `applyStopped( )`. Its timer handler is too early for the check, because it
only queues the expiry behind other events. *The connect, TLS and server timers are fixed: 2026-12-30, CS-27.* So is the
server's send timer, a fifth one, which over TLS could end the shutdown behind a response that the client has. The PING's
deadline, and the keepalive's own timer: 2026-12-30, CS-28. The three timers of the request task: 2026-12-30, CS-31.

**30. A waiting request stays in the pool past its deadline** (M02). The pool checks the deadline of the first waiter
only (`httpclient/ConnectionPool.h:1915`). A request behind it which has timed out stays, with its body, until its turn
comes. *Confirmed* (`pool`). Its caller is told in time, by the request task. *Fix:* check every waiter's deadline on
each pass. A request which is cancelled still waits for its deadline after that, 30 minutes by default. To let it leave
at once, a pool request has to become one which can be taken back (§6). *Both are fixed: 2026-12-29, CS-25.* A request
gives the pool a token, and one which is cancelled leaves the queue on the pool's next pass.

**32. Two kinds of host are taken for one** (H06). `https://[v1.example]/` and `https://v1.example/` are different
authorities, and `net::Uri` tells them apart (`core/Uri.h:642`). The connection key
(`httpclient/ClientConnection.h:674`) and the cookie jar (`httpclient/CookieJar.h:739`, `:914`) look at the bare name,
so the two share connections and cookies. *Confirmed* (`engine`). The form in brackets, RFC 3986's IPvFuture, is not in
use anywhere. *Fix:* refuse it where a session takes a request, since nothing here can connect to it. *Fixed
2026-12-30, CS-31,* and a redirect to one is not followed.

**33. Four small defects in the cookie jar** (M24, M25, M26).
- The limits are read and written without the lock, although the class is described as thread safe, and a lower limit
  removes nothing until the next cookie is added (`httpclient/CookieJar.h:666`). *Read.*
- A number with too many digits in a date is cut, not refused (`:287`), so `2026 Dec 27 10:00:00 GMT` is read as
  20 December 2027. *Confirmed* (`engine`).
- A `Max-Age` which does not fit in 64 bits is taken without a look at what follows it (`:1343`). So
  `99999999999999999999junk` keeps the cookie for good, while `60junk` is ignored, as it should be. *Confirmed*
  (`maxage`).
- An expired cookie still counts while its replacement is stored (`:838`), so an expired `HttpOnly` one can keep a new
  one out. *Confirmed* (`engine`).

*All four fixed 2026-12-30, CS-36.*

**34. `bl-tool` puts its own headers over the caller's** (M34). `--in body.json --headers Content-Type=application/json`
sends `text/plain; charset=UTF-8`, and `--headers user-agent=a --agent b` sends both fields
(`src/local/apps/bl-tool/commands/HttpClient.h:718`). *Confirmed* (`legacy`). The old command is written the same way
(`src/local/apps/bl-tool/commands/HttpRequest.h:124`). *Fix:* look names up without regard to case, and set the content
type only when the caller gave none.
*Fixed 2026-12-30, CS-37,* for both commands.

**42. The pool calls an application's method under its own lock** (M07, revision 2's N17). To decide whether a request
may use a connection which is still being set up, the pool calls `BodySource::canRewind( )` while it holds its lock
(`httpclient/ConnectionPool.h:1761`). Its own rule is that nothing which can call back is called there (`:542`), and the
method's contract gives no warning (`httpclient/ClientTypes.h:294`). *Read.* It deadlocks if `canRewind( )` comes back
into the pool, or waits for a lock which the application holds while it disposes of the session. An ordinary one returns
a constant. *Fix:* read it once in `acquire( )`, before the lock. *Fixed 2026-12-29, CS-25.* The pool no longer keeps
the request either, so a caller's body source cannot end under its lock.

### The HTTP server, the gateway and the legacy client, from Astra's review

**35. The server sends a body where HTTP allows none** (M42): in answer to `HEAD`, and with a 204 or a 304
(`httpserver/Response.h:57`, `:206`). *Confirmed* (`server`). The harm is small, because the server closes the
connection after each response. *Fix:* leave the body out there, and with a 204 `Content-Length` too.
*Fixed 2026-12-30, CS-39.*

**36. A bad reply from a backend closes the connection without an answer** (M43). A processing task which fails becomes
an error response, but an exception from `getProcessingTask( )` or `getResponse( )` does not
(`httpserver/HttpServer.h:648`, `:661`). *Confirmed* (`server`): after an invalid custom header the client received
nothing. *Fix:* answer with an error there too, which needs the reply built before the stream is handed on.
*Fixed 2026-12-30, CS-39,* with two more: what the continuation of the backend's task throws, and a backend which
returns nothing, which ended the process.

**37. The gateway accepts bodies it cannot forward** (M44). The server takes a body of up to 1 MiB
(`httpserver/Parser.h:297`). The gateway writes it into a block of 1 MiB, and then the request's metadata behind it
(`rest/HttpServerBackendMessagingBridge.h:789`, `:906`). A body close to the limit leaves no room for that. *Read.* The
client gets a 500, because the block is written inside the processing task (`:936`), whose failure the server turns into
an answer (`httpserver/HttpServer.h:625`). *Confirmed* for a task which overfills its block (`server37`). The REST
backend's reply has the same limit (`rest/BaseRestServerProcessingContext.h:386`). *Fix:* answer 413 when the two do not
fit.
*Fixed 2026-12-30, CS-40.* A backend's reply which does not fit becomes a 500 which says so, and so does one which
cannot be sent for another reason. Nothing was sent before. Both sides leave 1 KB of the block to the broker, which adds
to a message as well.

**38. The REST backend ignores which content type it is told to require** (M48). It checks that one is configured, and
then asks for JSON (`rest/BaseRestServerProcessingContext.h:249`, `:273`). *Read.* It does not check for JSON well
either: it compares by prefix and with regard to case, so it refuses `Application/JSON` and accepts
`application/json-patch+json`. In this repository only tests configure a type, and theirs is JSON. *Fix:* compare the
media type with the configured one, without its parameters and without regard to case (RFC 9110 §8.3.1).
*Fixed 2026-12-30, CS-40.*

**39. The server accepts HTTP/1.1 without `Host`** (M39), and a tab in the request target
(`httpserver/detail/ParserHelpers.h:264`, `:274`). *Confirmed* (`server`). RFC 9112 §3.2 requires a 400 for the first.
The parser checks the version and does not keep it, so nothing later can apply the rule. *Fix:* keep it, and check both.
*Fixed 2026-12-30, CS-39.* The value of a `Host` is judged as well.

**40. The legacy client judges some responses wrongly** (M35, and M36 and M37 in part). The new client judges all of
these rightly.
- It fails one which has no header fields. After the status line the task waits for an empty line together with the line
  break before it, and that line break has been read already (`http/SimpleHttpTask.h:736`). *Confirmed* (`legacy`).
- It fails an answer to `HEAD`, or a 304, whose `Content-Length` is not zero. No body follows it, and the task reports a
  truncated response (`http/SimpleHttpTask.h:862`). So `HEAD` fails wherever the server states a length, and a caller
  who waits for a 304 gets the wrong exception. *Confirmed* (`legacy304`).
- It accepts one with two `Content-Length` fields which disagree, if the first one fits the body, because it keeps the
  first and drops the other (`http/SimpleHttpResponseRules.h:173`). With a body of 5 octets, 5 and then 2 is accepted,
  and 2 and then 5 fails. RFC 9112 §6.3 wants both refused. *Confirmed* (`m36_order`).

*Fix:* accept the empty line on its own, do not compare the length where no body can follow, and refuse lengths which
disagree. Astra's review also suggested moving the task to the new client's parser. The design rules out changing this
client's behaviour, and that parser builds only on devenv7.

*Fixed 2026-12-30, CS-38,* in this way.

### From Carbon's review

**45. Cancelling on the HTTP/1.1 driver alone leaves the connection open** (NEW-01). HTTP/1.1 cannot cancel one request,
so `cancel( )` promises to end the connection (`httpclient/Http1ConnectionTask.h:2549`). It hands the work on without
counting it as an operation of the task (`:2572`). But the close which it asks for is carried out only when a counted
operation ends (`tasks/MultiOperationTask.h:352`), so with a server which says nothing the connection stays open.
*Confirmed* (`c_client`): the task was still running 4 seconds after the cancel. Our client does not meet this, because
the pool then cancels the whole connection (`httpclient/ConnectionPool.h:1357`). There the server saw it end at once. It
takes a program which uses the driver without the pool, and in this repository only tests do.

*Fix:* once the driver has started, count the work, as `deferStreamEnd( )` does
(`httpclient/Http1ConnectionTask.h:1873`), and shut the socket down at once, as the pool's cancel does. Decide which of
the two cases it is in the handler (`:2670`), since that runs on the strand, as the start does. Each part is needed:
- Without the count the connection stays open.
- Without the shutdown the driver's own close races the pool's cancel. Over TLS the server then gets a `close_notify` in
  some runs, 2 of 8, which it never gets today (`c_tls_runs`). §7 says why that matters. *2026-12-29, CS-23:* it does get
  one today, more rarely: in 8 of 400 cancels, when the cancel came before the driver had learned that its write was
  complete, and in none of 400 when the cancel came 50 ms later (`http2-l0-state/logs/cs23/h1-cancel-ending-probe.txt`).
  The fix above ends that too, since it shuts the socket down before the task's own close can begin.
- Without the condition a cancel before the start crashes, because it ends a task which was never scheduled (`fix45`).

This was tried in a copy of the header (`fix45`, with the change in `fix45-final.diff`). The hang was gone, the server
got no `close_notify` in 8 runs, and 33 existing cases of the driver passed.

*Fixed 2026-12-30, CS-32,* in this way. With the shutdown there the close is carried out without the count as well, on
Linux: the read which waits for the server ends. The count stays, so that the close does not depend on that. And what
the server had sent by then does not make a failure of the close any more (found by the review of CS-32).

**Tests today.** `Http1Driver_CancelBeforeStartEndsTheConnectionTests`, in
`src/utests/utf_baselib_httpclient11/TestHttp1DriverStartup.h:116`, and its TLS twin, in
`src/utests/utf_baselib_httpclient12/TestHttp1DriverStartupTls.h:116`, cancel before the start. They require a clean
end, and over TLS our `close_notify`. That behaviour stays.

**46. The HTTP server refuses any header field which is sent twice** (NEW-14). Two `Accept`, two `X-Forwarded-For` or
two `Cookie` fields get a 400, because the parser keeps each name once (`httpserver/detail/ParserHelpers.h:374`).
*Confirmed* (`c_server`). RFC 9110 §5.3 lets a sender repeat a field whose value is a list, and proxies do. A value with
an octet above 127 is refused too (`:190`), and §5.5 of that RFC asks a recipient to take such an octet as it is. *Fix:*
join repeated list fields with a comma, and `Cookie` with a semicolon. Go on refusing the rest, `Host` and
`Content-Length` above all. Accept such octets.
*Fixed 2026-12-30, CS-39.* The gateway refuses a value which is not UTF-8, since it hands the fields on as JSON.

### Nits

- **N1.** Over HTTP/1.1 `Host` goes after the caller's fields. RFC 9110 §7.2 asks for it first. *Fixed 2026-12-30,
  CS-30.*
- **N2.** Two comments say that a root registered later is visible to a profile's context (`crypto/CryptoBase.h:664`,
  `src/utests/utf_baselib_h2profiles/TestTlsClientContext.h:527`). `CryptoUtils_TrustedRootRegistrationOrdering`, in
  `utf_baselib_security2`, pins the opposite. *Fixed 2026-12-31, CS-42c.*
- **N3.** A buffered response body is copied into its block while the string it came from is kept, so it is held twice
  (`httpclient/HttpClientRequestTask.h:1954`). *Fixed 2026-12-30, CS-31.*
- **N4.** Now finding 24. Revision 1 saw only the part which needs a header profile.
- **N5.** A request the engine refuses as malformed is marked retryable, so it is tried again for nothing
  (`http2/Http2ConnectionTask.h:768`). The HTTP/1.1 driver marks one which it cannot write out the same way
  (`httpclient/Http1ConnectionTask.h:760`; NEW-15). Nothing is known to get that far: a bad method is refused earlier
  (`c_more`). *Fixed: its HTTP/2 half on 2026-12-29, CS-24, the other one on 2026-12-30, CS-32.*
- **N6.** A cancel which lands just before the start leaves the total timer armed on a finished task, 30 minutes by
  default, because `applyStart( )` lacks the check its siblings have (`httpclient/HttpClientRequestTask.h:826`). *Fixed
  2026-12-30, CS-31.*
- **N7.** `responseHeadersTimeout` is armed when the request is submitted, so it counts the upload as well. Its comment
  does not say so. *Corrected 2026-12-30, CS-31.*
- **N8.** Both protocols take a status below 100 or above 599 for a final response (`http2/Session.h:3249`,
  `httpclient/Http1Codec.h:1025`). *Confirmed.* *Fixed 2026-12-30: its HTTP/2 half in CS-26, the
  other one in CS-32.* One below 100 is malformed, and one above 599 goes on reaching the caller.
- **N9.** A forbidden trailer field fails the response over HTTP/1.1 and passes over HTTP/2, `content-length` included.
  HTTP/2 also accepts `te: trailers` in a response, where only a request may carry it (`http2/Session.h:3145`).
  *Confirmed.* *Fixed 2026-12-30, CS-26:* a `content-length` makes the message malformed, and the other names are left
  out of the trailers.
- **N10.** The 30-second limit on remembered closed streams is applied only when the SETTINGS timer fires
  (`http2/Http2ConnectionTask.h:2261`), so in practice only the count of 1000 bounds them. *Fixed 2026-12-30, CS-26.*
- **N11.** After our own graceful GOAWAY, the code of a later connection error is never sent (`http2/Session.h:1779`).
  *Fixed 2026-12-30, CS-26.*
- **N12.** A proxy's refusal text goes into the exception unfiltered, control characters included
  (`tasks/TcpTunnelStage.h:851`). *Fixed 2026-12-31, CS-41.*
- **N13.** The URL a task reports after a redirect loses the original fragment, which RFC 9110 §10.2.2 keeps. *Fixed
  2026-12-30, CS-31.*
- **N14.** `Http1RequestSerializer::orderHeaders( )` is used only by its own tests (`httpclient/Http1Codec.h:1254`).
  *Gone since 2026-12-30, CS-32.*
- **N15.** `httpserver/Response.h` uses `utils::lexical_cast` and does not include `core/Utils.h`, so it compiles only
  after a header which does. *Fixed 2026-12-30, CS-39.*
- **N16.** Cleartext HTTP/2 through a `CONNECT` proxy fails when the origin's SETTINGS arrive together with the proxy's
  200. The tunnel refuses anything behind that reply, because "neither TLS nor HTTP/1.1 has the server speak first"
  (`tasks/TcpTunnelStage.h:757`), but HTTP/2 lets it. *Confirmed* (`tunnel`). Found while Astra's findings were run.
  Fix M33 with it, in the same reader: a 1xx which comes before the proxy's final answer fails the `CONNECT`
  (`tasks/TcpTunnelStage.h:580`). That was a deliberate choice, and a test holds it
  (`src/utests/utf_baselib_httpclient2/TestTcpTunnelStage.h:1015`), so that nobody has to guess where such an answer
  ends. But RFC 9110 §15.2 says where, at the end of its header section, and requires a client to read it.
  *Both fixed 2026-12-31, CS-41:* no read asks for an octet behind the head, and up to eight interim answers are read
  past.
- **N17.** Now finding 42.
- **N18.** A request which is told to have no timeout still gets the pool's 30 minutes while it waits for a connection
  (`httpclient/ConnectionPool.h:2581`; L13). *Fixed 2026-12-29, CS-25.*
- **N19.** `Http1ResponseLimits::maxHeadersSize` can be raised, but the read buffer stays at 64 KB, so a longer field
  line still fails (`httpclient/Http1ConnectionTask.h:332`; M30). *Fixed 2026-12-30, CS-32:* the buffer grows when a
  line needs it.
- **N20.** The facade and `bl-tool` build the URL by joining strings (`httpclient/SimpleHttp2Task.h:521`,
  `src/local/apps/bl-tool/commands/HttpClient.h:304`). A host with a `/` or an `@` in it is read as another host or
  path, and an IPv6 address which has its brackets already is refused (M32). *Fixed 2026-12-30, CS-37.*
- **N21.** Two threads which submit at once can get their handles in another order than the queue's, which a comment
  rules out (`http2/Http2ConnectionTask.h:3250`). Nothing depends on it (L16). *Fixed 2026-12-29, CS-24.*
- **N22.** The fidelity report does not say when a caller's own header replaced a profile's default
  (`httpclient/impersonation/FidelityReport.h:1444`), nor explain it when a streamed body's `h2` replaced an offer which
  did not list it (`:1056`; L07, L08, D07). *Fixed 2026-12-30, CS-34.*
- **N23.** The gateway's table of requests has three small gaps (`rest/HttpServerBackendMessagingBridge.h`):
  - its limit of 16,384 is not applied to the gateway's own requests (`:575`; M45);
  - a second reply replaces the first one until the request is closed (`:445`; M46);
  - a 1xx status is passed on as the final one (`:1041`; L14).

  *Fixed 2026-12-30, CS-40.* A place in the table is taken before the request is sent, and a message for any other id
  is dropped.
- **N24.** The echo example looks for `Content-Type` in that spelling, while the server has lower-cased the name, and it
  refuses a missing body only when it is not in quiet mode (`examples/echoserver/EchoServerProcessingContext.h:157`,
  `:165`; M49). *Fixed 2026-12-30, CS-40.*
- **N25.** `http2-design.md` and the code differ in five places. In the first the code should change, and in the others
  the text:
  - §4.2 and §4.6: the limit on a decoded header list is the larger of our own limit and the one we advertise. The
    class comment says so too (`http2/Session.h:79`). But once the server acknowledges our SETTINGS, the advertised one
    applies even when it is smaller (`:2883`; D03). *Confirmed* (`c_engine`): 65,536 before and 16,384 after. It takes a
    profile built by the caller. *Fix:* take the larger one there too. *Fixed 2026-12-30, CS-26.*
  - §4.7: `ORIGIN` frames "are parsed and recorded". Nothing handles them. A comment says the same
    (`httpclient/ConnectionPool.h:348`; D04). *Corrected 2026-12-29, CS-25.*
  - §5.3: a connection does not always hold less than its window, because a finished stream's credit goes back while its
    data may still wait in the request's queue (D02). *Corrected 2026-12-31, CS-43.*
  - §5.4: "never over-dispatch" (21, D01); a retry goes to "another connection", although a healthy one is used again
    (M29); and it counts three attempts where four are made (D05). *Corrected 2026-12-29, CS-25.*
  - §5.7: the pool's bound is said to cover the preface. It ends at `Ready`, which is published before the preface is
    written (M11). *Corrected 2026-12-31, CS-43.*
- **N26.** The pool trusts its connection factory in two places (`httpclient/ConnectionPool.h`). When a slow one
  returns, the pool does not check that the connection is still wanted, which costs one unused connection (`:2195`;
  M05). And one which throws costs every waiting request a retry, even when a working connection is left to serve them
  (`:2240`; M06). The session's own factory is not slow, and throws only when memory runs out. *Fixed 2026-12-29,
  CS-25.*
- **N27.** The server counts the blank line towards the 64 KB limit on a request's head until that line has arrived
  whole (`httpserver/Parser.h:132`). So a head within three bytes of the limit is accepted in one piece and refused in
  two (M41). *Confirmed* (`server`). *Fixed 2026-12-30, CS-39,* with the limit on the whole request, which forgot that
  line.
- **N28.** The resolver takes `127.1`, `0x7f000001` or `010.0.0.1` for an IPv4 address, and most of the client takes it
  for a name (NEW-02).
  - The client connects to 127.0.0.1 or 8.0.0.1, and sends the spelling as it is. It goes into `Host`, into the TLS
    server name (`tasks/TcpSslBaseTasks.h:274`), which RFC 6066 §3 keeps for names, and to a proxy, which may read it in
    another way. *Confirmed* (`c_tls`). A browser rewrites such a host to the plain address first (`browser_behaviour`).
  - The certificate check looks for a name in that spelling (`crypto/TlsPeerVerification.h:110`). OpenSSL 3.0 and older
    read `010.0.0.1` there as 10.0.0.1. *Confirmed* (`c_engine`, `c_openssl`).
  - That check also stops at a zero octet in the name. No URL can hold one, but a caller's own string can. *Confirmed*
    (`c_engine`).

  *Fix:* refuse such a URL where a session takes a request or follows a redirect, together with 32. Refuse only what the
  resolver would read as an address, so that a name like `node.1` goes on working. Refuse such an address and a zero
  octet in the certificate check as well, since the legacy client uses it too. *The check and the server name are fixed:
  2026-12-30, CS-29,* and with them two more ways in which OpenSSL reads a name: up to 1.1.1l it takes
  `10.0.0.1.example.com` for 10.0.0.1, and it takes `.com` for a pattern. *Such a URL is refused: 2026-12-30, CS-31.*
- **N29.** When the system's clock is set back, the one-second count of PING and SETTINGS frames runs on until the clock
  has caught up (`http2/Session.h:2697`), and a healthy connection is closed for sending too many (NEW-05). *Confirmed*
  (`c_engine`), with 10 PINGs a second for 10 seconds. *Fix:* start a new count when the time is before the old one's
  start. *Fixed 2026-12-30, CS-26.*
- **N30.** A URI which has no host, and a path which begins with two slashes, is written out so that it reads back with
  a host: `http:/.//a.example/p` becomes `http://a.example/p` (`core/Uri.h:1328`; NEW-07). *Confirmed* (`c_engine`). The
  client refuses such a redirect (`c_more`). *Fix:* write `/.` before such a path, as the URL standard does. *Fixed
  2026-12-31, CS-42b.*
- **N31.** `setTimeout( )` with zero means "at once" in the legacy task and "never" in the facade
  (`httpclient/SimpleHttp2Task.h:588`, `httpclient/HttpClientRequestTask.h:138`; NEW-08). *Confirmed* (`c_client`).
  *Fix:* let the facade do what the old task does. *Fixed 2026-12-30, CS-37.*
- **N32.** An application can store a cookie with a line break or a zero octet in it (`httpclient/CookieJar.h:724`), and
  every later request to that host then fails (NEW-10). *Confirmed* (`c_engine`). A server cannot do it, since both
  protocols refuse such a header. *Fix:* refuse control characters there, except for a tab, which a server can send. The
  draft of RFC 6265bis makes the same exception (§5.6), and so does Firefox. Chromium refuses a tab too
  (`browser_behaviour`). *Fixed 2026-12-30, CS-36.*
- **N33.** Disposing of the pool can take as long as an idle connection lives, 5 minutes by default, when another
  thread hands it a new connection at that moment. The pool cancels every task it started, but not a driver which took
  over from one (`httpclient/ConnectionPool.h:2446`). A comment there says so and how to shorten the wait (`:2539`), and
  nothing has taken it up (NEW-11). *Read.* *Fix:* cancel such a driver as well. *Fixed 2026-12-29, CS-25.*
- **N34.** The refresh of the browser profiles asks for gcc release, and gives the rules of `AGENTS.md` as the reason
  (`scripts/impersonation/refreshing-the-builtin-profiles.md:263`). Those rules name clang release and gcc debug
  (NEW-18). *Fixed 2026-12-29, CS-23.* The step also said that only the profile modules compile the generated header;
  `bl-tool`, `utf_baselib_apps3` and `utf_baselib_apps4` do as well, and are in its gate now.

## 4. What held up

**Run against the real client.**
- 33 awkward HTTP/1.1 responses and 30 awkward HTTP/2 ones (`h1_matrix`, `h2_matrix`). Each malformed response among
  them was refused; N8 and N9 are cases which the set left out. Bytes after a complete one cost only the connection. A
  stream error kept its connection, a connection error replaced it, and no spoiled connection was used again.
- What a caller tries to put on the wire over HTTP/1.1 (`wire_h1b`): a transfer coding, a wrong `Content-Length`, a
  `Host` naming another origin, and line breaks in a header, a path or a method. Each was refused or corrected.
- The three built test modules nearest to the findings pass: `utf_baselib_h2client4`, `utf_baselib_httpclient` and
  `utf_baselib_httpclient4`, clang debug.
- The impersonation tools' 224 tests pass, and the committed profile header is what its generator writes.
- The HPACK Huffman table matches the canonical code (`huff_check`).

**By reading alone, which has proved weak evidence here.** Revision 1 listed 23 areas. Astra's review found something in
13 of them, so they are off the list: HPACK, flow control, the settings, the timers, the operation accounting, the
pool's locking, its adoption of drivers, the request task's mailbox, cancellation, redirect credentials, cookies, the
decoder caps and `bl-tool`. In the other ten neither review found more than what is named:
- the frame codec, and the stream states (N10);
- the strands, and the request task's caps;
- the HTTP/1.1 framing defences (N8, N9) and the reuse verdict;
- the tunnels (their part of 7, N12, N16);
- certificate checks and the TLS floor (the trailing dot in 16, and Carbon's N28);
- the JSON profile loader.

Astra also checked 14 corrections made after earlier reviews, and would leave them closed (its §10.1).

**Measured and dismissed:** resolving a 64 KB `Location` of one-letter segments takes 19 ms (`uri_probe`).

## 5. What was read, and what was not

**Read whole:** `http2-design.md`; `core/Uri.h`; everything under `http/`, `http2/` and `httpclient/`, but for the
generated `BuiltinProfileDocuments.h`; the tunnel, the stranded stream policies, the TLS wrapper, `TcpSslBaseTasks.h`
and `MultiOperationTask.h`; `crypto/CryptoBase.h`, `TlsPeerVerification.h` and `TrustedRoots.h`; `core/NetUtils.h`;
`data/DataBlock.h`; the HTTP server; and the `bl-tool` HTTP commands.

**Read in part:** `TcpBaseTasks.h` (not the acceptor nor the server base), `TaskBase.h`, and the HTTP side of
`rest/HttpServerBackendMessagingBridge.h`. The implementation plan and the records were read by search.

**Seen and left out of revision 1:** 27, because a comment says that the code is safe and the comment was believed, and
35 and 39.

**Not covered.** If a later review finds something old, these are the likeliest places:
- the order of events between layers. 21, 22, 25, 26 and 29 are all of that kind, and neither review went through the
  possible orders one by one;
- Windows, OpenSSL 1.1.1 and any Boost before 1.90;
- TLS in the live runs, which were all cleartext;
- ThreadSanitizer, load and real networks;
- `capture.py` and `builtin_profiles.py` beyond their tests;
- the messaging bridge beyond its HTTP side.

## 6. Decisions

The maintainer took all four on 2026-12-28: B and C as this record and Astra recommended, D as this record recommended,
and A under the standing condition at the top. No fix waits for any of them.

### A. Request priority: send it, or withdraw the promise (finding 8) - decided, correct the texts

- **What it is.** A caller can give a request a priority. The client uses it only to order its own uploads and never
  tells the server. A browser profile sends its own fixed `priority` field, whatever the request says.
- **If it is not done.** A priority which a caller sets does not reach the server, while a comment, design §12 and the
  traceability record say that it does.
- **Risk, complexity and blast radius.** Correcting the three texts touches no code. Sending a field adds code to the
  path which also builds a browser profile's headers, and it could do so only in sessions without a profile. A request
  would first have to tell a priority which was set from the default, which it cannot do today
  (`httpclient/ClientTypes.h:482`).
- **What had to be decided.** Whether to correct the comment and the two documents, or to send the field in sessions
  without any profile.
- **Decision.** Correct the texts, and send nothing. This cannot touch impersonation, and little is lost: a caller can
  already write a `priority` field by hand, and it goes out (`priority`, *confirmed*). The comment should say so. It
  should also warn that under a browser profile a field written by hand takes the place of the browser's own value, as
  most fields do. Before the condition was known, this record and Astra recommended sending the field. What would
  reverse it: a need for the setting itself to reach the server in sessions without a profile.

### B. An HTTP/1.1 status line without its last space: accept or refuse (finding 16) - decided, accept

- **What it is.** `HTTP/1.1 200`, with neither a reason nor the space before it, is refused. curl accepts it
  (`curl_tolerance`).
- **If it is not done.** A server which sends it fails here, with nothing but "bad status".
- **Risk, complexity and blast radius.** A small change, but on the path of every HTTP/1.1 response. Beast, the parser
  inside the codec, refuses the line itself. So the codec has to hand it the line with the space put in, and go on
  counting the bytes which came. By reading, that is one place (`httpclient/Http1Codec.h:564`), and neither Beast nor
  the driver's buffering changes. It does not affect where the message ends.
- **What had to be decided.** Whether the client holds a server to the grammar, or reads the line as leniently as a
  recipient may.
- **Decision.** Accept it. RFC 9112 §4 lets a recipient split the line at its white space, though the server should have
  sent the space. What would reverse it: a change which turns out to reach further than the codec, or a wish that the
  client expose servers which do not conform.

### C. A space at either end of an HTTP/2 field value: refuse or accept (finding 16) - decided, go on refusing

- **What it is.** Such a response is refused, as RFC 9113 §8.2.1 requires. curl accepts it (`curl_tolerance`). nghttp2
  began to refuse it in August 2022, and curl switched that check off in September, to go on behaving as before.
- **If it stays as it is.** A server which sends such a field fails here and works with curl, and the caller is told
  only "Protocol error" (9). No report was found which names such a server.
- **Risk, complexity and blast radius.** A small change, but on the path of every HTTP/2 response. It does not affect
  where a message ends.
- **What had to be decided.** Whether the client keeps a rule of the RFC which curl gave up.
- **Decision.** Go on refusing it, and let 9 make the failure say why. What would reverse it: a server which matters and
  sends such a field.

### D. Values which curl-impersonate lacks: take them from the browsers' source, or not (43, 44) - decided, take them

- **What it is.** The values in our profiles come from curl-impersonate, which recorded only page loads. For a fetch or
  an image the profiles repeat the page load's values and list that as a difference. Chrome and Firefox publish their
  source, and it has the real values. On 2026-12-23 that was option (b) of Q3 in `l7-e-builtin-profiles-design.md`, and
  the maintainer chose to keep the page load's.
- **If it is not done.** 43 and 44 stay, and a server which reads the headers can tell an ordinary fetch from the
  browser's by that one request.
- **Risk, complexity and blast radius.** Only sessions with a browser profile change. The `priority`, Chrome's first
  fields and an image's `accept` are data: the script which writes the profiles, the profiles, and the test vectors
  taken from them. A weight for each kind, the places of the cookie and of `content-length`, and Chrome's order for the
  caller's own fields are code, in the profile's loader, the session, both drivers and the engine.
- **What had to be decided.** Whether a browser's own source, at the release which a profile names, counts as a source
  where curl-impersonate has nothing. D-L7-1 of the L7 plan allows only curl-impersonate's data.
- **Decision.** It counts, there and for what §7 says of browsers. 43 and 44 are fixed in one change-set for Chrome,
  Edge and Firefox, and Safari stays as it is. This reverses two earlier choices of the maintainer: Q8 of
  `l7-f-wiring-design.md`, and the Q3 above, which was to be reversed "if the default kind's fidelity is worth a second
  source".
- **Checked against real browsers** the same day (`browsers_seen`). The maintainer has no Chrome or Firefox at hand, so
  it was done on the development machine, with the project's own recorder, `scripts/impersonation/capture.py`. The
  browsers were the Chromium 150.0.7871.250 which VS Code contains, and Ubuntu's Firefox 158. Both send what their
  source says, in every point of 43 and 44. The code which decides it is the same at the releases which the profiles
  name, but for `image/jxl`, which Firefox added to an image's `accept` after 144. The recordings can serve as the
  fix's test data.
- **What the check leaves out.** It ran Chromium, and neither Google's Chrome nor Edge. What would reverse the decision:
  one of those two which sends something else.
- **What it does not reach.** The TLS hello has gaps of its own, which the profiles list: Chrome's JA4 counts 13
  extensions where the recording has 16. And a session sends `accept-encoding` only with decoders or in strict mode
  (design §6.5). A server which looks at either can still tell.
- **Smaller gaps which the same recordings show.** The profiles list all but the last. The design note of the change-set
  can propose any of them:
  - Chrome sends no `priority` over HTTP/1.1, and a new request names an earlier open one as its parent.
  - Neither browser keeps `:path` in the HPACK table, and we do (`http2/HpackEncoder.h:456`).
  - Over HTTP/1.1 Firefox sends `Connection` after `Accept-Encoding`, and our profile sends it second.
  - Firefox's first request goes on stream 3, and ours on 1, which Q5 of `l7-e-builtin-profiles-design.md` accepted.
  - When a TLS connection is closed, Chromium never sends `close_notify`, and Firefox always does (`browser_behaviour`).
    We send it under every profile, except on a cancel. *Confirmed* (`c_tls`).

### Choices made in the merge

In four places Astra's review proposed a larger change than the one suggested here, and Astra's reply accepts the
smaller one. What would bring the larger one back:
- **21,** a count of reservations shared by the pool and the driver: a driver which cannot know its peer's limit.
- **29,** a number for each arming of a timer: a failing case which checking the deadline does not cover. *Taken all the
  same, by P2 of the plan, and done on 2026-12-30 in CS-27, CS-28 and CS-31:* it is no larger, and right also when the
  clock is set back.
- **30,** a pool request which can be taken back: cancelled requests which are seen to pile up. Until then one can wait
  for up to 30 minutes with its body. *Reversed by the maintainer on 2026-12-28 (P13 of the plan), and done on
  2026-12-29 in CS-25:* a token which the pool looks at is far less than what was put off here.
- **40,** the new parser for the legacy client: the design's non-goal is lifted.

### Choices made for Carbon's items

Carbon's review put four decisions. Each has a clear answer, so none was put to the maintainer:
- **An address in an unusual spelling** (N28) is refused where a session takes a URL, and in the certificate check.
  Browsers rewrite it instead, but D24 keeps a URL as it was written. What would reverse it: a caller or a server which
  needs such a URL to work. Revision 6 refused it in the certificate check only, unless another place read it in its own
  way as well. Carbon's reply showed that several do.
- **A server which allows 0 streams** (21) is waited for, as it is today. Carbon recommends another connection instead.
  RFC 9113 §6.5.2 says not to treat 0 as special, and Chromium 150 waits too (`browser_behaviour`). What would reverse
  it: a server which matters, stays at 0 and serves a second connection.
- **Interim responses and floods of empty frames:** nothing changes. Interim responses are limited over HTTP/2 already,
  and a server has to send about 190 MB/s of empty frames to fill one core (`c_engine_o2`). What would reverse it: a
  frame which costs far more to read than to send, as in 17.
- **A clock which is set back** (N29) gets a guard in the one place which goes wrong, and no move to another clock. What
  would reverse it: a second defect of this kind.

The maintainer can overrule any choice in these two lists, and any item for which §9 or §10 plans no fix.

## 7. Suggested order

1. **The HTTP/2 driver, and what it tells the pool: 21 and 22 first,** then 3, 4, 12, 25 and N5. Both High findings are
   here, and so is the lost response of 4.
2. **The pool:** 1, 2, 5, 30, 42, N18, N26 and N33.
3. **The session, and building a request:** 6, 10, 11, 14, 18, 24, 28, 31, 32 with the session's part of N28, 45, N1 and
   N13, and the client's parts of 7 and 29. Then 43 and 44 together (decision D).
4. **The protocol engine:** 9, 13, 17, 26, 27, N8, N9, N10, N11 and N29, the first point of N25, and the status line of
   16 (decision B). The PING limit of 16 goes with 17.
5. **The HTTP server, the gateway and REST,** as gated change-sets of their own: 20, 23, 35 to 39, 46, N15, N23 and N27,
   and the server's parts of 7 and 29.
6. **The legacy client,** likewise: 19, 40, 41 (with the facade's half) and its part of 7. The facade's N31 goes along.
7. **Cookies, `bl-tool` and the documents:** 15, 33, 34, N20, N32, N34 and the rest of N25, and the texts of 8
   (decision A).
8. **Shared core code,** each part its own gated change-set, as the project's rule has it: the port given to the
   resolver in 7, the TLS timer in 29, the trailing dot in 16, the certificate check in N28, and N30.

Each fix should start from a failing test, and most of the probes can become one. The HTTP/2 spaces of 16 stay as they
are (decision C). The other nits can ride with whatever next opens their file.

### The fixes which the standing condition touches

The other fixes change nothing which a session with a browser profile sends in ordinary use. What is said of browsers
here comes from the standards and from the browsers' own source, read at the releases which the profiles name
(`browser_behaviour`, decision D). For 10 and 13 it was also seen in real browsers (`browsers_seen`). There is no source
here for Safari.
- **13** follows the browser. Chromium's encoder indexes `Authorization` and cookies, so the Chrome and Edge profiles
  stay as they are. Firefox never indexes `Authorization`, nor a piece of a cookie under 20 octets, so that profile can
  do the same. The Safari profile stays as it is.
- **10** sends `Content-Length: 0` for an empty `POST` or `PUT`, as the Fetch standard says, and not for `PATCH`.
  Chromium sends the field before its other fields, and our drivers put it last (`bodyorder`), so the fix has to place
  it as well. Firefox puts a zero after `priority`, and not where it puts a real length (43), so one mark in a profile's
  list cannot stand for both.
- **2** sends a PING after a request has timed out. Chromium and Firefox send PINGs to check a connection too, but not
  with the same octets: Chromium counts up, as we do, and Firefox sends zeros. The PING has to carry what that browser's
  does. For Safari the pool can stop using the connection instead, which sends no PING.
- **16,** a host with a trailing dot: Chromium gives the name to TLS as it is, so under a browser profile the server
  name keeps the dot. The certificate check sends nothing, and can change everywhere.
- **22** changes when headers are encoded. The first request's headers still have to leave in the opening write, as a
  browser's do (design §5.1).
- **11, 15 and 18** bring a session closer to the browsers. The Fetch standard drops the same content fields on such a
  redirect, Chromium holds a cookie's name and value to 4,096 octets and enforces the name prefixes, and the URL
  standard leaves a default port out.
- **43 and 44** are there to change what such a session sends. Their test compares it with the browser's own values, and
  not only with what was sent before.
- **45** must end a cancelled connection at once. A cancel on a running connection sends no TLS `close_notify` today,
  but for the rare case which finding 45 describes, and Chromium never sends one, so the fix must not let one out.
- **N28** refuses a URL which a browser would rewrite. Nothing is sent then, where today we send what no browser does.

When a finding is fixed, these also change:
- design §4.5 (4), §5.4 (2, 21), §5.7 (22), §6 (31: where a profile is checked) and §12 (8);
- `http2-peer-limit-sentinel-record.md` (21), and `http-content-decoders-deferral.md`, which should name M27 and M28;
- §3.6 of the facade's note (1), the Priority row of the traceability record (8), and finding 3 of the L6 record (6);
- Q8 of `l7-f-wiring-design.md` (43), Q3 of `l7-e-builtin-profiles-design.md` (44), D-L7-1 of the L7 plan (decision D),
  the differences which each profile lists, and those which the fidelity report adds (43, 44).

## 8. Known limits, set aside

The review met these again and did not count them, because each is already decided or recorded:
- there is no public suffix list, and `http` may overwrite a Secure cookie (design §5.6);
- a session speaks one scheme, so a redirect from `http` to `https` is not followed (design §5.6);
- an idempotent request is not retried by default after a lost connection, so a keep-alive race reaches the caller
  (design §5.4);
- connections are not coalesced (D21), and TLS sessions are not resumed (D22);
- a dead first address uses up the connect deadline, and the pool learns of a connection's state by polling (design §5.4
  and §5.7);
- `maxRetriesPerRequest` bounds two budgets which multiply (`h23-one-knob-two-budgets-deferral.md`);
- a body source cannot signal that it is ready, and a sink is not told of a failure (`body-source-readiness-deferral.md`,
  `body-sink-terminal-callback-and-reset-deferral.md`);
- the carried risks design §7 lists, H09, H11 and H19 among them;
- each browser profile's own deviations, which its fidelity report lists, except for those in 43 and 44;
- no `Upgrade`, WebSockets, HTTP/3, HTTPS proxies or decompressors (design §12, D9 and D25).

Astra's §10.2 lists most of these and a few more, and counts none of them either.

## 9. What became of Astra's items

*Real, not planned* means that no fix is proposed. It does not mean that the item was disproved, and none was. A blank
last column means that nothing needs explaining.

The second column is the severity in Astra's review. The first reply changes some: H02, H04, H05 and H07 to Medium, and
H06 and H08 to Low. What is left between the two reviews is labels: Astra puts 25, 29, 33 and 42 at Medium, and N8, N9
and N23 at Low. The order of work is the same either way. Both hold that no other broad review is needed before the work
starts, and that the next one should look at the fixes.

The H numbers in this table are those of the review of 2026-12-28. H09, H11 and H19 in §8 are from an earlier one.

| Astra | Its severity | Here | Why, where the two differ |
|---|---|---|---|
| H01 | High | 21, High | |
| H02 | High | 25, Low | It takes a server which has stopped reading |
| H03 | High | 22, High | |
| H04 | High | 29, Low | The answer has to arrive right at the deadline |
| H05 | High | 31, Medium | Only a profile built in code can hold the credential |
| H06 | High | 32, Low | This form of address is not in use |
| H07 | High | 23, Medium | It takes a bad backend |
| H08 | High | 26, Low | Through the driver it takes a caller's small window and a server which breaks RFC 9113 §6.5.3 |
| M01 | Medium | 6, Medium | |
| M02 | Medium | 30, Low | The caller is told in time, and only memory is held |
| M03 | Medium | 5, Medium | |
| M04 | Medium | 1, Medium | |
| M05, M06 | Medium | N26 | They take a caller's own factory, or one which runs out of memory |
| M07 | Medium | 42, Low | An ordinary `canRewind( )` returns a constant |
| M08 | Medium | 21, High | The same fix covers it |
| M09 | Medium | 3, Medium | |
| M10 | Medium | Real, not planned | Posting fails only when memory runs out |
| M11 | Medium | N25 | The connect deadline covers the preface, so only the sentence is wrong |
| M12 | Medium | 27, Low | It takes a profile with a table below 4,096 octets |
| M13 | Medium | N8 | The caller gets the odd number and can judge it |
| M14 | Medium | N9 | |
| M15 | Medium | Real, not planned | A 205 with a body is the server's mistake, and passing it on does no harm |
| M16 | Medium | 14, Low | The caller has to ask for `CONNECT` |
| M17 | Medium | Real, not planned | Recorded: a streamed body's length is the caller's claim (`http2/Http2ConnectionTask.h:3546`) |
| M18 | Medium | 31, Medium | Its part about later SETTINGS concerns a call which only tests make |
| M19 | Medium | N10 | The count of 1,000 still bounds them |
| M20 | Medium | 22 | Design §5.7 leaves this order to the driver on purpose. The engine's comment should say so |
| M21 | Medium | 11, Low | Most servers ignore the leftover fields |
| M22 | Medium | 24, Medium | |
| M23 | Medium | 7, Medium | |
| M24 to M26 | Medium | 33, Low | They take limits changed while in use, a malformed date or `Max-Age`, or an expired `HttpOnly` cookie |
| M27 | Medium | Later | No decoder ships. It belongs with the first one |
| M28 | Medium | Later | As M27. The cap is passed by less than one step of the ratio |
| M29 | Medium | N25 | The sentence is wrong, not the code: a refused request may go to the same connection |
| M30 | Medium | N19 | It takes a single field line of more than 64 KB |
| M31 | Medium | 41, Medium | |
| M32 | Medium | N20 | The caller chooses the host |
| M33 | Medium | N16 | It takes a proxy which sends a 1xx before its answer to a `CONNECT` |
| M34 | Medium | 34, Low | A command-line tool |
| M35 | Medium | 40, Low | Such responses are rare, and the new client reads them |
| M36 | Medium | 40, Low, in part | The lengths which disagree. The rest stays: a server may send neither chunks nor a 1xx to an HTTP/1.0 client |
| M37 | Medium | 40, Low, in part | The answers to `HEAD` and the 304s. The task will go on waiting for the close, which it asks the server for |
| M38 | Medium | 19, Low | The caller supplies the values |
| M39 | Medium | 39, Low | Nothing in the server reads `Host` |
| M40 | Medium | 20, Low | Harmless with one request for each connection |
| M41 | Medium | N27 | Three bytes at the limit |
| M42 | Medium | 35, Low | The server closes after each response |
| M43 | Medium | 36, Low | It takes a bad backend |
| M44 | Medium | 37, Low | It takes a body close to 1 MiB |
| M45, M46 | Medium | N23 | They take 16,384 open connections, or a backend which answers twice |
| M47 | Medium | Real, not planned | An early reply was kept for 30 seconds only, which was recorded (`rest/HttpServerBackendMessagingBridge.h:350`). *Since 2026-12-30, CS-40,* it is kept for as long as its request is there. The other half cannot happen today, as the reply agrees: a request is cancelled only once it is registered (`tasks/TaskBase.h:1697`) |
| M48 | Medium | 38, Low | In this repository only tests configure a type |
| M49 | Medium | N24 | An example |
| L01 | Low | Real, not planned | No real length has more than 18 digits |
| L02 | Low | N9 | |
| L03 | Low | Real, not planned | Recorded in design §5.5 |
| L04 | Low | 13, Low | |
| L05 | Low | Real, not planned | Recorded: a `#` suffix on an id is the session's (`httpclient/ClientSession.h:2284`) |
| L06 | Low | 31, Medium | With H05 |
| L07, L08 | Low | N22 | |
| L09 | Low | Real, not planned | Recorded: one entry for each profile a process loads (`httpclient/impersonation/FidelityReport.h:1692`) |
| L10 | Low | Real, not planned | The tunnel's reader is minimal on purpose (`tasks/TcpTunnelStage.h:566`) |
| L11 | Low | Real, not planned | Deliberate: the block's own size counts (`httpclient/HttpClientRequestTask.h:1499`) |
| L12 | Low | Real, not planned | One read too many, before the caller is told |
| L13 | Low | N18 | |
| L14 | Low | N23 | |
| L15 | Low | Real, not planned | The legacy client's behaviour is a design non-goal |
| L16 | Low | N21 | |
| L17 | Low | 28, Low | |
| L18 | Low | 19, Low | |
| D01 | - | 21, N25 | |
| D02 to D05 | - | N25 | |
| D06 | - | 31, Medium | |
| D07 | - | N22 | |

## 10. What became of Carbon's items

Carbon's review is not in the repository. It is kept as received with the evidence, in the `carbon/` directory. *Not so*
means that the item was run or read and does not hold. *Real, not planned* is meant as in §9.

| Carbon | Its severity | Here | Why, where the two differ |
|---|---|---|---|
| NEW-01 | High | 45, Low | Through our client the connection ends at once |
| NEW-02 | High | N28 | It takes a URL which hardly anybody writes. The certificate check mistakes one address for another only with an older OpenSSL than devenv7's. Carbon ran the operating system's (`c_openssl`) |
| NEW-03 | High | Not so | Setting an empty body clears a streamed one as well (`httpclient/ClientTypes.h:449`). *Confirmed* (`c_engine`) |
| NEW-04 | Medium | Not so | Each stream is limited to 8 interim responses and 64 KB of them (`http2/Session.h:3463`). *Confirmed* (`c_engine`) |
| NEW-05 | Medium | N29, for the clock | The flood takes about 190 MB/s to fill one core (`c_engine_o2`) |
| NEW-06 | Medium | 21, in part | Waiting is what RFC 9113 asks for. What is left is that 21 must not read 0 as unknown |
| NEW-07 | Medium | N30 | The client refuses such a redirect |
| NEW-08 | Medium | N31, for the zero | The path did not show in 20 timeouts (`c_client`). A timer cannot fire early by its own clock, and the pool's timeout names no path |
| NEW-09 | Medium | Real, not planned | Only the error code is not the one of RFC 9113 §5.1. Chromium 150 sends the same one as we do (`browser_behaviour`), so the standing condition keeps it |
| NEW-10 | Medium | N32, in part | RFC 6265 §5.2 and Chrome accept the names which it would refuse |
| NEW-11 | Medium | N33 | A comment in the code says it already. The recursion which it adds to N26 is four calls deep by default |
| NEW-12 | Low | Real, not planned | Deliberate: a key gets logged, so the password is left out (`tasks/TcpTunnelStage.h:380`). And a session has one proxy, so two passwords never meet in its pool |
| NEW-13 | Low | Real, not planned | It takes a caller's own list of more than 64 KB |
| NEW-14 | Low | 46, Low | |
| NEW-15 | Low | N5 | |
| NEW-16 | Low | Not so, in part | The sum cannot reach 4 GB in a 32-bit process. The decoders' own limit waits for the first decoder, as M27 and M28 do |
| NEW-17 | Low | Real, not planned | Deliberate: one log line for each profile and TLS backend (§3.6 of `l7-g-fidelity-report-design.md`). The parser reads only our own ClientHello |
| NEW-18 | Low | N34 | |

The second part of Carbon's review says that all 44 findings and 27 nits of revision 5 hold. It does not say how each
was checked, so nothing here rests on it. Its remark on N25 is taken in. Its remark on 31 lists checks which the JSON
loader makes already (`httpclient/impersonation/BrowserProfiles.h:1041`, `:1182`), and the fix of 31 uses them
everywhere.

Carbon's reply to revision 6 agrees with this table except on three points:
- **N28** should cover more than the certificate check. That is right, and it is taken in.
- **45:** a cancel skips TLS's `close_notify` today, which is right. The reply expected the fix to cure that. It did so
  only in some runs, and it should not (§7), so the fix now ends the connection at once.
- **N32** should refuse a tab too, by RFC 6265bis. Its draft says the opposite, so N32 stays as it was.

Carbon's reply to revision 7 agrees with all of it, and points to two tests which cancel before the start. Run against
revision 7's fix for 45, the first of them crashed, so that fix was corrected once more.
