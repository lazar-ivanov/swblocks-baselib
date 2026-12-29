# Astra on the plan's second revision: the third review, 2026-12-29

*The text is as received. Only this heading and this line were added. Its line numbers are those of the second
revision.*

**I agree with most of Opus's second revision, including P18. I would still request one more focused revision before approving the entire implementation plan.**

I reviewed the revised plan against the previous version, both saved reviews, the implementation and the affected tests. The architecture and change-set ordering are sound. The remaining problems are mostly specific implementation instructions, interactions between change-sets and incorrect test expectations.

There are **three important correctness issues**, followed by several implementation and testing issues.

## 1. Important correctness issues

### H01 — CS-26 can still omit a mandatory HPACK table-size update

[Plan, lines 805–811](notes/plans/http2-full-review-implementation-plan.md#L805) · [HpackEncoder.h, lines 109–117](src/include/baselib/http2/HpackEncoder.h#L109) · [Lines 187–214](src/include/baselib/http2/HpackEncoder.h#L187)

The plan instructs the implementer to assign `m_announcedCapacity = m_pendingFinal` where `encode()` clears `m_sizeUpdatePending`.

That location runs on **every successful encoding**, including encodings without a size update. `m_pendingFinal` starts at zero.

Consider this sequence.

1. The local encoder uses a table of 1,024 bytes. The peer initially assumes 4,096.
2. An ordinary request is encoded before peer SETTINGS arrive.
3. The proposed assignment records zero as the announced capacity.
4. The peer lowers its maximum to 2,048.
5. The proposed early-return condition succeeds because the local capacity is unchanged and zero is below 2,048.
6. The required announcement is omitted.

The peer can terminate the connection with `COMPRESSION_ERROR` under [RFC 9113 §4.3.1](https://www.rfc-editor.org/rfc/rfc9113.html#section-4.3.1).

**Correction:** Update `m_announcedCapacity` only when a size update was actually emitted in a successfully committed block. Preserve it across ordinary blocks and rollbacks.

Extend the [test at line 874](notes/plans/http2-full-review-implementation-plan.md#L874) with an ordinary encoded request before the first reduction. Verify that the next block announces 1,024 exactly once.

This is a pre-existing issue in the plan that I missed in the previous reviews.

### H02 — CS-31 still allows the total request budget to be extended

[Plan, lines 1279–1291](notes/plans/http2-full-review-implementation-plan.md#L1279) · [ClientSession.h, lines 1594–1617](src/include/baselib/httpclient/ClientSession.h#L1594) · [HttpClientRequestTask.h, lines 826–859](src/include/baselib/httpclient/HttpClientRequestTask.h#L826)

The revision correctly addresses a delayed first mailbox drain. Three gaps remain.

- **Later hops.** The remaining duration is calculated before preparing the request and constructing its connection key. The hop starts counting that duration again when scheduled, potentially after additional queueing.
- **Pool acquisition.** The revised instructions deduct elapsed time from the request task's timer. The request copied into `pool->acquire()` still carries its original duration. [ConnectionPool.h:2581–2586](src/include/baselib/httpclient/ConnectionPool.h#L2581) calculates another deadline from that duration.
- **Delayed acquisition callback.** An `Acquired` event can enter the mailbox before expiry and be processed after expiry, ahead of the timer event. [The current handler](src/include/baselib/httpclient/HttpClientRequestTask.h#L947) proceeds directly to `submit()`.

There is also a boundary case. [The timer's `isArmed()` predicate](src/include/baselib/httpclient/HttpClientRequestTask.h#L138) rejects a positive remainder shorter than one millisecond. That must be treated as an exhausted budget, distinct from an explicitly disabled timeout.

**Correction:** Maintain one authoritative deadline throughout the request chain. Derive remaining durations from it at scheduling and acquisition, and check it before submitting an acquired connection. Return an expired acquisition's slot exactly once.

Add tests for a delayed second hop, delayed processing of an acquisition and a positive sub-millisecond remainder.

### H03 — CS-28 conflates ordinary keepalive PINGs with suspect connections

[Plan, lines 993–1022](notes/plans/http2-full-review-implementation-plan.md#L993) · [Http2ConnectionTask.h, lines 2277–2346](src/include/baselib/http2/Http2ConnectionTask.h#L2277)

The correction that any successful read ends a liveness check is right. The remaining problem is the statement that `m_isPingOutstanding` and `m_isSuspect` always go together.

The existing periodic keepalive also sends PINGs. A routine keepalive can therefore be outstanding when a request times out.

The implementer needs three explicit states.

| State | PING outstanding | Suspect | New requests |
|---|---|---|---|
| Normal | No | No | Allowed |
| Ordinary keepalive | Yes | No | Allowed |
| Checking a silent connection | Yes | Yes | Held |

When a request times out during an ordinary outstanding PING, promote the connection to suspect without sending another PING or extending its existing deadline.

Also specify the interaction with a disabled reply timeout, `NoPing`, and a periodic keepalive handler already queued when the check begins.

Add tests with periodic keepalive enabled. The current tests concentrate on checks initiated by a request timeout.

One smaller clarification belongs here too. `readsSeen` must capture the first production of the stream's headers, once. CS-24's [step 5](notes/plans/http2-full-review-implementation-plan.md#L510) visits every open stream after every `produce()`.

## 2. Implementation instructions that still conflict

### M01 — CS-25 and CS-31 require incompatible cancellation tests

[CS-25, lines 690–694](notes/plans/http2-full-review-implementation-plan.md#L690) · [Test at line 751](notes/plans/http2-full-review-implementation-plan.md#L751) · [CS-31, lines 1313–1314](notes/plans/http2-full-review-implementation-plan.md#L1313)

CS-25 explicitly tests that a cancellation ahead of the start reaches the pool with an already-cancelled token.

CS-31 prevents that acquisition altogether. Its new test correctly expects zero acquisitions, yet [line 1349](notes/plans/http2-full-review-implementation-plan.md#L1349) says no existing tests change.

The CS-25 test will fail when CS-31 lands.

**Correction:** Keep the cancellation and timeout cases involving an outstanding acquisition in CS-25. Move the pre-start case entirely to CS-31, or explicitly change its expectation there.

CS-31 should also name CS-25 as a dependency because it relies on its request-task changes and shared test stubs.

### M02 — CS-35's Chromium header-placement rules contradict their precedence

[Plan, lines 1748–1763](notes/plans/http2-full-review-implementation-plan.md#L1748)

The plan explicitly says the rules are applied in order.

Rule 4 consumes caller fields corresponding to defaults outside the Chromium map. Both `accept` and `accept-language` satisfy that rule.

Rule 5 subsequently requires those two fields to enter the Chromium map when supplied by the caller. It will never receive them under a literal implementation of rule 4.

**Correction:** Give those two exceptions precedence over rule 4. Add wire-order cases for caller-supplied `Accept`, `Accept-Language`, both together, and repeated values.

### M03 — CS-40 needs more explicit reservation lifecycle instructions

[Plan, lines 2259–2277](notes/plans/http2-full-review-implementation-plan.md#L2259)

I agree with the reservation design and P18. I would add three instructions.

- Check disposal under the same lock that reserves the entry. The existing preliminary [disposal check](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L783) cannot protect a subsequent insertion against concurrent disposal.
- Handle `discardInfo` before ignoring an already-completed entry. Otherwise `closeRequest()` could fail to retrieve the stored reply.
- Make repeated cleanup of an absent entry a quiet no-op. [The destructor](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L216) calls `closeRequest()` even when [response retrieval](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L990) already removed the entry.

Add coverage for disposal during preparation and repeated cleanup.

## 3. Remaining incorrect or unreliable test expectations

This is where I disagree most with the assertion that the red expectations are now fully reconciled. The plan's mandatory stop-on-unexpected-green rule makes these consequential.

| ID | Location | Remaining issue and correction |
|---|---|---|
| T01 | [CS-26:877](notes/plans/http2-full-review-implementation-plan.md#L877) | Closing both directions with `END_STREAM` is insufficiently precise. The peer must close last to produce `EndStreamReceived`, which [the state machine](src/include/baselib/http2/StreamStateMachine.h#L775) requires for the asserted connection error. |
| T02 | [CS-26:880](notes/plans/http2-full-review-implementation-plan.md#L880) | “Every trailer is delivered” is false. `transfer-encoding` belongs to the moved forbidden-trailer list and is already rejected by [Session.h:3140](src/include/baselib/http2/Session.h#L3140). Make that row a malformed-message control. Specify the expected treatment of response trailer `te` as well. |
| T03 | [CS-30:1241](notes/plans/http2-full-review-implementation-plan.md#L1241) | The redirect test expects seven content fields on the old GET. If run after steps 2–3 and before step 7, the drivers already remove both `Content-Length` and `Expect`. Specify the baseline and observation layer. At that intermediate wire baseline, six remain. |
| T04 | [CS-31:1344](notes/plans/http2-full-review-implementation-plan.md#L1344) | The proposed gate blocks inside `submit()`, before [the headers timer is armed](src/include/baselib/httpclient/HttpClientRequestTask.h#L1059). The idle timer is armed later still. Inject an expiry carrying a genuinely armed generation, then queue the answer ahead of it. Include an expiry-only control proving that generation can actually fire. |
| T05 | [CS-32:1435](notes/plans/http2-full-review-implementation-plan.md#L1435) | This requires a TLS truncation specifically. CS-23 already recognises that an abrupt peer close can have several platform-dependent representations. Assert the agreed `none` ending using the same portable classification. |
| T06 | [CS-32:1438–1439](notes/plans/http2-full-review-implementation-plan.md#L1438) | A 204 must leave following body bytes unconsumed. Also, an oversized head with a missing status-line space can fail as malformed before repair and as `HeadersTooLarge` afterwards. Requiring identical error classifications for every row is incorrect. |
| T07 | [CS-33:1565](notes/plans/http2-full-review-implementation-plan.md#L1565) | The end-to-end GOAWAY test does not constrain retries. The facade creates a default session, whose [retry policy](src/include/baselib/httpclient/ConnectionPool.h#L93) allows three retries. Script a GOAWAY covering the opened stream followed by closure, or answer every permitted retry with the marker. Otherwise the final exception may describe another connection attempt. |
| T08 | [CS-35:1836](notes/plans/http2-full-review-implementation-plan.md#L1836) | Step 5 alone does not make Chrome send weight 220. The profile data arrives in step 7. Explicitly use a profile with the new weight or establish the intermediate red after step 7 and before step 8. |
| T09 | [CS-38:2091](notes/plans/http2-full-review-implementation-plan.md#L2091) | With missing content and no `close_notify`, [SimpleHttpTask.h:849–889](src/include/baselib/http/SimpleHttpTask.h#L849) takes the TLS error path. It does not produce the same length-mismatch exception as orderly EOF. Separate the old outcomes. |
| T10 | [CS-41:2391](notes/plans/http2-full-review-implementation-plan.md#L2391) | One TCP write containing both the CONNECT response and origin bytes does not guarantee one read. [Asio explicitly permits partial reads](https://www.boost.org/doc/libs/latest/doc/html/boost_asio/reference/basic_stream_socket/async_read_some.html). Use a scripted combined read for deterministic red, or classify the integration case as regression-only and rely on the pure test at line 2393. |

### T11 — Two gateway tests can wait indefinitely

[Plan, lines 2309–2320](notes/plans/http2-full-review-implementation-plan.md#L2309) · [HttpServerBackendMessagingBridge.h, lines 566–595](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L566)

This deserves separate treatment because it affects the principal P18 tests.

The test fixture explicitly disables automatic timers. Yet both of these tests expect the old implementation to time out.

- `RestBridge_TheTableHasOneLimitTests`
- `RestBridge_AnEarlyReplyIsKeptTests`

In the second test, the manually invoked timer prunes the early reply before registration. Registration subsequently creates a fresh entry with a fresh timestamp. No further timer runs.

The first test has the equivalent problem for the losing request.

**Correction:** Seed the old table through the probe, independently of the new reservation helper. Synchronize on registration, age the unanswered registered entry past its deadline, and invoke `onTimer()` explicitly. Check completion counts and the precise outcome.

`RestBridge_APlaceComesBackTests` should also demonstrate the intermediate reservation. An empty table at the end passes on today's implementation too. Assert the transition from zero to one and back to zero.

## 4. Smaller specification and bookkeeping corrections

| Location | Correction |
|---|---|
| [CS-30:1187](notes/plans/http2-full-review-implementation-plan.md#L1187) | [RFC 9110 §10.1.1](https://www.rfc-editor.org/rfc/rfc9110.html#section-10.1.1) specifically prohibits `100-continue` without content. Removing every `Expect` value is a reasonable local policy. Describe it as such and define the zero-length-body case explicitly. |
| [CS-39:2143–2151](notes/plans/http2-full-review-implementation-plan.md#L2143) | P10 still needs a qualification. Comma joining does not guarantee a valid combined value. For example, `If-None-Match: *` combined with an entity tag is invalid under [RFC 9110 §13.1.2](https://www.rfc-editor.org/rfc/rfc9110.html#section-13.1.2). Include `If-Match` and `If-None-Match` wildcard combinations in the policy or explicitly leave that validation to the consumer. |
| [Common gate:164](notes/plans/http2-full-review-implementation-plan.md#L164) and [CS-42:2458](notes/plans/http2-full-review-implementation-plan.md#L2458) | The common rule requires the entire suite for every shared-core part. CS-42b and CS-42c prescribe smaller gates. State the exceptions in the common rule or reconcile the work orders. |
| [CS-38:2103](notes/plans/http2-full-review-implementation-plan.md#L2103) | “7 is closed here” is premature. [Appendix A](notes/plans/http2-full-review-implementation-plan.md#L2526) assigns further portions to CS-39 and CS-41. |
| [CS-28:1063–1067](notes/plans/http2-full-review-implementation-plan.md#L1063) | “Not applicable today” is missing from the five test classifications in §1. Assign these cases explicitly to the new-behaviour or regression category. |

I also checked the test inventory. The previous revision contained **139 individually named test rows**. The current revision contains **147**. Appendix C.3 correctly accounts for fourteen corrected setups, with two grouped in one row. The 139 figure in Opus's response describes the earlier inventory.

## 5. Where I agree with Opus

- **P18:** Adopt it. The gateway's existing task sequence supports reservation before send. Unknown replies have no legitimate reason to occupy capacity once that invariant holds.
- **P13:** The revised 250 ms wording and token contract are appropriate.
- **P5:** I still prefer rejecting literal spaces in the legacy client's path on protocol grounds. The maintainer has explicitly chosen compatibility and the exception is documented. I would leave that decision closed.
- **Redirects:** Suppressing profile content defaults after a body-dropping redirect while preserving direct-request behaviour is the right distinction.
- **Request lifetime:** The continuation scope guard fixes the exceptional completion path identified previously.
- **Pool:** The revised peer-limit setup and the decision to retire late factory results before starting them address the previous objections.
- **AGENTS.md:** The clarification about parallel test modules resolves the ambiguity.

## Overall recommendation

**Keep the architecture, decisions, change-set structure and ordering. Revise the affected instructions and tests before authorizing the full implementation.**

The plan is substantially better than its first revision. A medium- or high-reasoning implementation agent should be able to follow it once the remaining ambiguities are removed. The most important work is H01–H03 and the deterministic test corrections, particularly T04 and T11.

I would also have Appendix C record these findings individually, distinguishing corrected implementation instructions from corrected test expectations.

This was a read-only static review. I ran no builds, tests or heavy gates, started no agents, changed no files and made no commits. The test outcomes above are derived from the code paths. Runtime confirmation remains part of implementation.
