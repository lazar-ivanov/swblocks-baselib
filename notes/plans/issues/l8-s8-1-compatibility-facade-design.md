# L8, S8.1 — the compatibility facade: design note

**Date:** 2026-12-24. **Status:** revision 7. **S8.1 is done: both of §8's units landed 2026-12-24,** each in its one
commit - CS-18, whose commit first carried this note, and then the facade. §3 says what was built, each refinement
marked "As built" with its revision, and §8 how each unit was validated. Revision 7 records the facade as built and
folds its code review, three rounds, the third on its records (`http2-l0-state/l8/reviews/facade-unit-review.md`),
into §3.1, §3.3, §3.6, §3.7, §5 and §7. Revision 6 folded CS-18's code review, four rounds, the fourth on its records
(`http2-l0-state/l8/reviews/cs18-unit-review.md`), into §3.3, §3.5, §3.8, §5 and §8. Revision 5 was **agreed** in
review Round 4 on the condition of R4-1, folded as worded. **Both questions were answered by the maintainer on
2026-12-24, as recommended:** Q1 (A), a generic disposal hook in `AppInitDone` (§3.4); and the decided locale fix
rides in (A)'s change-set, CS-18 (§3.5, §3.8). Everything else is taken, each with what would reverse it. Revision 4
folded review Round 3, R3-1 to R3-6, and its proposal P6; R3-7 is the L7 plan's. Revision 3 folded Round 2, R2-1 to
R2-9, and its proposal P5, and added §3.8, CS-18. Revision 2 folded Round 1, S1-1 to S1-11, and its proposals P1 to
P4 (`http2-l0-state/l8/reviews/s8-1-unit-review.md`), and added §3.7, how a facade task runs.

**Why it exists:** S8.1 (`notes/plans/http2-implementation-plan.md` §10; design §5.8): "`SimpleHttp2GetTaskImpl`
etc. with the constructor shape of `BL_TASKS_DECLARE_HTTP_TASK_*` and the same getters ... over a process-default
session. Accept: an existing-style call works by changing only a type name." The row leaves open how each thing the
old task does maps onto the session, and who owns a process-default session. The second needs the maintainer.

**In plain terms.** A caller who uses `SimpleHttpGetTaskImpl` today changes its type to `SimpleHttp2GetTaskImpl` and
includes one header. The request then goes through the HTTP/2 client - HTTP/2 over TLS where the server offers it,
pooled connections - while every getter, every exception and every default stays what the old task gave.

## 1. The goal

- One facade type for each type the old headers declare - the macros' nine and the two generic ones - with the same
  constructor and the same getters, so that a caller changes a type name and an include, and nothing else (S1-2).
- Underneath, a request on a process-default session, so that the facade gains the session's pooling and HTTP/2.
- **What it does not do:** migrate anything. The old tasks stay as they are, and no caller is moved (design §5.8).

## 2. What exists today

### 2.1 The old tasks

`tasks::SimpleHttpTaskT< STREAM >` (`http/SimpleHttpTask.h`), and `SimpleHttpSslTaskT` over TLS
(`http/SimpleHttpSslTask.h`). Their macros declare nine types:
- over cleartext, `SimpleHttpGetTaskImpl` and `…DeleteTaskImpl` without content, and `…GetWithContentTaskImpl`,
  `…PutTaskImpl` and `…PostTaskImpl` with it;
- over TLS, `SimpleHttpSslGetTaskImpl`, `…PutTaskImpl` and `…PostTaskImpl` with content, and `…DeleteTaskImpl`
  without.

Each constructor is `( std::string&& host, unsigned short port, const std::string& path[, const std::string&
content], HeadersMap&& requestHeaders = HeadersMap() )`. `SimpleSecureHttpSslTask.h`'s types take their content as a
`SecureStringWrapper`, and are outside S8.1 (§6).

**What a caller relies on**, read from `SimpleHttpTask.h`:
1. **The request.** HTTP/1.0, with `Host`, the host alone; `User-Agent`, the task's own or
   `http::Parameters::userAgentDefault( )`, when it is not empty; `Accept: */*`; `Connection: close`; the caller's
   headers, from an unordered map; and `Content-Length` when there is content (S1-9).
2. **One connection per task**, closed when the task finishes.
3. **The timeout.** One deadline per task, from the connection's establishment until the task stops: GET's default
   or the others', from `http::Parameters`. On expiry the task fails with `TimeoutException`, and `isTimedOut( )` is
   true.
4. **The response.**
   - **Status.** Any status but 200 fails the task with `HttpException` carrying `errinfo_http_status_code`; a 3xx
     adds `errinfo_http_redirect_url`, from an `href` in the body.
   - **Headers.** A map: names lowercased, the first of a repeated name kept, and each `Set-Cookie` value, followed
     by `;`, appended to one `cookie` entry; no `set-cookie` entry is kept.
   - **Body.** Read to EOF. It is refused past `getMaxResponseSize( )`, 64 MB by default, and refused short of its
     `Content-Length`. It is decoded by its charset: UTF-8 is converted to ISO-8859-1, unless
     `isExpectUtf8Content( )`, and fails the task on a character ISO-8859-1 cannot hold; ISO-8859-1, latin1 and
     windows-1252 are left as they are, and any other charset is logged and left.
5. **What it never does:** follow a redirect, keep a cookie, or ask for a content coding.
6. **The exceptions** carry the URL, its path redacted in secure mode, and the response headers `http::Parameters`
   names and the request's details, each replaced by `[REDACTED]` in secure mode. `addExpectedHttpStatuses( )` marks
   a listed status's `HttpException` as expected, for logging; it still fails the task.

### 2.2 The session

`httpclient::ClientSession` (`httpclient/ClientSession.h`) does each of those its own way:
- HTTP/2 or HTTP/1.1 by ALPN over TLS, and HTTP/1.1 or prior-knowledge HTTP/2 over cleartext, by
  `ClientConnectionConfig::cleartextProtocol`;
- pooled connections;
- redirects, by `RedirectPolicy`, which can be disabled;
- a cookie jar, whose `maxCookiesTotal( 0 )` keeps none, since its caps evict down to the cap after each cookie is
  set (`CookieJar.h`, `enforceCaps( )`);
- content decoders, of which none is registered by default;
- a per-request `totalTimeout( )`, which counts the wait for a pooled connection too (design §5.7);
- a 64 MB body cap, `HttpClientRequestConfig::maxResponseBodySize`, set to match `SimpleHttpTask.h`;
- and a response with a status, a header list and a body block.

## 3. The design

### 3.1 The types

- **Nine facade types, one for each old type,** in the same namespace, `bl::tasks`:
  - over cleartext, `SimpleHttp2GetTaskImpl`, `…DeleteTaskImpl`, `…GetWithContentTaskImpl`, `…PutTaskImpl` and
    `…PostTaskImpl`;
  - over TLS, `SimpleHttp2SslGetTaskImpl`, `…DeleteTaskImpl`, `…PutTaskImpl` and `…PostTaskImpl`.

  Each has its old type's constructor, content or not, and its verb.
- **And the two generic types they are built on,** `SimpleHttp2TaskImpl` and `SimpleHttp2SslTaskImpl`, with the
  old generic constructor, `( host, port, path, action, content, requestHeaders )`. The library's own caller
  (`security/AuthorizationServiceRest.h`) and `bl-tool`'s HTTP command use the old generic types, with the method a
  value of their configuration (S1-2).
- **In a header of their own,** `httpclient/SimpleHttp2Task.h`, which no umbrella the old types come from includes,
  since `http/` sits below `httpclient/`. So the plan's "changing only a type name" is a type name and one include.
- **Each is a `tasks::Task`,** as the old ones are. A caller schedules it on an execution queue, and reads the
  getters once it has completed.
- **The cleartext types speak HTTP/1.1,** so the name's "2" is the family's and not the wire's over cleartext. A
  server the old task reached over cleartext speaks HTTP/1.x, and prior-knowledge HTTP/2 would fail against it.
- *As built (revision 7):* the logic is one abstract class, `SimpleHttp2TaskBaseT`, and the cleartext and TLS types
  are its siblings, `SimpleHttp2TaskT` and `SimpleHttp2SslTaskT`, each naming the session of its own transport through
  a factory the holder of the sessions calls. The holder keeps each session through the `ClientSession` interface
  alone. So a binary instantiates only the sessions of the facade types it uses: the first two cases, one over each
  transport, made a 55.32 MiB object at clang debug, and the eleven TLS cases alone make 51.22 MiB (§5). As with the
  old types, the TLS type is not a kind of the cleartext one, and each transport has a macro family of its own, as
  the old headers do, so no macro takes an empty argument. The getter `userAgent( )` is virtual, as the old one is.
  It reverses to one class with a transport flag if the size stops mattering.

### 3.2 The getters

The old task's public surface, each with the meaning it has there:
- **what the type itself carries:** the facade derives from `http::Parameters`, as the old task does, so
  `HttpHeader`, the `HttpStatusCode` values, the status lists and the static defaults are reached through its type
  as before, and it declares the same `HeadersMap` (S1-3);
- `getResponse( )`, `getResponseLvalue( )`, `getResponseHeaders( )`, `tryGetResponseHeader( )` and
  `getHttpStatus( )`;
- `getPath( )` and `getContent( )`;
- `getTimeout( )`, `setTimeout( )` and `isTimedOut( )`;
- `getMaxResponseSize( )` and `setMaxResponseSize( )`;
- `isSecureMode( )` and `isExpectUtf8Content( )`, each as getter and setter;
- `userAgent( std::string&& )`, `addExpectedHttpStatuses( )` and `throwHttpException( )`;
- and `getRemoteEndpointId( )`, which returns the request's `host:port`, since the session's response carries no
  socket's endpoint. That is a documented difference.

The old task's transport base, `TcpConnectionEstablisherConnector`, is not carried, since the facade has no socket
of its own (§3.6).

### 3.3 Each old behaviour, mapped

1. **The request** is a `ClientRequest`:
   - its URL is `http://` or `https://`, then the host, the port where it is not the scheme's default, and the path.
     So `Host` and `:authority` are the host alone where the port is its scheme's default - 80 for `http`, 443 for
     `https` - as the old task sent them, and `host:port` otherwise, which CS-13 requires, since a `Host` with no port
     names the scheme's default (P1, R2-7). *Since CS-38 (2026-12-30)* the old task sends the same;
   - its method is the verb, and its body the content;
   - its headers are the caller's, then `user-agent` and `accept: */*` as the old task sends them, each only where
     the caller did not name it (the old task sent both, so a caller's own was sent twice);
   - `Connection: close` is not sent, since HTTP/2 forbids it and the pool keeps the connection.
2. **The connection** is the default session's pool: HTTP/2 multiplexed over TLS where the server offers it, and
   HTTP/1.1 kept alive otherwise. That is the facade's purpose, and the one behaviour it changes on purpose.
3. **The timeout** is the request's `totalTimeout( )`, from `setTimeout( )`, with the old task's default per verb.
   Its expiry fails the task with the facade's own `TimeoutException` (item 6), and `isTimedOut( )` is true (S1-1).
   The deadline starts at the request rather than at the connection, so it counts the pool's wait.
4. **The response** is mapped as before, but for what §3.6 lists (S1-5):
   - **Status:** any status but 200 fails the task with the same `HttpException`. A 3xx takes its redirect URL from
     `location`, and from the body's `href` only where there is none, which is what the old task read.
   - **Headers:** the list is folded into the map by the old task's own rule, shared (`SimpleHttpResponseRules`'s
     `foldField( )` and `foldCookies( )`, §3.8), and not by `HeaderList::toMap( )`, which joins a repeated name's
     values and keeps no `cookie` entry: names lowercased in ASCII, the first of a name kept, and the `set-cookie`
     values, each followed by the same separator, in one `cookie` entry (S1-9, S1-10).
   - **Body:** read through the facade's own `BodySink` into the string. The sink counts each block against
     `getMaxResponseSize( )` as it arrives, and fails the task with the old check's message once the count passes it:
     during the read, as before, and at any value, since the session's 64 MB cap is on its buffered path only
     (`HttpClientRequestTask.h`) and a sink's throw fails the request. `setMaxResponseSize( )` refuses nothing, as
     before (S1-4).
   - **The charset** is decoded by the old task's rule, shared rather than copied (§3.5).
   - **A body short of its `Content-Length`** is refused by the session itself.
5. **The default sessions** follow no redirect and keep no cookie (`maxCookiesTotal( 0 )`). They have no header
   profile, so they send no `accept-encoding` of their own, and a caller's own goes out, as before. They register no
   decoder, so a body coded at a caller's request comes back as it arrived, as before (S1-8).
   *As built (revision 7):* a 3xx is not followed twice over: the default sessions' redirect policy is off, and a
   session follows no redirect for a request with a body sink (`ClientSession.h`, `chkPrepareNextHop( )`), which
   the facade always installs. So a control which turns the policy on leaves the 3xx case green, as it should.
6. **The exceptions** carry the same `errinfo` fields, the same redaction in secure mode and the same messages,
   from the facade's own `enhanceException( )`. A failure of the session's own - a refused stream, a reset, a TLS
   error - passes through as the session raises it, with the same enrichment; none of those messages names the
   path. *Since CS-33 (2026-12-30)* its cause goes with it, in secure mode without the text of the server's `GOAWAY`.
   The timeout is the exception. The session's two timeout messages render the request's path, and the
   session has no secure mode (`ClientTypes.h`, `redactedUrl( )`). So the facade raises its own `TimeoutException`,
   as the old task's `onTaskStoppedNothrow( )` does: marked expected, with the old message over the old URL, whose
   path is `[REDACTED]` in secure mode. It nests the session's exception only outside secure mode, since that one's
   message carries the path (S1-1).
7. **The expected statuses** are kept, so that a caller compiles. The facade logs no failure - the old task, named
   `TcpTask_Connector` by its connector base, logged one at debug level unless its status was listed - so they quiet
   nothing (§3.6; R2-5).

### 3.4 The process-default sessions - Q1

**Two sessions, one per transport:** `ClientSessionImplT< TcpSslSocketAsyncStrandedBase >`, which offers `h2` and
`http/1.1`, and `ClientSessionImplT< TcpSocketAsyncStrandedBase >`, at HTTP/1.1. Each is configured as §3.3 says,
and each is made on its first use, under a lock.

**Who disposes them is the question.** A session holds connections whose I/O runs on the process's default thread
pools, and `AppInitDone` disposes those pools as the process ends (`core/AppInitDone.h`). A session must be disposed
before them: its disposal cancels its connections' tasks and waits for them to complete, which needs the pools'
threads, and its pool's maintenance timer is bound to the general-purpose pool's I/O service
(`httpclient/ConnectionPool.h`; S1-6). `ThreadPoolDefault`'s rule is the model: "The default thread pool is not owned
here. It has to be owned and released at some global scope."

**Q1. Who owns the default sessions.**
- **What it is.** The default sessions must be disposed before the thread pools, and something must own them to do
  it.
- **If it is not decided,** the facade cannot be written: its lifetime is its shape.
- **Risk, complexity and blast radius.**
  - **(A) `AppInitDone` disposes registered process-default objects, before its thread pools.** This is a small,
    generic hook in core: a list of disposables, disposed in reverse order. The facade registers its holder of the
    sessions before it makes them (§3.8; R3-1), so a caller changes only the type name and the include.
    - It changes `AppInitDone::dispose( )`, which every application runs as it ends. So it is a core change-set,
      gated on the whole suite, which lands before the facade.
    - Its reach is every application's teardown, though for one which registers nothing the change is a loop over
      an empty list.
    - The hook already there, `IMPL::phase2Done( )`, does not serve. It is the application's own type, so using it
      is a caller change, and the test harness calls `dispose( )` itself, so there it would run after the pools are
      gone. So the new hook is in `dispose( )` (S1-6).
    - Once the sessions are disposed, a facade task fails with a message naming the teardown, rather than make new
      sessions on pools which are going. An owning `AppInitDone` made after that opens the registry again, and a
      later use then makes them anew (§3.8; P4, R3-4).
  - **(B) The caller owns them:** a scoped `SimpleHttp2DefaultSessions` object, which the application makes after
    `AppInitDone` and destroys before it, as it does with anything it owns at global scope.
    - No core change.
    - A caller adds one line in `main( )` besides the type name, and a facade task with no such object fails with a
      message which says so.
  - **(C) A session per task:** each facade task makes its own session, and disposes it when the task completes, as
    the old task does its connection.
    - No lifetime question, and no core change.
    - No pooling, and so none of HTTP/2's multiplexing across tasks. The design's "process-default session" is
      dropped.
    - Its session is disposed after the task completes, not from inside its completion, since the disposal waits for
      the session's connection tasks (S1-6).
  - **Leaking them,** never disposed, is not an option. Every test module would fail at exit: the harness disposes
    the pools and then fails the run if any object is still referenced (`UtfMain.h`, "Objects leaked!"), and a
    leaked session's pool, connections and tasks are such objects. And an owner which is a static would be destroyed
    after the pools, against an I/O service which is gone (S1-6).
- **The undecided part:** (A), (B) or (C).
- **Recommendation: (A).** It keeps both the plan's acceptance and the design's pooled default, and its core change
  is small and generic, so that any process-default object can use it. It reverses to (B) if you would rather not
  touch `AppInitDone`, and to (C) if the facade should not pool at all.
- **Taken 2026-12-24 by the maintainer: (A),** answered "(A) AppInitDone hook (Recommended)". Its change-set is CS-18
  (§3.8).

### 3.5 The charset rule, shared

**Taken, as the clear choice; reverses as below.** The old task's `decodeContent( )` and `tryGetContentCharset( )`
are about 70 lines of policy: which charsets stay as they are, how UTF-8 becomes ISO-8859-1, and what is logged. The
facade needs the same rule.
- **Under Q1's (A),** they move into shared code in `http/`, used by both (§3.8). The move rides in (A)'s core
  change-set, since that change-set is gated on the whole suite anyway, and moving a member's body out of a class is
  a change to existing code.
- **Under (B) or (C),** the facade copies the rule, with a comment naming the original. A whole-suite gate for 70
  lines would cost more than the copy risks.

It reverses to sharing in a change-set of its own if the maintainer would rather pay a gate than keep a copy.

The functions which move are the ones the decided locale fix edits next
(`issues/simplehttptask-locale-dependent-framing-record.md`: after L8, gated on the whole suite). Under (A), whether
that fix rides in (A)'s change-set - one gate instead of two on the same lines, and the shared function ASCII from
the start - is put to the maintainer with Q1, since it moves a decided change-set. Under (B) or (C), the facade's copy
uses `str::ascii` from the start, which differs from the old task only under a global locale other than the classic
one. The record's corrections - its site list, its line numbers, and its "not reachable" claim - are folded into
whichever unit moves the functions (S1-7). **Taken 2026-12-24 by the maintainer: the fix rides in (A)'s change-set,
CS-18** ("Ride in (A)'s change-set (Recommended)"), which so folds the record's corrections too (§3.8).

### 3.6 What a caller sees change

Each of these is deliberate, and each has a case, in §7 or in the change-set which it names, but for five: the
connection's own deadline, the drivers' rules on a caller's fields, the numbers which are no address and the limits on
connections, which are the session's and pinned in its own tests, and the transport base, which is a compile-time fact
(S1-5, P3, R2-6).
- **The connection** is pooled and kept alive, HTTP/2 where TLS offers it, and `Connection: close` is not sent
  (§3.3.2).
- **`Host` and `:authority`** are the URL's authority: the host alone where the port is the scheme's default, as the
  old task sent it, and `host:port` otherwise (P1). *Since CS-38 (2026-12-30) this is no change:* the old task's `Host`
  has the port as well.
- **A caller's `Host`** naming another authority is refused with `ArgumentException` before anything is sent (CS-13,
  `http/RequestFields.h`), and one naming the same is replaced. The old task sent its own and the caller's.
- **The path** goes through `net::Uri`. One with a raw space, a control character, a backslash or a non-ASCII byte is
  refused; dot segments are removed and percent-encoding is normalized; a `#` and what follows is not sent; and an
  IPv6 literal host is written in brackets. The old task wrote the path as given. *As built (revision 7):* a path
  which is empty or does not begin with `/` is refused with `ArgumentException`. One which does not begin with `/`
  cannot follow an authority (RFC 3986 §3.3), and the old task wrote an empty one as no request target at all, so no
  call which worked is refused. The old task put either after the method as it was. *Since CS-38 (2026-12-30)* the old
  task refuses a control character too, and writes the brackets of an IPv6 address in `Host`. Everything else in a path
  it still writes as it is given.
- **The host** has to be a host name or an address.
  - *Since CS-31 (2026-12-30)* one made of numbers alone which is not an IPv4 address in its usual spelling, such as
    `127.1` or `010.0.0.1`, is refused with `NotSupportedException` before anything is sent. The old task leaves it to
    the resolver, which takes the second one for 8.0.0.1.
  - *Since CS-37 (2026-12-30)* one with something else in it, such as `h/x` or `u@h`, is refused with an
    `ArgumentException`; it was read as another host or another path. And an IPv6 address may come with its brackets
    as well as without. `bl-tool` builds its URL by the same function.
- **The caller's headers** go through `http::HeaderList`: an invalid name or value is refused with
  `InvalidDataFormatException`, and they go out ordered by name. The drivers' own rules then hold: a caller's
  `Transfer-Encoding` is refused over HTTP/1.1 and removed over HTTP/2, with HTTP/2's other connection-specific
  fields; a `TE` no `Connection` field names is dropped; `Content-Length` is the body's; `Cookie` is one field, sent
  last; and `Proxy-Authorization` is dropped. *Since CS-38 (2026-12-30)* the old task refuses an invalid name, a control
  character in a value and a `Transfer-Encoding` with `ArgumentException`, and a `Content-Length` which is not the
  body's, where the facade puts the right one in its place. A value which begins or ends with a space it still writes,
  and the facade refuses it. A caller's own `User-Agent` or `Accept` replaces the default rather than
  following it. *Since CS-30 (2026-12-30)* a `POST` or `PUT` without content says `Content-Length: 0`, where the old
  task said nothing, and an `Expect` does not go out with it.
- **The default sessions share their connections.** Each of the two transports has 64 at most, and an HTTP/1.1 server
  gets 6 of them. When all are taken and a request goes to a new server, one which is idle is closed to make room
  (CS-25). The old task opened a connection for each request, and knew no limit.
- **A timeout below a millisecond**, zero and a negative one included, fails the task at once and sends nothing, as the
  old task's timer did. `pos_infin` means no limit. *Both since CS-37;* until then such a request ran without one, or
  with the session's 30 minutes.
- **In secure mode** the failure shows neither the target of a redirect (CS-37) nor the text of a `GOAWAY` (CS-33).
  *Since CS-38 (2026-12-30)* the old task's does not show the target either.
- **The deadline** starts at the request, so it counts the pool's wait, and the connection has a deadline of its
  own, 60 seconds from the resolve to the preface, with one handshake retry. The old task's started at the
  established connection, and nothing bounded its connect.
- **The response's headers** are those the server sends over HTTP/1.1 or HTTP/2, not HTTP/1.0: they can carry
  `transfer-encoding` over HTTP/1.1, and never `connection` over HTTP/2.
- **A 3xx's redirect URL** is `location`, and the body's `href` only where there is none. The old task read the
  body's `href` alone.
- **A truncated or malformed response** fails with the session's exception and message, not the old task's. *Since CS-59
  (2027-01-02)* both are an `HttpException`; the old task's was an `UnexpectedException`.
- **A connection which cannot be made, or is dropped,** fails the task with an `HttpException` without a status. The
  failure behind it is the nested cause: a `SystemException` with the code, such as that of a refused connect. The old
  task fails with that one itself.
- **`getRemoteEndpointId( )`** is the request's `host:port`, not the socket's address.
- **A failure is not logged.** The old task logged an unexpected one at debug level, as `TcpTask_Connector` (R2-5).
  *Since CS-54b (2027-01-02)* one for which nobody has asked when its queue lets go of the task is, whole and at debug
  level, as that of every task without a name.
- **A task cancelled once it is scheduled** fails with the session's `UnexpectedException`, carrying
  `errinfo_error_code( operation_aborted )`, not the aborted operation's own system error (R2-8). One cancelled
  before its scheduling fails as before (§3.7).
- **A second run** fails with an `UnexpectedException`, as the old task's does, but with the session's message. *Since
  CS-31 (2026-12-30)* that holds for a task which was cancelled before its first run too, where the old task makes the
  request then.
- **The old task's transport base** is not carried (§3.2).
- **The receive windows,** *added by CS-21, 2026-12-26:* over HTTP/2 a facade task's connection advertises Chrome's
  windows, 6 MiB for each stream and 15 MiB for the connection, as every connection under no browser profile does
  (`issues/cs21-default-windows-and-bl-tool-failures-design.md`). The old task speaks HTTP/1.1, which has none.

### 3.7 How a facade task runs

*(Revision 2, the implementer's: the note left it open.)*
- **A `WrapperTaskBase` over the session's request task** (`tasks/TaskBase.h`, `WrapperTaskBaseT`). Scheduling the
  facade makes the `ClientRequest`, with the facade's `BodySink` (§3.3.4), and the request task on the default
  session, and wraps that task, so that the execution queue runs the request as it runs any task. Until it is
  scheduled the facade wraps nothing, so it answers the queue itself: `Created`, not failed, no exception, and a
  cancel latched, which then fails the scheduling at once with `operation_aborted`, as `TaskBase::scheduleNothrow( )`
  does for a task cancelled before it starts (R2-2).
- **The response is mapped in `continuationTask( )`, once the session's request has finished.** The queue calls it
  on the facade alone, once the wrapped task has completed, failed or not (`tasks/ExecutionQueueImpl.h`,
  `onReady( )`). So it first hands the wrapped task its own continuation, through `handleContinuationForward( )`, as
  `SessionRequestTaskT::continuationTask( )` does itself. While that returns a task - a retry, on the same
  connection or another - the facade returns it, and the queue runs the facade again. *As built (revision 7):*
  when it throws instead - the next attempt could not start, as when the request's budget is spent - the throw is
  put on the request task as its failure, and mapped as the request's own failure is, below. Only when it returns
  none has the session absorbed its response (R2-1), and then:
  - whenever the session answered with a status, whatever it is, it first copies the status and the folded header
    map into the getters and decodes the body the sink gathered, as the old task does before it throws. Then, on
    200, it returns no continuation, and on any other status it throws the old task's `HttpException` (R2-3);
  - on the request's own failure it copies the status and the headers as far as the session got them, leaves the
    body empty, as the old task does on a truncated body and on the cap, and throws the old task's exception for it:
    its own `TimeoutException` for the request's deadline: a `TimeoutException` raised once that deadline has passed
    by the facade's own clock, from its scheduling (§3.3.6). Any other, such as the connection's own 60-second
    deadline or the pool's, passes through enriched, since its message names no path, and `isTimedOut( )` stays false
    for it (R2-3, R2-4).
- **What the mapping throws is put on the request task as its failure.** *Since CS-54b (2027-01-02).* So the facade
  fails as the old task failed, with no state of its own beyond the getters. Until then the throw left
  `continuationTask( )`, and the queue recorded it: "We treat this as a regular task failure as creating and scheduling
  the continuation is considered as part of the task itself" (`onReady( )`). A queue makes the same of both. But a
  wrapper asks the task for its failure, and a `RetryableWrapperTask` never repeated a request of the facade, since its
  failure went past it.
- **`continuationTask( )` runs under the caller's queue lock,** as the session's own `absorbResponse( )` and its
  decoding do (`onReady( )`). So the mapping never blocks and never calls back into the queue, and the charset decode
  costs time linear in the body there. That reverses if the decode's cost under the lock comes to matter: the facade
  then returns the mapping as a continuation task of its own, the wrapper's idiom, and fails with that task's
  exception (P5).
- **Cancelling** forwards to the wrapped task, as `WrapperTaskBase` forwards every call.

### 3.8 CS-18, the core change-set before the facade

*(Revision 3: Q1's (A) and the locale question, taken by the maintainer on 2026-12-24. The details are the
implementer's, each with what would reverse it.)* One change-set, gated on the whole suite, which lands before the
facade:
1. **The disposal hook.** A small generic registry in `core/`, `bl::ProcessDisposables`: `tryAdd( )` takes an
   `om::ObjPtr< om::Disposable >`, answers false while the registry is closed, and refuses a null object with
   `ArgumentException`; and `disposeAll( )` disposes what was added. It is generic, so that any process-default
   object can use it; it reverses to a facade-specific hook if no other user is wanted. It is a class, so that
   CS-18's tests check its order, its refusal and its reopening on an instance of their own, without closing their
   module's (P6). *As built (revision 6):* the process's instance, `process( )`, is made on first use under a lock
   and never destroyed, through `core/Singleton.h`, so that an `AppInitDone` made during static initialization finds
   it whole, and nothing it still holds is released during static destruction, after the pools' threads (code
   Round 1's P1). That reverses if a release at static destruction is wanted, which it is not, since the pools are
   gone by then.
   - `AppInitDone::dispose( )` calls `disposeAll( )` first, and only where it is about to dispose a pool of its own,
     before the first: one given both pools, a plug-in's, leaves the list to the owner, since what was added runs on
     the owner's pools. One given a single pool, a mix no caller in the tree makes, disposes the list before the pool
     it owns, since the sessions run on both (R3-3).
   - The registry starts closed. An `AppInitDone` opens it where it makes a pool of its own, which it knows already,
     so it needs no new flag. `disposeAll( )` takes the list and closes the registry under its lock, and then
     disposes what it took, in the reverse order of `tryAdd( )` and outside the lock. A `tryAdd( )` while the registry
     is closed is refused - after a teardown, and in a process with no owning `AppInitDone` - so the facade fails its
     task with a message naming the reason (P4). That reverses if a process needs the facade with no owning
     `AppInitDone` (R3-4).
   - One mutex guards the list. Disposal runs outside it, so an object's `dispose( )` cannot deadlock against a
     concurrent `tryAdd( )`.
   - An object added must not throw from `dispose( )`. One which does ends the process at teardown, as anything
     escaping `AppInitDone::dispose( )` does (R3-5).
   - **What the facade adds is its holder of the two sessions, not the sessions.** The holder's `dispose( )` disposes
     both and drops its references, so that the harness's leak check, which runs right after `dispose( )`, finds
     none, and the next use asks `tryAdd( )` again, which is refused while the registry is closed. The facade adds
     the holder before it makes the sessions, so that a refused `tryAdd( )` leaves nothing made (R3-1).
2. **The shared rules:** `http::SimpleHttpResponseRules`, in `http/SimpleHttpResponseRules.h` (new), holds how the
   old task reads a response, and the old task calls it. *(Revision 6, as built: wider than the charset alone.)*
   - What the facade calls too: the charset and its decoding, `contentCharset( )` and `decodeContent( )`, the policy
     §3.5 shares; the fold of a field into the map and of the `set-cookie` values into one `cookie` entry,
     `foldField( )` and `foldCookies( )`, which §3.3 item 4 folds by rather than by a copy; and the body's `href`,
     `redirectUrlOfBody( )`, which a 3xx without a `location` falls back to.
   - What only the old task calls: the split of a field line, `splitFieldLine( )`, and the `Content-Length` parse,
     `tryParseContentLength( )`. They sit with the rest because the locale fix rewrites them, so that its cases
     test them directly under a hostile global locale. As the old task's private members, they could be reached only
     through a task and a server, with the hostile locale installed while the pool's threads run. They reverse into
     the old task if the shared header should hold only what the facade calls. *Kept 2026-12-24 by the maintainer,
     who had asked what the refactor was for: "The shared header is fine as it is."*
   - The old task keeps `decodeContent( )` and `tryGetContentCharset( )` as members over the rules, so that the test
     comments which name them stay true.
3. **The decided locale fix** of `SimpleHttpTask.h` (`issues/simplehttptask-locale-dependent-framing-record.md`): the
   `Content-Length` parse digits-only, the header folds and trims, and the charset's upper-casing. The two
   case-insensitive regexes are left as they are: a `boost::regex` takes its locale when it is constructed, and these
   are static members, made before `main( )` (`http2-l0-state/logs/l8/s8-1/review/note-r3/regex-locale-probe.log`).
   The record's corrections are folded with it, its corrected site list adding `tryGetContentCharset( )`'s
   `str::to_upper` and not the regexes (S1-7, R3-2). On Windows Boost.Regex's default traits are `w32_regex_traits`,
   which read no `std::locale` at all, so no global C++ locale reaches the regexes there either; the locale case
   asserts that there in place of the bite (code Round 2's CR2-1). *As built (revision 6):*
   - **The names fold with `str::ascii`; the charset upper-cases by the rules' own ASCII function,** since
     `str::ascii` has no upper-casing.
   - **The trim is the classic locale's six whitespace characters, not `str::ascii`'s SP and HTAB.** The line it trims
     still ends in the CR that `std::getline( )` leaves, and boost's trim under the classic locale stripped CR, VT and
     FF as well; so with this trim nothing the old task read under the classic locale reads differently. That
     reverses to `str::ascii`'s trim, with the line's CR stripped first, if the old task's leniency to VT and FF is to
     go, which would be a caller-visible change of its own.
   - **One change a caller sees under the classic locale.** A `Content-Length` which is not ASCII digits, or is
     past `std::size_t`, is now refused as a signed or an empty one already was: by the task's own
     `UnexpectedException` (an `HttpException` since CS-59), enhanced, naming the value (`[REDACTED]` in secure mode).
     It used to escape as
     `boost::bad_lexical_cast`, which `Client_SimpleHttpContentLengthValidationTests` pinned as a second failure mode;
     that case now pins the one refusal for every such value, a digit separator added. The values accepted, and the
     length read from each, are unchanged, but for `std::size_t`'s largest: it is the old task's own mark for no
     `Content-Length`, so taking it let a short body pass as whole on a plain end of stream, and a body that long
     could never be delivered. The task refuses it now, at its own site rather than in the shared parse, whose rule
     knows no such mark (code Round 1's CR1-2, a live defect fixed on sight; the case pins it). A digits-only check
     before the conversion is the decided fix, and its refusal is reported as the sign check's already was, so this
     is taken as the fix's own consequence. It reverses only if a caller is found which catches `bad_lexical_cast`
     from a task; none is in the tree.
4. **One test comment corrected,** `TestClientHttpTasks.h:652-657`, which says the old task never sets a name; its
   connector base names it `TcpTask_Connector`. The comment keeps its line count, since the cases bake `__LINE__` in
   (R2-5).
5. **Tests,** in modules with headroom: the registry's order, its refusal while closed and its reopening, on an
   instance of their own (P6), and an `AppInitDone` with shared pools leaving the list alone; the shared function's
   cases; and the locale fix's controls under a hostile `ctype` facet, as `Http1Codec_LocaleIndependenceTests` does.
   *As built (revision 6), in `utf_baselib_utils`, 26.3 MB at gcc debug before them and 27.96 MB after:*
   - `TestProcessDisposables.h`: `ProcessDisposables_RulesTests`, on an instance of its own, and
     `ProcessDisposables_ProcessRegistryTests`, which observes the process's registry open under the fixture and
     left open by an `AppInitDone` given the fixture's two pools - the one second `AppInitDone` the binary makes,
     safe because it makes no pool and clears no default. It also leaves one object in the process's registry, which
     asserts at the binary's end that both pools are still set: so the harness's exit check fails the run if the
     fixture's `AppInitDone` does not dispose the registry and drop it, and the assert ends the run if it disposes
     it after a pool (CR1-1).
   - `TestSimpleHttpResponseRules.h`: `SimpleHttpResponseRules_{Field,ContentLength}Tests` against what the old code
     answered under the classic locale, octet for octet, and
     `SimpleHttpResponseRules_{CharsetAndDecode,RedirectUrl}Tests` against the rules' values; and
     `SimpleHttpResponseRules_LocaleIndependenceTests`, three hostile windows - `,` as whitespace with a dotless
     lower-case `i`, a dotted upper-case `I`, and digits grouped by `,` - each shown first to perturb the call it
     replaced. The first also shows a regex of the charset's pattern made inside it reading `,` as whitespace, while
     the rules' static one, made before `main( )`, does not: R3-2, checked in the tree, where Boost.Regex reads the
     C++ locale; on Windows, where it does not, the case asserts that such a regex is not perturbed.
   - `Client_SimpleHttpContentLengthValidationTests`, in `utf_baselib_http`, changed as item 3 says.
6. **Validation:** the whole-suite gate, gcc debug and clang release, by the core rule.

## 4. The alternatives

- **The facade derives from the old task,** overriding its transport. The old task is built around one connection
  per task, reading to EOF, so nothing of it below the getters would survive. The facade would inherit members it
  never uses, and a fix to either would have to reason about both.
- **The old types forward to the session,** with no new type. That migrates every caller at once, which design
  §5.8 rules out: "Nothing migrates automatically."
- **A facade with only the plan's five getters.** A caller who reads any other getter would no longer compile,
  which breaks "changing only a type name" for that caller.

## 5. Where the code goes

- `httpclient/SimpleHttp2Task.h`, new: the facade's task, its eleven types, and the default sessions.
- In CS-18, before the facade (§3.8): the hook in `core/` and its call in `core/AppInitDone.h`; the shared rules in
  `http/SimpleHttpResponseRules.h`; and the locale fix in them and in `http/SimpleHttpTask.h`.
- Two text corrections to the design, in this unit: §3.5's sentence on `http::HeadersMap`, since the facade folds
  its response by the old task's rule, shared, and not by `toMap( )` (S1-10); and §5.8's line citation of the macros,
  which have moved (S1-11).
- **The tests: a new numbered sibling of `utf_baselib_h2client`,** the plan's module for them. Every existing one is
  between 28 and 42 MB at clang debug, which is near or past the 40 MB target. The facade's cases need a TLS session
  and a loopback peer, about 30 MB of floor (the L7-H note's LH1-10). *As built (revision 7): two modules, split by
  transport so that each instantiates one session:* `utf_baselib_h2client14`*, the cases over TLS, and*
  `utf_baselib_h2client15`*, the cases over cleartext, with the helpers they share in*
  `utests/baselib/SimpleHttp2TestUtils.h`*. The split is the implementer's, under the maintainer's leave of 2026-12-23
  to decide a session module's size, "if it fits without breaching 65K - 70K that's fine too". The first two cases,
  one over each transport, made a 55.32 MiB object at a64 clang debug, about 63.6 to 69.2 on `win-x86-*-debug` by
  estimate. Split,* `h2client14` *is 51.22 MiB and* `h2client15` *49.10, about 58.9 to 64.0 and 56.5 to 61.4, which
  is inferred.* `h2client14`*'s upper estimate is at the line's lower end, so the Windows section measures it, and a
  measured size over the line puts the split to the maintainer.*

## 6. Out of scope

- `SimpleSecureHttpSslTask.h`'s types, whose content is a `SecureStringWrapper` that the old task zeroes. The session
  copies a body into a block of its own, which nothing zeroes, so a secure facade needs a design of its own.
- Any migration of a caller.

## 7. Tests

- **Each type** sends its verb, path, headers and content to a loopback peer - HTTP/2 over TLS, HTTP/1.1 over
  cleartext - and reads its getters; and each generic type, with a method of its own (S1-2).
- **The equivalence case:** the same request through the old task and through the facade, against the library's own
  HTTP server, gives the same status, header map and body. That server negotiates no ALPN, so the case compares the
  old task's HTTP/1.0 with the facade's HTTP/1.1; HTTP/2's own cases are the per-type ones (P2). It is the plain
  statement of "changing only a type name".
- **Each mapped behaviour:**
  - a non-200 status fails with `HttpException` and its status, with the status, the headers and the body still
    readable (R2-3);
  - an expected status still fails the task, with the same `HttpException` (R2-5);
  - a 3xx is not followed, and carries its redirect URL, from `location`;
  - a timeout fails with `TimeoutException`, and `isTimedOut( )` is true;
  - a cancel fails with the session's `UnexpectedException`, carrying `operation_aborted`, and a cancel before the
    task is scheduled fails its scheduling at once (R2-2, R2-8); a second run is refused after either (CS-31);
  - a body past `setMaxResponseSize( )` fails the task while the body is still arriving (S1-4);
  - the charset cases are decoded as the old task decodes them;
  - secure mode redacts the exception's text, the timeout's message included (S1-1);
  - a cookie is not kept from one task to the next.
- **Each line of §3.6** (P3): the `Host` at a default port and at another; a caller's `Host` naming another
  authority, refused; an invalid header value, refused; a path with a dot segment, normalized; the response's
  headers over each protocol; a caller's own `User-Agent` and `Accept`, each sent once; a response short of its
  `Content-Length`, failing with the session's exception; and `getRemoteEndpointId( )`, the request's `host:port`
  (R2-6).
- **The pooling:** two facade tasks to one server reuse one connection, which is the facade's purpose; and a
  stream the server refuses is retried by the session, under the facade as under the session alone (R2-1).
  *As built (revision 7): a refused stream is retried only by the request task's half of the retry, the one the
  facade forwards, where a closed pooled connection may be seen first by the pool.*
- **The default sessions' disposal:** `AppInitDone::dispose( )` disposes them before its pools and leaves no object
  for the leak check, and a facade task after that fails with a message naming the teardown. The hook's own cases
  are CS-18's (§3.8; R3-6).

## 8. The steps, and their validation

- **Two units, since Q1 is (A):**
  1. **CS-18, the core change-set** (§3.8): `AppInitDone`'s hook, the shared response rules and the locale fix.
     Its tests go in modules with headroom, and it runs the whole-suite gate. It carries this note, agreed.
     *Landed 2026-12-24, in its one commit. Its validation, at a64 on its tree before the commit (evidence in
     `http2-l0-state/logs/l8/cs18/`):*
     - *Nineteen controls, each breaking one property (`reds/`): sixteen turn the case which pins it red; `d09`
       deadlocks, as it is built to; `d16` fails the run at its exit, on the leaked reference; and `d17` ends in the
       teardown assert. `CharsetAndDecodeTests` and `RedirectUrlTests` assert the rules' values and have none.*
     - *`utf_baselib_utils` and `utf_baselib_http` at gcc release, then clang debug: 12 of 12 cases at 2054
       assertions, and 37 of 37 at 951, with no warning. 50 of 50 runs clean (`runs50/`).*
     - *The whole-suite gate, gcc debug and clang release, against `f998cd1` built fresh in a worktree of its own,
       since CS-16's captures were of an older tree (`gate/`). In both, nothing moved but the seven new cases and
       `Client_SimpleHttpContentLengthValidationTests`, from 37 to 55 assertions, which is its edit's arithmetic;
       and every module exits 0 but `utf_baselib_jni`'s 200, at the parent as at the change.*
     - *Tier 1 refreshed.*
     - *The Windows section is the handoff's (`windows-matrix-handoff.md`, "CS-18, 2026-12-24", M1 to M4), not yet
       run.*
  2. **The facade**, additive: the new header and the new module.
     *Landed 2026-12-24, in its one commit. Its validation, at a64 on its tree before the commit (evidence in
     `http2-l0-state/logs/l8/facade/`):*
     - *Sixteen controls, each breaking one property of the header (`reds/summary-all.txt`): every one turns the
       cases which pin it red, the unregistered holder by the harness's exit check as well, but the one which turns
       the redirect policy on, which stays green by design (§3.3 item 5). Every case is red against at least one.
       Dropping the continuation forward reddens seven, since every request of the session completes through its
       continuation.*
     - *`utf_baselib_h2client14` and `utf_baselib_h2client15` at gcc release, then clang debug: 11 of 11 cases at
       125 assertions, and 7 of 7 at 91, with no warning. 50 of 50 runs clean (`runs50/`).*
     - *The equivalence case: against the library's own HTTP server, the old task and the facade gave the same
       status, body, header map and failure message for a 200, a 301 and a 404.*
     - *No whole-suite gate, as the unit is additive; tier 1 refreshed.*
     - *The 1.1.1w flavor's run of `utf_baselib_h2client14` is owed in `openssl-1x-flavor-deferral.md`, as every
       TLS module's is. Its cases apply no profile, so all are expected to pass.*
     - *The Windows section is the handoff's (`windows-matrix-handoff.md`, "S8.1's facade, 2026-12-24", T1 to T3), not
       yet run.*

Each follows the L7 plan's §3 validation: clang debug through the review loop; the changed test modules once at gcc
release before the first round; before the commit, the affected modules at gcc release and then clang debug; 50
runs; tier 1 refreshed; and a Windows section.
