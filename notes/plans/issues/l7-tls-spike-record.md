# L7-B — the TLS fidelity spike: what OpenSSL 3.5.4 sends, knob by knob and family by family

**Date:** 2026-12-21. **Status:** measured; lands with L7-B part 2, whose builder it measures.

- **What was measured:** OpenSSL 3.5.4 from the devenv7 dist (ub24, a64, clang 20.1 debug), built with CT and
  OCSP and without any certificate compressor. Every hello but the global client context's is the part 2
  builder's (`CryptoBase::createAsioSslClientContext( )`), on part 2's tree over `c8c9238`, captured with no peer through
  `AsioSslStreamWrapper::enableClientHelloCapture( )`, with the server name `example.com` and the ALPN offer
  `h2`, `http/1.1`. *Re-measured 2026-12-22 after the TLS isolation moved the builder to
  `httpclient/impersonation/TlsProfileContext.h`'s `create( )`: the same diagnostic, adapted only to the new names,
  gave 21 hellos whose `capture.py hello` summaries equal these field by field
  (`tls-impersonation-isolation-design.md` §6.3; `logs/l7/iso/step2/spike/`).*
- **Design:** `notes/plans/issues/l7-b-tls-spike-design.md` (agreed 2026-12-21), whose §7 gives this record's
  shape. "The note" below is that design; "§n" without a name is this record.
- **Evidence**, under `http2-l0-state/logs/l7/`:
  - `b2/steps/`: the unit cases of part 2, red against the old builder and green against the new one;
  - `b2/spike/`: the diagnostic which captured the hellos (an uncommitted module, deleted after its run, its
    source kept in `src/` and its restore proven in `git-before.txt` and `git-after.txt`), its `run.log`, the
    21 hellos it wrote (`hellos/`), `capture.py hello` on each (`capture-py/`), and the comparison (`report.md`,
    `report.json`);
  - part 1's `b/diag/` and `b/review/`, which the note cites as `run.log`, `run2.log` and `probe*.log`.
- **Labels:** MEASURED (a log and its line), VERIFIED (read at the source named), INFERRED (from what, said).

## 1. The knob table

Design §6.3's rows on 3.5.4. Every "yes" is MEASURED, each from its hello in `spike/run.log` (the line is given)
and pinned by a case of `utf_baselib_h2profiles` (`TestTlsClientHello.h` unless named).

| ClientHello element | The builder's call | 3.5.4 | Hello (`run.log`) | Pinned by | Conditions |
|---|---|---|---|---|---|
| TLS 1.2 suite order | `SSL_CTX_set_cipher_list`, after each name is probed alone | yes | `:39` | `ProfileSuiteOrderIsSent` | The signature algorithms must cover each suite's authentication: with RSA algorithms only, `c02b`, `c02c` and `cca9` are not sent (finding 3; `:40`) |
| TLS 1.3 suite order | `SSL_CTX_set_ciphersuites`, after the same probe | yes | `:39` | `ProfileSuiteOrderIsSent` | `1303,1301,1302` as named, where OpenSSL's default is `1302,1303,1301` |
| Groups | `SSL_CTX_set1_groups_list` | yes, `X25519MLKEM768` included | `:41`-`:44` | `ProfileGroupsAndKeySharesAreSent` | A name must be a member of `SSL_CTX_get0_implemented_groups( )` under its IANA name. Level 2 keeps some members out of the hello (`secp160r1`), and `brainpoolP256r1` is sent but only TLS 1.2 can use it (`:44`) |
| More than one key share | the `*` prefix of the same call, at most four | yes | `:42`, `:43` | `ProfileGroupsAndKeySharesAreSent` | With no mark, one share goes to the leftmost group which level 2 allows and TLS 1.3 can use: `0018` in `:44`. A fifth mark is refused, naming the group (`TestTlsClientContext.h`'s `GroupNamesMustResolve`) |
| Signature algorithms | `SSL_CTX_set1_sigalgs_list`, after each name is probed alone | yes; SHA-1 kept out by level 2 | `:45` | `ProfileSignatureAlgorithmsAreSent` | The profile's order is sent; the SHA-1 names it gives are not |
| ALPN | `setAlpnProtocolOffer( )`, per stream (L7-F's wiring) | yes | every hello | `CapturedFromRealHandshake` | — |
| `session_ticket` | clear `SSL_OP_NO_TICKET` | yes | `:46` | `ProfileExtensionSwitchesAreSent`, `ExtensionSwitchesSetTheirOptions` | The session cache stays off, so nothing is resumed (D22) |
| `status_request` | `SSL_CTX_set_tlsext_status_type( …, TLSEXT_STATUSTYPE_ocsp )` | yes | `:47` | as above | No status callback is installed: a stapled response is received and never evaluated. This is fidelity, not revocation checking |
| SCT request | `SSL_CTX_enable_ct( …, SSL_CT_VALIDATION_PERMISSIVE )` | yes | `:48` | as above | Sends `status_request` too, which OpenSSL asks for on each connection (finding 2) |
| Padding | set or clear `SSL_OP_TLSEXT_PADDING` | yes | `:50`, `:51`, `:52` | as above | Fires only for a hello of 256 to 511 bytes, which it pads to 512: the one-share hello goes from 265 bytes to 512. `SSL_OP_ALL`, which step 1 sets, includes the bit, and a profile's `false` clears it |
| `renegotiation_info`, not the `0x00ff` SCSV | OpenSSL's own, from 3.4.0 | yes | every hello | `ProfileSuiteOrderIsSent` | Sent unless the minimum version is TLS 1.3 |
| `encrypt_then_mac` (new in part 2) | set or clear `SSL_OP_NO_ENCRYPT_THEN_MAC` | yes | `:49` | both switch cases | Off by default, because no family sends it (§3) |

**The "no" rows**, as design §6.3 has them, with what was seen:

- **EC point formats.** There is no setter. Every hello here sends `0,1,2`, and every recording `0`. That moves
  JA3 and not JA4 (§3).
- **Certificate compression (27).** This build has no compressor (finding 9), so no hello carries it, and every
  family's recording does (§3). It is item 6 of `http-content-decoders-deferral.md`, and only if option A is
  chosen there.
- **GREASE.** None is sent. JA3 and JA4 drop it, so it moves neither.
- **Extension order.** OpenSSL's is fixed. Chrome's recording is marked `tls_permute_extensions: true`: Chrome
  shuffles per connection, so its JA3 differs from connection to connection and only JA4 is meaningful for it.
- **ALPS (17613) and ECH (65037).** Never sent; a decoy of either is possible and off (§4).
- **`delegated_credentials` (34) and `record_size_limit` (28).** Neither is in OpenSSL's table; 34 is never
  emulated (D23). Firefox sends both (§3).

**The 1.1.1w column** stays unprobed: no dist here carries it (`openssl-1x-flavor-deferral.md`).

## 2. The stock hellos

MEASURED (`run.log:33`, `:34`, `:38`; the type and length of each extension from `capture-py/`).

| Hello | Bytes | Extensions, type(length) | JA4 |
|---|---|---|---|
| The process global client context | 1515 | `65281(1) 0(16) 11(4) 10(18) 16(14) 22(0) 23(0) 13(54) 43(5) 45(2) 51(1258)` | `t13d1111h2_4cef7256b1b9_c3976d268853` |
| A builder context from a default-constructed profile | 1511 | the same without `22` | `t13d1110h2_4cef7256b1b9_2799c81099c1` |
| A builder context from the module's test profile | 1499 | the same, with the test profile's five suites | `t13d0510h2_1f640057409a_2799c81099c1` |

- The two stock contexts offer the same eleven suites
  (`1302,1303,1301,c02c,c030,c02b,c02f,00a3,009f,00a2,009e`). They also offer the same groups,
  `11ec,001d,0017,001e,0018,0019,0100,0101`, with shares for `11ec` and `001d`, and OpenSSL's 26 algorithms.
  They differ only in `encrypt_then_mac`, which a profile no longer sends.
- JA3 hashes, in the table's order: `c194fe8cddca83a86ca7b4449a1c52f5`, `d56e98e4565cb5ecf3c2c177e7fd024e` and
  `c54ee62e26158e343e221bd85ef854f7`. The JA3 strings are in `capture-py/`.
- The test profile's hello is what the note predicted in its §3.7 from part 1: 1499 bytes and that JA4. S3.6's
  pinned figure, 1503 bytes, was the same hello with `encrypt_then_mac`, and is now history.

## 2b. The cross-check against `capture.py`

`.venv/bin/python scripts/impersonation/capture.py hello <file>` ran on each of the 21 hellos (L7-A's tool,
merged at `0219b6b`): both stock hellos, the fifteen knob cases and the four families. For every one, its length,
JA3 string, JA3 hash and JA4 are **equal** to `TlsClientHello.h`'s for the same file (MEASURED, `spike/report.md`,
"All equal: True"). The two parsers are separate code, one C++ and one Python, so each checks the other.

## 3. The families

Each family's ground truth is its curl-impersonate recording at **v2.4.2 (`71b5a036`)**, the newest full one, as
D-L7-1's refinement (a) chose. Ours is the hello of a profile derived from that recording, built by the part 2
builder. A recording holds the hello as data, not bytes: each browser's JA3 and JA4 below were computed from the
recorded fields by `capture.py`'s own `ja3_string( )` and `ja4( )`, and its extension set read from the file
(`l7/b2-spike.py`). Its size is not recorded.

The derivation names each code point by its IANA name. A code point the linked OpenSSL cannot name, or the
builder refuses, is left out and becomes a deviation. A recorded repeat is named once, because the builder
refuses a repeat and OpenSSL drops one.

**The grades are L7-E's to assign.** By Decision 2 (A), Chrome and Edge are `Approximate` in L7 on this build, as
design §6.3 has Firefox and Safari. The deviations below are what L7-E records.

### Chrome 150 — `tests/signatures/chrome_150.0.7871.127_macOS.yaml`

- **Provenance:** Chrome 150.0.7871.127 on macOS, as the file states it; sha256
  `fdbacde62ad8139a38a539d2cfb0f538bca92759794b8831f92a7e91dc220e0a`.
- **JA4:** the browser `t13d1516h2_8daaf6152771_806a8c22fdea`, ours `t13d1513h2_8daaf6152771_814117079121`
  (`run.log:56`, 1498 bytes).
  - The suite section is **equal**: the same fifteen suites, in the same order.
  - The prefix and the extension section differ by the three missing extensions only. The signature algorithms
    are equal, Chrome 150's ML-DSA `0904,0905,0906` included, which 3.5.4 resolves and sends.
- **JA3:** the browser `f406645ae0104658178af61e3bae9152` for this recording's order, ours
  `a0d2fdcd072976438ce3cad779eba20f`. It cannot match: Chrome shuffles, and the point formats differ.
- **Extension set, both ways.** Ours has no surplus. Missing are 27 (`compress_certificate`: no compressor on this
  build), 17613 (ALPS: none in 3.5.4, a decoy possible and off) and 65037 (ECH: none in 3.5.4, a decoy possible
  and off).
- **Equal:** the groups `11ec,001d,0017,0018`, the shares `11ec,001d`, ALPN, the versions `0304,0303`,
  `status_request`, SCT, `session_ticket` and `extended_master_secret`.
- **Deviations for L7-E:** the three missing extensions; the point formats `0,1,2` for `0`; OpenSSL's fixed
  extension order for Chrome's shuffle; no GREASE.

### Edge — Chrome 150's recording, with Edge's brand headers

- **Provenance:** the same file as Chrome. Edge's own newest recording, `edge_120.0.2210.61_linux.yaml`, is
  thirty Chromium releases older, so refinement (a) takes Edge from Chrome 150 with Edge's brand headers, which
  are the HTTP layer's (L7-E).
- **Below the headers, Edge is Chrome:** our hello is the same, `t13d1513h2_8daaf6152771_814117079121`
  (`run.log:57`), and so are its diff and deviations. That Edge's TLS is Chrome's is design §6.3's ("Edge is
  identical below the header layer") and refinement (a)'s choice; no Edge 150 hello was measured.

### Firefox 144 — `tests/signatures/firefox_144.0.0_linux.yaml`

- **Provenance:** Firefox 144.0.0, on **macOS** as the file states it despite its name, and as refinement (a)
  records; sha256 `284a6d888819a317a3602d37d05111ad00c5bb960ca7aae801630a8fccc9c8b0`.
- **JA4:** the browser `t13d1717h2_5b57614c22b0_3cbfd9057e0d`, ours `t13d1713h2_5b57614c22b0_6427e7c4fb54`
  (`run.log:58`, 1573 bytes).
  - The suite section is **equal**: seventeen suites, in Firefox's order.
  - The extension section differs by the four missing extensions, and by Firefox's two trailing SHA-1
    algorithms, `0203` and `0201`, which level 2 keeps out (D4).
- **JA3:** the browser `6f7889b9fb1a62a9577e685c1fcfa919`, ours `12e5d3ffda53f92fdc5259dd986737c1`. Firefox does
  not shuffle, so the order is a real difference here, as are the point formats.
- **Extension set, both ways.** No surplus. Missing are 27, 28 (`record_size_limit`), 34 (`delegated_credentials`,
  never emulated, D23) and 65037 (ECH). Firefox's `delegated_credentials` names its own algorithms
  `0403,0503,0603,0203`, which ours does not have to match since it is not sent.
- **Equal:** the seven groups, including `ffdhe2048` and `ffdhe3072`; **three** key shares, `11ec,001d,0017`; ALPN;
  the versions; `status_request`, SCT, `session_ticket` and `extended_master_secret`.
- **Deviations for L7-E:** the four missing extensions; the two SHA-1 algorithms not sent; the point formats; the
  extension order.

### Safari 26.0.1 — `tests/signatures/safari_26.0.1_macOS.yaml`

- **Provenance:** Safari 26.0.1 on macOS, as the file states it; sha256
  `c4cefebbba0487030826bdd53c7825ee0cefcc21ea9983d5f7fc966fc7c855d1`.
- **JA4:** the browser `t13d2013h2_a09f3c656075_7f0f34a4126d`, ours `t13d1712h2_5b57614c22b0_363650bf9bb3`
  (`run.log:59`, 1494 bytes).
  - The suite section differs by the three 3DES suites the recording ends with, `c008`, `c012` and `000a`. This
    build compiles them out, so the profile cannot name them and the builder refuses them by name. Rebuilding
    OpenSSL to offer them is not proposed (design §6.3).
  - The extension section differs by 27, by the second `rsa_pss_rsae_sha384` (`0805`) the recording lists, which
    the profile names once, and by `0201` (SHA-1), which level 2 keeps out.
- **JA3:** the browser `ecdf4f49dd59effc439639da29186671`, ours `88dc407c6f055c111f4cc0b541ec7d39`.
- **Extension set, both ways.** No surplus; missing is 27 only. The recording carries no `session_ticket`, so the
  profile asks for none, and ours sends none.
- **Equal:** the groups `11ec,001d,0017,0018,0019`, the shares `11ec,001d`, ALPN, the versions,
  `status_request`, SCT and `extended_master_secret`.
- **Deviations for L7-E:** 27; the three 3DES suites; the repeated `0805`; `0201` not sent; the point formats; the
  extension order; no GREASE.

## 4. The decoy check

Done in part 1 and MEASURED there (the note's §5; `b/diag/run.log:564-608`, `sserver-3.0.13-trace.log:317-617`,
`pyserver-3.0.13*.log`); restated here.

- `SSL_CTX_add_custom_ext` accepts ECH (65037), both ALPS code points (17613, 17513) and GREASE on 3.5.4. A decoy
  always goes before OpenSSL's own extensions, which matters to JA3 only: JA4 sorts the types. With ECH and ALPS
  together, JA4 counts 15 extensions instead of 13.
- Against this host's servers only — baselib's 3.5.4 server context over a BIO pair, OpenSSL 3.0.13's `s_server`
  and Python 3.12's `ssl` over loopback — every handshake completed with ALPN `h2`, and no decoy was echoed.
- **The limit:** none of those servers implements ECH or ALPS, so the check shows only that such servers ignore
  the decoys, as RFC 8446 §4.2 requires. An ECH- or ALPS-capable server needs public interop, a separate
  approved step (D-L7-4).
- **No decoy buys a JA4 match on this build:** every family's set also has 27, which needs a compressor. So no
  decoy is carried, as D-L7-4 took it.

## 5. What the design did not predict

Part 1's findings are the note's §1: padding is on in every library context; SCTs request stapling too; the
signature algorithms decide the TLS 1.2 suites; a key share is the `*` prefix; plain names select pseudo-lists,
aliases and Suite B; OpenSSL's refusals name nothing; SHA-1 resolves and is filtered; custom extensions go first;
27 cannot be sent here. Part 2 adds what the recordings showed:

- **Chrome 150 offers ML-DSA signature algorithms**, `0904` to `0906`, ahead of the classical ones. 3.5.4 resolves
  and sends all three, so Chrome's algorithm list is matched exactly.
- **Firefox 144 sends three key shares**, `secp256r1` as the third, which the four-mark limit allows.
- **Every family sends 27**, and Firefox and Safari as well as Chrome (design §6.3 named it for Chrome only).
  Firefox also sends ECH. So no family's extension set can be matched on this build.
- **Safari lists `rsa_pss_rsae_sha384` twice.**
- **`firefox_144.0.0_linux.yaml` is a macOS recording**, as the file's own `os` field says.

## 6. What was not measured, and why

- **OpenSSL 1.1.1w:** no dist here carries it (`openssl-1x-flavor-deferral.md`).
- **Public endpoints**, and so whether any real server or detector treats our hellos differently from the
  browsers'. That is public interop, outside the spike.
- **ECH- and ALPS-capable servers:** the decoy check's limit (§4).
- **Windows:** the hellos are OpenSSL's on any platform, but none was captured there. The Windows matrix builds
  and runs the module that pins them.
- **The browsers' hello sizes:** a recording holds data, not bytes.

## The recordings' notice

The values in §3 — code points, extension types and their order — are copied from curl-impersonate's recordings
(`https://github.com/lexiforest/curl-impersonate`, v2.4.2, `tests/signatures/`). They come under its licence:

> MIT License
>
> Copyright (c) 2026 curl_cffi developers
>
> Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
> documentation files (the "Software"), to deal in the Software without restriction, including without
> limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the
> Software, and to permit persons to whom the Software is furnished to do so, subject to the following
> conditions:
>
> The above copyright notice and this permission notice shall be included in all copies or substantial portions
> of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO
> THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
> AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
> CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
> IN THE SOFTWARE.

## Corrections

None yet. A correction is dated at the claim it corrects, and the original stays legible.
