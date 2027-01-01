# L7-F — the wiring: a browser profile on a session's connections and requests: design note

**Date:** 2026-12-22. **Status:** revision 3, carrying review Rounds 1 to 3
(`http2-l0-state/l7/reviews/l7f-unit-review.md`: R1-1 to R1-18, the proposals P-1 to P-5, R2-1 to R2-10 and R3-2,
each marked where it landed, e.g. *(R1-1)*; R3-1 is the plan's). Its questions for the maintainer are §9, all eight
taken on 2026-12-22. *CS-12, its core change-set (§7 step 1), landed 2026-12-22, with its own review record
(`http2-l0-state/l7/reviews/cs12-unit-review.md`); L7-F itself landed 2026-12-22, with its code review in the same
record as this note's, "Code Round 1" on.*

**Agreed 2026-12-22 with the reviewer, after Rounds 1 to 4** (Round 4: "I agree to the L7-F note as it stands"; R4-1
went into the plan's L7-E row). CS-12 (§7 step 1) is implemented first, as a unit of its own.

**What is decided, and by whom.**
- **The unit** is the L7 plan's L7-F (`http2-l7-execution-plan.md` §4.2): the wiring, and
  `session -> profile( BrowserProfile )`, gated to OpenSSL 3.5, with a design note agreed before any code.
- **What its note must settle** is that plan's §4.3, items 0 to 11, which this note takes in order (§3).
- **Taken already:** D-L7-5's (b) for `sec-fetch-site` (that plan's §3, 2026-09-29); the configuration contract C2
  (`issues/astra-second-review-decisions.md:474`: configured before requests are made or between them, never
  concurrently with `createRequestTask( )`); the dependency direction of 2026-12-22, by which `ClientSession.h` may
  include `httpclient/impersonation/` and nothing there includes it back (`tls-impersonation-isolation-design.md`
  §5.1).

**Line numbers** are `b2ef83a`'s. The facts below were read at the source.

## 1. The goal

After `session -> profile( profile )`, every request the session makes, and every connection it opens for them,
looks like the profile's browser at all three layers:
- **TLS**: the connection's TLS context is the profile's (`TlsProfileContext::create( profile.tls )`), and its ALPN
  offer is the profile's;
- **HTTP/2**: the connection's preface, SETTINGS, window, PRIORITY frames, pseudo-header order and HPACK policy are
  the profile's (`profile.http2`);
- **headers**: each request's headers are the profile's for its kind, in its order and, over HTTP/1.1, its casing,
  with `host`, `accept-language`, `priority` and `sec-fetch-site` computed where the profile marks them. *As built,
  2026-12-22: `host`, `accept-language` and `sec-fetch-site` are computed where the profile marks them, and
  `priority` is sent as its per-kind literal (§3.9), which "computed" above was wrong to include (code review
  CR1-12).*

A session given no browser profile behaves as today, except for the two defects this unit fixes on the way *(R2-3)*.
A caller's `Host` no longer survives a cross-origin hop (§3.7a). And, by §9 Q6, a connection whose offer names
protocols but not `http/1.1` fails when its peer selects nothing (§3.4).

## 2. What exists today

- **The session** (`httpclient/ClientSession.h`) is `ClientSessionT< STREAM >`, one transport policy per session
  (`:1705-1727`). Its configuration already carries a `HeaderProfile` and the two key fields `tlsProfileId` and
  `http2ProfileId` (`:87`, `:111-112`). `profile( HeaderProfile )` sets the first, and nothing else (`:2109-2112`).
- **The pool's connection factory** is built once, in the constructor, from values it captures by copy
  (`:1830-1840`, `:1948-2008`). A factory which captured the session would be a cycle through the pool, and the pool
  calls it from a thread of its own (`:1943-1945`) *(R1-18)*. Per key it copies the session's one
  `Http2ConnectionConfig` and one `ClientConnectionConfig`, narrows the second to `h2` for an h2-only key, and builds
  the HTTP/2 connection task.
- **The key** (`httpclient/ClientConnection.h:390-462`) has `tlsProfileId` and `http2ProfileId`, because the TLS and
  the HTTP/2 fingerprints are per connection (`:376-381`). The h2-only key APPENDS a marker to `http2ProfileId`
  (`ClientSession.h:328-392`). Nothing resolves either id: `http2ProfileIdOf( key )` was recommended by the L6
  review and never added.
- **The HTTP/2 profile** reaches the engine through `Http2ConnectionConfig::profile`
  (`http2/Http2ConnectionTask.h:108`, used at `:2801`). Today every connection gets the session's one copy.
- **The TLS context** is chosen by the stream policy's `createSocket( )`. The stranded TLS policy the HTTP client uses
  hides `createSocket( )` and builds the stream on a strand with no client context, so on the process global one
  (`tasks/TcpSslStrandedStreams.h:146-164`). The stream wrapper has a client-context constructor for the
  `io_service` path only (`tasks/AsioSslStreamWrapper.h:506`), and none for a strand (`:473` takes a SERVER context
  pointer, null meaning the global client context).
- **The ALPN offer** is per connection, `ClientConnectionConfig::alpnOffer`
  (`httpclient/ClientConnectionTaskBase.h:109`, `h2, http/1.1` by default at `:132`), applied per attempt at `:605`.
- **The request headers** are built by `SessionHeaders::buildRequestHeaders( )` (`ClientSession.h:551-661`): the
  profile's defaults for the request's kind first, in their order, `accept-encoding` computed from the profile's list
  and the registered decoders, and every other default copied LITERALLY, `isComputed` or not (`:607-612`); then the
  caller's headers by the profile's placement; then one `Cookie` field.
- **The HTTP/1.1 casing** has two unwired paths in `Http1Codec.h`: `orderHeaders( )` (`:1255-1284`), which renders
  order and case and has no caller, and `renderName( )` (`:1357-1365`), which maps a name through `http1CaseMap` and
  is private. The HTTP/1.1 driver calls neither.

## 3. The design, item by item

### 3.0 How a profile set after construction reaches the factory (F3)

**A profile registry**, `SessionProfileRegistry` in `httpclient/`, held by the session and captured by shared
pointer in the connection factory. It is not the session, so there is no cycle through the pool, and the pool is not
rebuilt, so no live connection is dropped (the plan's recommendation). The driver factory needs nothing from it: it
receives a stream already connected, after TLS and ALPN (`ClientSession.h:1895-1913`) *(R1-15)*.
- **What it holds**, per layer content: a TLS entry, the context and the ALPN offer; and an HTTP/2 entry, the
  `Http2Profile` - what is per connection *(R1-15)*. Each entry is immutable once made, and held by shared pointer.
  The header layer is per request and stays where it is, in the session's configuration, which `createRequestTask( )`
  snapshots (§3.3, §3.5).
- **The key's two ids name the entries, and the KEY's ids are the ones resolved.** They come from the plan's
  snapshot (`ClientSession.h:2063-2066`), and every hop of a request, a retry included, resolves the same template
  key (`:1023-1030`), so a connection opened for a request gets the profile its request was planned under.
- **How the factory reads it.** The factory resolves the KEY's ids, not "the session's current profile". A key's
  ids were fixed when its request was planned, so a connection opened for that request after the session has moved
  to another profile still gets the profile its request was planned under. This is why the ids are in the key at
  all. An id the registry does not hold, empty or not, is the session's own configuration, as every id is today: the
  two ids of `ClientSessionConfig` are public, and nothing but the key reads them (`:104-112`) *(R1-15)*.
- **Concurrency.** C2 orders `profile( )` against `createRequestTask( )`, but not against the pool's thread, which
  runs the factory whenever a connection is needed. So the registry takes a mutex of its own around its maps, and
  entries are never removed while the session lives: an entry is a few kilobytes and a context, and a session
  switches profiles rarely. *(The alternative, rebuilding the pool, drops live connections.)* The registry holds at
  most `MAX_ENTRIES_PER_LAYER` distinct entries of each layer, 64, and `profile( )` refuses one more, naming the
  bound, as the loader bounds every list it reads *(P-3; §9 Q7)*.

### 3.1 A per-profile TLS context on each connection

- **Built once per TLS profile**, by `httpclient::impersonation::TlsProfileContext::create( profile.tls )`, and held
  in the registry entry.
- **A profile id is not its content** (L7-C's review, O-1). `BrowserProfiles::load( )` registers nothing, so a
  supplied profile may reuse a built-in's id with other content. So the registry keys an entry on the CONTENT of
  the layer it serves, and the key's `tlsProfileId` and `http2ProfileId` name the entry, not the profile's id: two
  profiles with one id and different TLS content get two contexts and two keys, and two profiles whose TLS layers are
  equal share one.
  - The registry keys each map on the layer's canonical text, which covers every field of the layer. A case changes
    each field in turn and expects a new entry, so a field added later cannot be left out. An entry is named by the
    profile's id and an ordinal, `<id>#<n>`, so a log still reads as the profile. That needs no digest, cannot
    collide, and can never end in the h2-only marker *(R1-15)*.
- **How the context reaches the stream: two shapes, measured (F12).** Either way the client-role test stays true
  (`! m_serverContext`, `tasks/TcpSslBaseTasks.h:253`), so SNI and peer verification are unchanged, and a session
  with no profile builds its streams exactly as today.
  - **(a) A client-context member on the existing stranded policy**, read by its `createSocket( )`. The context
    travels in `ClientConnectionConfig`, as a shared pointer that the factory sets from the registry entry; null means
    the process global context. The connection task hands it to the policy in its constructor, through the TLS
    operations it already selects at compile time, so no constructor signature changes - eight test files construct
    or derive from `Http2ConnectionTaskT`. The policy then holds the context for as long as its stream exists, however
    long that outlives the pool *(R1-6)*. It modifies a landed `tasks/` header, so by the standing rule it is a
    change-set of its own, gated on the whole suite, landing before L7-F. It adds no second instantiation (§6)
    *(R1-4)*.
  - **(b) A second policy type**, which hides `createSocket( )` as the stranded policy already does. It is additive,
    but an impersonating session is then `ClientSessionT< another policy >`, and every policy-parameterized layer
    under it is instantiated twice in a module which names both sessions. **Measured:** a translation unit naming the
    TLS session is 41.54 MB at a64 gcc debug, and 51.05 MB naming it over a second policy too, +9.51 MB
    (`http2-l0-state/logs/l7/f/probe-f12/`); §6 has the other configurations. The design's 9.8 MB for the driver alone
    is the same order. It also changes the API. The ordinary TLS session cannot apply a TLS layer, so its
    `profile( BrowserProfile )` throws, and a caller chooses the impersonating type when it builds the session. Design
    §5.8's sketch, which applies a profile to `ClientSessionImplT< tasks::TcpSslSocketAsyncStrandedBase >`, then no
    longer works, and L8's facade carries a third session type *(R1-5)*.
  - Either way the wrapper gains a strand constructor taking a client context by reference, beside the `io_service`
    one, under the same Boost 1.72 guard as the strand constructor (`AsioSslStreamWrapper.h:458`) *(R1-6)*; it is new
    API in a landed header, which rides with its feature.
  - **Put to the maintainer, §9 Q1. Taken 2026-12-22: (a).**
  - *As built in CS-12, 2026-12-22: the STREAM holds the context, not the policy.* "The policy then holds the
    context for as long as its stream exists" does not hold, for two reasons found in the code. The connection
    task hands a connected stream on to the HTTP/1.1 driver, a task of its own, and so the stream outlives the
    policy (`ClientConnectionTaskBase.h`, `onProtocolNegotiated( )`). And a member of the stranded policy is
    destroyed before the base policy's `m_sslStream`. So the wrapper's new strand constructor takes the context
    SHARED, not by reference, and keeps it in a member declared before its stream, which is therefore destroyed
    after it. The policy keeps a share only to build each stream on, a retry's included. The connection task hands
    the context to the policy by a compile-time selection of its own (`applyClientContext( )`), not through
    `ClientTlsStreamOps`: the policy's setter is protected, so only a member of a class derived from it can call
    it. Two controls show each half is load-bearing (`http2-l0-state/logs/l7/cs12/reds/`): one with the context
    taken out of `createSocket( )` reds the handshake case, and one without the stream's share reds the lifetime
    case.

### 3.2 The HTTP/2 profile per connection

- **`http2ProfileIdOf( key )`**, in `SessionHeaders` beside `isH2OnlyKey( )`: the key's `http2ProfileId` with the
  h2-only marker stripped. The factory resolves it in the registry into the connection's `Http2ConnectionConfig`'s
  `profile`. An id the registry does not hold, empty or not, is the session's own `http2Config.profile`, as today
  (§3.0) *(R1-15)*.
- **A HEADERS dependency on an odd idle stream depends on itself** (L7-C's review, O-2, INFERRED there). Request
  streams are 1, 3, 5 and so on (`http2/StreamStateMachine.h:1026`, `:1144-1146`). The engine sends the profile's
  fixed HEADERS priority on every request (`http2/Session.h:1015-1020`), and its idle PRIORITY frames without telling
  the registry (`:1468-1481`). So a profile whose HEADERS priority depends on an idle stream D, with D odd, makes
  request (D+1)/2 open stream D depending on itself. RFC 7540 §5.3.1 makes that a stream error of type
  PROTOCOL_ERROR. RFC 9113 §5.3.2 deprecates the scheme without carrying the rule, so the request fails at a peer that
  still applies RFC 7540's priority handling, and no browser sends it. The loader admits such a profile *(R1-2)*.
  - **First a characterization case**, as the plan asks: idle priorities on stream 3, a HEADERS dependency of 3, and
    the second request's HEADERS observed at the peer: stream 3, depending on 3. Our own engine ignores priority as a
    peer (design 4.7), so the case asserts on the bytes, not on a refusal *(R1-2)*.
  - **Then the fix, §9 Q2, taken 2026-12-22 as recommended:** the engine opens the first request stream above every
    stream id the profile names: its idle PRIORITY frames' streams and their dependencies, and its HEADERS
    dependency. That is what a browser using idle priority groups does, and it relies on no rule of the loader, so it
    holds for a profile built in code too - `BrowserProfile` is a plain struct (`BrowserProfile.h:74-84`). For a
    loaded profile the idle streams alone would do, because the loader requires the HEADERS dependency to be 0 or one
    of them (`BrowserProfiles.h:1062-1111`) *(R1-3)*.
    - **A bound.** The loader holds every stream id a profile names to a ceiling, `MAX_PROFILE_STREAM_ID`, 255: a
      generous multiple of the 13 that the one known tree names (Firefox's older one, design §6.4), as the loader's
      other bounds are *(R2-6)*. `profile( BrowserProfile )` checks it before it changes anything, so a profile built
      in code is refused at the call. The engine refuses a profile above it too, as the backstop, as it refuses a
      client profile that advertises push (`Session.h:1437-1443`). So a profile can never spend the request
      identifier space (`remainingLocalStreams( )`, `StreamStateMachine.h:1081-1089`) *(R1-3)*.
    - No cited source records a PRIORITY frame - 0 of the 54 signatures - so the defect reaches supplied profiles
      only, and no built-in profile L7-E derives needs the fix *(R1-3)*.
    - *As built in L7-F, 2026-12-22: `profile( BrowserProfile )` makes all three of the engine's refusals of a client
      profile at the call - a stream above the bound, `SETTINGS_ENABLE_PUSH` other than zero, and a connection
      WINDOW_UPDATE past the window's ceiling - through `http2::Session::chkClientProfile( )`. It is additive beside
      the constructor's own checks and changes no existing path (code review CR1-2).*

### 3.3 The header profile and the accept-encoding list

`profile( BrowserProfile )` sets the session's `HeaderProfile` from `profile.headers`, which `createRequestTask( )`
already snapshots per request (`ClientSession.h:2063`). `accept-encoding` keeps its existing computation: the
profile's list intersected with the registered decoders, or exact in strict mode. Nothing new.

### 3.4 The ALPN offer

The registry entry's ALPN offer is `profile.tls.alpnProtocols`, and the factory puts it in the connection's
`ClientConnectionConfig::alpnOffer`. The h2-only key keeps its h2-only offer: `narrowToHttp2( )` runs after it, and
the report on such a connection lists the narrowed offer as a deviation (F11; the report is L7-G's). A profile with
an empty ALPN list keeps the session's offer.
- **The session's transport decisions read the offer its connections make** *(R1-1)*. `mayProduceHttp2( )` and
  `mayProduceHttp11( )` (`ClientSession.h:2131-2156`) decide three things: the BodySource refusal (`:2045-2053`), the
  h2-only key (`:2073`, `:389-392`), and, once at construction, the preface rider (`:1825-1828`). The loader accepts
  any ALPN list of up to 8 ids (`BrowserProfiles.h:883-912`). So, by §9 Q3's (B), taken 2026-12-22, a connection
  never offers an id that the session's own offer lacks: the factory offers the profile's list without those ids, in
  the profile's order, and the report lists what was dropped as a deviation, as it does for the h2-only key (F11).
  All three decisions then hold for every connection. `profile( BrowserProfile )` refuses a profile whose list,
  narrowed this way, is empty, or has no `h2` while the session's offer has it: the rider is fixed when the pool is
  built, so on such a profile every new connection's first request would spend an attempt on a bet it cannot win
  (L6 finding 4a; `ConnectionPool.h:220-237`).
- **The narrowed offer keeps a BodySource request off HTTP/1.1 only when the peer selects from it** *(R1-12)*. A peer
  that selects nothing completes the handshake, and the connection falls back to HTTP/1.1
  (`ClientConnectionTaskBase.h:226-240`, design 5.5). The library's own server does that when nothing overlaps
  (`H2Driver_TlsAlpnNoOverlapSelectsNothingTests`). So, by §9 Q6, a connection whose offer named protocols but not
  `http/1.1` and whose peer selected nothing fails, naming the reason, rather than falling back: the request it was
  opened for cannot go over HTTP/1.1. An empty offer sends no ALPN at all, so it keeps its HTTP/1.1. The class
  note's "such a connection cannot be HTTP/1.1" (`ClientSession.h:1743-1747`) is corrected to match. This predates
  the unit, and is folded with it, in CS-12 (§7 step 1).
  - **It also reaches a configured offer.** A session whose own offer is `h2` alone has no h2-only key: its
    `mayProduceHttp11( )` is false, so its BodySource requests ride its ordinary connections, which offer `h2`
    alone too. Against a peer that selects nothing, those connections fall back today, and every request but a
    BodySource one succeeds over HTTP/1.1. With the refusal they fail. That makes the session's own model true,
    since it already decides as if it can never speak HTTP/1.1, but it is a change for that configuration. §9 Q6
    put it with the narrower shape that would leave it as it is, and (i), the refusal for every such offer, was
    taken on 2026-12-22.
- *As built in L7-F, 2026-12-22: the narrowing is computed once, in `profile( )`, and kept in the TLS entry, which
  the factory reads: the session's own offer is fixed at construction, and the entry is keyed on the TLS layer's
  text, `alpnProtocols` included. The `h2` refusal reads the pool's rider, as §9 Q3's (B) was taken, not the
  session's offer as this section words it: a session whose caller turned `ridePreface` off accepts such a profile,
  since it bets nothing on HTTP/2 (code review CR1-1).*

### 3.5 The HTTP/1.1 case map

The profile's case map for the request's kind sets the casing of each field name on HTTP/1.1, **for the casing
only**: the order is the session's, which `buildRequestHeaders( )` already made.
- **The session renders it, as it builds the headers** *(P-1)*. The header layer is per request, so two requests on
  one HTTP/1.1 connection may be planned under different header profiles, and the connection cannot hold one map.
  `buildRequestHeaders( )` renders each name through the kind's `http1CaseMap` as it appends it, using
  `Http1RequestSerializer::renderName( )`, made public: C1's "route through `Http1Codec`'s lookup". So the map needs
  no field on the public `ClientRequest`, and `Http1ConnectionTask.h` does not change. `orderHeaders( )` has no
  caller and stays unused (F6). *CS-32 took it out on 2026-12-30.*
- **It is safe on HTTP/2.** The HPACK encoder lowercases every name it writes (`HpackEncoder.h:354-358`), and
  `http::HeaderList` compares names without case.
- **What it costs.** `ClientRequestTask::request( )` reports the profile's casing even for a request that went over
  HTTP/2, whose wire is lower case. The driver's own `Host` and `Content-Length` keep the driver's casing, `Host` and
  `Content-Length` (`Http1ConnectionTask.h:537`, `:547`) *(R2-9)*. It reverses to rendering in the driver if a
  source records another casing for either, or if anything on the HTTP/2 path is found to compare names with case.
- **Two HTTP/1.1 positions are the driver's and not the profile's** *(R1-18)*. `Content-Length`, which a profile may
  not carry (`BrowserProfiles.h:1258-1269`), goes where `HeaderList::set( )` puts it: in a caller's field, or last
  (`HeaderList.h:443-470`, `Http1ConnectionTask.h:542-554`). A profile without the `host` marker gets `Host` last
  (`:534-540`); *since CS-30 (2026-12-30), first.* The report lists both as deviations (L7-G's). A position marker for
  `content-length` was the shape that would close the first, and the deviation was accepted instead (§9 Q8, taken
  2026-12-22).

### 3.6 The API

- `ClientSession::profile( BrowserProfile )`, beside `profile( HeaderProfile )`, and `browserProfile( )`, a getter
  for the profile last set, if any *(R1-16)*. The setter is called under C2: before requests are made or between
  them (`astra-second-review-decisions.md:474`). It registers no decoder (the prototype's D-5).
- Below 3.5 it throws `NotSupportedException`, checked by `TlsProfileContext::isSupported( )`. It builds both
  registry entries before it sets anything, so any refusal of `TlsProfileContext::create( )` leaves the session as
  it was. It adds no version guard, since `create( )` compiles on every flavor. `ClientSession.h` includes
  `impersonation/TlsProfileContext.h`, which needs 1.1.1, as every flavor `httpclient/` is built on does.
- **On the cleartext session `profile( BrowserProfile )` throws `NotSupportedException`** *(R1-8; §9 Q4, taken
  2026-12-22)*. The
  setter is a member of the `ClientSession` interface, as `profile( HeaderProfile )` is (`ClientSession.h:203-212`),
  so the cleartext session implements it too. A browser profile is a TLS layer, an HTTP/2 layer and secure-context
  headers: the cleartext session cannot carry the first two as the browser does, nor send the third as the browser
  would (Fetch Metadata §3 appends its headers to potentially trustworthy URLs only). The refusal is chosen at
  compile time from the stream policy, so the cleartext session instantiates no TLS profile code.
- `profile( HeaderProfile )` afterwards replaces the header layer only, as today, and leaves the TLS and HTTP/2
  layers in force *(P-4, §9 Q7)*. That mix is a legitimate expert's choice. `browserProfile( )` then documents that
  the header layer in force is `profile( )`'s.
- *As built, 2026-12-22: the cleartext session modules carry the refusing overload alone, with no TLS profile code,
  read by symbol (`http2-l0-state/logs/l7/l7f/symbols.txt`). The refusal is asserted in two halves, without a
  cleartext session (§5's As built). The dispatch expression itself is held by no case.*

### 3.7 The version strings (F2)

Landed in L7-C, 2026-09-30: the loader composes them into the per-kind lists. Nothing here.

**The computed headers, and the loader's rule for them** *(R1-9)*. The session computes four names: `host`,
`accept-encoding`, `accept-language` and `sec-fetch-site`.
- The loader requires `isComputed` on those four and refuses it on every other name, so the flag and the session's
  computation always agree. Today it requires the flag only on `host` and `accept-encoding`, refuses it on
  `connection`, `te`, `sec-ch-ua-mobile` and the three version-string names *(R2-7)*, and lets every other name carry
  it or not (`BrowserProfiles.h:1355-1357`, `:1361-1370`, `:1379-1433`), while its own rule is that "isComputed
  means that the session computes the value" (`:1302-1305`). The rule rewrites the loader's main fixture, whose
  `accept-language` carries no mark (`TestBrowserProfiles.h:114`), with the assertions beside it (`:796-809`).
- `accept-language` and `sec-fetch-site` must carry a non-empty value: the literal sent when the session has nothing
  to compute from. `host` and `accept-encoding` keep their rule of no value. Today the session copies every default
  but `accept-encoding` literally, flag or not (`ClientSession.h:607-612`), so a computed default with no value would
  go out empty.
- A caller's own value for any of them takes the default's position, as every caller value does today
  (`ClientSession.h:607-612`). The exception is `accept-encoding`, which stays computed. So a caller's `Host` routes
  a profiled session exactly as it routes an unprofiled one. *Corrected 2026-12-23: the exception held only beside
  a non-empty session value until CS-15, which places the default whatever its value
  (`issues/cs15-caller-accept-encoding-record.md`).*

#### 3.7a The `host` marker (F6, decided in L7-C)

A default header named `host` and marked `isComputed` gets the hop's authority, the value `:authority` gets over
HTTP/2, in the marker's position. Over HTTP/2 the driver already drops a `Host` which agrees with `:authority`
(RFC 9113 §8.3.1), so the position matters on HTTP/1.1 only.

**A caller's `Host` names its request's first origin, so a cross-origin hop removes it** *(R1-11)*, together with the
credentials `RedirectPolicy::dropCredentialHeaders( )` already removes there (`RedirectPolicy.h:350-363`). Today it
survives the hop: over HTTP/2 the next request is refused, "a Host field which names a different authority than its
URL" (`Http2ConnectionTask.h:3422-3433`), and over HTTP/1.1 it goes to the new server with the old server's name,
since the driver adds its own only when there is none (`Http1ConnectionTask.h:534-540`). This predates the unit, and
is folded here, the change-set open on `ClientSession.h`, with a case that is red before it on each protocol.

### 3.8 `accept-language` (F2)

A session setting for the caller's languages, most preferred first *(R1-10)*.
- Each is a language range (RFC 4647 §2.1). One that is not is refused, named by position and never echoed:
  `http::HeaderList` refuses CR, LF and NUL, but a `,` or `;` inside a "language" would still change the list's
  structure.
- The languages are held in the session's configuration and snapshotted per request, as the header profile is (C2).
- With languages set, an `accept-language` default is rendered from them with the profile's ladder: the first bare,
  each later one with the ladder's next q-value as written (`HeaderProfile::acceptLanguageQValues`, tokens, so the
  bytes are the browser's).
- **Past the ladder's end, by §9 Q5's (ii), taken 2026-12-22** *(R2-5)*: more languages than the ladder has
  steps get its last step, as Chromium's own rule does. The report lists that as a deviation for a family whose rule
  differs (Firefox's divides 1.0 by the count). L7-E derives each family's ladder from its rule: nine steps, 0.9 to
  0.1, for the Chromium family, and Firefox's one captured step. The ladder has at most 16 steps
  (`MAX_ACCEPT_LANGUAGE_QVALUES`, `BrowserProfiles.h:197`).
- The ladder is exact only for the counts its source recorded, which is two for every family (`en-US,en;q=0.9`, and
  `en-US,en;q=0.5` for Firefox), and for the Chromium family at any count once L7-E derives its nine steps; the
  report says so.
- With none set, the captured literal is sent.
- *As built in L7-F, 2026-12-22: the loader refuses an empty ladder beside a marked `accept-language`, with which the
  session could only send the literal and drop the caller's languages. A profile built in code with no ladder sends
  the literal when more than one language is set, as `ClientSession::acceptLanguages( )` says (code review
  CR1-3). Every source records two languages, so no real family is refused by it.*

### 3.9 The `priority` header (F2, O-5)

**One source: the per-kind literal in `defaultHeaders`**, which carries both the value and the position a browser
sends it in. `HeaderProfileForKind::priorityHeaderValue` goes, with its data model property: it has no reader, and a
second spelling of one header is what let the loader accept a literal and a `priorityHeaderValue` that disagree. The
loader then refuses a document which still names it, by its "no property the model does not know" rule, and
`priority` may not be `isComputed`, by §3.7's rule. The removal's reach is listed in §4.

### 3.10 `sec-fetch-site`, by D-L7-5's (b)

*(R1-7.)*
- `ClientRequest` gains an optional initiator origin and a same-site declaration, and a redirect carries both with
  the rest of the request: `chkPrepareNextHop( )` edits the next hop's request in place (`ClientSession.h:1476-1485`).
- **With no initiator, the profile's literal is sent.** For a navigation that is the captured `none`, which a browser
  keeps through redirects for a navigation the user started (Fetch Metadata §2.3 step 4, §4.1).
- **With an initiator, the session computes what Fetch Metadata §2.3 computes, over the chain's URLs so far:**
  - `same-origin` while every hop has shared the initiator's scheme, host and port;
  - `cross-site` from the first hop that has not, for the rest of the chain, even on a hop that returns to the
    initiator's origin: Fetch walks the request's whole URL list and stops at the first `cross-site` URL;
  - `same-site` only where the caller declared it, and only for hops to the host it was declared for. Without a
    suffix list the library cannot tell `same-site` from `cross-site` (D-L7-5).
- This is D-L7-5's "recompute on each redirect hop", with the formula Fetch uses for it: one value per chain in the
  request task. The report lists the rule as a deviation (L7-G's).
- *As built: one pure step, `SessionHeaders::nextFetchSite( )`, which the request task applies per hop, so that the
  host restriction is held by a case on hosts no certificate is needed for (code review CR1-4).*

### 3.11 W17

Not this unit's: the server-side lingering close is deferred by the maintainer (G11).

## 4. Where the code goes

- `httpclient/ClientSession.h`: the registry, `profile( BrowserProfile )` and `browserProfile( )`, the cleartext
  refusal, `http2ProfileIdOf( )`, the connection factory's reads, the narrowed ALPN offer and its two refusals
  (§3.4), the casing rendered (§3.5), the languages' setting (§3.8) and the computed headers of §3.7 to §3.10. The
  class note on the h2-only key is corrected (§3.4).
- `httpclient/ClientConnectionTaskBase.h`, in CS-12 (§7 step 1): the client context in `ClientConnectionConfig`
  (§3.1, §9 Q1 (a)); and, by §9 Q6, the negotiated-protocol step failing a connection whose offer named protocols
  but not `http/1.1` and whose peer selected nothing (§3.4, R1-12).
- `httpclient/ClientTypes.h`: the request's initiator origin and same-site declaration (§3.10).
- `httpclient/Http1Codec.h`: `renderName( )` public. `httpclient/Http1ConnectionTask.h` does not change (§3.5, P-1).
- `httpclient/RedirectPolicy.h`: `host` removed on a cross-origin hop (§3.7a, R1-11).
- `httpclient/impersonation/BrowserProfiles.h`: the loader's rule for the computed headers (§3.7); and the bound on
  the stream ids a profile names (§3.2, §9 Q2), in CS-12 (§7 step 1).
- `http2/`: the stream ids of §3.2 and the engine's refusal above the bound (§9 Q2), in CS-12 (§7 step 1).
- `tasks/`: the client context on the stranded policy, and the wrapper's strand constructor taking it (§9 Q1 (a)),
  in CS-12 (§7 step 1).
- `httpclient/HeaderProfile.h`, `data/models/HttpClientProfiles.h` and `httpclient/impersonation/BrowserProfiles.h`:
  `priorityHeaderValue` gone, with its comment (`HeaderProfile.h:120-126`) and the 22 lines of
  `utf_baselib_h2profiles` that name it, 17 in `TestBrowserProfiles.h` and 5 in `TestHttpClientProfiles.h`
  *(R1-14)*. The two comments that say where the value lives stay true, since the literal is in
  `HeaderProfileForKind::defaultHeaders`, so they are left as they are: `ClientTypes.h:211-218` ("lives in
  HeaderProfileForKind") and `Http2Profile.h:145-152` ("lives with the other per-kind header data in
  httpclient::HeaderProfile"). Design §6.4's paragraph (`http2-design.md:1621-1626`), which records S1.4 building
  the value as a field, gains a dated line: L7-F made the literal its one source. Whether a browser sends `priority`
  over HTTP/1.1 is not verified: the source records it under its `http2` sections only, and one list per kind (F6)
  sends it over both. A source showing it HTTP/2-only would be O-4's reversal of F6, which is L7-E's. *Settled
  2026-12-23 by the L7-E note's Q1 (d): F6 stands, `priority` goes out on both protocols, a listed deviation, and `te`
  is kept off HTTP/1.1 by the driver's TE rule (CS-14).*

## 5. Tests

A case per item, each red against the code before it where a red is possible.

**CS-12's cases (§7 step 1) go with the code they test**, each module measured before the addition by the
repository's rule *(R2-8)*:
- a connection given a client context in `ClientConnectionConfig` handshakes with it, observed at a TLS loopback
  peer, and one given none handshakes exactly as today (§3.1);
- an h2-only connection whose peer selected nothing fails, naming the reason, red before it; an empty offer still
  falls back (§3.4, R1-12, §9 Q6);
- these two in a new numbered sibling of the TLS client modules: the subject's module, `utf_baselib_h2client3`, is
  closed for size ("That is not headroom", `UtfBaselibH2Client3Main.cpp:33-35`), and so is `utf_baselib_h2client`,
  beside whose `H2Connect_TlsWithNoAlpnSelectionFallsBackTests` the refusal would otherwise go ("CLOSED to new slices
  since S4.1", `:25-26`). The sibling is `utf_baselib_h2client12`. Its `Main.cpp` says it is the TLS-side
  continuation of `utf_baselib_h2client3`, as that module's main asks (`UtfBaselibH2Client3Main.cpp:36-37`), and
  records its size at creation, with the reason if it is over the 40 MB target, as its subject's module nearly is.
  The Windows round measures it with the others *(R3-2)*;
- the O-2 characterization, at the bytes, then its fix (§9 Q2), and the engine's bound, in `utf_baselib_h2core2`,
  beside its fingerprint cases on idle priorities (`TestHttp2Fingerprint.h`; 23.5 MB at clang debug by its
  `Main.cpp` before CS-12, 23.8 MB with CS-12's cases); the loader's bound in `utf_baselib_h2profiles` (§3.2, R1-3).
- *As built in CS-12, 2026-12-22:* the characterization ran at the parent, through a variant header
  (`http2-l0-state/l7/cs12-reds/`), and recorded the second request's HEADERS on stream 3 depending on 3. The tree
  keeps the fix's cases, whose first assertion is what that run would fail. CS-12's review (its R1-2) added one more:
  a peer's frame on a skipped identifier is refused as unopened until this side opens a stream, as every identifier
  of its own is still idle then (RFC 9113 §5.1), and ignored as closed after (§5.1.1).

**L7-F's session-level cases go to `utf_baselib_h2profiles2`**, the module the plan reserved, devenv7 only:
- a profile's context, ALPN offer and HTTP/2 preface reach a connection, observed at a loopback peer;
- the profile's offer narrowed to the session's, on an h2-only session, red with the narrowing taken out of the
  factory *(R2-8)*, and the two refusals of `profile( BrowserProfile )`: an empty result, and one without `h2`
  while the pool rides (§3.4, R1-1);
- a profile built in code above `MAX_PROFILE_STREAM_ID` refused at the call, before anything changes (§3.2, R2-6);
- two profiles under one id with different TLS content get two contexts and two keys; two equal ones share; each
  field of each layer's canonical text, changed in turn, makes a new entry (§3.1); the registry's bound (§3.0);
- an id the registry does not hold is the session's own configuration (§3.0, §3.2);
- a connection opened for a request planned under one profile, after the session moved to another, gets the first;
- a refusal of `TlsProfileContext::create( )` leaves the session as it was, and the cleartext session refuses a
  browser profile (§3.6);
- the HTTP/1.1 casing on the wire, and the order unchanged (§3.5);
- `host`, `accept-language`, `priority` and `sec-fetch-site` as §3.7 to §3.10 compute them, on each hop, with a chain
  that returns to the initiator's origin after a cross-site hop (§3.10, R1-7);
- a caller's value against each computed name: it wins, except for `accept-encoding` (§3.7, R1-9);
- a caller's `Host` removed on a cross-origin hop, on each protocol, red before it (§3.7a, R1-11);
- the languages: a range refused by position and not echoed, and more languages than the ladder has steps given
  its last step, with the deviation reported for a family whose rule differs (§3.8, §9 Q5);
- `profile( BrowserProfile )` answers as `TlsProfileContext::isSupported( )` does on this build. The version numbers
  either side are asserted in `TestTlsClientContext.h:953-958`, and the 1.1.1w refusal is the owed run (F14)
  *(R1-17)*.

*As built in L7-F, 2026-12-22: `utf_baselib_h2profiles2` holds 26 cases, and the loader's new ones are in
`utf_baselib_h2profiles`.*
- *`priority` is its per-kind literal (§3.9); "as §3.7 to §3.10 compute them" above means the other three.*
- *The ladder's deviation for a family whose rule differs is the report's to list, which is L7-G's (the plan's L7-G
  row); the case asserts the value sent.*
- *The cleartext refusal is asserted without naming the cleartext session, since every module which names it is
  over the 40 MB target and a second policy costs §6's 6.41 to 9.51 MB: the policies' `isProtocolHandshakeNeeded`
  by static assertion, and the refusing overload through a probe over the TLS session.*
- *The nine cases which apply a profile fail by design on the deferred 1.1.1w flavor, as
  `openssl-1x-flavor-deferral.md` records; `ClientSessionTls_BrowserProfileAnswersAsTheBuildSupportsTests` is the
  case which answers either way.*
- *A peer of the module's own (`TestSessionProfileHelpers.h`) records the ClientHello and the first HTTP/2 frames
  raw: the shared HTTP/2 test peer consumes the SETTINGS without recording them.*
- *The HTTP/1.1 cases of the caller's `Host` and of the casing run a session which offers `http/1.1` alone, so that
  nothing rides the preface. On a negotiating session the rider's HTTP/2 check refuses a `Host` naming another
  authority before the fallback - a defect older than this unit, which is CS-13's (the plan's order line).* *Since
  CS-13 (2026-12-23) every connection refuses such a `Host` at submit, whatever its protocol, so the outcome no
  longer depends on whether the request rode the preface (`issues/cs13-rider-host-refusal-design.md`).*
- *Each layer struct's field count is pinned, so a field added later cannot be left out of the canonical text: at
  build time on clang, and when the case runs on gcc.*
- *No case yet composes a loaded profile with the session; that is L7-E's (§8).*

The loader's own cases, §3.7's rule and §3.9's removal, go with the loader's, to `utf_baselib_h2profiles`, by §6.

## 6. Sizes

`utf_baselib_h2profiles2` is new, and over the 40 MB target from its first case, as the plan says (§5 there, G7): a
translation unit that names the TLS session is 41.54 MB at a64 gcc debug before any case. Its `Main.cpp` records the
reason at creation *(R1-4)*.
- **Measured here, for both shapes** (`http2-l0-state/logs/l7/f/probe-f12/sizes-r1-4.txt`, and the arithmetic in
  `sizes-r1-4-deltas.txt`), in 2^20 units. The base is one translation unit that names the TLS session, with no case
  and no UTF main. For (b), the same naming the session over a second policy too. For (a), the same with the path of
  `profile( BrowserProfile )`, stood in for by `TlsProfileContext::create( )` into a registry map: at least what the
  setter's body pulls in, since the canonical text and the registry's own code are not in it *(R2-9)*.

  | a64 | the base | (b): a second policy | (a): the profile path |
  |---|---:|---:|---:|
  | gcc debug | 41.54 MB | +9.51 MB, +22.9% | +0.62 MB, +1.5% |
  | clang debug | 30.09 MB | +6.41 MB, +21.3% | +0.71 MB, +2.4% |
  | gcc release | 64.43 MB | +15.24 MB, +23.7% | +1.30 MB, +2.0% |

  - Under (b), every module that names both sessions grows by the second column. Under (a), every module that names
    the TLS session carries the third, because the setter is a virtual, and a virtual's body is instantiated with
    its class's vtable (INFERRED: the standard leaves it unspecified). Those are `httpclient5` and `…10`, and the new
    module. `httpclient4`, `6` and `9` name only the cleartext session, whose setter refuses at compile time and
    instantiates no TLS profile code (§3.6) *(R2-1)*.
  - On `win-x86-*-debug`, by the measured 1.15 to 1.25 over a64 clang debug (plan §5; INFERRED, not measured), (a)
    adds 0.81 to 0.88 MB to such a module. `httpclient5`, the larger of the two at 55.5/56.3 MB, would be about 56.3
    to 57.2 MB. The family's peak, `httpclient4` at 56.4 MB on `win-x86-vc143-debug`
    (`astra-remediation-owed-work.md:148`), names only the cleartext session and does not grow *(R2-1)*. (b) adds
    7.37 to 8.01 MB to a module that names both sessions.
  - So (a) costs about a tenth of what (b) costs a module, which does not meet R1-4's condition for putting Q1 again.
- **The 65 MB line is not this module's** *(R2-9)*. The maintainer set it for `utf_baselib_h2profiles`, for L7-B
  part 2's cases and then for L7-E's, and the plan holds `utf_baselib_h2profiles2` to the repository's rule: the
  40 MB target with its reason recorded, and the 75 MB ceiling `win-x86-*-debug` enforces (`src/utests/AGENTS.md`).
  A line at gcc release could not serve it anyway: a translation unit that names the TLS session is 64.43 MB there
  before any case, 65.73 MB with the profile path, and the session modules are 82.58 to 109.20 MB there today (this
  host's `bld/`, 2026-12-21).
- **The module's own size** *(R2-2)*. The probe's translation unit has no test framework, so it is not the module's
  size. A module that names the TLS session with one case is 42.8 MB at a64 clang debug
  (`UtfBaselibHttpClient10Main.cpp:37-38`): about 49 to 54 MB on `win-x86-*-debug` by the same ratio, and about 50 to
  59 MB with the profile path and an HTTP/2 TLS test server (INFERRED). Its `Main.cpp` records that estimate until
  the Windows round measures the module.
- **The loader's cases** go to `utf_baselib_h2profiles`, measured before and after. It is 63.94 MB at gcc release
  (this host's `bld/`, 2026-12-22), 1.06 MB short of the 65 MB line; 63.99 MB after CS-12's two refusals,
  67,097,576 bytes, 1.01 MB short (`http2-l0-state/logs/l7/cs12/gccrel-sizes-after.txt`). §3.9 removes 22 of its
  lines, and §3.7's rule gives its main fixture's `accept-language` the mark (`TestBrowserProfiles.h:114`)
  *(R2-7)*. Any case that would take it past the line moves to a new numbered sibling, by the l7-b note's §8.
- **Owed to the Windows round:** (a), the shape §9 Q1 took, on `utf_baselib_h2profiles2`'s `win-x86-*-debug` object,
  and the growth of `utf_baselib_httpclient5` and `…10`, the two modules that name the TLS session *(R2-1)*. At
  decision time the ratio stood in for the plan's x86 measurement of each shape (plan §5), which needs a Windows host.
  Only the taken shape is built, so only it is owed *(R2-9)*.
- *As built, 2026-12-22, from the final matrix's objects (a64, `http2-l0-state/logs/l7/l7f/sizes/`):
  `utf_baselib_h2profiles2` is 51.15 MB at clang debug (53,637,848 bytes, as its main records) - about 58.8 to
  63.9 MB on `win-x86-*-debug` by the ratio (inferred), above the estimate above and under the 75 MB ceiling - and
  115.14 MB at gcc release (120,727,896 bytes). At clang debug `httpclient5` grew 0.93 MB (971,928 bytes) and `…10`
  0.93 MB (972,824), about 1.07 to 1.16 MB on `win-x86-*-debug`; `httpclient4` grew 0.35 MB (363,976), about 0.40
  to 0.43 MB, with no TLS profile code - the session's header, request and registry code - so the "does not grow"
  above is wrong. `utf_baselib_h2profiles` is 63.91 MB at gcc release (67,015,000 bytes), under the 65 MB line.*

## 7. The unit's steps and validation

*(R1-13. All eight questions were taken as recommended on 2026-12-22, so the steps stand as written. CS-12 is named
here, after CS-11, the last change-set the plan numbered.)*
1. **CS-12, a core change-set, lands first** (§9 Q1 (a), and Q2's engine fix with it by P-2): the client context in
   `ClientConnectionConfig` and on the stranded policy, the wrapper's strand constructor, and the engine's request
   stream ids, with their bound in the engine and in the loader *(R2-6)*. R1-12's refusal (§9 Q6) rides in it as
   well: it is open on `ClientConnectionTaskBase.h`, and its gate covers every module that runs a TLS client
   connection, which the refusal reaches. It does nothing for an existing caller but one: R1-12's refusal, which
   changes what a connection offering `h2` without `http/1.1` does when its peer selects nothing. No existing case
   offers such a list to such a peer, so the gate is expected to show no existing case changing, and the refusal's
   own case is the evidence *(R2-3)*. Its design is this note's §3.1, §3.2 and §3.4, agreed with the rest. It is a
   unit of its own in the sequential order, before L7-F's code, and one commit *(R2-4)*:
   - clang debug runs through its review loop;
   - the modules whose tests it changes are built once at gcc release before its first round;
   - before its commit come its affected modules, at gcc release and then clang debug, and the whole-suite gate, at
     gcc debug and clang release, as CS-11 had (plan §3, Decision 4) and the shared raiser had
     (`http2-error-raiser-consolidation-record.md:134-135`);
   - its affected modules are every module that opens a stranded TLS connection or runs an `http2::Session` client,
     and `utf_baselib_h2profiles` for the loader's bound.
   - *As built, 2026-12-22 (`http2-l0-state/logs/l7/cs12/`):*
     - *Two review rounds, with a final confirmation (`http2-l0-state/l7/reviews/cs12-unit-review.md`).*
     - *The affected modules were read by symbol from the gcc debug gate tree's objects: 39, and the new
       `utf_baselib_h2client12`. All 40 are green at gcc release and then clang debug, 494 of 494 cases, with no
       warning.*
     - *The whole-suite gate, gcc debug and clang release, compared against the TLS isolation's change captures,
       which are `b2ef83a`'s behaviour but for three text folds. Nothing moved but the new cases and the bounds
       case's two added assertions, beside two things CS-12 does not cause. `BaseLib_Base64UrlTests`' count is
       randomised and on the committed nondeterministic list. `BaseLib_OSProcessTerminationStatusTests` passes,
       where the baseline's launch, with SIGINT ignored, had aborted it; this gate was launched with SIGINT at its
       default (review P3-1 of the isolation).*
     - *`utf_baselib_io`: read-only data and data unchanged at both configurations; code 180 and 156 bytes larger,
       the wrapper's new member's destruction.*
     - *`utf_baselib_h2client12`, `…h2core2` and `…h2profiles` are 50 of 50 clean at clang debug on the final
       binaries, and tier 1 is PASS after its refresh (`inventory.json`, +225/-8).*
2. **L7-F itself**, by plan §3's rule (`http2-l7-execution-plan.md:520-539`):
   - clang debug while the review loop runs;
   - each module whose tests the unit adds or changes is built once at gcc release before the first review round:
     `utf_baselib_h2profiles2`, which is new, and `utf_baselib_h2profiles`, whose 22 `priorityHeaderValue` lines
     §3.9 changes, and whose main fixture's `accept-language` gains its mark by §3.7's rule
     (`TestBrowserProfiles.h:114`) *(R2-7)*;
   - before the commit, the affected modules, at gcc release and then at clang debug: every module that names the
     session (`httpclient4`, `5`, `6`, `9` and `10`), for the factories, `prepareRequest( )` and
     `buildRequestHeaders( )`; `utf_baselib_h2profiles`, for the loader and the data model; and `httpclient`,
     `httpclient4` and `h2client2`, for `RedirectPolicy` (R1-11). P-1 leaves the HTTP/1.1 driver unchanged, so
     the modules that drive it alone are not affected;
   - no whole-suite gate of its own: the changes the precedent treats as core, to `tasks/` and the HTTP/2 engine,
     are CS-12's. That reading of the core rule was taken with §9 Q2 on 2026-12-22, whose text carried it *(R2-10)*.
   - *As built, 2026-12-22 (`http2-l0-state/logs/l7/l7f/`):*
     - *The code review's rounds are `http2-l0-state/l7/reviews/l7f-unit-review.md`'s, "Code Round 1" on.*
     - *Reds: at the parent, the three header-wire cases and two loader cases; and eighteen controls, each the
       unit's tree with one mechanism taken out and run on its whole module, each red on the cases about that
       mechanism and on no other (`reds/SUMMARY.txt`).*
     - *The affected modules, by the plan's rule - those whose code calls a changed function - read by symbol from
       the gcc debug gate tree's objects (`affected/`): 21, and the new module. That is wider than the list above,
       because `ClientRequest`'s two new members change its special members, which 20 modules instantiate;
       `h2client2` is in the set for that and not for `RedirectPolicy`.*
     - *The engine gains only additive API, `http2::Session::chkClientProfile( )`, which changes no existing path,
       so the reading above stands.*
     - *The 22 are green at gcc release and then clang debug, on the committed tree: 276 of 276 cases in each, every
       module exiting 0 and clean, no warning (`matrix-final/`).*
     - *`utf_baselib_h2profiles2`, `…h2profiles` and `…httpclient`, the modules whose cases it adds or changes, are
       50 of 50 clean at clang debug on the final binaries (`runs50/`), and tier 1 is PASS after its refresh.*
3. **The records**, in the change-set that makes them true:
   - `openssl-1x-flavor-deferral.md` lists `utf_baselib_h2profiles2`'s cases that apply a profile: they fail by
     design on the deferred 1.1.1w flavor, as 13 of `utf_baselib_h2profiles`' do. That is a consequence of the
     maintainer's "record" of 2026-12-21 (the isolation note's §9 Q2), so it needs no question.
   - The Windows handoff carries §6's x86 sizes, and the new module's runs on MSVC and clang-cl.
   - The v2.17 sweep, at the end of each change-set.

## 8. What this note leaves open

Nothing. Every question of §9 was taken on 2026-12-22, and its two earlier items became §9 Q7's:
`profile( HeaderProfile )` after a browser profile (§3.6, P-4), and the registry's bound (§3.0, P-3). What needs
another host is recorded where those debts live (§6, §7 step 3).

*2026-12-22, from the code review, both taken by the maintainer that day: its CP1-1, the preface rider's refusal of
a caller's `Host` naming another authority, is CS-13, a core change-set of its own, right after L7-F (the
maintainer's "Fix next, own change-set"); its design note settles the shape. *That note took "One rule, both
protocols" instead of a change to the rider, and CS-13 landed on 2026-12-23 (that note's §10, As built).* And its
CP1-2, the first case to compose a loaded profile with the session, is an L7-E acceptance item, in a new module
`utf_baselib_h2profiles4` (the maintainer's "In L7-E, new module"; the plan's order line and L7-E row).*

## 9. Questions for the maintainer

Ordered by what has to be settled first. Q1 and Q2 decide whether a core change-set lands before L7-F and what it
holds. Q3 to Q8 are shapes inside L7-F. Each was assessed by review Round 1 before it was put.

**Q1. How a profile's TLS context reaches a connection's socket (§3.1).**
- **What it is.** Every TLS connection the HTTP client opens uses the process's one global client context: the
  stranded TLS policy builds its stream with no context of its own. A browser profile needs its own context per
  connection. (a): the existing stranded policy gains a client-context member, null meaning the global context as
  today, set from the registry through `ClientConnectionConfig`. (b): a second policy type carries the context, and
  the impersonating session is a session type of its own.
- **If it is not done**, no profile's TLS layer reaches a handshake, and L7-F cannot impersonate at the TLS layer.
- **Risk, complexity and blast radius.**
  - (a) changes the stranded policy's `createSocket( )`, which every TLS connection of the HTTP client goes through,
    so its radius is universal, although with a null context it does what it does today. In code: one field, one
    TLS operation, one member, and the wrapper's strand constructor. It lands first, gated on the whole suite. Each
    module that names the session grows by 0.62 to 1.30 MB, 1.5 to 2.4% (§6).
  - (b) changes no existing path. Each module that names both sessions grows by 6.41 to 15.24 MB, 21 to 24%. The
    ordinary TLS session cannot take a browser profile, so design §5.8's sketch stops working, a caller picks the
    impersonating type when it builds a session, and L8's facade carries a third session type.
- **The undecided part:** the shape.
- **Recommendation: (a)**, as a core change-set before L7-F. It reverses to (b) if no change to the stranded policy
  is wanted, with (b)'s API change.
- **Taken 2026-12-22 by the maintainer: (a), as recommended.**

**Q2. A profile whose idle priority streams are also request streams (§3.2, O-2).**
- **What it is.** A profile may send PRIORITY frames for idle streams before any request, as Firefox's older tree
  did, on streams 3 to 13. The engine opens request streams 1, 3, 5 and so on regardless, so a request can open one
  of those streams, and when the profile's HEADERS dependency names it, the request depends on itself: RFC 7540
  §5.3.1 makes that a stream error. The recommended fix: the engine opens the first request stream above every
  stream id the profile names, and the loader and the engine hold those ids to `MAX_PROFILE_STREAM_ID`. The
  alternative: the loader refuses a HEADERS dependency on an odd idle stream.
- **If it is not done**, a supplied profile with idle groups makes requests that a peer applying RFC 7540's priority
  rules refuses. No cited source has idle groups (0 of the 54 signatures record a PRIORITY frame), so no built-in
  profile is affected.
- **Risk, complexity and blast radius.** The engine fix reaches every HTTP/2 client connection's stream allocation,
  and changes nothing for a profile without idle priorities: every built-in profile and every existing test. In
  code: a maximum over at most 33 ids, a loader bound and an engine check, with two cases. By the precedent of CS-11
  and the shared raiser, a change to landed HTTP/2 engine code is gated on the whole suite, so the note puts it with
  Q1 (a) in one change-set under one gate (P-2), and runs L7-F itself on its affected modules (§7). The alternative
  changes no engine code, but makes design §6.4's idle-group shape unusable for its one known user.
- **The undecided part:** the engine fix or the loader's refusal, and whether the fix shares Q1's change-set.
- **Recommendation: the engine fix, in one core change-set with Q1 (a).** It reverses to the loader's refusal if no
  engine change is wanted while no source needs idle groups, and to two change-sets if each core change should be
  reviewable on its own.
- **Taken 2026-12-22 by the maintainer: the engine fix, in one core change-set with Q1 (a), as recommended.**

**Q3. A profile's ALPN offer against the session's own decisions (§3.4, R1-1).**
- **What it is.** The session decides three things from its own ALPN offer: whether a request with a streaming body
  is refused, whether it goes to the h2-only key, and whether the pool rides the HTTP/2 preface. A profile brings an
  ALPN list of its own. (A): refuse a profile whose list differs from the session's offer on `h2` or `http/1.1`.
  (B): narrow the profile's list to the session's offer, and refuse an empty result, or one without `h2` while the
  pool rides. (C): the profile's list replaces the session's, and the three decisions are made per request, on the
  planned connection's offer.
- **If it is not done**, connections offer the profile's list while the session decides by its own, and two fixed
  defects return: a streaming-body request reaching the HTTP/1.1 driver after an attempt is spent, and every new
  connection's first request bounced by the preface rider (L6 finding 4a).
- **Risk, complexity and blast radius.** Only sessions given a browser profile. (A) is the simplest, and refuses a
  browser profile on any session whose offer is not the default. (B) is an intersection when the entry is made, and
  two refusals. (C) moves three decisions from the session to each request, the largest change of the three.
- **The undecided part:** the shape.
- **Recommendation: (B).** The caller's transport configuration stays the contract, as it does for the h2-only key
  (F11). It reverses to (C) if a profile must be able to widen the offer, for a session built for HTTP/1.1 that
  should speak h2 under a browser profile.
- **Taken 2026-12-22 by the maintainer: (B), as recommended.**
- *(Corrected 2026-12-22, review Round 2, R2-10; the question stands as it was put. (C) misdescribed the rider: it is
  the pool's, fixed when the pool is built (`ClientSession.h:1825-1828`, `:1883-1884`), so under (C) only two of the
  three decisions would move, and the rider would still have needed (B)'s refusal. (B) was taken, so the answer is
  untouched.)*

**Q4. A browser profile on the cleartext session (§3.6, R1-8).**
- **What it is.** The setter is on the session interface, so the cleartext session has it too. A browser profile is a
  TLS layer, an HTTP/2 layer, which no browser speaks without TLS, and headers a browser sends to secure origins only.
- **If it is not done**, what the cleartext session does with a profile is unspecified; applied literally, it sends
  `sec-fetch-*` headers to an `http://` URL, which no browser does.
- **Risk, complexity and blast radius.** One refusal chosen at compile time from the stream policy, and a case.
- **The undecided part:** refuse it, or apply the header layer alone, without the secure-context headers.
- **Recommendation: refuse.** It reverses if impersonating the headers of `http://` traffic is wanted.
- **Taken 2026-12-22 by the maintainer: refuse, as recommended.**

**Q5. More languages than the profile's q-value ladder (§3.8, R1-10).**
- **What it is.** The caller's languages are rendered with the profile's ladder of q-values, the first language bare.
  The browsers differ *(R2-5)*. Chromium sends q=0.9 down to 0.1 and repeats 0.1 for every later language
  (`net/http/http_util.cc`, `GenerateAcceptLanguageHeader`), so its ladder is fixed, and L7-E can derive its nine
  steps from that rule. Firefox divides 1.0 by the number of languages (`nsHttpHandler.cpp`,
  `PrepareAcceptLanguages`, as documented there), so no fixed ladder is exact for it past the count it was captured
  at. Safari's rule is not verified. The sources record two languages for every family, and a ladder may have up to
  16 steps. (i): refuse more languages than the ladder has steps. (ii): repeat the last step, which is Chromium's own
  rule, and list it as a deviation where the family's rule differs, as Firefox's does past two. (iii): a rule per
  family in the data model instead of a ladder: exact for both, but a data-model change that reopens L7-C's shape.
- **If it is not done**, a language past the ladder's end has no q-value, and what is sent is unspecified.
- **Risk, complexity and blast radius.** A check or a repeat when the languages are set, and a case: the code is the
  same size under (i) and (ii). (i) limits a Firefox profile to two languages, and refuses an eleventh Chromium
  language, which Chrome sends. (iii) changes the data model and the loader.
- **The undecided part:** which of the three.
- **Recommendation: (ii).** It is exact for the Chromium family at any count, with the ladder L7-E derives, and it
  keeps a Firefox profile usable past two languages, with the deviation reported. It reverses to (i) if no
  `accept-language` deviation may ever be sent, and to (iii) if Firefox must be exact at every count. *(Round 1
  recommended (i), before either browser's rule was read; the rules reverse it.)*
- **Taken 2026-12-22 by the maintainer: (ii), as recommended.**

**Q6. A connection that offered `h2` but not `http/1.1`, to a peer that selects nothing (§3.4, R1-12).**
- **What it is.** Design 5.5 falls back to HTTP/1.1 whenever the peer selects nothing, whatever was offered. The
  h2-only key exists to keep streaming-body requests off HTTP/1.1, and the fallback defeats it. It predates L7-F.
  (i): fail such a connection, naming the reason. (ii): fail it only on the h2-only key, whose requests all have a
  streaming body, and keep the fallback for every configured offer. (iii): keep the fallback everywhere, and correct
  the class note.
- **If it is not done**, a streaming-body request on such a connection reaches the HTTP/1.1 driver, and is refused
  after an attempt is spent, which the h2-only key was built to prevent.
- **Risk, complexity and blast radius.** A few lines in the negotiated-protocol step, which every TLS client
  connection runs, and a case, in CS-12 under its whole-suite gate (§7 step 1). It changes only an offer that names
  protocols but not `http/1.1`, against a peer that selects nothing. Under (i) that includes a session configured to
  offer `h2` alone: its ordinary requests to such a peer, which succeed over HTTP/1.1 today, fail. (ii) leaves that
  session as it is, and its streaming-body requests exposed as today. No case in the tree offers `h2` without
  `http/1.1` to a peer that selects nothing: both empty-selection cases offer `http/1.1`. So no existing case
  changes under any option, and the new case is the only evidence *(R2 point 1)*.
- **The undecided part:** which connections fail.
- **Recommendation: (i).** A session configured for `h2` alone already decides as if it can never speak HTTP/1.1,
  and (i) makes that true. It reverses to (ii) if such a session's fallback must be kept for its other requests.
- **Taken 2026-12-22 by the maintainer: (i), as recommended.**

**Q7. Two shapes the first revision left open (§3.0, §3.6).**
- **What it is.** P-4: `profile( HeaderProfile )` after a browser profile replaces the header layer only, and leaves
  the TLS and HTTP/2 layers in force. P-3: the registry holds at most 64 distinct entries of each layer, and refuses
  one more, naming the bound.
- **If it is not done**, the first is unspecified, and the registry grows without a bound in a long-lived session
  given many supplied profiles.
- **Risk, complexity and blast radius.** Text, a counter and a refusal, confined to sessions given browser profiles.
- **The undecided part:** whether a profile's layers are all or nothing, and the bound's value.
- **Recommendation: both, as written.** P-4 reverses if a profile's layers must be all or nothing: then
  `profile( HeaderProfile )` clears the ids too. P-3 reverses if a caller needs more distinct profiles per session
  than any bound worth writing.
- **Taken 2026-12-22 by the maintainer: both, as written.**

**Q8. Where `content-length` goes on HTTP/1.1 (§3.5, R1-18).**
- **What it is.** A profile may not carry `content-length`, so the driver puts it in a caller's field or last, which
  may not be the browser's position. P-5: a position marker for it in the profile's list, which both drivers would
  fill in place, and which the session drops unless the request has a buffered body.
- **If it is not done**, the position is a deviation the report lists (L7-G's).
- **Risk, complexity and blast radius.** It reverses part of L7-C's rule on the headers the transport owns
  (`BrowserProfiles.h:1258-1269`): the loader, the session and a case.
- **The undecided part:** whether the deviation is accepted.
- **Recommendation: accept the deviation, and do not add the marker.** It reverses if the position is wanted exact.
- **Taken 2026-12-22 by the maintainer: accept the deviation, as recommended.**
- *Reversed 2026-12-28 by the maintainer* (decision D of `http2-full-review-2026-12-27-record.md`), and *built
  2026-12-30, CS-35 of `../http2-full-review-implementation-plan.md`:* P-5's marker, as `ProfileHeaderPlace`. There are
  two for the length, because Firefox puts the zero of a request without a body elsewhere, and one more for `cookie`,
  `origin` and `referer`.
