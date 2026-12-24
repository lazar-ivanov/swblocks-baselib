# L7-B — the TLS fidelity spike, and the builder change it pins: design note

**Date:** 2026-09-30; revisions 3 and 4, 2026-12-20; revision 5, 2026-12-21. **Status:** revision 5, agreed
2026-12-21, and **IMPLEMENTED 2026-12-21** as part 2's one commit; where part 2 differs from the text, "As built"
at the end says so. *On 2026-12-21 the maintainer decided that this code leaves core crypto, for
`httpclient/impersonation/`, in the unit after part 2 (`http2-l7-execution-plan.md` §3, "browser impersonation
leaves core crypto"); §3.5, §3.6 and "As built" describe where it is until then. Done 2026-12-22 by the TLS
isolation (`tls-impersonation-isolation-design.md`): the builder is `httpclient/impersonation/TlsProfileContext.h`'s
`create( profile )`, whose shaper runs the code of §3 on core's `createShapedAsioSslClientContext( shaper )`; the
name rule, the profile data and the parser are beside it in `httpclient/impersonation/`, and `CryptoBase.h` keeps
the floor check. This note's line numbers are part 2's.* Lane 4 wrote revisions 1 to 4
as part 1 of L7-B, and its reviewer found no open finding in revision 4b (`070239c`; the review's "Round 3 —
revision 4b"). Revision 5 carries what changed after that, in the main worktree. The sections before "As built"
are the note as agreed, and describe the code before part 2.

**Revisions.**
- r1 `7de662f`.
- r2 `dae1f7e` carries review round 1 (`http2-l0-state/l7/reviews/l7-b-note-r1.md`, agree with changes): R1-1 to
  R1-18, P-2 and P-4, and the orchestrator's OB-2, OB-3, OB-5 and OB-6, as the reviewer's dated replies word
  them. Each is marked where it landed, e.g. *(R1-1)*.
- r3 `848f62f` carries review round 2 (the same file, "Round 2 — revision 2"): R2-1 to R2-4, and the proposal
  P2-1, accepted, each marked where it landed, e.g. *(R2-1)*. It also takes in the maintainer's decisions of
  2026-09-30 (plan §3, `:355-408`): Q2 is (b), so §3.4 is decided; Decision 2 is (A); and Decision 3 moved the
  data model's include to CS-11.
- r4 `7fbcfcd` and r4b `070239c` carry review round 3 (the same file, "Round 3 — revision 3"): the major R3-1,
  with §3.4's suites block replaced by the review's text, and the nits R3-2, R3-3 and R3-4, in the review's
  wording, each marked where it landed, e.g. *(R3-1)*.
- **r5 (this)**, 2026-12-21, in the main worktree, carries four changes made after revision 4b was found clean.
  Each is marked where it landed, *(r5)*:
  - D-L7-1's revision of 2026-12-20, and its refinement (a) of 2026-12-21 (plan §3, D-L7-1). There is no hand
    capture. Each family's ground truth is its cited curl-impersonate recording, so the per-family diff (§4) runs
    in part 2 instead of waiting for captures, and the spike record cites recordings (§7);
  - the sequential workflow (plan §3, "Taken on 2026-12-20"): one commit for part 2, in the main worktree, with
    no lane and no orchestrator (§6, §8, §9);
  - the validation rule as the maintainer refined it on 2026-12-21 (§9);
  - the ASCII fold (`c8c9238`): L7-C's private fold is gone, so the builder's comparisons fold with
    `str::ascii` (§3.5).

**What it settles:** the brief's seven points — the knob verification (§2), the builder change (§3), the
extension-set diff (§4), the decoy check (§5), `utf_baselib_io`'s size (§6), the spike record's shape (§7) and
part 2's tests (§8). §9 lists part 2's steps and files *(r5)*, and §10 what stays open.

**What it implements, without reopening:** design D2, D3, D4, D22 and D23; the plan's D-L7-4; the plan review's F1,
F7, F8 and F14 with the Windows analysis's G8, as the plan's L7-B row carries them
(`http2-l7-execution-plan.md:433`, worded as `84833ad` left it, with the `capture.py hello` cross-check of §7)
*(R1-9)*; and the maintainer's Q2 (b) and Decision 2 (A) (`:375-376`, `:401-406`).

**Provenance.** Repository lines are `3184680`'s, and each is the same at the integration tip `ac729c4`, except in
the files cited at `ac729c4`: the plan, the design, and L7-C's (marked l7-c), merged at `05b6ab6`. Three units
have landed since, CS-11 (`9af9dd4`), the shared error raiser (`9820246`) and the ASCII fold (`c8c9238`). They
move lines in files this note cites, `BrowserProfiles.h` and `TlsNameRules.h` among them, so part 2 re-resolves
each repository citation on its base, `c8c9238`, before it relies on one *(r5)*.
OpenSSL's are the 3.5.4 source in the dist, each cited region copied to
`http2-l0-state/logs/l7/b/openssl-3.5.4-excerpts.txt` *(R2-3)*.
**VERIFIED**: read at the source named. **MEASURED**: observed by part 1's diagnostic (`run.log:N`, `run2.log:N`
under `logs/l7/b/diag/`) or by the reviewer's probes (`probe.log`, `probe-p5.log`, `probe-p6.log` under
`logs/l7/b/review/`, by section, P1 to P6). **INFERRED**: follows from verified facts and the rule named, and was
not checked.

**The diagnostic** was an uncommitted module, deleted after two runs; its source, logs and restore proof are in
`logs/l7/b/diag/`. It built a context with today's `createAsioSslClientContext( )`, applied each knob by its raw
OpenSSL call, and captured the hello through `enableClientHelloCapture( )` for `TlsClientHello.h` to parse. Its
control reproduces S3.6's stock hello exactly (`run.log:52`; `http2-implementation-plan.md:836-841`). Run 2 held
99 of its 100 predictions made from the source; the miss is finding 1.

---

## 1. What part 1 found that shapes the design

VERIFIED at the source and MEASURED, unless marked.

1. **Padding is on in every library context**: step 1 sets `SSL_OP_ALL`, which includes `SSL_OP_TLSEXT_PADDING`
   (`CryptoBase.h:306`; `ssl.h:462-464`), and OpenSSL pads a 256-to-511-byte hello (`extensions_clnt.c:1038`) —
   512 bytes with no call made, 269 with the bit cleared (`run.log:460`, the missed prediction `:471`;
   `run2.log:730`).
2. **Requesting SCTs requests OCSP stapling** on every connection (`ssl_lib.c:965`, `:6567`; `run.log:434`).
3. **The signature algorithms decide which TLS 1.2 suites are sent** (`t1_lib.c:2863`, `:2899`, `:3401`;
   `run.log:322`), and a read-back of the context's suites does not see it (`run2.log:745-746`).
4. **A key share is the `*` prefix**, not a tuple (`SSL_CTX_set1_curves.pod:130-134`; `run.log:100`). With no mark,
   one share goes to the leftmost group that level 2 allows and TLS 1.3 can use (`extensions_clnt.c:750-771`;
   `probe.log` P4) *(R1-12)*; a fifth mark is refused (`t1_lib.c:1655`; `run.log:137`).
5. **Names pass the character rule without being one item**: the group pseudo-names `DEFAULT`, `default` and
   `DEFAULT_SUITE_B` (`t1_lib.c:1152-1155`, `:1315`; `run.log:158`, `:172`); a repeated group, by name or by alias,
   dropped with its mark (`run.log:201`; `run2.log:720`); suite aliases, typos, a `DEFAULT…` first token, and
   anonymous, compiled-out and other-version suites, all building today beside a good name (`run.log:637-692`).
   A `SUITEB…` first token builds today too: it selects one suite, and it puts the context into Suite B mode
   (`ssl_ciph.c:1231-1278`; `probe-p6.log` P6a) *(R3-1)*.
   Alone, a name that selects nothing fails its setter with `no cipher match` (`ssl_lib.c:3406-3411`,
   `ssl_ciph.c:1315-1320`; `probe.log` P2) *(R1-2)*. A TLS 1.2 suite also resolves by its standard name
   (`ssl_ciph.c:1066-1073`; `probe.log` P1) *(R1-1)*.
6. **OpenSSL's refusals name nothing** (`run.log:210`, `:316`; `probe.log` P2).
7. **Signature algorithms**: SHA-1 names resolve and level 2 keeps them out of the hello (`t1_lib.c:2614-2624`;
   `run.log:304`), and a list of nothing but SHA-1 fails every hello (`:313`); GOST is dropped from a list silently
   and refused alone (`run.log:409`; `t1_lib.c:3748`, `:3826-3829`; `run2.log:708-711`); a second spelling — a
   brainpool legacy name, an `ML-DSA-*` name — also resolves (`t1_lib.c:3744-3747`; `probe.log` P3) *(R1-3)*.
8. **Custom extensions go first** (`extensions.c:884`; `run.log:574`), so a decoy moves JA3 but not JA4's hash.
9. **Extension 27 cannot be sent on this build**: there is no compressor (`configuration.h:178-179`;
   `extensions.c:1792-1796`), and no hello carries it; nor can it be a custom extension (`extensions_cust.c:600`;
   VERIFIED only) *(R1-17)*.

**None of this changes a grade** of design §6.3's 3.5.4 column, which is the brief's early-stop condition.

## 2. How each "yes" of §6.3's table is verified on 3.5.4 (brief item 1)

- **The method.** A test sets each knob through the part 2 builder, from a `TlsClientProfile`, never by a raw
  call, so what is pinned is the builder. It captures the hello with no peer, as
  `TlsClientHello_CapturedFromRealHandshakeTests` does (`TestTlsClientHello.h:538-561`), and parses it with
  `TlsClientHello.h`. Expected codes are IANA code points written in the test, never read back from the code under
  test (`:30-44`). Which rows are reds and which are guards is §8's *(R1-5)*.
- **The parser gains `keyShareGroups`**: the group of each `KeyShareEntry`, in order, parsed from extension 51
  with the existing bounds-checked cursor. `TlsClientHelloInfo` has no such field today (`TlsClientHello.h:45-70`);
  the diagnostic's `walkHello( )` is the shape. The change is additive: the header reaches only
  `utf_baselib_h2profiles` (grep), and neither JA3 nor JA4 reads key shares.

| # | §6.3 row (3.5.4 "yes") | Profile field → call | Assertion on the parsed hello | Part 1 |
|---|---|---|---|---|
| 1 | TLS 1.2 suite order | `cipherSuitesTls12` → `SSL_CTX_set_cipher_list` (today's) | the TLS 1.2 codes of `cipherSuites` equal the profile's, in order; the profile's algorithms cover every suite's authentication (finding 3) | `readback/control-test-profile` |
| 2 | TLS 1.3 suite order | `cipherSuitesTls13` → `SSL_CTX_set_ciphersuites` (today's) | the leading codes equal the profile's order, which is not the default `1302,1303,1301` | `run.log:33`, `:542` |
| 3 | Groups | `groups[].name` → `SSL_CTX_set1_groups_list` | `supportedGroups` equals the profile's codes, in order, not the default | `groups/reordered-star-second` |
| 4 | More than one key share | `groups[].keyShare` → the `*` prefix | `keyShareGroups` equals the marked groups, in order; with none marked, one share for the leftmost group that level 2 allows and TLS 1.3 can use *(R1-12)* | `run.log:100`; `groups/four-stars` |
| 5 | Signature algorithms | `signatureAlgorithms` → `SSL_CTX_set1_sigalgs_list` | the codes equal the profile's, in order, not the default 26; a SHA-1 name the profile gives is absent | `run.log:304` |
| 6 | ALPN | `alpnProtocols` → `setAlpnProtocolOffer`, per stream (L7-F's wiring) | the offer | already pinned: `TestTlsClientHello.h:580` |
| 7 | `session_ticket` | `sessionTicket` → clear `SSL_OP_NO_TICKET` (today's) | 35 present exactly when true | `run.log:515` |
| 8 | `status_request` | `statusRequest` → `SSL_CTX_set_tlsext_status_type( …, TLSEXT_STATUSTYPE_ocsp )` | 5 present exactly when true, with SCT off | `run.log:420` |
| 9 | SCT request | `signedCertificateTimestamp` → `SSL_CTX_enable_ct( …, SSL_CT_VALIDATION_PERMISSIVE )` | 18 present, and 5 with it (finding 2) | `run.log:434` |
| 10 | Padding | `padding` → set or clear `SSL_OP_TLSEXT_PADDING` | on a single-X25519-share hello, 269 bytes unpadded: 21 present and 512 bytes when true, absent when false; absent either way with the hybrid share *(R1-17)* | `run.log:460-486`; `run2.log:730` |
| 11 | `renegotiation_info`, not the SCSV | OpenSSL's own from 3.4: sent unless the minimum version is TLS 1.3 (`extensions_clnt.c:27-36`) *(R1-17)* | 65281 present, `0x00ff` absent | every capture here |
| 12 | `encrypt_then_mac` (new, F7) | `encryptThenMac` → set or clear `SSL_OP_NO_ENCRYPT_THEN_MAC` | 22 absent exactly when false | `run.log:489` |

The "no" rows — point formats, certificate compression, GREASE, extension order, ALPS, `delegated_credentials`
and `record_size_limit` — go to the spike record (§7), with finding 9's and §4's evidence *(P-4)*.

## 3. The builder change (brief item 2)

### 3.1 What it applies, and in which order

The function stays `createAsioSslClientContext( )` (`CryptoBase.h:762-861`), its body in the same 3.5 block:

1. **The version check** — today's (`:767`).
2. **The context and step 1** — today's (`:770-780`). Step 1 sets `SSL_OP_ALL`, which includes padding, and
   `SSL_OP_NO_TICKET`.
3. **Every name is checked before any whole list is applied** — today's rule for the cipher lists (`:786-797`),
   extended:
   - each name by L7-C's rule for its kind (§3.3);
   - §3.4's checks: the per-name probes of suites, with their repeat check *(P2-1)*, and of signature
     algorithms; group membership; the repeat checks of groups and algorithms; and the key-share count.
4. **The whole lists, last** *(R1-1)*:
   - the TLS 1.2 list with the builder's `!aNULL:!eNULL`, or the library default when it is empty, then
     `chkUsableCipherSuitesAvailable( )`; the TLS 1.3 list when it is not empty — today's (`:799-817`);
   - §3.4's TLS 1.2 count, when the profile names TLS 1.2 suites, now a post-condition *(P2-1, R3-3)*;
   - the groups, `SSL_CTX_set1_groups_list( ctx, list )`: each name, prefixed with `*` when `keyShare` is set,
     joined with `:`, with no tuple separators (finding 4). An empty `groups` makes no call and keeps OpenSSL's
     default, as an empty suite list keeps the library's (`:799-802`);
   - the signature algorithms, `SSL_CTX_set1_sigalgs_list( ctx, list )`; an empty list keeps the default.
5. **The level-2 assertion** — today's (`:826-829`), now after all four lists. Only a cipher list can carry
   `@SECLEVEL` (neither `gid_cb` nor `sig_cb` has any `@` syntax), so the move is robustness, not a fix.
6. **The trust store** — today's (`:835-840`).
7. **The extension switches**, beside today's ticket switch (`:842-845`):
   - `statusRequest` → `SSL_CTX_set_tlsext_status_type( ctx, TLSEXT_STATUSTYPE_ocsp )` when true (on a context
     it returns 1: `s3_lib.c:4028-4030`, `:4186`), under `#ifndef OPENSSL_NO_OCSP` *(R1-16)*;
   - `signedCertificateTimestamp` → `SSL_CTX_enable_ct( ctx, SSL_CT_VALIDATION_PERMISSIVE )` when true, under
     `#ifndef OPENSSL_NO_CT`. Either asked for on a build without it gets `NotSupportedException`; the dist has
     both (`configuration.h`);
   - `padding` → `SSL_CTX_set_options( ctx, SSL_OP_TLSEXT_PADDING )` when true and `SSL_CTX_clear_options( … )`
     when false, and `encryptThenMac`, new → `SSL_CTX_clear_options( ctx, SSL_OP_NO_ENCRYPT_THEN_MAC )` when
     true and `SSL_CTX_set_options( … )` when false: both explicit in both directions, so neither knob rests on
     `SSL_OP_ALL`'s composition or on a later change to step 1 *(P-2)*;
   - `sessionTicket` — today's.
8. **The session cache off** — today's (`:847`).

**Failures.** Every OpenSSL call that can fail goes through `BL_CHK_CRYPTO_API_NM`, as today. After step 3's
probes a setter can fail only on an internal error: every name has already been applied alone *(R1-2)*.

**Why this order.** Checking every name before applying a whole list is today's rule (`:786-787`); the probes need
a context, so they use this one, and the whole lists replace what the probes left (§3.4); a probe that would leave
anything else behind, the Suite B flag, is refused, and the context goes with the exception *(R3-1)*. The switches
sit together, after trust, where the ticket switch is. Groups and signature algorithms are filtered by the
security level when a hello is built, not when they are set (`tls_construct_ctos_supported_groups`,
`tls12_copy_sigalgs`), so their order among steps 4 and 7 does not matter.

### 3.2 What the switches mean, and the couplings

- **Every switch means "the extension is sent" when true**, as the four existing switches are declared
  (`TlsClientProfile.h:82-90`). A profile's defaults send none of 5, 18, 21, 22 and 35.
- **Padding.** `padding: false` clears a bit step 1 set, as `sessionTicket: true` clears `SSL_OP_NO_TICKET`
  (design §3.3); padding is a bug workaround (RFC 7685), not a hardening bit. It fires only for a hello of 256 to
  511 bytes, for the browser as for us (INFERRED for the browsers), and an unpadded hello of 508 to 511 bytes gets
  a 1-byte pad and ends at 513 to 516 bytes (`extensions_clnt.c:1048-1051`) *(R1-17)*.
- **SCT implies `status_request`** (finding 2). A profile asking for 18 without 5 builds, and its hello carries 5
  as a recorded deviation (design §6.6). No browser is known to send 18 without 5 (INFERRED).
- **The signature algorithms gate the TLS 1.2 suites** (finding 3). A capture offers algorithms for every suite
  it lists (INFERRED), so a real profile is not affected; a hand-written one can lose suites. Reported, not
  refused, and pinned by a test (§8).
- **The principle, for all three lists** *(R1-4)*: the profile names what resolves on the linked OpenSSL —
  including what level 2 later keeps out of the hello — and the deviation list names the rest, and names each
  item once: a repeat in the capture is a deviation, since the builder refuses one and OpenSSL drops one
  (`t1_lib.c:3803-3808`) *(r5)*.
- **So a suite the linked OpenSSL does not have cannot be named** (§3.4) *(R1-4)*. This build
  compiles 3DES out (`OPENSSL_NO_WEAK_SSL_CIPHERS`, `configuration.h:139-140`), so Safari's trailing 3DES suites
  resolve to nothing, and are refused. A profile names only suites the linked OpenSSL has; each suite of the
  capture it leaves out is a named deviation, which L7-E records. A SHA-1 algorithm, by contrast, resolves, and
  stays in the profile while level 2 keeps it out of the hello. An unknown suite and a compiled-out one look the
  same to OpenSSL (`s3_lib.c:4266-4284`), so telling them apart would need a table.
- **A key-share mark on a group TLS 1.3 cannot use is dropped** (`extensions_clnt.c:754-758`; `probe.log` P4)
  *(R1-12)*. If it is the only mark, or no group is TLS 1.3-capable, the context builds and its first hello fails
  (`:776-779`, `:275-278`) — the group analogue of a list of nothing but SHA-1 algorithms, which (i) handles the
  same way.

### 3.3 The name rule: L7-C's header (F8)

- **The builder applies L7-C's rule** (`crypto/TlsNameRules.h`), as the loader does, so the two cannot disagree
  on the name rule; the builder's resolution checks (§3.4) refuse more, by design *(R1-11)*.
- `CryptoInitT::isCipherSuiteNameSafe( )` (`:533`) forwards to `TlsNameRules::isNameSafe( )`, the S3.4 rule
  exactly (l7-c `TlsNameRules.h:243-270`), so the public `CryptoBaseT::isCipherSuiteNameSafe( )` (`:1579`) keeps
  its meaning and `TlsClientContext_UnsafeCipherSuiteNamesAreRefusedTests` is unchanged *(R1-11)*.
- `buildCipherListFromNames( )` applies `isCipherSuiteNameAllowed( )` (l7-c `TlsNameRules.h:314-320`) and refuses
  with the loader's three reasons: not a plain suite name, an anonymous suite, a NULL suite (l7-c
  `BrowserProfiles.h:773-783`) *(R1-11)*. Group and algorithm names take `isGroupNameAllowed( )` and
  `isSignatureAlgorithmNameAllowed( )`.
- **A new include edge in core**: `CryptoBase.h` includes `TlsNameRules.h`, which the implementation plan asks to
  be stated (`http2-implementation-plan.md:1011-1014`). `TlsNameRulesT` is a fake template (G8; §6).

### 3.4 Resolution: shape (b), taken 2026-09-30

*The maintainer took lane 1's Q2 as (b) on 2026-09-30, for all three lists, as lane 4's Q1 (i) asked: the builder
refuses what is not exactly one item (plan §3, `http2-l7-execution-plan.md:375-376`). Design §3.3 now says so
(`http2-design.md:329-336`). Round 1's R1-1, R1-3 and R1-4 are folded below.*

**The rule.** The builder refuses a profile if any name does not resolve on the linked OpenSSL to exactly one
item of its list's kind — one suite of the list's TLS version, one group, one available algorithm — or if any
name is repeated: a suite by the suite it resolves *(P2-1)*, a group or an algorithm by spelling; for signature
algorithms a repeat by alias is a stated residual, below *(R1-3)*.
Every refusal names the name. Today's builder refuses none of these (`run.log:637-692`), and OpenSSL's own
refusals name nothing (finding 6).

**Suites: a per-name probe, then the whole lists** *(R1-1, R1-2)*.
- **How.** Each name is applied alone to the context being built, after the name rule: a TLS 1.2 name as
  `SSL_CTX_set_cipher_list( ctx, "<name>:!aNULL:!eNULL" )`, a TLS 1.3 name as
  `SSL_CTX_set_ciphersuites( ctx, "<name>" )`. It resolves when the call returns 1, when that list's half of
  `SSL_CTX_get_ciphers( )` then holds exactly one suite, and when the name is that suite's OpenSSL name or its
  standard name (`SSL_CIPHER_get_name( )`, `SSL_CIPHER_standard_name( )`), compared exactly, a missing standard
  name matching nothing, as OpenSSL matches them (`ssl_ciph.c:1066-1073`, `s3_lib.c:4278`) *(R3-1)*. The
  halves are split as `chkUsableCipherSuitesAvailable( )` splits them (`:224-263`). The whole lists are applied
  last (§3.1), and cannot then fail on a name.
- **Either spelling of a TLS 1.2 suite resolves**, because OpenSSL matches both (`ssl_ciph.c:1066-1073`;
  `probe.log` P1), so both are legal. Each is its suite's own name, so both pass the name clause: all 250 spellings
  of the 125 authenticated, encrypting TLS 1.2 suites do (`probe-p6.log` P6e). L7-C's valid fixture names one of
  each (l7-c `TestBrowserProfiles.h:77-78`), and it must build. A TLS 1.3 suite has one spelling.
- **Why the name clause** *(R3-1)*. A Suite B keyword passes the name rule and selects exactly one suite, but names
  none.
  - OpenSSL replaces a TLS 1.2 rule string that begins `SUITEB128ONLY`, `SUITEB128C2` or `SUITEB192` with one
    Suite B suite, on every call (`ssl_ciph.c:1231-1278`, called at `:1445`).
  - The call also sets a Suite B flag on the context, which later calls keep (`:1246-1251`). Every connection
    inherits it (`ssl_lib.c:791`; `ssl_cert.c:201`). It replaces the client's groups and signature algorithms
    (`t1_lib.c:786-801`, `:2528-2543`).
  - Without the clause (`probe-p6.log` P6a to P6c), a keyword alone builds a context whose hello carries the Suite B
    group and algorithm, not the profile's. After a good name it fails the TLS 1.2 post-condition. Before one, the
    good name is refused as a repeat.
  - With the clause, each keyword is refused at its own probe, naming it (P6d), and the context goes with the
    exception.
  - On this build no other alias selects exactly one suite (P6a).
- **Repeats, at probe time** *(P2-1)*. Each probe records the suite it resolved, by `SSL_CIPHER_get_id( )`
  (`ssl_ciph.c:1933-1936`), before any whole list is applied. A name is refused if an earlier name of its list
  already resolved its suite, and the refusal names the first such name, in list order. That catches a name given
  twice in either list, and a TLS 1.2 suite named in both spellings: each spelling passes its probe, and the whole
  list would configure the suite once (`ssl_ciph.c:868-872`; `probe-p5.log` P5a). So the suites need no string
  check.
- **The TLS 1.2 count is a post-condition** *(P2-1)*: when the profile names TLS 1.2 suites, after the whole list is
  applied its half holds as many suites as the profile names *(R3-3)*.
  - It is checked in every build with `BL_CHK_CRYPTO_API`, as today's level-2 assertion is (§3.1, step 5).
  - On 3.5.4 no profile reaches it. Every name that passes its probe is its own suite's name, so the whole list adds
    each suite once and drops none (`ssl_ciph.c:868-872`; `probe-p6.log` P6d) *(R3-1)*.
  - It stays so that a profile is still refused if a later OpenSSL configures fewer suites than the probes
    resolved.
- **What it catches**, alone or in a list, each refusal naming its name:
  - an alias, which selects more than one suite;
  - a `DEFAULT…` first token;
  - a Suite B keyword, which selects one suite it does not name (`probe-p6.log` P6a) *(R3-1)*;
  - a typo, a compiled-out suite or a name of the other version, which select none (`probe.log` P2);
  - a TLS 1.2 standard name in the TLS 1.3 list, which selects a suite of the wrong version (`probe-p5.log` P5b).

**Groups: membership, IANA names only, no repeats.**
- **Why not a read-back.** No 3.5.4 getter returns a client's own list: `SSL_get1_groups` reads the peer's
  (`s3_lib.c:3723-3746`).
- **Membership.** Each name must be, compared case-insensitively, one of `SSL_CTX_get0_implemented_groups( ctx,
  0, … )`: one name per group the linked providers implement within the context's version range
  (`t1_lib.c:949-994`; 44 names on this build, `run.log:610`). Level 2 still keeps some of them out of the hello
  (`secp160r1`, `sect163k1`: `probe.log` P4), as it keeps SHA-1 algorithms out, and (i) accepts them the same way
  *(R1-12)*. Membership refuses `DEFAULT`, `default`, `DEFAULT_SUITE_B` and typos (`run.log:624-630`).
- **Aliases are refused, deliberately.** `P-256` resolves to one group and is refused (`run.log:620`), because a
  repeat loses a key-share mark — by name, `groups/duplicate-star-lost` (`run.log:201`); by alias,
  `groups/alias-duplicate-star-lost` (`run2.log:720`) — and only one spelling per group makes a repeat visible to
  a string comparison. A capture yields IANA names from the code points anyway.
- **No repeats**, case-insensitively, as group names are from 3.5 (`t1_lib.c:709-710`). **At most four marks**:
  `OPENSSL_CLIENT_MAX_KEY_SHARES` is internal (`ssl_local.h:792`), so the builder states the 4 with that citation.

**Signature algorithms: a per-name probe, and no repeats.**
- **How.** Each name alone is passed to `SSL_CTX_set1_sigalgs_list( ctx, name )`, before the whole list; no getter
  returns our own list. The call returns 1 exactly when the name resolves to one available algorithm
  (`t1_lib.c:3708-3808`, `:3826-3829`): measured, SHA-1 gives 1, GOST 0 and an unknown name 0
  (`run2.log:704-712`). Each probe replaces the list, and the whole list is applied last.
- **No repeats**, case-insensitively, as `sig_cb` compares (`:3746-3747`; a repeat is dropped, `:3803`).
- **A repeat by alias is not caught, and is a stated residual** *(R1-3)*.
  - `sig_cb` also accepts a second spelling (`t1_lib.c:3744-3747`). On this build those are the brainpool TLS 1.3
    algorithms' legacy names (`ssl_local.h:2279-2284`) and the provider's `ML-DSA-*` names. GOST has a pair too,
    but its names do not resolve here, so the probe refuses each of them (`run2.log:708-711`).
  - Both spellings pass the name rule and the probe, and OpenSSL keeps only the first (`:3803-3808`; `probe.log`
    P3). No 3.5.4 getter returns a context's own list, so the builder cannot see the drop.
  - A profile derived from a capture names each code point by its IANA name, so it never carries an alias; a
    code point the capture lists twice — every Safari recording lists `rsa_pss_rsae_sha384` twice — is named
    once, and the repeat is a deviation *(r5)*.
    A hand-written profile that carries an alias sends one algorithm fewer, and L7-G's report shows it.
  - It stays a residual on cost and brittleness. A table of the second spellings would mirror OpenSSL's internal
    tables, the brittleness lane 1 names against its own (a) (`decision-lane1.md:125-128`); a self-check of
    extension 13 in a scratch hello would cost a parser in `CryptoBase.h`.
- **SHA-1 names resolve, so they are accepted**; level 2 keeps them out of the hello and the report says so, as
  design §6.3 says for Firefox. A list of nothing but SHA-1 names builds, and its first connection fails loudly
  (`run.log:313`).

**A refusal** throws `SecurityException` with `errinfo_string_value( name )` and a message naming the list and
the reason, as today's name-rule refusal does (`:597-605`). A probe or setter that returned 0 is followed by
`crypto::detail::getAndClearErrorQueue( )` (`ErrorHandling.h:251`) before the `SecurityException` is thrown, so a
refusal leaves the queue as today's name-rule refusal does. §8's resolution cases assert an empty queue after each
refusal, as the module's other refusal cases do (`TestTlsClientContext.h:611-616`) *(R1-8)*.

**Cost.** Profile contexts are cached per profile id (design §3.3), so N probes per build are negligible
(INFERRED).

### 3.5 F14: where the new code goes

- **Everything new sits in a new class-scope `#if OPENSSL_VERSION_NUMBER >= 0x30500000L` block, placed
  immediately before the builder and closed before it.** The builder, its only caller, keeps its own in-body
  guard (`:769-860`) *(R1-6, R2-1)*. The new block holds the list composition and repeat checks; the suite, group
  and algorithm resolution checks; `applyGroups`, `applySignatureAlgorithms` and `applyExtensionSwitches`. That
  includes `SSL_CTX_get0_implemented_groups`, which is new in 3.5 (its man page's HISTORY).
- **That serves F14's purpose**, which is to keep L7 flavor-neutral: *"The owed 1.1.1w run is then a
  build-and-run, not a port."* (`plan-fable-r1.md:334`). No flavor below 3.5 parses any new code, and a later
  3.x-only call cannot break an older flavor. The public entry points stay unguarded and throw through
  `isTlsClientProfileSupportedOnOpenSslVersion( )` (`:767`, `:487-501`). So the owed 1.1.1w run parses nothing
  new.
- **Case-insensitive comparison folds with `str::ascii::to_lower_copy`** (`core/StringUtils.h`), the one
  ASCII fold since the ASCII fold's unit (`ascii-fold-consolidation-record.md`), which `TlsNameRules.h` uses
  too; `CryptoBase.h` already reaches it through `core/OS.h`. Never `OPENSSL_strcasecmp`, which is 3.0.3 and
  later (its man page's HISTORY), or `strcasecmp`, which is POSIX only *(R1-6, r5)*.
- **The `>= 0x10100000L` guards are corrected**, a pre-existing defect found at the source *(R1-7)*. The regions
  they open (`:452-863`, `:1558-1611`) already need 1.1.1: the floor check names
  `NID_kx_any` and `NID_auth_any` (`:687`, `:695`), which are 1.1.1's (INFERRED from the NID order). Part 2
  moves the four guards (`:452`, `:863`, `:1558`, `:1611`) to `>= 0x10101000L` in one step, proven by an
  identical `-E` on 3.5.4, and corrects the region's comment (`:455-460`), which dates
  `::SSL_CTX_set_ciphersuites` to 1.1.0, in a comment-only step (§9) *(r5)*. **No devenv3 build is owed:** the
  maintainer confirmed on 2026-09-30 that devenv3 (1.1.0d) is not built anywhere, and every built flavor is
  below 1.1.0 or at 1.1.1 and later (`projects/make/devenv-detect.mk:220-266`), so the two guards select the same
  code wherever anything is built.

### 3.6 G8: everything inside `CryptoInitT`

Every new function is a static member of `CryptoInitT` (`:50-1389`), in that class-scope 3.5 block *(R2-1)*, with
no table or function at namespace scope; the constant 4 lives in the member that checks it. The new profile field
is a data member, which adds no code. `utf_baselib_io` calls no builder function — only `utf_baselib_h2profiles`
does (grep) — so nothing new is instantiated there; that is the template rule G8 relies on, and §6 measures it.
Public forwarders stay in `CryptoBaseT` (`:1558-1611`).

### 3.7 What changes for a caller today

- Only `utf_baselib_h2profiles` calls the builder (grep: `TestTlsClientHello.h:539`,
  `TestTlsClientContext.h:403-889`); L7-F has not landed. *(Dated: L7-F landed on 2026-12-22, and the session
  calls the builder since.)*
- A profile naming no groups, algorithms or switches no longer sends `encrypt_then_mac`: `createTestProfile( )`'s
  hello goes from 1503 to 1499 bytes, and its JA4 to `t13d0510h2_1f640057409a_2799c81099c1` (MEASURED,
  `run.log:489-497`). No existing case asserts the padding or EtM bits, the hello's size or its JA4
  (`TestTlsClientContext.h:396-996`, `TestTlsClientHello.h:604-612`), so all stay green (VERIFIED in round 1).
- S3.6's pinned figure (`http2-implementation-plan.md:836-841`) came from that context. After part 2 no context
  sends it, so it becomes history, and the spike record's stock hellos (§7) replace it (§10).
- The global client context and every server context are untouched: the builder configures only the context it
  creates (`:770-772`).

### 3.8 Security considerations

- **The floor is untouched**: step 1 is unchanged, the level-2 assertion follows every list, and D4's floor check
  is unchanged.
- **EtM off costs nothing**: EtM applies to CBC suites only (RFC 7366), and the floor refuses every non-AEAD suite
  (`doNegotiatedParametersMeetFloor`, `:664-701`).
- **`status_request` is fidelity only**: no status callback is installed, so a stapled response is received and
  never evaluated (`statem_clnt.c:2963-2982`). It must never be described as revocation checking.
- **Requesting SCTs adds a parser, not a policy**: with CT on, a handshake with a verified chain deeper than one
  parses the server's SCT list, stapled OCSP response and certificate SCT extension (`ssl_lib.c:6611`, `:6501`).
  The permissive callback never fails one; only an internal error in `SCT_LIST_validate` can. Only a profile
  asking for SCTs reaches it.
- **Resolution enforces design §3.3's "no aliases"**, as the design now says (`http2-design.md:329-336`); today
  nothing does.

## 4. The extension-set diff (brief item 3)

Run per family in part 2, against its cited recording (D-L7-1 as revised, and its refinement (a)) *(r5)*:
- **The browser's set**: the extension types of the recording's `tls_client_hello`, in its curl-impersonate file
  at v2.4.2 (`71b5a036`), with GREASE removed. Chrome is `chrome_150.0.7871.127_macOS.yaml`, Firefox
  `firefox_144.0.0_linux.yaml` (a macOS recording) and Safari `safari_26.0.1_macOS.yaml`. Edge's set is
  Chrome 150's, since Edge derives from it. The file records the hello as data, not bytes, so the set is read
  from it and is not parsed by `TlsClientHello.h`. Each file holds one first hello, so there is no repeat to
  compare, and a `pre_shared_key` (41) in one would be a finding.
- **Ours**: the hello of a context built from that family's profile by the part 2 builder, with the profile's ALPN
  offer and a server name (§2).
- **Both ways, on extension types**: surplus is ours minus the browser's, missing is the browser's minus ours. The
  order is not compared: JA4 sorts it, and Chrome shuffles it. Each entry is named with its switch or with what
  would produce it, from this table. Its OpenSSL columns are VERIFIED at the 3.5.4 source (`ext_defs` in
  `extensions.c`, the constructors in `extensions_clnt.c`, the man pages' HISTORY). Which browsers send what is
  read from the recordings in part 2 *(r5)*.

| Type | Extension | Our 3.5.4 client sends it when | Switch; in `TlsClientProfile` |
|---|---|---|---|
| 0, 16 | `server_name`, ALPN | set per connection | per connection; the ALPN offer is |
| 5 | `status_request` | `statusRequest`, or SCT on | `SSL_CTX_set_tlsext_status_type`; yes |
| 10, 13, 43, 45, 51 | groups, algorithms, versions, PSK modes, key share | always, with TLS 1.3 | the two lists; yes |
| 11 | `ec_point_formats` | an ECDHE or ECDSA TLS 1.2 suite, or any TLS 1.3 suite, is offered, and an EC group is listed (`use_ecc`, `extensions_clnt.c:158-179`) *(R1-17)* | none |
| 18 | `signed_certificate_timestamp` | `signedCertificateTimestamp` | `SSL_CTX_enable_ct`; yes |
| 21 | `padding` | the option is set and the hello is 256–511 bytes | `SSL_OP_TLSEXT_PADDING`; yes |
| 22 | `encrypt_then_mac` | unless `SSL_OP_NO_ENCRYPT_THEN_MAC` | the option; **joins (F7)** |
| 23 | `extended_master_secret` | unless `SSL_OP_NO_EXTENDED_MASTER_SECRET` (3.0+) | the option; only if a family lacks it |
| 35 | `session_ticket` | `sessionTicket` | clear `SSL_OP_NO_TICKET`; yes |
| 49 | `post_handshake_auth` | only if enabled; the builder never enables it | — |
| 65281 | `renegotiation_info` | unless the minimum version is TLS 1.3 (`extensions_clnt.c:27-36`; at level 1 and above the TLS 1.0 clause is false, `ssl_cert.c:1265-1271`) *(R1-17)* | none |
| 27 | `compress_certificate` | never on this build (finding 9) | OpenSSL rebuilt with a compressor: item 6 of `http-content-decoders-deferral.md` (`:24`) and its step 5 (`:301-302`), which apply only if option A, external libraries, is chosen *(OB-3)* |
| 17513, 17613; 65037 | ALPS; ECH | never (3.5.4 has neither); only as a decoy, off (§5) | — |
| 34; 28 | `delegated_credentials`; `record_size_limit` | never (not in `ext_defs`); 34 is never emulated (D23) | — |
| 41, 42, 44 | PSK, early data, cookie | only on resumption or a HelloRetryRequest, never in a first hello here (D22) | — |

- **Which switches join `TlsClientProfile` and the data model.** `encryptThenMac`, in part 2, default false (not
  sent), mapped by L7-C's loader: BoringSSL, NSS and Apple's stack are not known to implement EtM (INFERRED), and
  3.5.4 sends 22 by default. None of the three recordings carries 22 and all carry 23, so `encryptThenMac` is
  false for every family and no `extendedMasterSecret` joins (VERIFIED in the files at v2.4.2) *(r5)*. Any other
  switch joins only if part 2's diff shows the need.
- **JA3 and JA4 per family**, ours beside the browser's, JA4's three sections compared separately so that a
  mismatch is attributable.
- **Padding is read with the sizes**: a 21 on one side only is a size difference unless the sizes agree (§3.2).
- **A preview, not ground truth.** A Chrome-*shaped* profile sends `65281-0-11-10-35-5-16-18-23-13-43-45-51` and
  `t13d1513h2_8daaf6152771_1eb89897b454` (MEASURED, `run.log:549-551`). That its cipher section is the one public
  JA4 databases give for Chrome, and that its extension set lacks 27, ALPS and ECH with no surplus once EtM is
  off, are both INFERRED here, and part 2 checks both against Chrome 150's recording *(R1-17, r5)*.

## 5. The decoy ECH and ALPS check (brief item 4; D-L7-4)

Done in part 1 and MEASURED (`run.log:564-608`; `sserver-3.0.13-trace.log:317-617`; `pyserver-3.0.13*.log`); the
spike record restates it.
- `SSL_CTX_add_custom_ext` accepts ECH (65037), both ALPS code points (17613, 17513) and GREASE on 3.5.4
  (`run.log:570-572`, `:591`). ALPS lists `h3`, which our ALPN offer never contains; ECH is a well-formed outer
  ECHClientHello that no key opens. The decoys come first (`:574`), and JA4 counts 15 extensions instead of 13.
- Against this host's servers only — baselib's 3.5.4 server context over a BIO pair, OpenSSL 3.0.13's `s_server`
  and Python 3.12's `ssl` over loopback — every handshake completed with ALPN `h2`, no decoy was echoed, and
  `s_server -trace` shows the decoys on the wire.
- **The limit**: none of these servers implements ECH or ALPS, so the check shows only that such servers ignore
  them, as RFC 8446 §4.2 requires. An ECH- or ALPS-capable server needs public interop, a separate approved step
  (D-L7-4). And no decoy buys a JA4 match here: Chrome's set also has 27 (its recording lists
  `compress_certificate`, VERIFIED in the file at v2.4.2 *(r5)*), which
  needs OpenSSL rebuilt with a compressor — item 6 and step 5 of `http-content-decoders-deferral.md`, only if
  option A is chosen *(OB-3)*. So Chrome and Edge are `Approximate` in L7 on this build: the maintainer took
  Decision 2 as (A) on 2026-09-30, and L7-E assigns the grades (`http2-l7-execution-plan.md:362`, `:401-406`)
  *(OB-2, R3-2)*.
- **All left off in L7**, as D-L7-4 took them; GREASE is invisible to JA3 and JA4 (`TlsClientHello.h:594-600`,
  `:776`); `delegated_credentials` is never emulated (D23). No part 2 code carries a decoy.

## 6. `utf_baselib_io`'s size (brief item 5; G8)

- **Why.** `io` compiles `CryptoBase.h` and `TlsClientProfile.h` through `AsioSslStreamWrapper.h:20`, and sits at
  74.34 of 75 MB on `win-x86-ccl16-debug` (plan `:559-565`; the Windows analysis's F-e).
- **What the delta covers** *(OB-5, r5)*: the builder step also adds the `CryptoBase.h` → `TlsNameRules.h` edge, so
  L7-C's header is inside `io`'s measured delta. `TlsNameRulesT` is a fake template (l7-c `TlsNameRules.h:61-341`),
  and an unexpected instantiation of it in `io` would show as code growth and stop the change.
- **How**, clang debug, one module, through the semaphore *(R1-15)*:
  1. before any part 2 step, on its base in the main worktree *(r5)*: `build-slot.sh make -k -j1 utf_baselib_io
     TOOLCHAIN=clang2010 VARIANT=debug`; `readelf -SW` of the object into
     `/home/lazar/dev/github/http2-l0-state/logs/l7/b/io-before-sections.txt`; and `.venv/bin/python
     scripts/utests/utf_objsize.py --capture /home/lazar/dev/github/http2-l0-state/logs/l7/b/io-before.json`;
  2. the same after the last step that touches a header `io` compiles, because a comment step in
     `CryptoBase.h` shifts `__LINE__`; then `--compare` against the first, reading only the clang debug `io`
     object *(r5)*;
  3. each section's delta in bytes and MB (2^20), with each changed source's `git hash-object` in the log header.
- **The stop is mechanical.** The change stops if any code or data section (`.text*`, `.rodata*`, `.data*`) grows
  at all — that would be something newly instantiated in `io`, which breaks G8's premise whatever its size — or if
  the debug sections grow by more than 64 KiB: at the measured a64-to-x86 ratio of 1.15 to 1.25 (plan §5), at most
  80 KiB at x86, an eighth of the 0.66 MB headroom. Expected (INFERRED): debug sections only, under 16 KiB.
- **Who measures the rest.** The Windows section builds `win-x86-ccl16-debug` whole (G8), which governs
  *(r5)*.

## 7. The spike record's shape (brief item 6)

`notes/plans/issues/l7-tls-spike-record.md`, written in part 2, from the cited recordings *(r5)*:
- **Header**: the date; the OpenSSL measured (3.5.4 from the dist, without compressors, with CT and OCSP); the
  commit; the evidence directory; the labels (MEASURED with its log and line, INFERRED with its basis).
- **§1 The knob table**: design §6.3's rows, each with the builder's call, the 3.5.4 grade, MEASURED or INFERRED,
  the pinning case and log, and its conditions (padding's window and `SSL_OP_ALL` default; SCT implying
  `status_request`; the algorithm mask; the key-share rules). Then the "no" rows, with finding 9's and §4's
  evidence. The 1.1.1w column stays unprobed and owed (`openssl-1x-flavor-deferral.md`).
- **§2 The stock hellos** *(R1-14)*: the global client context's, and a builder context's from a
  default-constructed profile, each with its size, extension list, JA3 and JA4.
- **§2b The cross-check** *(R1-9)* (the plan's L7-B row; lane 2's Q1). Our own hello, one per knob case, is written
  to the evidence directory in the capture hook's format, and
  `.venv/bin/python scripts/impersonation/capture.py hello <file>` runs on each (L7-A, merged at `0219b6b`). The
  tool's JA3 string, JA3 hash and JA4 are recorded beside `TlsClientHello.h`'s, and are equal.
- **§3 One section per family** — Chrome, Edge, Firefox and Safari (D-L7-1, refinement (a)) *(r5)*: the
  recording's provenance (curl-impersonate v2.4.2 at `71b5a036`, the file's path and sha256, and the browser
  build and OS as the file states them; Edge's section names Chrome 150's recording and Edge's brand headers),
  and the MIT notice for what is copied from it; the browser's JA3, JA4 and
  extension set, and ours; the diff both ways, every entry named (§4); the grade and deviations it gives the
  profile, which are L7-E's.
- **§4 The decoy check** (§5), with its limits; **§5 what the design did not predict** (§1's findings); **§6 what
  was not measured, and why**: 1.1.1w, public endpoints, ECH- or ALPS-capable servers, Windows.
- **Corrections** are dated at the claim, and the original stays legible.

## 8. Part 2's tests (brief item 7)

In `utf_baselib_h2profiles`, with one `notes.txt` recipe per case (`--log_level=message --run_test=<name>`; the
module's index declares itself complete, C9, `notes.txt:1`).

**`TestTlsClientContext.h`**
- `TlsClientContext_ExtensionSwitchesSetTheirOptionsTests`: each switch both ways, read back from the context —
  the padding and EtM bits, `SSL_CTX_get_tlsext_status_type( )`, `SSL_CTX_ct_is_enabled( )` — with step 1's
  other bits and level 2 unchanged.
- The resolution cases (§3.4). Each refusal is a `SecurityException` naming the name, with an empty error
  queue after it *(R1-8)*:
  - `TlsClientContext_CipherSuiteNamesMustResolveTests`: every suite case of §3.4, alone and in a list, and a
    repeat in either list and across the two spellings, each refusal naming the later name *(P2-1)*; and
    `SUITEB192` alone, first, and after a good name, each refused naming `SUITEB192` *(R3-1)*. A valid list is
    accepted — including L7-C's fixture list, whose second name is a standard TLS 1.2 name *(R1-1)*;
  - `TlsClientContext_GroupNamesMustResolveTests`: `DEFAULT`, `default`, `DEFAULT_SUITE_B`, `P-256`, a typo, a
    repeat (`X25519` with `x25519`) and five marks are refused; IANA names are accepted, case-insensitively;
  - `TlsClientContext_SignatureAlgorithmNamesMustResolveTests`: an unknown name, GOST and a repeat are refused;
    SHA-1 names are accepted.

**`TestTlsClientHello.h`** (rows are §2's)
- `TlsClientHello_KeySharesAreParsedTests`: a hand-built vector with a GREASE entry, its expected groups written
  out, and a truncated key share refused — the file's method (`:30-44`).
- `TlsClientHello_ProfileSuiteOrderIsSentTests`: rows 1, 2 and 11, codes written in the test; and the algorithm
  mask — the same suites with only RSA algorithms lose the ECDSA suite (finding 3).
- `TlsClientHello_ProfileGroupsAndKeySharesAreSentTests`: rows 3 and 4.
- `TlsClientHello_ProfileSignatureAlgorithmsAreSentTests`: row 5, a SHA-1 name given and absent.
- `TlsClientHello_ProfileExtensionSwitchesAreSentTests`: rows 7 to 10 and 12, each both ways; SCT's 5; padding on
  the single-X25519-share hello.
- `TlsClientHello_EmptyProfileListsKeepTheDefaultsTests`: a profile with no groups or algorithms sends the same
  `supportedGroups`, `keyShareGroups` and `signatureAlgorithms` as the process global client context
  (`getAsioSslContext( )`). The rest of the hello is not compared, because part 2's switch defaults differ from
  that context's *(R1-5)*.

**`TestHttpClientProfiles.h` and `TestBrowserProfiles.h`** — existing cases gain the new field, so they are edits,
which tier 1 reports:
- the data model's fully populated `g_browserProfileJson` gains `"encryptThenMac": true`, as its own comment
  requires (`TestHttpClientProfiles.h:56-62`), and `HttpClientProfiles_ShapeTypesDefaultToDefinedValuesTests`
  asserts its default of false (`:171-191`);
- L7-C's field-by-field fixture gains `"encryptThenMac": true` (l7-c `TestBrowserProfiles.h:150-158`), and
  `BrowserProfiles_ValidProfileLoadsFieldByFieldTests` asserts it (`:694-733`), so the loader's mapping is pinned
  *(R1-13)*.

**Red and green** *(R1-5)*
- **Red against today's builder**, each for the assertions named: `ExtensionSwitchesSetTheirOptions` (padding off,
  EtM off, status type, CT); the three resolution cases; `ProfileSuiteOrderIsSent` (its algorithm mask);
  `ProfileGroupsAndKeySharesAreSent`; `ProfileSignatureAlgorithmsAreSent`; and `ProfileExtensionSwitchesAreSent`
  (rows 8, 9, 10 and 12). One red run and one green run of each are logged; a deterministic red needs no more.
  Then the module runs 50 times.
- **The three `SUITEB192` cases are red too**, because today's builder applies the joined list once
  (`CryptoBase.h:805-807`) *(R3-1)*: alone, and first, the keyword rewrites the whole string
  (`ssl_ciph.c:1235-1244`, `:1262-1276`); after a good name, it is an unknown token, which is ignored
  (`:1080-1081`), so the context builds with the good suite alone.
- **Guards, green before and after**: rows 1, 2, 7 and 11, which today's builder or OpenSSL already honours, and
  `EmptyProfileListsKeepTheDefaults`. They are not counted as reds.
- **The TLS 1.2 count post-condition has no red**: on 3.5.4 no profile reaches it, because every name that passes
  its probe is its own suite's name (§3.4) *(P2-1, R3-1)*.
- **The parser case** has hand-written expected values. Its control is the same vector parsed with the
  extension-51 arm removed, which leaves `keyShareGroups` empty and fails the case; the control is logged once.

**Size, tier 1, network.** The module's clang debug and gcc release objects are measured before part 2's first
test step and after its last, in the ledger — at `c8c9238` its gcc release object is 59.78 MB (62,684,376
bytes), past the 40 MB target as it already was at L3 (49.9 MB), which the implementation plan accepts because
the target is calibrated on debug objects (`http2-implementation-plan.md:794-813`). The cases move to a new
numbered sibling if the clang debug object nears 40 MB, or if the gcc release object would pass 65 MB, 10 MB
short of the 75 MB ceiling: the maintainer's threshold of 2026-12-21. `h2profiles2` is reserved for L7-F
(plan §5) *(R1-18, r5)*.
Tier 1 is run, every line of its report explained in the ledger, and its baseline refreshed in part 2's one
commit *(r5)*. Every case is in memory; none touches a network.

## 9. Part 2's steps and files

- **Files**: `crypto/CryptoBase.h`, `crypto/TlsClientProfile.h`, `crypto/TlsClientHello.h`;
  `data/models/HttpClientProfiles.h` (`:64-101`); L7-C's `httpclient/BrowserProfiles.h` and
  `utf_baselib_h2profiles/TestBrowserProfiles.h`, both granted by the brief *(R1-13)*; `TestTlsClientContext.h`,
  `TestTlsClientHello.h`, `TestHttpClientProfiles.h` and `notes.txt`; `http2/PreCompiled.h`, for step 10, which
  moved out in revision 5 *(R2-4, r5)*; and the spike record. *As built: also `crypto/TlsNameRules.h`, for two
  comments only (Round 3's R3-1).*
- **The steps of part 2's one commit**, each step's red or green logged as it lands (the maintainer's one commit
  per unit, 2026-12-20) *(r5)*:
  1. the four guards to `>= 0x10101000L`, proven by an identical `-E` on 3.5.4 *(R1-7)*;
  2. the region's comment at `:455-460`, comment-only. If its line count changes, its `-E` differs only in
     `throw_line(N)` literals and line markers, because `BL_THROW` bakes in `__LINE__`
     (`core/ErrorHandling.h:50`), and the log says so *(R1-7)*;
  3. the parser's key shares, with its case;
  4. the profile field, through the data model and the loader, with its cases;
  5. the red cases;
  6. the builder, turning them green, with the `TlsNameRules.h` include (§6);
  7. the four comments part 2 makes false, comment-only *(R1-10)*: `CryptoBase.h:754-759` ("does NOT yet
     apply"), `:739-741` (which bits a profile may move), `:1586-1590` (the forwarder's exceptions) and
     `:1573-1577` (which validator the loader applies);
  8. none: the data model's include and its guard are CS-11's, by Decision 3 (plan §3, `:394-396`) *(R2-2)*;
  9. the spike record, with its §2b cross-check (§7) *(R1-9)*;
  10. `http2/PreCompiled.h` gains `#include <baselib/http2/Fingerprint.h>`, as the umbrella's own rule asks
      (`PreCompiled.h:32-33`; L7-D's review, D1-7) *(R2-4)*. L7-D merged at `5fcb700`, so the header is on part
      2's base. **Reverses** if part 2 is re-scoped, delayed past L7-G, or dropped: the line then moves to the
      next change-set whose gate reaches the umbrella's 14 includers — D1-7's 13 and `utf_baselib_h2core2` — and,
      failing that, to L7-G, with `h2core` and `h2core2` run separately. It never goes to an owed list.
      *Reversed in revision 5* *(r5)*: under the maintainer's one-time exception below, part 2's validation
      reaches none of the 14 includers. So the line moves as this clause says, to the next change-set whose
      gate reaches them, and failing that to L7-G.
      *Carried 2026-12-23 by CS-16 (the plan's L7-D row).*
- **Validation** *(r5)*. The rule in force (plan §3, the validation bullet) would have run the whole-suite gate
  here, because this note called for one for a change to existing code in `crypto/CryptoBase.h` (the plan's
  second refinement). On 2026-12-21 the maintainer made a one-time exception for L7-B part 2, which leaves the
  rule itself as it is. There is no whole-suite gate, and only clang debug and gcc release run, and only on the
  modules actually affected:
  - before part 2's first code review round, `utf_baselib_h2profiles`, the one test module part 2 changes,
    which holds the data model's cases too, built once at gcc release;
  - before the commit, the modules that call a changed function, directly or through other code, at gcc
    release first and then clang debug. The changed functions are the context builder, the ClientHello parser,
    and the profile loader with its data model. Only `utf_baselib_h2profiles` calls any of them (§3.7, and L7-F
    has not landed), and part 2 records the grep that shows it *(true when part 2 landed; L7-F landed on
    2026-12-22)*;
  - `utf_baselib_io`'s size, at clang debug (§6).

  Not run, by the exception: gcc debug and clang release, and any build of the modules other than these two,
  though every module compiles the changed `CryptoBase.h`; the next unit's builds and the Windows section are
  the first to build them *(r5)*. L7-B lands before L7-F.

## 10. What this note leaves open

- **Text for part 2's records sweep** *(r5)*:
  - S3.6's pinned figure (`http2-implementation-plan.md:836-841`) becomes history (§3.7);
  - design §6.3's table: "More than one key share | 3.5 tuple syntax" (`:1508`) — the mark is the `*` prefix
    (finding 4); "`renegotiation_info` … automatic from 3.2" (`:1515`) is 3.4.0 (`CHANGES.md:615-617`); it has no
    `encrypt_then_mac` row (F7); and its `status_request` and SCT rows (`:1512-1513`) name the per-SSL calls,
    where the builder uses the context ones *(R1-10)*;
  - design §6.3's Safari line (`:1537-1539`) *(R1-4)*: L7-E's derivation rule landed at `90049a3`, in the plan's
    L7-E row (`:436`) and design §3.3 (`:334`), but the Safari line does not yet say that its 3DES suites become
    deviations;
  - design §3.3 step 1 and §7, "never parameterized" (`:309`, `:1644-1645`): profile contexts clear two step-1
    bits, `SSL_OP_NO_TICKET` since S3.4 and `SSL_OP_TLSEXT_PADDING` from part 2, and neither is a hardening bit
    *(R1-10)*;
  - plan §5, "Both headers are fake templates" (`http2-l7-execution-plan.md:562`): `TlsClientProfile.h` is plain
    structs; G8's conclusion holds, because a data member adds no code *(R1-10)*;
  - design §6.3's Firefox and Safari lines (`:1549-1554`): their recordings also carry certificate compression
    (27), Firefox's ECH, and Safari's repeated algorithm, which the spike record names *(r5)*.
- **Carried, not owed** *(r5)*: §9 step 10's `PreCompiled.h` line, now the plan's L7-D row's, as that row says.

**Closed in revision 5** *(r5)*: the per-family diff (§4), done in part 2 against curl-impersonate's recordings,
which D-L7-1's revision put in place of the captures; and any switch beyond `encryptThenMac`: the recordings carry
no 22 and all carry 23 (§4).

**Closed in revision 3**, each by what settled it:
- §3.4 and §8's resolution cases: Q2, taken as (b) on 2026-09-30, for all three lists (plan §3, `:375-376`).
- Chrome's grade: Decision 2, taken as (A). Chrome and Edge are `Approximate` in L7 on this build, and L7-E assigns
  the grades (plan §3, `:362`, `:401-406`; design `:1462-1466`) *(OB-2, R3-2)*.
- Decision 3, the data model's include: CS-11's (plan §3, `:394-396`), so §9's step 8 is empty *(OB-6, R2-2, r5)*.
- L7-C's final names: L7-C merged at `05b6ab6`, and §3.3 names the merged header's predicates.

**Agreement: 2026-12-21.**
- **Reviewed:** revisions 1 to 4b by lane 4's reviewer, in three rounds (`l7/reviews/l7-b-note-r1.md`, no open
  finding at `070239c`). Revision 5 was then reviewed by the sequential workflow's Opus reviewer, in two rounds
  (`l7/reviews/l7b2-unit-review.md`, "Round 1" and "Round 2").
- **Agreed by the reviewer** on revision 5. Round 2's R2-1 to R2-4, text only, are taken as the review words
  them, and with them it has nothing further.
  - §8 records the maintainer's split threshold of 2026-12-21, and §9 the maintainer's one-time exception for
    this unit's validation.
- **Agreed by the implementer**, who checked this revision against the review.
- **Part 2 is implemented to this note**, in §9's steps, as one commit.

## As built, 2026-12-21

Part 2 landed in §9's steps 1 to 7 and 9, in one commit, with the spike record
(`l7-tls-spike-record.md`). Each step's red or green is in `http2-l0-state/logs/l7/b2/steps/`, and the ledger
(`l7/LEDGER.md`, "L7-B part 2") carries each one. What differs from the text above:

- **§3.5's member names.** The block holds `refuseTlsClientProfileName`, `getConfiguredCipherSuites`,
  `isCipherSuiteNamed`, `chkCipherSuiteNamesResolve`, `getImplementedGroupNames`, `chkGroupNamesResolve`,
  `chkSignatureAlgorithmNamesResolve`, `buildGroupListFromProfile`, `buildSignatureAlgorithmListFromNames` and
  `applyExtensionSwitches`. The group list and the algorithm list are applied in the builder's body, after the
  two suite lists, so no `applyGroups` or `applySignatureAlgorithms` exists. A TLS 1.2 probe composes its one
  name through `buildCipherListFromNames( )`, so the exclusion tokens are written in one place.
  `refuseTlsClientProfileName` is marked `SAA_noreturn`, as the loader's refusal is (Round 3's P3-1), with the
  line count kept.
- **§3.5's "no flavor below 3.5 parses any new code" holds for the 3.5 block only.** Three parts of part 2 are
  parsed below 3.5:
  - `CryptoBase.h:23` includes the OpenSSL-free `TlsNameRules.h` on every flavor, so every module that includes
    `CryptoBase.h`, on every devenv, compiles it. Before part 2 only `utf_baselib_h2profiles`, a devenv7 module, did.
  - `isCipherSuiteNameSafe`'s forwarder (`:537-540`) is in the 1.1.1 region, which the 1.1.1 flavors parse.
  - So are `buildCipherListFromNames( )`'s two refusals (`:591-611`).

  None of them calls OpenSSL, so F14's purpose holds: nothing below 3.5 needs a port. The owed compile on a
  devenv2 host (`http2-implementation-plan.md:8-9`) and the 1.1.1w run (`openssl-1x-flavor-deferral.md`) now
  include `TlsNameRules.h`.
- **§8's resolution cases pin §3.3's name rule as well.** `CipherSuiteNamesMustResolve` refuses an anonymous
  and a NULL TLS 1.2 name and an integrity-only TLS 1.3 one, by name. It also refuses the renegotiation SCSV
  and a TLS 1.2 suite's OpenSSL spelling in the TLS 1.3 list, both measured in part 1. The group and
  algorithm cases refuse a name that breaks the name rule: `*x25519`, `x25519:secp256r1` and `RSA+SHA256`.
- **Step 4 has a negative control**, which §8 does not ask for: without the loader's mapping line,
  `BrowserProfiles_ValidProfileLoadsFieldByFieldTests` is red at its new assertion.
- **§8's "before" sizes.** The clang debug object had not been measured before step 3, so `c8c9238` was built
  in a scratch worktree: 28,141,976 bytes. The gcc release figure, 62,684,376 bytes, was confirmed as
  `c8c9238`'s content there: the worktree's object was 62,684,392 bytes, and a `readelf -SW` comparison, whose
  output was not kept, showed the two differing in `.debug_line_str` only, by the worktree's longer path.
  After part 2: 28,712,944 bytes (27.38 MB) at clang debug and 67,086,416 bytes (63.98 MB) at gcc release,
  under the 65 MB threshold, so no case moves.
- **§6's measurement:** `utf_baselib_io`'s object grows by 2,568 bytes, 57,850,192 to 57,852,760. By section,
  debug grows 2,042 bytes and the relocations 528 (every relocation section that grew is a `.rela.debug*` one),
  and no code or data section changes. That is inside the stop rule and §6's expectation. 23 of those debug bytes
  came with P3-1's `SAA_noreturn`, all in `.debug_abbrev`: `io`'s debug information describes `CryptoInitT`'s
  members, the new ones included, though it instantiates none of them, and the mark is a zero-length DWARF flag,
  so only the abbreviation table grew (INFERRED for the flag's form, from `.debug_abbrev` being the only section
  that changed; the member names are in `io`'s object, `logs/l7/b2/review/r4-checks.log` §3).
- **§2 row 10's sizes** are 265 bytes unpadded and 512 padded. The 269 above was measured with
  `encrypt_then_mac` on, which a profile now sends only if it asks.
- **Step 7 is proven comment-only**: its line counts are kept, and the rebuilt clang debug object is
  byte-identical to step 6's.
- **§7's spike record** was measured with a diagnostic module, as part 1's was, uncommitted and deleted after
  its run, its source and restore proof kept in `logs/l7/b2/spike/`.
