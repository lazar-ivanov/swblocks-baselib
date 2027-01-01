# HTTP/2 client, layer L7 (browser impersonation) — execution plan

**Date:** 2026-09-29. **Status: approved by the maintainer on 2026-09-29, with the start held.** Phase 1
begins when the maintainer says so.
*Since 2026-09-30 L7 is under way: L7-A, L7-C and L7-D landed that day, and the rest runs as sequential units
(§3, "Taken on 2026-12-20"), whose order note says what has landed since.* *Done 2026-12-24: L7-H, the last
unit, landed, so L7 is executed (§3's landed lines).*
- D-L7-1 to D-L7-5 in §3 were all taken on 2026-09-29.
- **Reviewed 2026-09-29** by a one-off Fable review, `http2-l0-state/l7/reviews/plan-fable-r1.md`: agree
  with changes, with no P1. All seventeen findings were checked at the source and taken
  (`plan-fable-orchestrator-r1.md`). Each is marked where it landed by its F-number, except F13's three
  text corrections, which were made in place.
- **The Windows round `f481a2d`, analysed 2026-09-29** by the orchestrator and by Fable, independently
  (`l7/reviews/windows-round-impact-*.md`). Neither found anything requiring an amendment before
  Phase 1. Each item folded is marked by its G-number.

**What this is.** The implementation plan's §9 (S7.1 to S7.5) was written on 2026-09-17, before L0 to
L6 were built and reviewed. This document refreshes it against the code as it stands on `edd921b` — and
the Windows round `f481a2d` which followed changed no file §1 cites; its one library edit is a comment in
`tasks/TcpBaseTasks.h`, and its harness changes are the ones §5 names. It folds
in the S7.3 work which the layer reviews left, answers how L7 sequences against the decompression
work, and turns the slices into change-sets for the parallel workflow
(`parallel-implementation-workflow.md`). Where it and §9 differ, it says why (§4.1). The design is
unchanged: `http2-design.md` §6 and decisions D2, D3, D9, D10, D22 and D23.

---

## 1. Where L7 starts from

Every item below was read at the source on 2026-09-29.

### 1.1 What the lower layers built for it

- **The profile types (S1.4).**
  - `crypto/TlsClientProfile.h`:
    - the TLS 1.2 and 1.3 suites;
    - groups, each with its key-share flag;
    - signature algorithms and ALPN;
    - `session_ticket`, `status_request`, SCT and padding.
  - `http2/Http2Profile.h`:
    - the ordered SETTINGS;
    - the connection `WINDOW_UPDATE` increment and threshold;
    - idle-stream PRIORITY frames and the `HEADERS` priority;
    - the pseudo-header order;
    - the HPACK table size, the indexing policy, and cookie crumbling.
  - `httpclient/HeaderProfile.h`:
    - one entry per request kind — `Navigation`, `Fetch` and `Subresource` — each with its default
      headers, some marked `isComputed`, which nothing reads yet;
    - the placement of the caller's headers, and the HTTP/1.1 case map;
    - the RFC 9218 `priority` value, `acceptEncoding`, and the `accept-language` q-values.
  - `data/models/HttpClientProfiles.h`: the JSON data model, `BrowserProfile`, with the identity (id,
    family, grade, deviations), the three shapes, and the version strings (user agent, `sec-ch-ua`
    brands, platform).
- **The TLS context (S3.4).** `crypto::CryptoBase::createAsioSslClientContext( TlsClientProfile )`
  (`CryptoBase.h:1591`) has:
  - the cipher allowlist, security level 2, and the negotiated-parameter floor;
  - `NotSupportedException` below OpenSSL 3.5 (D2);
  - **and it applies the two cipher lists only.** The groups and key-share marks, the signature
    algorithms, and the `status_request`, SCT and padding switches are carried by `TlsClientProfile`
    and applied by nothing (`CryptoBase.h`, the comment above `:762`; the implementation plan's S3.4 as
    landed).

  devenv7 ships **OpenSSL 3.5.4** (`projects/make/devenv-detect.mk`).
- **The ClientHello (S3.6).**
  - `AsioSslStreamWrapper::enableClientHelloCapture( )` (`AsioSslStreamWrapper.h:983`) records the
    hello a connection sends.
  - `crypto/TlsClientHello.h` parses it and computes JA3 and JA4.
  - Two rows of design §6.3's table are confirmed against 3.5.4. The rest of that column is inferred.
- **The HTTP/2 layer (S3.1).** `http2::Session` honours an `Http2Profile`. The HTTP/2 driver's config
  carries one into it (`http2/Http2ConnectionTask.h:108`, `:2801`).
- **The session (S6.1).**
  - `ClientSession` applies a `HeaderProfile` by request kind.
  - It sends `accept-encoding` as the profile's list ∩ the registered decoders:
    `acceptEncodingValue( )`, `ClientSession.h:408`.
  - It has a strict mode.
  - It puts `tlsProfileId` and `http2ProfileId` into every `ConnectionKey` (`ClientConnection.h:403-404`).
- **The response** reserves `impersonationReport( )` (`ClientTypes.h:576`, `:665`), an empty
  `om::Object` slot. So the response's report fills a slot. The connection has no such slot (§1.3 item
  9).

### 1.2 What L7 still has to build

- A capture endpoint for real browsers. *Landed 2026-09-30 in L7-A, merge `0219b6b`:
  `scripts/impersonation/`. Its README is the capture-day procedure (D-L7-1), which comes next on the
  captures' path.* *Since 2026-12-20 the tool is the diagnostic, not the source (D-L7-1, revised).*
- The four profiles' content, derived from captures, with grades and deviations. *Revised 2026-12-20:
  derived from curl-impersonate's cited data (D-L7-1).*
- A JSON loader that validates untrusted input, and the `BrowserProfiles` registry. *Landed
  2026-09-30 in L7-C, merge `05b6ab6`.*
- The browser-profile API on the session, `session -> profile( BrowserProfiles::get( "chrome" ) )`
  (design §5.8), gated to OpenSSL 3.5.
- The wiring across the layers.
- `http2/Fingerprint.h`. *Landed 2026-09-30 in L7-D, merge `5fcb700`.*
- The fidelity report.
- The pinned test vectors.

### 1.3 Open gaps L7 must close

Items 1 to 5 were left for S7.3 by the layer reviews. Items 6 to 9 were found by the plan's Fable review
(`l7/reviews/plan-fable-r1.md`, F1 to F4), each checked at the source.

1. **Every client TLS connection shares one context**, the global `CryptoBase::getAsioSslContext( )`.
   - Both TLS policies' `createSocket( )` build the stream with no client context:
     `TcpSslBaseTasks.h:233`, and `TcpSslStrandedStreams.h:146`, which the HTTP client uses.
   - The wrapper already has a constructor taking a client context, but only on the `io_service` path
     (`AsioSslStreamWrapper.h:506`). There is none for a strand (`:473` takes a server context pointer).
   - A per-profile context therefore needs a change in `tasks/`, which is core code.
2. **`key.http2ProfileId` carries the session's `#h2-only` marker.** The factory must strip it before
   resolving a profile. `http2ProfileIdOf( key )` was recommended by the L6 review (§14) and never
   added.
3. **The HTTP/1.1 case map reaches no wire.**
   - `applyHttp1Casing( )` was deleted, by the second review's C1, "S7.3 can route through
     `Http1Codec`".
   - `Http1Codec::renderName( )` already takes a profile (`Http1Codec.h:1269`). The HTTP/1.1 driver
     passes none.
4. **The ALPN offer is per connection** (`ClientConnectionConfig::alpnOffer`, `h2, http/1.1` by default
   at `ClientConnectionTaskBase.h:132`, applied per attempt at `:605`; the session narrows it for the
   h2-only key at `ClientSession.h:1934`), and the preference is per context (the L4 review). A profile
   shapes the offer through the first.
5. **The session's configuration contract** (second review, C2): configured before requests are made or
   between them, never concurrently with `createRequestTask( )`. The browser-profile setter follows it.
6. **The context builder shapes a context by its cipher lists alone** (§1.1). Applying the rest of the
   TLS profile is L7's. It is a change to `crypto/CryptoBase.h`, which every OpenSSL user compiles.
7. **Four header-layer pieces exist as fields only.** `isComputed`, `priorityHeaderValue`,
   `acceptLanguageQValues`, and the version strings (`userAgent`, `secChUaBrands`, `platform`) have no
   reader. `buildRequestHeaders( )` (`ClientSession.h:551-620`) copies each value literally. Nothing
   computes `sec-fetch-*`, renders `accept-language` or the `priority` header, or composes the version
   strings into the header lists. *2026-09-30: L7-C's loader now composes the version strings into the
   per-kind lists (`BrowserProfiles.h`). Computing the `host` marker, rendering `accept-language`, the
   `priority` header and `sec-fetch-*` remain L7-F's (§4.3 items 7a to 10).* *2026-12-22: L7-F computes the
   `host` marker, `accept-language` and `sec-fetch-site`, the loader requires `isComputed` on exactly the four
   names the session computes, and `priorityHeaderValue` is gone: the per-kind literal is the `priority`
   header's one source (`issues/l7-f-wiring-design.md` §3.7 to §3.10).*
8. **A profile set after construction cannot reach the connection factory.** The session builds the
   pool's factory in its constructor, from values it captures by copy (`ClientSession.h:1830-1839`,
   `:1942-1958`). The pool holds it `const` (`ConnectionPool.h:887`). The L6 review said the factory
   would have to capture a profile registry (`issues/http2-l6-review-record.md:460-462`).
9. **The connection has no report.** `impersonationReport( )` is on the response only. Design §6.6 puts
   the report on the connection too, and logs it once per profile and backend. So L7 changes the
   `ClientConnection` contract (S2.6), or adds a carrier to the connection task.

---

## 2. L7 and the decompression work

**L7 starts now and does not wait for the decoders** (the maintainer's question, 2026-09-29).
- The design separated the two on purpose (D9): the seam and the intersection rule are built (§1.1),
  and "each decoder registered later raises fidelity with no other change" (design §6.5).
- The prototype in `~/dev/bl-compression`, not yet finished, targets that same seam through an adapter.
  Its own plan (§5.3) expects L7 to proceed first, with the deviation reported. Its decision D-5 makes an
  impersonating session opt in to registering decoders.

**Per slice:**
- S7.1, S7.2, S7.3 and S7.4 are unaffected. S7.3 feeds each profile's list into the existing
  intersection, and S7.4 reports what was sent.
- S7.5 pins two decoder states, so that the real decoders do not re-pin every vector (D-L7-3).

**What stays outside L7, and why none of it blocks it:**
- **Registering the decoders.** That happens when the prototype is adopted into baselib. It deletes
  each profile's `accept-encoding` deviation.
- **P1 of `issues/http-content-decoders-deferral.md`.** Decoding runs under the execution queue's
  scheduling lock, uncancellable and undeadlined. Fixing it is a core change gated on the whole suite,
  and it must land before any real decoder ships. It is the prototype's gate, not L7's.
- **TLS certificate compression** (the deferral record's item 6). The design names it one of three gaps
  between OpenSSL's ClientHello and Chrome's JA4; the other two are ALPS and ECH-GREASE. Three is the
  design's premise, not a measurement. The stock 3.5.4 hello also carries `encrypt_then_mac`
  (extension 22), which BoringSSL clients may not send, and JA4 counts a surplus extension exactly as it
  counts a missing one. L7-B diffs the sets both ways.
  - The prototype's embedded libraries never reach OpenSSL's build, so it needs OpenSSL rebuilt with
    real libraries: a devenv decision of its own.
  - The spike records the gap in the meantime.
- **The only coupling is shared files.** L7-F edits `ClientSession.h`, and so will the prototype's
  adoption and P1. Whichever reaches the file second is sequenced after the first.

---

## 3. The decisions to take before the lanes start

In the order they are needed. Decisions the design already took are not reopened: D2, D3, D9, D10,
D22, D23, and the standing rule that a change to an existing core code path lands as its own change-set,
gated on the whole suite.

### D-L7-1 — who captures the real browsers, on which hosts, and in what order

- **What it is.**
  - Every value in a profile comes from a real browser's bytes (design §6.7). Illustrative values in
    the design must not be used.
  - A capture means pointing the browser at the capture endpoint (L7-A) for a navigation, a `fetch`
    and a subresource. It records the raw ClientHello and the opening HTTP/2 frames, plus an HTTP/1.1
    visit for the case map.
  - This Linux a64 host can run Chromium and Firefox at most. Safari needs macOS, and iOS for its
    second profile (design §6.7). Edge needs Windows or macOS.
- **What happens if it is not done.** The work that needs the browsers' own values stalls:
  - S7.2 has no content;
  - the spike cannot compare our JA4 with the browser's;
  - S7.5 has no browser values to record beside ours.

  Everything else in Phase 1 can proceed.
- **Risk and reach.** None to the code. It is logistics, and it is on the critical path.
- **The undecided part.**
  - Which hosts run which browsers, and who drives them: the maintainer, or the Windows agent, which
    already runs the Windows matrix.
  - Which platform each profile's version strings name.
- **Recommendation.**
  - The Windows agent captures Chrome, Edge and Firefox on Windows. Windows is the commonest platform,
    and the agent already has a pinned-tip procedure.
  - The maintainer captures Safari on a Mac, and on iOS if an iOS profile is wanted in L7.
  - The pipeline is built end to end on **Chrome first**, the one `Ja4Candidate` family. Edge follows,
    since it is identical below the header layer, then Firefox, then Safari.
  - **Reverses** if a Mac is readily available with all four browsers: one capture session there
    covers every family. The platform strings then name macOS.
  - If Safari's captures cannot be had within L7, shipping three families first would change D10, and
    that would be put again.
- **Taken 2026-09-29.** The maintainer captures, by hand, with no automation:
  - **On Windows: Chrome, Edge and Firefox.** Those profiles' version strings name Windows.
  - **On a Mac: Safari and Edge.** Safari's profile names macOS. The Mac Edge capture is evidence, not
    a profile: diffed against the Windows Edge capture, it shows whether the Chromium shape is the same
    across platforms.
  - **Safari ships for macOS in L7.** iOS is a separate profile (design §6.7), and comes later.
- **How a capture works**, as explained to the maintainer on 2026-09-29:
  - The tool is a local HTTPS server which a real browser visits in a fresh profile, so that no
    extension or cookie adds headers. The tool never launches or drives a browser: automation can change
    the behaviour it would record.
  - It keeps the raw ClientHello, which is sent before any certificate is seen. After the handshake —
    the operator trusts a temporary local CA, or clicks through the warning — it keeps the decrypted
    opening of the HTTP/2 connection.
  - The page it serves loads a subresource and issues a `fetch`, so one visit yields all three request
    kinds. A second pass, offering only `http/1.1`, yields the HTTP/1.1 casing and order.
  - It writes the raw bytes and a summary derived from them. It runs on the machine that runs the
    browsers.
  - It takes about fifteen minutes of setup per machine, then about five minutes per browser.
  - The shape — TLS, HTTP/2 and header order — belongs to the browser's own stack: BoringSSL for Chrome
    and Edge, NSS for Firefox. The version strings belong to the operating system. That is why
    the design keeps them apart.
- **What a capture asks of the operator**, from the review's F5:
  - **A hosts-file name**, `capture.test` → `127.0.0.1`, on each capture machine. Not an IP address,
    which sends no SNI, and not `localhost`, which browsers special-case.
  - **A temporary local CA**, trusted for the session and removed after. Clicking through a
    certificate warning works, but moves the navigation onto a new connection.
  - **On the Mac, a python.org or Homebrew Python 3.** Apple's bundled one may not link OpenSSL. The
    tool prints its TLS library and refuses to run without TLS 1.3 and ALPN.
  - **The URL typed into the address bar.** Following a link changes `sec-fetch-site` and
    `sec-fetch-user`.
  - **A fresh browser profile, visited twice a few minutes apart.** Chrome fetches its field-trial
    settings soon after first start, and the two captures must agree.
  - **The browser's exact version recorded.**
- **Revised 2026-12-20 by the maintainer: there is no hand capture. The ground truth is curl-impersonate's
  published data.**
  - **Why.** The hand capture needs a trusted local CA and a hosts-file entry on each machine, which the
    maintainer judged too intrusive.
    - The profiles already exist as open source. `lexiforest/curl-impersonate` is the maintained fork of
      curl-impersonate. It is MIT-licensed, and Python's `curl_cffi` packages it. Upstream curl ships no
      browser profiles.
    - Its `tests/signatures/` holds signatures recorded from real browsers, among them Chrome 150, Firefox
      144 and Safari 26.0.1. Its newer Chrome 151, 152 and 154, Firefox 153, 154, 155 and 160, and Safari
      27.0 files are `partial: true`: generated from its own profile options, not recorded. *Corrected
      2026-12-21: this said that Chrome 152 and 154 were recorded.*
    - Its tests check its own ClientHello and HTTP/2 headers against those signatures.
  - **The source.** Each profile is derived from one cited release and commit of curl-impersonate:
    - its recorded signature, for the TLS ClientHello;
    - its profile, for the HTTP/2 opening and the default headers. *Refined 2026-12-21 by (a) below: the
      HTTP/2 opening and the headers come from the recording too, and the profile supplies only what the
      recording lacks.*

    Its MIT notice is kept beside anything copied from it. *From 2026-12-23 the original project's is kept
    beside it as well, since the fork's no longer carries it, and each citation names the fork (the L7-E note's Q8
    and Q9).*
  - **What it does not supply.** This is INFERRED from its documentation, and is checked in its files at
    L7-E:
    - headers per request kind (script, image, `fetch`), which are then derived from the Fetch Metadata
      rules;
    - HPACK representation choices;
    - HTTP/1.1 header casing.

    Whatever cannot be sourced is listed among the profile's deviations.
  - **The source's caveats**, from its own documentation:
    - Its Edge targets are stale (99 and 101), so Edge is derived from Chrome's data with Edge's own
      brand headers.
    - Its Firefox impersonation runs on BoringSSL, not NSS. Its recorded Firefox signature is still the
      real browser's.
    - Its first Safari profiles were wrong, and were fixed later.
    - Some Chrome targets are A/B-test variants.
    - Its tests do not yet check HTTP/2 SETTINGS.
  - **What it gives up: an independent check of the source.** Its tests compare its output with its own
    signatures, so a wrong signature would not show there. Against that, these profiles are widely used to
    pass bot detection, so errors tend to be found and fixed upstream.
  - **The capture tool stays, as the diagnostic.** If a profile misbehaves against a real site, one capture
    with `scripts/impersonation/` (L7-A) shows what the browser really sends. It is off the critical path.
    - For Chrome and Edge, launch flags could replace the CA and the hosts entry:
      `--host-resolver-rules` and `--ignore-certificate-errors-spki-list`.
    - INFERRED, not checked: that those flags do not change what the browser sends.
  - **Platform.** Each profile's version strings name the platform of its cited signature.
- **Refined 2026-12-21 by the maintainer, (a): which file each profile derives from.** Each family's newest
  full recorded signature at curl-impersonate v2.4.2 (`71b5a036`), and never a `partial: true` file:
  - Chrome: `chrome_150.0.7871.127_macOS.yaml`;
  - Firefox: `firefox_144.0.0_linux.yaml`, a macOS recording despite its name - its own `os` field and its
    user-agent say macOS - so the profile is macOS;
  - Safari: `safari_26.0.1_macOS.yaml`;
  - Edge: Chrome 150's, with Edge's own brand headers — the one family that does not take its own newest
    recording, `edge_120.0.2210.61_linux.yaml`, which is thirty Chromium releases older.

  The HTTP/2 opening and the headers come from the same recording, and curl-impersonate's own profile
  options only supply what a recording lacks. *Firefox's platform and Safari's version were refined later
  the same day by the maintainer, from the files themselves: (a) had named Firefox as Linux and Safari as
  26.0, and 26.0.1 is Safari's newest full recording.*
- *Extended 2026-12-28 by the maintainer* (decision D of `issues/http2-full-review-2026-12-27-record.md`): where
  curl-impersonate's data has nothing, a browser's own source at the release which the profile names counts as a source.
  The profiles use it since CS-35 of `http2-full-review-implementation-plan.md` (2026-12-30), whose Appendix B cites the
  files and lines.

### D-L7-2 — where the capture endpoint lives

- **What it is.** The endpoint does four things:
  - it terminates TLS with a local certificate, and keeps the ClientHello exactly as received;
  - it negotiates `h2`, and keeps the preface and frames up to each stream's first `HEADERS`;
  - it decodes HPACK so the header order is readable;
  - it serves a page that issues the `fetch` and loads the subresource.

  It writes raw bytes, and a summary derived from them.
- **What happens if it is not done.** There are no captures (D-L7-1).
- **Risk and reach.** A test tool; it ships nothing. The one real risk is that its parsers are wrong, and
  wrong ground truth is worse than none.
- **The undecided part — which implementation:**
  - **(a) A Python tool under `scripts/impersonation/`.**
    - The standard library's `ssl` with a `MemoryBIO` keeps the ClientHello bytes.
    - HPACK comes from the pure-Python `hpack` package, added to the dev venv's requirements, or from
      about 200 lines written in the script, Huffman table included.
    - It runs wherever Python 3 does: this host, the Mac, and the Windows venv.
  - **(b) A small C++ program built on baselib's own HPACK decoder, frame codec and ClientHello
    parser.** It adds no dependency. But the ground truth would come from the implementation it is
    meant to check.
- **Recommendation: (a), with the `hpack` package.**
  - The tool is independent of the code under test, so it cross-checks our parsers rather than
    repeating their mistakes.
  - The raw bytes are stored either way, so any derivation can be re-run.
  - **Reverses to (a) without the package** if you would rather not add a dev-only Python dependency.
    **To (b)** if a Python runtime is unavailable on a capture host.
- **Taken 2026-09-29: (a) with no new package.** The HPACK decoding, Huffman table included, is written
  in the script. It is tested against RFC 7541's Appendix C examples, and cross-checked against
  baselib's own decoder on the same bytes.
  - The whole tool is nearer 800 to 1,200 lines than the HPACK part's 200 (the review's F16). It has to
    serve the page, so it includes a minimal HTTP/2 server.
  - `ssl` never exposes the ClientHello. The tool keeps every byte it reads from the socket before
    feeding it to the `MemoryBIO`, and reassembles the hello across reads and records.

### D-L7-3 — S7.5's vectors, pinned in two decoder states

- **What it is.** The header vectors pin `accept-encoding` as sent. That value depends on the
  registered decoders, which today are none (§2).
- **What happens if it is not done.** Every header vector pins "header omitted". The day the real
  decoders are registered, every one of them has to be re-pinned, in the prototype's change-set rather
  than in L7's.
- **Risk and reach.** Test-only. A test decoder registered through the public registry is all it needs.
- **The undecided part.** Two states, or only today's.
- **Recommendation: two states per profile.**
  - With no decoders: the header is omitted and the deviation is listed.
  - With test decoders registered for `gzip`, `deflate`, `br` and `zstd`: the header is exact.

  The prototype's adoption then only confirms the second state with the real decoders.
  **Reverses** if you would rather keep L7's vectors to today's behaviour alone.
- **Taken 2026-09-29: two states**, as recommended.

### D-L7-4 — how far the spike tests the custom-extension workarounds

- **What it is.** D23 already decided the policy: GREASE, ECH-GREASE and an inert ALPS decoy through
  `SSL_CTX_add_custom_ext` are evaluated, default off, and none is adopted without evidence. What is
  open is where that evidence comes from.
- **What happens if it is not done.** The workarounds stay off, and Chrome stays `Ja4Candidate`
  without a measured match. That is safe, but it is the one lever for Chrome's JA4. *Corrected
  2026-09-30. The decoys are not enough on their own: this build cannot send certificate compression
  (extension 27), so Chrome's JA4 cannot match here with the decoys on or off. By Decision 2 (§3),
  Chrome and Edge are graded `Approximate` in L7. The choice taken below, decoys off, is unaffected.*
- **Risk and reach.**
  - Testing against **local server stacks** reaches nothing outside this machine: OpenSSL's
    `s_server`, nginx, Go's `crypto/tls`, and a BoringSSL-based server if one can be built here.
  - Testing against **public endpoints** sends crafted handshakes to third parties, which is an
    outward action.
- **The undecided part.** Local stacks only, or public endpoints too.
- **Recommendation: local stacks only in L7.** Record the evidence, and leave every workaround off.
  Interop against named public endpoints would be a later step, approved separately, with the list of
  endpoints. **Reverses** if you want a workaround adopted within L7. That needs public interop
  evidence, and so a list of endpoints you approve.
- **Taken 2026-09-29: off, with a light local check.**
  - The spike checks the decoy ECH and ALPS extensions against the TLS servers already on this host,
    records the result, and leaves every workaround off in L7. Nothing leaves the host.
  - Those servers are all OpenSSL-based: the system's 3.0.13 `s_server`, Python's `ssl`, and baselib's
    own test servers on 3.5.4. nginx, Go and BoringSSL are not installed. Such a check cannot justify
    turning a workaround on, which is why none is.
  - Chrome's report lists the missing extensions.
  - Testing against public endpoints is not part of L7. It would be a separate step, approved with its
    list of endpoints.

### D-L7-5 — what L7 computes for `sec-fetch-site`

Put to the maintainer on 2026-09-29, from the Fable review's F2.

- **What it is.**
  - Browsers send `sec-fetch-site` on every request. It is `none` for a navigation the user typed;
    `same-origin` when the page and the request share scheme, host and port; `same-site` when they
    share a registrable domain, such as `www.example.com` and `api.example.com`; and `cross-site`
    otherwise.
  - Telling `same-site` from `cross-site` needs the Public Suffix List, since `a.github.io` and
    `b.github.io` are different sites. The design has none (§5.6, for the cookie jar).
  - The library also does not know which page a request "comes from", unless the caller says.
- **What happens if it is not done.** Every request carries the captured literal. A same-origin `fetch`
  is then right, but a request to another origin carries a claim a WAF can check against the `origin`
  and `referer` headers it also sees.
- **Risk and reach.** `ClientSession.h` only: header computation. No transport change.
- **The undecided part.** How much the library computes, and who supplies what it cannot know.
- **The options:**
  - **(a)** Send the captured literal by default. With a caller-supplied initiator origin, compute
    `none`, `same-origin` or `cross-site`, **never** `same-site`, recompute on each redirect hop, and
    list the rule in the report as a deviation. This is the review's recommendation.
  - **(b)** As (a), and the caller may also declare a request `same-site`. Only the caller can know
    that without a suffix list. The library never guesses.
  - **(c)** Adopt the Public Suffix List as data. `same-site` is then computed exactly, and the cookie
    jar could use it too. It adds a data file to refresh, a treadmill of its own.
- **Recommendation: (b).** It is exact wherever the library can be exact. It is truthful where only the
  caller knows. It adds no data dependency. And it leaves (c) open later without an API change,
  because the initiator parameter stays.
- **Reverses** to (c) if impersonated traffic regularly spans subdomains of one site and callers
  cannot be relied on to declare it.
- **Taken 2026-09-29: (b)**, as recommended.

### Put to the maintainer on 2026-09-30, during Phase 1 — all five taken the same day

Each was put in the decision shape. None blocks L7-A, L7-C or L7-D. **Taken 2026-09-30: every
recommendation below, as recommended.** In the order of what lands first:
- **CS-11**, a dedicated core change-set gated on the whole suite, lands first after the pause. It
  carries Decision 4's (ii) and Decision 3's include, each as its own commit.
  *Superseded 2026-12-20 by the maintainer's one commit per unit (below): CS-11 carries both in its one
  commit. Landed 2026-12-21.*
- **L7-B's part 2** then implements Q2's (b).
- **Decision 2's (A)** is applied by L7-E when it assigns the grades.
- **The workflow's setup line** is recorded in `parallel-implementation-workflow.md` §2.

- **Q2 (lane 1): which layer refuses a TLS name that is not exactly one item.** A cipher, group or
  signature-algorithm name can pass the character rule and still not be exactly one item: an alias, a
  pseudo-group, a name of the other TLS version, a typo, or a repeat.
  - The options: (a) the loader, from a copied alias list; (b) the builder, which applies each name
    alone on the linked OpenSSL; (c) both; (d) neither, correcting design §3.3's "no aliases".
  - Recommended: **(b)**. Under it the profile names what resolves on the linked OpenSSL, and the
    deviation list names the rest.
    - Groups use IANA names only.
    - A signature algorithm repeated under two spellings is a stated residual.
    - Safari's compiled-out 3DES suites become deviations.
  - **Taken 2026-09-30: (b).** L7-B's part 2 implements it in the context builder, for all three
    lists. Design §3.3's "no aliases" is corrected to say where it is enforced.
- **Decision 4 (lane 3): memory within one HPACK header block.** The dynamic table keeps what a block
  evicts until the block ends, and the decoder keeps decoding past the decoded bound. So the memory held
  within a block is not bounded by the table's size. This is in the HTTP/2 core today.
  - The options: (i) physical eviction with a bounded undo copy; (ii) a per-block cap on inserted
    octets, ending the connection with `ENHANCE_YOUR_CALM`.
  - Recommended: **(ii)**, in a dedicated core change-set gated on the whole suite, first after the
    pause. `Fingerprint.h` then inherits the bound. If the fix is deferred, L7-D's lane adds a bounded
    pre-check of its own.
  - **Taken 2026-09-30: (ii), in a dedicated core change-set, CS-11, first after the pause**, gated on
    the whole suite. `Fingerprint.h` inherits the bound, so its own pre-check is not needed.
    `c34a7ac`'s paragraph on its memory bound is rewritten when CS-11 lands.
  - **Refined 2026-12-20, put again and taken: (c).** CS-11's lane found that (ii) bounds memory only.
    - Past the decoded bound, the decoder still copies every field it then drops (`HpackDecoder.h:465-468`,
      `:514-519`, `:554`). A 256 KB block could still cost about 16 GiB of copying at a 64 KB table.
    - When this decision was put on 2026-09-30, the orchestrator said (ii) bounds memory and CPU together.
      That was wrong.
    - Taken: CS-11 also stops building, past the decoded bound, the fields that would be dropped. The work
      per block then grows only with the block's size.
    - It is proven by a deterministic test, preferably without production API: allocations counted in the
      test binary. The fallback is a small read-only counter on the decoder.
  - **C1-6, put 2026-12-20 and taken: (A).** The cap stays as decided, and its consequence is documented
    where a reader of the code and the design meets it. At the default profile, which advertises no
    `SETTINGS_MAX_HEADER_LIST_SIZE`, a conformant peer whose response header block inserts more than 65536
    octets into the dynamic table loses its connection and every stream on it; before CS-11 it lost that
    stream only (`issues/cs11-hpack-block-insertion-cap-design.md` §6.3).
    - It reverses to advertising a 64 KB `SETTINGS_MAX_HEADER_LIST_SIZE` in the default profile, if a real
      server is seen sending more than 64 KB of indexed headers to it.
    - If the default SETTINGS must not change, it reverses instead to raising the cap's floor to 256 KB.
  - **Landed 2026-12-21, in CS-11's commit**, to its design note
    (`issues/cs11-hpack-block-insertion-cap-design.md`, agreed 2026-12-21):
    - the cap, in `HpackDecoder.h`: a block which inserts more than the larger of the decoded bound and twice
      the table's capacity is a connection error with `ENHANCE_YOUR_CALM`, raised through
      `FrameCodec::throwConnectionError` (since the shared raiser's unit, also 2026-12-21, through
      `Globals::throwConnectionError`), and `Fingerprint.h` keeps that code. `c34a7ac`'s paragraph on
      `Fingerprint.h`'s memory bound is rewritten to state it;
    - past the decoded bound, no field built that would be dropped, shown by allocations counted in the test
      binary (`utf_baselib_h2core2/AllocationCounter.cpp`), so no production API was added;
    - nine cases in `utf_baselib_h2core2/TestHpackBlockBounds.h`, each red case red against the unfixed code
      and green after it;
    - validated by the whole-suite gate at gcc debug and clang release, compared against the parent, and by
      the 44 affected modules at clang debug and gcc release;
    - and, found by that matrix, a pre-existing gcc release build break in `utf_baselib_h2client4`'s pool test,
      gcc 15's `-Wstringop-overflow` on a null path it could not rule out, folded as a check at the call site.
- **Decision 3 (lane 1): `data/DataModelObjectDefs.h:456` uses `bl::utils::lexical_cast` without
  including `core/Utils.h`.** A file that includes a data model first does not compile, and
  `ServicesConfig.h` fails the same way.
  - Recommended: **its own commit beside Decision 4's fix**, sharing its gate. It carries a standing
    guard: a second translation unit in `utf_baselib_data` whose first include is a data model, as
    `utf_baselib/TestPublicHeaderInstantiation.cpp` already does for its headers.
  - **Taken 2026-09-30: its own commit in CS-11**, with the standing guard, so it no longer rides with
    L7-B's part 2. Its commit also rewrites `BrowserProfiles.h`'s comment on the workaround, which the
    fix makes false.
  - *Superseded 2026-12-20 by one commit per unit: it lands in CS-11's one commit.* **Landed 2026-12-21:**
    the include, the guard `utf_baselib_data/TestDataModelSelfContainment.cpp`, and `BrowserProfiles.h`'s
    comment. The guard fires on gcc and clang outside Windows; cl.exe without `/permissive-` and clang-cl
    below C++20 parse a template's member bodies only when one is instantiated, so there it guards nothing
    and the Linux builds carry the check.
- **Decision 2: Chrome's and Edge's grade in L7.** This build cannot send extension 27 (certificate
  compression), which `http-content-decoders-deferral.md` item 6 defers, so their JA4 cannot match here.
  - Recommended: **(A) `Approximate`**, re-assessed when item 6 is taken up. (B) would keep
    `Ja4Candidate`, redefined as "reachable".
  - **Taken 2026-09-30: (A).**
    - In L7, on this build, Chrome and Edge are graded `Approximate`, with their reasons listed:
      certificate compression is not built (item 6, deferred), and the ECH and ALPS decoys are off
      (D-L7-4).
    - `Ja4Candidate` keeps its definition, "expected to match". No profile carries it until item 6 and
      a decoy are adopted, and the spike is re-run then (item 6's step 5).
- **The workflow's setup section** should say to copy the git-ignored `projects/make/ci-init-env.mk`
  into each new worktree. Recommended: yes. **Taken 2026-09-30: yes.**

### Taken on 2026-12-20: the rest of L7, and L8, as sequential units

The maintainer moved every unit not yet implemented from parallel lanes to a sequential workflow. The lane
agents were stopped; each lane's worktree is removed once its unit's commit lands.
- **One unit at a time, in the main worktree.** Work a lane had begun was salvaged where it could be.
- **One reviewer**, an Opus reviewer at maximum effort, reused for every unit. A unit is reviewed until no
  issue remains; a disagreement is argued to agreement, or put to the maintainer.
- **One commit per unit**, chosen over a short series split by kind. For this workflow it sets aside three
  written rules, which CS-11's design note names with what keeps each one's purpose
  (`issues/cs11-hpack-block-insertion-cap-design.md` §10).
- **Design notes stay** for CS-11, L7-F and L7-G, each agreed before any code.
- **Validation:** clang debug while the review loop runs. Before each commit, the affected modules at gcc and
  clang, debug and release, and for a core change the whole-suite gate.
  - *Refined 2026-12-21 by the maintainer, from the unit after the shared raiser's on:* each module whose tests
    a unit adds or changes is also built once at gcc release before the first review round, and the matrix
    before the commit runs its gcc release cell first. Two units in a row had a gcc release break that only
    that matrix found: CS-11's, in a test it did not touch, and the shared raiser's, in its own new case.
  - *Refined again 2026-12-21 by the maintainer, for these sequential units, from the unit after the ASCII
    fold's on:* the affected modules are those whose objects include a header whose existing code changed,
    so whose behaviour can move *(this definition is replaced by the fourth refinement below; the rest
    stands)*. A header that only gains new API nothing calls is covered by a compile.
    The whole-suite gate runs only when the unit's record or the core rule calls for it. The ASCII fold had
    read "affected" as every module that includes a changed header, and so planned the whole suite in every
    cell. Its record says what it ran instead, which the maintainer cut for that change only.
  - *Refined a third time 2026-12-21 by the maintainer, for these sequential units:* before the commit the
    affected modules run in two cells only, gcc release first and then clang debug, and not in all four.
    gcc debug and clang release are the whole-suite gate's, when the record or the core rule calls for one.
  - *Refined a fourth time 2026-12-21 by the maintainer, for these sequential units, first applying to
    L7-B's part 2:* the affected modules are those whose code calls a changed function, directly or through
    other code. Including a header whose code changed is not enough by itself. The case was `CryptoBase.h`,
    which every module includes and whose TLS context builder L7-B's part 2 changes.
- **The order:** CS-11; then the two decided consolidations that were on no owed list, each its own unit,
  queued 2026-12-21 - the shared HTTP/2 error raiser (`issues/http2-error-raiser-consolidation-record.md`)
  and the ASCII fold (`issues/ascii-fold-consolidation-record.md`); then L7-B's part 2, L7-F, L7-E, L7-G and
  L7-H; then L8, confirmed the same day. After L8, `SimpleHttpTask`'s locale-dependent framing
  (`issues/simplehttptask-locale-dependent-framing-record.md`), decided 2026-12-21, as its own change-set
  gated on the whole suite. *Since 2026-12-21 the TLS isolation (below) comes between L7-B's part 2 and
  L7-F.* *Since 2026-12-22, CS-12, L7-F's core change-set (`issues/l7-f-wiring-design.md` §7 step 1), comes
  between the TLS isolation and L7-F, by the answers to that note's Q1 and Q2.* *Since 2026-12-22, CS-13 comes
  right after L7-F: the preface rider's refusal of a caller's Host which names another authority, which fails
  such a request on a negotiating session even against a server that speaks HTTP/1.1 alone (L7-F's code review,
  its CP1-1). The maintainer's answer that day: "Fix next, own change-set". Its design note comes first and settles
  the shape. L7-F's review suggested that the rider hand such a request back to be retried rather than refuse it,
  so that it is refused only on a connection which really is HTTP/2. A core change-set gated on the whole suite
  follows.* *Its note (`issues/cs13-rider-host-refusal-design.md`) was agreed the same day and changed the shape:
  RFC 9112 §3.2 asks an HTTP/1.1 client for the same `Host` HTTP/2 asks for, so the maintainer took "One rule, both
  protocols". Both drivers refuse such a request at submit through one shared rule, which also holds a method to a
  token; the HTTP/1.1 driver's Transfer-Encoding refusal moves from its render to its `submit( )`, so such a request
  is refused once instead of after the retries; and the rider is unchanged.* *Since 2026-12-23, CS-14, L7-E's core
  change-set, comes between CS-13 and L7-E, by the answer to that note's Q1 (`issues/l7-e-builtin-profiles-design.md`
  §8): the HTTP/1.1 driver drops a TE that no Connection field names, gated on the whole suite.* *Since 2026-12-23,
  CS-15 comes between L7-E and L7-G: a caller's `Accept-Encoding` went out when the session's was empty, contrary to
  L7-F's R1-9 (`issues/cs15-caller-accept-encoding-record.md`), found while mapping L7-G's code. The maintainer's
  answer: "Now, own change-set", gated on the whole suite.* *Since 2026-12-23, CS-16, L7-G's core change-set, comes
  before L7-G's code, by the answer to that note's Q1 (`issues/l7-g-fidelity-report-design.md` §8). The connection
  captures and publishes what it sent, and the change-set is gated on the whole suite.* *Since 2026-12-23, CS-17
  comes between CS-16 and L7-G's step 2, by the maintainer's answer to CS-16's review (its CS16-P1):
  `BaseLib_Base64UrlTests`, a case whose assertion count was random and which the clang release gate's list missed,
  is made deterministic, a test-only change-set.* *Since 2026-12-24, by the maintainer's answers that day, L8's
  order is S8.1, its note first, in two units: CS-18, its core change-set, gated on the whole suite - the generic
  disposal hook which `AppInitDone` runs before its thread pools (the note's Q1, "(A) AppInitDone hook"), the shared
  response rules, and the decided `SimpleHttpTask` locale fix, which so leaves its place after L8 ("Ride in (A)'s
  change-set") - and then the facade (`issues/l8-s8-1-compatibility-facade-design.md` §3.8, §8). Then CS-19, a
  text-only change-set which makes the 37 `notes.txt` recipes of seven other modules pass the tests' own options
  after the `--` Boost 1.90 needs ("Fix all 37, after S8.1"); then S8.2 ("Yes, after S8.1"); then S8.3, on Linux a64
  in all four cells (the implementation plan's §10).*
  - **Landed 2026-12-21:** CS-11, then the shared raiser, then the ASCII fold, then L7-B's part 2, each in its
    own unit's commit.
  - **Landed 2026-12-22:** the TLS isolation, as its two commits (§3, "The commit shape"); then CS-12, in its one
    commit; then L7-F, in its one commit.
  - **Landed 2026-12-23:** CS-13, in its one commit (`issues/cs13-rider-host-refusal-design.md` §10); then CS-14, in
    its one commit (`issues/l7-e-builtin-profiles-design.md` §8, step 1's As built); then L7-E, in its one commit
    (the same note's §8, step 2's As built); then CS-15, in its one commit
    (`issues/cs15-caller-accept-encoding-record.md` §4's As built); then CS-16, L7-G's core change-set, in its one
    commit, which carries L7-G's agreed note (`issues/l7-g-fidelity-report-design.md` §8, step 1's As built); then
    CS-17, in its one commit, which makes `BaseLib_Base64UrlTests`' assertion count fixed
    (`issues/utf-runlog-nondeterministic-sampling-record.md`).
  - **Landed 2026-12-24:** L7-G's step 2, the report, in its one commit (`issues/l7-g-fidelity-report-design.md` §8,
    step 2's As built), so L7-G is done; then L7-H, the vectors and the refresh procedure, in its one commit
    (`issues/l7-h-vectors-and-refresh-design.md` §8's As built), so L7 is done. L8 is next. Then CS-18, S8.1's core
    change-set, in its one commit, which carries S8.1's agreed note (`issues/l8-s8-1-compatibility-facade-design.md`
    §3.8's As built, §8); then the facade, S8.1's second unit, in its one commit (the same note's §8, step 2's As
    built), so S8.1 is done; then CS-19, in its one commit, the recipes: each of the 38 `notes.txt` recipes of seven
    modules which passed the tests' own options before any `--` now passes them after one, where Boost.Test takes
    them from 1.60 on, devenv3 to devenv7 (devenv2's 1.58 does not, the L7-H note). The decision named 37; the count
    had missed one whose option was in brackets.
  - **Landed 2026-12-25:** S8.2, the bl-tool command, in its one commit, which carries its agreed note
    (`issues/l8-s8-2-bl-tool-command-design.md`): `bl-tool httpclient request`, compiled in bl-tool's second
    translation unit, with its cases in `utf_baselib_apps3` and `utf_baselib_apps4`. S8.3 is next.
  - **Landed 2026-12-25:** S8.3, the final verification, in its one commit, which carries its agreed note and its
    record (`issues/l8-s8-3-final-verification-design.md`, `issues/l8-s8-3-traceability-record.md`). So L8 is done,
    and the plan with it. CS-20, the two logging races its ThreadSanitizer pass found, is next.
  - **Landed 2026-12-25:** CS-20, in its one commit, which carries its agreed note
    (`issues/cs20-logging-thread-safety-design.md`): Logging's `isEnabled( )` decides by level alone, and the test
    harness keeps other threads' lines out of Boost.Test, their warnings and errors still failing the case.
  - **Landed 2026-12-26:** CS-21, in its one commit, which carries its agreed note
    (`issues/cs21-default-windows-and-bl-tool-failures-design.md`), by the maintainer's answers of that day: a
    connection under no browser profile advertises Chrome's receive windows, 6 MiB for each stream and 15 MiB for the
    connection, the facade's included; and bl-tool's `httpclient request` says why a request failed, in one line.
  - **Landed 2026-12-27:** CS-22, in its one commit, which carries its agreed note
    (`issues/cs22-blobtransfer-cancel-counts-design.md`), by the maintainer's decision of that day on CS-21's
    RR1-1: the three blob transfer cancel cases make the same checks on every run, wherever their cancels land.

### Taken on 2026-12-21: browser impersonation leaves core crypto

The maintainer, on reading L7-B part 2's builder change: "I don't like the idea and current design where the
browser impersonation stuff is dragged into the core library and TLS crypto code. Can't this code be isolated
only to the new HTTP2 code and ideally even to the browser impersonation part of it? If the core libraries need
to be used maybe some sort of template based pluggable interface design could solve it such as the base crypto
code doesn't need to know anything about browser impersonation?"
- **The shape, as put to the maintainer.** Its detail is the unit's design note's to settle. Core keeps one
  generic client-context entry point, which takes a caller-supplied shaper as a template parameter and knows
  nothing about browsers:
  1. it applies step 1 of design §3.3: the floor, the hardening options, level 2;
  2. it calls the shaper on the native context;
  3. it re-checks the floor itself: level 2, the TLS 1.2 minimum, and every hardening option still set. A shaper
     may move only the bits that harden nothing: tickets, padding and encrypt-then-MAC;
  4. it shares the trust store and turns the session cache off.
- **What moves out of core:** the TLS profile data (`crypto/TlsClientProfile.h`), the name rules
  (`crypto/TlsNameRules.h`), the per-name checks and the applying of groups, algorithms and switches (L7-B part 2's
  builder, and S3.4's before it), the 3.5 threshold (D2), and the ClientHello parser with JA3 and JA4
  (`crypto/TlsClientHello.h`). The shaper becomes a class beside them.
- **What stays in core, being general, as proposed:** the floor check after the handshake (D4), which the HTTP
  client runs on every TLS connection; the three-step context policy; ALPN; and the ClientHello capture hook.
- **Where:** a new `httpclient/impersonation/` directory. Its design note says whether L7-C's `BrowserProfile.h`
  and `BrowserProfiles.h`, and the HTTP/2 and header profiles, join it. *Taken 2026-12-21 by the maintainer: the
  two loader headers join it. The note keeps the HTTP/2 and header profiles where they are, each being its layer's
  configuration for every connection (`issues/tls-impersonation-isolation-design.md` §5.4).*
- **The dependency direction**, *taken 2026-12-22 by the maintainer:* the session takes a profile, the planned API
  (design §5.8). So `httpclient/ClientSession.h` may include `impersonation/`, and no header under `impersonation/`
  includes one that includes it back (the note's §5.1).
- **The commit shape**, *taken 2026-12-22 by the maintainer:* two commits, an exception to one commit per unit for
  this unit only. The five headers that move change namespace, which shifts every line of them right by one indent,
  and git then no longer sees them as moves: measured on the unit's tree, they are 10 to 26% similar against git's
  50% default (`http2-l0-state/logs/l7/iso/step2/rename-similarity.log`), so one commit would show five deleted
  files and five new ones, and `git log --follow` would stop at it. So the first commit holds only the five
  `git mv`s and the `#include` lines that name the old paths, and builds as it is; the unit's commit then changes
  the namespaces in place (the note's §8).
- **When:** as its own unit, after L7-B's part 2 commits as reviewed, and before L7-F, which wires in the relocated
  builder. A design note comes first and is agreed before any code. The unit changes landed core code, so it is
  gated on the whole suite. Behaviour does not change. The proof is the same test results, and the 21 hellos of
  `issues/l7-tls-spike-record.md` identical apart from what TLS draws fresh for each connection - the random, the
  session id and the key shares - so each has the same length, extensions, JA3 and JA4.
- **Carried into its note:** L7-B part 2's Round 3 proposal P3-2, whether the cases that build a profile context
  skip below OpenSSL 3.5. Until then `issues/openssl-1x-flavor-deferral.md` lists them as expected failures.
  *Closed 2026-12-21 by the maintainer: recorded, not skipped (the note's Q2).*
- **Landed 2026-12-22**, to the agreed note `issues/tls-impersonation-isolation-design.md`:
  - core's one generic entry point is `crypto::CryptoBase::createShapedAsioSslClientContext( shaper )`. It clears
    the error queue, applies step 1 and step 2's default, calls the shaper, and re-checks the floor: the queue
    empty, level 2, the TLS 1.2 minimum, every option bit but the three which harden nothing, and a TLS 1.2
    suite. Then it shares the trust store and turns the session cache off. Its five cases are
    `utf_baselib_http2`'s `TestTlsShapedClientContext.h`, each refusal red against a hook without that check;
  - `TlsClientProfile.h`, `TlsNameRules.h`, `TlsClientHello.h`, `BrowserProfile.h` and `BrowserProfiles.h` are in
    `httpclient/impersonation/` (`bl::httpclient::impersonation`), with `TlsProfileContext.h`, whose
    `create( profile )` is core's hook with the profile as its shaper. Nothing under `crypto/` names a profile;
  - the proof that behaviour does not change is the note's §6.3: `utf_baselib_h2profiles`' counts the same but
    `TlsNameRules_PlainNameRuleIsTheBuildersRuleTests`' 32 fewer, the 21 hellos' `capture.py` summaries equal,
    and `utf_baselib_io`'s code and data unchanged in size, its debug sections smaller;
  - the whole-suite gate, gcc debug and clang release against `1ae4109`, found nothing but those, beside two cases
    that are not this unit's, which the note's "As built" names.

---

## 4. The change-sets

### 4.1 How this differs from §9

- **The capture endpoint moves first.** §9 had the capture procedure in S7.5, yet S7.1 and S7.2 need its
  output.
- **S7.2 splits in two:** the loader, validation and registry (L7-C), which needs no content, and the
  content per family (L7-E), which needs captures and grades.
- **S7.4 splits in two:** `Fingerprint.h` (L7-D), which is pure and starts at once; and the report (L7-G),
  which needs the wiring.
- **S7.1 gains the builder change it pins** (§1.3 item 6): applying the rest of the TLS profile.
- **S7.3 gains the open items of §1.3**: 1 to 5 from the layer reviews, 7 and 8 from the Fable review,
  and the header-layer computations of §4.3 items 7 to 10.
- **S7.4 gains the connection's report and its log** (§1.3 item 9).
- **S7.5 pins two decoder states** (D-L7-3), **and delivers the refresh procedure.**

### 4.2 The table

| Change-set | Slice | Delivers | Depends on | Design note | Tests |
|---|---|---|---|---|---|
| **L7-A** | §6.7 | The capture endpoint (D-L7-2), its README and self-test; the capture procedure. **Acceptance includes the review's controls (F5):** tickets off, and no hello with `pre_shared_key` (41) taken as a source; every connection recorded, with the navigation's marked; GREASE stripped; the extension *set* derived, with JA4 identical across hellos; SNI by hosts-file name; the build and field-trial-visible extensions recorded, twice; ALPN shown as `h2`; each HPACK field's representation recorded, and a cookie set so crumbling shows; two subresource destinations; a typed navigation; an interpreter check; **and the tool never closes a connection on its own initiative while a browser may still be sending** (the Windows round's G4). One connection carries the navigation, the subresource and the `fetch`, and every close it makes is a lingering one: GOAWAY (on the HTTP/1.1 pass, `Connection: close`), `shutdown( SHUT_WR )`, reads discarded until the browser's end of stream or a short bound, then `close`. The capture browsers run on Windows (D-L7-1), where a segment meeting a closed socket draws a reset that discards what the browser has not yet read (owed list W11) | D-L7-2 | no | the tool's own, with RFC 7541 Appendix C; JA3 and JA4 equal to baselib's on `TestTlsClientHello.h`'s vectors; HPACK checked against baselib's by transitivity through `TestHpack.h`; a `hello FILE` subcommand in `enableClientHelloCapture( )`'s format. *(2026-09-30, lane 2's Q1: the byte-level self-check on our own client's hello needs a C++ build, so it moved to L7-B's part 2, and to L7-E on browser bytes.)* *Landed 2026-09-30: merge `0219b6b`, after three review rounds. The gate is green on the integrated tree: the whole Python suite (749 passed; 2 skipped, Windows-only) and the end-to-end file. The tool also checks that two visits, on connections of their own, agree on the HTTP/2 opening. It checks how the navigation was reached, from its Sec-Fetch headers, and it signals interception by antivirus or a proxy. What only capture day can test is in the README's troubleshooting table: the Windows and Mac commands, and browser prerendering and quitting* *Since 2026-12-20 (D-L7-1, revised) the tool is the diagnostic for a misbehaving profile, not the profiles' source* |
| **L7-B** | S7.1 | The TLS spike, **and the builder change it pins** (F1): `createAsioSslClientContext( )` *(since the TLS isolation, 2026-12-22, `httpclient/impersonation/TlsProfileContext.h`'s `create( )`)* applies the groups and key shares, signature algorithms, `status_request`, SCT and padding, with the name allowlist extended to groups and signature algorithms through the shared rule header L7-C introduces. Each 3.5.4 knob is verified from our own captured hello. Each family's extension set is diffed against ours **both ways** *(since 2026-12-20, the family's set comes from its cited curl-impersonate signature, D-L7-1)*, and every surplus or missing extension is named with its switch; a switch found, such as `encrypt_then_mac`, is added to `TlsClientProfile` and the data model (F7). JA3/JA4 per family against the browser's. The decoy ECH and ALPS are checked against this host's OpenSSL servers only, and all left off (D-L7-4). `delegated_credentials` is never emulated. A spike record goes under `issues/`. It also runs the capture tool's parser, `capture.py hello <file>`, on our own captured hello, and records that its JA3 string, JA3 hash and JA4 equal `TlsClientHello.h`'s (lane 2's Q1, after L7-A merges). **Every addition stays inside the fake templates** (`CryptoInitT`, `AsioSslStreamWrapperT`), with no table or function at namespace scope. `utf_baselib_io` compiles these headers, and sits at 74.34 of 75 MB on `win-x86-ccl16-debug` (W16). Part 2 reports `io`'s a64 object delta, which should be about zero, and the Windows section builds `win-x86-ccl16-debug` whole (G8) | curl-impersonate's cited signatures for the comparison (D-L7-1, revised 2026-12-20); L7-C's rule header for the builder change; none for the knob checks | its evaluation method, reviewed first | `utf_baselib_h2profiles`, pinning each verified knob. **Gate: every OpenSSL-linked module** *(2026-12-21: by the maintainer's one-time exception for this unit, there is no gate: only `utf_baselib_h2profiles`, at gcc release and clang debug, and `utf_baselib_io`'s size at clang debug - the l7-b note, §9. The rule is unchanged.)*; lands before L7-F. *Landed 2026-12-21 as part 2's one commit, with the spike record `issues/l7-tls-spike-record.md`: every 3.5.4 knob verified from our own hello and pinned in `utf_baselib_h2profiles`; each family's set diffed both ways, with no surplus anywhere and every missing extension named; `encryptThenMac` joined (F7); `capture.py hello` equal to `TlsClientHello.h` on all 21 hellos; `io`'s a64 delta +2,568 bytes, all debug information, and no code or data. The Windows section is the handoff's "L7-B part 2" section.* |
| **L7-C** | S7.2a | `httpclient/BrowserProfiles.h` *(in `httpclient/impersonation/` since the TLS isolation, 2026-12-22, with its typed profile and the name rule)*: JSON to `BrowserProfile` to the three typed profiles, validating untrusted input (design §6.2); `get( id )` and `load( json )`; the version strings composed into the per-kind header lists (§4.3 item 7). **The name rule** moves to an OpenSSL-free header, shared by the loader and the builder: extended to groups and signature algorithms, anonymous and NULL suites refused, every list bounded (F8). The header is chosen to keep this change-set's gate narrow (§5). Once `CryptoBase.h` includes it, it reaches `utf_baselib_io`, so its rule lives inside a fake template, not at namespace scope (G8). *(Since the TLS isolation core includes it no more, and the fake template stays for the idiom.)* **Decides** how HTTP/1.1-only headers and the `Host` position are represented (F6). Compiles without OpenSSL (F14). *(Corrected 2026-09-30 by lane 1's Q1. The data model itself reaches OpenSSL, through `DataModelObject.h`'s `crypto/HashCalculator.h`, so a loader built on it cannot be OpenSSL-free. The rule header is OpenSSL-free. `BrowserProfiles.h` adds no OpenSSL edge beyond the data model's, names no OpenSSL identifier, and enters no `PreCompiled.h`. That is shown by include graph.)* *Landed 2026-09-30: merge `05b6ab6`, tier 1 `79d3d3d`. The gate is green: `utf_baselib_h2profiles` at clang release and gcc debug. It also delivers `httpclient/BrowserProfile.h`, the typed profile for L7-F, free of OpenSSL and JSON. Every list and every string is bounded. SETTINGS ids 1 and 6 are held to 65536 and 262144, because the session adopts both as its own HPACK bounds. F6 is decided: one default list per kind, with `host` a computed marker (§4.3 item 7a). A JSON `null` for a known property is refused with the data model's message, "Unrecognized property". Refusing it is right, and that core message is not changed on its own (review O-6)* | — | no | `utf_baselib_h2profiles`, fixtures only |
| **L7-D** | S7.4a | `http2/Fingerprint.h`, rendering the frames a `Session` produced. OpenSSL-free. *Landed 2026-09-30: merge `5fcb700`, tier 1 `e514fe2`. The gate is green: `utf_baselib_h2core2` at clang release and gcc debug, and `utf_baselib_h2core`'s objects byte-identical in both across the comment edits to `FrameCodec.h` and `Session.h`. Its line in `http2/PreCompiled.h` moves to L7-B's part 2. *Moved again 2026-12-21: L7-B's part 2 runs only `utf_baselib_h2profiles`, by the maintainer's one-time exception, so the line goes to the next change-set whose validation reaches the umbrella's 14 includers, and failing that to L7-G, with `h2core` and `h2core2` run separately (the l7-b note, §9 step 10).* *Carried 2026-12-23 by CS-16, the next change-set gated on the whole suite (the L7-G note's §5, its review's LG1-4); the TLS isolation and CS-12 to CS-15 each ran that gate and did not carry it.* Its memory bound on a hostile first block comes from CS-11, by Decision 4 (§3, taken 2026-09-30); `Fingerprint.h` inherits it from the shared decoder.* *Landed 2026-12-21, in CS-11's commit: the first block's insertions are capped at 128 KB and refused with `ENHANCE_YOUR_CALM`, which `Fingerprint.h` keeps as the refusal's code.* *Corrected 2026-12-20: this said "waits on Decision 4 (§3, pending)" after the decision was taken, which the 2026-09-30 sweep missed.* | — | no | `utf_baselib_h2profiles` or an h2core sibling, by headroom. *It went to a new sibling, `utf_baselib_h2core2`, 22.9 MB at clang debug a64, since h2core is past the target* |
| **L7-E** | S7.2b | The four built-in profiles as JSON literals, each with its grade and deviations. *Revised 2026-12-20 (D-L7-1): derived from one cited release and commit of curl-impersonate, from its recorded signature for the ClientHello and its profile for the HTTP/2 opening and the default headers, not from captures.* *By Decision 2 (§3, taken 2026-09-30), all four are `Approximate` on this build. A source suite the linked OpenSSL lacks is left out and listed as a deviation (Q2's (b))*. The source data is stored beside them as test data, with curl-impersonate's MIT notice, its release and its commit, and is read before it is committed. Headers per request kind that the source does not supply are derived from the Fetch Metadata rules, each listed as derived. Edge is Chrome's data with Edge's brand headers. Chrome first. **Acceptance:** each profile cites its source file, release and commit; no extension 41; no GREASE value in the profile; where the source records the hello as bytes, the capture tool's summary agrees with `TlsClientHello.h` on them (lane 2's Q1); every SETTINGS id 1 and id 6 within the loader's ceilings of 65536 and 262144, or that ceiling raised in this change-set with the source as its evidence and the decoder's cost re-assessed (L7-C's review, C1-1); everything not sourced is in the deviations. A header the source sends only over HTTP/2, such as Firefox's `te: trailers`, reverses F6's one list per kind (L7-C's review, O-4). *Settled 2026-12-23 by the L7-E note's Q1 (d): F6's one list per kind stands; the HTTP/1.1 driver drops a TE that no Connection field names (CS-14), which keeps `te: trailers` off HTTP/1.1, and `priority` stays on both protocols, listed.* *From L7-F's §9 Q5, taken 2026-12-22: each family's accept-language ladder is derived from its rule. The Chromium family's is nine steps, 0.9 to 0.1, from Chromium's `GenerateAcceptLanguageHeader`. Firefox's is its one captured step, since its values divide 1.0 by the count (`issues/l7-f-wiring-design.md` §3.8).* *From L7-F's code review (its CP1-2), taken 2026-12-22: each built-in profile, loaded, is applied to a TLS session and observed at a loopback peer - the first case to compose `load( )`'s output with the session, whose rules for the computed names and the ladder agree with the loader's only by reading until then.* *Its note was agreed 2026-12-23 (`issues/l7-e-builtin-profiles-design.md`), with all six of its questions taken; its core change-set, CS-14 (the HTTP/1.1 driver drops a TE that no Connection field names), lands first (§8 there).* *Landed 2026-12-23, in its one commit (the note's §8, step 2's As built): the four texts are generated by `scripts/impersonation/builtin_profiles.py` from the stored sources, which a pytest case holds the header to (its Q7); each profile cites `lexiforest/curl-impersonate`, the maintained fork (Q8); and the stored sources carry both projects' MIT notices, the original's from a pinned commit, with a README telling where each file came from (Q9).* | L7-B (grades), L7-C, the cited source | no | `utf_baselib_h2profiles`: each loads and validates, and each matches its cited source *(the match check, with the stored sources it reads, in `…h2profiles3`, since data/ is per module - the note's §6)*; *and a new numbered sibling, `utf_baselib_h2profiles4` (`…h2profiles2` is closed to new slices, `…h2profiles3` reserved): each, loaded, through a session to a loopback peer* *- as landed, `…h2profiles3` holds the stored sources and the match check, and `…h2profiles4` the composing case* |
| **L7-F** | S7.3 | The wiring (§4.3) and `session -> profile( BrowserProfile )`, gated to 3.5. *Its note was agreed 2026-12-22 (`issues/l7-f-wiring-design.md`), with all eight of its questions taken; its core change-set, CS-12, landed first the same day (§7 step 1 there).* *Landed 2026-12-22 in its one commit: the session's profile registry and `profile( BrowserProfile )`, the computed names, the casing, the languages, `sec-fetch-site` and R1-11's `Host` on a cross-origin hop (the note's §7 step 2, As built). Its code review put one pre-existing defect to the maintainer, which is CS-13 (the order line above), landed on 2026-12-23.* | L7-B (builder), L7-C; *since 2026-12-21 the TLS isolation (§3), whose relocated builder it wires in* | **yes** | a new module, `utf_baselib_h2profiles2` - *created by L7-F with 26 cases, and closed to new slices: it is over the 40 MB target from its first case* |
| **L7-G** | S7.4b | The report on the response **and on the connection** (design §6.6), with the once-per-profile-and-backend debug log. Its note chooses between two shapes (F4). **(a)** An accessor on `ClientConnection`, which changes both drivers and the seven test stubs implementing it: `Http2DriverTestUtils.h:514` (twelve modules), `utf_baselib_httpclient/TestClientContracts.h:387`, `…/TestHttpClientRequestTask.h:102` and `:528`, `utf_baselib_h2client/TestClientConnectionTaskBase.h:405`, `utf_baselib_h2client4/TestConnectionPool.h:365` — W18's file, whose fix at `:82-270` must survive — and `utf_baselib_h2client11/TestNegotiatedPublication.h:715`. Its Windows section then runs `h2client4` through tier 3's runner, where W18's harness race alone reproduced (G5). **(b)** A carrier in the connection task, published the way CS-9 publishes the negotiated protocol: written once on the strand, behind an atomic flag, readable from any thread. That shape was settled on Windows (handoff D1), and V01's lesson applies: a test waits for the publication, then reads (G6). The `accept-encoding` deviation is computed per request, from what was sent (F17). *From L7-D's merge, 2026-09-30: the fingerprint refuses our own session's opening in five named cases (`Fingerprint.h`'s class note), and the report reads such a refusal as "fingerprint not available", never as a connection failure. fingerproxy and the nginx module put HEADERS priority fields into the P part, so their strings differ from ours on Chrome-like profiles* *From L7-F (`issues/l7-f-wiring-design.md`), the deviations its note leaves to the report: the ALPN offer a connection made where it differs from the profile's list - the h2-only key's `h2` alone (F11), and the ids §9 Q3's (B) dropped; `Content-Length`, and `Host` without a marker, at the HTTP/1.1 driver's positions (§3.5, Q8); `accept-language` past the ladder's end for a family whose rule is not Chromium's, and the ladder exact only at the counts its source recorded (§3.8, Q5); and the `sec-fetch-site` rule (§3.10).* *Its note (`issues/l7-g-fidelity-report-design.md`), 2026-12-23: both of its questions are taken. Q1 is (c), the connection publishes what it sent and the report is on each response, with design §6.6 amended. That capture is a core change-set gated on the whole suite, CS-16, which lands first. Q2 is to read each TLS list back from the hello, put again after its first premise was shown wrong.* *CS-16 landed 2026-12-23, in its one commit (the note's §8, step 1's As built).* *Step 2, the report, landed 2026-12-24, in its one commit (the note's §8, step 2's As built): `httpclient/impersonation/FidelityReport.h`, and the session's snapshot of the profile and its report on each response. L7-G is done.* | L7-D, L7-F | yes, for the report's shape | *a numbered sibling of its own, the next free number when it lands: `…h2profiles3` and `…h2profiles4` are L7-E's (landed 2026-12-23), and every module which names the TLS session is over the 40 MB target from its first case (the L7-F note's §6). `utf_baselib_h2profiles2`, which this row named, is closed to new slices* *It went to `utf_baselib_h2profiles5`, 49.33 MiB at a64 clang debug (2026-12-24)* |
| **L7-H** | S7.5 | The vectors per profile, in two decoder states, pinning the profile's order whatever the registration order (F17). The `NotSupportedException` rule asserted at version numbers either side of 3.5, as S3.4's test does, and the 1.1.1w run itself owed (F14). **The version-string refresh procedure**: what is re-captured, which JSON fields change, which vectors re-pin; a refresh must not move the TLS or HTTP/2 vectors (F15). *Its owner was taken 2026-12-23: the maintainer, by hand, when curl-impersonate publishes a release with newer browsers (§6).* *Landed 2026-12-24, in its one commit (`issues/l7-h-vectors-and-refresh-design.md` §8's As built): the four `ProfileVectors_*` cases hold what each built-in profile sends to committed files, pinned by a pin mode, with the browser's own fingerprints computed beside them; the support rule was found asserted already (the note's §3.4); and the procedure is `scripts/impersonation/refreshing-the-builtin-profiles.md`. L7 is done.* | L7-E, L7-G | no | `utf_baselib_h2profiles` and `…2`; captures and vectors in `…3` if headroom requires. *They went to `utf_baselib_h2profiles5`, which already pays for the session and the peer, at 50.12 MiB at a64 clang debug (2026-12-24)* |

### 4.3 L7-F, the wiring: what its design note must settle

0. **How a profile set after construction reaches the factory** (F3). A registry object — id → TLS
   context, `Http2Profile`, ALPN offer — captured by shared pointer, and read under C2's contract. It is
   not the session, so there is no cycle through the pool. The alternative is rebuilding the pool on
   `profile( )`, which drops live connections. Recommended: the registry. *Landed in L7-F: the registry, keyed on
   each layer's content and naming its entries `<id>#<n>` (the note's §3.0 and §3.1).*
1. **A per-profile TLS context on each connection.**
   - The context is built once per `tlsProfileId`, and cached in the registry.
   - The stranded policy needs a client-context path, and the wrapper a strand constructor taking a
     client context.
   - **Two shapes, and the note measures the choice** (F12):
     - a policy variant which hides `createSocket( )`, as the stranded policy already does. It is
       additive, but it makes the impersonating session a separate instantiation of every
       policy-parameterized layer: a second policy measured 9.8 MB for the driver alone (design §5.6);
     - a client-context member on the existing stranded policy, read by its `createSocket( )`. It
       modifies a landed `tasks/` header, so by the standing rule it is a change-set of its own, gated on
       the whole suite, landing before L7-F.
   - Either way the client-role test (`! m_serverContext`, `TcpSslBaseTasks.h:251`) stays true, so SNI
     and peer verification are unchanged. The note says so.
   - **A profile id is not its content** (L7-C's review, O-1). `load( )` registers nothing, so a
     supplied profile may reuse a built-in id with different content. A cache built once per id would
     then share one context between two profiles. The note keys the cache on content, or refuses a
     clash.
   - *Settled 2026-12-22 by the maintainer (`issues/l7-f-wiring-design.md` §9 Q1): the member on the
     stranded policy, which measured at about a tenth of a second policy's cost a module (§6 there).
     Landed in CS-12, with the stream holding its own share of the context (§3.1 there, As built).*
2. **The HTTP/2 profile per connection.** The connection factory resolves `key.http2ProfileId`, through
   `http2ProfileIdOf( key )`, into the driver config's `profile`.
   - **A HEADERS dependency on an odd idle stream depends on itself** (L7-C's review, O-2, INFERRED).
     Request streams are 1, 3, 5 and so on (`StreamStateMachine.h:1026`, `:1144-1146`). So a profile
     whose HEADERS priority depends on an idle stream D, with D odd, makes request (D+1)/2 open stream D
     depending on itself. That is PROTOCOL_ERROR (RFC 7540 §5.3.1; RFC 9113 §5.3.2 deprecates the scheme
     without carrying the rule). The loader admits such a profile.
     A characterization case establishes it first: idle priorities {3} and a HEADERS dependency of 3.
     The note then settles the fix.
     *Settled 2026-12-22 by the maintainer (the L7-F note's §9 Q2): the engine opens the first request
     above every stream id the profile names, which the engine and the loader hold to 255, so the loader
     still admits such a profile and the engine makes it safe. Landed in CS-12; the characterization ran
     at the parent and recorded stream 3 depending on 3 (the note's §5, As built).*
3. **The header profile and the `accept-encoding` list** come from the browser profile, and feed the
   existing intersection. *Landed in L7-F: `profile( BrowserProfile )` sets the header layer, which each request
   snapshots (the note's §3.3).*
4. **The ALPN offer** comes from the TLS profile's `alpnProtocols`. The h2-only key keeps its h2-only
   offer, and the report on such a connection lists the narrowed offer as a deviation (F11). *Landed in L7-F,
   narrowed to the session's own offer by §9 Q3's (B) (the note's §3.4).*
5. **The HTTP/1.1 case map.** The HTTP/1.1 driver passes the profile to `Http1Codec::renderName( )`,
   **for the casing only**; the order is the session's. `orderHeaders( )` has no caller and stays
   unused (F6). *Landed in L7-F in P-1's shape: the session renders each name as it builds the headers, and
   the HTTP/1.1 driver does not change (the note's §3.5). CS-32 took `orderHeaders( )` out on 2026-12-30.*
6. **The API.**
   - `profile( BrowserProfile )` stays beside `profile( HeaderProfile )`.
   - It throws `NotSupportedException` below 3.5, through `isTlsClientProfileSupportedOnOpenSslVersion( )`
     *(since the TLS isolation, `TlsProfileContext`'s `isSupportedOnOpenSslVersion( )`)*.
     Only the 3.5-specific calls sit under `OPENSSL_VERSION_NUMBER >= 0x30500000L` (F14).
   - It is configured before use (C2).
   - It registers no decoder, per the prototype's D-5.
   - *Landed in L7-F: `profile( BrowserProfile )` and `browserProfile( )`, refused below 3.5 through
     `TlsProfileContext::isSupported( )` and on the cleartext session (§9 Q4), registering no decoder (the note's
     §3.6).*
7. **The version strings in the headers** (F2). The loader composes them into the per-kind lists, so
   that a refresh is a JSON edit. The rendering is byte-exact: `sec-ch-ua` as a structured-field list,
   in its captured brand order and with its greased brand's exact spelling; `sec-ch-ua-platform`; and
   `user-agent`. *Landed in L7-C, 2026-09-30.*
   - **7a. The `host` marker** (F6, decided in L7-C). `buildRequestHeaders( )` copies default values
     literally (`ClientSession.h:607-612`). The marker would then go out empty over HTTP/1.1, and the
     HTTP/2 driver would refuse the request. L7-F writes the request's authority into it. No built-in
     profile exists yet, so nothing reaches this today. *Landed in L7-F: the marker gets each hop's authority
     (the note's §3.7a).*
8. **`accept-language`** (F2). A session setter for the caller's languages, rendered with the profile's
   q-value ladder. The captured value is the default. *Landed in L7-F (the note's §3.8).*
9. **The `priority` header** (F2). One source, not two: the per-kind literal in `defaultHeaders`, with
   `priorityHeaderValue` removed or made that literal's source. Today the loader accepts a literal and
   a `priorityHeaderValue` that disagree. The one source is enforced in the loader, in whichever shape
   this item takes (L7-C's review, O-5). *Landed in L7-F: `priorityHeaderValue` is gone, and the loader
   refuses a document which names it and a marked `priority` (the note's §3.9).*
10. **`sec-fetch-site`**, by D-L7-5. *Landed in L7-F, walked over the chain as Fetch Metadata §2.3 walks a
    request's URL list (the note's §3.10).*
11. **W17 is not this change-set's.** The library's server-side lingering close is deferred by the
    maintainer as a product question, and is not folded here, although this change-set may be open on
    neighbouring `tasks/` files (G11).

### 4.4 The phases

| Phase | Lanes | Runs |
|---|---|---|
| **1** | L7-A, L7-C and L7-D in parallel, on disjoint files. L7-B's knob checks alongside them, on `CryptoBase.h` and `TlsClientProfile.h`, which no other Phase 1 lane touches. L7-C owns the new name-rule header; L7-B's builder commit consumes it once L7-C has merged. Three lanes' worth on two build slots, as in L0 to L6 | once the plan is approved |
| **2** | L7-F, once L7-C and L7-B's builder change land *(and, since 2026-12-21, the TLS isolation, §3)*. L7-E, family by family, from curl-impersonate's cited data, with L7-B's comparison beside it | nothing outside our control, since 2026-12-20 (D-L7-1, revised); it said "captures gate L7-E and L7-B's second half" |
| **3** | L7-G once L7-F lands. L7-H last | — |

*2026-12-20: what remains of phase 1, L7-B's part 2, and phases 2 and 3 now run as sequential units, one at a
time, in the main worktree, in the order §3 gives ("Taken on 2026-12-20").*

**Two paths run side by side:**
- **The profiles:** curl-impersonate's cited data, then L7-E, then L7-H. *Revised 2026-12-20 (D-L7-1):
  this path was D-L7-1's captures, then L7-A, then Chrome's capture.*
- **The wiring:** L7-C and L7-B's builder, then L7-F, then L7-G. *Since 2026-12-21 the TLS isolation (§3) comes
  between L7-B's builder and L7-F.* *Since 2026-12-22 CS-12 comes before L7-F and CS-13 after it, and both L7-F
  and CS-13 have landed (§3's order line).* *Since 2026-12-23 CS-15 comes before L7-G (§3's order line).*

L7-F carries a design note, its review, possibly a core change-set with a whole-suite gate, and its own
gate. So the wiring is the critical path, unless the captures take more than about three days (F16).
*Since 2026-12-20 there are no captures, so the wiring is the critical path outright.*

---

## 5. How each change-set is validated

The workflow applies unchanged:
- a brief per lane, with reserved module names;
- a design note where §4.2 says so, agreed before code;
- lane validation at clang debug, one module at a time;
- an Opus checkpoint review;
- the orchestrator's merge, tier-1 refresh, and a gate of clang release and gcc debug over the affected
  modules from the compiler's dependency files;
- the records, and v2.17's sweep.

Specific to L7:
- **Test modules** (F10).
  - `utf_baselib_h2profiles` holds the pure-data and TLS-context tests. It was 24.9 MB at clang debug
    and **49.9 MB at gcc release** at L3. The implementation plan's rule is that a slice deciding
    whether to split measures the gcc release object. Measure that before each addition, and the x86
    debug object through the Windows section. *After L7-B part 2 (2026-12-21) it is 27.4 MB at clang
    debug and **64.0 MB at gcc release**, 1.0 MB short of the 65 MB at which the l7-b note moves its
    cases to a sibling (§8 there, the maintainer's threshold of 2026-12-21). **Taken 2026-12-21 by the
    maintainer: the same 65 MB holds for L7-E's cases here**, so L7-E measures the module before each addition
    and places its cases by it.*
  - The session-level cases instantiate the session and both drivers, so they go to a new module,
    **`utf_baselib_h2profiles2`, reserved**.
  - **It will be over the 40 MB target from its first case** (the Windows round's G7). The session-level
    modules the Windows matrix measured on 2026-09-29 sit at 44.4 to 56.3 MB on `win-x86-*-debug`:
    `httpclient9` 44.4/44.7, `…10` 54.6/55.3, `…5` 55.5/56.3. So its `Main.cpp` records the reason at
    creation, as theirs do.
  - **An a64-to-x86 estimate uses the measured 1.15 to 1.25** (2^20 units), not row 5c's 1.13 to 1.17.
  - **L7-F's note measures each shape of §4.3 item 1 on this module's x86 debug object**, as well as at gcc
    release. A second policy's instantiation of every layer, in a module already near 55 MB, is what
    could reach the 75 MB ceiling. *As done: the note measured both shapes at a64, and the taken shape's x86
    objects are owed to the Windows round (the note's §6, and the Windows handoff's "L7-F" section).*
  - **`utf_baselib_h2profiles3` is reserved** for the captures and vectors, if headroom requires.
    *Since 2026-12-20 it is for the source data and the vectors (D-L7-1, revised). Since L7-E landed, 2026-12-23,
    it holds them: the built-in profiles' stored sources and the match check.*
  - `data/` cannot be shared, so a module reading a capture holds its own copy.
  - **Captures are read before they are committed.** `accept-language` names the operator's locale,
    and the tool's cookie is the only one a fresh profile should carry. *Since 2026-12-20 the same
    applies to the source data: it is read before it is committed, for its licence notice and anything
    machine-specific.*
- **The gate's reach** (F9).
  - A core change in `tasks/` gates on the whole suite.
  - A change to `crypto/CryptoBase.h` or `crypto/TlsClientProfile.h` reaches every OpenSSL-linked
    module, and gates on all of them. That is L7-B's builder change. *(2026-12-21: L7-B part 2 ran without
    it, by the maintainer's one-time exception; the L7-B row says what ran. The rule is unchanged.)*
    *(Since the TLS isolation, 2026-12-22, the profile headers are `httpclient/impersonation/`'s and reach only
    their includers; a change to `CryptoBase.h` still reaches every OpenSSL-linked module.)*
  - A change to `httpclient/ClientConnection.h` reaches both drivers, the pool and the session. That is
    L7-G's, if its note chooses the interface. *(2026-12-24: its note chose (c), which still changed
    `ClientConnection.h`: CS-16 added the connection's record there, and gated on the whole suite. L7-G's step 2
    did not change it.)*
  - Everything else gates on its dependents.
  - **`utf_baselib_io` on Windows** (G8). Through `AsioSslStreamWrapper.h:20`, `CryptoBase.h` and
    `TlsClientProfile.h` *(since the TLS isolation, `CryptoBase.h` alone)* are also compiled by `utf_baselib_io`,
    at 74.34 of 75 MB on `win-x86-ccl16-debug`, where the ceiling fails the build (W16; the sizes record).
    - Both headers are fake templates, so an addition inside `CryptoInitT` or another class template
      costs a module nothing it does not instantiate. L7-B and L7-C keep every new table and function
      inside one. *(2026-12-21: `TlsClientProfile.h` is plain structs, not a template. G8's conclusion
      holds because a data member adds no code: L7-B part 2 measured `io` at a64 clang debug as +2,568
      bytes, all of it debug information (2,042 in the debug sections, 528 in their relocations), and no
      code or data, `issues/l7-b-tls-spike-design.md`, "As built".)*
    - L7-B's Windows section builds `win-x86-ccl16-debug` whole, as the round did.
    - `TcpSslStrandedStreams.h` is included by no library header, so §4.3 item 1's shape (b) does not
      reach `io`.
- **The test peers, as the Windows round `f481a2d` left them** (G2, G3; the orchestrator's O4).
  - **HTTP/2.** The shared peers — `Http2TestServer.h` and `RawFrameScriptPeer.h`, through
    `HttpClientSessionTestUtils.h` — end a cleartext connection with a lingering close (W11). A scripted
    `closeConnection( )` ends the record log at `closed the connection`, the client's own close is not
    recorded, and the socket closes only once the client has closed or 5 s have passed. TLS closes as
    before. L7-F branches from a tip on which the Linux gate over those peers' twelve modules is green.
  - **HTTP/1.1.** A case against `ScriptedPeer` sends one request per script, and the script reads it
    whole before it answers. `closeSocket( )` is abortive by decision (W20, deferred as (b)). A
    multi-request keep-alive script, or one which answers on the head, is the reversing condition that
    record names: do not write one without taking (a) there first.
  - **Not the library's own `HttpServer`** as a peer in L7's new cases. Its teardown has no lingering
    close (W17, deferred).
- **What cannot run here, recorded as owed:**
  - the 1.1.1w run (S7.5). The 1.1.1w flavor does not build on this host
    (`issues/openssl-1x-flavor-deferral.md`). L7-C and L7-D add no OpenSSL dependency of their own, and
    only 3.5-specific calls are guarded, so that run is a build-and-run, not a port (F14; L7-C's wording
    corrected 2026-09-30, lane 1's Q1);
  - a Windows section in the handoff per change-set that adds tests, as for the earlier rounds.
- **The spike's measurements** go to the evidence directory before they are cited, and its record states
  what was measured and what was inferred.

---

## 6. After L7, and outside it

- **The version-string treadmill** (D10): Chrome, Edge and Firefox monthly, Safari yearly. It is an
  operating obligation once the profiles ship. L7-H delivers the procedure (F15), and its owner is a
  decision put when L7-H starts. *Taken early, on 2026-12-23, when the maintainer asked for every
  open decision: the owner is the maintainer, who runs L7-H's procedure by hand when
  curl-impersonate publishes a release with newer browsers. There is no scheduled job, since a
  refresh imports downloaded data, which stays untrusted.* *Delivered 2026-12-24 by L7-H:
  `scripts/impersonation/refreshing-the-builtin-profiles.md`, the whole refresh and every file it
  touches.*
- **Session resumption** (D22) stays out of the first version.
- **L8** (the facade, tooling and final verification) follows L7.

## 7. Estimate

**About two weeks of run time.** *Corrected 2026-09-29 by the Fable review's F16: this said "about a
week".*
- **Phase 1 takes two to three days.** It is four change-sets, each with an Opus review loop. The capture
  tool is 800 to 1,200 lines. L7-B's builder change carries a gate over every OpenSSL-linked module.
  *(It ran without one, by that exception.)*
- **Phase 2 takes four to five days.**
  - L7-F: a design note and its review, possibly a core change-set with a whole-suite gate, then its own
    gate.
  - L7-E: about half a day per family, once the captures are in. *Since 2026-12-20, from the cited
    source, with no wait.*
- **Phase 3 takes two to three days.**

The captures are the one thing outside our control. The wiring path is the critical path unless they
take more than about three days. *Revised 2026-12-20 (D-L7-1): there are no captures, so nothing outside
our control is left on the path.*

**The Windows sections run as each change-set lands** (the Windows round's G12). A section the size of
`f481a2d`'s took the Windows agent about a day, and the agent is free. That is scheduling, and the
run-time figure above does not include it.
