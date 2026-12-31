# L8, S8.3 — the traceability record: what the design decided, and what built and holds it

**Date:** 2026-12-25. **Status:** revision 3, **agreed** in review Round 3 on the condition of RC3-1 to RC3-4, folded
as worded (`http2-l0-state/l8/reviews/s8-3-unit-review.md`). It is the record S8.3's agreed note,
`issues/l8-s8-3-final-verification-design.md`, says it writes: the plan's §13 completed with its evidence, design §7
and §12 confirmed, the verification protocol's step 1 across the tree and step 5's four decisions read in the code,
and the whole suite on Linux a64 in four cells. Every command's output is logged under
`http2-l0-state/logs/l8/s8-3/` before this record cites it. The tree read is HEAD `cf53e29`, S8.2's commit, with
`src/` clean. The one code change this unit makes came after the suite and the pass, and is §10's.
- **Revision 2** folded the first review, RC1-2 to RC1-10, and the maintainer's four decisions of 2026-12-25 on it: a
  ThreadSanitizer pass after the suite (RC1-1, §7); CS-20 for the pass's two races (§7); design §8.4's interop run
  now, with the fingerprint's run owed (RC1-2, §3's 8 row); and the body written byte for byte, which the interop
  showed bl-tool's command did not do (§10).
- **Revision 3** folds the second review, RC2-1 to RC2-12, P1, and the maintainer's fifth decision: standard output
  is left carrying bl-tool's own lines before the body (§10).
- *Amended 2026-12-25 by CS-20's commit:* §7's last bullet, §9's CS-20 line, and the opening's sentence on T1 and T2.
- *Amended 2026-12-27 by the fingerprint run's records:* §3's 8 row and §9's fingerprint item.
- *Amended 2026-12-31 by CS-43 of `../http2-full-review-implementation-plan.md`:* §4's row on truncation and §5's on
  priority.

**What it finds, in short.** Every row of §13 is evidenced, or its departure from the design's words recorded with
the record of the departure. Five depart: D2, D3, D7, D14 and D21. The invariants hold where the plan's rules put
them. Three pre-existing `PreCompiled.h` files reach OpenSSL through includes of 2017 and 2018, and are recorded as
found (§1). The suite's four cells pass, and so does the ThreadSanitizer pass, but for two logging races of 2017
which it found, T1 and T2, which CS-20 fixed the same day (§7). The parts owed are in §9.

## 1. The invariants (the verification protocol's step 1, and step 2's `boost::` check)

The plan's new headers are those `git log --no-renames --diff-filter=A 1bcde00..HEAD -- 'src/*.h'` names which are
still in the tree: 173, 47 of them under `src/include` (`invariants/new-headers-1bcde00.txt`). `1bcde00` is the
design and plan's own commit, notes alone; S0.4's two commits, `5f33d25` and `7ade120`, follow it.

| Invariant | Result | Log |
|---|---|---|
| Every deliverable at its §2.2 path (D14) | All 47: 44 under a row of design §2.2; `core/ProcessDisposables.h` and `http/SimpleHttpResponseRules.h`, CS-18's, placed by `issues/l8-s8-1-compatibility-facade-design.md`; `httpclient/detail/Http1CodecBeastImpl.h` named by design §5.5 | `placement-check.txt` |
| Each new header guards itself on its capability (D1) | Five guard: Boost 1.72 at `tasks/TcpStrandedStreams.h:33` and `TcpSslStrandedStreams.h:34`; OpenSSL 1.1.1 at `httpclient/ClientConnectionTaskBase.h:50`, `impersonation/TlsProfileContext.h:42` and `FidelityReport.h:55`. Three more reach one of them. The other 39 need neither: none names a strand or executor of its own but `Http1ConnectionTask.h`, whose `get_executor( )` is its STREAM's, a stranded policy which guards; and none calls OpenSSL but `TlsClientHello.h`, whose MD5 and SHA-256 calls are in every OpenSSL flavor | `d1-capability-guards2.txt`, `d1-unguarded-needs.txt` |
| No `boost::beast` name outside S1.5's layers | Only `core/detail/BeastBoostImports.h` (14 lines), S1.5's import header, and `httpclient/detail/Http1CodecBeastImpl.h` (25), the backend S2.5 put behind it; no `boost/beast/` file is reachable from `core/BaseIncludes.h` or any `PreCompiled.h` (design §5.5) | `beast-names.txt`, `pch-reach-summary.txt` |
| No OpenSSL header in any `PreCompiled.h` | By name, none of the eight. By reach, `http2/` and `httpclient/`, the plan's two, reach none, nor do `core/`, `http/` and `tasks/`. `data/` (77 headers), `messaging/` (77) and the test harness's `utests/baselib/PreCompiled.h` (80) do, through includes of 2017 and 2018 which no slice touched: `data/DataModelObject.h` → `crypto/HashCalculator.h` → `crypto/ErrorHandling.h` → `openssl/err.h`; `messaging/TcpBlockTransferCommon.h` → `tasks/TcpSslBaseTasks.h` → ... → `crypto/OpenSSLTypes.h` → `openssl/bio.h`; and the harness's `TestUtils.h` → ... → `data/DataModelObject.h`. Recorded as found, outside the plan (T3) | `pch-reach-summary.txt`, `deps-*.txt` |
| No `BL_DEVENV_VERSION` in a new header | Three hits, each a comment stating the rule: `ClientConnectionTaskBase.h:47`, `TcpSslStrandedStreams.h:30`, `TcpStrandedStreams.h:29` | `devenv-in-new-headers.txt` |
| No `boost::` name outside an import header in what the plan added to production code | On the code lines of `git diff 1bcde00 HEAD -- src/include`, only `BeastBoostImports.h`'s six using-declarations; eleven comment lines | `boost-names-added-1bcde00.txt` |
| Nothing generic under `http2/` or `httpclient/` (D7) | Each generic piece of design §3 lives outside them: `core/Uri.h`, `http/HeaderList.h`, `http/RequestFields.h`, the stranded streams, the tunnel stage and `MultiOperationTask.h` under `tasks/`, the shaped contexts in `crypto/CryptoBase.h`. The facade's own helpers placed outside by CS-18 (`core/ProcessDisposables.h`, `http/SimpleHttpResponseRules.h`). It holds as the maintainer's decision of 2026-12-21 redrew it: design §3.3's TLS client profile, its name rules and the ClientHello parser moved under `httpclient/impersonation/` (§2's D7) | `placement-check.txt` |

## 2. The decisions, D1 to D26

A row names the slice §13 maps, the commit or commits which delivered it, and what holds it: the cases which pin
it, the check of §1, or the record where it was decided. A departure from the design's words is named, with its
record. "Owed" is the plans' own owed state, by host.

| D | The decision | Slice | Delivered by | Held by |
|---|---|---|---|---|
| D1 | devenv7+ only | S1.7, all headers | `5804064` (the marker, merged `f93be4c`) | the `devenv7_only` marker on every client module, 37 with `utf_baselib_apps3` and `4`; the tree's other three markers are the remediation's core modules, `utf_baselib_http3`, `tasks3` and `tasks4`, 40 in all (`projects/make/common.mk:300-309`); §1's capability check over the 47 headers; bl-tool's second unit guarded on `BL_DEVENV_VERSION` (`cf53e29`) |
| D2 | both OpenSSL flavors; a profile below 3.5 throws | S3.4, S7.2 | `69a8f6b` (S3.4); `05b6ab6`, `2c73b28` (S7.2); the refusal's two homes, `cebdd6f` (L7-F, `applyBrowserProfile( )`'s floor) and `b2ef83a` (the isolation's `isSupportedOnOpenSslVersion( )`) | `TlsClientContext_ClientProfilesRequireOpenSsl35Tests` (`h2profiles`), which pins the rule either side of 3.5 by version number, and `TlsProfileContext::isSupported( )`'s use of it; and `ClientSessionTls_BrowserProfileAnswersAsTheBuildSupportsTests` (`h2profiles2`), which ties `ClientSession.h`'s `applyBrowserProfile( )` to the same answer. On a 3.5 build it accepts; its refusal runs only below 3.5. **Departs:** the 1.1.1w half is unverified for the whole library, deferred by the maintainer on 2026-09-18 (`issues/openssl-1x-flavor-deferral.md`, which owes each TLS module's run, `utf_baselib_apps3` and bl-tool among them) |
| D3 | a TLS seam, OpenSSL behind it | S1.6, S3.3-S3.6 | `88fe825`, `b66cc72`, `69a8f6b`, `5aa5004`; the TLS isolation `4e1e6ee`, `b2ef83a` | **Departs:** the OpenSSL calls are not in the stream policy alone. Of the calls on the code lines the plan added, `tasks/`'s 10 are the stream wrapper's (`AsioSslStreamWrapper.h`), and `httpclient/impersonation/` holds 27 and `crypto/` 21; the files of `http2/` and of `httpclient/` itself hold none (`invariants/openssl-calls-by-directory.txt`, which also counts the whole tree). The placement the TLS isolation decided holds: `crypto/` and `impersonation/` in design §2.2 (`issues/tls-impersonation-isolation-design.md`) |
| D4 | advertise, verify, refuse below the floor | S3.4 | `f570d5e` (merged `69a8f6b`) | `H2Connect_FloorCheckPrecedesEverythingTests` (`h2client`), `TlsClientContext_NegotiatedParametersFloorTests` and `_ProfileContextKeepsTheLibraryFloorTests` (`h2profiles`), `TlsShapedClientContext_ShaperThatMovesTheFloorIsRefusedTests` (`http2`) |
| D5 | HTTP/1.1 fallback; CONNECT and SOCKS5; redirects and cookies; decoding a seam | S2.5, S3.5, S2.7-S2.9 | `a7a36a5`, `5aa5004`, `7758cbc`, `705e323`, `598b890` | `ClientSessionTls_Http11FallbackExchangeTests` (`httpclient5`); the tunnel's `TcpTunnelStage_*` (`httpclient2`, nine cases); `CookieJar_*` and `RedirectPolicy`'s cases (`httpclient`); `ClientSession_RedirectIsFollowedWhenEnabledTests`, `_CookiesAreStoredMergedAndSentOnceTests` (`httpclient4`) |
| D6 | transparent retry of unprocessed streams | S3.1, S5.2 | `8e2a787` (merged `6b776c7`), `eef5faa` | `H2Driver_RefusedStreamIsRetryableTests`, `_UnwrittenStreamIsRetryableOnPeerCloseTests` (`h2client2`); `H2Pool_RetryMatrixTests`, `_GoAwayDrainingTests` (`h2client4`); `ClientSession_GoAwayRetiresTheConnectionTests` (`httpclient4`) |
| D7 | generic capabilities outside `http2/` | S1.1, S1.2, S1.6, S3.5 | `fc726d3`, `ec5aa64`, `88fe825`, `5aa5004` | §1's D7 reading. **Departs:** design §3.3's TLS client profile, its name rules and the ClientHello parser, which §3.3 calls not HTTP-specific, moved under `httpclient/impersonation/` by the maintainer's decision of 2026-12-21. Core keeps the generic shaped-context entry point (design §3.3; `issues/tls-impersonation-isolation-design.md`) |
| D8 | a role-neutral core, a test-only peer | S3.1, S4.4 | `6b776c7`, `93e8862` (merged `4b3883a`) | `Http2TestPeer_*` (`h2core`), the peer in `utests/baselib/Http2TestServer.h`; the server side's deferral, `issues/http2-server-side-deferral.md` |
| D9 | the decoder seam ships; no decompressor does | S2.9 | `598b890` | `ContentDecoder_NoDecompressorShipsTests`, `_RegistrationAndLookupTests`, `_BombCapsTripTests` (`httpclient`); a search for a decompressor under `src/include` and `projects/make` finds only coding names, in comments, HPACK's static table and the profiles' `acceptEncoding` lists (`invariants/decompressor-search.txt`); `issues/http-content-decoders-deferral.md` |
| D10 | four graded built-in profiles | S7.2 | `2c73b28` (L7-E) | `BrowserProfiles_BuiltInProfilesLoadByIdAndByFamilyTests` (`h2profiles`); for each of the four, `BuiltinProfiles_*MatchesItsSourcesTests` (`h2profiles3`), `BuiltinProfiles_*ComposesWithTheSessionTests` (`h2profiles4`) and `ProfileVectors_*Tests` (`h2profiles5`, `6a80ba3`, L7-H) |
| D11 | no push, no `Upgrade`; prior knowledge yes | S2.4, S3.1 | `d70d577`, `6b776c7` | §6's reading; `Session_PushPromiseAndPingTests` (`h2core`); prior knowledge pinned by `HttpClient_CleartextH2cTests` (`apps4`) and the `h2client2` driver cases |
| D12 | documents under `notes/plans/` | done | `1bcde00` | the design, the plan and every record under `notes/plans/` and `issues/` |
| D13 | executor-bound sockets | S3.2, S3.3 | `322f1bb`, `59e4885` (merged `b66cc72`) | `TcpStrandedStreams_PlainFullDuplexTests`, `TcpSslStrandedStreams_TlsFullDuplexTests` and their cancel cases (`h2client`); `AsioSslStreamWrapper_StrandConstructorTests` (`http2`) |
| D14 | the layout | all placements | each slice | §1's placement check. **Departs:** two headers beyond §2.2's rows, placed by the S8.1 note |
| D15 | the HTTP/1.1 codec on Beast, isolated, with criteria | S1.5, S2.5 | `342a0f1`, `a7a36a5` | `Http1Codec_*` (`httpclient`, ten cases); §1's Beast check; the verdict, `issues/d15-http1-codec-backend-verdict.md`, recorded in the design (D15's row, §5.5) |
| D16 | an in-house URI parser | S1.1 | `b2c0d3e`, `3acae13` (merged `fc726d3`) | `Uri_*` (`utf_baselib2`, ten cases) |
| D17 | the handler macro generalized | S0.1 | `e957865`, `6dd70a9` (merged `f8b4dbb`) | `Tasks_HandlerMacroCatchClauseTests`, `Tasks_MultiOperationTask*` (`tasks2`); the G1 gate (D19) |
| D18 | the pre-handshake hook | S0.2 | `a058356`, with `83e3525`'s characterization of today's connect order (both merged `a3b5dc8`) | `TcpPreHandshakeStage_*` (`tasks2`, eight cases, three of them `83e3525`'s), `TcpPreHandshakeStageTls_*` (`http2`, four); the G1 gate |
| D19 | the core changes gated on the whole suite | S0.5 | the G1 gate | the G1 gate, which passed on 2026-09-18 at gcc debug with its two limits (`d2ee9d2`; the plan's §2 and §12). The same gate was re-run over `9cd211c` on 2026-09-24, its first durable record: `issues/g1-gate-result-2026-09-24.md` |
| D20 | area-based module names | S1.8 | `75b0c1e` (merged `f93be4c`) | the 35 numbered families of `h2core`, `h2client`, `httpclient` and `h2profiles`, under `src/utests/AGENTS.md`'s scheme |
| D21 | coalescing designed, default off | S5.2 | `eef5faa` | **Departs:** the knob is refused rather than left off: `ConnectionPool.h:969-973` refuses `enableCoalescing`, recorded in design §5.4; pinned by `H2Pool_PolicyDefaultsTests` (`h2client4`) |
| D22 | resumption advertised, never resumed | S3.4 | `69a8f6b` | §6's reading; `TlsProtocolPolicy_SessionCacheModeIsPerRole` (`http2`), the process global client context's cache; the profile context's cache in `TlsClientContext_ProfileContextKeepsTheLibraryFloorTests` (`h2profiles`), and the shaped context's in `TlsShapedClientContext_UnshapedContextKeepsTheLibraryPolicyTests` (`http2`); the advertisement in the vectors' JA3 |
| D23 | custom-extension emulation off; no `delegated_credentials` | S7.1 | L7-B: the spike record `issues/l7-tls-spike-record.md`, part 2 `1ae4109` | §6's reading; the vectors of `h2profiles5`, whose JA3 lists would carry an emulated ALPS, ECH or `delegated_credentials` extension; each built-in profile's deviation list. GREASE, which JA3 and JA4 drop, is held by the reading alone |
| D24 | URI RFC 3986 strict, no IDNA | S1.1 | `b2c0d3e` | `Uri_StrictnessTests`, `Uri_Rfc3986NormalResolutionTests`, `Uri_Rfc3986AbnormalResolutionTests` (`utf_baselib2`) |
| D25 | the non-goals confirmed | S8.3 | this record | §5 |
| D26 | the two refactors joined D19's gate | S0.3, S0.4, S0.5 | `55a65ed` (merged `a3b5dc8`); `5f33d25`, `7ade120` | the G1 gate; S0.4's context-dump probe (`a254174`). Owed: its 1.1.1w half (`ea1f700`, and the deferral record) |

## 3. The design sections

| Design § | Slice | Delivered by | Held by |
|---|---|---|---|
| 3.1 stream policies | S3.2, S3.3, S1.6 | `b66cc72`, `88fe825` | `h2client`'s stranded cases; `http2`'s wrapper cases |
| 3.2 handler macro | S0.1 | `f8b4dbb` | `tasks2` |
| 3.3 TLS contexts, floor | S3.4, S0.4 | `69a8f6b`, `7ade120`; the isolation `4e1e6ee`, `b2ef83a` | `h2profiles`, `http2` (D4's cases) |
| 3.4 URI | S1.1 | `fc726d3` | `utf_baselib2`'s `Uri_*` |
| 3.5 header list | S1.2 | `ec5aa64` | `httpclient/TestHeaderList.h` |
| 3.6 tunnel, pre-handshake hook | S3.5, S0.2 | `5aa5004`, `a3b5dc8` | `httpclient2`'s `TcpTunnelStage_*`; `tasks2`, `http2` |
| 3.7 error information | S1.3 | `cd8d8f1` | `Http2ErrorInfo_AttachAndReadTests` and `_DistinctTagsTests` (`h2core`), the smoke test of S1.3's acceptance, "tested indirectly by consumers; a smoke test in `h2core`" (the plan's S1.3) |
| 3.8 the gated change-set | S0.1-S0.5 | `f8b4dbb`, `a3b5dc8`, `7ade120` | the G1 gate (D19) |
| 4.1 frames | S2.1 | `d70d577` | `h2core/TestFrameCodec.h` |
| 4.2 HPACK | S2.2 | `8040ec8` | `h2core/TestHpack.h`; `h2core2`'s block bounds |
| 4.3 stream states | S2.4 | `d70d577` | `h2core/TestStreamStates.h` |
| 4.4 flow control | S2.3 | `d70d577` | `h2core/TestFlowControl.h` |
| 4.5, 4.6 the session, its bounds | S3.1 | `6b776c7` | `h2core`'s `Session_*` cases, `Session_LimitsTests` (design 4.6's table) among them |
| 5.1 establishment | S4.1, S4.2 | `4bf342a` (merged `7ac9f16`), `8f67bfb` | `h2client` |
| 5.2 the driver (TSan) | S4.2, S5.2 | `8f67bfb`, `eef5faa` | `h2client2`, `h2client3`, `h2client4`. TSan: S4.2's 11 cases clean over four runs (the plan's S4.2 line); the pool's stub fix `3275ecc` (`issues/http2-l5-review-record.md`); and the pass over every client module after the remediation, B6, done 2026-09-27 on `2b47b57` with a positive control, whose two findings are its I12 and I13 (`issues/astra-remediation-owed-work.md`); and S8.3's pass of 2026-12-25 over every client module and CS-18's two, §7 |
| 5.3 the request task | S5.1 | `0c27dc3` (merged `ab05659`); its contracts `ae7431e` | `httpclient`'s `HttpClientRequestTask_*` |
| 5.4 the pool | S5.2 | `eef5faa` | `h2client4`'s `H2Pool_*` |
| 5.5 HTTP/1.1 | S4.3, S2.5 | `9ed2745`, `a7a36a5` | `httpclient3`, `httpclient`'s `Http1Codec_*` |
| 5.6 the session's client layers | S6.1, S2.7-S2.9 | `1265104`, `598b890` | `httpclient4` and its numbered siblings |
| 5.7 deadlines and cancellation | S4.1, S5.1 | `4bf342a`; `0c27dc3` (merged `ab05659`) | the connect deadline's `H2Connect_SilentProxyHitsTheConnectDeadlineTests` (`h2client`) and `ConnectDeadline_*` (`h2client10`); `HttpClientRequestTask_TotalTimeoutCoversThePoolWaitTests`, `_HeadersTimeoutResetsTheStreamOnlyTests` and `_CancelResetsTheStreamTests` (`httpclient`); `H2Driver_CancelResetsOneStreamOnlyTests` and `_SettingsAcknowledgementTimeoutTests` (`h2client2`); the idle timeouts (`httpclient4`, `httpclient6`) |
| 5.8 the session and the facade | S6.1, S8.1 | `1265104`, `63c2347` (with CS-18 `9e10b72`) | `httpclient4`; `h2client14`, `h2client15` |
| 6.1-6.8 impersonation | S7.1-S7.5 | L7-A `0219b6b`, L7-B `1ae4109`, L7-C `05b6ab6`, L7-D `5fcb700`, L7-E `2c73b28`, L7-F `cebdd6f`, L7-G `129576a` (with CS-16 `bcb244c`), L7-H `6a80ba3` | `h2profiles` to `h2profiles5`, `h2core2` |
| 7 security | S8.3 | this record | §4 |
| 8 testing | S1.8, each slice | `f93be4c` | the 35 modules; S8.2's `apps3` and `apps4`; S8.3's ThreadSanitizer pass (§7). Design §8.4's manual procedures are `issues/http2-manual-interop-procedure.md`: the interop against nginx and nghttpd, run by S8.3 on 2026-12-25, and the fingerprint against an echo endpoint, written. ~~**Owed:** the fingerprint's run, the maintainer's own, by the maintainer's decision of 2026-12-25 (§9).~~ *Run by the maintainer on 2026-12-27: no finding (the procedure's §5.1).* The optional libFuzzer harnesses were not built |
| 9 build | S1.7 | `f93be4c` | D1's row |
| 10 changes to existing files | S0.*, the additive slices | L0's merges | the G1 gate |
| 12 curl parity | S8.3 | this record | §5 |

## 4. Design §7, security

| Bullet | Held by |
|---|---|
| The TLS floor is not weakened | D4's cases; `TlsProtocolPolicy_FloorAndSecurityLevelArePinned` (`http2`); the isolation's re-check after any shaper (`issues/tls-impersonation-isolation-design.md` §4) |
| Nothing below the floor carries data | `H2Connect_FloorCheckPrecedesEverythingTests` (`h2client`) |
| Profiles are untrusted input, and a cipher string is a policy-injection vector | `BrowserProfiles_MalformedDocumentsAreRefusedTests`, `_StringsAreBoundedTests`, `_TlsShapeIsValidatedTests` and the other validation cases (`h2profiles`); the name rule's `TlsNameRules_PlainNameRuleIsTheBuildersRuleTests` and `_AnonymousAndNullSuitesAreRefusedTests` (`h2profiles`) |
| All peer-controlled sizes are bounded | `Http1Codec_LimitsTests`, `_InterimResponsesAreBoundedTests` (`httpclient`); `Session_LimitsTests` (design 4.6's table), `Session_DecodedHeaderListBoundTests`, `Hpack_DecodedSizeLimitTests`, `FrameCodec_OversizeAndLengthRejectionTests` and `Session_InterimResponsesAreBoundedTests` (`h2core`); `h2core2`'s HPACK block bounds; `HttpClientRequestTask_ResponseBodyCapResetsTheStreamTests` (`httpclient`), the buffered body's cap; `ClientSession_AStalledSinkIsFailedAtTheOutstandingCapTests` (`httpclient9`), CS-2's cap |
| Decoders are a decompression-bomb surface | `ContentDecoder_BombCapsTripTests`, `_NoDecompressorShipsTests` (`httpclient`); P2 and P3 fixed in CS-2, P1 deferred (`issues/http-content-decoders-deferral.md`) |
| Truncation completes no body, and the HTTP/1.1 start is one strand handler (R01, R03) | R01's `Http1DriverTls_TruncatedCloseDelimitedResponseFailsTheRequestTests` and `_CloseNotifyCompletesACloseDelimitedResponseTests` (`httpclient8`); R03's `Http1Driver_NoWriteStartsBeforeTheFirstReadStartReturnsTests` and `_CancelBeforeStartEndsTheConnectionTests` (`httpclient11`), and their `Http1DriverTls_` twins (`httpclient12`), all four `4780ba2`'s. Their Windows runs (`issues/windows-matrix-handoff.md` A1, A3) were made on 2026-09-29 and passed: `issues/astra-second-review-decisions.md` §10 (corrected 2026-12-31: this said "Owed") |
| Carried risks | each recorded where its decision lives (`http2-l0-l6-remediation-review-2026-09-26.md`) |
| Redirects drop credentials across origins and refuse downgrades | `ClientSession_CrossOriginRedirectDropsCredentialsTests`, `_CrossSchemeRedirectIsRefusedTests` (`httpclient4`) |
| Cookies without a public suffix list | the documented residual risk (design §5.6); `CookieJar_DomainAttributeRejectionTests`, `_SingleLabelDomainAttributeTests`, `_AddressDomainAttributeTests` (`httpclient`) |
| Proxy credentials and `Authorization` redacted | `HeaderList_ErrorMessageRedactionTests`, `HttpClientRequestTask_TimeoutMessageRedactsTheUrlTests` (`httpclient`); the tunnel's `TcpTunnelStage_ProxyConfigurationTests` (`httpclient2`), whose proxy id carries no password; the facade's secure mode, `SimpleHttp2_SslSecureModeTests` (`h2client14`) |
| Impersonation is a capability, not a policy | a statement of scope: no code to pin |

## 5. Design §12: the non-goals (D25), and the parity table

**The non-goals** were each searched over `src/include`, and every hit read (`invariants/non-goals-search.txt`):
- **Authentication beyond caller-supplied headers, proxy Basic and SOCKS5 username/password:** the client has no
  challenge handling. The hits are the HPACK static table's names, the codec's redaction list, the tunnel's RFC 7617
  and RFC 1929 credentials, which D25 keeps, and `core/OS.h`'s `getSPNEGOtoken( )`, an OS facility older than the
  plan which the client does not call.
- **HSTS and Alt-Svc caches:** none; one hit, the HPACK static table's `strict-transport-security` entry.
- **A DNS cache, or Happy Eyeballs beyond the sequential connect:** none; one comment hit (`ConnectionPool.h:617`).
- **A multipart form builder; WebSockets:** no hit.
- **Extended `CONNECT`:** none; `Session.h:3029-3032` refuses `:protocol` on purpose, and `Globals.h:127` names the
  setting only to say it is not taken.
- **HTTP/3:** no hit but comments ("quickly", "QUICHE").

**The parity table's rows:**

| Capability | Row says | Held by |
|---|---|---|
| Multiplexing, both flow-control levels, HPACK, `CONTINUATION`, padding, trailers, 1xx | yes | `h2core`'s `FrameCodec`, `Hpack`, `FlowControl` and `Session` cases; multiplexing in `H2Pool_RequestsInFlightTogetherOnOneConnectionTests` (`h2client5`); padded frames parsed in `FrameCodec_PayloadParseVectorsTests` and bad padding refused in `FrameCodec_PaddingRejectionTests` (`h2core`); HTTP/2 trailers in `Session_RequestAndResponseTests` (`h2core`); the interim-response cases |
| ALPN `h2`; prior knowledge | yes | `h2client3` (TLS), `h2client2` (cleartext by prior knowledge); `HttpClient_CleartextH2cTests` |
| HTTP/1.1 fallback | yes | `ClientSessionTls_Http11FallbackExchangeTests` (`httpclient5`) |
| Reuse; wait to multiplex | yes | `h2client4`'s pool cases |
| Retry on GOAWAY and `REFUSED_STREAM` | yes | D6's cases |
| Keepalive `PING` | yes | `H2Driver_KeepAlivePingDeadlineTests` (`h2client2`) |
| Priority | in part (corrected 2026-12-31: this said "yes") | The order of this client's own uploads by RFC 9218's parameters in `Session_WriteSchedulingTests` (`h2core`), which is not sent; the RFC 7540 fields and the `priority` header a profile dictates in `ProfileVectors_*Tests` (`h2profiles5`) |
| Connection coalescing | designed, off | D21's row |
| Cookies; redirects | yes | D5's cases |
| Content decoding | seam only | D9's row |
| `CONNECT`, SOCKS5 | yes | `TcpTunnelStage_*` (`httpclient2`) |
| Impersonation | yes, graded | D10's row |
| Server push; `Upgrade` | no | §6 |
| HTTPS proxies; HTTP/2 to a proxy | no | `TcpTunnelStage.h:71`, "HTTPS PROXIES ARE OUT OF SCOPE (D5)"; no other hit |

## 6. Step 5's decisions, read in the code

Each read at the lines `invariants/step5-readings.txt` gathers:
- **D11.** The session advertises `SETTINGS_ENABLE_PUSH = 0` on every connection, and refuses a client profile which
  would advertise anything else (`Session.h:1501-1531`, `:617-637`). A `PUSH_PROMISE` which arrives anyway is a
  connection error, "a PUSH_PROMISE arrived although server push was never enabled" (`:1961-1973`). No `Upgrade`
  to `h2c` exists: the only `upgrade` names are the connection-specific header list a request may not carry
  (`Session.h:3025`, `Http2ConnectionTask.h:3445`) and the profiles' `upgrade-insecure-requests` header. Prior
  knowledge, which §12 lists as supported, is `cleartextProtocol = Http2` (`ClientConnectionTaskBase.h`), and
  `bl-tool httpclient request --h2c` uses it.
- **D21.** `ConnectionPoolPolicy::enableCoalescing` (`ConnectionPool.h:333-357`) defaults false, and setting it is
  refused, "designed but not implemented in this version (D21)" (`:969-973`) - §2's departure.
- **D22.** Session tickets are advertised where a profile says so (`sessionTicket`, `BrowserProfiles.h:931`), and
  nothing is resumed: every client context sets `SSL_SESS_CACHE_OFF` (`CryptoBase.h:711`, `:784`).
- **D23.** No GREASE value, no ALPS and no ECH is sent, and `delegated_credentials` is never emulated: each built-in
  profile's deviation list says so (`BuiltinProfileDocuments.h:89-91`, `:302-304`, `:513-514`, `:724`), and the
  fidelity report renders them as deviations (`FidelityReport.h:1237-1242`).

## 7. The whole suite, Linux a64, four cells

At HEAD `cf53e29`, with `src/` clean, each cell built whole incrementally at `-j1` and run by `utf_runlog.py --run`,
judged by `s83-verdict2.py`, whose control passes this run's clang debug capture and names each of six injected
defects (`verdict2-control.txt`). The expected modules are the 69 `utf_*` directories but `utf_baselib_plugin`. The
suite ran from 10:29 to 13:42 on 2026-12-25; each build log holds no `warning:`, no `error:` and no make failure.

| Cell | Build | Verdict | Cases | Skips |
|---|---|---|---|---|
| clang debug | rc=0, no warning or error | PASS, 69 of 69 | 1331 | 35, each a manual guard |
| gcc debug | rc=0, no warning or error | PASS, 69 of 69 | 1331 | 35, each a manual guard |
| clang release | rc=0, no warning or error | PASS, 69 of 69 | 1331 | 35, each a manual guard |
| gcc release | rc=0, no warning or error | PASS, 69 of 69 | 1331 | 35, each a manual guard |

- **The 1331 against tier 1's 1341** are ten cases this platform does not register: nine `utf_baselib` cases under
  `#if defined( _WIN32 )`, and `BaseLib_StringUtilsFromUtfTests` under `BL_DEVENV_VERSION < 6`. No case is
  registered which tier 1 lacks (`case-count-reconciliation.txt`), and each of the four cells registers the same ten
  fewer (`case-count-<cell>.txt`). The 35 skips are the same in every cell.
- **A failed module's kept output** is copied after each cell's run into `suite/tier3-failed-<cell>/`, with each
  file's own date in its `README.txt`. Each cell's holds `utf_baselib_jni`'s log of this run. gcc debug's also holds a
  `utf_baselib.log` of 2026-12-22, from an earlier run in that tree: this run's `utf_baselib` exited 0, 189 of 189.
- **`utf_baselib_jni` exits 200** in every cell after its eleven cases pass, this host's recorded property; the
  verdict notes it only when nothing else is wrong with the module.

**ThreadSanitizer** (design §8.3, "at least once per phase"; RC1-1, run by the maintainer's decision of 2026-12-25).
One pass by B6's procedure, on 2026-12-25 at `cf53e29` (`tsan/`): clang2010 debug with `BL_CLANG_ENABLE_RA_TSAN=1`,
in a clang debug tree holding no other build, `TSAN_OPTIONS` set explicitly. It covered 41 modules: the positive
control `utf_baselib_basictask`; CS-18's `utf_baselib_utils` and `utf_baselib_http`; every client module,
`httpclient` to `…13`, `h2client` to `…15`, `h2core`, `h2core2`, `h2profiles` to `…5`, `apps3` and `apps4`; and the
core module `http2`, which holds the plan's TLS stream and shaped-context cases. All 581 cases passed, each module
built instrumented.
- **The control** reported its one known race, its frames at `TestBaselibBasicTask.h:127`, so the tree was
  instrumented and the sanitizer fired.
- **38 modules** reported nothing.
- **Two reported races,** both in logging code of 2017 and neither in the plan's code:
  - **T1, `utf_baselib_http`,** eight reports of one pair. The test harness forwards a server thread's log line into
    Boost.Test's log (`UtfMain.h:116`, from `TcpBaseTasks.h:2126`), while the test's own thread runs a Boost.Test
    assertion (`TestHttpServer.h:2971`). Boost.Test is not thread-safe.
  - **T2, `utf_baselib_apps4`,** one report. `Channel::isEnabled( )` reads the line logger without the logging lock
    (`Logging.h:498`), while a `LineLoggerPusher` going out of scope swaps it under the lock
    (`TestHttpClientCommandTcp.h:113` at `cf53e29`). The reader is a pool thread logging a trace line as it releases
    the connection pool, after the command has returned.
  - **Both are CS-20's,** the next change-set, by the maintainer's decision of 2026-12-25: T2's fix in core and T1's
    in the harness, together, gated on the whole suite with a ThreadSanitizer red and green.
  - *Fixed 2026-12-25, in CS-20's commit* (`issues/cs20-logging-thread-safety-design.md`). Each of its three reds
    reported in 50 of 50 runs at the parent and in none of 50 with the fix. This pass, re-run on the change, was
    clean but for its control, `utf_baselib_http` and `utf_baselib_apps4` among its 41 modules.

## 8. What the design owes back

- **The D15 verdict** is recorded: D15's row ("Settled 2026-09-19 by S2.5: Beast stays") and §5.5.
- **The S7.1 spike's results** are recorded in §6.3, from L7-B's record.
- **The `h2core` split** was not, and this unit records it in the design's §8.1: S3.1's probe needed none, at
  25.9 MB at clang debug, and L7-D created `utf_baselib_h2core2` (`47c110a`, 2026-09-30) when `h2core` passed the
  40 MB target. The same line says that §8.1's four modules are now numbered families, 35 in all.

## 9. Owed

By the maintainer's decisions of 2026-12-25:
- ~~**CS-20,** the next change-set: T1 and T2 (§7).~~ *Landed 2026-12-25 (§7).*
- ~~**The fingerprint against an echo endpoint,** the second half of design §8.4's procedures: written in
  `issues/http2-manual-interop-procedure.md`, and owed to the maintainer's own run, since it sends a request to a third
  party.~~ *Run by the maintainer on 2026-12-27: no finding (the procedure's §5.1).*

By host, the plans' own owed state, unchanged by this record:
- **Windows:** every section of `issues/windows-matrix-handoff.md` not yet run, S8.2's U1 to U4 among them.
- **The 1.1.1w flavor:** each entry of `issues/openssl-1x-flavor-deferral.md`.
- **x86-64 Linux:** deferred by the maintainer.

## 10. The one code change: the body written byte for byte

By the maintainer's decision of 2026-12-25, after the interop's first run, bl-tool's `httpclient request` writes the
body exactly as it was received (`writeBody( )`).
- **It also checks the write.** A write to `--out` which fails fails the command (`flushAndCheck( )`), and so does a
  write to standard output (the review's P1, taken under `AGENTS.md` v2.18; it reverses if the maintainer keeps
  standard output as the old command left it).
- **Standard output still carries the command's own lines,** its banner and its status line, before the body, since
  bl-tool logs there. By the maintainer's decision of 2026-12-25 it stays so: only `--out` holds the body alone.
- **`HttpClient.h` no longer includes `HttpRequest.h`,** which it took only for the old command's routine.
- **The cases.** Five expectations of `utf_baselib_apps3` and three of `utf_baselib_apps4` lose the newline the old
  copy added. `HttpClient_BodyIsWrittenByteForByteTests` pins both outputs and the failed write to standard output.
- **No whole-suite gate,** since it changes no library code.

Validated at `cf53e29` plus the change, after the review's second round (`logs/l8/s8-3/code/`):
- **gcc release,** with no warning: bl-tool, and both modules at 6 of 6 and 8 of 8 (`g3/`).
- **The controls, at clang debug** (`red3/summary.txt`). Each red is deterministic, so each runs once:
  - with S8.2's two calls and the include put back, 4 of `apps4`'s 8 cases fail, the new one among them, and 5 of
    `apps3`'s 6;
  - with the check of standard output removed, the new case fails, and it alone;
  - the green passes 8 of 8 and 6 of 6.
- **bl-tool at clang debug,** with no warning (`c3/`).
- **50 of 50 runs** of each module's clang debug binary, the green's (`runs50-3/summary.txt`, whose first lines name
  the binaries and the command).
- **The new case at `--log_level=success` and `all`** passes (`verbose-levels.txt`), now that the capture holds the
  command's run alone.
- **Tier 1:** before its refresh, the change's own violations; after, none (`tier1-before-2.txt`,
  `tier1-after-2.txt`).
- **The sizes** (`sizes-2.txt`): `apps4` 48.81 MiB at a64 clang debug, about 56.1 to 61.0 on x86, and `apps3` 53.75,
  as before.
- **The interop's third run,** with `g3/`'s bl-tool: all six downloads equal the file served
  (`interop/runs-3-final.log`; a first try with the failed attempt's binary is kept as `runs-3-g2-binary.log`).

The first validation, before the review's second round, is `g1/`, `red/` and `runs50/`. The second attempt's first
try, `g2/` and `red2/`, did not compile `apps4`, and its 50 runs ran a stale binary, so they are kept marked void
(`runs50-2-VOID-stale-apps4-binary/`).
