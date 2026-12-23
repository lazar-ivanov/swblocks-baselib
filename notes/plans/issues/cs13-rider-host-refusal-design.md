# CS-13 — the preface rider and a caller's `Host`: design note

**Date:** 2026-12-22. **Status:** revision 4, agreed: review Round 3 agreed that Q1 to Q3 could be put once its four
text findings were folded, and they were, as worded. **All three questions were taken on 2026-12-22, as recommended
(§9): the method and `Transfer-Encoding` fold into the one rule, no end-to-end module, and an agreeing `Host` goes out
as the URL's authority.** So the shared header is `http/RequestFields.h`. Revision 3 folded Round 2's findings, and
revision 2 rewrote §1 to §9 for the maintainer's second answer (§1) and for Round 1's other findings
(`http2-l0-state/l7/reviews/cs13-unit-review.md`). **Landed 2026-12-23, in CS-13's one commit (§10, As built)**, after
three rounds of code review; the code review put one more question to the maintainer, taken on 2026-12-22 (§7).

**Why it exists:** L7-F's code review found it (its CP1-1, `http2-l0-state/l7/reviews/l7f-unit-review.md`, "Code Round
1"), and the maintainer answered "Fix next, own change-set" on 2026-12-22. This note settles the shape (the plan's order
line, `notes/plans/http2-l7-execution-plan.md`; the L7-F note's §8). It is a core change-set: its code changes both
drivers' submit, which every request takes, so it is gated on the whole suite.

## 1. The goal

A request whose `Host` names another authority than its URL, repeats `Host`, or carries a `Host` which is not a host
and an optional port is refused on every connection, and refused the same way: at submit, before a byte is written,
with a message which names no protocol - over HTTP/1.1 as over HTTP/2, on the preface's rider or not.

**Taken by the maintainer on 2026-12-22, put a second time:** "One rule, both protocols". The first answer, "Fix next,
own change-set", was given to a question which assumed that HTTP/1.1 legitimately carries such a `Host`. Review Round 1
(R1-1, `http2-l0-state/l7/reviews/cs13-unit-review.md`) found that it does not, and the question was put again with
that said. The rule is the RFCs':
- RFC 9112 §3.2: "If the target URI includes an authority component, then a client MUST send a field value for Host
  that is identical to that authority component", and a server answers 400 to more than one `Host` and to an invalid
  one;
- RFC 9113 §8.3.1: "Clients MUST NOT generate a request with a Host header field that differs from the ":authority""
  (both stored under `http2-l0-state/logs/l7/cs13/review/sources/` and `logs/l7/f/review/sources/`).

Both drivers take the URL as the target URI, so the URL's authority is the request's, and a `Host` which disagrees is
the caller's error on every connection.

## 2. What exists today

- **The HTTP/2 driver refuses it, at submit.** `Http2ConnectionTaskT::submit( )` translates the request synchronously
  (`toSessionRequest( )`, `Http2ConnectionTask.h:3001-3040`, `:3446-3462`). Its `Host` arm refuses more than one
  `Host`, one which is not an authority, and one naming another authority than the URL, with `ArgumentException`, and
  drops one which agrees (`:3384-3433`, with `tryParseHostField( )` and `isSameAuthority( )` at `:3137-3183`). Its
  messages say "An HTTP/2 request carries …".
- **The HTTP/1.1 driver sends it unchecked.** It adds its own `Host`, the URL's authority, only when the request has
  none (`Http1ConnectionTask.h:534-540`), and its `submit( )` validates nothing of the headers
  (`:2409-2450`). The serializer refuses only what could split the message (`Http1Codec.h:1294-1339`).
- **So the outcome depends on the protocol** - and on a negotiating session on whether the request was a connection's
  first: the preface's rider goes to the HTTP/2 driver before ALPN has decided (`ConnectionPool.h:1742-1764`), so
  there the request is refused even when the server speaks HTTP/1.1, where a later request on the same origin is sent.
- **A throw from submit is the request's fault.** `HttpClientRequestTaskT` fails the request non-retryable and leaves
  the connection poolable: "a retry would only reproduce the same exception on the same request, on any connection"
  (`HttpClientRequestTask.h:946-960`). Once both drivers refuse, that sentence is true on every connection, the
  rider's included.
- **Observed.** L7-F's first red run at the parent (18:03 on 2026-12-22, its log since overwritten by the 18:07 rerun)
  failed its HTTP/1.1 cross-origin case through the rider, as L7-F's `TestSessionHeaderWire.h:45-49` records. CS-13's
  own red at `cebdd6f` measures the behaviour (§6).

## 3. The design

### 3.1 The rule is stated once, in `http/`

A small header holds the rule as generic HTTP, which both `httpclient/` and `http2/` already include through
`http/HeaderList.h` *(R1's CP1-1)*. It needs only `core/Uri.h` and `http/HeaderList.h`, and stays out of
`http/PreCompiled.h`, as `HeaderList.h` does. Its name is what it holds: `http/HostField.h` for the `Host` rule alone,
`http/RequestFields.h` if Q1 folds the method in *(R2-3)*:
- `tryParse( field, authority )` and `isSameAuthority( authority, url )`, moved from the HTTP/2 driver unchanged;
- `chkRequestHost( url, headers )`, which throws `ArgumentException` for each of the three cases, with messages
  which name no protocol and never echo the field:
  - "A request carries more than one Host field";
  - "A request carries a Host field which is not a valid host with an optional port";
  - "A request carries a Host field which names a different authority than its URL".
- A fake template, `HostFieldT< E = void >`, as the header-only idiom requires.

### 3.2 Both drivers call it at submit

- **The HTTP/2 driver**'s `Host` arm calls `chkRequestHost( )`, then drops the `Host` which agrees, as today. Its
  three refusals keep their substrings, which `utf_baselib_h2client8`'s boundary cases match ("names a different
  authority", "is not a valid host"); no case matches the old "An HTTP/2 request carries" prefix.
- **The HTTP/1.1 driver**'s `submit( )` calls it FIRST, before its sink and BodySource early returns and before it
  takes its lock *(R2-6)*: a pure function of the request, so a refusal is a throw, as on HTTP/2, and the request task
  fails the request non-retryable and keeps the connection (`HttpClientRequestTask.h:938-960`). Not a render failure
  on the strand, which is answered retryable (`Http1ConnectionTask.h:698-708`) and would spend the retry budget on a
  request no connection can carry. A `Host` which agrees is sent as the caller wrote it, unless Q3 takes the URL's
  spelling.
- **The interface says so** *(R2-4)*: `ClientConnection::submit( )`'s comment gains that it throws for a request no
  connection can carry, which the request task treats as the request's fault.
- **Who else calls submit.** In the library only the request task (`HttpClientRequestTask.h:938`): `SimpleHttpTask`
  does not use the driver, and the pool's stubs only implement `ClientConnection`. Of the test files which call it,
  only `utf_baselib_h2client2`'s sets a `Host`, through the HTTP/2 path, whose throws are unchanged (review Round 2).

### 3.3 What does not change

- **The pool and the rider.** The rider's refusal at submit is now the refusal every connection makes, so nothing
  about when a request rides changes, and the HTTP/1.1 fallback still costs one bounce and one attempt.
- **The session.** Its computed `host` marker is always the hop's own authority, and a cross-origin hop drops a
  caller's `Host` (L7-F's §3.7a).
- **A `Host` which agrees**, spelled any way `isSameAuthority( )` accepts - `example.com:443` against
  `https://example.com/` included.

### 3.4 What changes for a caller

A caller who sends a `Host` naming another authority over HTTP/1.1, cleartext or TLS, is refused where it was sent.
"Connect to one address, ask for another authority" - virtual-host testing, curl's `-H 'Host: …'` - would be an
explicit option when a caller needs it, with its own design, and is not this change-set's.

### 3.5 The other direction, named so that no later round finds it new *(R1's CP1-2)*

The HTTP/1.1 driver refuses two things the HTTP/2 driver sends:
- **A caller's `Transfer-Encoding`** (`Http1ConnectionTask.h:525-531`). The difference itself is the protocols':
  HTTP/2 frames its own data and removes the field as connection-specific (RFC 9113 §8.2.2; `Http2ConnectionTask.h`'s
  `normalizeHeaders( )`, step (1)), while HTTP/1.1 would have to frame the body chunked, which this driver does not
  do, so it stays. But the HTTP/1.1 refusal is made at render, answered retryable, so such a request spends its retry
  budget first; moving it to `submit( )` with the `Host` rule is §9's Q1 *(R2's CP2-2)*.
- **A method which is not a token** (`Http1Codec.h`, `chkToken( method )` in `serialize( )`, also at render). RFC
  9110 §9.1 makes a method a token on every protocol. Over HTTP/2 nothing checks the method's bytes: the engine checks
  only that it is not empty (`Session.h:1025-1031`), and HPACK encodes any octets. RFC 9113 §8.2.1 makes a field
  value with CR, LF or NUL malformed, and names unvalidated values as a request-smuggling risk where a message is
  forwarded over HTTP/1.1 *(R2-3)*. This is the same class as `Host`'s, and is §9's Q1.

## 4. The alternatives

- **The rider does not carry such a request (revision 1's (A)).** HTTP/1.1 would send it and HTTP/2 refuse it, so the
  outcome would still depend on the protocol, and the HTTP/1.1 path would stay outside RFC 9112 §3.2. Not taken.
- **Record it as accepted.** Not taken.

## 5. Where the code goes

- `http/HostField.h`, new - `http/RequestFields.h` if Q1 folds the method in (§3.1).
- `http2/Http2ConnectionTask.h`: the `Host` arm calls it; `tryParseHostField( )` and `isSameAuthority( )` move out.
  Under Q1, `submit( )` also refuses a method which is not a token.
- `httpclient/Http1ConnectionTask.h`: `submit( )` calls it first (§3.2). Under Q1 the driver's `submit( )` checks the
  method first, and `Http1RequestSerializer::serialize( )` keeps its own check, which `TestHttp1Codec.h` pins; the
  `Transfer-Encoding` check moves from `serializeRequestHead( )` to `submit( )`. Under Q3 the render sends an agreeing
  `Host` as the URL's authority.
- `httpclient/ClientConnection.h`: `submit( )`'s interface comment (§3.2, R2-4).
- `httpclient/HttpClientRequestTask.h`: none for the `Host` rule, whose comment holds as it stands. Under Q1's
  `Transfer-Encoding` fold, the catch's comment gains "or one its protocol cannot carry, where a retry stays on that
  protocol's connections for the key".

## 6. Tests

- **The rule**, pure: each of the three refusals with its message, an agreeing `Host` in each spelling the HTTP/2
  boundary cases list, and no `Host`.
- **The HTTP/1.1 driver refuses at submit**: each of the three throws `ArgumentException` from `submit( )` and nothing
  is written; an agreeing one is sent as written. Red at `cebdd6f`, which sends them.
- **The HTTP/2 refusals keep their reasons**: `utf_baselib_h2client8`'s boundary cases keep their outcomes and
  assertion counts; one new assertion beside them shows that the message names no protocol *(R2-6)*.
- **The request task's catch, run** *(R2-1)*. Both drivers now depend on it, and no case drives a throw from
  `submit( )` through the request task: its probes never throw, the HTTP/2 refusals are tested on `toSessionRequest( )`
  directly, and `utf_baselib_h2client7`'s throwing initiator calls the driver directly. So one case drives the real
  request task over the real pool, whose stub connection's `submit( )` throws: the request fails non-retryable with
  that exception, its slot is returned, and the connection is still the pool's. It goes to `utf_baselib_h2client4`,
  26.2 MB at a64 clang debug, which has the real pool and its stub factory.
- **Where the rest goes.** The HTTP/1.1 driver's cases and the pure ones go to `utf_baselib_httpclient11`, 30.71 MB at
  a64 clang debug, about 34 to 36 MB on `win-x86-*-debug`, which already pays for the cleartext driver and its
  establisher; `…httpclient7` is near the target on x86 by `…httpclient11`'s own main *(R2-2)*.
- **End to end** is §9's Q2.
- **Under Q1:** the HTTP/1.1 driver's `submit( )` refuses a non-token method and a `Transfer-Encoding` with a throw, and
  nothing is written; the HTTP/2 driver's `submit( )` refuses a non-token method; and
  `Http1Driver_RequestsThisDriverRefusesTests`' Transfer-Encoding block expects the throw.
- **Under Q3:** an agreeing `Host` spelled otherwise - `Example.com:443` against `https://example.com/` - goes out as
  the URL's authority, in the caller's position, in place of "sent as written" above.

## 7. Sizes

The cases go to modules well under the 40 MB target; `http/HostField.h` is a few dozen lines. An end-to-end module, if
Q2 takes one, is about 45 MB at a64 clang debug with one TLS session case, over the target from its first case.

*2026-12-22, from the code review (CR1-2): "well under" was not true of `utf_baselib_h2client8`. It is 33.72 MiB at
a64 clang debug, about 38.8 to 42.1 MiB on `win-x86-*-debug` by the L7 plan's ratio (inferred), and its main closed
it to further cases, as `AGENTS.md`'s "never to one already at or near it" does. The HTTP/2 case is pure and costs
43,392 B there, where a sibling would pay the ~21 MiB floor. Put to the maintainer that day, who took "Keep it": the
case stays, and the main now says what its rule protects - a further case which needs more than the module already
instantiates goes to a numbered sibling.*

## 8. Validation

By the plan's rule for a core change-set (§3 there, Decision 4):
- clang debug through the review loop; the modules whose cases it adds or changes built once at gcc release before the
  first round;
- reds at `cebdd6f`: the HTTP/1.1 driver's cases; and controls, one per driver, each with the call taken out;
- before the commit, the affected modules, read by symbol - those whose code calls `submit( )` of either driver or the
  HTTP/2 translation - at gcc release and then clang debug; then the whole-suite gate, gcc debug and clang release;
- **the gate's baseline** *(R1-4)*: no whole-suite capture of `cebdd6f` exists, since L7-F had no gate of its own. The
  baseline is CS-12's change captures (`240f637`), with the 22 modules L7-F changed or added captured afresh at
  `cebdd6f`, at gcc debug and clang release, launched as the change side is;
- 50 runs of the modules whose cases it adds or changes *(R1-6)*; tier 1 refreshed.

**The records**, in the change-set *(R1-5)*: the design, a dated line in §5.5 (HTTP/1.1) and beside §6.5's
"`:authority` replaces `host`" (`http2-design.md:1649`) stating the one rule both drivers keep, and one in §2.2 on
what `http2/` depends on, now `http/`'s new header *(R2-5)*; the plan's order line; the L7-F note's §8 (dated); and a
Windows handoff section asking for the whole suite on every flavor.

## 9. Questions for the maintainer

Ordered by what changes the code most. The `Host` rule itself was taken on 2026-12-22 (§1).

**Q1. The two other request refusals the drivers disagree on (§3.5).** *Taken 2026-12-22: "Fold both".*
- **What it is.**
  - A method which is not a token: RFC 9110 §9.1 makes a method a token on every protocol. HTTP/1.1 refuses one
    which is not, at render, so its retries are spent first. HTTP/2 checks nothing of its bytes, so a method with CR,
    LF or NUL goes out, which RFC 9113 §8.2.1 makes malformed and names as a smuggling risk where the message is
    forwarded over HTTP/1.1.
  - A caller's `Transfer-Encoding` on HTTP/1.1: refused at render and answered retryable, so its retries are spent
    first. S4.3 chose that deliberately - nothing of it was written, so it is provably unprocessed - and
    `utf_baselib_httpclient3`'s `Http1Driver_RequestsThisDriverRefusesTests` pins it. The protocol difference itself
    stays: HTTP/2 removes the field and sends the request.
- **What happens if it is not done.** HTTP/2 keeps sending a method no conforming server accepts, with octets the RFC
  forbids; and on HTTP/1.1 each keeps spending the retry budget: the method on a request no connection can carry,
  `Transfer-Encoding` on one no HTTP/1.1 connection can carry, where a retry stays on the connections its origin
  chose.
- **Risk, complexity and blast radius.** A token check beside the `Host` rule, called at both drivers' `submit( )`, and
  the `Transfer-Encoding` check moved from the HTTP/1.1 render to its `submit( )`. It reaches every request on both
  protocols, under the same whole-suite gate; the shared header is then `http/RequestFields.h`. Folding
  `Transfer-Encoding` changes that pinned case, in a module closed to new slices, from a retryable stream failure to a
  throw at `submit( )`.
- **The undecided part.** Fold both into CS-13's one rule, fold either, or record them.
- **Recommendation: fold both.** The method is the principle just taken, applied to the one other field the drivers
  disagree on, and its HTTP/2 side carries forbidden octets; `Transfer-Encoding`'s move is the same refusal at the same
  point, made once instead of after the retries. It reverses if CS-13 should stay the `Host` rule alone; then both are
  recorded in this note.

**Q2. The end-to-end case (§6).** *Taken 2026-12-22: "Skip it", after the maintainer asked why and was given the case
for each side - the cost of a new 45 MB module against a composition shown in the bug's own place; the four sets of
cases at each enforcement point stand.*
- **What it is.** Whether the rule is also shown through a session, on a negotiating TLS session where the rider and a
  later request meet the same refusal, and where.
- **What happens if it is not done.** The rule is shown at each driver's `submit( )`, which is where it is enforced,
  and the request task's handling of a throw from `submit( )` is shown by §6's new case in `utf_baselib_h2client4`.
  What stays argued is only that the session hands the request task its request unchanged.
- **Risk, complexity and blast radius.** Test code only: a new module of about 45 MB at a64 clang debug, about 52 to
  56 MB on `win-x86-*-debug` (inferred), and its Windows measurement.
- **The undecided part.** A new numbered sibling, or none.
- **Recommendation: none**, given §6's request task case. It reverses if the maintainer wants the rider's refusal shown
  through a session; then `utf_baselib_httpclient14`.

**Q3. The spelling of a `Host` which agrees, over HTTP/1.1 *(R2's CP2-1)*.** *Taken 2026-12-22: "Send the URL's
spelling".*
- **What it is.** RFC 9112 §3.2 asks for a `Host` *identical* to the URL's authority. A caller's `Host` can agree
  without being identical - another case, or the default port spelled out (`Example.com:443` against
  `https://example.com/`) - and HTTP/1.1 sends it as written. HTTP/2 drops it and sends the URL's authority as
  `:authority`.
- **What happens if it is not done.** The rule is kept for meaning, and the bytes stay the caller's on HTTP/1.1.
- **Risk, complexity and blast radius.** In the HTTP/1.1 driver's render, one replacement of an agreeing `Host` by the
  URL's authority, in the caller's position; every HTTP/1.1 request with a caller's `Host` passes through it.
- **The undecided part.** Send the URL's authority, or the caller's spelling.
- **Recommendation: the URL's authority**, which is RFC 9112's "identical" and what HTTP/2 already sends, and what a
  browser sends. It reverses if a caller needs its spelling kept - a server's own `Host` parsing under test - which is
  the explicit virtual-host option §3.4 defers.

## 10. As built (2026-12-23)

*Landed in CS-13's one commit, over `cebdd6f`. §2, "What exists today", describes `cebdd6f`: once this lands it is the
state before CS-13, not the state of the tree.*

- **The rule:** `http/RequestFields.h`, `RequestFieldsT< E = void >`, typedef `RequestFields` (Q1's name).
  - `tryParseHostField( )` and `isSameAuthority( )` moved from the HTTP/2 driver with their bodies unchanged.
  - `chkRequestHost( url, headers )` makes the old arm's three refusals, in its order, with messages which name no
    protocol and echo nothing.
  - `chkRequestMethod( method )` holds a method to RFC 9110's token through `HeaderList::isValidHeaderName( )`, the
    predicate the codec's own `chkToken( )` uses.
- **The HTTP/2 driver:** the `Host` arm calls `chkRequestHost( )` and then drops an agreeing `Host`, as before.
  `toSessionRequest( )` checks the method first, so its `submit( )` throws before a handle is minted.
- **The HTTP/1.1 driver:** `submit( )` checks the method, the `Host` fields and a caller's `Transfer-Encoding` first,
  before its sink and BodySource returns and before its lock. Its render sends the URL's authority as `Host`, in the
  caller's place and under the caller's name (Q3). It only asserts that no `Transfer-Encoding` reached it - a debug
  `BL_ASSERT`, which cannot fire while `submit( )` is the only way in (the code review's P1).
- **The request task and the interface:** comments only. The catch and the refusal branch say which class is which:
  a request at fault is a throw, and is not retried; a well-formed request which this connection cannot carry, a
  streamed body on the HTTP/1.1 driver, is an invalid handle, and is retryable. `ClientConnection::submit( )` says the
  same. That wording, from the code review's CR1-1, supersedes the clause §5 prescribed for the catch: the pool does
  not keep a retry on one protocol's connections, since it chooses a connection by readiness and room, not by protocol.
- **The tests:**
  - `utf_baselib_httpclient11`, `TestRequestFields.h`: the rule's two pure cases, and the HTTP/1.1 driver's two,
    `Http1Driver_SubmitRefusesARequestAtFaultTests` and `Http1Driver_AnAgreeingHostGoesOutAsTheUrlsAuthorityTests`.
    The first was renamed from "…WhatNoConnectionCanCarry…" by CR1-1, since HTTP/2 carries a `Transfer-Encoding`.
  - `utf_baselib_h2client8`, `TestHttp2RequestFields.h`: §6's "one new assertion beside them" became a case of its
    own, `H2Driver_RequestFieldsAreRefusedAsOnEveryProtocolTests`, which carries Q1's method refusals as well. It stays
    in the module by the maintainer's answer to CR1-2 (§7).
  - `utf_baselib_h2client4`, `TestConnectionPoolRequestTask.h`: the real request task over the real pool, whose stub
    connection keeps the rule (§6, R2-1).
  - `utf_baselib_httpclient3`'s `Http1Driver_RequestsThisDriverRefusesTests` expects the throw at `submit( )`.
- **No case is left for the HTTP/1.1 render's failure branch** (`Http1ConnectionTask.h`, the catch around
  `serializeRequestHead( )`), which answers a request it cannot render as a retryable stream failure. The
  `Transfer-Encoding` block was the one case which reached it. Since CS-13 `submit( )` refuses a bad method first, by
  the serializer's own predicate, and the target the serializer checks comes from a parsed URL, whose path cannot
  carry what it refuses (inferred); so the branch is defensive only (the code review's P2).
- **Reds and controls** (`http2-l0-state/logs/l7/cs13/reds/`): at `cebdd6f` the cases which build there are red - the
  HTTP/1.1 driver's two, the HTTP/2 case, and the pinned `Transfer-Encoding` block. Eight controls, each the unit with
  one mechanism taken out and run on its whole module, red only the cases about that mechanism.
- **Sizes**, a64, in MiB of 2^20, against the parent (`http2-l0-state/logs/l7/cs13/sizes-round2.txt`):

  | Module | clang debug | gcc release |
  |---|---|---|
  | `utf_baselib_httpclient11` | 31.39 (+0.68) | 62.91 (+3.41) |
  | `utf_baselib_h2client4` | 28.21 (+1.97) | 58.69 (+5.64) |
  | `utf_baselib_h2client8` | 33.72 (+0.04) | 66.34 (+0.40) |
  | `utf_baselib_httpclient3` | 40.65 (+0.05) | 84.64 (+0.25) |

  `h2client4` instantiates the request task for the first time. On `win-x86-*-debug`, by the L7 plan's 1.15 to 1.25
  (inferred): `httpclient11` about 36.1 to 39.2, `h2client4` about 32.4 to 35.3 and `h2client8` about 38.8 to 42.1.
- **Validation** (`http2-l0-state/logs/l7/cs13/`):
  - the 22 modules read by symbol (`affected/matrix-modules.txt`), at gcc release and then clang debug: 168 of 168
    cases in each cell, every module clean, with no warning; the gcc release cell built the tree one comment line
    before CR2-1 (`HttpClientRequestTask.h`, its line count kept), the one file its recorded tree differs from the
    commit in;
  - the whole-suite gate, gcc debug and clang release, against §8's composite baseline: nothing moved but CS-13's six
    new cases, the pinned `Transfer-Encoding` block's assertions (14 to 11), and at clang release
    `BaseLib_Base64UrlTests`, a randomised case on the committed nondeterministic list, in a module CS-13 does not
    reach;
  - 50 runs each of the four modules whose cases changed, all clean;
  - tier 1: before its refresh, exactly the unit's ten reports - six cases added, two changed, two helper namespaces
    added - and PASS after it.
