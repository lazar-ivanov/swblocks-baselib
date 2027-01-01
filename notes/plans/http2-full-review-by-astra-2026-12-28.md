# Comprehensive HTTP design and implementation review

**Reviewed revision** `3be8e362ef55b739ddab3c4fc639dea57f26de89` on `lazari2`, matching `origin/lazari2`.

**Overall verdict — changes recommended before considering the HTTP implementation complete.**

The architecture is generally sound. The separation of the HTTP/2 protocol engine, connection drivers, request tasks, connection pool and session is particularly valuable. Several difficult problems identified in earlier reviews have genuinely been addressed.

However, I found remaining correctness issues in connection admission, cancellation, flow control, deadline enforcement, request construction, cookie handling, protocol conformance and the existing HTTP server and gateway.

The most consequential findings concern interactions between components that individually appear correct.

I would prioritize **eight high-severity findings**. There are also significant medium-severity findings and several lower-severity implementation and design discrepancies.

This was a read-only review. I made no changes, ran no builds, tests or heavy gates, and verified that the working tree remains clean.

---

# 1. Review methodology and coverage

I reviewed the committed implementation as a whole, including code predating the HTTP/2 work. I did not restrict the review to the changes from any particular branch or previous review.

The production HTTP-related source inventory alone spans approximately 59,000 lines, with additional dependencies in the task framework, networking, URI handling, cryptography and application infrastructure.

## 1.1 Coverage

| Area | Review coverage |
|---|---|
| HTTP architecture and design | Design decisions, layer boundaries, contracts, implementation plan, subsequent amendments |
| HTTP/2 frame codec | Frame parsing, serialization, fragmentation, validation, frame ordering |
| HPACK | Encoder, decoder, Huffman coding, dynamic tables, transactions and resource bounds |
| HTTP/2 session | Stream states, flow control, SETTINGS, GOAWAY, resets, message validation, scheduling |
| HTTP/2 connection driver | Mailboxes, strand ownership, cancellation, timers, reads, writes, shutdown, error propagation |
| HTTP/1.1 client | Beast integration, framing, interim responses, trailers, reuse, connection endings |
| Connection pool | Admission, concurrency limits, establishment, fallback, retirement, retry, disposal |
| Request task | Event ordering, deadlines, body buffering, streaming, consumption, terminal completion |
| Client session | Redirects, replay, header construction, credentials, cookies, decoding, profile selection |
| TLS and proxies | Establishment, peer-name verification, negotiation, CONNECT, SOCKS5, TLS contexts |
| Browser profiles | JSON loader, programmatic profiles, registry, profile application, fingerprints and fidelity reporting |
| Compatibility facade | Process-default sessions, exception handling, cancellation, response conversion |
| Existing HTTP client | Request serialization, parsing, framing, timeout and exception behavior |
| HTTP server | Request parser, response generation, task lifecycle, backend integration |
| Messaging HTTP gateway | Request tracking, completion, data blocks, response metadata, error handling |
| Applications | Both HTTP commands, gateway integration and relevant REST consumers |
| Tests and records | Relevant test implementations, regression coverage, prior findings and remediation decisions |

I also inspected the installed Boost 1.90 implementation where the library depends on behavior below its own abstractions, particularly Beast parsing and lexical conversions.

The principal design records included:

- [HTTP/2 design](notes/plans/http2-design.md)
- [Implementation plan](notes/plans/http2-implementation-plan.md)
- [L7 execution plan](notes/plans/http2-l7-execution-plan.md)
- [Original architecture and security review](notes/plans/http2-l0-l6-architecture-security-review-2026-09-21.md)
- [Remediation review](notes/plans/http2-l0-l6-remediation-review-2026-09-26.md)
- [Consolidated remediation record](notes/plans/issues/astra-remediation-owed-work.md)
- [Final traceability record](notes/plans/issues/l8-s8-3-traceability-record.md)

## 1.2 Classification

| Severity | Meaning |
|---|---|
| **P1 — High** | Incorrect request execution, indefinite loss of progress, incorrect credential handling, or a broken fundamental contract |
| **P2 — Medium** | Wrong observable behavior, interoperability failures, significant resource or lifecycle problems |
| **P3 — Low** | Narrower correctness problems, inconsistent diagnostics, configuration behavior or documentation |
| **Accepted** | A known limitation explicitly accepted in the design or prior decisions |

The findings below are based on source inspection. Where a particular concurrent ordering is required, I describe it explicitly. I distinguish those from deterministic implementation errors.

---

# 2. High-severity findings

## H01 — The connection pool can still exceed the peer's concurrent stream limit

**Severity: P1 · Confidence: High · Pre-existing**

Relevant implementation:

- [ConnectionPool.h:1181–1255](src/include/baselib/httpclient/ConnectionPool.h#L1181)
- [ConnectionPool.h:1716–1733](src/include/baselib/httpclient/ConnectionPool.h#L1716)
- [Http2ConnectionTask.h:720–755](src/include/baselib/http2/Http2ConnectionTask.h#L720)
- [Http2ConnectionTask.h:2939–2949](src/include/baselib/http2/Http2ConnectionTask.h#L2939)
- [Session.h:1018](src/include/baselib/http2/Session.h#L1018)

This is the most important remaining pool defect.

The pool knows how many requests it has dispatched. The driver knows how many streams it has actually opened. Those numbers can differ because delivery of an acquired connection is asynchronous.

`learnPeerLimit()` calculates:

```cpp
const auto bound = slots + inUse;
```

That is an **upper bound** on the peer's limit. The pool then uses it as an admission limit.

Consider this ordering:

| Step | Pool reservations | Driver streams | Reported free slots |
|---|---:|---:|---:|
| First request dispatched | 1 | 0 | 1 |
| Peer advertises a limit of two | 1 | 0 | 2 |
| Pool learns its new capacity | 1 | 0 | 2 |
| Second request dispatched | 2 | 0 | 2 |
| Third request dispatched | 3 | 0 | 2 |

The pool has inferred a capacity of three.

When the requests reach the strand, neither `Http2ConnectionTask::canOpenStream()` nor `Session::submitRequest()` independently applies the peer's concurrent stream limit.

All three can therefore become open streams.

[RFC 9113 §5.1.2](https://www.rfc-editor.org/rfc/rfc9113.html#section-5.1.2) requires the sender to respect that limit.

### Existing coverage actually illustrates the problem

[H2Pool_PeerLimitIsTakenFreshOnceItIsKnownTests](src/utests/utf_baselib_h2client4/TestConnectionPool.h#L2372) explicitly expects capacity **251** after the driver reports 250 free slots with one outstanding reservation.

That expectation is correct only when that reservation already corresponds to an open driver stream.

The design's assertion that the policy can under-dispatch but never over-dispatch is consequently too strong.

**Recommendation:** expose a coherent driver snapshot containing the peer limit and stream accounting, or introduce explicit reservation accounting. Independently enforce the current peer limit at the final strand-side admission point.

**Regression test:** hold the first acquisition callback, publish peer SETTINGS, and queue additional requests before releasing the callback. Cover limits of zero, one, two and a larger value, followed by a limit reduction.

---

## H02 — A throwing HTTP/2 command can lose accepted submissions permanently

**Severity: P1 · Confidence: High · Pre-existing**

- [Http2ConnectionTask.h:647–705](src/include/baselib/http2/Http2ConnectionTask.h#L647)
- [Http2ConnectionTask.h:2818–2844](src/include/baselib/http2/Http2ConnectionTask.h#L2818)
- [Http2ConnectionTask.h:3197–3217](src/include/baselib/http2/Http2ConnectionTask.h#L3197)
- [Session.h:1800–1838](src/include/baselib/http2/Session.h#L1800)

The driver moves the entire command mailbox into a local deque:

```cpp
std::deque< Command > commands;
takeCommands( commands );

while( ! commands.empty() )
{
    applyCommand( commands.front() );
    commands.pop_front();
}
```

There is no recovery mechanism for the remaining local commands if `applyCommand()` throws.

This does not require an allocation failure. For instance, a consumption or reset command can generate enough queued control-frame bytes to trip the session's configured control-frame bound.

When unwinding occurs:

- The remaining submissions disappear with the local deque.
- `closeSubmissions()` sees only the member mailbox.
- `closeAllStreams()` sees only already-installed streams.
- The abandoned submissions receive no `onClosed()`.

The request task releases its connection reservation through the stream's closure notification. A subsequent request timeout therefore does not reliably recover the lost reservation.

This can leave an entry retired indefinitely, consuming connection-pool capacity.

**Recommendation:** give each detached command batch exception-safe ownership of its outstanding submissions. Every accepted submission must be either installed in the stream table or explicitly completed exactly once.

**Regression test:** queue a command that deterministically throws from the control-queue bound, followed by multiple submissions, and verify complete sink notification and pool accounting.

---

## H03 — Cancellation can transmit a complete request that has not yet reached the wire

**Severity: P1 · Confidence: High · Pre-existing**

- [Http2ConnectionTask.h:730–804](src/include/baselib/http2/Http2ConnectionTask.h#L730)
- [Http2ConnectionTask.h:823–888](src/include/baselib/http2/Http2ConnectionTask.h#L823)
- [Http2ConnectionTask.h:1933–1953](src/include/baselib/http2/Http2ConnectionTask.h#L1933)
- [Session.h:953–988](src/include/baselib/http2/Session.h#L953)

The previous correction that prevents a reset from overtaking its own HEADERS is valid. The implementation has a further consequence.

A cancellation received before the headers have been produced sets `isCancelPending`. The next write proceeds by:

1. Producing all queued headers.
2. Producing sendable request DATA.
3. Marking the headers produced.
4. Queuing the cancellation reset.

For a small buffered POST, the produced buffer can contain the complete request, including `END_STREAM`.

The reset is sent in a subsequent write.

A request that expired while queued can therefore still execute remotely, including its complete body.

There is also a liveness consequence. If an earlier write remains stalled, the pending cancellation cannot reach `onHeaderBlocksProduced()`, so the stream and its reservation can remain outstanding long after the caller has received a timeout.

The existing rationale correctly covers frame ordering. It does not establish that sending the complete canceled request is necessary.

**Recommendation:** distinguish requests that have not yet been committed to a write from requests whose bytes may already have escaped. Preserve HPACK consistency while preventing canceled uploads from contributing further DATA. Ensure cancellation has a bounded terminal path independently of ordinary write progress.

**Regression test:** stall an earlier write, enqueue and cancel a buffered POST, then release the write and inspect the resulting frame sequence and reservation accounting.

---

## H04 — Timer cancellation and rearming can still cause false timeouts

**Severity: P1 · Confidence: High · Pre-existing**

- [HttpClientRequestTask.h:1112–1119](src/include/baselib/httpclient/HttpClientRequestTask.h#L1112)
- [HttpClientRequestTask.h:1812–1855](src/include/baselib/httpclient/HttpClientRequestTask.h#L1812)
- [HttpClientRequestTask.h:2231–2301](src/include/baselib/httpclient/HttpClientRequestTask.h#L2231)
- [ClientConnectionTaskBase.h:532–627](src/include/baselib/httpclient/ClientConnectionTaskBase.h#L532)
- [TcpSslBaseTasks.h:124–175](src/include/baselib/tasks/TcpSslBaseTasks.h#L124)
- [HttpServer.h:92–139](src/include/baselib/httpserver/HttpServer.h#L92)

A timer handler that is already due can be queued with success before the timer is canceled. Cancellation cannot retrieve that handler. This behavior is explicitly documented by [Boost.Asio](https://www.boost.org/doc/libs/1_90_0/doc/html/boost_asio/reference/basic_deadline_timer/cancel/overload1.html).

The HTTP request mailbox has no timer generation or equivalent validity check.

For example:

1. Final response headers arrive and are posted into the request mailbox.
2. The response-header deadline expires before the mailbox drains.
3. Its successful timer callback posts `Expired`.
4. The drain processes the headers and cancels the header timer.
5. The already-queued `Expired` event still fails the request.

The stream idle timer has the analogous problem after a DATA event rearms it.

Similar stale-completion windows exist in the connection establishment timer, TLS protocol timer, and the server receive timer.

This is distinct from the previously fixed problem of arming timers after completion.

**Recommendation:** attach a monotonically increasing generation to each timer. Invalidate the generation on cancellation and rearming, and validate it when the expiry is applied. Also check that the relevant protocol phase still exists.

**Regression test:** deterministically order final headers or DATA ahead of an already-successful expiry callback while holding the mailbox drain.

---

## H05 — A programmatic header profile can restore credentials after a cross-origin redirect

**Severity: P1 · Confidence: High · Pre-existing**

- [ClientSession.h:843–974](src/include/baselib/httpclient/ClientSession.h#L843)
- [ClientSession.h:1156–1160](src/include/baselib/httpclient/ClientSession.h#L1156)
- [ClientSession.h:2039–2054](src/include/baselib/httpclient/ClientSession.h#L2039)
- [ClientSession.h:3189–3194](src/include/baselib/httpclient/ClientSession.h#L3189)
- [BrowserProfiles.h:1275–1285](src/include/baselib/httpclient/impersonation/BrowserProfiles.h#L1275)

The JSON profile loader explicitly rejects `authorization`, `cookie` and other session-owned fields.

The public programmatic `HeaderProfile` path does not apply the equivalent validation.

Redirect handling removes `Authorization` from the request's caller-supplied headers. The next hop then rebuilds the outgoing headers from the unchanged profile.

A programmatic profile containing an Authorization default will consequently add it again for the new origin.

This contradicts the credential isolation promised by design §5.6.

The built-in profiles do not contain this field. The defect is in the public configuration surface.

**Recommendation:** apply one shared header-profile validator at every entry point. Separately enforce credential scope after all outgoing header sources have been combined.

**Regression test:** install an authorization-bearing programmatic profile and follow a redirect between two distinct origins. Verify that the second request never contains the original credential.

---

## H06 — URI origin identity is inconsistent with connection and cookie identity

**Severity: P1 · Confidence: High · Narrow input domain**

- [Uri.h:606–655](src/include/baselib/core/Uri.h#L606)
- [Uri.h:732–746](src/include/baselib/core/Uri.h#L732)
- [RequestFields.h:113–124](src/include/baselib/http/RequestFields.h#L113)
- [ClientConnection.h:674–684](src/include/baselib/httpclient/ClientConnection.h#L674)
- [CookieJar.h:739](src/include/baselib/httpclient/CookieJar.h#L739)
- [CookieJar.h:914](src/include/baselib/httpclient/CookieJar.h#L914)

`Uri` correctly distinguishes an IPvFuture literal from a registered hostname with the same characters.

For example, these are different authorities:

```text
https://[v1.example]/
https://v1.example/
```

However, both expose the same unbracketed `host()` string.

`RequestFields::isSameAuthority()` explicitly accounts for this distinction. `ConnectionKey::fromUri()` and `CookieJar` discard it.

Consequently, URI origin comparison, Host validation, connection reuse and host-only cookie matching do not agree about identity.

The connector also treats an unsupported IPvFuture literal as an ordinary string suitable for resolution.

[RFC 3986 §3.2.2](https://www.rfc-editor.org/rfc/rfc3986.html#section-3.2.2) describes the appropriate treatment of an unsupported address mechanism.

**Recommendation:** refuse unsupported IPvFuture literals at the HTTP transport boundary. Preserve the host kind in every identity representation if support is added later.

**Regression test:** compare the two authorities across URI origin, connection keys, Host validation, cookie storage and redirect handling.

---

## H07 — The HTTP server validates custom response headers but bypasses validation for Content-Type

**Severity: P1 · Confidence: High · Existing server and gateway**

- [Response.h:57–86](src/include/baselib/httpserver/Response.h#L57)
- [Response.h:98–134](src/include/baselib/httpserver/Response.h#L98)
- [Response.h:161–174](src/include/baselib/httpserver/Response.h#L161)
- [Response.h:206–235](src/include/baselib/httpserver/Response.h#L206)
- [HttpServerBackendMessagingBridge.h:1058–1089](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L1058)

`Response` checks names and values supplied through `customHeaders`.

The separately supplied `contentType` is inserted directly into the generated headers and subsequently serialized without the same value validation.

The messaging gateway obtains that value from the remote response metadata.

The validation is therefore incomplete at the point where an application-provided value becomes part of an HTTP response.

**Recommendation:** validate every generated response field through a common serialization boundary, including Content-Type. Translate invalid backend metadata into a controlled gateway error.

**Regression test:** construct a response and a gateway metadata response containing an invalid Content-Type value and require both to fail before serialization.

---

## H08 — A SETTINGS window reduction can strand receive credit indefinitely

**Severity: P1 · Confidence: High · Residual of the window-threshold correction**

- [FlowControlWindow.h:534–557](src/include/baselib/http2/FlowControlWindow.h#L534)
- [FlowControlWindow.h:631–635](src/include/baselib/http2/FlowControlWindow.h#L631)
- [Session.h:2938–2947](src/include/baselib/http2/Session.h#L2938)
- [Session.h:3818–3850](src/include/baselib/http2/Session.h#L3818)

H15 corrected the automatic threshold when the receive window changes and provided the exhausted-window fallback.

There is still a missing trigger.

Consider a profile advertising an initial stream window of 1,024 bytes.

1. A stream opens before the peer acknowledges the local SETTINGS.
2. The peer sends 1,024 bytes under the previous window.
3. The application consumes those bytes before the acknowledgement.
4. The credit remains pending because the previous window threshold has not been reached.
5. The acknowledgement reduces the available stream window to zero.

`applyLocalInitialWindowSize()` adjusts the window and threshold but never reevaluates whether pending credit must now be sent.

The peer cannot send further DATA. The receiver has already consumed everything and has no reason to call `consumed()` again.

The stream can stall until a timeout.

The existing [window-threshold regression test](src/utests/utf_baselib_h2core/TestSession.h#L4415) consumes the data **after** the acknowledgement. That ordering misses this case.

This is a direct consequence of the window-adjustment behavior in [RFC 9113 §6.9.2](https://www.rfc-editor.org/rfc/rfc9113.html#section-6.9.2).

**Recommendation:** reevaluate and flush eligible pending stream credit as part of applying a local initial-window change.

**Regression test:** move consumption before the SETTINGS acknowledgement in the existing regression case, including a case where the resulting window is negative.

---

# 3. Connection management, lifecycle and concurrency

## M01 — The request's total deadline does not cover the entire request lifetime

**Severity: P2**

[ClientSession.h:1402–1433](src/include/baselib/httpclient/ClientSession.h#L1402), [ClientSession.h:1585–1618](src/include/baselib/httpclient/ClientSession.h#L1585), [HttpClientRequestTask.h:826–832](src/include/baselib/httpclient/HttpClientRequestTask.h#L826)

The absolute deadline is computed when the session request is constructed. The remaining duration is copied into the hop immediately, but the actual timer starts when the hop's Start event is processed.

Time spent waiting to schedule or drain the hop is therefore added back to its effective budget.

A late final hop can succeed after the chain deadline, while the identical delay followed by another redirect can fail when the next hop recomputes its budget.

Use an absolute deadline throughout the request and derive remaining time when the timer is actually armed.

## M02 — Canceled and expired pool waiters can remain retained

**Severity: P2**

[ConnectionPool.h:822–834](src/include/baselib/httpclient/ConnectionPool.h#L822), [ConnectionPool.h:1915–1988](src/include/baselib/httpclient/ConnectionPool.h#L1915), [HttpClientRequestTask.h:834–859](src/include/baselib/httpclient/HttpClientRequestTask.h#L834)

The pool checks deadlines only at the FIFO head. It also exposes no way to revoke an acquisition when its request task is canceled.

A short-lived waiter behind a blocked long-lived waiter can remain in the pool after its own request has failed.

The waiter retains the request body, callback and request task. It can subsequently consume connection capacity merely to release it again.

Introduce cancellable acquisition identities and expire all overdue waiters independently of FIFO dispatch order.

## M03 — A single waiting HTTP/1.1 request can open every remaining connection

**Severity: P2**

[ConnectionPool.h:1769–1786](src/include/baselib/httpclient/ConnectionPool.h#L1769), [ConnectionPool.h:1972–1988](src/include/baselib/httpclient/ConnectionPool.h#L1972), [ConnectionPool.h:2195–2214](src/include/baselib/httpclient/ConnectionPool.h#L2195)

Once HTTP/1.1 is known, the per-key connection limit becomes six.

With one busy connection, one additional waiter and preface riding disabled, the pool starts a placeholder. Installing that placeholder immediately examines the pool again.

The same waiter remains queued and can cause another placeholder to be created. This repeats until the connection limit is reached.

One waiter can consequently cause five additional connections.

Account for outstanding connection attempts against unsatisfied demand.

## M04 — Idle connections for unrelated keys can prevent new connections

**Severity: P2**

[ConnectionPool.h:1769](src/include/baselib/httpclient/ConnectionPool.h#L1769), [ConnectionPool.h:2011](src/include/baselib/httpclient/ConnectionPool.h#L2011)

The total-capacity check refuses a new connection when the global maximum is occupied. The pool does not reclaim an idle connection belonging to another key to satisfy that demand.

At the defaults, 64 established idle origins can block the next origin until an idle timer expires, potentially five minutes later.

With idle expiration disabled, the blockage can persist indefinitely.

Implement demand-driven idle eviction, preferably using last-use order.

## M05 — A connection factory returning after placeholder expiry can create an orphan

**Severity: P2**

[ConnectionPool.h:1590–1626](src/include/baselib/httpclient/ConnectionPool.h#L1590), [ConnectionPool.h:1859–1868](src/include/baselib/httpclient/ConnectionPool.h#L1859), [ConnectionPool.h:2142–2214](src/include/baselib/httpclient/ConnectionPool.h#L2142)

The factory runs outside the lock, as intended.

While it runs, another pool operation can retire and remove the placeholder. The factory's return path checks disposal but does not check whether the placeholder is still live and belongs to the key.

It can schedule a connection that is absent from the key's connection collection and outside the pool's total accounting.

Revalidate placeholder ownership and retirement before accepting a factory result.

## M06 — Synchronous factory failure charges waiters differently from asynchronous failure

**Severity: P2**

[ConnectionPool.h:1888–1912](src/include/baselib/httpclient/ConnectionPool.h#L1888), [ConnectionPool.h:2228–2249](src/include/baselib/httpclient/ConnectionPool.h#L2228)

The normal establishment-failure path charges queued requests only when no live connection remains.

`markAttemptFailed()` unconditionally charges all waiters when the factory throws, even when another connection could still serve them.

This can prematurely exhaust the retry budget in a multi-connection key.

Use the same failure-accounting decision for both paths.

## M07 — The pool's leaf-lock contract admits application callbacks

**Severity: P2**

[ConnectionPool.h:539–563](src/include/baselib/httpclient/ConnectionPool.h#L539), [ConnectionPool.h:1761](src/include/baselib/httpclient/ConnectionPool.h#L1761), [ClientTypes.h:580–583](src/include/baselib/httpclient/ClientTypes.h#L580)

`findDispatchable()` calls `request.isReplayable()` under the pool lock. That can call the application-defined `BodySource::canRewind()`.

The interface is `NOEXCEPT`, but that does not guarantee that the implementation is nonblocking or cannot reenter the pool.

The connection-attempt driver accessor is another externally supplied callable invoked under that lock.

Snapshot replayability before entering pool synchronization. Explicitly constrain the accessor or move its evaluation outside the lock.

## M08 — Increased peer concurrency limits can remain ineffective under sustained load

**Severity: P2**

[ConnectionPool.h:1225–1255](src/include/baselib/httpclient/ConnectionPool.h#L1225)

Once the peer limit is known, the learned limit normally moves only downward while streams are in flight.

A peer increasing its limit from one to 100 can therefore leave the connection operating at its previous capacity until it becomes completely idle.

For long-lived or continuously occupied connections that moment may never arrive.

Resolve this together with H01 through explicit peer-limit publication.

## M09 — HTTP/2 upload buffering performs repeated large front erasures

**Severity: P2 · Performance**

[Http2ConnectionTask.h:788–794](src/include/baselib/http2/Http2ConnectionTask.h#L788), [Http2ConnectionTask.h:984–1029](src/include/baselib/http2/Http2ConnectionTask.h#L984)

Buffered uploads are copied into `pendingUpload`, then consumed using:

```cpp
state.pendingUpload.erase( 0U, take );
```

Repeated front erasure moves the remaining string contents on ordinary contiguous-string implementations.

For a large buffered upload advanced in frame-sized increments, this produces quadratic copying behavior.

Keep the original block with a consumption offset, or maintain an offset into the pending buffer and compact occasionally.

## M10 — Posting failure can leave a submission accepted internally after its caller sees an exception

**Severity: P2 · Exceptional path**

[Http2ConnectionTask.h:560–636](src/include/baselib/http2/Http2ConnectionTask.h#L560), [Http1ConnectionTask.h:2501–2535](src/include/baselib/httpclient/Http1ConnectionTask.h#L2501)

The HTTP/2 command is inserted before posting its drain. If posting throws, the scheduling flag and operation accounting are repaired, but the submitted command remains queued.

A later drain can process it after the request task has already treated submission as failed and released its reservation.

The HTTP/1.1 submission path likewise installs request state before posting its start handler without rolling the state back on posting failure.

The existing exceptional-abandonment discussion covers accounting and teardown. The submission ownership problem is separate.

Make submission transactional with respect to publication and scheduling.

## M11 — The establishment deadline's documented coverage exceeds its actual coverage

**Severity: P2 · Design discrepancy**

[Http2ConnectionTask.h:3040–3064](src/include/baselib/http2/Http2ConnectionTask.h#L3040), [ConnectionPool.h:1510–1519](src/include/baselib/httpclient/ConnectionPool.h#L1510), [ConnectionPool.h:1580](src/include/baselib/httpclient/ConnectionPool.h#L1580)

The pool regards the connection as established when it observes `Ready`.

The driver publishes `Ready` before it starts the preface write. The pool's establishment deadline consequently stops covering that operation.

The separate connection deadline still provides protection in the normal configuration. However, the design states that the pool's overall establishment bound includes the preface.

Separate readiness for early submission from successful establishment, or explicitly narrow the documented guarantee.

---

# 4. HTTP/2 protocol and HPACK

## M12 — A small configured HPACK encoder table can omit a required size update

**Severity: P2**

[Session.h:572–577](src/include/baselib/http2/Session.h#L572), [HpackEncoder.h:109–117](src/include/baselib/http2/HpackEncoder.h#L109), [HpackEncoder.h:148–165](src/include/baselib/http2/HpackEncoder.h#L148), [Session.h:2746–2753](src/include/baselib/http2/Session.h#L2746)

Suppose the profile configures an encoder table of 1,024 bytes.

The encoder starts directly at 1,024 with no pending size update. The decoder at the peer starts at the protocol default of 4,096.

The peer can consequently retain more entries than the local encoder.

If the peer subsequently advertises a maximum of 2,048, the local encoder's effective capacity remains 1,024. `setDynamicTableCapacity()` returns immediately and sends no update.

The peer's current dynamic table can still exceed its newly stated maximum and require the update.

This is the outbound counterpart to the previously discussed inbound HPACK size-update issue. [RFC 9113 §4.3.1](https://www.rfc-editor.org/rfc/rfc9113.html#section-4.3.1) specifies the acknowledgement and update requirements.

Track the capacity signaled on the wire separately from the local implementation capacity. Signal a nondefault initial capacity at the first appropriate field block.

## M13 — Both new response parsers accept invalid numerical status ranges

**Severity: P2**

[Session.h:3249–3276](src/include/baselib/http2/Session.h#L3249), [Http1Codec.h:1025–1035](src/include/baselib/httpclient/Http1Codec.h#L1025)

HTTP/2 checks that `:status` contains three digits and excludes 101. It does not require a value between 100 and 599.

The HTTP/1.1 adapter also accepts the numerical result from Beast without applying the HTTP semantic range.

This admits values such as `000` and `600`. Zero additionally collides with the session's internal missing-response sentinel at [ClientSession.h:1735](src/include/baselib/httpclient/ClientSession.h#L1735).

Apply one shared status validation rule. Invalid numerical statuses require failure handling according to [RFC 9110 §15](https://www.rfc-editor.org/rfc/rfc9110.html#section-15).

## M14 — HTTP/2 response and trailer validation is less strict than HTTP/1.1 validation

**Severity: P2**

[Session.h:3145–3186](src/include/baselib/http2/Session.h#L3145), [Session.h:3387–3413](src/include/baselib/http2/Session.h#L3387), [Http1Codec.h:960–995](src/include/baselib/httpclient/Http1Codec.h#L960)

The HTTP/2 field validator permits `te: trailers` on the response path, although the exception allowing TE applies to requests. See [RFC 9113 §8.2.2](https://www.rfc-editor.org/rfc/rfc9113.html#section-8.2.2).

It also accepts Content-Length in trailers. That value is parsed but subsequently ignored when checking the final DATA total.

HTTP/1.1 explicitly refuses a substantially wider set of forbidden trailer fields.

Introduce common trailer eligibility and message-role validation, retaining protocol-specific exceptions where appropriate.

## M15 — Response content eligibility is inconsistent across layers

**Severity: P2**

[Session.h:3396–3407](src/include/baselib/http2/Session.h#L3396), [Session.h:3488](src/include/baselib/http2/Session.h#L3488), [ClientSession.h:1816–1822](src/include/baselib/httpclient/ClientSession.h#L1816)

The decoder correctly treats 205 as a response that cannot carry content.

The HTTP/2 session's no-content state covers HEAD, 204 and 304, but excludes 205. The HTTP/1.1 response path can also deliver content for 205.

That leaves a successful response capable of carrying content which a later layer considers impossible.

There is also no consistent semantic refusal of Content-Length on informational and 204 responses.

Centralize response content eligibility and enforce the appropriate message semantics before application delivery. Relevant specifications are [RFC 9110 §8.6](https://www.rfc-editor.org/rfc/rfc9110.html#section-8.6) and [§15.3.6](https://www.rfc-editor.org/rfc/rfc9110.html#section-15.3.6).

## M16 — The general client accepts CONNECT but cannot serialize or execute it correctly

**Severity: P2**

[RequestFields.h:194–204](src/include/baselib/http/RequestFields.h#L194), [Http1ConnectionTask.h:611–615](src/include/baselib/httpclient/Http1ConnectionTask.h#L611), [Http2ConnectionTask.h:3612–3617](src/include/baselib/http2/Http2ConnectionTask.h#L3612)

CONNECT passes the ordinary method-token check.

The HTTP/1.1 driver then emits the normal path-based target, while the HTTP/2 driver emits the ordinary scheme and path pseudo-headers. Neither implements the resulting tunnel lifecycle.

The dedicated proxy tunnel implementation is a separate path and does not correct this.

Explicitly refuse CONNECT through the general request API until supported. See [RFC 9112 §3.2.3](https://www.rfc-editor.org/rfc/rfc9112.html#section-3.2.3) and [RFC 9113 §8.5](https://www.rfc-editor.org/rfc/rfc9113.html#section-8.5).

## M17 — A streaming upload can transmit an incorrect Content-Length without detection

**Severity: P2 · Documented behavior with a remaining correctness gap**

[Http2ConnectionTask.h:3546–3563](src/include/baselib/http2/Http2ConnectionTask.h#L3546), [HttpClientRequestTask.h:1440–1520](src/include/baselib/httpclient/HttpClientRequestTask.h#L1440)

The driver recomputes Content-Length for buffered bodies and removes it when there is no body.

For a `BodySource`, the caller's supplied length survives unchanged. There is no corresponding byte-count enforcement while reading the source.

The client can therefore generate an HTTP/2 request whose declared length disagrees with the DATA it actually transmits.

Either omit the field for unknown-length sources or explicitly enforce the declared length during upload.

## M18 — Programmatic HTTP/2 profiles and later SETTINGS changes bypass important invariants

**Severity: P2**

[Session.h:626–640](src/include/baselib/http2/Session.h#L626), [Session.h:1287–1308](src/include/baselib/http2/Session.h#L1287), [Session.h:2892–2934](src/include/baselib/http2/Session.h#L2892)

`chkClientProfile()` validates only a subset of the invariants enforced by the JSON loader.

For example:

- A programmatic pseudo-header order can be incomplete or contain duplicates.
- A programmatic profile can contain values that are rejected much later during connection construction.
- `applyLocalSettings()` permits `SETTINGS_ENABLE_PUSH = 1`, despite the client engine always rejecting pushed streams.
- A receive window of zero has no general application mechanism to grant initial credit before receiving data.

This weakens the promise that an accepted profile is usable and that the client never advertises push support.

Share semantic validation between the loader, programmatic profile installation and runtime settings application.

## M19 — Remembered closed streams do not reliably expire by age

**Severity: P2**

[Session.h:899–905](src/include/baselib/http2/Session.h#L899), [Http2ConnectionTask.h:2168–2266](src/include/baselib/http2/Http2ConnectionTask.h#L2168)

The session removes remembered closed streams by age inside `onTimer()`.

The production driver calls this method through the SETTINGS timer, which is disarmed when all SETTINGS are acknowledged.

Consequently, an otherwise healthy long-lived connection can retain its closed-stream history beyond the advertised 30-second lifetime.

The count limit still bounds the history.

Apply age-based pruning during ordinary session activity or maintain a separate maintenance deadline.

## M20 — Public Session cancellation still permits reset-before-headers ordering

**Severity: P2 · Lower-level API**

[Session.h:953–975](src/include/baselib/http2/Session.h#L953), [Session.h:1218–1225](src/include/baselib/http2/Session.h#L1218), [Session.h:1742–1771](src/include/baselib/http2/Session.h#L1742)

The connection driver compensates for cancellation before HEADERS production. The public session engine still allows the equivalent sequence directly.

`resetStream()` places the reset on the control queue. `produce()` drains that queue before the header-block queue.

A caller using the standalone session API can therefore produce a reset for a stream before its opening HEADERS.

Enforce the ordering inside the engine, where all callers benefit, or make the restriction an explicit and checked session precondition.

---

# 5. HTTP semantics, redirects, cookies and decoding

## M21 — Redirect method rewriting retains obsolete content headers

**Severity: P2**

[RedirectPolicy.h:316–349](src/include/baselib/httpclient/RedirectPolicy.h#L316), [ClientSession.h:2039–2054](src/include/baselib/httpclient/ClientSession.h#L2039)

When a POST becomes a GET, the session clears the body but retains the original request headers.

The drivers subsequently remove Content-Length. Other representation-specific fields can survive, including Content-Type, Content-Encoding, Content-Language, Content-Location and Digest.

`Expect: 100-continue` can also survive a body-dropping rewrite.

[RFC 9110 §15.4](https://www.rfc-editor.org/rfc/rfc9110.html#section-15.4) specifies the removal of content-specific fields during such method changes.

Remove those fields as one operation with dropping the body.

## M22 — Header profile merging silently discards repeated caller fields

**Severity: P2**

[ClientSession.h:857–859](src/include/baselib/httpclient/ClientSession.h#L857), [ClientSession.h:910–971](src/include/baselib/httpclient/ClientSession.h#L910), [Http1Codec.h:1254–1284](src/include/baselib/httpclient/Http1Codec.h#L1254)

A profile default is overridden using `tryGet()`, which selects the first caller value. The subsequent pass skips every caller header of that name.

Consequences include:

- Repeated application fields lose values.
- Multiple Cookie fields retain only the first field.
- A profile with a Host marker can collapse duplicate Host fields before the driver's duplicate validation runs.

Preserve repeated fields when permitted, deliberately combine Cookie values, and reject duplicate singleton fields before profile transformation.

## M23 — HTTP numeric serialization remains dependent on the process locale

**Severity: P2 · Cross-cutting**

- [Http1ConnectionTask.h:603](src/include/baselib/httpclient/Http1ConnectionTask.h#L603)
- [Http2ConnectionTask.h:3561](src/include/baselib/http2/Http2ConnectionTask.h#L3561)
- [Response.h:72](src/include/baselib/httpserver/Response.h#L72)
- [TcpTunnelStage.h:649](src/include/baselib/tasks/TcpTunnelStage.h#L649)
- [TcpBaseTasks.h:764](src/include/baselib/tasks/TcpBaseTasks.h#L764)
- [SimpleHttpTask.h:640–674](src/include/baselib/http/SimpleHttpTask.h#L640)

Several wire-format values are produced through Boost lexical conversion or ordinary output streams.

The installed Boost 1.90 unsigned conversion implementation consults the global locale's grouping rules.

Under a locale with thousands grouping, a length of 1234 can be serialized as `1,234`. Similar behavior affects nondefault ports and service strings.

The recent locale-safe Content-Length parsing work fixes one direction of this problem.

Use locale-independent decimal rendering consistently across HTTP, URI construction, tunnel authorities and TCP service names. Add a synthetic grouping-locale regression case.

## M24 — Cookie-jar configuration violates its thread-safety contract

**Severity: P2**

[CookieJar.h:126](src/include/baselib/httpclient/CookieJar.h#L126), [CookieJar.h:666–683](src/include/baselib/httpclient/CookieJar.h#L666), [CookieJar.h:1435–1457](src/include/baselib/httpclient/CookieJar.h#L1435)

The jar is documented as thread safe. Its storage operations acquire a mutex, but the getters and setters for capacity limits access the same values without synchronization.

Concurrent configuration and cookie insertion creates a data race.

Lowering a limit also does not immediately enforce it. Setting the total limit to zero with existing cookies can leave those cookies available for future requests.

Protect configuration under the jar lock and enforce new limits when they are installed.

## M25 — Cookie expiry parsing accepts invalid numeric prefixes

**Severity: P2**

[CookieJar.h:287–351](src/include/baselib/httpclient/CookieJar.h#L287), [CookieJar.h:435–460](src/include/baselib/httpclient/CookieJar.h#L435), [CookieJar.h:1343–1359](src/include/baselib/httpclient/CookieJar.h#L1343)

`readNumberPrefix()` stops at its maximum digit count without checking whether another digit follows.

A four-digit year appearing before the day can consequently be interpreted as a two-digit day. The time parser has a similar issue with trailing digits.

The Max-Age parser stops validating the remainder once the value saturates.

These behaviors can produce an incorrect expiration time or accept a malformed attribute. See [RFC 6265 §5.1.1](https://www.rfc-editor.org/rfc/rfc6265.html#section-5.1.1) and [§5.2.2](https://www.rfc-editor.org/rfc/rfc6265.html#section-5.2.2).

Validate the entire numeric token even after saturation.

## M26 — Expired cookie entries can influence replacement decisions

**Severity: P2**

[CookieJar.h:836–889](src/include/baselib/httpclient/CookieJar.h#L836)

An existing entry is located before expired entries are removed.

An expired HttpOnly cookie can therefore prevent a non-HTTP API from storing a replacement. An expired entry can also supply its old creation time to a replacement cookie.

Perform expiration under the lock before determining existing-entry identity and applying replacement rules.

## M27 — Automatic decoding can corrupt the semantics of partial responses

**Severity: P2 · Requires a registered decoder**

[ClientSession.h:1816–1822](src/include/baselib/httpclient/ClientSession.h#L1816), [ClientSession.h:1909–1979](src/include/baselib/httpclient/ClientSession.h#L1909)

A 206 response is eligible for normal automatic decoding.

For a content-coded representation, byte ranges refer to the encoded byte sequence. An arbitrary range may therefore be an incomplete coded stream. Even when decoding succeeds, the original Content-Range can cease to describe the returned bytes.

See [RFC 9110 §14.1.2](https://www.rfc-editor.org/rfc/rfc9110.html#section-14.1.2).

Preserve coded partial responses unless a range-aware decoding contract is introduced.

## M28 — Decoder expansion-ratio enforcement rounds down

**Severity: P2 · Requires a registered decoder**

[ContentDecoder.h:389–394](src/include/baselib/httpclient/ContentDecoder.h#L389)

The expansion ratio uses integer division.

With a configured maximum of two and no grace period, five output bytes from two input bytes produce an integer ratio of two. The actual ratio of 2.5 exceeds the configured maximum.

Use an overflow-safe exact comparison, including the remainder. Define the zero-input behavior explicitly.

## M29 — A refused stream can be retried on the same connection

**Severity: P2 · Design discrepancy**

[HttpClientRequestTask.h:1558–1571](src/include/baselib/httpclient/HttpClientRequestTask.h#L1558), [ClientSession.h:1654–1725](src/include/baselib/httpclient/ClientSession.h#L1654), [ConnectionPool.h:1695–1733](src/include/baselib/httpclient/ConnectionPool.h#L1695)

Design §5.4 describes replay on another connection.

A retryable stream failure leaves a healthy connection eligible for immediate reuse. The fresh acquisition carries no exclusion identifying the previous connection.

A peer repeatedly refusing streams on one connection can consequently consume the entire retry budget on that same connection.

This is principally a contract and availability issue. Decide whether another connection is required, and either implement that rule or correct the design and test the intended same-connection behavior.

---

# 6. HTTP/1.1, compatibility facade, proxy and command-line findings

## M30 — The HTTP/1.1 driver's configurable header limit can exceed its fixed read capacity

**Severity: P2**

[Http1ConnectionTask.h:150–169](src/include/baselib/httpclient/Http1ConnectionTask.h#L150), [Http1ConnectionTask.h:332](src/include/baselib/httpclient/Http1ConnectionTask.h#L332), [Http1ConnectionTask.h:1251–1265](src/include/baselib/httpclient/Http1ConnectionTask.h#L1251)

The read buffer is sized using the default maximum header size. The parser receives the caller's configured maximum.

Increasing the configured limit can therefore still leave a valid individual field line impossible to parse, because the driver cannot present enough unconsumed bytes at once.

Derive the necessary buffer capacity from the effective configuration, or explicitly expose and enforce a separate maximum field-line size.

## M31 — Secure-mode redirect exception information remains unredacted

**Severity: P2**

[SimpleHttp2Task.h:683–710](src/include/baselib/httpclient/SimpleHttp2Task.h#L683), [SimpleHttpTask.h:933–953](src/include/baselib/http/SimpleHttpTask.h#L933)

Secure mode redacts the primary URL, request details and selected response headers. Both implementations can still attach an unredacted redirect URL to the exception through `errinfo_http_redirect_url`.

The new facade takes the URL directly from Location when available.

An exception diagnostic can consequently retain information that secure mode otherwise removes.

Redact or omit this exception field in secure mode, and test the complete diagnostic representation.

## M32 — Host and path construction accepts more than a hostname

**Severity: P2**

[SimpleHttp2Task.h:507–548](src/include/baselib/httpclient/SimpleHttp2Task.h#L507), [HttpClient.h:288–333](src/local/apps/bl-tool/commands/HttpClient.h#L288)

Both implementations concatenate a supplied host, port and path into a URI string and parse the result.

General URI delimiters in the host argument can change the interpretation of the assembled URI. Already-bracketed IPv6 input can also be bracketed again.

The caller supplies a hostname, so validate it as a hostname component and construct the URI structurally. Verify that the resulting authority is the requested authority.

## M33 — The CONNECT tunnel reader mishandles informational responses

**Severity: P2**

[TcpTunnelStage.h:705–771](src/include/baselib/tasks/TcpTunnelStage.h#L705), [TcpTunnelStage.h:807–859](src/include/baselib/tasks/TcpTunnelStage.h#L807)

The CONNECT negotiation treats the first complete header section as the final response and requires it to be successful.

An informational response preceding a successful CONNECT therefore fails negotiation.

The general HTTP/1.1 client already handles informational responses. [RFC 9110 §15.2](https://www.rfc-editor.org/rfc/rfc9110.html#section-15.2) requires clients to parse them.

Support a bounded number and aggregate size of interim CONNECT responses.

## M34 — Command-line header overrides are case-sensitive

**Severity: P2**

[HttpClient.h:716–764](src/local/apps/bl-tool/commands/HttpClient.h#L716), [HttpRequest.h:124–143](src/local/apps/bl-tool/commands/HttpRequest.h#L124)

The command builds a case-sensitive map, then assigns special options using canonical header spellings.

A caller-supplied differently cased User-Agent, Cookie or Content-Type can survive alongside the option-generated field.

The eventual result depends on whether a profile is installed and how its first-value selection behaves.

Additionally, a nonempty input file unconditionally replaces an explicitly supplied canonical Content-Type with plain text.

Apply overrides through case-insensitive header operations and establish explicit precedence.

## M35 — The legacy HTTP client fails valid responses with empty header sections

**Severity: P2**

[SimpleHttpTask.h:689–745](src/include/baselib/http/SimpleHttpTask.h#L689)

The status-line reader consumes the status line and its CRLF.

The following read searches for `CRLF CRLF`.

For a valid response containing no header fields, the remaining empty header section contains only a single CRLF. The reader can consequently wait for additional bytes, fail at EOF, or mistake a sequence in the body for the header terminator.

Handle an immediate blank line after the status separately, or migrate this parsing path to the shared codec.

## M36 — Legacy response framing still admits conflicting or unsupported interpretations

**Severity: P2**

[SimpleHttpTask.h:765–818](src/include/baselib/http/SimpleHttpTask.h#L765), [SimpleHttpResponseRules.h:155–173](src/include/baselib/http/SimpleHttpResponseRules.h#L155)

The old client folds headers into a first-value-wins map before deciding framing.

Consequently:

- Conflicting repeated Content-Length values can lose their disagreement.
- Malformed field lines can be skipped.
- Transfer-Encoding is not handled by a corresponding framing decision.
- An informational response is treated as the final status.

The strict decimal parser is useful, but it operates after significant framing information has already been discarded.

Validate framing before performing compatibility conversion.

## M37 — The legacy client uses EOF as its completion rule even when message semantics say otherwise

**Severity: P2**

[SimpleHttpTask.h:807–886](src/include/baselib/http/SimpleHttpTask.h#L807)

The client continues reading until an ending is received, including when the complete declared body has already arrived.

HEAD and 304 responses can legitimately describe a representation length while carrying no body. The existing comparison can report those as truncated.

The legacy task can also wait unnecessarily for a peer to close a fully received message.

Use a method- and status-aware framing decision consistent with [RFC 9112 §6.3](https://www.rfc-editor.org/rfc/rfc9112.html#section-6.3).

## M38 — Legacy HTTP request serialization bypasses the newer request validation

**Severity: P2**

[SimpleHttpTask.h:638–681](src/include/baselib/http/SimpleHttpTask.h#L638)

The legacy serializer emits the method, path, request headers and built-in fields directly.

It can produce duplicate Host, User-Agent, Connection or Content-Length fields when the caller supplies them. The generated Host also omits the nondefault destination port.

The newer `RequestFields` and `HeaderList` protections do not reach this implementation.

Introduce the shared validation and framing rules while retaining the legacy client's externally visible response behavior.

---

# 7. HTTP server and messaging gateway

## M39 — The server accepts HTTP/1.1 requests without a valid Host

**Severity: P2**

[ParserHelpers.h:217–290](src/include/baselib/httpserver/detail/ParserHelpers.h#L217), [Parser.h:156–245](src/include/baselib/httpserver/Parser.h#L156)

The request-line parser validates the HTTP version, then discards it. The subsequent header processing cannot enforce the different Host requirements of HTTP/1.0 and HTTP/1.1.

A missing or malformed Host is therefore accepted on HTTP/1.1.

The request-target validator also uses the general header-value validator, which permits horizontal tabs.

Preserve the version, validate the request-target according to its form and enforce [RFC 9112 §3.2](https://www.rfc-editor.org/rfc/rfc9112.html#section-3.2).

## M40 — The server's request Content-Length parser is more permissive than its client counterpart

**Severity: P2**

[Parser.h:220–245](src/include/baselib/httpserver/Parser.h#L220), [ParserHelpers.h:354–364](src/include/baselib/httpserver/detail/ParserHelpers.h#L354)

The server uses general-purpose `lexical_cast<std::size_t>` for request Content-Length.

That permits conversion forms outside the HTTP decimal grammar and introduces locale dependence. Header name folding and whitespace trimming also use general locale-dependent operations.

Reuse the strict ASCII numeric parser and ASCII-only field normalization already available in the HTTP code.

## M41 — Header-size acceptance depends on read fragmentation

**Severity: P2**

[Parser.h:110–145](src/include/baselib/httpserver/Parser.h#L110)

Before the terminating delimiter is complete, the parser compares the entire buffered length against the maximum header size.

Once the delimiter is complete, it compares only the position preceding the four-byte delimiter.

A request exactly at the configured header limit can therefore be accepted when delivered together and rejected when the delimiter arrives in fragments.

The aggregate request bound has the related omission of the delimiter length.

Define precisely which bytes count against each bound and apply that definition consistently across all input splits.

## M42 — The server generates bodies and Content-Length for responses that forbid them

**Severity: P2**

[Response.h:57–86](src/include/baselib/httpserver/Response.h#L57), [Response.h:206–235](src/include/baselib/httpserver/Response.h#L206), [HttpServer.h:659–665](src/include/baselib/httpserver/HttpServer.h#L659)

Response construction always generates Content-Length and appends nonempty content.

The serializer has no knowledge of the request method.

This permits:

- Response content on HEAD.
- Response content and Content-Length on 204.
- Response content on 304.
- Content on 205 and informational responses.

A valid HEAD or 304 Content-Length also needs to describe the appropriate representation.

Introduce a response serialization policy based on both request method and response status.

## M43 — Backend response construction exceptions can terminate the HTTP exchange without a response

**Severity: P2**

[HttpServer.h:625–665](src/include/baselib/httpserver/HttpServer.h#L625), [HttpServerBackendMessagingBridge.h:1058–1089](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L1058)

The server provides an error-response path for a processing task that finishes with an exception.

A synchronous failure of `getProcessingTask()` or `getResponse()` occurs outside that path.

For example, inconsistent Content-Type metadata can throw while retrieving a backend response. The continuation can fail without sending a controlled HTTP error.

Construct and validate the response before transferring stream ownership, with explicit handling for synchronous backend failures.

## M44 — The gateway accepts requests that cannot fit into its messaging block

**Severity: P2**

[Parser.h:296–297](src/include/baselib/httpserver/Parser.h#L296), [HttpServerBackendMessagingBridge.h:785–790](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L785), [HttpServerBackendMessagingBridge.h:903–917](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L903), [DataBlock.h:435–454](src/include/baselib/data/DataBlock.h#L435)

The server accepts bodies up to 1 MiB.

The default messaging block capacity is also 1 MiB. The gateway writes the body and then appends serialized broker and HTTP metadata.

A maximum-size body cannot fit together with any nonempty metadata. Smaller requests can also fail depending on header and metadata size.

The backend response path has the analogous payload-plus-metadata constraint at [BaseRestServerProcessingContext.h:381–386](src/include/baselib/rest/BaseRestServerProcessingContext.h#L381).

Calculate or reserve the combined capacity before writing, or reject an oversized request with the appropriate HTTP status before dispatch.

## M45 — The gateway's maximum-in-flight limit does not cover normal request registration

**Severity: P2**

[HttpServerBackendMessagingBridge.h:93–98](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L93), [HttpServerBackendMessagingBridge.h:398–422](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L398), [HttpServerBackendMessagingBridge.h:566–595](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L566)

The documented maximum is 16,384 tracked requests.

The bound is checked when an incoming completion would create an entry. The normal `registerRequest()` path performs an unconditional insertion.

Consequently, the map can exceed the advertised maximum through legitimate outbound registrations.

Enforce the bound at request admission, with an explicit overload response.

## M46 — Duplicate backend completions can replace an already-delivered result

**Severity: P2**

[HttpServerBackendMessagingBridge.h:376–460](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L376), [HttpServerBackendMessagingBridge.h:631–650](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L631)

The first completion stores the response and moves out the waiting callback.

A second completion arriving before `closeRequest()` can replace the stored response despite the first completion already having notified the task.

The task can therefore be notified about one completion and subsequently retrieve a different result.

A cancellation completion can similarly replace stored data.

Represent pending, completed and consumed states explicitly. Preserve the first terminal result.

## M47 — Early gateway completions do not preserve the complete result

**Severity: P2**

[HttpServerBackendMessagingBridge.h:112–147](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L112), [HttpServerBackendMessagingBridge.h:426–457](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L426), [HttpServerBackendMessagingBridge.h:575–586](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L575)

An early completion stores a response block but does not retain its exception pointer.

Registration subsequently treats an existing entry as a successfully completed wait.

This creates different semantics depending on whether completion occurred before or after registration. Additionally, an early response can be pruned under the shorter unregistered timeout while its corresponding send task is still completing.

Register the conversation before dispatch and record a single terminal result containing both response and exception.

## M48 — The REST backend ignores the configured required content type

**Severity: P2 · Deterministic**

[BaseRestServerProcessingContext.h:249–281](src/include/baselib/rest/BaseRestServerProcessingContext.h#L249)

The implementation checks whether `m_requiredContentType` is nonempty, but compares the received field against the hardcoded JSON content type.

The configured value itself is never used in the comparison.

The current prefix comparison also accepts other media types beginning with `application/json` and rejects legitimate case variations.

Parse the media type independently from its parameters, compare it case-insensitively and use the configured requirement.

## M49 — The echo backend's request validation depends on logging mode and header casing

**Severity: P2 · Example/backend correctness**

[EchoServerProcessingContext.h:157–226](src/include/baselib/examples/echoserver/EchoServerProcessingContext.h#L157)

The HTTP server normalizes header names to lowercase. The echo backend searches its case-sensitive metadata map for `Content-Type`.

That lookup misses the normal lowercase representation.

Furthermore, the check that changes the response status for a content type without a body is inside the `!m_isQuietMode` branch.

Logging configuration should not influence request processing results.

Move validation outside the logging branch and use consistent header lookup.

---

# 8. Additional lower-severity findings

These are narrower than the preceding findings, but worth addressing in the corresponding changesets.

| ID | Finding | Evidence and recommendation |
|---|---|---|
| L01 | HTTP/2 Content-Length rejects every value longer than 18 digits, including harmless leading zeros | [Session.h:3304](src/include/baselib/http2/Session.h#L3304). Use checked accumulation with an explicit numerical bound. |
| L02 | HTTP/1.1 and HTTP/2 do not share a complete header eligibility policy | [Http1Codec.h:960](src/include/baselib/httpclient/Http1Codec.h#L960), [Session.h:3145](src/include/baselib/http2/Session.h#L3145). Centralize shared semantic rules. |
| L03 | HTTP/1.1 obsolete-folding detection stops after the initial field section | [Http1Codec.h:399–473](src/include/baselib/httpclient/Http1Codec.h#L399). Trailer behavior is left to Beast normalization. Document or align the strictness policy. |
| L04 | The general HTTP header bridge provides no per-field way to mark sensitive fields as never-indexed | [HpackDynamicTable.h:195](src/include/baselib/http2/HpackDynamicTable.h#L195), [HpackEncoder.h:417](src/include/baselib/http2/HpackEncoder.h#L417). Consider carrying sensitivity explicitly, consistent with [RFC 7541 §7.1.3](https://www.rfc-editor.org/rfc/rfc7541.html#section-7.1.3). |
| L05 | Caller-provided profile IDs share a namespace with generated registry names and the `#h2-only` marker | [ClientSession.h:456](src/include/baselib/httpclient/ClientSession.h#L456), [ClientSession.h:2566](src/include/baselib/httpclient/ClientSession.h#L2566). The collision is documented but avoidable through structured key fields. |
| L06 | Programmatic header profiles can supply a case-map replacement that changes the actual field name | [Http1Codec.h:1359](src/include/baselib/httpclient/Http1Codec.h#L1359), [BrowserProfiles.h:1557](src/include/baselib/httpclient/impersonation/BrowserProfiles.h#L1557). Apply the loader's case-equivalence check to programmatic profiles. |
| L07 | The fidelity report does not identify ordinary caller overrides of profile defaults | [ClientSession.h:1034](src/include/baselib/httpclient/ClientSession.h#L1034), [FidelityReport.h:1444](src/include/baselib/httpclient/impersonation/FidelityReport.h#L1444). A caller-supplied User-Agent can replace the profile's value while the header layer remains reported as honored. |
| L08 | The fidelity report can describe ALPN as a narrowing when the streaming key actually substitutes a protocol absent from the profile | [ClientSession.h:3050](src/include/baselib/httpclient/ClientSession.h#L3050), [FidelityReport.h:1046–1063](src/include/baselib/httpclient/impersonation/FidelityReport.h#L1046). The knob comparison detects the difference, but the explanatory deviation is incomplete. |
| L09 | The once-per-profile fidelity logging registry grows for the process lifetime | [FidelityReport.h:1697–1773](src/include/baselib/httpclient/impersonation/FidelityReport.h#L1697). Repeated distinct profile IDs across sessions grow the static set without a bound. |
| L10 | A successful CONNECT status does not cause validation of the remaining HTTP header syntax | [TcpTunnelStage.h:705–771](src/include/baselib/tasks/TcpTunnelStage.h#L705). The current minimal parser provides weaker response validation than the main HTTP/1.1 implementation. |
| L11 | A streaming body's reported produced size is silently clamped | [HttpClientRequestTask.h:1494–1509](src/include/baselib/httpclient/HttpClientRequestTask.h#L1494). Reject inconsistent `BodySource` results with a useful contract error. |
| L12 | The request task can initiate an already-deferred source read after a subsequent terminal event in the same batch | [HttpClientRequestTask.h:666–717](src/include/baselib/httpclient/HttpClientRequestTask.h#L666), [1440–1520](src/include/baselib/httpclient/HttpClientRequestTask.h#L1440). Recheck eligibility before executing the deferred source operation. |
| L13 | A nonpositive request timeout can still inherit the pool's request timeout | [ConnectionPool.h:2581–2586](src/include/baselib/httpclient/ConnectionPool.h#L2581), [ClientSession.h:1470](src/include/baselib/httpclient/ClientSession.h#L1470). Make disabled and unspecified timeout semantics unambiguous. |
| L14 | The gateway accepts informational backend status codes as terminal responses | [HttpServerBackendMessagingBridge.h:1031–1055](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L1031). Reject backend statuses that cannot finish the HTTP exchange. |
| L15 | The legacy status-line parser accepts malformed versions and nonstandard status representations | [SimpleHttpTask.h:707–733](src/include/baselib/http/SimpleHttpTask.h#L707). Parse the HTTP version and three-digit status explicitly. |
| L16 | Closed-stream handle allocation and mailbox insertion are separate critical sections | [Http2ConnectionTask.h:3248–3265](src/include/baselib/http2/Http2ConnectionTask.h#L3248). The comment promises allocation in queue order, which concurrent submitters need not observe. Align the comment or combine the operations. |
| L17 | A second execution of a completed request task has no explicit rejection or state reset | [HttpClientRequestTask.h:720](src/include/baselib/httpclient/HttpClientRequestTask.h#L720), [2308](src/include/baselib/httpclient/HttpClientRequestTask.h#L2308). State the single-use contract and reject accidental rescheduling. |
| L18 | The legacy client uses inconsistent Host rendering for IPv6 and nondefault ports | [SimpleHttpTask.h:646](src/include/baselib/http/SimpleHttpTask.h#L646). Share the authority renderer used by the modern client. |

---

# 9. Design-level discrepancies

These affect the reliability of future implementation and review work.

## D01 — The pool's concurrency guarantee is stronger than its accounting model

[Design §5.4](notes/plans/http2-design.md#L962) states that the pool's behavior can under-dispatch but cannot over-dispatch.

H01 demonstrates why that conclusion is unsound.

The design should define three separate quantities:

- Requests reserved by the pool.
- Streams installed by the driver.
- The peer's current concurrency limit.

The admission rule must hold for all possible differences between the first two quantities.

## D02 — Some resource bounds describe the wrong lifetime

[Design §5.3](notes/plans/http2-design.md#L931) describes backpressure as an end-to-end guarantee.

The HTTP/2 session refunds outstanding connection credit when a stream closes, even if response bytes remain queued above the driver. HTTP/1.1 has no equivalent transport-level consumer backpressure.

The outstanding response-body cap provides an important protection, but the flow-control window does not independently bound all retained response data.

The design should describe wire credit, queued payload, allocated block capacity and completed-stream retention separately.

## D03 — The decoded header-list limit has two different definitions

[Design §4.2](notes/plans/http2-design.md#L717) and [§4.6](notes/plans/http2-design.md#L813) describe the larger of the configured bound and the advertised header-list size.

[Session.h:1387–1409](src/include/baselib/http2/Session.h#L1387) applies that rule initially. [Session.h:2874–2883](src/include/baselib/http2/Session.h#L2874) replaces it with the exact advertised value after acknowledgement.

The implementation explicitly documents its behavior. The design should describe both phases.

## D04 — ORIGIN frame support is claimed but absent

[Design §4.7](notes/plans/http2-design.md#L826) states that ORIGIN frames are parsed and recorded.

The current HTTP/2 implementation has no corresponding ORIGIN frame handling.

Connection coalescing is deliberately disabled, so this is primarily a documentation discrepancy.

## D05 — Retry terminology remains inconsistent

The design uses both retries and attempts when discussing the default value of three.

The implementation permits the initial attempt plus three retries. Establishment and dispatched attempts also have separate budgets.

[ConnectionPool.h:238–256](src/include/baselib/httpclient/ConnectionPool.h#L238) correctly documents the resulting maximum of 16 establishments for one hop under the combined budgets.

That explanation should be authoritative throughout the design.

## D06 — Profile validation is described more broadly than implemented

The profile loader has extensive validation. Direct programmatic configuration exposes several of the same structures without those checks.

The design should explicitly define whether validation is an invariant of the profile value, the JSON representation, profile installation or connection construction.

I recommend installation as the final authoritative boundary.

## D07 — Fidelity reporting combines measured facts and assumptions

The distinction between `ReadBack` and `Rule` is a good design decision.

However, a rule-based `Honored` result is currently possible even when individual caller fields, protocol filtering or profile defaults alter the effective request.

Extend the request facts to record actual overrides and omissions. Keep the existing distinction between observed and inferred behavior.

---

# 10. Previously identified issues and accepted residuals

I reconciled the findings against the earlier remediation records. Several important previous findings have been addressed correctly.

## 10.1 Corrections that should remain closed

| Earlier issue | Current assessment |
|---|---|
| TLS truncation completing a close-delimited HTTP/1.1 body successfully | Corrected in the reviewed implementation |
| Concurrent startup of the initial HTTP/1.1 TLS read and write | Corrected through strand startup |
| Unbounded aggregate informational-response accumulation | Aggregate limits present |
| SETTINGS acknowledgements overtaking previously encoded header blocks | Ordered acknowledgement handling present |
| Control-frame accounting excluding queued SETTINGS acknowledgements | Accounting includes them |
| HEAD method comparison accepting case variants | Corrected |
| Replaying previously delivered sink bytes | Delivery accounting and sink-failure guards present |
| Replaying response-cap failures | Own-failure discrimination present |
| Known HTTP/1.1 sessions spending a preface-rider retry | Corrected for known protocol selection |
| Cross-scheme redirect handling | Explicitly restricted by session transport |
| Caller Host disagreement with request URL | Shared validation present, subject to M22 |
| HPACK cumulative insertion accounting | Implemented |
| Automatic receive-window threshold adjustment | Implemented, with H08 remaining |
| Nondefault unprofiled HTTP/2 receive windows | Implemented by CS-21 |

I would not reopen these wholesale. Regression cases should target the narrower remaining behaviors identified above.

## 10.2 Explicitly accepted limitations that remain relevant

The following are existing decisions or documented residuals. They are separate from the newly identified defects.

| Area | Remaining behavior |
|---|---|
| BodySource readiness | An empty, non-final synchronous read can stall without subsequent connection activity |
| BodySink readiness | A sink returning zero has no independent readiness notification |
| BodySink failure | Failure need not produce a terminal sink callback |
| HTTP/1.1 backpressure | Reads continue independently of sink consumption, subject to the outstanding-data cap |
| Continuation lock scope | Decoder and rewind work can execute under wrapper and scheduling locks |
| Pool disposal | The documented admission-versus-disposal window remains |
| TLS cancellation | Previously documented composed-operation cancellation residuals remain |
| Exceptional operation accounting | The surviving exceptional teardown qualifications still apply |
| HPACK inbound shrink | H11 retains the chosen leniency |
| Dropped encoded header blocks | H10's broader standalone-session hazard remains relevant if additional submission paths are exposed |
| TLS fallback | An offered HTTP/2 connection selecting HTTP/1.1 can consume a retry |
| Retry budgets | Establishment and dispatched budgets can multiply |
| Two-stream peers | Conservative initial admission can serialize the first long-lived request |
| Address selection | A black-holed first address can consume the establishment budget |
| Cookie public suffix policy | No public suffix list is installed |
| Secure-cookie replacement | The design follows its selected RFC 6265 behavior |
| Streaming redirects | A request with a BodySink does not follow redirects |
| Cross-scheme redirects | A session is restricted to its transport scheme |
| Content decoding | A decoder interface exists, but no production decoder ships |
| HTTP/2 coalescing | Explicitly unsupported |
| HTTP/2 server | Outside the production client implementation's scope |
| Impersonation | Approximation limits, unsupported TLS extensions and negotiated differences remain documented |
| Compatibility expected statuses | Retained for source compatibility, with the facade's documented logging behavior |

The [final traceability record](notes/plans/issues/l8-s8-3-traceability-record.md#L231) also records the remaining platform-specific verification state. The maintainer's external fingerprint verification has already been completed.

---

# 11. Test coverage assessment

The existing test suite is unusually extensive. Its main remaining blind spot is the **ordering of events across layers**.

Many tests verify each state independently, while the defects occur during transitions between those states.

For example:

- A pool test publishes a changed capacity but assumes the previous reservation is already represented in the driver.
- A flow-control test opens a stream before SETTINGS acknowledgement but consumes its bytes afterward.
- A cancellation test checks that HEADERS precede RST_STREAM without checking how much canceled application data was transmitted.
- A timeout test verifies cancellation without retaining a previously successful timer completion.
- A header validation test checks the driver directly without passing through profile merging.

These cases explain how substantial existing coverage can coexist with the findings above.

## Recommended deterministic regression inventory

| Test group | Cases to add | Findings |
|---|---|---|
| Pool concurrency | Delayed submission, SETTINGS arrival, limit reduction to zero, limit increase during sustained traffic | H01, M08 |
| Pool ownership | Factory returns after expiry, factory failure with live sibling, canceled waiter retained | M02, M05, M06 |
| Pool demand | One busy HTTP/1.1 connection and one waiter, total capacity occupied by idle unrelated keys | M03, M04 |
| Command mailbox | Exception in a detached batch with trailing submissions, failed post after state installation | H02, M10 |
| Cancellation | Buffered POST canceled before production, cancellation behind a stalled write | H03, M20 |
| Deadline generations | Queued successful expiry followed by cancellation or rearming, delayed initial scheduling | H04, M01 |
| Flow control | Consumption before SETTINGS acknowledgement, zero and negative adjusted windows | H08 |
| HPACK | Small local initial capacity followed by an intermediate peer reduction | M12 |
| Request headers | Repeated fields overridden by profiles, duplicate Host, cross-origin programmatic defaults | H05, M22 |
| Origin identity | IPvFuture versus registered name across every relevant component | H06 |
| Protocol semantics | Invalid statuses, 205 content, response TE, forbidden trailers, unsupported CONNECT | M13–M16 |
| Streaming upload | Declared length shorter and longer than source, inconsistent source results | M17, L11 |
| Cookies | Expired replacement, reordered dates, excessively long numeric components, cap reduction | M24–M26 |
| Decoders | Fractional ratio excess and coded partial-content responses | M27, M28 |
| Locale | Synthetic numeric grouping and custom character classification | M23, M40 |
| Legacy client | Empty headers, informational responses, conflicting lengths, HEAD and 304 | M35–M38 |
| HTTP server | Every delimiter split near the header bound, missing Host, no-content response serialization | M39–M42 |
| Gateway | Metadata plus maximum body, registration cap, duplicate and early completions, invalid response metadata | H07, M43–M48 |
| Fidelity | Caller overrides, header-layer replacement, streaming ALPN substitution | L07, L08 |

These are suitable for deterministic unit tests using existing stub factories, synthetic session frame sequences, fake connections and in-process test backends. They do not generally require statistical repetition or heavyweight integration gates to establish the defect.

---

# 12. Recommended remediation order

I would organize remediation into the following independently reviewable changesets, in this order.

| Order | Changeset | Why first |
|---:|---|---|
| 1 | Connection admission and reservation ownership | H01 and H02 can invalidate the pool's fundamental correctness guarantees |
| 2 | Cancellation and timer generations | Prevents incorrect execution, false timeouts and requests that retain resources after failure |
| 3 | Origin identity and outgoing header construction | Establishes consistent routing, credential handling and request framing |
| 4 | HTTP/2 flow control, HPACK and session invariants | Corrects protocol progress and interoperability problems |
| 5 | Pool demand, expiry, factory lifecycle and retry accounting | Addresses availability and unnecessary connection creation |
| 6 | Shared HTTP semantics, locale-independent conversion and response validation | Eliminates divergent behavior across the two protocols |
| 7 | Cookies and decoder contracts | Corrects stateful behavior and prepares the decoder interface for real implementations |
| 8 | Existing HTTP client and server | Resolves legacy interoperability and response-generation issues |
| 9 | Gateway and REST processing | Restores consistent request tracking, metadata handling and capacity enforcement |
| 10 | Profile fidelity, CLI behavior and design reconciliation | Aligns diagnostics and documented guarantees with verified behavior |

Changes affecting the generic task framework or TLS transport deserve their own review and platform validation because their reach extends beyond HTTP. The HTTP-specific corrections should remain independently reviewable.

---

# 13. Final assessment

The most important conclusion is that the remaining problems are concentrated in four architectural boundaries:

1. **Reservation versus actual stream ownership.** The pool and driver have different views of outstanding work.
2. **Cancellation versus irreversible transmission.** The implementation needs a more precise definition of when a request becomes committed.
3. **Asynchronous completion versus current logical state.** Timer callbacks, deferred actions and command batches require explicit lifetime and validity accounting.
4. **Validation versus subsequent transformation.** A value validated at one layer can be discarded, restored or reinterpreted later.

Correcting those boundaries will address multiple findings together and reduce the likelihood of further residual defects.

I would retain the overall architecture. I would **not** recommend replacing the HTTP/2 engine, the task framework or the connection-pool design wholesale.

I also would not sign off the implementation as fully reviewed and defect-free yet.

This review is intended to establish a comprehensive baseline of the issues identifiable through static inspection of this revision. I cannot honestly guarantee that a subsequent independent review will discover no additional pre-existing issue, particularly in concurrent C++ code without execution or formal verification. The concurrency cases above remain source-derived findings requiring targeted confirmation.

**No repository files were modified. No builds, tests or heavy gates were run.** All findings are reported together here against the same committed revision.
