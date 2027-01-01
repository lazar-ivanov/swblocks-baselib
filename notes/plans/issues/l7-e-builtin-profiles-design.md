# L7-E — the four built-in browser profiles: design note

**Date:** 2026-12-23. **Status:** revision 4, whose additions, §9's Q7 to Q9, are reviewed with step 2's code; revision 3
was agreed: review Round 2 agreed to the note, and to putting its six
questions, once its six text findings were folded as worded, and they are (`http2-l0-state/l7/reviews/l7e-unit-review.md`).
**All six questions were taken on 2026-12-23, as recommended (§9):** the HTTP/1.1 driver drops a TE that no
Connection field names, as L7-E's core change-set, CS-14, first (§8); versioned ids with a family alias; the Fetch
Standard's `accept` with the navigation's `priority` kept in place; a C++ test-only YAML reader; Firefox's stream 15
a deviation; and the target table's excerpt only. **Step 1, CS-14, landed 2026-12-23, in its one commit (§8, step 1's
As built); step 2, L7-E itself, landed the same day, in its one commit (§8, step 2's As built).** **Revision 4 adds a seventh question, which the implementation raised
and the maintainer took on 2026-12-23, as recommended (§9's Q7): the texts are generated, by
`scripts/impersonation/builtin_profiles.py` from the stored sources, and a pytest case holds the committed header to
the script's output (§3.1, §3.8).** **And two more, taken the same day when the maintainer asked whether the source is
the official repository - it is the maintained fork, as D-L7-1 says (§9's Q8 and Q9): each citation names the fork,
and the original project's licence is stored beside the fork's.**
Revision 2 carried Round 1: §3.1 fills the loader's existing built-in seam (E1-1); §3.2 is a table of every model
property with its source, which is the match check's specification (E1-3, P2); the questions of §9 are in AGENTS.md's
decision shape, a sixth added for the ids (E1-2), in the order of what is decided first. Revision 3 adds Q1's
driver-level option (d), which Round 2 found (E2-1), and Q3's option (e) (E2-2).

**Why it exists:** the plan's L7-E row (S7.2b, `notes/plans/http2-l7-execution-plan.md` §4), which design D10 asks for:
Chrome, Edge, Firefox and Safari ship built in, each with an explicit grade and deviation list. The row's sources are
fixed by D-L7-1 as revised on 2026-12-20 (no hand capture: curl-impersonate's published data), its refinement (a) of
2026-12-21 (which file each family derives from), Decision 2 (A) of 2026-09-30 (all four `Approximate` on this build),
the maintainer's "Store sources too" of 2026-12-21 (the cited source files are stored beside the profiles as test
data, with the MIT notice), L7-F's §9 Q5 (the accept-language ladders) and L7-F's CP1-2 (a case composing each loaded
profile with the session, in `utf_baselib_h2profiles4`).

## 1. The goal

Four profiles, as JSON texts parsed at first use, so that built-in and supplied profiles take one code path (design
§6.2), reached as the design's sketch reaches them: `BrowserProfiles::get( id )` (`http2-design.md:1459`).

| Profile | Derived from (curl-impersonate v2.4.2, `71b5a036`) | Platform |
|---|---|---|
| Chrome 150 | `tests/signatures/chrome_150.0.7871.127_macOS.yaml` | macOS |
| Edge 150 | Chrome 150's recording, with Edge's own brand headers (§3.3) | macOS |
| Firefox 144 | `tests/signatures/firefox_144.0.0_linux.yaml`, a macOS recording despite its name | macOS |
| Safari 26.0.1 | `tests/signatures/safari_26.0.1_macOS.yaml` | macOS |

The row's acceptance, each item an assertion of §6:
- each profile cites its source file, release and commit (§3.1);
- no extension 41, and no GREASE value in a profile;
- where a source records the hello as bytes, the capture tool's summary agrees with `TlsClientHello.h` on it (lane 2's
  Q1) - none of the three does (the spike record §3), so the item is checked as vacuous, and said so;
- every SETTINGS id 1 and id 6 within the loader's ceilings of 65536 and 262144, or the ceiling raised here with the
  source as its evidence (L7-C's C1-1) - they are within: Chrome names exactly 65536 and 262144, Firefox 65536, and
  Safari neither, so no ceiling rises;
- everything not sourced is among the deviations (§3.2's table);
- a header the source sends over HTTP/2 only is kept off HTTP/1.1 by the HTTP/1.1 driver's TE rule (§9's Q1, taken as
  (d); CS-14), so F6's one list per kind stands;
- each family's accept-language ladder follows its rule (L7-F §3.8);
- each profile, loaded, applied to a TLS session and observed at a loopback peer (L7-F's CP1-2; §3.9).

## 2. What exists today

- **The loader and the typed profile** (L7-C; `httpclient/impersonation/BrowserProfiles.h`, `HeaderProfile.h`, the
  data model `data/models/HttpClientProfiles.h`): JSON to a validated `BrowserProfile`, every list and string
  bounded, no property the model does not know, `isComputed` required on exactly `host`, `accept-encoding`,
  `accept-language` and `sec-fetch-site`.
- **The built-in seam, empty** (`BrowserProfiles.h:1690-1817`): `builtInDocuments( )` returns none - "which is L7-E's
  work" - `loadBuiltInProfiles( )` loads each through `load( )` with a duplicate-id check, `builtInProfiles( )` parses
  them once at first use in a function-local static, and `get( id )` returns one or throws `NotFoundException`.
  `BrowserProfiles_UnknownBuiltInIdIsNotFoundTests` (`TestBrowserProfiles.h:2706-2726`) pins the empty set.
- **The builder**, `TlsProfileContext::create( )` (`httpclient/impersonation/TlsProfileContext.h`, since the TLS
  isolation), applies a TLS layer name by name on the linked OpenSSL and refuses what does not resolve. **The spike
  record** (`issues/l7-tls-spike-record.md` §3) already derived each family's TLS layer from these recordings, and
  measured the hellos against them; its family profiles are `http2-l0-state/logs/l7/b2/spike/src/TestL7bSpike.h`.
- **The session** (L7-F) applies a profile: its TLS context and HTTP/2 layer through the registry, its header layer
  with the four computed names, the HTTP/1.1 case map, the ladder, and one Cookie field, last
  (`ClientSession.h:948`). A request's kind defaults to `Fetch` (`ClientTypes.h:399`).
- **The engine** (CS-12) opens a client's first request stream above every stream id its profile names.
- **The source** is cloned outside the repo, at `http2-l0-state/sources/curl-impersonate/`, v2.4.2, clean:
  - **the recordings**, YAML: the ClientHello as fields - certificate compression and the extension order included -
    the first SETTINGS, the connection WINDOW_UPDATE, and the navigation's HEADERS with its pseudo-header order. The
    three cited ones' sha256s are the spike record's.
  - **the target table**, in `patches/curl.patch` (15,260 lines, sha256 `1aaba548…`): curl-impersonate's own options
    per target, in its new file `lib/impersonate.c` - the entries `chrome150` (`:4625-4707`), `firefox144`
    (`:5389-5457`) and `safari2601` (`:6354-6417`) - and the struct that defines their fields, `lib/impersonate.h`
    (`:6680-6749`). It carries what the recordings do not: the HEADERS frame's priority, cookie splitting
    (`split_cookies`), and the header names as curl spells them over HTTP/1.1.
- **No built-in profile exists.** Every case uses a fixture.

## 3. The design

### 3.1 Where the profiles live

- **The built-ins go where the loader already expects them.** `BrowserProfiles::builtInDocuments( )`
  (`BrowserProfiles.h:1701`) returns the four JSON texts, which live in a new texts-only header,
  `httpclient/impersonation/BuiltinProfileDocuments.h`. It holds `BuiltinProfileDocumentsT< E = void >`, one accessor
  per text, each a raw string literal with a fixed delimiter, and includes nothing of the loader.
  `BrowserProfiles::get( id )` returns each profile, parsed once at first use through `load( )`, as it already does.
  `BrowserProfiles_UnknownBuiltInIdIsNotFoundTests` changes: its comment and its ids - an unknown id still throws, the
  four do not.
- **The header is generated, and never edited by hand** (§9's Q7). `scripts/impersonation/builtin_profiles.py` reads
  the stored sources (§3.8) and derives every value they supply by §3.2's table - each code point by its own IANA
  table, as the match check does by its own - and holds as its data only what no source supplies: the deviations'
  text, the fetch and subresource kinds (§3.4), the ladders (§3.6), Edge's rule (§3.3) and the derived spellings
  (§3.5). It writes the header whole, and the comment after the header's licence names it. A refresh is the
  script's import of the new release (§3.8), an edit of each family's file name and of any deviation which changed,
  and a run, whose diff is what is reviewed; and `data/README.md` brought up to date, which the pytest file and the
  match check hold to `PROVENANCE`'s release and commits. It reads YAML with PyYAML's `safe_load`, declared in
  `scripts/tests/requirements-test.txt`,
  which already installs it through `moto`'s `responses` - so declaring it adds no package, and D-L7-2's "no new
  package" was the capture tool's, which runs on a capture host with the standard library alone.
- **Each text is kept under 16 KB per literal piece**, split into adjacent pieces where it is not, since MSVC refuses
  a single string literal over 16,380 bytes (C2026; INFERRED from its documented limit, not probed here); a reader of
  the header's text joins them. If every text measures well under the limit, the note says so with the sizes.
- **The ids** are §9's Q2.
- **Each profile's citation is its first deviation entry**, `source: lexiforest/curl-impersonate v2.4.2 71b5a036
  tests/signatures/<file> patches/curl.patch:<the entry's lines>` (E1-7's (i), E2-3; the fork named by §9's Q8, since
  v2.4.2 is the fork's release and not the original project's) - the recording, and the table
  entry, which supplies the HEADERS priority, the cookie crumbling and the case map. Edge's carries Chrome 150's two,
  and a second `source:` entry names its two evidence files. The model has no property for a citation and the loader
  refuses one it does not know, while a deviation is printable ASCII up to 256 bytes - each entry here about 120 -
  which the fidelity report (design §6.6) already shows.
- **Every deviation carries a stable prefix** - `source:`, `tls:`, `http2:`, `headers:` - so that the match check can
  find "is named among the deviations" by prefix and subject (P1).
- **No OpenSSL gate on loading.** The loader names no OpenSSL identifier and makes no OpenSSL call, though it compiles
  OpenSSL's headers through the data model (`BrowserProfiles.h:158-166`). Applying a profile keeps design §6.8's
  gate.

### 3.2 The derivation, as a table of every property

Each value comes from the family's recording; the target table supplies only what the recording lacks (refinement
(a)); anything else is derived by a stated rule, or is the library's default, and is listed. This table is the match
check's specification (§3.8): each row names what the check proves.

| Property | Value, and its source | Deviation |
|---|---|---|
| `id` | §9's Q2 | - |
| `family` | `chrome`, `edge`, `firefox`, `safari` | - |
| `grade` | `Approximate` (Decision 2 (A)) | - |
| `deviations[ 0 ]` | the citation (§3.1) | - |
| `tls.cipherSuitesTls13`, `…Tls12` | the recording's suites in order, by the spike's rule: each code point by its IANA name, GREASE dropped, a repeat named once, a name the linked OpenSSL cannot name left out | Safari's three 3DES suites |
| `tls.groups`, key shares | the recording's `supported_groups` and `keyshare`, by the same rule | - |
| `tls.signatureAlgorithms` | the recording's `sig_hash_algs`, by the same rule | Firefox's and Safari's SHA-1, kept out at level 2; Safari's repeated `rsa_pss_rsae_sha384` |
| `tls.alpnProtocols` | the recording's ALPN list | - |
| `tls.sessionTicket`, `statusRequest`, `signedCertificateTimestamp` | present in the recording or not | - |
| `tls.padding`, `encryptThenMac` | absent from every recording: false | - |
| the extensions the build cannot send | - | 27 for all; ECH and ALPS for Chrome and Edge; 28, 34 and ECH for Firefox |
| the extension order, the point formats | OpenSSL's | each family; and no GREASE (Chrome, Edge and Safari) |
| `http2.settings` | the recording's first SETTINGS: ids, values, order | - |
| `http2.connectionWindowUpdateIncrement` | the recording's WINDOW_UPDATE | - |
| `http2.pseudoHeaderOrder` | the recording's | - |
| `http2.headersPriority` | the table's weight less one, as the model holds the wire octet (`BrowserProfiles.h:105-106`): 255 exclusive for Chrome and Edge, 41 not exclusive for Firefox; dependency 0, since curl sets none; not set for Safari (`http2_no_priority`) | the dependency, derived |
| `http2.idleStreamPriorities` | none: none is recorded, and Firefox's Akamai text has none | Firefox's first request stream (§9's Q5) |
| `http2.cookieCrumbling` | true, the table's `split_cookies` (`curl.patch:4705`, `:5455`, `:6415`) | - |
| `http2.hpackIndexingPolicy`, `hpackEncoderTableSize` | the library's defaults, `Incremental` (`HpackEncoder.h:94`) and 0, the library's 4096 bounded by the peer (`Session.h:1411-1421`); HPACK representation choices are not supplied (D-L7-1) | each |
| `http2.hpackSensitiveFields` | *added 2026-12-30, CS-26:* `IndexAsAnyOther`, which treats no field differently, but for Firefox: `NeverIndexShortCookies`, from Firefox 144.0's `Http2Compression.cpp:1135-1168` | the entry above, which names the source for Firefox |
| `http2.livenessCheck` | *added 2026-12-30, CS-28:* `CountingPing` for Chrome and Edge, `ZeroPing` for Firefox, as their sources send a `PING` (the full review's record, §7); `NoPing` for Safari, of which that is not known | Safari's |
| `http2.windowUpdateThreshold` | the library's default, 0, the window's own (`Session.h:596`); not supplied | it |
| Safari's empty SETTINGS before its HEADERS | - | the frame order (§3.7) |
| `headers.navigation.defaultHeaders` | the host marker first and `connection: keep-alive` second, both derived (§3.5), then the recording's HEADERS: names in order, each literal as recorded, but for the computed names | the two derived entries |
| the computed names | `accept-language` (the ladder, §3.6) and `sec-fetch-site` with the recorded literal; `accept-encoding` a marker, its recorded list becoming `acceptEncoding`; `host` a marker (§3.5) | - |
| `headers.fetch`, `headers.subresource` | §3.4 and §9's Q3; *since 2026-12-30, CS-35,* from the browser's own source for Chrome, Edge and Firefox (`ENGINES` in the script) | each derived value; that the values are not recorded |
| `callerHeaderPlacement`, `callerHeaderAnchor` | `Appended`, every kind; *since CS-35* the browser's place for those three | where a browser puts `origin` and `referer` is not sourced: Safari's only |
| the Cookie field | last, the session's; *since CS-35* the browser's place for those three | its position is not sourced: Safari's only |
| `http2.hpackPseudoHeaders` | *added 2026-12-30, CS-35:* `OnlyAuthority` for Chrome and Edge, `PathIsLiteral` for Firefox, from their sources; `IndexAsAnyOther` for Safari | the entry on the defaults |
| `http2HeadersWeight`, `isEmptyBodySentAsData` | *added 2026-12-30, CS-35:* the weight of a fetch and of an image, and Firefox's empty `DATA` frame, from their sources; none for Safari | - |
| `http1CaseMap` | §3.5 | the names the table does not spell; Safari's whole map |
| `headers.acceptLanguageQValues` | §3.6 | Safari's |
| `userAgent`, `secChUaBrands`, `platform` | the recording's; Edge's derived (§3.3) | Edge's |

The deviation count is about twenty per profile, against the loader's 64, and each entry is kept well under its
256 bytes - the citations 122 to 130, and the longest entry, Edge's second citation, 165.

### 3.3 Edge

Edge is Chrome 150 below the headers (refinement (a); design §6.3), so its TLS and HTTP/2 layers and their deviations
are Chrome's. Its brand headers are derived, not recorded: Chrome 150's `sec-ch-ua` with `"Microsoft Edge"` for
`"Google Chrome"`, and Chrome 150's user-agent with ` Edg/150.0.0.0` appended - the shape Edge 120's recording shows
beside Chrome 120's (`edge_120.0.2210.61_linux.yaml`, `chrome_120.0.6099.71_linux.yaml`, the same names, order,
SETTINGS and WINDOW_UPDATE). Both files are stored with the three, as Edge's evidence. Both derived values are listed.

*Corrected 2026-12-23, when step 2's script first checked the pair (§9's Q7):* the pair differs in more than the
brand and the user-agent's tail, as revision 3 said it did not. Edge 120's `accept` leaves out Chrome 120's
`image/avif`; only Edge 120's hello carries `padding` (21) - an extension a hello carries by its length (RFC 7685),
not by its browser (INFERRED); and only Chrome 120's recording has an empty SETTINGS before its HEADERS - the frame
§3.7 reads in Safari's as the ACK of the server's SETTINGS, whose place is the capture's timing (INFERRED). Edge 150
keeps Chrome 150's `accept` and opening, under refinement (a), and the profile lists the `accept` as derived; that
Edge 120 had not yet taken up AVIF is a likely reason, NOT VERIFIED from any stored source.
The script holds the pair to exactly these differences, so a refresh whose pair differs in anything else stops it.

### 3.4 The fetch and subresource kinds

The recordings hold a navigation only, and **fetch is every request's default kind** (`ClientTypes.h:399`), so the
derived kind carries most traffic. The row derives the other kinds "from the Fetch Metadata rules, each listed as
derived". Those rules settle the four `sec-fetch-*` names: `fetch` is `cors` and `empty` with no `sec-fetch-user`; a
subresource is `no-cors`; neither carries `upgrade-insecure-requests`. They do not settle:
- the names' order, taken from the navigation's - a deviation, since a browser's order is not known to be the same
  across kinds (NOT VERIFIED);
- `sec-fetch-site`'s literal when nothing is computed: `same-origin`, a page's fetch of its own origin, derived - the
  navigation's `none` belongs to a user-initiated navigation only;
- `origin` and `referer`, which a browser's fetch and subresource requests carry and the session does not compute:
  they are the caller's, placed by `callerHeaderPlacement` (§3.2);
- which subresource stands for the kind: an image, whose `sec-fetch-dest` is `image` - a script and a stylesheet
  differ in it and in `accept` - listed;
- `accept` and `priority`, which differ by destination and by browser: §9's Q3.

### 3.5 HTTP/1.1: what goes out, the host marker and the case map

- **Which names go out over HTTP/1.1 is not sourced for any family**: the recordings are HTTP/2 only. The HTTP/1.1
  rendering is the HTTP/2 list, with the host marker first and `Connection: keep-alive` second - both in the list,
  and listed as derived (INFERRED: every family sends `Host` first and keeps the connection alive). `te` and
  `priority` are the names a browser may send over HTTP/2 only (L7-F §3.9 handed `priority`'s case here), so §9's Q1
  decides the class.
- **The case map, for Chrome, Edge and Firefox, from the target table:** curl sends a header name as the table spells
  it, so the table's spellings are curl-impersonate's HTTP/1.1 casing - Chrome's `sec-ch-ua*` in lower case and
  `Upgrade-Insecure-Requests`, `User-Agent`, `Sec-Fetch-*` and the rest capitalised; Firefox's capitalised, `Te`
  included. `Host`, `Connection` and `Cookie`, which the table does not spell, are capitalised, derived.
- **Safari's is derived:** its table entry spells every name in lower case, which is HTTP/2's spelling and not what
  Safari sends over HTTP/1.1 (INFERRED); its case map capitalises each name, listed.

### 3.6 The accept-language ladders (L7-F §3.8)

Chromium's nine steps, 0.9 to 0.1, for Chrome and Edge; Firefox's one recorded step, 0.5; Safari's one recorded step,
0.9, which L7-F did not settle - derived, and listed.

### 3.7 What the recordings say which the engine or the model does not do

- **Firefox's `te: trailers`**, which RFC 9110 §10.1.4 lets a sender put on HTTP/1.1 only beside `Connection: TE` -
  which the loader refuses, holding `connection` to `keep-alive` or `close` - and which Firefox is not known to send
  over HTTP/1.1 (INFERRED: the source records HTTP/2 only). §9's Q1.
- **Firefox's first request on stream 15**, with no PRIORITY frame recorded and none in its Akamai text. The source
  cannot show that the recorded HEADERS was the connection's first request; Firefox's later files at v2.4.2 put the
  request on stream 1, but they are `partial: true`, generated, so they are no evidence either way. The engine opens
  this profile's first request on stream 1. §9's Q5.
- **Safari's empty SETTINGS before its HEADERS.** Read as the ACK of the server's SETTINGS (INFERRED: the recording
  carries no flags), Safari waits for the server's SETTINGS before its first request, where this client sends the
  request with its preface and ACKs afterwards. Read as an empty SETTINGS of its own, this client sends none. Either
  way the frame order is listed as a deviation (E1-5).

### 3.8 The source data in the repo, and the check against it

- **The files**, stored as `utf_baselib_h2profiles3`'s test data, with the licence and a provenance file:
  - the three cited recordings and Edge's two (§3.3), byte for byte;
  - the target table's excerpt: the three entries and `lib/impersonate.h`'s struct, with their line ranges (§9's Q6);
  - `LICENSE`, the fork's MIT notice, and `LICENSE.original`, the original project's, from a pinned commit of
    `lwthiker/curl-impersonate`, since the fork's no longer carries it (§9's Q9);
  - `PROVENANCE`: the repository, the tag, the commit, the original project and its commit, each file's sha256, and
    the full patch's sha256 beside the excerpt's line ranges;
  - `README.md`, by hand: where each file came from and under which licence, for a reader of the directory.

  All of them but `README.md`, which is written by hand, are written by the script's import from a clone of the
  release, `LICENSE.original` from the file downloaded at its pinned commit (§3.1, §9's Q7): the cited files copied
  byte for byte, the excerpt cut at the entries the script finds by their target names, and `PROVENANCE` computed.

  Read before they are committed (the plan's rule): the recordings name only their recording machine's OS and the
  `en-US` locale, which the profiles carry anyway.
- **The match check applies §3.2's table to each stored source**, one case per family: every value the source
  supplies is equal, every value it does not is named among the deviations by its prefix, and the derivation's
  code-point-to-name table is the check's own - no library header has one - written from IANA's registries for the
  code points the three recordings use. The check does not read Edge's two files: they are evidence for §3.3's rule,
  stored and cited, and §3.3 states what they show. Reading the YAML is §9's Q4.

### 3.9 The composing case

Each built-in profile, loaded, applied to a TLS session over a loopback peer, which records what arrives: the
ClientHello's suites, groups, signature algorithms and ALPN (with no extension 41), the SETTINGS, the WINDOW_UPDATE,
the HEADERS priority and pseudo-header order, and each kind's header order. It is the first case to put `load( )`'s
output through the session, whose rules for the computed names and the ladder agree with the loader's only by reading
until now (L7-F's CP1-2), so it sets the caller's languages beyond the ladder's steps, and an initiator, and asserts
each computed name's value; it runs each kind over HTTP/2 and over HTTP/1.1 (the case map, and `Host` first).

The raw peer is `utf_baselib_h2profiles2`'s `WirePeer` (`TestSessionProfileHelpers.h`). A test header is never
included across modules, so it moves to the shared tree, `src/utests/include/utests/baselib/`, with what it needs -
`WireFrame`, `WireConnection`, `head_responder_t` and the readers the case uses - and its block comment says who
shares it, since "it lives in this module because no other module needs it" stops being true. The move is a
relocation with that edit, which tier 1 reports.

## 4. The alternatives

- **A second access path, a header of accessors returning loaded profiles** (revision 1's §3.1). It would leave
  `get( id )` throwing for every id and the design's sketch failing, and could not be wired to the seam later without
  an include cycle (E1-1). Not taken.
- **The JSON as files read at run time.** A library's built-in data would then need an install path; the design has
  JSON literals (§6.2). Not taken.
- **Derive Edge from its own recording.** Thirty Chromium releases old (refinement (a)). Not taken.
- **Leave the fetch and subresource kinds empty.** The session builds each kind's headers from its own list
  (`ClientSession.h`, `buildRequestHeaders( )`), so an empty kind sends no browser headers at all. Not taken.

## 5. Where the code goes

- `httpclient/impersonation/BuiltinProfileDocuments.h`, new: the four texts (§3.1).
- `BrowserProfiles.h`: `builtInDocuments( )` returns the four texts - the seam it exists for. Only
  `utf_baselib_h2profiles` includes the loader (the review's `r1-checks.log` §6).
- Under §9's Q1 (d): the HTTP/1.1 driver's render drops a TE that no Connection field names - existing code on every
  HTTP/1.1 request, so a gated change-set of its own before L7-E's code (§8). Under (a) instead: the data model, the
  loader, a mark on the request or its header list, and the HTTP/1.1 driver.
- Tests (§6) and the shared `WirePeer` (§3.9).
- `scripts/impersonation/builtin_profiles.py`, new, which writes the header and imports a release into `data/`
  (§3.1, §3.8, §9's Q7); PyYAML declared in `scripts/tests/requirements-test.txt`.

## 6. Tests

- **`utf_baselib_h2profiles`**, measured before each addition against the plan's 65 MB at gcc release (1.09 MiB of
  room after L7-F): `BrowserProfiles_UnknownBuiltInIdIsNotFoundTests` changes (§3.1); each built-in profile loads by
  `get( )`, with its id, family, grade, citation and deviations' prefixes, no GREASE, and the SETTINGS ceilings. What
  does not fit goes to `…h2profiles3`, which loads the profiles anyway.
- **`utf_baselib_h2profiles3`, reserved for the source data and the vectors** (the plan): the stored sources in its
  `data/`, and the match check, one case per family; the hello item of §1 asserted vacuous.
- **`utf_baselib_h2profiles4`, new:** the composing case of §3.9, one case per profile, over HTTP/2 and HTTP/1.1; no
  extension 41 asserted on its recorded hello.
- **Under §9's Q1 (d)**, that change-set's own cases - a caller's TE over HTTP/1.1, with and without a Connection
  field naming it - in a module with room.
- **On OpenSSL 1.1.1w** `…h2profiles4`'s cases, and any other case that applies a profile, fail by design, and are
  recorded in `openssl-1x-flavor-deferral.md`, as the maintainer took it for the TLS isolation ("No, record them").
- **`scripts/tests/test_impersonation_builtin_profiles_unit.py`, new** (§9's Q7): the committed header is byte for
  byte the script's output from the stored sources; each stored file's sha256 is the one `PROVENANCE` records; and
  the script's rules - GREASE dropped, a repeat named once, a name left out only beside its deviation - on small
  inputs of its own.

## 7. Sizes

- `utf_baselib_h2profiles` was 67,015,000 B at gcc release after L7-F (63.91 MiB), 1.09 MiB under the 65.
- `utf_baselib_h2profiles3` is a new module: the ~21 MiB floor, the loader, the YAML reading (§9's Q4) and four cases.
- `utf_baselib_h2profiles4` is a new module instantiating the session and both drivers over TLS, as
  `utf_baselib_h2profiles2` does (51.16 MiB at a64 clang debug), so it is over the 40 MB target from its first case,
  with the reason recorded in its main.
- Each JSON text is a few kilobytes, measured when written (§3.1).

## 8. Validation

L7-E's own code is a new header, a seam filled, and test data, so it is not a core change-set: clang debug through the
review loop, its modules once at gcc release before the first code round, and before its commit the modules which call
a changed function - `utf_baselib_h2profiles` (the seam and its pinning case), `…h2profiles2` (the relocation),
`…h2profiles3` and `…h2profiles4` - at gcc release then clang debug; 50 runs of its modules; tier 1 refreshed; and
the script's pytest file, with the venv's pytest, on the tree being committed (§9's Q7). Under
§9's Q1 (d), the HTTP/1.1 driver's change is a core change-set of its own, gated on the whole suite, before L7-E's
code.

**The order, by Q1's answer (taken 2026-12-23):**
- **Step 1, CS-14, L7-E's core change-set, its own unit and commit:** the HTTP/1.1 driver's render drops every TE
  field when no Connection field names `TE` (RFC 9110 §10.1.4), as the HTTP/2 driver already normalises TE; its cases
  are a caller's TE over HTTP/1.1 with and without a Connection field naming it, red at the parent. It carries this
  note, agreed, as CS-12 carried L7-F's. Gated on the whole suite, as a core change-set.
  - *As built (2026-12-23):* `Http1ConnectionTask.h`'s render drops every TE field when no Connection field names
    `TE`, through the driver's own `hasConnectionToken( )`, which reads every Connection field and every token in it
    without regard to case. `utf_baselib_httpclient11` gains
    `Http1Driver_TeGoesOutOnlyBesideAConnectionFieldNamingItTests`: six requests on one connection, the three a
    Connection field names - alone, within a list, or the second of two Connection fields - going out with their TE,
    and the three it does not without. Validation (`http2-l0-state/logs/l7/cs14/`):
    - the case is red at `e320408` on exactly the three unnamed rows, and so is a control, this tree with the rule
      taken out;
    - the 12 modules whose objects carry the HTTP/1.1 driver's render - read by symbol with gcc's `[abi:cxx11]` tag
      allowed - are green at gcc release and then clang debug: 106 of 106 cases, with no warning;
    - the whole-suite gate, gcc debug and clang release, against CS-13's change captures of `e320408`: nothing moved
      but the new case, and at clang release `BaseLib_Base64UrlTests`, the randomised case on the committed
      nondeterministic list;
    - `utf_baselib_httpclient11` is 50 of 50 clean; it grew 58,256 B at a64 clang debug (31.44 MiB) and 598,856 B at
      gcc release (63.48 MiB); tier 1 refreshed.
- **Step 2, L7-E itself, its own unit and commit:** the seam, the four texts, the stored sources, the match check, the
  composing case, and the relocation of §3.9.
  - *As built (2026-12-23):*
    - **The texts** are `httpclient/impersonation/BuiltinProfileDocuments.h`, generated by
      `scripts/impersonation/builtin_profiles.py` from the stored sources (§9's Q7): each text in two raw string
      pieces of 5,441 to 7,974 bytes, 13,403 to 15,357 bytes in all, so every piece is under half C2026's 16,380.
      Their values equal, field for field, the profiles first built by hand for this step and held to the recordings
      with PyYAML outside the repo; the deviations are the script's, by rule.
    - **The seam:** `builtInDocuments( )` returns the four; `get( )` takes a family's name for its one built-in; and
      loading them refuses two built-ins which answer to one name.
    - **The stored sources** are `utf_baselib_h2profiles3`'s `data/`, written by the script's import from the clone,
      each recording's sha256 the spike record's, with both projects' MIT notices (§9's Q9), a `README.md` telling
      where each file came from, and a `.gitattributes` beside the module so that no checkout converts their line
      ends. Each citation names the fork (§9's Q8).
    - **The match check** is that module's seven cases: one per family; one for its YAML reader, which shows what it
      reads and what it refuses; one holding each stored file to its `PROVENANCE` sha256; and the hello item, vacuous.
      The IANA names it shares with the composing case are `utests/baselib/TlsRegistryNames.h`.
    - **The composing case** is `utf_baselib_h2profiles4`'s, one case per profile, over HTTP/2 and HTTP/1.1, against
      `WirePeer`, which moved with its readers to `utests/baselib/TlsWirePeer.h` unchanged but for the sentence on
      who shares it.
    - **Validation** (`http2-l0-state/logs/l7/l7e/`):
      - the code reviewed in two rounds, every finding folded and the three proposals taken
        (`http2-l0-state/l7/reviews/l7e-unit-review.md`, and `review/` here);
      - red controls: the match check fails on each of three values altered in the generated header, each in its own
        family's case only (`ctl1`, the three alterations being `l7/l7e-ctl1.sh`'s); the composing case fails on each
        of three wrong expectations exactly where it should (`ctl2a` to `ctl2c`); `check` fails on an altered header
        and passes on one whose lines end CR LF (`check-control/`, and the pytest file's case for it); and the
        import's case for a link out of the clone fails without the bound it tests (`ec1-3-control/`);
      - the four modules - `utf_baselib_h2profiles` (41 cases), `…h2profiles2` (26), `…h2profiles3` (7) and
        `…h2profiles4` (4) - green at gcc release and then clang debug on the tree committed, 78 of 78 cases in each
        cell, with no warning (`matrix-final/`), and each 50 of 50 clean at clang debug (`runs50/`); the Python suite
        803 passed and 2 skipped, the script's own file 54 of them;
      - sizes: `utf_baselib_h2profiles` is 67,755,552 B at gcc release (64.62 MiB), 740,552 B more, 0.38 MiB under the
        65 MB, so it takes no more; at a64 clang debug `…h2profiles` is 27.61 MiB, `…h2profiles2` 51.16,
        `…h2profiles3` 23.85 and `…h2profiles4` 47.79, which is over the 40 MB target from its first case, as its main
        records;
      - tier 1 before its refresh reported exactly this unit's 20 changes, which the refresh blesses (`tier1/`).

## 9. Questions for the maintainer

In the order of what is decided first: Q1 can open a gated change-set ahead of L7-E's code, Q2 shapes the API, and Q3
sources the default kind.

**Q1. The headers a browser sends over HTTP/2 only (§3.5, §3.7).**
- **What it is.** Whether a header can be kept off HTTP/1.1, and how. Two names are in question: Firefox's
  `te: trailers`, which RFC 9110 §10.1.4 allows over HTTP/1.1 only beside a `Connection` field naming `TE`, and
  `priority`, which L7-F handed to L7-E. The source records HTTP/2 only, so it cannot show which names a browser sends
  over HTTP/1.1; the evidence is the RFC for `te`, and none for `priority`. The drivers already disagree on TE: the
  HTTP/2 driver normalises it, sending `te: trailers` or nothing (`Http2ConnectionTask.h:3279-3297`), while the
  HTTP/1.1 driver does nothing with it, so a caller's `TE` over HTTP/1.1 goes out today without the connection option
  the RFC requires.
- **What happens if it is not done.** Each name goes out over both protocols (F6), or is left out. Over HTTP/1.1,
  Firefox's `te` would breach the RFC - and `Connection: TE` the loader refuses - and Firefox is not known to send it
  there; left out, Firefox's HTTP/2 header set lacks a name it records. A caller's TE over HTTP/1.1 keeps breaching the
  RFC either way.
- **Risk, complexity and blast radius.** (a) cannot be done in the session's header building alone. The session builds
  a hop's headers before the hop has a connection (`ClientSession.h:1467-1509`), so on a negotiating session before
  the protocol is known, and a request carries a plain header list. So (a) carries a mark to the HTTP/1.1 driver - a
  new property of the request or of `http::HeaderList`, and the driver dropping the marked names - besides the data
  model and the loader: core code on every request, gated on the whole suite. (d) is one condition in the HTTP/1.1
  driver's render, also core and gated, with no model change.
- **The undecided part.**
  - (a) a per-header protocol property, carried to the HTTP/1.1 driver, with `te` HTTP/2-only and `priority` on both
    until a source says otherwise;
  - (b) `te` left out of Firefox's list, a deviation;
  - (c) both names on both protocols, which also needs the loader to accept `Connection: TE`;
  - (d) the HTTP/1.1 driver normalises TE as the HTTP/2 driver already does: it drops a TE that no Connection field
    names - RFC 9110 §10.1.4's condition. Firefox's `te` then goes out over HTTP/2 only, with no model change, and a
    caller's TE over HTTP/1.1, which today goes out without the connection option, stops breaching the RFC.
- *Taken 2026-12-23: (d), "Driver drops TE (Recommended)". It is CS-14, L7-E's core change-set (§8).*
- **Recommendation: (d)**, as L7-E's core change-set, gated on the whole suite and landing before L7-E's code, as
  CS-12 did for L7-F: the smallest change that keeps `te` off HTTP/1.1 as Firefox is inferred to, and it closes the
  drivers' TE asymmetry. `priority` stays on both protocols, listed. It reverses to (a) if a name with no RFC rule -
  `priority`, given a source - turns out to be HTTP/2-only.

**Q2. The ids.**
- **What it is.** Which names `get( )` accepts for a built-in. The design's sketch calls `get( "chrome" )`; revision 1
  proposed versioned ids (`chrome-150-macos`); the source's own 49 aliases include no unversioned one.
- **What happens if it is not done.** With versioned ids alone, the sketch's call throws, and each monthly refresh of
  the version strings (design §6.7's cadence) either renames a profile under its callers or keeps an id that names a
  different version.
- **Risk, complexity and blast radius.** API only: every caller of `get( )`, and each refresh's record.
- **The undecided part.** Versioned ids alone; versioned ids plus a family alias, `chrome` resolving to the newest
  built-in Chrome; or unversioned ids alone.
- *Taken 2026-12-23: "Versioned + alias (Recommended)".*
- **Recommendation: versioned ids plus the alias.** It reverses if pinning should be explicit: versioned ids alone,
  with the sketch changed.

**Q3. The fetch and subresource kinds' `accept` and `priority` (§3.4).**
- **What it is.** Where the values come from that the Fetch Metadata rules do not settle, for the kind every request
  takes by default and for the image subresource.
- **What happens if it is not done.** The kinds cannot be written.
- **Risk, complexity and blast radius.** Data only; but the fetch kind carries most traffic, so its values are the
  profile's most visible.
- **The undecided part.**
  - (a) the Fetch Standard's defaults: `*/*` for `fetch( )`, which may be what the browsers send too (NOT VERIFIED),
    and its image default, which the browsers' differ from; `priority` omitted, RFC 9218's default. Sourced, with the
    image's `accept` and each `priority` a deviation.
  - (b) each browser's own source code, cited by file and commit: faithful, and a second source beside D-L7-1's one.
    With `priority` omitted, the kind's header set and order lose a name every recording's browser sends on its
    navigation; (c) keeps the name in its place with the navigation's value.
  - (c) the navigation's values, each a deviation.
  - (d) curl-impersonate's own later files, which carry fetch-shaped HEADERS (`firefox155.yaml`'s; `chrome152`'s
    `http3_headers`): within the one source, but `partial: true`, which refinement (a) excludes.
  - (e) `accept` from (a), and `priority` as the navigation's value in the navigation's position, a deviation.
- *Taken 2026-12-23: (e), "Standard + keep priority (Recommended)".*
- **Recommendation: (e)**, every derived value listed: the Fetch Standard's `accept`, and a `priority` kept in the
  header set and order every recording's browser sends, with its value the one thing wrong, rather than a name
  missing from the kind every request takes. It reverses to (b) if the default kind's fidelity is worth a second
  source, and to (a) if a wrong urgency is judged worse than a missing name.
- *Reversed to (b) 2026-12-28 by the maintainer* (decision D of `http2-full-review-2026-12-27-record.md`), and *built
  2026-12-30, CS-35 of `../http2-full-review-implementation-plan.md`,* for Chrome, Edge and Firefox. Safari stays at
  (e). Its Appendix B names the places in each browser's source.

**Q4. How the match check reads the YAML (§3.8).**
- **What it is.** The stored sources are YAML, which nothing in the repo reads.
- **What happens if it is not done.** The match check cannot run, and "each matches its cited source" is unproven.
- **Risk, complexity and blast radius.** Test code only. (a)'s subset is not uniform across the three recordings,
  the files the check reads: two sequence indents (Chrome's at its key's level, Safari's under it), both quote styles,
  a trailing space after a quoted scalar (Safari's `:27`), and `!!binary` blocks.
- **The undecided part.** (a) a test-only reader of that subset, in C++, in the module beside the data; (b) a Python
  test with PyYAML declared as a test requirement - in the venv today only as a dependency of `responses`, and the
  spike already read these files with its `yaml.safe_load` (`l7/b2-spike.py:22`), outside the repo; (c) a JSON
  rendering committed beside each source, which still needs (a) or (b) to check itself against.
- *Taken 2026-12-23: (a), "C++ test-only reader (Recommended)".*
- **Recommendation: (a)**: D-L7-2 took "no new package", and (a) runs wherever the C++ suite does. It reverses to (b)
  if the reader's size or risk outweighs a declared test requirement.

**Q5. Firefox's first request stream (§3.7).**
- **What it is.** Whether the Firefox profile reproduces the recording's first request on stream 15.
- **What happens if it is not done.** Its first request goes on stream 1, a deviation.
- **Risk, complexity and blast radius.** (b) adds a first-stream-id property to the model and the engine: a gated
  change-set.
- **The undecided part.** (a) a deviation, saying what is known: the recording's request is on stream 15, ours on 1,
  and the source cannot show the recorded one was the connection's first; (b) the model gains a first stream id.
- *Taken 2026-12-23: (a), "List as a deviation (Recommended)".*
- **Recommendation: (a)**: under (b) a profile opening on 15 could be wrong where Firefox opens on 1. It reverses if a
  detector is known to read the first stream id.

**Q6. The target table's excerpt (§3.8).**
- **What it is.** How much of `patches/curl.patch` is stored.
- **What happens if it is not done.** The values the table supplies would have no stored source.
- **Risk, complexity and blast radius.** Test data only.
- **The undecided part.** (a) the three entries and `lib/impersonate.h`'s struct, with their line ranges and the full
  patch's sha256; (b) the whole patch, which modifies curl's own sources under curl's licence and opens with a hunk
  adding an `AGENTS.md`.
- *Taken 2026-12-23: (a), "Excerpt only (Recommended)".*
- **Recommendation: (a)**, curl-impersonate's own new files under its MIT notice. It reverses if the maintainer wants
  the patch whole for provenance.

**Q7. The texts' generator (§3.1, §3.8), raised by step 2's implementation.**
- **What it is.** The four texts are derived by a script: whether it is committed with them, and what it reads.
- **What happens if it is not done.** A generated header without its generator cannot be regenerated, and how it was
  made cannot be read: each refresh would transcribe its new recordings by hand, some 200 values a profile, which
  the match check catches only after the fact.
- **Risk, complexity and blast radius.** Tooling and test data only: nothing the library compiles changes, and the
  header's content is the same either way. A script which derives is about twice the size of one which holds the
  values.
- **The undecided part.** (a) the script reads the stored sources and derives every value they supply, and imports a
  release into `data/`; (b) the script holds the values as transcribed, and only formats them. Beside either: a
  pytest case requiring the committed header to equal the script's output, or a comment only; and PyYAML declared,
  or a reader of the recordings' YAML in the script.
- *Taken 2026-12-23: (a), "Stored sources (Recommended)"; the pytest case, "Yes, drift check (Recommended)"; and
  "PyYAML, declared (Recommended)".*
- **Recommendation: (a), with the pytest case and PyYAML.** The match check of §3.8 stays as Q4 took it: it runs
  with the C++ suite on every platform, and under (a) it is a second derivation from the same files, independent of
  the script's. It reverses to (b) if a refresh should stay a hand edit which the match check guards.

**Q8. Which repository the citation names, raised 2026-12-23 by the maintainer's question.**
- **What it is.** Each profile cites `curl-impersonate v2.4.2 71b5a036`, but v2.4.2 is a release of
  `lexiforest/curl-impersonate`, the maintained fork, and not of the original `lwthiker/curl-impersonate`, whose last
  release is v0.6.1. `PROVENANCE` carries the fork's URL; the profiles and the header's comment did not.
- **What happens if it is not done.** A reader of a profile looks for a v2.4.2 the original project never had.
- **Risk, complexity and blast radius.** The citation's text: the script, the generated header, the match check, two
  tests and §3.1. No library logic.
- **The undecided part.** The fork named in the citation, or the project's name kept, with `PROVENANCE` carrying the
  URL.
- *Taken 2026-12-23: "Name the fork (Recommended)".*
- **Recommendation: name the fork**, `source: lexiforest/curl-impersonate v2.4.2 71b5a036 ...`, so that a citation
  stands on its own. It reverses if a shorter citation matters more than one which stands alone.

**Q9. The original project's licence, raised the same day.**
- **What it is.** The fork's `LICENSE` names the curl_cffi developers alone. Its history shows it edited in 2024, 2025
  and 2026, and it no longer carries the original author's line, "Copyright (c) 2022 lwthiker", though the stored
  target-table code grew from the original project's (INFERRED).
- **What happens if it is not done.** Only the fork's notice travels with the stored copies.
- **Risk, complexity and blast radius.** One small file downloaded at a pinned commit, a `PROVENANCE` line and the
  checks of it. Test data only.
- **The undecided part.** Store the original notice as well; record the fact without storing it; or leave it.
- *Taken 2026-12-23: "Store it too (Recommended)". `LICENSE` of `lwthiker/curl-impersonate` at
  `822dbefe42e077fb9f3f16eaf0eca24944e5aadc` is `data/LICENSE.original`; and, the maintainer asked, `data/README.md`
  tells the whole provenance story for a reader of the directory.*
- **Recommendation: store it too**, the conservative attribution at the cost of one file. It reverses if the fork's
  notice alone is judged enough for the files as the fork distributes them.
