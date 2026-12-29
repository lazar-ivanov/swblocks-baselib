# Astra on the revised plan: the second review, 2026-12-28

*Both texts in this file are as received. Only the two headings and this line were added.*

**I agree with most of Opus’s feedback, including several corrections to my original review. I would still request one more revision of the plan before authorizing implementation.**

I reviewed the attachment, the revised [implementation plan](notes/plans/http2-full-review-implementation-plan.md), the [saved Astra review](notes/plans/http2-full-review-implementation-plan-review-by-astra-2026-12-28.md), and the relevant implementation and tests.

The revised plan is substantially better. The remaining disagreements concern several real execution paths, including two where the proposed correction can still produce the exact failure it intends to eliminate.

## 1. Where I disagree with Opus

### B08 — The gateway's soft capacity limit is insufficient

**Severity: High. I maintain my original recommendation.**

[CS-40, steps 3–4](notes/plans/http2-full-review-implementation-plan.md#L2145) moves the capacity check before sending but deliberately declines to reserve capacity.

Consider a table with one remaining place.

1. Request A passes the capacity check.
2. Request B passes the same check.
3. Both reach their backends.
4. A's early response occupies the last place.
5. B's early response arrives before B registers.

[HttpServerBackendMessagingBridge.h:398–421](src/include/baselib/rest/HttpServerBackendMessagingBridge.h#L398) explicitly discards B's response because the table is full and its conversation ID is absent.

B subsequently registers and waits for a response that has already been discarded. Its caller can time out and repeat an operation that the backend performed.

This is a correctness problem even if the maintainer accepts a soft capacity limit.

**Recommendation:** Reserve the conversation ID atomically in the existing request table before sending. Distinguish a reserved entry from an early completed response in `registerRequest()`. Specify cleanup on failure, cancellation, expiry and retrieval.

This needs no separate reservation subsystem. The existing table and cleanup machinery are suitable.

Add a deterministic test with one remaining place, two concurrent preparations and early responses. Exactly one request should reach the backend.

**Appendix C currently overstates B08 as taken.**

### B04 — The 250 ms cancellation guarantee is unsupported

**Severity: High. I agree with removing cancelled waiters.**

[CS-25, step 6](notes/plans/http2-full-review-implementation-plan.md#L637) relies on the existing maintenance timer.

There are three problems.

- **250 ms is a maximum scheduled interval.** The timer runs on the general-purpose thread pool. A delayed handler can run considerably later, particularly under the overload conditions that motivated this review. See [ConnectionPool.h:984](src/include/baselib/httpclient/ConnectionPool.h#L984) and [2324](src/include/baselib/httpclient/ConnectionPool.h#L2324).
- **Cancellation itself is asynchronous.** The request task first posts a cancellation event. The proposed token is marked only when that event is processed.
- **The token interface does not guarantee an atomic read.** [TaskControlToken.h:42](src/include/baselib/tasks/TaskControlToken.h#L42) defines a virtual `isCanceled()` method. [SimpleTaskControlToken.h:63](src/include/baselib/tasks/SimpleTaskControlToken.h#L63) implements it atomically, but another implementation could acquire locks or call back into the pool. That violates the plan's own L4 rule.

I would retain the polling design if the intended contract is removal on the next maintenance pass, scheduled at intervals of at most 250 ms. If the maintainer requires an actual cancellation deadline, the design needs a direct withdrawal or wake-up mechanism.

Use a dedicated atomic cancellation flag or otherwise constrain the token contract. Also cover cancellation before `applyStart()` creates the token.

The approved cancellation decision should stand. Its implementation contract needs correction.

### B06 — The request lifecycle is still incomplete

**Severity: High. Two substantive issues remain.**

The revised [CS-31](notes/plans/http2-full-review-implementation-plan.md#L1205) correctly resolves the wrapper-lock deadlock and improves pre-cancellation handling.

#### The first hop can still exceed its total budget

The wrapper establishes an absolute deadline at scheduling, but the first hop retains the original duration. [HttpClientRequestTask.h:826–843](src/include/baselib/httpclient/HttpClientRequestTask.h#L826) arms the timer when the mailbox processes `Start`.

For example, a request with a one-second budget can wait two seconds for its first mailbox drain and then begin a fresh one-second timeout.

Opus dismisses this as ordinary thread-pool delay. I disagree. The advertised budget starts at scheduling, and the request can begin network activity after that budget has already expired.

Pass the deadline through to the hop or recompute the remaining budget immediately before acquisition. Test a deliberately delayed first drain.

#### An exception during continuation bypasses the single-use guard

The revised plan marks the chain finished when `continuationTask()` returns null.

However, [ClientSession.h:2139](src/include/baselib/httpclient/ClientSession.h#L2139) calls `absorbResponse()`, which stores cookies and subsequently decodes the body. Decoding can throw. Preparing another hop can also throw.

[ExecutionQueueImpl.h:499–544](src/include/baselib/tasks/ExecutionQueueImpl.h#L499) catches those exceptions and completes the task without `continuationTask()` returning null.

The proposed finished flag consequently remains unset.

Mark the chain terminal on every exit except successful continuation. Test a decoding failure after storing a cookie, clear the jar, and reschedule the task. It must reject the second execution without restoring the cookie.

### H09 — The revised liveness state machine has another stuck-connection path

**Severity: High. My original payload-matching requirement can be dropped.**

[CS-28, step 4](notes/plans/http2-full-review-implementation-plan.md#L957) introduces separate `m_isSuspect` and `m_isPingOutstanding` flags.

Consider this sequence.

1. A timeout marks the connection suspect and starts a PING.
2. A `WINDOW_UPDATE` arrives. It clears suspicion and republishes available slots.
3. The previous PING remains outstanding.
4. Another request times out before the previous PING deadline.
5. The connection becomes suspect again, but `sendPing()` returns because a PING is outstanding.
6. The previous deadline observes the earlier read and clears the outstanding flag.

Nothing necessarily clears the second suspicion or starts a fresh deadline. Alternatively, if the implementation interprets an outstanding PING as an existing check, it can skip the second timeout entirely.

**Recommendation:** A qualifying successful read should finish the current liveness check consistently. Retire its deadline, clear both flags and rearm keepalive once. A subsequent silence period can then initiate a fresh check.

Add the sequence above as a regression test. Keep the existing requirement that two timeouts during one uninterrupted silence period cannot extend the deadline.

### M03 — A late connection factory result really can be scheduled

**Severity: Medium. Opus's reasoning is incorrect here.**

[CS-25, step 9](notes/plans/http2-full-review-implementation-plan.md#L657) says the existing `examineAll()` call handles a factory returning after its deadline without an intervening maintenance tick.

The actual order is:

- [ConnectionPool.h:2206–2210](src/include/baselib/httpclient/ConnectionPool.h#L2206) adds the task to `actions.schedules` before calling `examineAll()`.
- [ConnectionPool.h:1590–1626](src/include/baselib/httpclient/ConnectionPool.h#L1590) can retire the entry and add a cancellation.
- [ConnectionPool.h:2100–2123](src/include/baselib/httpclient/ConnectionPool.h#L2100) executes schedules **before** cancellations.

Furthermore, a factory result already reporting `Ready` can bypass the establishment deadline check at line 1580.

Recheck the deadline before adding the factory result to `actions.schedules`. The test must cover the no-maintenance-tick case and prove the task was never scheduled.

### H06 — The replacement pool regression test still has the wrong expected result

**Severity: High for implementation readiness.**

[The revised test at line 694](notes/plans/http2-full-review-implementation-plan.md#L694) expects the existing pool to reserve 20 slots against a peer limit of two.

That does not follow from [learnPeerLimit()](src/include/baselib/httpclient/ConnectionPool.h#L1225). Once the pool learns a limit while idle, subsequent busy readings can only reduce the stored bound. They cannot increase it from two to twenty.

The original source record actually gives the right setup.

1. Reserve one request while the limit is unknown.
2. Hold its submission back.
3. Apply the server's SETTINGS with a limit of two.
4. Keep the first reservation outstanding while acquiring the other requests.
5. Use one connection and prevent submission until reservation counts have been inspected.

The old inference can then produce a capacity of three. The corrected implementation must produce two.

| Observation | Before | After |
|---|---:|---:|
| Reserved slots | 3 | 2 |
| Waiting requests out of 20 | 17 | 18 |

The maximum 32-bit limit should have a separate expected result accounting for the pool's configured cap.

This matters because the plan explicitly instructs the implementing agent to stop when a required red test is already green.

### H10 — Built-in profiles are insufficient evidence for redirect correctness

**Severity: Medium.**

Appendix C declines to suppress profile defaults after redirect rewriting because the four built-in profiles contain no such defaults.

But the library supports custom profiles. [BrowserProfiles.h:1275–1285](src/include/baselib/httpclient/impersonation/BrowserProfiles.h#L1275) permits defaults such as `Content-Type` and `Expect`. [ClientSession.h:910–939](src/include/baselib/httpclient/ClientSession.h#L910) can add them back after the redirect policy removes them.

A redirected bodiless GET could therefore reacquire `Expect: 100-continue`, which [RFC 9110 §10.1.1](https://www.rfc-editor.org/rfc/rfc9110.html#section-10.1.1) explicitly prohibits.

Carry the body-dropping redirect decision through header preparation and suppress the applicable fields after merging. Preserve it through retries. Add custom-profile tests alongside the built-ins.

The streamed-body row of the Content-Length table also needs rules for repeated and conflicting lengths. [CS-35 line 1726](notes/plans/http2-full-review-implementation-plan.md#L1726) incorrectly describes HTTP/1.1 streaming as supported, whereas [HttpClientRequestTask.h:1026](src/include/baselib/httpclient/HttpClientRequestTask.h#L1026) explicitly refuses it.

## 2. Where I agree with a smaller solution, but still want corrections

| Finding | Assessment |
|---|---|
| **B02 — Cancellation ordering** | I accept avoiding an additional lock around network processing. Define the mailbox swap as the explicit commitment boundary for requests eligible for that write, and test both sides. The statement that callers cannot observe the distinction is too strong. |
| **B03/H03 — Engine failures** | Prevalidation followed by connection termination on unexpected engine failure is a good solution. Broad memory-failure injection is unnecessary for this plan. |
| **B07 — Diagnostic exposure** | Moving secure-mode protection into CS-33 and removing diagnostic text from CLI messages are correct. Add an end-to-end test capturing debug logs and the complete exception chain. |
| **H04 — 32-bit sentinel** | The clamp is practical. Document that the published limit saturates on 32-bit systems. |
| **H05 — Eviction** | Protecting keys with waiters and permitting another connection when the configured policy allows one is reasonable. |
| **H09 — PING payload** | Any successful read is sufficient evidence of liveness. [RFC 9113 §6.7](https://www.rfc-editor.org/rfc/rfc9113.html#section-6.7) requires the responding peer to echo the payload, but the client need not use payload matching for this particular policy. |
| **H13 — Profile validation** | Opus is right to preserve deliberately supported programmatic profiles. The distinction between safety requirements and document-loader restrictions is appropriate. |
| **M05 — Status classification** | I accept exposing the raw status without introducing a new classification API. Document the treatment of invalid statuses clearly. [RFC 9110 §15](https://www.rfc-editor.org/rfc/rfc9110.html#section-15) recommends handling them as server errors. |
| **M13 — Cookies** | The revised explicit empty-domain and pre-default-path rules address the concern without additional presence flags. |
| **L05 — Tunnel tests** | The proposed deterministic fragmented-input tests are sufficient if they verify every requested read length. |

### Additional corrections needed within these smaller solutions

**B02 — Timer-driven writes still need protection.**  
[CS-24 lines 419–424](notes/plans/http2-full-review-implementation-plan.md#L419) claims timer handlers cannot open waiting requests. However, [onWrite()](src/include/baselib/http2/Http2ConnectionTask.h#L2084) clears the write-in-flight flag even on the peer-close error path that awaits read-side classification. An already armed [keepalive handler](src/include/baselib/http2/Http2ConnectionTask.h#L2316) can subsequently enter `pumpWrites()` without draining commands. Make stream admission explicitly conditional on the commitment procedure, including these paths.

**H03 — The terminal-outcome table contradicts the steps.**  
[Step 8](notes/plans/http2-full-review-implementation-plan.md#L482) always fails waiting streams with `connection_aborted` from `closeSubmissions()`. [The table](notes/plans/http2-full-review-implementation-plan.md#L519) requires `operation_aborted` on task cancellation or error. [onTaskStoppedNothrow()](src/include/baselib/http2/Http2ConnectionTask.h#L3209) calls `closeSubmissions()` before selecting the ending-specific error. Specify which error wins and pass it through explicitly.

**H12 — Multiple GOAWAY frames need independent metadata.**  
[CS-33](notes/plans/http2-full-review-implementation-plan.md#L1415) preserves an earlier error-bearing GOAWAY over a subsequent `NO_ERROR`. That is reasonable for diagnostic text, but a subsequent lower last-stream ID must still take effect. [Session.h:2616](src/include/baselib/http2/Session.h#L2616) already maintains the minimum. Track the effective last ID independently of the preferred diagnostic cause and test decreasing IDs.

Also specify cause delivery for submissions rejected through [failSubmission()](src/include/baselib/http2/Http2ConnectionTask.h#L1231), which currently bypasses `closeStream()` entirely.

## 3. Remaining protocol and test-plan problems

These are smaller, but I would include them in the same revision.

| Location | Remaining issue | Correction |
|---|---|---|
| [CS-23:324](notes/plans/http2-full-review-implementation-plan.md#L324) | TLS ending classification uses direct transport-error comparisons and potentially platform-specific error text in golden files. | Use shared portable predicates and stable ending categories. |
| [CS-24:431](notes/plans/http2-full-review-implementation-plan.md#L431) | The stalled peer does not specify how a 1 MB upload gets enough flow-control credit to finish. The ordinary session also lacks the probe's guaranteed small send buffer. | Specify stream and connection `WINDOW_UPDATE` handling after release and establish the stall deterministically. HTTP/2 starts with 65,535 octets of credit at both levels under [RFC 9113 §6.9.2](https://www.rfc-editor.org/rfc/rfc9113.html#section-6.9.2). |
| [CS-25:698](notes/plans/http2-full-review-implementation-plan.md#L698) | The waiting-request test asks for every timeout kind. Response-header and idle timers cannot expire while acquisition is still pending. | Test total timeout and cancellation while waiting. Exercise the other timers after submission. |
| [CS-28:935](notes/plans/http2-full-review-implementation-plan.md#L935) | The HTTP/1.1 driver does propagate the supplied cancellation reason to the sink. | Correct the wording and verify the resulting error code. |
| [CS-30:1154](notes/plans/http2-full-review-implementation-plan.md#L1154) | The explicit `:443` wire guard lacks a way to connect to an ephemeral test listener while retaining that authority. | Specify a connection override or use an isolated serialization probe. |
| [CS-38, P5](notes/plans/http2-full-review-implementation-plan.md#L247) | Literal spaces in request targets produce malformed request lines. Duplicate generated framing fields remain a compatibility exception. | I would reject literal spaces and conflicting framing fields. If compatibility must prevail, document the remaining defect explicitly. [RFC 9112 §3.2](https://www.rfc-editor.org/rfc/rfc9112.html#section-3.2) prohibits whitespace in request targets. |
| [CS-39:2025](notes/plans/http2-full-review-implementation-plan.md#L2025) | The Host character blacklist still accepts invalid authorities such as `example.com:notaport` and `[broken`. | Validate the authority grammar, including brackets and port syntax, according to [RFC 9110 §7.2](https://www.rfc-editor.org/rfc/rfc9110.html#section-7.2). |
| [CS-39:2031](notes/plans/http2-full-review-implementation-plan.md#L2031) | Joining every repeated field outside a fixed exclusion list is too broad. `Content-Range` is one omitted example. | Combine fields where their semantics permit it. Preserve or reject other repeats. [RFC 9110 §5.3](https://www.rfc-editor.org/rfc/rfc9110.html#section-5.3) conditions combination on preserving semantics. |
| [Test modules](notes/plans/http2-full-review-implementation-plan.md#L139) | `apps4` is already reported at 49.1 MB and is assigned a new test. `httpclient12` also receives an exception to the stated headroom rule. | Reconcile these assignments with [src/utests/AGENTS.md](src/utests/AGENTS.md#L22). Use siblings where necessary. |
| [Common loop](notes/plans/http2-full-review-implementation-plan.md#L61) | The instruction to stop after step 7 without commit permission conflicts with §5 saying that work continues across change-sets using patches. | Specify explicitly whether authorization to implement the entire plan allows continued uncommitted work. |

## 4. Where Opus correctly challenged my original review

**M02 — I was wrong about the SETTINGS acknowledgement queue.**

My original review inferred ordering from the engine's general control-frame queue. The actual implementation puts SETTINGS acknowledgements into [m_headerBlockQueue](src/include/baselib/http2/Session.h#L2562), alongside [request header blocks](src/include/baselib/http2/Session.h#L3985).

Opus's explanation is correct. The revised wording accurately describes the ordering change. I withdraw my original technical objection.

I also agree with the following changes.

- Extending the test peer first and moving the resolver fix immediately afterward.
- Keeping the existing programmatic-profile capabilities deliberately covered by CS-12.
- Separating shared-core gates and introducing the three gcc release checkpoints.
- Checking the repaired status line without suppressing genuine parser errors.
- The Safari `NoPing` draining approach.
- The additional server-size boundary correction.
- The revised Firefox `:path` treatment and distinction between Chromium insertion order and output order.

I independently recalculated all the hashes and ordering examples in Appendix B.2 from the specified algorithm, including the two additional distinguishing cases. They matched.

I also verified that Appendix C contains **26 taken, 15 in part and 1 not taken**, totaling 42, and that the module table reserves eleven new modules. Those counts are correct. Some of the substantive dispositions still need adjustment as described above.

## 5. The proposed `AGENTS.md` rule

**I support it.**

It establishes an unambiguous authorization boundary for subagents, including reviewers, forks and parallel workflows. The accompanying worktree wording is consistent with it.

One minor refinement would be to clarify that “serially” refers to delegation and agent orchestration. Otherwise someone could interpret it as overriding the separately permitted parallel execution of test modules.

The rule, accompanying edits and version 2.19 are **already present in the uncommitted [AGENTS.md](AGENTS.md#L97)** in the current working tree. The file remains below its 500-line limit.

## Overall verdict

| Area | Assessment |
|---|---|
| Scope and coverage | Comprehensive |
| Architecture | Largely appropriate |
| Change-set ordering | Good |
| Existing-test inventory | Substantially improved |
| Browser fidelity safeguards | Good |
| Concurrency and lifecycle correctness | Further corrections required |
| Regression-test specifications | Several incorrect assumptions remain |
| Readiness for autonomous implementation | **Not yet ready** |

My recommendation is to retain the existing change-set structure and incorporate the corrections above in one revision, starting with **B08, B04, B06, H09, M03 and H06**. These have the greatest potential to leave real defects behind or cause the implementing agent to stop on an invalid test.

I would not reopen the agreed architectural decisions or require a broader redesign.

This review was read-only. I performed static analysis and small independent calculations. I ran no builds, test suites or gates, started no subagents and changed no files.

---

# The follow-up to the answer, 2026-12-29

I agree with nearly all of Opus’s latest response. **I would authorize the plan revision, with a few specific amendments.** There is no need to reconsider the architecture or implementation order.

## 1. Where I still disagree

### H10 — Refusing `Expect` as a profile default is insufficient

Opus makes a valid point about consistency between direct GET requests and redirected GET requests. However, redirect rewriting has explicit protocol requirements.

[RFC 9110 §15.4](https://www.rfc-editor.org/rfc/rfc9110.html#section-15.4) specifies removing content-specific fields when changing the method to GET or HEAD. These include `Content-Type`, `Content-Encoding`, `Content-Language`, `Content-Location`, `Content-Length`, `Digest` and `Last-Modified`.

Refusing `Expect` alone leaves the other fields unresolved.

**My recommendation:**

- Refuse `Expect` as an unconditional profile default.
- Enforce the prohibition on `Expect: 100-continue` for bodiless requests regardless of its source.
- Suppress content-specific fields after profile merging when a redirect drops the body.
- Preserve ordinary direct-request behavior and body-preserving redirects.
- Test custom profiles, multiple redirects and retries.

This is a small extension to CS-30.

### M15 — Spaces in the legacy client's path

I maintain my recommendation to reject literal spaces.

The legacy client writes paths verbatim in [SimpleHttpTask.h:642–647](src/include/baselib/http/SimpleHttpTask.h#L642). Even HTTP/1.0 explicitly classifies spaces as unsafe URI characters under [RFC 1945 §3.2.1](https://www.rfc-editor.org/rfc/rfc1945.html#section-3.2.1).

A literal space produces a malformed request line. There is no requirement that it enable a second request before it qualifies as a defect.

| Option | Consequence |
|---|---|
| Reject literal spaces | Existing callers passing malformed paths must encode them as `%20`. |
| Preserve and document | Existing compatibility remains, alongside a known protocol defect. |
| Automatically encode | Changes caller-supplied request targets and potentially their semantics. |

I recommend rejection. I would reverse that recommendation if an existing supported integration demonstrably depends on literal spaces.

If maintaining legacy compatibility is your priority, Opus's alternative is defensible as an explicitly accepted limitation.

### M15 — Contradictory Content-Length

I agree with rejecting contradictory lengths, but matching lengths also need handling.

I rechecked [Client_SimpleHttpRequestFramingTests](src/utests/utf_baselib_http/TestClientHttpTasks.h#L1883). Its comment describes how duplicate lengths arise. **The test never supplies a duplicate Content-Length or asserts that duplicates must be preserved.** It asserts the placement of ordinary custom fields before the generated length.

There is consequently no existing test requirement to preserve duplicate lengths.

The revised rule should be:

- Reject malformed or contradictory caller-supplied lengths.
- Emit exactly one Content-Length when a matching length is supplied.
- Compare field names case-insensitively.
- Reject caller-supplied `Transfer-Encoding`, which this HTTP/1.0 serializer cannot implement.

The last point also follows from [RFC 9112 §6.1](https://www.rfc-editor.org/rfc/rfc9112.html#section-6.1).

## 2. Where I agree, with qualifications

| Finding | Assessment |
|---|---|
| **H09 — Silent connection** | Fully agree. End the check completely on qualifying activity. |
| **H06 — Pool regression** | Fully agree. Correct both tests and audit the remaining regression expectations. |
| **M03 — Late connection** | Fully agree. |
| **B08 — Gateway limit** | Agree with the reservation solution. I can accept Medium severity given the unusual precondition, provided the potential loss of a completed operation's response is recorded. |
| **B06 — Request lifetime** | Fully agree with fixing both remaining paths. |
| **B04 — Cancelled waiters** | Agree with polling and correcting the timing contract, provided your decision was about timely removal rather than a hard wall-clock deadline. The token must also be safe under the pool lock. |
| **AGENTS.md clarification** | Agree. The proposed sentence removes the ambiguity. |

### One qualification concerning B08

The capacity is 16,384 **tracked entries**, which need not all correspond to simultaneously active gateway requests. The table can also contain unregistered early responses.

I would describe the defect as requiring table saturation, with potentially serious consequences for an affected request. The precise severity label matters less now that we agree on the fix.

## 3. Rechecking every red-test expectation

**I strongly support this additional review.** It is probably the most valuable part of Opus's latest proposal.

I would explicitly require each planned regression to be checked against the code that will exist **immediately before its change-set**, including preceding change-sets.

For every proposed test, verify:

1. The setup actually reaches the defective path.
2. The stated old behavior follows from the implementation.
3. The existing fixture can produce the required conditions.
4. The expected failure is deterministic where claimed.
5. Earlier change-sets have not already corrected the behavior.
6. The corrected assertion distinguishes the intended fix from unrelated failures.
7. Controls and regression-only cases are classified correctly.

For example, [CS-25 line 701](notes/plans/http2-full-review-implementation-plan.md#L701) specifies a test that expects repeated calls to `canRewind()`. The current [findDispatchable()](src/include/baselib/httpclient/ConnectionPool.h#L1761) only makes that call when a connecting entry is eligible for preface dispatch and `ridePreface` is enabled. Merely observing repeated calls to `state()` does not establish those conditions.

This illustrates why checking the failure mechanism matters.

The audit can remain static, with small probes where necessary. No heavy gates or builds are warranted during plan revision.

## 4. What I would send back to Opus

> Yes, revise the implementation plan, save Astra's second review alongside it, and add the proposed clarification to AGENTS.md. No implementation, builds, heavy gates or commits.
>
> Incorporate the agreed corrections and systematically recheck every planned red-test expectation against the implementation that will exist immediately before its change-set.
>
> For H10, refuse Expect as an unconditional profile default and also prevent profile merging from restoring content-specific fields after a body-dropping redirect. Cover retries and subsequent redirects.
>
> For the legacy client, reject literal spaces in request targets, reject malformed or contradictory Content-Length values, emit exactly one matching length, and reject unsupported Transfer-Encoding. The existing framing test does not require duplicate lengths.
>
> For B04, describe 250 ms as the maximum scheduled maintenance interval and ensure cancellation checks cannot violate the pool-lock rules.
>
> For B08, use the existing table for atomic admission and cover saturation, early responses and the complete cleanup lifecycle.
>
> Reconcile Appendix C and all affected decisions, work orders, test descriptions and acceptance criteria. Collect the results into one revision and report all remaining disagreements together.

**Overall, I think Opus and Astra have converged on the substantial issues.** The remaining differences are narrow enough to settle in this revision. I would review the resulting changes specifically for residuals, regressions and completeness of the red-test audit before starting implementation.

I made no file changes and ran no builds or tests.
