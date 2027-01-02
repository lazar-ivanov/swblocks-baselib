# L7-G — the fidelity report: design note

**Date:** 2026-12-23. **Status:** revision 3, **agreed.** Review Round 2 agreed to the note once its five findings,
LG2-1 to LG2-5, were folded as worded, and they are. Revision 2 folded Round 1: LG1-1 to LG1-12 and both proposals
(`http2-l0-state/l7/reviews/l7g-unit-review.md`). **Both questions were taken on 2026-12-23 (§9):**
- **Q1 is (c):** the connection publishes what it sent, and the report is on each response.
- **Q2 is read back from the hello.** It was put again after Round 1's LG1-1 showed that its first premise was wrong.

§8 has the order of the work. **Step 1, CS-16, landed 2026-12-23, in its one commit (§8, step 1's As built).**
**Step 2, the report, landed 2026-12-24, in its one commit (§8, step 2's As built).**

**Since CS-52 of `../http2-branch-review-implementation-plan.md` (2027-01-02)** the report is logged at trace level by
default, and `FidelityReports::logLevel( )` sets another level for the process, or turns it off (ISSUE-2 in
`README.md`). Where the text below says "debug level", it says what was so before.

## 1. The goal

Design §6.6 (`http2-design.md:1674-1682`):

> Available on the connection and on each response, and logged once per profile and backend at debug level. It
> states: the profile and its grade; the TLS backend and version; every knob as `Honored`, `Approximated` or
> `Unsupported`, with the reason; **the JA3 and JA4 computed from the ClientHello actually sent**; the HTTP/2
> fingerprint of the frames actually sent; the `accept-encoding` actually sent; the deviation list.
>
> This report is what D3's "honest reporting" means in practice.

The plan's L7-G row (`http2-l7-execution-plan.md:663`) adds five things:
- **"On the connection" is this note's to shape (F4).** The row names two shapes: (a) an accessor on
  `ClientConnection`, and (b) a carrier published the way CS-9 publishes the negotiated protocol (G6).
- **The `accept-encoding` deviation is computed per request**, from what was sent (F17).
- **A refusal reads "not available".** When L7-D's reader refuses our own opening, the report says the fingerprint
  is not available, and the connection is not failed.
- **The deviations L7-F left to the report** (§3.5).
- **A numbered sibling of its own,** the next free number: `utf_baselib_h2profiles5`.

**Everything below serves one property: the report states what was sent, not what was asked for.** A report built
from the profile alone would restate the request. The report exists to check it.

## 2. What exists today

At `ecd055d`. Paths are under `src/include/baselib/` unless they name a test.

- **The response's slot is there and nothing fills it.**
  - `httpclient/ClientTypes.h:615-622` holds `m_impersonationReport` as an `om::Object`. Its note: the consumer
    reads it with `om::qi< ... >`, which keeps the HTTP layer free of the report's type.
  - The getter is at `:711` and the setter at `:716`.
  - The only reader is a test, which checks it is null (`utf_baselib_httpclient/TestClientContracts.h:819`).
- **The connection carries no report, and captures nothing.**
  - `ClientConnection` (`httpclient/ClientConnection.h`) has `negotiated( )` (`:382`): pure, and safe from any thread
    at any time.
  - Eight classes implement it outside the two drivers. The plan names seven; CS-13 added an eighth,
    `utf_baselib_h2client4/TestConnectionPoolRequestTask.h:83`.
- **CS-9's publication** (`httpclient/ClientConnectionTaskBase.h`):
  - `m_negotiated` (`:425`), the flag `m_isNegotiatedPublished` (`:433`) and `m_unsettled` (`:442`);
  - `publishNegotiated( )` writes the value, then sets the flag (`:758-765`);
  - `continueAfterConnected( )` checks the floor, publishes, and hands over (`:767-796`);
  - `negotiated( )` loads the flag first (`:883`);
  - the HTTP/2 driver delegates to it (`http2/Http2ConnectionTask.h:3117`), and the HTTP/1.1 driver holds the value
    const from its construction (`httpclient/Http1ConnectionTask.h:180`, `:295`, `:2612`).
- **The ClientHello capture exists, and nothing arms it.**
  - `tasks/AsioSslStreamWrapper.h`: the buffer is at `:116`, and the callback at `:377-426` keeps the first ClientHello
    only (a HelloRetryRequest's second is not the one JA3 and JA4 are defined on).
  - `enableClientHelloCapture( )` arms it (`:1050`), and `getCapturedClientHello( )` reads it (`:1066`).
    `getNegotiatedVersion( )` (`:996`) and `getNegotiatedCipher( )` (`:1018`) sit beside them.
  - Only tests call it. Its own comment names this report: capturing "is what makes a fidelity report state what was
    actually sent rather than what was requested" (`:372-373`).
- **The ALPN offer is made per attempt,** in `beginPreHandshakeStage( )` (`ClientConnectionTaskBase.h:674-681`).
  That is the one place which runs on each attempt, before the handshake, with the attempt's own stream; a retry
  builds a new stream and enters it again.
- **The HTTP/2 opening is one write, and its bytes are not kept.**
  - The class note: the preface, the SETTINGS, the connection WINDOW_UPDATE, the PRIORITY frames and the first
    request's HEADERS leave in a single write (`Http2ConnectionTask.h:157-168`).
  - `pumpWrites( )` clears `m_writeBuffer` on every pump (`:1726-1763`). `onWriteScheduled( )` (`:1721`) is a test
    hook.
  - `onHeaderBlocksProduced( )` (`:786-815`) runs after each `produce( )`. `produce( )` takes the whole header block
    queue, so a stream marked there has its whole block in the write about to go out.
  - `Ready` is published (`:2814`) before the first write (`:2833`). If no request is waiting at that moment, the
    first write carries no HEADERS, and the opening ends in a later write.
- **The HTTP/2 fingerprint reader** (`http2/Fingerprint.h`, L7-D):
  - incremental (`feed( )` `:359`, `isComplete( )` `:411`, `parts( )` `:420`) or whole (`parse( )` `:438`, `:462`), and
    `render( )` (`:471`);
  - the parts are held in the profile's own types (`:205-235`), so a profile and what was sent compare field for
    field;
  - it refuses our own opening in five named cases (`:180-193`), which a caller reads as "not available".
- **JA3 and JA4** (`httpclient/impersonation/TlsClientHello.h`): the parsed ClientHello (`:47-80`), the fingerprint
  (`:86`) and `computeFingerprint( )` (`:868`). No production header includes it.
- **On the HTTP/1.1 fallback, the stream moves** (`ClientConnectionTaskBase.h:719-735`). It goes to the HTTP/1.1 driver
  the session's factory builds (`httpclient/ClientSession.h:2748-2778`), and any ClientHello it captured goes with it.
  That driver has no write hook.
- **The profile, at the connection.**
  - The registry's TLS entry is the context and the ALPN offer (`ClientSession.h:2176-2180`). The connection factory
    installs it by the key's name (`:2885-2889`).
  - The grade and the deviations are on the `BrowserProfile` (`impersonation/BrowserProfile.h:51-84`). The session
    holds the one it last applied (`ClientSession.h:2617`).
- **The TLS knobs** (`impersonation/TlsClientProfile.h:64-96`): four lists, the ALPN list and five switches.
  - The context builder applies every one or refuses the profile (`impersonation/TlsProfileContext.h:790-809`).
  - Its stated approximations: session tickets are advertised and never resumed (D22, `:800-804`), and
    `status_request` is "fidelity only", so a stapled response is never evaluated (`:601-604`).
- **The HTTP/2 knobs** (`http2/Http2Profile.h:115-...`). The session appends `SETTINGS_ENABLE_PUSH = 0` when a profile
  leaves it out (`http2/Session.h:1526-1535`). None of the four built-in profiles leaves it out.
- **The `accept-encoding` sent** is the session's, per request: `acceptEncodingValue( )` (`ClientSession.h:667-693`),
  in the request the session sends (`m_request`, `:1262`).
- **The backend is OpenSSL, and nothing reports its version at run time.** `isSupported( )` reads the compile-time
  number (`TlsProfileContext.h:784-786`).
- **There is no log-once utility.** The nearest is CryptoBase's map under a lock, which logs only what it adds
  (`crypto/CryptoBase.h:64-65`, `:1174-1204`).

## 3. The design

### 3.1 What the report states, and where each part comes from

| Part | From | Known |
|---|---|---|
| The profile's id, family and grade | the request's snapshot of the `BrowserProfile` (§3.3) | when the request is planned |
| The TLS backend and its version | `::OpenSSL_version( OPENSSL_VERSION )`, at run time | once |
| The negotiated TLS version and cipher | the stream, after the handshake | per connection |
| JA3, its hash, and JA4 | the ClientHello the stream captured | per connection |
| The HTTP/2 fingerprint | the connection's opening, read by L7-D's reader | per connection |
| Each knob's status | §3.4 | per connection |
| The `accept-encoding` sent | the request the session sent | per request |
| The deviations | the profile's own, and §3.5's | per profile, connection and request |

The run-time version is the library which built the ClientHello; as OpenSSL is linked statically, it is also the
compile-time one.

### 3.2 The connection's half: what it captures, and how it publishes it (step 1, CS-16)

**The connection knows things nothing else can:** the ClientHello OpenSSL wrote, the version and cipher it settled
on, and the bytes of the opening. It captures them only when asked, and publishes them once.

- **Armed by its configuration.**
  - `ClientConnectionConfig` gains one flag, off by default.
  - The session's connection factory turns it on where the key names a registered TLS profile, beside the profile's
    context and offer (`ClientSession.h:2885-2889`).
  - A connection the session did not shape captures nothing and costs nothing.
- **The ClientHello, on each attempt.**
  - `beginPreHandshakeStage( )` arms the stream's capture beside the ALPN offer, through the TLS stream operations.
    Cleartext has no ClientHello, so there the arming does nothing.
  - A retry builds a new stream and arms it again, so the capture is always the attempt which connected.
- **The HTTP/2 opening.**
  - While the opening is incomplete, `pumpWrites( )` adds each write to the capture, up to and including the frame
    which ends the first request's header block. `produce( )` writes whole frames - the control frames, then the
    header blocks, then DATA - so that frame is found by walking the write's frames, and nothing after it is kept:
    not the request's DATA, which can leave in the same write, and not a later request's headers. *(Corrected with
    CS-16's code: revision 3 said each write was appended whole, up to the write which `onHeaderBlocksProduced( )`
    marks, and so would have kept that DATA.)*
  - Usually that is the first write itself, because of the one-write property.
  - Core parses nothing for this. The bytes are kept, and L7-D's reader reads them later, in the impersonation layer
    (§3.3).
  - **Bound: 64 KB.** An opening which grows past it keeps nothing, and its record says so, so the report reads "not
    available". A browser's opening is a few kilobytes, and the reader's own bound on the decoded first block is 64 KB.
- **The record is one immutable object, `httpclient::ConnectionOpening`.** It holds:
  - the ClientHello's bytes;
  - the TLS version and cipher;
  - the HTTP/2 opening's bytes, or why there are none: over the bound, or a connection which speaks HTTP/1.1.
- **It is published once, the way CS-9 publishes `negotiated( )`:** written on the strand, then an atomic flag is set.
  It is read from any thread, and is empty until it is published. As in CS-9, an assertion that the flag is not yet
  set guards the write, so a route which would publish twice fails in a debug build.
  - **On HTTP/2,** the TLS half is taken when the HTTP/2 driver takes the connection over (`onProtocolNegotiated( )`,
    the continuation of `continueAfterConnected( )`), and the record is published when the opening is complete.
    Every response comes after its own request's HEADERS, so the record is published before any response on the
    connection can complete. *(Corrected with CS-16's code: revision 3 said `continueAfterConnected( )`. Taking it
    on the HTTP/2 path only leaves the establishing task nothing to do but arm, since on the fallback the HTTP/1.1
    driver takes the TLS half off its stream.)*
  - **On the HTTP/1.1 fallback,** the HTTP/1.1 driver builds the record when it is constructed, from the stream it is
    handed. That happens on the strand, before the pool can reach the driver, so the record is held const there, as
    `negotiated( )` already is.
- **It is read through a second interface, which a caller queries.**
  - `httpclient::ConnectionOpeningSource` has one const accessor, safe from any thread at any time. Both drivers add
    it to their interface tables (`Http2ConnectionTask.h:241-245`, `Http1ConnectionTask.h:145-149`, as built).
  - `ClientConnection` does not change, and neither do its eight stubs. A stub answers the query with nothing, just
    as a connection which captured nothing does.
  - This is shape (c), §9's Q1.
- **The request task carries the record to its caller.** `completeResponse( )` (`HttpClientRequestTask.h:1907`) reads
  it off the connection beside `negotiated( )`, before the connection is released (`:1653-1658`). A new accessor on
  the task hands it on, and `ClientResponse` does not change.

### 3.3 The response's report (step 2, L7-G)

The session builds the report in `absorbResponse( )` (`ClientSession.h:1640`), for every response of a session with a
browser profile. It uses the request's profile, the hop's record and the request the hop sent. A session with no
profile sets nothing, as today.

- **The profile is the request's.**
  - `SessionRequestPlan` snapshots the `std::shared_ptr< const BrowserProfile >` at `createRequestTask( )`, beside
    `headerProfile`. The report reads that snapshot, never the session's member: the setter runs between requests
    (`ClientSession.h:232-233`, `:250`), so a response read off the member could be attributed to a later profile.
  - The header part, meaning its knobs and §3.5's per-request deviations, comes from the plan's `headerProfile`.
  - The profile's own `headers:` deviations are reported only while that header layer is the profile's. After
    `profile( HeaderProfile )`, the report says the header layer was replaced.

- **The fingerprints are computed when the report is first read.** Most callers never read it, so they never pay for
  the parse. The one exception is the first report for each profile and backend, which is computed whole for the log
  (§3.6).
- **A missing fingerprint says why, in its own field:**
  - the connection was not one the profile shaped, so it captured nothing;
  - the opening was over the bound;
  - or the connection fell back to HTTP/1.1, so there was no HTTP/2 opening.
- **A hop which got no answer brings no response,** and no report is built for it (`ClientSession.h:1644-1652`).
- **A refusal by either reader reads "not available".** The report keeps the refusal's message, and the response is
  untouched.
- **A redirected request's final response describes its last hop,** both the connection and the request.

### 3.4 The knob statuses

Each status names the source it rests on.

- **Read back: the HTTP/2 knobs the opening carries.**
  - These are the SETTINGS and their order, the connection window update, the PRIORITY frames, the HEADERS priority,
    and the pseudo-header order.
  - The reader's parts are in the profile's own types, so each knob is compared with the profile. It is `Honored`
    where they are equal, and `Approximated`, with the difference, where they are not. One example is a
    `SETTINGS_ENABLE_PUSH = 0` the session appended.
- **Read back: the TLS knobs, from the captured hello (§9 Q2).** Applying a list is not sending it: OpenSSL filters
  what it was given when it writes the hello (the spike record §1, `l7-tls-spike-record.md:29-41`).
  - **The lists:** the TLS 1.2 and 1.3 suites, the groups and their key shares, the signature schemes and the ALPN list.
    Each is compared with the parsed hello's code points.
    - Suites and groups are named by OpenSSL's own lookups: `SSL_CIPHER_find( )` with `SSL_CIPHER_standard_name( )`,
      and `SSL_group_to_name( )`.
    - Signature schemes have no public lookup, so they are named by a table of the 14 the built-in profiles name, in
      the impersonation layer.
    - *These lookups were read from OpenSSL 3.5.4's headers and have not been probed. If they do not name what the
      hello carries, suites and groups get table entries too.* *(Probed 2026-12-23, before step 2's code, against the
      dist's 3.5.4: they named six of the seven suites and seven of the eight groups they were given - the misses
      are 3DES's `0x000a`, which no hello here carries, and `0x9999`, which is no group - on a default context and on
      one configured narrow alike (`http2-l0-state/logs/l7/l7g/step2/ssl-lookups-probe.txt`), so no table entries
      were written. `SSL_group_to_name( )` takes the TLS group id ORed with `TLSEXT_nid_unknown`, since it reads a
      bare value as a NID.)*
    - `SSL_group_to_name( )` is OpenSSL 3.0's. On a build below 3.0 the call is compiled out, and the groups read as
      their numbers. No report is built there, since no profile can be applied below 3.5 (D2), but every module which
      compiles the session compiles the report.
    - Both lookups take an SSL object. The report makes one once, from the TLS context the connection used, and holds
      it until its parts are computed. *(Corrected 2026-12-24, with step 2's code: any SSL object will do, since both
      lookups read OpenSSL's own tables whatever the context was configured with (the probe above). So the report
      makes one from a default client context when its parts are computed, frees it after, and needs nothing of the
      connection's.)*
  - **The statuses.** A list is `Honored` where the hello carries it as the profile names it. It is `Approximated`,
    with the difference, where it does not: the SHA-1 schemes security level 2 keeps out, or a suite whose
    authentication no scheme covers. A code point the lookups cannot name is reported as its number, and its list as
    `Approximated`, rather than guessed.
  - **The extension switches are read back from the hello's extension list** the same way: `session_ticket`,
    `status_request`, the SCT request, padding and `encrypt_then_mac`. Padding fires only on a hello of 256 to 511
    bytes, so where the profile asks for it and the hello is outside that window, padding is `Approximated` with that
    reason.
  - **Two statuses rest on what the wire cannot show.** Session tickets are `Approximated` even when the extension is
    sent: they are advertised and never resumed (D22). `status_request` is `Honored` on the wire, with the note that a
    stapled response is not evaluated.
- **`Unsupported`: design §6.3's rows the build cannot do, in every report,** each with that table's reason
  (`http2-design.md:1577-1582`). These are EC point formats, certificate compression, GREASE, the extension order
  and Chrome's shuffle, ALPS, `delegated_credentials` and `record_size_limit`, and ECH, which the spike record's "no"
  rows add (`l7-tls-spike-record.md:54`).
- **By rule: the HTTP/2 knobs the reader's parts do not carry** (`Fingerprint.h:205-235`). These are the window update
  threshold, the HPACK table size and indexing policy, and cookie crumbling. Each is `Honored` by the session's rule,
  and the report says it is stated, not read.
- **By rule: the header layer.** Each kind's defaults, their order, where the caller's headers are placed, the
  HTTP/1.1 case map and the q-value ladder are `Honored` by the session's rule (design §6.1). §3.5's per-request
  deviations are the exceptions. `accept-encoding` is the per-request part, which §3.1 states as sent.
- **A knob the build cannot do, when a profile asks for it,** is refused when that profile is applied
  (`TlsProfileContext.h:806-807`), so it never reaches a report.

### 3.5 The deviations

- **The profile's own,** which L7-E recorded from each profile's source.
- **Per connection:**
  - an ALPN offer different from the profile's list: the h2-only key's `h2` alone (F11), and the ids §9 Q3's (B)
    dropped (the L7-F note);
  - a SETTINGS entry the session appended;
  - the HTTP/1.1 fallback, where the profile's HTTP/2 layer was not used.
- **Per request:**
  - an `accept-encoding` different from the profile's list (F17);
  - `Content-Length`, and a `Host` without a marker, at the HTTP/1.1 driver's positions (the L7-F note's §3.5 and Q8).
    *Since CS-35 (2026-12-30)* the length only where the kind has no mark for it, and then over HTTP/2 as well.
    *Since CS-52 (2027-01-02)* also the length of a streamed body, and a zero without a body, which the caller gives;
  - *since CS-52 (2027-01-02):* a `POST` or a `PUT` without a body which goes out without the zero that browsers send;
  - `accept-language` past the ladder's end, for a family whose rule is not Chromium's, and the ladder exact only at
    the counts its source recorded (§3.8 and Q5 there);
  - the `sec-fetch-site` rule (§3.10 there);
  - *since CS-34 (2026-12-30):* a default of the profile's which went out with another value, since the caller gave one.

### 3.6 The log

- **Process-wide, once per profile and backend.** A set of (profile id, backend version) sits under a lock, as
  CryptoBase keeps untrusted endpoints. The first report built for a pair is computed whole and logged at debug
  level, and later ones are not.
- **A pair is marked only when its line is written.** While debug logging is off, nothing is computed or marked, so
  turning it on later still logs each pair once. *Since CS-52 (2027-01-02)* that goes for the level which is set. And
  the pair is marked right ahead of its line, as it always was: a line which nobody takes, because no line logger is
  set, counts as written (P40 of `../http2-branch-review-implementation-plan.md`).
- **The key is the profile's id.** A supplied profile which reuses a built-in's id shares that line.
- **It grows by one entry per profile and backend a process applies,** so it is bounded by the profiles the process
  loads, not by its traffic.

### 3.7 The report's type

- **`impersonation::FidelityReport`,** an object behind its own interface id. A caller reads it with
  `om::qi< FidelityReport >( response.impersonationReport( ) )`, which is what the slot's note asks.
- **Typed accessors, and a `render( )`** for the log and for a caller who wants text.
- **No accessor returns the opening's bytes, and `render( )` and the log print only the fingerprint's parts.**
  - The bytes carry the first request's header block, credentials included, and the report is on every response the
    connection carries.
  - The report drops the bytes once its parts are computed.
  - No accessor above the session reaches the record: the report holds it privately until its parts are computed,
    and drops it then. *(Corrected 2026-12-24, with step 2's code, LGC1-6: this said the record stayed reachable
    only below the session, but the report, which a caller holds, keeps it until its first read.)*
- **`render( )` writes the HTTP/2 fingerprint as L7-D renders it,** which is the paper's and TrackMe's convention, and
  it says so. fingerproxy and the nginx module put HEADERS priority fields into the P part, so their strings differ
  from ours on Chrome-like profiles (`Fingerprint.h:120-130`).
- **Immutable once built.** Its parts computed on first read are computed once, and are safe to read from any thread.

## 4. The alternatives

- **(a) An accessor on `ClientConnection`.**
  - It changes both drivers and all eight stubs, among them W18's file (`TestConnectionPool.h:365`), whose fix must
    survive the edit (G5).
  - Core would also have to compute the report, which it can only do through a hook, since the TLS isolation keeps the
    hello parser out of core.
- **(b) A carrier published like CS-9 which holds the computed report.**
  - The same hook is needed: an impersonation function, passed in through the configuration, which core calls on the
    strand once per connection.
  - It computes every profiled connection's report eagerly, for a report on an object no caller of the session can
    reach (§9 Q1).
- **Computing from the configuration instead of capturing.** That restates the request, which is what the report
  exists to check. Refused.
- **Stating each TLS list by a rule.** Applying a list is not sending it (§3.4). A rule would have to model OpenSSL's
  filtering, and could drift from the wire unseen. Q2 took the read-back.
- **Running L7-D's reader in the driver instead of keeping the bytes.** The driver would include `Fingerprint.h`, every
  module which compiles the driver would pay for it, and the parse would run on the strand for a report most callers
  never read. A typical opening is a few kilobytes.
- **Capturing on every connection.** That costs each connection a copy, for a report no session can build without a
  profile.

## 5. Where the code goes

**Step 1, CS-16, core:**
- `httpclient/ClientConnection.h`: `ConnectionOpening`, `ConnectionOpeningSource`, and
  `detail::ConnectionOpeningStreamOps`, the TLS half's stream operations.
- `httpclient/ClientConnectionTaskBase.h`: the flag, and the arming in `beginPreHandshakeStage( )`.
- `http2/Http2ConnectionTask.h`: the TLS half in `onProtocolNegotiated( )`; the opening's capture in
  `pumpWrites( )`, to the frame which ends the first header block; the publication and `opening( )`; the interface
  entry. *(Corrected with CS-16's code, as §3.2 is.)*
- `httpclient/Http1ConnectionTask.h`: the record at construction; the interface entry.
- `httpclient/HttpClientRequestTask.h`: the read in `completeResponse( )`, and its accessor.
- `httpclient/ClientSession.h`: the factory turns the flag on for a profiled key.
- `http2/PreCompiled.h`: `#include <baselib/http2/Fingerprint.h>`, by the umbrella's own rule. This is the plan's
  L7-D row, carried since 2026-12-21, and CS-16 is the next change-set whose gate reaches the umbrella's includers.
  The row carries its dated line since CS-16 landed (2026-12-23).

**Step 2, L7-G:**
- `httpclient/impersonation/FidelityReport.h`, new: the type, its building, the knob table, the read-back of §3.4,
  the deviations and the log.
- `httpclient/impersonation/`: the 14 signature schemes' names, for the read-back. The test header
  `utests/baselib/TlsRegistryNames.h` keeps its own table, so the tests' oracle stays independent of the code it
  checks.
- `httpclient/ClientSession.h`:
  - `SessionRequestPlan` gains the profile's snapshot (§3.3);
  - `absorbResponse( )` sets the report.

## 6. Tests

**Step 1, in a new numbered sibling, `utf_baselib_h2client13`.** The modules holding these fixtures are at 36.7 to
38.0 MB, near the 40 MB target (`h2client`, `h2client2`, `h2client11`). The capture is new API, so no case compiles
at the parent. Instead, each case is shown red against a control which breaks the property it pins: for example, the
capture ending at the first write rather than at the first HEADERS, the flag ignored, or the record published before
the opening is complete.
- A profiled connection's ClientHello is the one `WirePeer` received, byte for byte. An unprofiled connection has no
  record.
- A retried connection's record holds the hello of the attempt which connected.
- The HTTP/2 opening is the bytes the peer received, up to and including the first request's HEADERS:
  - when that request was waiting at the negotiation;
  - and when it was submitted afterwards, so that the opening ends in a later write.
- An opening over the bound keeps nothing, and says so. The connection carries on.
- The HTTP/1.1 fallback's record has its TLS half, and records that there is no HTTP/2 opening.
- A reader on another thread waits for the publication, then reads, as V01's lesson asks.
- The session's connection factory asks for the capture on a key which names a registered TLS profile, and on no
  other key - the case for which the module includes `ClientSession.h`.

**Step 2, in `utf_baselib_h2profiles5`:**
- For each built-in profile, the report on a response at a loopback peer:
  - the JA4 the peer computes from what it received;
  - the HTTP/2 fingerprint;
  - the knob table, its TLS lists read back. Firefox's and Safari's signature schemes read `Approximated`, naming the
    SHA-1 schemes their own deviations call "named but not sent": two for Firefox, one for Safari
    (`BuiltinProfileDocuments.h:515`, `:723`);
  - design §6.3's rows the build cannot do, `Unsupported` in every report;
  - the deviations.
- The `accept-encoding` sent, with no decoder registered and with one.
- The HTTP/1.1 fallback.
- A refusal reads "not available": a first request whose header block decodes past the reader's 64 KB while its
  bytes stay under the capture's bound.
- The profile is the request's: a request planned before a profile change reports its own profile, and a header
  layer replaced by `profile( HeaderProfile )` is reported as replaced.
- `render( )` and the log print the fingerprint's parts and never the opening's bytes: a request with a cookie and an
  `authorization` field, and a later response's report, which shows neither.
- The log, once per profile and backend.
- A session with no profile sets no report.
- **The 1.1.1w flavor** gets an entry for step 2 in `openssl-1x-flavor-deferral.md`, as L7-E's has: there the group
  lookup is compiled out, and groups read as their numbers.

## 7. Sizes

- **`utf_baselib_h2client13`:** every module which names the TLS session is over 30 MB from its first case (the L7-F
  note's §6). Expect 35 to 40 MB at a64 clang debug, like `h2client11` (38.0). That is about 40 to 50 MB on
  `win-x86-*-debug`, at or over the target, so its main records the reason. *Measured 2026-12-23, at CS-16's final
  matrix: 44,426,296 B (42.37 MiB) at a64 clang debug and 93,419,416 B (89.09 MiB) at gcc release - so about 48.7 to
  53.0 MiB on `win-x86-*-debug`. It is over the estimate because the module also carries the HTTP/1.1 driver, the
  request task and the session's factory, and its main records that.*
- **`utf_baselib_h2profiles5`:** over the 40 MB target from its first case, as `h2profiles4` is (47.8). Its main
  records the reason, and its Windows section the x86 estimate. *Measured 2026-12-24, at step 2's final matrix:
  51,729,352 B (49.33 MiB) at a64 clang debug and 114,533,656 B (109.23 MiB) at gcc release - so about 56.7 to 61.7
  MiB on `win-x86-*-debug`.*
- **Every module which compiles the drivers grows by step 1's capture.** It is a few members and branches, and adds no
  include; the matrix measures it.
- **Every module which compiles the session grows by step 2.** These are `utf_baselib_h2profiles2` and
  `h2profiles4`, and `utf_baselib_httpclient`, `httpclient4`, `5`, `6`, `9` and `10`, which take `FidelityReport.h`
  and both readers.
  - The log path computes the first report whole in `absorbResponse( )`, so each of them instantiates both readers.
  - The tightest on x86 are `httpclient5` and `httpclient10`, at about 55 MB (G7), and `h2profiles2`, at 58.8 to 63.9
    by estimate.
  - The matrix measures them, and step 2's Windows section asks for their x86 sizes.
  - *Measured 2026-12-24, at step 2's final matrix (`http2-l0-state/logs/l7/l7g/step2/sizes/`): at a64 clang debug
    each grew by 0.62 to 1.87 MiB, and at gcc release by 3.16 to 5.74 MiB. The largest are `h2profiles2`, 51.92 MiB,
    about 59.7 to 64.9 on `win-x86-*-debug`; `httpclient4`, 50.35, about 57.9 to 62.9; `httpclient5`, 49.33, about
    56.7 to 61.7; and `h2profiles4` and `httpclient10`, 48.54 and 48.50, about 55.8 to 60.7 and 55.8 to 60.6. By that
    estimate, which is inferred, each is under the 75 MB ceiling and inside the line the maintainer drew for session
    modules on 2026-12-23 - "if it fits without breaching 65K - 70K that's fine too" - so no module was split.
    `h2profiles2`'s upper estimate is at that line's lower end, so the Windows section measures it (V1), and a
    measured size over the line puts the split to the maintainer.*

## 8. The steps, and their validation

1. **CS-16, the capture, as its own unit and commit,** gated on the whole suite. It changes paths every connection
   runs, even with the flag off. By the L7 plan's §3:
   - clang debug through the review loop, and `h2client13` once at gcc release before the first round;
   - before the commit, the modules whose objects carry the changed functions, read by symbol, at gcc release and
     then clang debug;
   - the whole-suite gate, gcc debug and clang release;
   - 50 runs of `utf_baselib_h2client13`, and tier 1 refreshed;
   - its Windows section runs the affected modules on every flavor, and `h2client4` through tier 3's runner, where
     W18's harness race alone reproduced (G5).
   - *As built (2026-12-23):* the capture and its publication are as §3.2 describes, with its two dated corrections:
     the capture stops at the frame which ends the first header block, and the HTTP/2 driver takes the TLS half.
     They are in §5 step 1's files, and `utf_baselib_h2client13` holds the ten cases. Validation
     (`http2-l0-state/logs/l7/cs16/`):
     - each case is red against a control which breaks the property it pins: 11 controls, each red on exactly those
       cases (`reds/summary.txt`);
     - the 27 modules whose objects carry a function CS-16 changes, read by symbol, are green at gcc release and then
       clang debug: 277 of 277 cases, with no warning;
     - the whole-suite gate, gcc debug and clang release, against CS-15's change captures of `ecd055d`: nothing moved
       but the new module, which the baseline does not cover and whose ten cases pass, and, at clang release,
       `BaseLib_Base64UrlTests`, the randomised case;
     - `utf_baselib_h2client13` is 50 of 50 clean. It is 44,426,296 B at a64 clang debug (42.37 MiB) and
       93,419,416 B at gcc release (89.09 MiB). Tier 1 is refreshed.
2. **L7-G, the report,** as its own unit and commit. It changes nothing an unprofiled session runs but the snapshot
   every request's plan copies, which is null there. Its affected modules go at gcc release and then clang debug,
   and `h2profiles5` gets 50 runs.
   - *As built (2026-12-24):* the report, its knob table, the read-back and the deviations are as §3.3 to §3.7
     describe, with the dated corrections of §3.4 and §3.7: the lookups take a default client context, and the
     report holds the record privately until its first read. They are in §5 step 2's files.
     `httpclient/impersonation/FidelityReport.h` is new. In `httpclient/ClientSession.h`, each request's plan
     snapshots the profile and whether the header layer is still the profile's, and `absorbResponse( )` attaches
     the report. Three shapes the note left open:
     - the per-request deviations are facts the session gathers, `SessionHeaders::fidelityFacts( )`, which hold
       no field of the request but the accept-encoding sent, and the impersonation layer words them;
     - the parsed hello is kept among the parts, as code points, and `render( )` does not print it;
     - the debug log's computation never fails a request: a report it cannot compute is logged as such, and its
       pair stays unmarked (code review LGC1-1).

     `utf_baselib_h2profiles5` holds the fourteen cases. Validation (`http2-l0-state/logs/l7/l7g/step2/`):
     - each case is red against a control which breaks the property it pins: 29 controls, each red on the cases
       pinning its property, and every case red in at least one (`reds/summary.txt`);
     - the 9 modules whose objects carry a function step 2 changes, read by symbol, are green at gcc release and
       then clang debug: 165 of 165 cases at each, with no warning (`matrix-final/`);
     - `utf_baselib_h2profiles5` is 50 of 50 clean, at 361 assertions on every run. It is 51,729,352 B at a64
       clang debug (49.33 MiB) and 114,533,656 B at gcc release (109.23 MiB). Tier 1 is refreshed.

## 9. Questions for the maintainer

In the order to take them: Q1 settles what step 1 builds. **Both were taken on 2026-12-23,** as recommended. The
maintainer asked for them before the note's review agreed it. Q2 was put again once Round 1 showed its first premise
wrong (LG1-1).

**Q1. Where the connection's half of the report lives (F4).**
- **What it is.** Design §6.6 says the report is on the connection as well as on each response. Nothing outside the
  pool can reach a connection: the session's two interfaces, `ClientRequestTask` and `ClientSession`
  (`ClientSession.h:148-309`), hand out requests and responses, and never a connection.
- **The three shapes:**
  - **(a)** an accessor for the computed report on `ClientConnection`;
  - **(b)** the computed report in a carrier published like CS-9, built by an impersonation hook the configuration
    passes in;
  - **(c)** the connection publishes what it sent (§3.2), and the report built from it is on each response. Design
    §6.6's "on the connection" is amended to say so.
- **If it is not decided,** step 1 cannot start: the shape is what step 1 builds.
- **Risk, complexity and blast radius.**
  - All three change both drivers, which every `h2client*` and `httpclient*` module compiles.
  - (a) also changes eight stubs and W18's file, and adds a hook.
  - (b) adds the hook, and computes every profiled connection's report on the strand.
  - (c) adds a queried interface and a few members. It keeps the hello parser out of core, as the TLS isolation
    decided, and runs neither reader on the strand. *(Corrected in revision 2, LG1-5: revision 1 said (c) kept "the
    hello parser and the reader out of core, as the TLS isolation decided". The isolation kept `http2/Fingerprint.h`
    in core (`tls-impersonation-isolation-design.md:208-209`), and only the hello parser moved.)*
- **The undecided part** is which shape, and, for (c), the wording of the amendment. That wording, for design §6.6's
  first sentence, is: "Available on each response; the connection publishes what it sent, and the report on each
  response is built from it. Logged once per profile and backend at debug level."
- **Recommendation: (c).** It is F4's own reversing condition: the response's report carries the connection's half,
  and design §6.6 is amended to say so (`plan-fable-r1.md:150-151`). It would reverse if a caller below the session,
  using the pool or the request task directly, needs the computed report on a connection. That points to (b).
- **Taken 2026-12-23 by the maintainer: (c), as recommended.** Design §6.6 carries the amendment, dated.

**Q2. Whether each TLS list is read back from the hello, or stated by a rule.**

*Put again 2026-12-23, after review Round 1's LG1-1.* As first put, its premise was that the context builder applies
every list or refuses the profile, so that each list could be stated `Honored`, and the maintainer took "by rule" on
that premise. Applying a list is not sending it, so the premise was wrong.

- **What it is.** OpenSSL filters a list when it writes the hello (the spike record §1):
  - security level 2 keeps the SHA-1 signature schemes out;
  - a suite whose authentication no scheme covers is dropped;
  - padding fires only on a hello of 256 to 511 bytes.

  So a list's status is either read back from the captured hello, or stated by a rule which encodes those exclusions.
  - Reading back names the hello's code points. Suites and groups are named through OpenSSL's own lookups
    (`SSL_CIPHER_find( )` with `SSL_CIPHER_standard_name( )`, and `SSL_group_to_name( )`). The 14 signature schemes,
    which have no public lookup, are named through a table in the impersonation layer. The lookups were read from the
    headers and have not been probed. *(Probed 2026-12-23, before step 2's code: §3.4.)*
  - The test header which already maps them, `utests/baselib/TlsRegistryNames.h`, has 41 entries: 20 suites, 7 groups
    and 14 schemes.
- **If it is not done,** each list's status is a rule which must encode OpenSSL's exclusions. Such a rule can drift
  from the wire unseen when OpenSSL changes, and only `h2profiles4`'s test holds it to what is sent.
- **Risk, complexity and blast radius.** A 14-entry table and a comparison in L7-G, reaching only the sessions which
  apply a profile.
  - A code point the lookups cannot name reads as its number.
  - If the lookups do not behave as their headers say, suites and groups take table entries too.
- **The undecided part:** read back, or a rule.
- **Recommendation: read back, in L7-G.** It would reverse if the maintainer prefers a stated rule encoding the
  exclusions, held to `h2profiles4`'s wire by a test.
- **Taken 2026-12-23 by the maintainer, as put again: read back from the hello.**
