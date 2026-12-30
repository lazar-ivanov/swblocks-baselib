# The OpenSSL 1.1.1w flavor is deferred, not abandoned

**Decision:** 2026-09-18, by the maintainer. **Status:** DEFERRED - closed as an open question, kept
as owed evidence. Nothing in the HTTP/2 work waits on it.

This supersedes the open question in `notes/plans/issues/openssl-1x-evidence-not-producible-record.md`,
which stays as the evidence: it records precisely what could not be produced and why. This record is
the decision about it.

## What is deferred

Verification on the second OpenSSL flavor. Design decision **D2** promises that everything except
impersonation works on both devenv7 flavors - 3.5.4, and 1.1.1w under `BL_USE_OPENSSL_1X` - and every
slice that touches OpenSSL inherits that promise. What is owed, for L0 and for every later slice
until this is reopened:

- **S0.4's mechanical proof** on 1.1.1w: the context-dump probe
  (`scripts/utests/tls_context_dump.{cpp,sh}`, `BL_OPENSSL_VERSION=1.1.1w`) run on both sides of the
  `initNativeSslContext` split, with the two dumps required to be identical.
- **The TLS test modules** built and run under `BL_USE_OPENSSL_1X=1` - `utf_baselib_http2` and, since
  S3.3, `utf_baselib_h2client`, plus whatever later slices add.
- **The G1 gate's "both flavors for the TLS modules" clause**, which was recorded as unmet.
- **S1.6 onwards.** Every slice adding OpenSSL calls - the ALPN offer and selected-protocol getters,
  the ClientHello capture hook, the TLS client contexts of S3.4 - adds to this debt rather than
  creating a new one.
  - **S1.6 has landed, and `enableClientHelloCapture()` is the thing to build first.** On 3.5.4
    `SSL_set_msg_callback` is a **function** taking the exact callback prototype - verified in the
    dist's own `ssl.h:663`, where the `SSL_set_msg_callback_arg` beside it at `:668` is the macro
    over `SSL_ctrl` - so the callback binds with no cast, and the gcc and clang builds of
    `utf_baselib_http2` are both clean. **What happens on 1.1.1w is genuinely unknown here and
    should not be guessed at.** An earlier version of this record asserted that 1.1.1w defines it as
    a macro casting the callback, and named the diagnostic that would follow; that was inferred
    rather than measured, no 1.1.1w header exists on this machine to check it against, and the
    analogous claim turned out to be **false** on the flavor we do have. Build `utf_baselib_http2`
    first on that flavor because it is the module which instantiates the hook - but read whatever
    diagnostic appears, rather than expecting a particular one. Nothing else S1.6 added is version-sensitive - the
    ALPN pair is 1.0.2 and the rest older still - and the pre-handshake `SSL_get_version` value its
    getters deliberately do not forward is *more* misleading on 3.5.4, which reports "TLSv1.3" for a
    stream that has never handshaked, than the "unknown" 1.x documents, so the rule those getters
    use - report nothing until there is a current cipher - holds on both.
  - **S3.3 (the stranded TLS stream policy) adds no OpenSSL call of its own**, and that is what it
    owes here and nothing more. `TcpSslSocketAsyncStrandedBase` constructs the wrapper through the
    strand-taking constructor S1.6 added and then calls the base's `configureClientStream()`, so
    the only OpenSSL entry point on its path is the `SSL_set_tlsext_host_name` that
    `TcpSslBaseTasks.h` already called before S0.3 moved it. There is therefore no API-availability
    question to answer on 1.1.1w - what is owed is the **run**: the four stranded-policy cases of
    `utf_baselib_h2client`, two of which handshake for real, have been run on 3.5.4 only. They are
    also the first TLS cases in the tree to have a read and a write outstanding on one
    `asio::ssl::stream` at the same time, so the flavor's engine behavior under that shape is
    likewise measured on 3.5.4 only.
  - **S3.4 has landed, and the debt it adds is `utf_baselib_h2profiles` on 1.1.1w.** What the slice
    did to keep the debt small, and what it deliberately did not claim:
    - Every OpenSSL entry point it calls was read in the dist's own 3.5.4 headers rather than
      recalled - `SSL_CTX_set1_cert_store` (`ssl.h:1625`), `SSL_CTX_set_ciphersuites` (`:1668`),
      `SSL_CIPHER_get_kx_nid` (`:1644`), `SSL_CIPHER_is_aead` (`:1647`), `SSL_CTX_clear_options`
      (`:623`), and `NID_kx_ecdhe` / `NID_kx_dhe` / `NID_kx_any` in `obj_mac.h`. **Nothing was read
      or inferred for 1.1.1w**, because no header for it exists here.
    - The new names in `crypto/CryptoBase.h` are declared only from `OPENSSL_VERSION_NUMBER >=
      0x10100000L`, since `CryptoBase.h` is built on every devenv and the floor check's two cipher
      accessors do not exist on 1.0.x. *(2026-12-21: from `>= 0x10101000L` since L7-B part 2, the 1.1.1
      the region already needed; `l7-b-tls-spike-design.md` §3.5.)* *(2026-12-22: since the TLS
      isolation the profile names are `httpclient/impersonation/TlsProfileContext.h`'s -
      `createAsioSslClientContext` is `create( )` there, and
      `isTlsClientProfileSupportedOnOpenSslVersion` is `isSupportedOnOpenSslVersion` - and that header
      refuses to compile below 1.1.1 with an `#error`; what stays in `CryptoBase.h`'s 1.1.1 region is
      the floor check and the shaped-context hook, below.)*
      Inside that, the body of `createAsioSslClientContext` is
      behind `>= 0x30500000L`, so on the 1.1.1w flavor that function is the
      `NotSupportedException` throw and nothing else. That is a property of this source which can
      be read off it; it is **not** a claim that the flavor was compiled, and the surrounding
      header may still fail there for the pre-existing reasons above.
    - The version rule is a function of a version number
      (`isTlsClientProfileSupportedOnOpenSslVersion`) rather than a bare `#if`, so
      `TlsClientContext_ClientProfilesRequireOpenSsl35Tests` asserts **both** answers on whichever
      flavor is linked. The numbers it passes are points either side of the threshold and are not
      a claim about the value any release's header carries.
    - **Still owed:** build and run `utf_baselib_h2profiles` under `BL_USE_OPENSSL_1X=1`. Three
      things only that run can settle. First, that the entry point really does take the
      `NotSupportedException` branch there - the `else` arm of that case never executes on 3.5.4.
      Second, that `SSL_CIPHER_get_kx_nid`, `SSL_CIPHER_get_auth_nid` and `SSL_CIPHER_is_aead`
      classify the same suites the same way, which is a property of the linked OpenSSL and not of
      this source. Third, that the four suites `TlsClientContext_NegotiatedParametersFloorTests`
      names - `AES128-GCM-SHA256`, `ECDHE-RSA-AES128-SHA`, `ADH-AES128-GCM-SHA256` and
      `ECDHE-RSA-AES128-GCM-SHA256` - are resolvable there; the case fails with a clear message
      naming the suite if one is not. `ADH-AES128-GCM-SHA256` is the one of the four most likely
      not to be, since it is reachable only through the `@SECLEVEL=0` the test context appends.
    - **The L3 review round added a third axis to the floor, and exactly one API to this debt.**
      `SSL_CIPHER_get_auth_nid`, with `NID_auth_rsa` / `NID_auth_ecdsa` / `NID_auth_dss` /
      `NID_auth_any`, was read in the dist's own 3.5.4 headers like every entry point before it -
      the declaration at `ssl.h:1645`, one line below `SSL_CIPHER_get_kx_nid`, and the four NIDs
      in `obj_mac.h` - and **nothing was read or inferred for 1.1.1w**. What can honestly be said
      about that flavor with no header for it is only this: the dist's own `util/libssl.num`
      stamps `SSL_CIPHER_get_auth_nid`, `SSL_CIPHER_get_kx_nid` and `SSL_CIPHER_is_aead` with one
      and the same version, and `ssl_ciph.c` implements the three adjacently off a table each, so
      the new accessor carries **the same** availability question as the two the existing
      `OPENSSL_VERSION_NUMBER >= 0x10100000L` guard *(`>= 0x10101000L` since L7-B part 2)* already
      assumed, rather than a new one. It is
      declared inside that same block. The `!aNULL:!eNULL` the builder now appends to the TLS 1.2
      list adds no API at all - it is cipher-list text, and the hardened default list has carried
      both tokens on every flavor since `ae6f305` in 2018.
  - **S3.6 has landed** - `crypto/TlsClientHello.h` (`httpclient/impersonation/TlsClientHello.h`
    since the TLS isolation, 2026-12-22), the ClientHello parser and the JA3 and JA4
    fingerprints. It is the least version-sensitive thing in this list and it still owes the same
    run:
    - The parser is arithmetic over bytes with no OpenSSL call in it at all, and the two hand-built
      vectors its cases assert against are byte arrays written in the test. Those assertions cannot
      differ between flavors.
    - The two digests do use OpenSSL, through `MD5_Init` / `SHA256_Init` and their `_Update` and
      `_Final` - the same low-level idiom `HashCalculator.h` already uses for `SHA512_Init`.
      **That is where this header is most likely to hit the pre-existing 1.x build failure**, since
      the `SHA512_*` and `SHA384_*` family is named above as exactly what
      `-Werror,-Wdeprecated-declarations` fails on there. That is a prediction about a known defect
      and not a finding; read the diagnostic that actually appears.
    - **Still owed, and specific:** `TlsClientHello_CapturedFromRealHandshakeTests` is the one case
      here whose expected values belong to the linked OpenSSL rather than to the test. It parses a
      hello the library really emitted and requires a `supported_versions` extension carrying
      0x0304, a server name, and the ALPN offer in order. Whether the older branch emits a hello of
      that shape is not known here and is not assumed; the case is where it would show. On 3.5.4 it
      prints the fingerprints it computed - JA3 hash `7f6ef6ebeba3cb0b7fe0b727b1fa8bba` and JA4
      `t13d0511h2_1f640057409a_c3976d268853` for the profile its sibling case builds - so the two
      flavors can be compared directly once the second one runs. *Since L7-B part 2 (2026-12-21) it
      prints JA3 hash `c54ee62e26158e343e221bd85ef854f7` and JA4 `t13d0510h2_1f640057409a_2799c81099c1`,
      for a 1499-byte hello: a profile no longer sends `encrypt_then_mac` unless it asks
      (`l7-tls-spike-record.md` §2).*
    - It consumes S1.6's `enableClientHelloCapture()`, so it inherits that slice's debt above
      rather than creating a second one.
  - **S4.2 has landed, and it added the SERVER half of ALPN** - the first OpenSSL entry point in
    `src/include/` which is not a client one. `crypto::CryptoBase::setAlpnServerPreference`, which
    a TLS test peer needs in order to choose `h2` at all; before it, no TLS peer existed or could.
    What it owes, and what it deliberately does not claim:
    - Every OpenSSL entry point it calls was read in the dist's own 3.5.4 headers rather than
      recalled - `SSL_CTX_set_alpn_select_cb` and the `SSL_CTX_alpn_select_cb_func` typedef
      (`ssl.h:845` and `:839`), `SSL_CTX_set_ex_data` / `SSL_CTX_get_ex_data` / the
      `SSL_CTX_get_ex_new_index` macro over `CRYPTO_get_ex_new_index` (`ssl.h:2220`, `:2221`,
      `:2218`), `SSL_get_SSL_CTX` (`:2188`), the `CRYPTO_EX_free` typedef (`crypto.h:252`) and the
      four `SSL_TLSEXT_ERR_*` values (`tls1.h:332-335`). **Nothing was read or inferred for
      1.1.1w**, because no header for it exists here.
    - No new version guard was added, and that is a decision rather than an oversight: the client
      half S1.6 added (`SSL_set_alpn_protos`, `SSL_get0_alpn_selected`) carries none either, and
      `SSL_CTX_set_alpn_select_cb` belongs to the same ALPN API as those two. The ex_data family is
      older still. So this entry point carries **the same** availability question as the ALPN pair
      already in the tree rather than a new one - but that is an argument from where the API sits,
      not a measurement, and it is what the run would settle.
    - **Still owed:** build and run `utf_baselib_h2client2` under `BL_USE_OPENSSL_1X=1`. Two things
      only that run can settle. That the callback binds at all on the older branch - it is passed
      as a function pointer with no cast, exactly as `SSL_set_msg_callback` is, and that is the
      shape which was wrongly predicted to fail on 3.5.4 above. And that
      `H2Driver_TlsAlpnSelectsHttp2Tests` and `H2Driver_TlsAlpnServerPreferenceWinsTests` behave the
      same there: they are this feature's answer to the plan's "h2 over TLS on the default hardened
      context passes on both OpenSSL flavors", and only the 3.5.4 half has been produced.
  - **L7-B part 2 has landed (2026-12-21).** It adds no OpenSSL call outside its 3.5 block. What it adds
    to this run:
    - `CryptoBase.h` now includes the OpenSSL-free `TlsNameRules.h`, so every module compiles it *(no
      longer since the TLS isolation, 2026-12-22: the rule is `httpclient/impersonation/`'s, and only
      its includers compile it)*;
    - the 1.1.1 region's forwarder and refusals call only that header;
    - nine of its ten new `utf_baselib_h2profiles` cases build a profile context, as four earlier cases
      already do.

    On 1.1.1w the entry point refuses every profile with `NotSupportedException` (D2), so those thirteen
    cases are expected to fail there, by design. Read them as D2's refusal, which
    `TlsClientContext_ClientProfilesRequireOpenSsl35Tests` asserts, and not as defects. Whether they
    should skip below 3.5 instead was put to the maintainer in the TLS isolation's note, and on
    2026-12-21 they chose this record over a skip (`tls-impersonation-isolation-design.md` §9, Q2).
  - **The TLS isolation has landed (2026-12-22).** It moves the profile code out of `CryptoBase.h`
    without changing it (`tls-impersonation-isolation-design.md`), and adds one 1.1.1 path to this
    run: core's `createShapedAsioSslClientContext( shaper )`, in the 1.1.1 region beside the floor
    check, which needs two 1.1.1 calls beyond what the region already used:
    `SSL_CTX_set1_cert_store`, which 1.1.1k's own `util/libssl.num` stamps `1_1_1`, and the getter
    `SSL_CTX_get_min_proto_version`, whose man page says the getters were added in 1.1.1. Its five
    cases are `utf_baselib_http2`'s `TestTlsShapedClientContext.h`, under the same `>= 0x10101000L`,
    and none of them builds a profile context.
    - **Compiled, not run, against a real 1.1.1.** devenv5's OpenSSL 1.1.1k is on the development
      machine (`~/swblocks/old-envs/dist-devenv5-ub20-gcc1110-clang1201-arm/openssl/1.1.1k/`).
      Against its headers, with the 1.x configuration's defines (no `OPENSSL_API_COMPAT`),
      `CryptoBase.h`, `TlsProfileContext.h`, `TlsClientHello.h` and the five cases compile clean at
      `-Werror` under clang 20, `-fsyntax-only` (`http2-l0-state/logs/l7/iso/review-r3/`,
      `probe-111k-3.log` and `probe-111k-cases.log`, each with its command). Nothing was linked or
      run there, and nothing was read for 1.1.1w, so that the five pass on a 1.1.1 is inferred.
    - **Still owed:** those five cases run on the 1.1.1w flavor, and on devenv4 to devenv6's 1.1.1
      flavors, which the implementation plan's status line keeps beside the other-host debt.
  - **L7-F has landed (2026-12-22).** `ClientSession::profile( BrowserProfile )` refuses a browser profile
    below 3.5 with `NotSupportedException`, checked by `TlsProfileContext::isSupported( )` before anything
    changes (`l7-f-wiring-design.md` §3.6). It adds no OpenSSL call of its own. What it adds to this run is
    the new module `utf_baselib_h2profiles2`, nine of whose 26 cases apply a browser profile and so are
    expected to fail on 1.1.1w, by design, as the thirteen `utf_baselib_h2profiles` cases above do - by the
    same choice of this record over a skip:
    - `ClientSessionTls_BrowserProfileSetsItsLayersTests` and `…_BrowserProfileRefusalsChangeNothingTests`;
    - `…_BrowserProfileReachesTheConnectionTests`, `…_ProfileOfferIsNarrowedToTheSessionsTests` and
      `…_ConnectionGetsTheLayersItsRequestWasPlannedUnderTests`;
    - `…_ComputedHeadersOnEveryHopTests`, `…_LiteralsWithNothingToComputeFromTests`,
      `…_SameSiteIsTheCallersDeclarationTests` and `…_ComputedHostOnEveryHopOverHttp11Tests`.

    `ClientSessionTls_BrowserProfileAnswersAsTheBuildSupportsTests` is the case which answers either way.
    The other sixteen build no profile context and are expected to pass there.
    - **Still owed:** build and run `utf_baselib_h2profiles2` under `BL_USE_OPENSSL_1X=1`, and read the nine
      as the refusal and the seventeen as passes.
  - **L7-E has landed (2026-12-23).** The four built-in browser profiles
    (`l7-e-builtin-profiles-design.md`) add no OpenSSL call: the loader names no OpenSSL identifier, and
    a built-in is applied as any profile is, through the refusal L7-F describes above. What they add to
    this run is two new modules:
    - `utf_baselib_h2profiles4`, whose four cases - `BuiltinProfiles_ChromeComposesWithTheSessionTests`
      and its Edge, Firefox and Safari siblings - each apply a built-in profile to a session, and so are
      expected to fail on 1.1.1w, by design, by the same choice of this record over a skip;
    - `utf_baselib_h2profiles3`, whose seven cases load the built-ins and read their stored sources, and
      apply no profile, so are expected to pass there. Its one OpenSSL call is `EVP_Digest( )` with
      `EVP_sha256( )`, in the case which holds each stored source to its PROVENANCE sha256, and both are
      as old as 1.1.0 (INFERRED from their documentation; nothing was read for 1.1.1w).

    `utf_baselib_h2profiles`'s two changed and added cases load the built-ins only, and are expected to
    pass there.
    - **Still owed:** build and run `utf_baselib_h2profiles3` and `utf_baselib_h2profiles4` under
      `BL_USE_OPENSSL_1X=1`, and read the four as the refusal and the seven as passes.
  - **L7-G has landed (2026-12-24), in two steps** (`l7-g-fidelity-report-design.md`).
    - **Step 1, CS-16, adds no OpenSSL call:** a connection's record of its opening takes the ClientHello
      through the capture hook S1.6 added. What it adds to this run is `utf_baselib_h2client13`, whose ten
      cases apply no browser profile, and so are expected to pass there. Seven of them arm that hook.
    - **Step 2, the report, adds the calls of its read-back** (`httpclient/impersonation/FidelityReport.h`):
      - `OpenSSL_version( )`, for the backend the report names;
      - a default client context and SSL object, which the two name lookups need;
      - `SSL_CIPHER_find( )` with `SSL_CIPHER_standard_name( )`, for the suites;
      - and `SSL_group_to_name( )`, for the groups. It is OpenSSL 3.0's, and is compiled out below 3.0, so
        there the groups read as their numbers.

      The header requires 1.1.1, for `SSL_CIPHER_standard_name( )`, which is the floor `TlsProfileContext.h`
      already holds. Every other call is in 1.1.1k's headers, the nearest flavor on this host; they were read
      there, not compiled. Nothing was read for 1.1.1w.
    - What step 2 adds to this run is `utf_baselib_h2profiles5`. Twelve of its fourteen cases apply a browser
      profile, and so are expected to fail on 1.1.1w, by design, by the same choice of this record over a
      skip. `FidelityReport_ASessionWithNoProfileSetsNoReportTests` applies none, and
      `FidelityReport_AMissingFingerprintSaysWhyTests` builds its reports from records which carry no
      ClientHello to read, so both are expected to pass there.
    - **Still owed:** build and run `utf_baselib_h2client13` and `utf_baselib_h2profiles5` under
      `BL_USE_OPENSSL_1X=1`, and read `h2profiles5`'s twelve as the refusal - sixteen of eighteen since L7-H
      (below) - and its other two and `h2client13`'s ten as passes.
  - **L7-H has landed (2026-12-24)** (`l7-h-vectors-and-refresh-design.md`). It changes no library code and adds no
    OpenSSL call.
    - Its four cases in `utf_baselib_h2profiles5`, `ProfileVectors_ChromeTests` and its Edge, Firefox and Safari
      siblings, each apply a built-in profile to a session. So they are expected to fail on 1.1.1w, by design, by
      the same choice of this record over a skip.
    - Their TLS vectors are pinned against 3.5.4's ClientHello, so they would not hold on another OpenSSL in any
      case (the note's §8, and the Windows section's H2).
    - **Still owed:** in L7-G's run of `utf_baselib_h2profiles5` above, read sixteen of its eighteen cases as the
      refusal, and the other two as passes.
  - **S8.1's facade has landed (2026-12-24)** (`l8-s8-1-compatibility-facade-design.md`). It adds no OpenSSL
    call: its TLS types connect through a session with the default configuration and no browser profile.
    - What it adds to this run is `utf_baselib_h2client14`, whose eleven cases apply no profile, and so are
      expected to pass there. `utf_baselib_h2client15` makes no TLS connection.
    - **Still owed:** build and run `utf_baselib_h2client14` under `BL_USE_OPENSSL_1X=1`, and read its eleven
      cases as passes.
  - **S8.2's command has landed (2026-12-25)** (`l8-s8-2-bl-tool-command-design.md`). It adds no OpenSSL call:
    bl-tool's `httpclient request` connects through a session of its own, and applies a browser profile only under
    `--profile`.
    - What it adds to this run is `utf_baselib_apps3`. Its TLS `--profile` case is refused there by the session's
      OpenSSL 3.5 floor (`ClientSession.h`'s `applyBrowserProfile( )`), and its other five apply no profile, and so
      are expected to pass. `utf_baselib_apps4` makes no TLS connection. bl-tool's second translation unit compiles
      the client in that flavor too (inferred, since nothing here builds it).
    - **Still owed:** build bl-tool and run `utf_baselib_apps3` under `BL_USE_OPENSSL_1X=1`, and read its TLS
      `--profile` case as the refusal, by the OpenSSL 3.5 floor, and the rest as passes.
  - **CS-23 of the full review has landed (2026-12-29)** (`../http2-full-review-implementation-plan.md`). It changes no
    library code and adds no OpenSSL call.
    - What it adds to this run is `utf_baselib_h2profiles6`. Its four cases, `ProfileShapes_ChromeTests` and its Edge,
      Firefox and Safari siblings, each apply a built-in profile to a session, so they are expected to fail on 1.1.1w,
      by design, by the same choice of this record over a skip.
    - **Still owed:** build and run `utf_baselib_h2profiles6` under `BL_USE_OPENSSL_1X=1`, and read its four cases as
      the refusal - seven since CS-34 (below).
  - **CS-34 of the full review has landed (2026-12-30).** It adds no OpenSSL call.
    - `utf_baselib_h2profiles6` has seven cases since, and each applies a browser profile: the four above, CS-29's
      `ClientSession_ATrailingDotIsServedTests`, and CS-34's `ClientSession_ACodeBuiltBrowserProfileIsCheckedTests` and
      `ProfileFidelity_ReplacedDefaultsAreNamedTests`. So all seven are expected to fail on 1.1.1w, by design.
    - `utf_baselib_h2profiles3` has nine since. CS-34's two, `HeaderProfileRules_EveryRuleTests` and
      `HeaderProfileRules_WhatIsTheLoadersAloneTests`, apply no profile, and so are expected to pass there.
    - **Still owed:** in the runs of the two modules above, read the seven as the refusal and the nine as passes.

## Why deferring is reasonable, and where the risk actually sits

Two independent blockers, neither of which is about this work: no devenv7 dist on the development
machine carries 1.1.1w at all, and `BL_USE_OPENSSL_1X=1` **does not build** for pre-existing reasons -
the 3.x configuration is compiled with `-DOPENSSL_API_COMPAT=0x10100000L` and the 1.x configuration
gets no equivalent, so `-Werror,-Wdeprecated-declarations` fails on `RSA_free`, the `SHA512_*` and
`SHA384_*` family and the `RSA`/`EVP_PKEY` conversions. So the flavor is untested for the **whole
library** right now, not merely for this feature.

The residual risk for what has already landed is bounded and was argued in the evidence record: in the
region S0.4 split there are three preprocessor regions, every one resolves the same way on 1.1.1w as
on 3.5.4, and no new function boundary crosses one. What a run would add is the empirical check that
the *values* match - the cipher list resolved from the aliases in particular, which is a property of
the linked OpenSSL rather than of this source.

The risk is higher for slices not yet written. An API added in S1.6 or S3.4 that is absent or behaves
differently on 1.1.1w would not be caught until this is reopened. **So a slice touching OpenSSL should
still guard by version where the design already says to** (design §6 guards impersonation at
`OPENSSL_VERSION_NUMBER >= 0x30500000L`), and should state in its acceptance that the second flavor is
owed rather than silently claim both.

## What would reopen it

1. Build OpenSSL 1.1.1w into the devenv7 dist for the platform, i.e.
   `openssl/1.1.1w/<plat>-{debug,release}` alongside `3.5.4`.
2. Give the 1.1.1w configuration a deprecation policy of its own in `devenv-detect.mk`, or fix the
   call sites the `-Wdeprecated-declarations` failure names.
3. Re-run the owed evidence above. The probe takes a worktree root and its pinned versions are
   environment overrides, so the run is `BL_OPENSSL_VERSION=1.1.1w` plus a dist that carries it.

Whoever does this should expect to find either nothing, or something that has been broken for a long
time and has nothing to do with HTTP/2.

## The honest statement of D2 until then

**D2 is a design intent that is currently unverified on one of its two flavors, for the whole
library.** It is not a claim this work has demonstrated. Anything that needs it demonstrated - a
release, a support statement, a downstream consumer on 1.1.1w - has to reopen this first.
