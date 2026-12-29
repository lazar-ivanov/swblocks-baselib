# Comprehensive review of the HTTP/2 implementation plan

**Verdict — Changes required before implementation.**

I reviewed [the implementation plan](notes/plans/http2-full-review-implementation-plan.md) against the [consolidated review record](notes/plans/issues/http2-full-review-2026-12-27-record.md), Astra’s original review, the implementation at `0c33900`, the existing tests, fixtures, and repository development rules.

The plan has good coverage and a sensible overall structure. However, several work orders contain instructions that would produce incorrect implementations, leave parts of the original findings unresolved, or make their prescribed tests fail for unrelated reasons.

I would **not hand the current version to a medium-reasoning agent for autonomous execution**. A high-reasoning agent would still need to independently redesign several parts.

| Severity | Findings |
|---|---:|
| Blocking | 8 |
| High | 13 |
| Medium | 15 |
| Low | 6 |
| **Total** | **42** |

The findings below are consolidated into one review. Related problems in the same implementation area are grouped together.

---

# 1. Blocking findings

## B01 — CS-23 cannot be implemented using the prescribed fixture

[Plan lines 215–269](notes/plans/http2-full-review-implementation-plan.md#L215)

The existing TLS wire peer does not support the scenarios required by the new profile guard.

In particular, [TlsWirePeer.h](src/utests/include/utests/baselib/TlsWirePeer.h#L555) currently:

- Automatically answers every completed HTTP/2 request with a 200 response.
- Cannot selectively return a 303 response over HTTP/2.
- Cannot selectively leave an HTTP/2 request unanswered.
- Reads HTTP/1.1 until it encounters the header terminator, retaining any body bytes received in the same read.
- Does not drain the HTTP/1.1 request body before reading the next request.
- Does not record the TLS termination classification required by the cancellation case.

Consequently, the proposed HTTP/1.1 sequence can produce timing-dependent golden files, and the redirect and cancellation scenarios cannot be exercised as specified.

There is a second problem with the instruction to move the existing vector helpers unchanged.

In [TestProfileVectors.h](src/utests/utf_baselib_h2profiles5/TestProfileVectors.h):

- `http11FieldLines()` at line 345 recognizes only `GET`.
- `http2FieldLines()` at line 309 assumes exactly one matching path.
- `firstHeadersLines()` at line 491 examines only the first HEADERS frame.
- Its verification at line 628 uses the first decoded block.
- `requireVectors()` at line 1396 directly invokes the old vector builder, browser-recording reader and comparison machinery.

These cannot simply be moved and reused for the new scenarios.

**Required correction**

Make the fixture extension an explicit first step of CS-23, with ownership of the relevant shared test utilities. Specify:

1. A per-request scripted response mechanism supporting 200, 303 and silence on both protocols.
2. Correct HTTP/1.1 framing, body consumption and preservation of excess bytes.
3. A request-received barrier independent of a response-sent barrier.
4. TLS close classification.
5. Per-request HTTP/2 block inspection with a persistent HPACK decoder.
6. Explicit recording of DATA frames and their `END_STREAM` flags.
7. Unique request identities, redirect configuration and connection-reuse expectations.
8. A deterministic treatment of unrelated SETTINGS and PING acknowledgements.

Separate genuinely reusable comparison helpers from the existing recording-specific functions.

This is the first blocking issue because all subsequent browser-fidelity assurances depend on this guard.

---

## B02 — CS-24 still permits a cancelled request to be sent

[Plan lines 292–354](notes/plans/http2-full-review-implementation-plan.md#L292)

The proposed waiting table addresses the original cancellation defect in several common execution orders. It does not establish the synchronization guarantee that finding 22 requires.

Consider this execution:

1. The strand calls `takeCommands()` and removes a submit from the mailbox.
2. Another thread posts a cancellation.
3. The strand applies the previously collected submit.
4. `pumpWrites()` calls `openWaitingStreams()`.
5. The request is encoded and written.
6. The cancellation is processed during the next mailbox drain.

The cancellation reached the driver before encoding, yet the server receives the request.

The relevant code is [Http2ConnectionTask.h:560–675](src/include/baselib/http2/Http2ConnectionTask.h#L560) and [1933–1975](src/include/baselib/http2/Http2ConnectionTask.h#L1933). There are also calls to `pumpWrites()` from timer handlers at lines 2267 and 2338, without an immediately preceding `applyCommands()`.

**Required correction**

Define an explicit synchronization point at which a request becomes committed to a write.

A waiting cancellation and commitment to the write must be ordered by the same synchronization mechanism. An additional unsynchronized mailbox check leaves another race window.

The plan should specify:

- How cancellation becomes visible before commitment.
- Which lock or state transition orders the two operations.
- That HPACK processing and sink callbacks occur outside the mailbox lock.
- Which outcome applies when cancellation loses the race with commitment.
- How every route into `pumpWrites()` observes the same rule.

Add a deterministic test that pauses the strand immediately after the mailbox swap, posts the cancellation, and then resumes it.

This issue directly affects one of the two original High findings.

---

## B03 — CS-24 treats potentially destructive engine failures as malformed requests

[Plan lines 314–347](notes/plans/http2-full-review-implementation-plan.md#L314)

The pseudocode instructs the implementer to catch a `submitRequest()` exception, answer `invalid_argument`, and continue opening other requests.

That is unsafe for the complete set of exceptions the engine can produce.

[Session.h:1002–1054](src/include/baselib/http2/Session.h#L1002) performs several operations after request validation:

- Opens a stream in the registry.
- Creates its stream context.
- Encodes the header block.
- Queues its frames.
- Advances the stream state.

[Session.h:3929–4002](src/include/baselib/http2/Session.h#L3929) commits HPACK encoding before all frame construction and queueing operations have completed.

An exception after those mutations can leave an orphan stream, inconsistent accounting, or an encoder state that the peer has never received.

The driver must not assume that every exception leaves the session reusable.

**Required correction**

Separate failures into two categories:

- Deterministic request-validation failures before engine mutation. Fail that request without retrying.
- Failures during or after engine mutation. Terminate the connection and resolve every affected request according to its actual write state.

Also specify exception safety for insertion into `m_streams`, `m_waiting` and `m_handles`. Each accepted submission must retain an owner responsible for delivering its terminal callback.

Add fault-injection coverage at the different mutation boundaries.

---

## B04 — CS-25 turns bounded retention of cancelled requests into indefinite retention

[Plan lines 456–464](notes/plans/http2-full-review-implementation-plan.md#L456)

Finding 30 and N18 interact in a way the plan overlooks.

The consolidated record explicitly accepts that a cancelled pool waiter can remain queued until its deadline, currently up to 30 minutes. It identifies accumulated cancelled waiters as the condition for revisiting that decision.

CS-25 removes the deadline entirely for requests with no timeout.

The acquisition callback in [HttpClientRequestTask.h:834–859](src/include/baselib/httpclient/HttpClientRequestTask.h#L834) retains a reference to the request task. The task retains the pool, and the pool retains the waiter and its request.

With a connection that never becomes dispatchable, cancellation can now retain the request, body and callback indefinitely. A peer advertising zero concurrent streams is one straightforward example.

**Required correction**

Introduce cancellation of a pending acquisition, with an explicit race contract between withdrawal and dispatch.

The test must demonstrate that:

- A no-timeout request can wait indefinitely while genuinely active.
- Cancelling it removes its waiter and releases its body.
- Concurrent cancellation and dispatch produce exactly one terminal outcome.
- A slot already assigned is returned exactly once.
- No implementation-imposed timeout silently replaces the caller's no-timeout policy.

This changes the premise of the previous deferral. The record and plan need to reconcile that decision explicitly.

---

## B05 — CS-28 can leave a Safari connection permanently unable to serve requests

[Plan lines 692–724](notes/plans/http2-full-review-implementation-plan.md#L692)

The `NoPing` branch publishes `Draining`, fails waiting requests and leaves `m_isSuspect` set.

However, [Http2ConnectionTask.h:720–728](src/include/baselib/http2/Http2ConnectionTask.h#L720) shows that `canOpenStream()` does not check the published connection state. It checks the engine, the internal closing flag and the task's closing state.

Publishing `Draining` alone therefore does not guarantee that a previously reserved or delayed submission is rejected.

A request can enter the waiting table after the sweep. `openWaitingStreams()` then refuses to process it because `m_isSuspect` is set. Under `NoPing`, no acknowledgement will ever clear that flag.

The plan also leaves the transition to graceful close ambiguous when the last active stream ends during the reset itself.

**Required correction**

Specify a real internal draining transition that:

- Prevents subsequent admission.
- Handles submissions already in the mailbox.
- Resolves all waiting requests as retryable.
- Preserves existing open requests until their normal end or the applicable drain deadline.
- Closes immediately when the table becomes empty.
- Permits the pool to establish a replacement.

Add tests for a delayed reservation, a stream arriving during the transition, and the last active stream being the one that timed out.

---

## B06 — CS-31's single-execution and timeout design misses lifecycle paths

[Plan lines 908–942](notes/plans/http2-full-review-implementation-plan.md#L908)

There are three connected problems.

**First, the wrapper lock can deadlock.**

`ForwarderTaskBaseT::scheduleNothrow()` calls `getTargetTask()`, which acquires the wrapper lock.

See [TaskBase.h:389–397](src/include/baselib/tasks/TaskBase.h#L389) and [444–453](src/include/baselib/tasks/TaskBase.h#L444).

Holding that lock while calling the base implementation would acquire it twice.

**Second, the single-use flag misses a pre-cancelled first execution.**

[TaskBase.h:1243–1255](src/include/baselib/tasks/TaskBase.h#L1243) can complete a cancelled task without calling `scheduleTask()` at all. The proposed flag would never be set on that path.

A second scheduling could then execute the request.

**Third, the first hop still receives its entire original timeout.**

The wrapper establishes an absolute deadline at scheduling, but [HttpClientRequestTask.h:826–832](src/include/baselib/httpclient/HttpClientRequestTask.h#L826) arms the timer later, when the `Start` event is processed.

A delayed mailbox drain can therefore extend the first hop beyond the advertised total budget.

**Required correction**

Define the lifecycle at the actual scheduling boundary, covering pre-cancellation, scheduling failure, successful completion, failed completion and continuation failure.

Release the wrapper lock before forwarding the schedule call.

Pass an absolute deadline or recompute the remaining duration when the hop actually starts. Never convert an expired positive budget into zero, since zero disables the timeout.

Add tests for pre-cancelled rescheduling, a delayed first drain, exceptions during continuation and rescheduling after each terminal path.

---

## B07 — CS-33 introduces disclosure of peer-supplied diagnostic data

[Plan lines 1093–1126](notes/plans/http2-full-review-implementation-plan.md#L1093), [CS-37 lines 1463–1465](notes/plans/http2-full-review-implementation-plan.md#L1463)

The plan instructs `bl-tool` to include GOAWAY debug data in `causeOf()`, while its own traps prohibit putting that data in an exception message or log.

[HttpClient.h:898–904](src/local/apps/bl-tool/commands/HttpClient.h#L898) incorporates `causeOf()` into a new user-facing exception.

Additionally, diagnostic rendering in [ErrorHandling.h:519–545](src/include/baselib/core/ErrorHandling.h#L519) traverses nested exceptions.

Replacing control characters does not remove credentials, identifiers or other sensitive content.

There is also an unsafe intermediate state. CS-33 introduces the attached data, while CS-37 adds secure-mode filtering several change-sets later.

[RFC 9113 §6.8](https://www.rfc-editor.org/rfc/rfc9113.html#section-6.8) specifically warns that GOAWAY diagnostic data may be sensitive and requires safeguards when it is logged or stored.

**Required correction**

Keep debug data out of ordinary CLI errors and logs. Make any deliberate diagnostic exposure explicit and controlled.

Implement secure-mode protection in the same change-set that introduces the data. Test the entire exception chain, user-facing CLI text, diagnostic rendering and captured logs, using a unique sentinel in the peer's debug data.

---

## B08 — CS-40 checks the gateway capacity after sending the request

[Plan lines 1696–1715](notes/plans/http2-full-review-implementation-plan.md#L1696)

The proposed admission limit is applied in `registerRequest()`.

The existing execution order in [HttpServerBackendMessagingBridge.h:221–245](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L221) and [936–974](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L936) is:

1. Prepare the message.
2. Send it to the backend.
3. Register for the response.

Checking the capacity at step 3 can return a 503 after the backend has already received and acted on the request.

A caller could retry an operation that was already performed.

The new `isCompleted` flag also needs to account for early replies, expiration, cancellation, `Info::swap()`, and the distinction between completion and retrieval through `closeRequest()`.

**Required correction**

Reserve gateway capacity before dispatching the message. Define the reservation lifecycle through preparation failure, send failure, registration, early reply, cancellation, expiration, retrieval and disposal.

Prove that a rejected request never reaches the backend, and that every successful reservation is released exactly once.

---

# 2. High-severity findings

## H01 — CS-24's tests do not prove the original cancellation requirement

[Plan lines 373–388](notes/plans/http2-full-review-implementation-plan.md#L373)

The stalled-write test checks the driver's recorded writes while the first write remains stalled. This proves very little about what will happen when that write is released.

`HalfClosingPeer` in [TestHttp2DriverWriteBarrier.h:383–409](src/utests/utf_baselib_h2client6/TestHttp2DriverWriteBarrier.h#L383) does not read the request stream.

The original review requires the cancelled requests to remain absent from the server and their pool slots to return before the stall ends.

Add a peer that can release the stall and subsequently record all frames. Assert sink completion, pool slot return, absence of cancelled HEADERS and DATA after release, and successful reuse by another request.

Cover the original timeout path through the real request task as well as direct driver cancellation.

## H02 — CS-24's upload queue needs a complete end-of-body contract

[Plan lines 307–310 and 341–343](notes/plans/http2-full-review-implementation-plan.md#L307)

The instruction that `pumpBody()` remains otherwise unchanged is insufficient.

[Http2ConnectionTask.h:995–1025](src/include/baselib/http2/Http2ConnectionTask.h#L995) determines `isLast` by comparing the consumed amount with the entire remaining string.

With a deque, consuming the first block does not necessarily consume the upload.

Specify the handling of:

- Multiple queued blocks.
- Nonzero `offset1()`.
- Partial consumption.
- Empty final blocks.
- An empty terminal indication following previously queued data.
- Flow-control exhaustion at a block boundary.
- The lifetime and immutability of shared caller-owned blocks.

The pointer-identity test proposed in the plan cannot establish correct wire behavior. Add exact DATA-content and `END_STREAM` assertions.

## H03 — CS-24's command recovery and terminal handling are incomplete

[Plan lines 333–352](notes/plans/http2-full-review-implementation-plan.md#L333)

The recovery path reinserts commands into a deque while already handling an exception. Reinsertion can itself allocate and throw.

The plan also omits:

- Rearming idle handling when the last waiting request fails validation.
- Setting `isResponseEnded` on the trailer branch that returns early at [Http2ConnectionTask.h:1481–1485](src/include/baselib/http2/Http2ConnectionTask.h#L1481).
- A precise distinction between peer termination, local cancellation, connection protocol failure and unrelated internal failure.
- Coverage of empty final DATA, trailers and completed header-only responses.

Specify a non-losing cleanup path for the unprocessed batch and a terminal-outcome table. Include exactly-once callback assertions.

## H04 — CS-25's unknown-limit sentinel fails on 32-bit platforms

[Plan lines 425–445](notes/plans/http2-full-review-implementation-plan.md#L425)

`std::numeric_limits<std::size_t>::max()` is `0xffffffff` on 32-bit platforms.

That is also a legal value of HTTP/2 `SETTINGS_MAX_CONCURRENT_STREAMS`.

The plan would interpret a legitimate peer limit as unknown, reducing usable capacity to one.

Use a separate known flag or a wider representation with a sentinel outside the 32-bit wire range.

Also explicitly cover the pre-session publication path, since the proposed computation precedes the existing early return, and add the interface registration and querying details required by the repository's object model.

## H05 — CS-25 leaves pool eviction and suspect-connection policy underspecified

[Plan lines 449–485](notes/plans/http2-full-review-implementation-plan.md#L449)

Choosing every ready entry with zero held slots as an eviction candidate includes connections that:

- Belong to a key with its own pending waiters.
- Have a temporary zero peer limit.
- Are undergoing a liveness check.
- Are newly ready and have not yet been dispatched against.

The plan also says no second connection may be started during a liveness check, but zero free slots does not enforce that when `maxConnectionsPerKey` exceeds one.

[ConnectionPool.h:1695–1786](src/include/baselib/httpclient/ConnectionPool.h#L1695) treats dispatch eligibility and permission to establish another connection separately.

Define candidate eligibility, priority between keys, handling of a suspect entry, protection against repeated eviction and recreation, and the behavior of connecting entries already carrying a preface reservation.

Add cases with a total cap of one, competing keys and multiple permitted connections per key.

## H06 — CS-25's primary real-driver regression is invalid after CS-24

[Plan line 495](notes/plans/http2-full-review-implementation-plan.md#L495)

The plan expects the real peer to observe more than two simultaneous streams before CS-25 is implemented.

CS-24 will already enforce the peer's stream limit in the driver. That wire-level failure should therefore be impossible by the time CS-25 starts.

The test must distinguish pool over-reservation from driver over-transmission.

Use a controlled delay between acquisition and submission, and assert the pool's reservation count, waiting count and actual wire concurrency independently.

Avoid blocking the entire general thread pool when the callbacks needed to demonstrate the result also execute there.

## H07 — CS-26, CS-28 and CS-35 omit required profile-model integration

[Plan lines 525–529](notes/plans/http2-full-review-implementation-plan.md#L525), [682–685](notes/plans/http2-full-review-implementation-plan.md#L682), [1305–1317](notes/plans/http2-full-review-implementation-plan.md#L1305)

The JSON-backed data model in [HttpClientProfiles.h:182–216](src/include/baselib/data/models/HttpClientProfiles.h#L182) requires declarations, property registration and definitions.

The plan does not explicitly own this file until CS-35, although CS-26 and CS-28 already introduce new JSON properties.

There are two additional integration requirements:

- [TestSessionProfileRegistry.h:278](src/utests/utf_baselib_h2profiles2/TestSessionProfileRegistry.h#L278) explicitly checks that `Http2Profile` has nine fields. Updating `canonicalTextOf()` alone cannot satisfy that assertion.
- [FidelityReport.h:1421–1433](src/include/baselib/httpclient/impersonation/FidelityReport.h#L1421) lists HTTP/2 configuration knobs individually. The new policies need corresponding reporting treatment.

Each change-set adding a profile property must own its model, loader, generated data, canonical identity, registry variations, fidelity reporting and default/round-trip tests.

## H08 — CS-26's HPACK changes need transactional and policy-precedence rules

[Plan lines 543–563](notes/plans/http2-full-review-implementation-plan.md#L543)

`m_announcedCapacity` must advance only when encoding successfully commits.

[HpackEncoder.h:177–214](src/include/baselib/http2/HpackEncoder.h#L177) already uses a transaction. Updating the announced value inside `emitSizeUpdate()` can leave it advanced after a later failure rolls back the block.

The plan also needs an explicit precedence table covering:

- An explicitly never-indexed field.
- The general indexing policy.
- The sensitive-field policy.
- CS-35's unindexed pseudo-header policy.
- Exact static-table matches.
- Exact dynamic-table matches.
- Cookie crumbling.

In particular, a required never-indexed representation must take precedence over an existing exact match.

Add rollback and retry tests, table reductions and increases before the next block, and sensitive values already present in the dynamic table.

## H09 — CS-28's silence detection and PING acknowledgement rules are incorrect

[Plan lines 695–716](notes/plans/http2-full-review-implementation-plan.md#L695)

The source record says a check is unnecessary if the connection has received data since the request was sent.

The plan updates `readsSeen` again whenever an event is delivered to that stream. A request that receives response headers and then times out can consequently be classified differently from the recorded decision.

A second issue is that an arbitrary PING acknowledgement clears the outstanding check.

[Session.h:2583–2594](src/include/baselib/http2/Session.h#L2583) already provides the received opaque payload. Compare it with the outstanding probe's payload. [RFC 9113 §6.7](https://www.rfc-editor.org/rfc/rfc9113.html#section-6.7) requires the acknowledgement to carry the identical payload.

Also specify:

- How a waiting request that has never been written is excluded.
- When the send-time read counter is captured.
- How a queued PING behind a stalled write is handled.
- How scheduled keepalive and timeout-triggered checks share their timer.
- How a stale timer completes its counted operation.

Add wrong-payload, unsolicited-ACK, partial-response and concurrent-timeout tests.

## H10 — CS-30's Content-Length and redirect rules are incomplete

[Plan lines 830–860](notes/plans/http2-full-review-implementation-plan.md#L830)

A caller-supplied nonzero length prevents `prepareRequest()` from adding zero to a bodiless POST. The driver subsequently removes that length, leaving the request without the required field.

Repeated caller lengths and conflicting values are also unspecified.

Separately, removing content fields from `m_next.headers()` does not prevent `prepareRequest()` from reintroducing a profile default on the next hop.

The corrected plan should define a normalization table covering method, body kind, caller length count and values, profile placement, and the expected result on each protocol.

For redirects, suppress the applicable content fields after profile merging as well. Test the behavior through multiple redirect hops and retries.

## H11 — CS-32's synthetic status-line repair can suppress real parser errors

[Plan lines 1005–1015](notes/plans/http2-full-review-implementation-plan.md#L1005)

The proposed repair matches any digit following `HTTP/1.` and then clears the backend error after presenting the synthetic line.

That can accidentally swallow invalid-version, invalid-status and header-budget errors.

The pinned [Boost.Beast parser implementation](https://github.com/boostorg/beast/blob/boost-1.90.0/include/boost/beast/http/impl/basic_parser.ipp#L280-L338) also deducts the number of parsed octets from its header budget. The inserted space would consume one extra byte.

Require:

- Recognition of supported versions only.
- Verification of actual backend consumption.
- Clearing only the expected need-more condition.
- Preservation of every genuine parser error.
- Correct accounting for the synthetic byte.
- Whole and fragmented inputs at the exact header limit and one byte either side.

Include malformed versions and statuses in the repaired-line test matrix.

## H12 — CS-33 cannot reliably attribute failures with the proposed event ordering

[Plan lines 1089–1114](notes/plans/http2-full-review-implementation-plan.md#L1089)

[Session.h:1648–1688](src/include/baselib/http2/Session.h#L1648) emits stream closures before the connection error event.

The driver can therefore deliver `onClosed()` before receiving the event containing the connection's reason.

GOAWAY processing follows a different order. A stored connection-wide cause is also insufficient to distinguish a later independent stream reset from a stream ended by an earlier GOAWAY.

Specify the cause category on each affected terminal event, together with the required protocol metadata.

Define precedence for:

- Direct stream reset.
- Malformed response.
- GOAWAY excluding the stream.
- GOAWAY followed by connection close.
- Multiple GOAWAY frames.
- Connection error.
- Locally cancelled stream.
- Successful early response.

The waiting and mailbox submission failure paths also need cause propagation. HTTP/1.1 must clear its stored failure between requests.

## H13 — CS-34 does not achieve the promised validation parity

[Plan lines 1172–1203](notes/plans/http2-full-review-implementation-plan.md#L1172)

The proposed common validators leave out several semantic checks already performed by the loader.

Examples from `BrowserProfiles.h` include:

| Existing check | Source |
|---|---|
| Duplicate idle-stream identifiers | [1061](src/include/baselib/httpclient/impersonation/BrowserProfiles.h#L1061) |
| Priority fields while priority is disabled | [1093](src/include/baselib/httpclient/impersonation/BrowserProfiles.h#L1093) |
| Window update threshold range | [1224](src/include/baselib/httpclient/impersonation/BrowserProfiles.h#L1224) |
| Computed versus literal header semantics | [1396](src/include/baselib/httpclient/impersonation/BrowserProfiles.h#L1396) |
| Connection and TE values | [1418](src/include/baselib/httpclient/impersonation/BrowserProfiles.h#L1418) |
| Content-coding tokens and duplicates | [1623](src/include/baselib/httpclient/impersonation/BrowserProfiles.h#L1623) |
| Language q-values and their prerequisites | [1643](src/include/baselib/httpclient/impersonation/BrowserProfiles.h#L1643) |

P9 deliberately excludes document size limits. It does not justify excluding these semantic constraints.

Add an explicit validation matrix identifying every shared rule, every loader-only rule, and every deliberate exception. Exercise equivalent invalid profiles through all public construction paths.

---

# 3. Medium-severity findings

| ID | Plan section | Finding and required correction |
|---|---|---|
| M01 | [CS-23](notes/plans/http2-full-review-implementation-plan.md#L232) | The guard does not unambiguously specify whether the three request kinds share one connection or have one connection each. Fix the exact request sequence, paths, redirect hops and connection count. HPACK expectations depend on them. |
| M02 | [CS-24](notes/plans/http2-full-review-implementation-plan.md#L369) | The claimed SETTINGS acknowledgement ordering change needs correction. [Session.h:960–975](src/include/baselib/http2/Session.h#L960) already emits queued control frames before header blocks. Describe the actual scheduling difference and verify it with captured output. |
| M03 | [CS-25](notes/plans/http2-full-review-implementation-plan.md#L465) | A factory returning after its establishment deadline can still be scheduled if maintenance has not yet retired the entry. Recheck the deadline and entry ownership when accepting the factory result. Cover disposal and late failure as well. |
| M04 | [CS-26](notes/plans/http2-full-review-implementation-plan.md#L602) | The 10,001-PING test can hit the 64 KiB control queue bound before reaching the intended rate limit. Drain generated acknowledgements or raise the test-only queue limit. Use independent sessions and controlled clock boundaries for each limit. |
| M05 | [CS-26 and CS-32](notes/plans/http2-full-review-implementation-plan.md#L575) | N8 remains partially unresolved. Returning 600–999 unchanged does not establish that callers process them as server errors. Specify the raw-status and classification contract and test it. [RFC 9110 §15](https://www.rfc-editor.org/rfc/rfc9110.html#section-15) defines the valid range and recommended behavior. |
| M06 | [CS-26](notes/plans/http2-full-review-implementation-plan.md#L577) | N9 needs an explicit decision about rejecting versus discarding each forbidden trailer field. Preserve validation before filtering, cover legal request TE separately, and test forbidden fields independently so one early failure cannot mask the remaining assertions. |
| M07 | [CS-27 and CS-28](notes/plans/http2-full-review-implementation-plan.md#L637) | Timer generation checks must preserve operation accounting. A stale handler using `BL_TASKS_HANDLER_END_MULTIOP()` cannot simply return before that macro. Retire generations through every cancellation path, including `cancelTimers()`. A test invoking a counted handler manually must supply the corresponding operation or exercise an extracted decision function. |
| M08 | [CS-29](notes/plans/http2-full-review-implementation-plan.md#L768) | Define host classification before and after trailing-dot removal, including `127.1.`, dotted numeric addresses, a lone dot and repeated trailing dots. Prevent producing an IP-shaped SNI value after trimming. Preserve the `NOEXCEPT` certificate-check contract. [RFC 6066 §3](https://www.rfc-editor.org/rfc/rfc6066.html#section-3) governs SNI host names. |
| M09 | [CS-30 and CS-38](notes/plans/http2-full-review-implementation-plan.md#L877) | Locale wire tests using an ephemeral port can fail during resolution before reaching the request serializer. The resolver correction currently arrives in CS-42. Move that correction earlier or use a fixture that isolates serialization from resolution. |
| M10 | [CS-35](notes/plans/http2-full-review-implementation-plan.md#L1285) | The Chromium map is described both as insertion order and as resulting bucket order. These are observably different. The concrete counterexample is given below. |
| M11 | [CS-35](notes/plans/http2-full-review-implementation-plan.md#L1290) | The placement algorithm needs explicit precedence for repeated caller fields, duplicate Host, caller overrides of map defaults, case normalization, navigation versus fetch, missing anchors, both length markers and contradictory empty-body settings. Do not combine arbitrary non-list fields indiscriminately. |
| M12 | [CS-35](notes/plans/http2-full-review-implementation-plan.md#L1330) | Accepting any configured request kind's weight can report the wrong opening weight as honored. Capture the expected opening request's weight or kind alongside the opening. A later request on the same connection cannot establish the first request's intent. |
| M13 | [CS-36](notes/plans/http2-full-review-implementation-plan.md#L1397) | `CookieJar` currently represents absent and empty Domain/Path attributes using empty strings. Prefix enforcement needs explicit attribute presence and effective-value rules. Check those before default-path substitution. Lowering the per-domain cap must visit every stored domain, with multi-domain and expiration tests. |
| M14 | [CS-37](notes/plans/http2-full-review-implementation-plan.md#L1471) | Parsing a URL and comparing the resulting host is insufficient to reject an empty host. `net::Uri` can represent one. Explicitly validate nonempty host, authority, bracketed address type, absence of user information and intended port. Preserve pre-cancellation precedence and define positive sub-millisecond timeout behavior. |
| M15 | [CS-38](notes/plans/http2-full-review-implementation-plan.md#L1530) | The legacy request checks omit the separately serialized host and the interaction between generated and caller-supplied framing fields. Define handling of duplicate Host, Content-Length, Transfer-Encoding and User-Agent. P5 also permits a request-target containing spaces, contrary to [RFC 9112 §3](https://www.rfc-editor.org/rfc/rfc9112.html#section-3). Reconsider that compatibility exception explicitly. |

### M10 — Reproduced Chromium ordering counterexample

I independently evaluated Appendix B's hashing and table-insertion algorithm using a small in-memory probe.

All published hash and order vectors matched.

However, adding a caller field named `x-26` exposes the ambiguity between the insertion order at lines 1285–1286 and the validator's prescribed order at lines 1316–1317.

| Inserting defaults in browser source order | Reinserting defaults in existing bucket order |
|---|---|
| `sec-ch-ua-platform` | `sec-ch-ua-platform` |
| `x-26` | `x-26` |
| `sec-ch-ua` | `user-agent` |
| `user-agent` | `sec-ch-ua` |
| `sec-ch-ua-mobile` | `sec-ch-ua-mobile` |

Every currently published vector can pass while this distinction remains undetected.

**Recommendation:** Store the browser's insertion order in `headerMap`. Validate that the contiguous run of default headers equals the resulting bucket order when no caller fields are supplied. Add `x-26` as a mandatory vector.

---

# 4. Additional implementation and verification findings

## L01 — CS-35 contains incorrect assumptions about existing helpers

[Plan lines 1343–1364](notes/plans/http2-full-review-implementation-plan.md#L1343)

`HeaderList::set()` preserves position but replaces the header's spelling at [HeaderList.h:459](src/include/baselib/http/HeaderList.h#L459).

The plan says that it preserves both.

The weight test also specifies `headersPriority.isSet == false`, while the implementation explicitly applies the weight only when that flag is true.

Test both states, including the default-weight fallback. Explicitly own the `toSessionRequest()` modification in CS-35.

## L02 — CS-38 needs precise bodyless-response behavior

[Plan lines 1540–1575](notes/plans/http2-full-review-implementation-plan.md#L1540)

Ignoring the announced length alone does not stop [SimpleHttpTask.h:807–815](src/include/baselib/http/SimpleHttpTask.h#L807) from copying already-buffered bytes or `doReadContent()` from decoding subsequent bytes.

Define the disposition of excess bytes for HEAD, 204 and 304, and test the response content and exception type.

The secure redirect test must also include an actual body redirect link. The legacy implementation extracts its redirect target from the response body at line 945, so a `Location`-only fixture can give a false green.

## L03 — CS-39's parser rules require several corrections

[Plan lines 1599–1632](notes/plans/http2-full-review-implementation-plan.md#L1599)

- `SimpleHttpResponseRules::isClassicSpace()` includes CR, LF, vertical tab and form feed. HTTP optional whitespace is SP and HTAB. Trimming the larger set before validation can conceal invalid input.
- The lower-cased header names cannot be compared directly against existing mixed-case constants without normalizing both sides.
- The aggregate buffer limit at [Parser.h:112](src/include/baselib/httpserver/Parser.h#L112) still excludes the four terminating octets when both the header and body reach their respective limits.
- Host presence alone does not address an invalid Host field value. [RFC 9112 §3.2](https://www.rfc-editor.org/rfc/rfc9112.html#section-3.2) also requires rejection of invalid values.
- P10 goes beyond the source record's recommendation by joining every unknown repeated field. [RFC 9110 §5.2](https://www.rfc-editor.org/rfc/rfc9110.html#section-5.2) conditions combination on preserving semantics.
- `Response::headers()` must agree with the serialized 204 and 304 response.
- HEAD suppression must also apply to the error-response path in `scheduleStdErrorResponse()`.

These should be explicit implementation steps and acceptance cases.

## L04 — CS-40's response fallback remains incomplete

[Plan lines 1685–1708](notes/plans/http2-full-review-implementation-plan.md#L1685)

The existing out-of-range status path at [HttpServerBackendMessagingBridge.h:1041](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L1041) assigns 502 without throwing, then continues processing the backend's body and headers. Wrapping it in a `try` block does not produce the proposed stock response.

Also:

- Preserve the established meaning of status zero as unspecified.
- Check the capacity of the fallback response itself.
- Handle an oversized body written directly by `processingSync()`, before metadata assembly.
- Rebuild fallback metadata with the correct status and content type.
- Preserve GraphQL and redaction behavior.
- Ensure quiet-mode echo processing changes logging only, without changing validation semantics.

The invalid-UTF-8 guard should land alongside the server's new acceptance of high octets, avoiding an intermediate regression between CS-39 and CS-40.

## L05 — CS-41's existing pure tests violate the proposed read contract

[Plan lines 1761–1793](notes/plans/http2-full-review-implementation-plan.md#L1761)

The plan says `onDataRead()` already rejects more bytes than requested.

[ TcpTunnelStage.h:711–768](src/include/baselib/tasks/TcpTunnelStage.h#L711) checks for bytes beyond a successful CONNECT response. It does not enforce the previous requested read length.

Multiple cases in [TestTcpTunnelStage.h](src/utests/utf_baselib_httpclient2/TestTcpTunnelStage.h#L875) supply the complete response in a single call, including the cases at lines 879, 992, 1032 and 1116.

Introduce a fixture helper that feeds responses according to each returned step's `length()`. Cover fragmentation, cumulative interim-response limits, boundary-sized responses and preserved origin bytes.

Automate the cleartext HTTP/2 coalescing scenario. One TCP write does not guarantee one receiving read, so the manual case alone cannot provide a deterministic regression.

## L06 — CS-42's URI test includes an unreachable construction

[Plan lines 1813–1828](notes/plans/http2-full-review-implementation-plan.md#L1813)

[Uri.h:865–895](src/include/baselib/core/Uri.h#L865) interprets an initial `//` as an authority and preserves dot segments in a relative reference without a scheme or authority.

The proposed relative-reference case therefore needs a demonstrated construction that actually produces the internal state under test.

Keep the absolute positive example and add resolution and round-trip controls. Specify the exact input and expected component values for any relative case.

---

# 5. Existing tests the plan incorrectly assumes will remain green

This is a particularly important gap for agent execution. Several of these are deterministic failures or compilation errors.

| Change-set | Existing test | Required adjustment |
|---|---|---|
| CS-26 | [TestSession.h:1397](src/utests/utf_baselib_h2core/TestSession.h#L1397) | Expects the decoded-header limit to become 200 following acknowledgement. The proposed larger-limit rule changes this. |
| CS-26 | [TestSession.h:2055–2067](src/utests/utf_baselib_h2core/TestSession.h#L2055) | Explicitly accepts response `te: trailers`. |
| CS-26 | [TestSession.h:2087–2099](src/utests/utf_baselib_h2core/TestSession.h#L2087) | Explicitly accepts the mixed-case equivalent. |
| CS-26 | [TestSession.h:3234–3271](src/utests/utf_baselib_h2core/TestSession.h#L3234) | Relies on an advertised limit of 80 becoming effective. Set the local test limit as well to preserve its actual regression coverage. |
| CS-26, 28, 35 | [TestSessionProfileRegistry.h:276–281](src/utests/utf_baselib_h2profiles2/TestSessionProfileRegistry.h#L276) | Update the hard-coded profile field count and add independent canonical-key variations at each stage. |
| CS-26, 28, 35 | [TestFidelityReport.h:386–392](src/utests/utf_baselib_h2profiles5/TestFidelityReport.h#L386) | Update the reported policy inventory where new knobs are introduced. |
| CS-30 | [TestSessionHeaderWire.h:203–209](src/utests/utf_baselib_h2profiles2/TestSessionHeaderWire.h#L203) | Expects the generated Host field last. |
| CS-30 | [FidelityReport.h:1547–1553](src/include/baselib/httpclient/impersonation/FidelityReport.h#L1547) and [TestFidelityReport.h:114](src/utests/utf_baselib_h2profiles5/TestFidelityReport.h#L114) | Both describe Host as appended. The report becomes factually wrong. |
| CS-30 | [TestHttp1Codec.h:1272–1277](src/utests/utf_baselib_httpclient/TestHttp1Codec.h#L1272) | The existing explicit port is 8443, which must remain. Add a default-port row separately. |
| CS-32 | [TestHttp1Codec.h:1493](src/utests/utf_baselib_httpclient/TestHttp1Codec.h#L1493) and line 1523 | A separate locale test calls the removed `orderHeaders()` function. Preserve its coverage using the actual replacement path. |
| CS-34 | [TestHttp2ProfileStreamIds.h:245](src/utests/utf_baselib_h2core2/TestHttp2ProfileStreamIds.h#L245) | Currently accepts a HEADERS dependency that is absent from the idle group. |
| CS-34 | [TestSessionBrowserProfile.h:349](src/utests/utf_baselib_h2profiles2/TestSessionBrowserProfile.h#L349) | Currently accepts dependency 255 without declaring it as an idle stream. Preserve the boundary test using a valid profile. |
| CS-40 | [TestRestDefault2.h:233](src/utests/utf_baselib_rest/TestRestDefault2.h#L233) | Explicitly expects status 100 to be forwarded. Change it to the new 502 expectation while preserving the status-zero behavior at line 203. |
| CS-41 | [TestTcpTunnelStage.h:875–1137](src/utests/utf_baselib_httpclient2/TestTcpTunnelStage.h#L875) | Several whole-response calls require adaptation to the new bounded-read contract. |

The statement in CS-26 that no other expectation moves is demonstrably incorrect.

The plan should replace phrases such as “if any”, “none expected” and “a block which … if any” with the concrete affected cases wherever the repository already supplies the answer.

---

# 6. Cross-cutting execution and gate corrections

These affect multiple findings above and should be fixed in the common instructions.

## 6.1 The test-first rule contradicts several work orders

[Lines 39–42](notes/plans/http2-full-review-implementation-plan.md#L39) instruct the agent to stop whenever an initial test passes.

That conflicts with:

- CS-23 characterization tests.
- CS-24 handle-order regression coverage.
- CS-24 incomplete-response controls.
- CS-28 healthy-connection controls.
- CS-36 thread-safety regression checks.
- Tests for newly introduced types and interfaces.

Use explicit classifications.

| Test classification | Required evidence |
|---|---|
| Deterministic defect | Demonstrated red and green |
| Existing behavior to preserve | Green before and after |
| Characterization | Baseline capture and deliberate negative control |
| Concurrency regression | Deterministic interleaving where possible, otherwise the project's regression repetition policy |
| New functionality | Failing behavioral specification or absent-interface evidence followed by green |

This will prevent unnecessary stops and artificial failing stubs.

## 6.2 The gate references a stale module inventory

[Lines 69–130](notes/plans/http2-full-review-implementation-plan.md#L69)

The plan repeatedly refers to all 70 modules while adding eight new modules.

The eventual complete inventory is at least 78 modules, assuming no additional splits.

The dependency command also assumes an existing `bld/ub24-a64-clang2010-debug` tree. There is currently no `bld/` directory in this checkout.

Use dynamically discovered modules and fresh dependency information. Specify the fallback for missing or stale dependency files, and ensure newly introduced modules are included immediately.

Explicitly include the browser guards in applicable gates and the `bl-tool` target when modifying its command implementations.

## 6.3 The planned test-tree gate does not satisfy the repository's complete procedure

[src/utests/AGENTS.md:121–138](src/utests/AGENTS.md#L121) requires `scripts/utests/check_split.sh` when test cases are moved, added or removed.

The plan instead lists a Tier 1 comparison and object-size check.

Add the full applicable procedure, including:

- Inventory comparison.
- Line-ending verification.
- Object-size verification.
- Applicable Tier 3 checks or an explicitly recorded platform skip.
- Reviewed baseline recapture for intentional inventory changes.
- Separate baseline commits when commits are authorized.

The project also requires using the virtual environment for the Python tooling.

## 6.4 Module-size allocation is too optimistic

CS-24 starts two modules near the stated architectural target. Subsequent change-sets repeatedly add cases to those same modules, including TLS, complete sessions, timers, diagnostics and profile handling.

The 36 MB fallback threshold conflicts with the plan's own estimate that 33 MB on this host corresponds to the Windows target.

Allocate headroom after each change-set. Permit the next numbered sibling before the estimated target is exceeded, and document exceptional oversized modules individually.

## 6.5 The commit and record procedure is contradictory

[Lines 31–52](notes/plans/http2-full-review-implementation-plan.md#L31) require step-by-step commits, then prohibit committing without maintainer authorization, while expecting commit identifiers in the records.

Provide a fully defined uncommitted workflow using dated working-tree status until commits are authorized.

Other inconsistencies include:

- CS-24 lists the queue implementation in two commit groups.
- CS-42 groups multiple independent shared-core changes under one gate, despite the source record specifying independently gated changes.
- The GCC release omission is justified by the parallel-worktree policy, although this plan explicitly uses a single agent.
- The disk-space and build-tree assumptions are historical snapshots and must be checked before execution.
- The proposed parallel-build exceptions require explicit maintainer approval.

## 6.6 The status and owed-work procedure needs stronger closure criteria

[CS-43](notes/plans/http2-full-review-implementation-plan.md#L1836) correctly requires a final reconciliation, but the repository also requires a sweep after every change-set.

Name the consolidated [owed-work record](notes/plans/issues/astra-remediation-owed-work.md) explicitly.

For findings split across several change-sets, such as 7, 16, 21, 23, 29 and 41, track the individual portions independently. Mark the parent finding complete only after all required portions have landed.

Include NEW-16's deferred decoder portion alongside M27 and M28 in the decoder deferral record.

Keep Windows verification outstanding until its actual results are available.

The claim at [lines 166–168](notes/plans/http2-full-review-implementation-plan.md#L166) that every intermediate tree is releasable should be withdrawn until the unsafe intermediate states identified in this review are eliminated.

---

# 7. Coverage assessment

I reconciled Appendix A against the consolidated review.

| Area | Assessment |
|---|---|
| Findings 1–46 | All identifiers accounted for |
| Nits N1–N34 | All accounted for, including the two aliases |
| Decisions A–D | Represented |
| Explicit exclusions | Broadly preserved |
| High findings 21 and 22 | Both mapped, implementation and verification gaps remain |
| Browser fidelity | Strong intention, inadequate initial fixture and several unresolved semantics |
| Existing regression tests | Incomplete impact analysis |
| Shared-core gating | Requires reconciliation |
| Windows handoff | Present, needs operational detail |
| Agent execution readiness | Insufficient in current form |

The principal weakness is the distance between identifying the correct problem and specifying an implementation that closes it through every relevant execution path.

---

# 8. Recommended revision order

I recommend revising the plan in the following order.

| Priority | Revision | Reason |
|---|---|---|
| 1 | CS-23 fixture and browser guard | Every subsequent fidelity claim depends on it. |
| 2 | CS-24 and CS-25 synchronization, exception handling, acquisition cancellation and capacity | These contain the original High findings and the greatest concurrency risk. |
| 3 | CS-27, CS-28 and CS-31 lifecycle rules | Timer ownership, cancellation and request execution overlap with the driver and pool. |
| 4 | CS-33 and CS-37 diagnostics | Prevent disclosure and establish correct failure provenance before exposing new metadata. |
| 5 | CS-26, CS-30, CS-34 and CS-35 profile integration | Resolve model identity, validation, field ordering and browser behavior together. |
| 6 | CS-32 and CS-36 through CS-42 remaining corrections | Incorporate the protocol, server, gateway and compatibility findings. |
| 7 | Common execution rules, existing-test inventory and closure criteria | Ensure an implementing agent can execute each revised work order without rediscovering its dependencies. |

For each revised work order, I would require five concrete elements:

- The invariant that must hold after the change.
- The relevant state transitions, including failure and cancellation.
- Exact file and test ownership.
- A demonstrable regression case and preservation controls.
- Acceptance criteria that establish the original finding is fully closed.

## Final assessment

The plan is a valuable foundation. Its decomposition into CS-23 through CS-43 can largely be retained.

The most important revisions concern **cancellation synchronization, exception safety, indefinite pool retention, liveness, diagnostic confidentiality, gateway admission, and the browser-fidelity fixture**. These require design corrections before implementation starts.

This was a read-only static review, supplemented by the small Appendix B algorithm probe and protocol-reference checks. I did not modify repository files, run builds, execute heavy tests, or run any gates. Consequently, compilation, runtime concurrency behavior and platform-specific outcomes remain unverified. I also did not independently reproduce the recorded browser captures.

The review accounts for every item in the supplied work order and consolidated record. A subsequent review should concentrate on whether these corrections were implemented completely and whether they introduced regressions. Static analysis alone cannot guarantee that no additional pre-existing issue will ever be found.
