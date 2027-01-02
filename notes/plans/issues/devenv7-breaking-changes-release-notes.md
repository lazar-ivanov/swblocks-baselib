# devenv7 Breaking Changes — Release Note Material

Collected behavioural and source-compatibility changes on `lazari2` that a consumer of this library
must be told about. This is the staged material for whatever release vehicle is used; it is not
itself a shipped document.

Tracked as R-20 / S-E in `notes/plans/issues/pr-review-opus5-residual-findings-plan.md`, and carried
forward from the "Still open — Release notes" row of
`notes/plans/issues/pr-review-gpt56sol-f01-f18-status.md`.

Each entry states what changed, who is affected, and how the break presents — a compile error, a
runtime behaviour change, or a data/interop change. That last distinction is the one that matters
most to a reader deciding whether they are exposed.

---

## 1. Public and private key PEM formats changed on OpenSSL 3 builds

**Presents as:** an interop / data change. Silent for readers, visible for writers.

`src/include/baselib/security/JsonSecuritySerializationImpl.h`

| | Before (OpenSSL 1.x) | After (OpenSSL 3.x) |
|---|---|---|
| Public key **write** | PKCS#1 — `-----BEGIN RSA PUBLIC KEY-----` | **SPKI** — `-----BEGIN PUBLIC KEY-----` (`:292`) |
| Private key **write** | PKCS#1 | **PKCS#8** (`:256`) |
| Private key encryption | 3DES-CBC | **AES-256-CBC** (`:259`) |

**Reading is compatible in both directions.** The public-key loader tries `PEM_read_bio_PUBKEY`
first and falls back to `PEM_read_bio_RSAPublicKey` (`:530`, `:553`), so keys written by an older
build still load. `PEM_read_bio_PrivateKey` already accepted PKCS#1, PKCS#8 and encrypted PKCS#8.

**Who is affected:** anyone whose tooling or peers parse the *written* form with something stricter
than OpenSSL — a PKCS#1-only parser will not read the new public keys. Keys already at rest are
unaffected.

**Key derivation and import checks (2026-09-05).** An encrypted private key export now derives its
key with 600 000 PBKDF2 iterations instead of OpenSSL's default of 2 048 (PBES2, AES-256-CBC,
HMAC-SHA256 on OpenSSL 1.1.0+); readers need no change, the count travels in the file, and an
export takes a fraction of a second longer. On import, every loader now refuses a key whose public
exponent is even or not larger than 2^16 (a `SecurityException`, on every OpenSSL version), and the
PEM private key loader runs the full key pair check (`EVP_PKEY_check`) on OpenSSL 3.x as it already
did on 1.1.1, so a key with corrupted or forged CRT parameters is refused rather than loaded.

See `notes/plans/issues/openssl3-pem-key-format-compatibility-plan.md`.

---

## 2. `ExecutionQueue::setNotifyCallback` gained a mandatory delivery-policy parameter

**Presents as:** a compile error. Deliberately.

`src/include/baselib/tasks/ExecutionQueue.h:124`

```cpp
virtual void setNotifyCallback(
    SAA_in  om::ObjPtr< om::Proxy >&&                   notifyCB,
    SAA_in  const ExecutionQueueNotify::NotifyDelivery  delivery,          // <-- new, mandatory
    SAA_in  const unsigned                              eventsMask = ExecutionQueueNotify::AllEvents
    ) = 0;
```

**The underlying behaviour change is the important part.** In earlier releases the execution queue
held an internal mutex across `onEvent()`, so callbacks for one queue were mutually exclusive and an
observer could be written as if it were single-threaded. That is no longer the default:

- `DeliveryConcurrent` — current default behaviour. Callbacks for one queue may run simultaneously on
  different threads. **The observer must be thread-safe.**
- `DeliverySerialized` — restores mutual exclusion, with the hazards documented on the enumeration
  (it does not order callbacks, does not cover `maxReadyOrExecuting()`, is not a drain barrier, and
  carries a thread-pool starvation risk).

The parameter is mandatory precisely so this cannot be inherited silently — every call site must
state which behaviour it wants.

**Who is affected:** every out-of-tree `ExecutionQueueNotify` implementor. In-repo observers were
audited and are safe.

See `notes/plans/issues/execution-queue-notification-delivery-breaking-change.md`.

---

## 3. Move assignment deleted on `ManifestT` and `PlatformIdentityT`

**Presents as:** a compile error.

- `src/include/baselib/loader/Manifest.h:101`
- `src/include/baselib/loader/Platform.h:90`

Both types have `const` members, which GCC 15 correctly refuses to assign to inside a template body.
The operators were deleted rather than the types redesigned.

**Who is affected:** downstream code that assigned to one of these types. No caller in this
repository does; both are used exclusively through `om::ObjPtr`, and the copy operations were already
deleted by `BL_DECLARE_OBJECT_IMPL_DEFAULT`.

The deferral record notes two things a reader should know: `PlatformIdentityT`'s move constructor
does not actually move (every member is `const`, so each `std::move` binds to a copy), and `ManifestT`
is only partly immutable. See `notes/plans/issues/residual-cxx-findings-deferral.md`, item 3.

---

## 4. JSON object hashes are process-local and must not be persisted

**Presents as:** no error at all — this is a constraint, not a change you can observe.

`src/include/baselib/data/DataModelObject.h:287-306`

`getObjectHash()` and `getObjectHashCanonical()` produce values that are **not stable across a change
of JSON backend** for any document containing non-ASCII text, or numbers whose shortest
representation differs between the two serializers. The canonical form is a project-specific stable
ordering and is **not** RFC 8785 / JCS.

A hash produced by these functions therefore must not be:

- persisted;
- used as a cache key across processes built differently;
- fed into a signature that another build has to reproduce —

unless the JSON backend is pinned for every participant.

**Who is affected:** anyone storing one of these digests. This is a known and accepted limitation
(F-11, `notes/plans/issues/medium-severity-findings-f11-f17-plan.md`); the deferral is correct
because no in-process consumer persists them, and **keeping that true is the obligation this note
creates.**

---

## 5. TLS peer verification semantics changed on Boost >= 1.89

**Presents as:** a runtime behaviour change. Silent - a handshake that used to succeed now fails.

`src/include/baselib/core/detail/AsioSslCompat.h:41` typedefs Asio's removed `rfc2818_verification`
to `host_name_verification`. These are **not the same implementation**:

| | `rfc2818_verification` (before) | `host_name_verification` (after) |
|---|---|---|
| Matching | RFC 2818, in Asio's own code | delegates to OpenSSL `X509_check_host()` |
| subjectAltName | partial | correct |
| CN when a SAN is present | consulted | **ignored**, per RFC 6125 |
| Embedded NUL in names | accepted | **rejected** |
| **IP addresses** | matched | matched, by Boost 1.89+ and by this library's own dispatch - see 5a |
| **Multi-label wildcards** | matched | **not matched** - see 5b |

The first three rows are a genuine security improvement and are the reason not to revert this.

### 5a. IP address literals - handled by this library on every Boost

**Correction (2026-09-05).** An earlier revision of this note, and the review finding it answered,
stated that `host_name_verification` cannot match IP address literals, so that a peer addressed by
IP had stopped verifying. That was wrong for every Boost version on which the typedef is active:
Boost 1.89 and later (verified against the 1.90 sources) recognize an address literal with
`ip::make_address` and call `::X509_check_ip_asc()` for it. No deployment was failing for that
reason.

What is true is that `src/include/baselib/crypto/TlsPeerVerification.h` now owns the dispatch: it
decides whether the peer name is an address literal through `::X509_check_ip_asc()` itself and uses
`::X509_check_host()` for everything else, so the matching rules are identical across devenv2-7
rather than a property of whichever Asio matcher a build picks up, and they are asserted directly by
`TestTlsPeerVerification.h` in `utf_baselib_http`. `AsioSslStreamWrapper.h` calls it in place of the
bound verifier.

Note for anyone reviewing that code: when the peer name is an address literal the IP result is
**final** and must not fall through to the DNS matcher. RFC 6125 section 6.4 is explicit that an
address literal is not a domain name, and falling through would let a certificate carrying
`DNS:10.11.12.13` authenticate the host at 10.11.12.13. There is a test for exactly that.

### 5b. Multi-label wildcard certificates - NOT fixed, by decision

`::X509_check_host()` permits a wildcard only as the complete leftmost label, per RFC 6125 section
6.4.3. Asio's own matcher was looser and accepted a wildcard in more than one label.

So a certificate whose SAN is `*.*.example.com` now matches **nothing**. This is not hypothetical -
the repository's own `certs/test-server-cert.pem` carries `DNS:*.*.mycompany.com`, and that SAN is
now dead; only its second SAN, `localhost`, is usable.

**This is deliberately not restored.** Multi-label wildcards are non-conformant, and accepting them
again would loosen name verification below what RFC 6125 allows - the opposite of what the switch to
`::X509_check_host()` bought. **A deployment using such a certificate needs a reissued certificate**
with either an explicit SAN per host or a single leftmost wildcard. Asserted by
`TlsPeerVerification_MultiLabelWildcardsDoNotMatch`.

### 5c. Partial wildcards - no longer matched, by decision

`::X509_check_host()` is now called with `X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS`, so a wildcard which
is only part of the leftmost label (`f*.example.com`) matches nothing; the whole-label form
(`*.example.com`) is unaffected. RFC 6125 tolerates the partial form, but the CA/Browser Forum
baseline requirements define a wildcard as a whole leftmost label and public CAs do not issue the
partial one, so only a privately issued certificate can be affected; such a certificate needs to be
reissued with a whole-label wildcard or an explicit SAN. Asserted by
`TlsPeerVerification_PartialWildcardsDoNotMatch`.

### 5d. Common name fallback - disabled, by decision (2026-09-05)

`::X509_check_host()` is now also called with `X509_CHECK_FLAG_NEVER_CHECK_SUBJECT`. Without it,
OpenSSL matches the peer name against the subject common name when the certificate carries no
dNSName subjectAltName at all (when a SAN is present the common name was already ignored, per
RFC 6125). The common name is untyped free text and was never a defined host identity; the
CA/Browser Forum baseline requirements have required a subjectAltName on every server certificate
since 2017 and browsers have ignored the common name since then. Boost's own matcher still falls
back to the common name, so this is stricter than the Asio behaviour on every version.

**Presents as:** a handshake failure against a server certificate which carries no subjectAltName.
Public CAs have not issued such certificates for years, so only a privately issued certificate can
be affected; it needs to be reissued with the host name as a dNSName SAN. Asserted by
`TlsPeerVerification_CommonNameIsNeverConsulted`.

---

## 6. TLS floor fixed at TLS 1.2, OpenSSL security level pinned to 2, legacy opt-in removed

**Presents as:** a compile error for callers of the removed API; a runtime behaviour change
(handshake failure, or server startup failure) for peers and certificates below the floor.

`src/include/baselib/crypto/CryptoBase.h`

| | Before | After |
|---|---|---|
| Minimum protocol | TLS 1.1 by default; TLS 1.0 via `isEnableTlsV10( true )` | **TLS 1.2**, on every supported OpenSSL, not configurable |
| OpenSSL security level (1.1.0+) | whatever the linked OpenSSL was compiled with (1 upstream) | **2**: RSA/DSA/DH >= 2048 bits, ECC >= 224 bits, no RC4, no SSL 3.0, no compression; no SHA-1 signatures on 3.x |
| `CryptoBase::isEnableTlsV10( bool )` | present | **removed** |
| `bl-messaging-broker`, `bl-messaging-http-gateway`, `bl-messaging-echo-server` | relaxed the floor to TLS 1.0 unconditionally at startup | no longer touch the policy |

Note for readers of the intermediate state of this branch: the `TlsMinimumVersion` enum and
`tlsMinimumVersion()` setter which briefly replaced `isEnableTlsV10()` are gone as well; while they
existed, the legacy values also dropped the security level to 0, which accepted MD5-signed and
sub-1024-bit certificates on every connection of the process.

**Who is affected:**

- code calling `isEnableTlsV10()` - delete the call;
- deployments whose peers cannot negotiate TLS 1.2 - the peer needs upgrading, there is no library
  option;
- deployments whose certificate chains carry keys below 2048 bits (or SHA-1 signatures on OpenSSL
  3.x) - clients fail chain verification at handshake; a **server** with such a certificate of its
  own fails at startup, in `createAsioSslServerContext`, because the level is applied before the
  key and certificate are loaded.

Asserted by `TestTlsProtocolPolicy.h` in `utf_baselib_http`. See
`notes/plans/issues/tls-legacy-protocol-opt-in-removal-decision.md`.

**Cipher suites (2026-09-05).** The TLS 1.2 cipher list is now AEAD-only: ephemeral ECDH or DH key
exchange with AES-GCM (`EECDH+AESGCM:EDH+AESGCM`, plus the explicit denials). The previous list
also admitted the AES-CBC suites with SHA-1, SHA-256 and SHA-384 HMACs, which a server could steer a
client to; those are gone. TLS 1.3 suites are unaffected (they are always AEAD and are left at the
OpenSSL default). **Presents as:** a handshake failure against a TLS 1.2 peer which offers no
AES-GCM suite. Asserted by `TlsProtocolPolicy_CipherSuitesAreAeadOnly`, which checks every suite
the contexts offer with `SSL_CIPHER_is_aead`.

**Server name indication (2026-09-05).** A client no longer sends the SNI extension when the host it
connects to is an IP address literal (RFC 6066 section 3 forbids a literal there and a strict server
may abort); peer verification of an IP-addressed server is unaffected, it uses the iPAddress SAN.

---

## 7. json-spirit backend now escapes control characters in strings

**Presents as:** an interop / data change, visible only in the serialized bytes.

`src/include/baselib/core/detail/JsonSpiritImpl.h`

On builds using json-spirit (devenv2-6, or `BL_USE_JSON_SPIRIT=1`), the raw UTF-8 output mode
introduced on this branch copied the control characters U+0000-U+001F into string literals verbatim,
which RFC 8259 forbids and which Boost.JSON (and every conformant parser) rejects. They are now
escaped: `\b \t \n \f \r` in their short forms and the others as six-character escapes with lowercase
hex digits, which is byte-identical to what the Boost.JSON backend emits. `master` escaped them too,
but with uppercase hex digits; the lowercase form was chosen so the two backends agree, and no
in-repo consumer compares or persists the text (item 4).

**Who is affected:** nobody negatively; a devenv2-6 node's messages containing such characters are
parseable again by a devenv7 peer. Asserted by `JsonSerializeEscapesControlCharacters` in
`utf_baselib_data`, on both backends.

---

## 8. Peer certificate verification now fails closed, against a bundled trust set only

**Presents as:** a runtime behaviour change. Silent until a client handshake fails.

`src/include/baselib/crypto/CryptoBase.h:633`, `:774-790`

`CryptoBase::allowUntrustedCertificates()` now defaults to **false**. On `master` it was `true`,
and because the "report it and let the user continue" half of that design was never implemented,
the practical effect was that peer certificate verification was disabled for every client
connection. It is now enforced: a client whose peer chain does not verify fails the handshake, and
`enhanceException` attaches the verification error.

What the chain is verified against is the important part. Trust anchors are **only** the roots
bundled in `TrustedRoots.h` plus whatever the application passes to `registerTrustedRoot()`; the
platform certificate store is **deliberately not consulted on any operating system** (the
`set_default_verify_paths` TODO at `CryptoBase.h:439-444`). The default bundled set is three roots
(VeriSign Class 3, VeriSign Class 3 G5, Entrust G2) and `initAdditionalCommonTrustedRoots()` opts in
four more (DigiCert Global, DigiCert High Assurance EV, GeoTrust Primary, and GeoTrust Global, which
expired in May 2022). Most public endpoints are therefore not trusted out of the box. Note also that
the security level 2 pinned by item 6 refuses the 1024-bit VeriSign Class 3 root as a chain anchor
(`X509_V_ERR_CA_KEY_TOO_SMALL`), so on OpenSSL 1.1.0+ the effective default set is the two 2048-bit
roots; see the trust-store paragraph of the TLS decision record.

**Who is affected:** every client of this library that connects to an endpoint whose issuing root is
not in that set. It connected on `master`; it fails now.

**What to do:** register the issuing root explicitly with `registerTrustedRoot()` (or install a
replacement set through `initGlobalTrustedRootsCallback()`). Do it before anything uses crypto: the
client context gets its roots once, when the first hash, key or use of TLS in the process initializes
crypto, and a root which comes later is not used and not reported. Do **not** reach for
`allowUntrustedCertificates( true )`: it is process-global and disables chain verification for every
connection, which recreates exactly the state this change removed. Server contexts request no client
certificate, so servers are unaffected. The test suites register `certs/test-root-ca.pem` through
`UtfMain.h`; those fixtures were reissued to 2054 so this default does not turn into a test cliff.

See B6 in `notes/plans/issues/pr-review-residual-cxx-findings-plan.md`.

---

## 9. Serialized JSON text differs between the two backends: key order and double formatting

**Presents as:** an interop / data change, visible only to a consumer that byte-compares, hashes or
stores the serialized text. Every document parses identically on both backends.

`src/include/baselib/core/detail/BoostJsonImpl.h`, `JsonSpiritImpl.h`

| | json-spirit (devenv2-6) | Boost.JSON (devenv7) |
|---|---|---|
| Object key order | sorted (`std::map`) | **insertion order**: declared-property order for data model objects, unmapped properties appended |
| Double text | `setprecision( 17 )` | shortest round-trip form, e.g. `1.5E0` |
| Pretty print | `{\n}`, `"key" : v` | `{}`, `"key": v` |

Canonicalization (`getObjectHashCanonical`, `saveToString( …, canonicalize = true )`) sorts keys
bytewise on both backends but does not normalize number text, so it removes the first difference
only. This is the concrete reason behind item 4: a hash or a byte comparison of the text is only
meaningful between processes built with the same backend.

**Double values, not only their text (2026-09-05).** The Boost.JSON backend parses a double as the
correctly rounded value of its literal (`number_precision::precise`, set explicitly; Boost's default
mode can be one ULP off for literals with more than 17 significant digits, and then a document
passed through unchanged would re-serialize to a different literal). The json-spirit backend uses
Spirit.Classic's floating point accumulation and can be a few ULPs off for such literals; a consumer
which needs the exact value of a long literal on devenv2-6 has to carry it as a string. And a double
which is not finite is now refused with a `JsonException` at serialization on both backends: JSON has
no representation for it, json-spirit used to write the text `inf`/`nan` (invalid JSON) and
Boost.JSON an out-of-range literal or `null`. Such a value can only arise in memory or from a literal
which overflowed on parse (`1e400`). Asserted by `JsonParseDoublesAreCorrectlyRounded` and
`JsonSerializeRejectsNonFiniteDoubles`.

**Who is affected:** anyone comparing serialized documents textually, or persisting the text as a
canonical form. No consumer in this repository does either (traced in the review's §7.1).

---

## 10. Header expectations for consumers who compile with their own flags

**Presents as:** two compile-time changes in public headers, one a fix and one a new diagnostic.

**`BL_DEVENV_VERSION` is no longer required by any public header.** `NetUtils.h` (resolver results
API) and `OpenSSLTypes.h` (the Windows `_InterlockedExchangeAdd` shim) used to select their branch
with a bare `BL_DEVENV_VERSION >= 4`, a macro only the project makefiles define; a consumer building
without it took the legacy branch and, on Boost 1.66+, `getCanonicalHostName` did not compile. Both
now key on `BOOST_VERSION` / `OPENSSL_VERSION_NUMBER`, the same rule the `fs::copy` shim already
followed. Presents as: a compile error that goes away.

**`UuidBoostImports.h` now enforces its include-order requirement.** Boost 1.86+ aligns
`boost::uuids::uuid` to 8 bytes; the header defines `BOOST_UUID_DISABLE_ALIGNMENT` (now
unconditionally) to keep alignment 1, because `uuid_t` members sit inside the 72-byte `CommandBlock`
wire frame of the blob transfer protocol and would otherwise grow it to 80 bytes and desynchronize
the stream. The macro only takes effect if it is defined before the *first* inclusion of
`<boost/uuid/uuid.hpp>` in a translation unit, so a consumer whose own code included that Boost
header before any baselib header was silently compiling a differently laid out `uuid_t`. That is now
a build error (`#error`), and a `static_assert` pins the alignment where the type is defined.

**Who is affected:** consumers whose translation units include `<boost/uuid/uuid.hpp>` (or
`<boost/uuid.hpp>`) before the first baselib header. Fix: include the baselib headers first, or
define `BOOST_UUID_DISABLE_ALIGNMENT` globally in the build. A build that fails here was already
producing mismatched object layouts.

---

## 11. Whole-library C++ review (2026-09): six user-visible changes

**Source:** `notes/reviews/major/update_2026/whole-library-cxx-review-fable51.md`, implemented in
stages 3-10 on 2026-09-06/07. Everything else in that review is an internal correctness or
robustness fix with no observable contract change; these six are the ones a consumer must be told
about.

### 11.1 Authorization template variables are escaped by default (S-2)

**Presents as:** a data / interop change on the wire between the broker and its authorization
service. Silent unless a token carries a reserved character.

`security/AuthorizationServiceRest.h`, `core/StringTemplateResolver.h`,
`data/models/ServicesConfig.h`

The token text substituted into `urlPathTemplate` and `requestTemplate` used to be spliced in
verbatim, so a token containing `"`, `,` or `}` could add or override fields in the JSON body the
broker sends under its own TLS identity, and one containing a space, `?`, `#` or `/../` could
change the request line. `resolve()` now takes an optional escaper callback, and the REST
authorization service supplies one: **percent-encoding for the URL path template and JSON escaping
for the JSON body.** Tokens containing CR, LF or NUL are rejected up front with a
`SecurityException` instead of being sent.

**Who is affected:** deployments whose authorization tokens contain characters outside the
unreserved URI set, *and* whose authorization service was (knowingly or not) relying on receiving
them raw. The service now receives `%2F` where it used to receive `/`.

**Opt-out:** the new `escapeTemplateVariables` boolean on `AuthorizationServiceRestConfig`. It
defaults to **true** (escape) and, when the property is absent from the configuration, escaping is
on — an existing configuration file gets the new behaviour. Set it to `false` to restore the old
byte-for-byte substitution.

**Amendment (2026-09-08): the body escaper now covers every content type, and an unescapable
content type is refused at startup.**

The first implementation installed the body escaper only when the configured `contentType`
contained `json`, so a deployment posting `application/x-www-form-urlencoded` or `application/xml`
had its request line escaped and its **body left raw** — the very asymmetry S-2 exists to close.
Three escapers are now selected by content type: JSON, `str::uriEncode` for
`x-www-form-urlencoded`, and `&`/`<`/`>`/`"`/`'` entity escaping for `xml`.

**Who is additionally affected:** a deployment whose `contentType` is none of those three *and*
which leaves `escapeTemplateVariables` at its default now **fails to construct the authorization
service**, with an `ArgumentException` naming the content type and both remedies. This is
deliberate — the alternative is client-controlled bytes reaching a structured body unencoded — and
it fails at startup rather than at the first authorization request. Set `escapeTemplateVariables`
to `false` to accept the old behaviour for such a content type.

### 11.2 HTTP server connection timeouts and a connection cap are now on by default (N-2, M-8)

**Presents as:** a runtime behaviour change. Connections that used to be held open forever are now
closed.

`httpserver/HttpServer.h`, `tasks/TcpBaseTasks.h`, `tasks/TcpSslBaseTasks.h`,
`messaging/AsyncExecutorWrapperBlocks.h`

| | Before | After |
|---|---|---|
| Receive / send inactivity (HTTP server) | none | **60 s** (`DEFAULT_CONNECTION_TIMEOUT_IN_SECONDS`), settable with `setConnectionTimeout` |
| TLS handshake and TLS shutdown (every TLS server) | none | **60 s** |
| Concurrent connections (every TCP server) | unbounded | derived cap, ceiling **4096** (`MAX_CONNECTIONS_CEILING`) |
| Outstanding allocated blocks (blob server) | unbounded | capped; over the cap the peer is answered `no_buffer_space` |

The connection cap is `min( 4096, soft descriptor limit / 2, 0.8 × physical RAM / per-connection
footprint )`; the effective value is logged once at startup. An explicitly configured value wins,
and **0 means unbounded**, which restores the old behaviour exactly. The blob server deliberately
has **no** idle timer: auto-push connections are legitimately idle up to their 30 s heartbeat.

**Who is affected:** clients that keep an HTTP connection open with no traffic for more than a
minute, servers fronting more than 4096 concurrent connections, and any deployment that sized its
host for unbounded blob-server buffering. The two new helpers behind the derived cap,
`os::getPhysicalMemorySize()` and `os::getFileDescriptorSoftLimit()`, are tested on UNIX only; on
Windows the descriptor term reports "not applicable" and the cap falls back to the RAM term and the
ceiling (`notes/plans/issues/windows-only-residual-findings-deferral.md`, item 14).

### 11.3 Request header names are normalized to lower case (N-4)

**Presents as:** a source / behaviour change for anyone reading `headers()` off a parsed request.

`httpserver/detail/ParserHelpers.h`

The server-side request parser now lower-cases every header name before storing it, so
`headers().at( "Host" )` no longer finds the entry — use `"host"`. HTTP header names are
case-insensitive by RFC, and the map was previously keyed by whatever case the client happened to
send, which meant a lookup could succeed or fail depending on the client. The parser also now
rejects whitespace before the colon, allows empty values, and caps the request URI at 8192 bytes;
a request carrying `Transfer-Encoding` is rejected (the server implements `Content-Length` framing
only).

**Who is affected:** in-tree, `HttpServerHelpers.h` and two tests were updated. Any consumer
indexing the header map with a capitalized name gets a `std::out_of_range` (or an end iterator) at
runtime; there is no compile error. Fix: lower-case the key.

### 11.4 Six `cpp::function` typedefs lost their `NOEXCEPT` specification (O-9)

**Presents as:** a compile-time change for a consumer that names one of these types explicitly.

`core/CPP.h` (×2), `core/ErrorHandling.h`, `core/ObjModel.h`, `tasks/TaskBase.h`,
`core/AsioSslStreamWrapper.h`, `core/AsyncOperation.h`

A `noexcept` specification inside a *type-id* is ill-formed in C++11 and C++14, and in C++17 it
becomes part of the function type — so the same header would have declared different types
depending on the language level the consumer compiles with. The specification was removed from all
six typedefs. The `noexcept` contract of those callbacks is unchanged; it is enforced where it
always was, by the `BL_NOEXCEPT_BEGIN` / `BL_NOEXCEPT_END` macros in the implementations.

**Who is affected:** a consumer that spelled one of these function types out by hand with
`noexcept` and assigned it across. Compile-proofed on every test module in this repository.

### 11.5 JOSE and JWT array-valued claims changed accessor type (T-10)

**Presents as:** a compile error.

`data/models/Jose.h`, `data/models/Jwt.h`, `data/DataModelObjectDefs.h`

RFC 7515/7517 define these as arrays, and the models declared them as single strings, so a
compliant document either failed to parse or silently kept one element:

| Property | Before | After |
|---|---|---|
| `x5c` (`x509CertificateChain`), `key_ops` (`keyOperations`), `crit` (`critical`) | `std::string` | `std::vector< std::string >` |
| `aud` (`audience`, four claim-set models) | `std::string` | `std::vector< std::string >` |
| `zip` | required | optional |

`aud` uses a new `BL_DM_DECLARE_STRING_OR_ARRAY_ALTERNATE_PROPERTY` macro: it accepts **either** a
single string or an array on the wire, and serializes back as a single string when the vector holds
exactly one element, so a document that used the scalar form round-trips unchanged. `x5c`,
`key_ops` and `crit` accept the array form only, which is what the RFCs specify.

**Who is affected:** any consumer calling those accessors. Fix: index the vector, or use
`.front()`.

### 11.6 HTTP status lines and error bodies (N-9)

**Presents as:** a wire change on error responses.

`http/Globals.h`, `httpserver/Response.h`, `httpserver/HttpServer.h`,
`rest/HttpServerBackendMessagingBridge.h`, `httpserver/ServerBackendProcessingImplDefault.h`,
`data/eh/ServerErrorHelpers.h`

- **Status lines are now truthful.** 429 and 504 gained their cases, and any other code is emitted
  numerically with a generic reason phrase for its class (`getStatusLine`, `genericReasonPhrase`).
  Previously every code without an explicit case was sent as `HTTP/1.0 500 Internal Server Error`
  while the JSON body and `Response::status()` carried the real value — status line, response
  status and body could disagree.
- **Backend failures no longer all report 400.** A processing failure now maps to 500, and a
  timeout to 504. (This is the HTTP server's own backend. The REST server behind the gateway follows in
  section 18.)
- **A status a remote backend supplies is validated** to 100..599 and replaced with 502 otherwise,
  instead of being `static_cast` through. (Since section 18: to 200..599, and the 502 has nothing of the
  backend's in it.)
- **HTTP error bodies are redacted.** `getRedactedServerErrorAsJson` blanks
  `exceptionFullDump`, `fileName`, `fileOpenMode`, `functionName`, `taskInfo`, `hostName`,
  `serviceName`, `endpointAddress`, `httpUrl`, `httpRedirectUrl`, `externalCommandOutput` and
  `parserFile` before the error leaves over HTTP. **The full detail is unchanged in the server
  logs.**
- `Response` now rejects a custom header whose name or value is malformed, or which would override
  `Content-Type`, `Content-Length`, `Transfer-Encoding` or `Connection`.

**Who is affected:** clients that parsed the reason phrase rather than the numeric code; anything
that scraped `exceptionFullDump` or the file/function fields out of an HTTP error body for
diagnostics — those consumers must read the server log instead. Deployments of an *internal*
trusted service that relied on the full dump over HTTP have no opt-out flag; say so if one is
requested.

**Amendment (2026-09-08): the redaction reaches the gateway, covers the message strings, and now
has an opt-out.**

N-9's redaction landed only in `httpserver/ServerBackendProcessingImplDefault.h`, so the two paths
which actually front an internet-facing deployment kept emitting the full dump:
`rest/RestUtils.h`'s `formatEhResponseSimpleJson` (the HTTP gateway's error response) and
`rest/BaseRestServerProcessingContext.h` (the error body a REST server behind the gateway produces,
which the gateway forwards verbatim). Both are redacted now. The gateway is the app the review named
as network-facing — `MessagingHttpGatewayApp.h` runs an `HttpSslServer`.

Two further changes to what redaction removes:

- **`exceptionMessage` and `properties.message` are redacted too.** `BL_MSG()` text in this library
  routinely carries file paths, endpoint addresses and internal identifiers. `exceptionMessage` is a
  required property of the model, so it is **replaced** by the friendly message the model already
  computes rather than emptied, and `properties.message` is cleared. An exception raised as *user
  friendly* is exempt: its text was written for the caller, and it is passed through unchanged.
- **`originalStackTrace` and `originalThreadName` are blanked**, together with the rest of the
  disclosing set. These are two of the eight new properties described in section 12 below.

**Opt-out - at the API level only, and deliberately so:**

- `rest::RestUtils::formatEhResponseSimpleJsonUnredacted( ... )` has the same signature as
  `formatEhResponseSimpleJson` and can be handed in wherever the eh-format callback is taken;
- `BaseRestServerProcessingContext::redactErrorResponses( false )` restores the full document for a
  REST server behind the gateway.

Both default to redacting. Use them only where the HTTP endpoint is reachable by trusted hosts only.

**Note what this does *not* give a deployment.** `bl-messaging-http-gateway` still selects the
redacted formatter unconditionally (`MessagingHttpGatewayApp.h:278-280`), so **a stock gateway
deployment cannot turn redaction off without a code change** - the paragraph above about "no opt-out
flag" therefore still holds for that app. Whether the gateway should expose a command-line switch
for it is an open product decision: adding one makes an information-disclosure setting operator
controlled, which is precisely what redaction is meant to prevent being accidental. Nothing here
depends on that decision; the API opt-out is what an embedder uses.

## 12. Server error documents carry eight more fields, and rehydrate more types (2026-09-08)

**Source:** items 2 and 3 of
`notes/reviews/major/update_2026/whole-library-cxx-test-enhancement-outstanding-issues-plan.md`.

**Presents as:** an additive wire change, plus two changes to what
`ServerErrorHelpers::createExceptionFromObject` produces.

`data/models/ErrorHandling.h`, `data/eh/ServerErrorHelpers.h`

- **Eight new optional properties** on `ExceptionProperties`: `hint`, `originalType`,
  `originalThreadName`, `originalStackTrace`, `serviceStatus`, `serviceStatusCategory`,
  `serviceStatusMessage` and `errorUuid`. They carry the `errinfo_*` tags of the same names, which
  post-dated the model and were being dropped in both directions. `errorUuid` travels as a string
  and is converted at the boundary; `originalStackTrace` is capped at 4 KiB by the serializer so one
  error cannot inflate a whole response. Every property is optional and unset properties are not
  emitted, so the change is compatible in both directions — an old peer ignores them, a new peer
  simply finds them absent.
- **Five more exception types survive the round trip:** `bl::BufferTooSmallException`,
  `bl::NotFoundException`, `bl::UserAuthenticationException`, `bl::NumberCoerceException` and
  `bl::PrintableWrapperException` had no arm in `createExceptionFromObject` and were all rehydrated
  as `bl::UnexpectedException`. **A client which catches on one of those five types starts matching
  where it used to fall through to a generic arm.** The fall-back to `UnexpectedException` is
  unchanged for a type name this process does not know.
- **An unknown error category no longer rejects the whole document.** `createExceptionFromObject`
  used to throw `ArgumentException "Unknown error category: '<name>'"` for any category other than
  `generic` and `system` — so a well-formed server error describing, say, a TLS failure (whose
  category name is `OpenSSL`) reached the peer as a deserialization error about an internal
  category. The name and the numeric value now survive as `errinfo_category_name` and
  `errinfo_system_code` data instead. The error **code** still cannot be rebuilt for such a
  category, because an `eh::error_category` is a process-local object; a `bl::SystemException` with
  an unresolvable category is rebuilt from `systemCode` and carries the real category name
  alongside.

**Who is affected:** a consumer which relied on `createExceptionFromObject` throwing for an unknown
category (it no longer does), or on one of the five types above arriving as
`bl::UnexpectedException`. Anything reading the JSON document itself is unaffected — the change is
purely additive there.

## 12a. Cancelling a `RetryableWrapperTask` now stops the retry loop (2026-09-08)

**Source:** item 1 (decision D1, the review's D-01) of
`notes/reviews/major/update_2026/whole-library-cxx-test-enhancement-outstanding-issues-plan.md`.

**Presents as:** a runtime behaviour change on a public task type. Silent - a cancelled task now
finishes early instead of continuing to work.

`tasks/TaskBase.h`

`requestCancel()` on a `bl::tasks::RetryableWrapperTask` used to be dropped on every swap of the
wrapped task. The forwarding `requestCancel()` reaches only the task which happens to be wrapped at
the instant of the call; each task the factory produces starts uncancelled, and the retry sleep
timer completes **without** an exception when it is cancelled, so the "did the wrapped task fail?"
guard never fired and a fresh work task was born uncancelled. A cancelled retryable task therefore
ran out its full `maxRetryCount` - it kept hammering the remote endpoint after the caller had given
up.

`RetryableWrapperTaskT` now holds a cancel latch of its own, checked under the same lock which
guards the swap. Once cancelled, no further work task is created no matter which task is wrapped.

**What a caller observes:** the task completes **failed**, promptly, carrying the work task's own
last error if it had one, and otherwise a `bl::SystemException` with
`asio::error::operation_aborted` marked `errinfo_is_expected( true )`. Previously it completed after
running `maxRetryCount` attempts with `( maxRetryCount - 1 )` sleeps of `retryTimeout` between them.

**Who is affected:** anything which cancels a retryable task and then relied on it continuing - no
such consumer exists in this repository - and anything which measured or waited on the old
duration. Neither `ForwarderTaskBase` nor `SimpleTimerTaskT` changed, so every other user of those
two is unaffected; the latch is entirely inside the retry wrapper, which is the only class that
knows the operation is the whole retry sequence rather than the task currently wrapped.

## 13. `bl::cmdline::BoolSwitchOrMultiStringOption` withdrawn (2026-09-08)

**Source:** item 4 (decision D8) of
`notes/reviews/major/update_2026/whole-library-cxx-test-enhancement-outstanding-issues-plan.md`;
full analysis in `notes/plans/issues/cmdline-boolswitch-or-multistring-option-deferral.md`.

**Presents as:** a source-compatibility break — a compile error, never a silent behaviour change.

`cmdline/Option.h`

```
typedef Option< std::vector< std::string >, detail::SwitchImpl< std::vector< std::string >, true > >  BoolSwitchOrMultiStringOption;
```

has been deleted. The typedef never worked: `SwitchImpl::decorateSemantic` applies `zero_tokens()`
last, so the option could not consume a token at all — `--flag` set `hasValue()` with an empty
vector, and `--flag a` failed the whole command line with
`bl::po::too_many_positional_options_error`, a message which does not mention `--flag`. What its
name promises is modelled in Boost.Program_options by `implicit_value`, not by `zero_tokens`.

**Who is affected:** any consumer naming the typedef. It had no instantiation anywhere in this
repository. Replace it with `bl::cmdline::BoolSwitch` for the flag, plus a separate
`bl::cmdline::MultiStringOption` for the values.

## 14. Smaller behaviour corrections (2026-09-08)

**Source:** item 7 of
`notes/reviews/major/update_2026/whole-library-cxx-test-enhancement-outstanding-issues-plan.md`.
Each of these was pinned as "current, not endorsed" by the test-enhancement work and is now fixed;
none is expected to affect a correct consumer, but each is an observable change.

| Where | Was | Is |
|---|---|---|
| `fs::safeDeletePathNothrow` | returned `true` even when the deletion threw and the path survived — the noexcept guard logged the escaping exception and control fell through to `return true` | returns the real result; the three in-tree callers already treat `false` as "log and continue" |
| `encoding::writeTextFile` | validated the encoding *after* `fopen( ..., "wb" )`, so an invalid or unsupported encoding truncated an existing file before throwing | validates first; a rejected call leaves the file untouched |
| `cpp::ScopeGuardT::operator=( ScopeGuardT&& )` | overwrote the target's callback without running it, silently dropping a cleanup the target was still holding | runs the target's callback first, the same rule the destructor implements; self-assignment is a no-op |
| `data::DataBlock::write( const std::string& )` and `write( const char* )` | wrote the 4-byte length prefix and the bytes as two capacity-checked writes, so a failure left a dangling prefix behind | checks `4 + size` once, before either write |
| `net::IcmpHeader::computeChecksum` | never zeroed the checksum field, so recomputing on a reused header produced a wrong value | zeroes the field first; a freshly built header is unaffected |
| `tasks::ExcludedPathsControlToken` | compared against `fs::normalize`d scanned paths while storing the caller's entries verbatim, so an un-normalised exclusion entry excluded nothing | normalises each entry in the constructor, with the same rule (and the same Windows lower-casing) as the lookup |
| `tasks::TimerTaskBaseT::resetTimer` | bound the timer to `ThreadPoolDefault::getDefault( ... )` and ignored the execution queue's local thread pool, which every other task honours | uses `getThreadPool( eq )`. **Every `ObservableBase` is a timer task**, so a consumer which sets a local thread pool on a queue will see its reactive pipelines' timers move onto that pool |
| `http` client charset decode | `g_charsetRegex`'s trailing `\b` captured a quoted charset (`charset="UTF-8"`) as `"UTF-8`, which matched no known charset and took the unsupported-charset arm | strips the quotes; a quoted charset now decodes, as RFC 7231 intends |
| `messaging::ProxyBrokerBackendProcessing` | did not override `isConnected()` and inherited the always-connected default, even once fully disconnected | delegates to its outgoing block channel, as the forwarding backend does. **A REST request to a proxy which has lost the actual backend now fails fast** instead of being admitted |
| `loader::ManifestFactoryT::read` | called `value.as_object()` with no precondition, so a manifest whose top-level value is not an object escaped as a raw JSON-backend exception | throws the user-friendly `bl::UnexpectedException` every other malformed-manifest path yields |
| `cmdline::CommandBase::removeOption` / `removeCommand` | erased the map entry by name but the vector entry by pointer identity, so removing a different object carrying a registered name desynchronised the two and tripped a `BL_ASSERT`, aborting a debug run | erases both by the same key |
| `cmdline::CommandBase::getOptionsHelp` | hid the root's `dryrun,n` option, rendered, and unhid — with no RAII guard, so a throw in between left `--dryrun` hidden for the life of the process | wraps the unhide in `BL_SCOPE_EXIT` |
| `Watchdog` | accepted a negative checking interval, which wrapped into a huge unsigned value and silently disabled the watchdog; `expiringMonitors( horizon )` accepted a negative horizon and reported every monitor | rejects both. The accepted domain now matches what the documentation always stated |

Three related behaviours were reviewed and deliberately **kept**: `http::StatusStrings::get()`
substituting the 500 status line for an unknown code (it has no production caller left — the wire
goes through `getStatusLine()`), `chk4ServerErrors()` narrowing a backend failure to one `uint32`
(a V1/V2 protocol change — recorded in `broker-outbound-peer-identity-deferral.md`), and
`RemoveChunk` with `IgnoreIfNotFound` succeeding on a never-saved chunk (that is what the flag
means).

---

## 15. Windows: `fs::path` now normalizes forward slashes to backslashes (2026-09-09)

On Windows, `bl::fs::path` applies the long file name prefix `\?\` to every absolute path it is
constructed from. That prefix **switches off path parsing in the kernel**, and under it a forward
slash is not a separator but an illegal character. Until now the separators were left alone, so a
path spelled with `/` — legal everywhere else on Windows — became unusable once it was prefixed.

`WinLfnUtils::chk2AddPrefix` (`core/detail/OSImplPlatformCommon.h`) now calls `make_preferred()`
before it does anything else, so every `fs::path` construction and assignment on Windows yields
`\`-separated text. **POSIX is unaffected** — `PathImplT< false >` never calls that function, and
backslash is a legal filename character there.

### Why it mattered

A blob package produced on Linux stores its relative entry paths as `d/f.bin`
(`fs::getRelativePath` builds them with the platform separator). `FilesUnpackagerUnit` joins that
onto an already-prefixed target directory, so unpacking such a package on Windows failed with
`ERROR_INVALID_NAME` (123) from `CreateDirectoryW` / `SetFileTime` and `EINVAL` (22) from
`_wfopen` — i.e. a package produced on one supported platform could not be consumed on another.

The same class of defect had already been patched at three individual call sites — `JAVA_HOME`
under MSYS (`scripts/devenv7/AGENTS.md:423`), `fs::temp_directory_path()` and
`getFileOwner()` — each remembering to normalize on its own. The type now discharges the hazard it
creates.

### What becomes visible

Absolute paths already came back prefixed and different from their input. What is new is that
**relative** paths and **already-prefixed** paths also come back `\`-separated:

- code that round-trips a relative path through `.string()` and compares against a `/`-spelled
  literal (two in-tree tests were updated: `TestBaselibDefault.h:7759` and
  `TestFilesystemMetadataInMemory.h:243`);
- filesystem error messages, via `normalizePathParameterForPrint`;
- the `.symlink` placeholder file the unpackager writes on Windows, whose content is the target
  text — `../d/sub` is now persisted as `..\d\sub`;
- `PluginAccess::getLibrary()`, which returns `\` for a `/`-spelled registration.

`//server/share` is now correctly recognised as a UNC share instead of becoming
`\?\//server/share`. That holds for `BOOST_FILESYSTEM_VERSION` 3, which is what consumers get by
default; the version 4 `make_preferred()` deliberately leaves the root name alone.

`bl::fs::nolfn::path` remains the raw Boost path for a caller who needs forward slashes preserved.

### Not covered

The mirror direction is unchanged and still open: a package produced **on Windows** stores
`d\f.bin`, which on Linux is a single legal filename rather than a two-level path. The portable
form would be `generic_string()` at whatever boundary persists the metadata; nothing in-tree
persists it (the store is in-memory).

Three things still bypass the guarantee, all benign today: the in-place mutators inherited from
Boost (`/=`, `+=`, `swap`) and `auto x = fsPath / rhs`, which deduces `boost::filesystem::path`.
Every in-tree operand is a single iterated component, a UUID or a separator-free literal.

---

## 16. The old HTTP client checks what it sends, and its `Host` names the port (2026-12-30)

**Presents as:** a wire change on every request to a port which is not the default one, and a failure for
requests which should not have gone out.

`http/SimpleHttpTask.h`

- **`Host` has the port** when it is not 80 for `http` or 443 for `https`, and an IPv6 address stands in brackets.
  Before, it was the host alone, whatever the port.
- **A request is refused with an `ArgumentException`** before any connection is made:
  - when its method or the name of a header is not a token: empty, or with a space, a colon or another separator in it;
  - when its path, its host, its user agent or the value of a header has a control character, but for a tab in the last
    two, or its host a space. Before, a line break in one of them could add a header or a second request;
  - when the caller gives a `Transfer-Encoding`, or a `Content-Length` which is not the size of the content. Before,
    either went out as it was given, beside the task's own length.
- **Some responses end otherwise.** A 200 to a `HEAD` succeeds, although its `Content-Length` names a body which does
  not come. A 204 and a 304 still fail, with an `HttpException` and their status and no longer as truncated. Two
  lengths which differ fail the request. A response without any header field is read.
- **Responses are read under a global locale which groups digits by a space,** as a French, a Russian or a Polish one
  does. Before, the status code was no number there, and every response with a reason phrase failed as invalid.
- **In secure mode** the exception for a redirect has `[REDACTED]` in place of its target.

**Who is affected:** a server, or a test, which compares `Host` with the bare host name although it listens on
another port; and a caller which sets `Content-Length` itself and gets it wrong, or whose header has a name which is no
token. A caller who needs the target of a redirect in secure mode reads `tryGetResponseHeader( "location" )`.

**In the same change, `net::tryParseEndpoint( )`** (`core/NetUtils.h`), which reads the `host:port` of the messaging
broker's and the gateway's endpoints, takes a port of digits alone. Before, `host:12ab` was port 12 and `host:0x10` port
0. Such a string is now taken for a host name, as one without a port is, and the connection fails and names it.

---

## 17. The HTTP server reads a request, and answers, by the RFC (2026-12-30)

**Presents as:** requests which are refused now, requests which are accepted now, and other octets in some answers.

`httpserver/Parser.h`, `httpserver/detail/ParserHelpers.h`, `httpserver/Response.h`, `httpserver/HttpServer.h`,
`rest/HttpServerBackendMessagingBridge.h`

**Refused now, with a 400:**
- an HTTP/1.1 request without `Host`, and any request whose `Host` is neither empty nor a host with or without a port;
- a `Content-Length` which is not plain digits, such as `+5`;
- a request target with a tab;
- a value which begins or ends in `CR`, `LF`, `VT` or `FF`. They were trimmed;
- at the gateway, a header value which is not UTF-8, since the headers go on as JSON.

**Accepted now:**
- a field which comes twice, unless it can have one value only, such as `Host` or `Content-Length`. The values are
  joined with a comma, and those of `Cookie` with a semicolon. Before, any repeated field was refused;
- octets above 127 in a header value.

**Other answers:**
- an answer to `HEAD` ends behind its head, and a 204 and a 304 have no content, no `Content-Length` and no
  `Content-Type`;
- when a backend throws where its task is made, in the continuation of that task, or where its response is fetched, the
  client gets the error as an answer. The connection was closed without one. A backend which returns no task or no
  response is answered in the same way, where it ended the process;
- an `HttpServerException` with an `errinfo_http_status_code` from 400 to 599 is answered with that status;
- `httpserver::Response` refuses a content type with a control character or an octet above 127;
- the text of a 400 says what is wrong, and no longer shows the line. The log has each failure whole, at debug level,
  and that of a 500 at level `error` (section 22).

**Who is affected:** a client which speaks HTTP/1.1 by hand and leaves `Host` out, and a backend which reads a header
that may now hold several values or octets above 127.

---

## 18. A REST server and the gateway say whose fault a failure is (2026-12-30)

**Presents as:** a wire change on error responses.

`rest/BaseRestServerProcessingContext.h`, `rest/RestUtils.h`, `rest/HttpServerBackendMessagingBridge.h`,
`examples/echoserver/EchoServerProcessingContext.h`

| What went wrong | Before | Now |
|---|---|---|
| A processor of a REST server throws, and nothing says that the request is at fault | 400 | **500** |
| A processor throws an `HttpServerException` with an `errinfo_http_status_code` from 400 to 599 | 400 | **that status** |
| A request is too large for the gateway to hand on: its body, its fields and what the gateway adds have to leave 1 KB of a data block (1 MB) for what the broker adds | 500 | **413** |
| The gateway has as many requests in progress as it takes (16,384) | the request was sent, and its reply could be lost | **503**, and the request is not sent |
| A REST server's reply does not leave that much of its data block, or cannot be sent because it has no status, no content type or a header which is not UTF-8 | no reply, so a timeout | **500** |
| What describes a failure of a REST server is too large for a data block | no reply, so a timeout | **its status**, and a document which says so |
| A backend's reply has metadata which cannot be read or may not be sent, or a status below 200 | 500, or passed on | **502** |

A message which leaves less than that 1 KB is refused also where it would just have got through before.

**What stays a 400:** a processor which throws a `JsonException`, a `UserMessageException` or a type derived
from it, an `InvalidDataFormatException`, an `ArgumentException` or a `utils::bad_lexical_cast`. These are what
the library throws when it reads or checks input. The seven error codes which had a status of their own keep it,
such as 404 for `no_such_file_or_directory`.

**The content type which a REST server requires** is the one it was configured with, compared without its
parameters and without regard to case. Before, it was always JSON, compared by its beginning: a server
configured with another type refuses JSON now, and `application/json-patch+json` is no longer taken for JSON.

**The first reply to a request counts.** Before, a second one replaced it until the request was closed.

**The echo server refuses a content type without a content with a 400,** through the gateway and in quiet mode too.
Before, it did so only when it was not quiet, and only for a client which spells the name `Content-Type`. The gateway
gives it in lower case.

**Who is affected:** a client which takes every failure of a REST server for its own mistake, or which retries
on a 5xx and not on a 400. A processor which means a 400 and throws a type which is not in the list above has to
say so: `HttpServerException() << eh::errinfo_http_status_code( 400 )`.

---

## 19. A server stops also when its control token is cancelled at the same moment (2026-12-31)

**Presents as:** a hang which is gone.

`tasks/SimpleTaskControlToken.h`, `http/Globals.h`, `httpserver/Response.h`

**Before:** a server which was told to stop, and whose control token was cancelled within about a tenth of a
millisecond, could hang for good, and so did whoever had cancelled the token. That takes two signals, such as a stop
from outside just as a gateway loses its broker. A broker whose token was cancelled just as it started could hang in the
same way.

**Now** the token cancels its tasks without its own lock.

**Who is affected:** a task of an application's own which registers with a control token. Until now none got a cancel
once `unregisterCancelableTask( )` had returned. Now one can still come, if the token is being cancelled at that moment.

Also, a status has plain digits under every locale: in the status line where it has no phrase of its own in the library,
such as 422, and in the body of a stock response, `{"statusCode" : 404}`.

---

## 20. A message no longer waits for a timer (2026-12-31)

**Presents as:** a delay which is gone. And a compile error for a conversation which does not derive from
`ConversationProcessingBaseImpl`.

`messaging/TcpBlockTransferClient.h`, `messaging/asyncrpc/ConversationProcessingTask.h`,
`messaging/asyncrpc/ConversationProcessingBaseImpl.h`

**Before:** a message which was handed to a messaging client, or to a broker for one of its clients, just as the
connection had sent the one before, could wait for the connection's next heartbeat, 30 seconds by default. For a sender
which pushes its next message from the completion callback that was so every time. A request for a heartbeat and a
cancel could wait in the same way. In a conversation of the asynchronous RPC a message could wait for one second, the
default of `timeout( )`.

**Now** each is handled at once.

**Who is affected:** only who gives `ConversationProcessingTaskT` a conversation which does not derive from
`ConversationProcessingBaseImpl`. It needs a `messagesToTake( )` now, which says how many messages there are for its
`onProcessing( )` to take.

---

## 21. A block server no longer tells a client that a failure was a success (2027-01-01)

**Presents as:** a runtime behaviour change. A client hears of a failure where it heard of a success.

`messaging/TcpBlockTransferServer.h`, `messaging/AsyncMessageDispatcherWrapper.h`, `async/AsyncExecutorWrapperBase.h`

**Before:** a server of blocks, which every broker is too, tells its client of a `ServerErrorException`. But it did so
only where the exception had an errno, or an error code of the generic category. Of any other one it told the client
that all had gone well. That has been so since the first version of the library.

| What fails without such a code | What the client heard | Now |
|---|---|---|
| The processing of a message, in a backend which leaves the dispatching to the broker, whatever it throws. Or the sending behind it, where the connection to the recipient breaks | that the message was delivered | `permission_denied`, which is `BrokerErrorCodes::AuthorizationFailed` |
| The same in a backend which dispatches by itself, and the callback of a messaging client for the messages which come in, with a `ServerErrorException` | the same | the same |
| The callback which checks a client when it signs in to a storage's server, with a `ServerErrorException` | **that it is signed in, and the server took its chunks** | "Unexpected server error has occurred", a `ServerErrorException` without an errno, and the client is not let in |
| The callback for the state of a storage's server | a broken connection and no reason, or what the callback had written before it failed | the same as in the row above, as an answer |
| A storage which stores or removes a chunk, with a `ServerErrorException` | that it was stored or removed | the same |
| A storage which loads a chunk, with a `ServerErrorException` | a broken connection, or a chunk with whatever was in the block, if the storage had set the size before it failed | the same |

A code of the operating system's own is not one of the generic category. On Windows nearly every error is of that kind.
A messaging server with such a callback for the sign-in or for its state answers `permission_denied`. One exception
stays: a client which removes a chunk asks the server to ignore that it is not there, and the server does, also where a
storage says so with the operating system's own code.

**Who is affected:** a program with a processing backend, a storage or one of these callbacks of its own. It need not
throw such an exception itself. What the library throws on its way can be one, such as the HTTP client's when a SOCKS5
proxy refuses. The backends, the storages and the checks of the library give their failures a code. A messaging client
goes on after `AuthorizationFailed`, in every version.

**Update proxies of chunks as well.** One of an older version which stands between a client and a storage takes an
answer without a code for a success, and passes that on.

**A program with an async wrapper of its own** (`AsyncExecutorWrapperBase`) can say which code its clients hear of such
a failure: `defaultServerError( )`, which is `eh::errc::success` for none unless it is overridden.

---

## 22. The servers log their own failures as errors, and no credentials (2027-01-01)

**Presents as:** more lines at level `error` in the log of a server, and a wire change on some responses.

`httpserver/HttpServer.h`, `httpserver/Response.h`, `rest/RestUtils.h`, `rest/BaseRestServerProcessingContext.h`,
`rest/HttpServerBackendMessagingBridge.h`, `examples/echoserver/EchoServerProcessingContext.h`

**What the log says**

| What happens | Before | Now |
|---|---|---|
| The HTTP server or a REST server answers 500 | the failure, at debug level | the failure whole, at level `error` |
| The gateway answers 502, since it cannot use a backend's reply | the reason, at debug level | the same, at level `error` |
| The processing of a request fails in a REST server so that not even an answer can be made | nothing | the failure, at level `error` |
| A REST server cannot read a message, or cannot send its reply | nothing | the failure, at debug level |
| The gateway refuses a message, with `--log-unauthorized-messages` | the whole protocol part, cookies included | its type, its ids, both peers and the `sid` of its sender |

Every other answer stays at debug level, such as a 4xx, a 503 and a 504. What counts is the status which goes out.

**What goes over the wire**

| What happens | Before | Now |
|---|---|---|
| A backend throws an `HttpServerException` which names a status from 400 to 599, with an error code as well, such as `no_such_file_or_directory` | the status of the error code, here 404 | **the status which it names** |
| The broker's queue for the backend is full | 500 | **503** |
| A response with status 205 | the content which it was given, or the stock one | no content, and `Content-Length: 0` |
| A backend does not answer the gateway in time | 504, and the document has the code of a cancel, "Operation canceled" | 504, and it has the code of a timeout, "Connection timed out" on Linux. How long the gateway has waited is in its log, and in a document which is not redacted |
| A REST server cannot make an answer, or stops while a request waits | an empty message, or the request itself | nothing. The gateway answers 504 when its time is over |
| `GET /responseMetadata` and `GET /cookie/...` of the echo example | with the token of the server | without it |

**Who is affected:** whoever watches the log of a server for errors. Each 500 adds about a page, and a client which can
provoke one can repeat it. What an application puts into its exceptions stands in the ordinary log then. And a client
which tells a 500 from a 503, for a busy backend.

---

## 23. The library's texts do not follow the locale of the program (2027-01-01)

**Presents as:** other digits in messages and in the log, only in a program which installs a global locale of its own.

`core/MessageBuffer.h`, `core/TimeUtils.h`, `core/Utils.h`, `core/detail/JsonSpiritImpl.h`, `http2/Globals.h`,
`loader/Version.h`

**Before:** under a global locale which groups digits, or has a comma in a fraction, so did what the library wrote:

| Text | Before, for instance | Now |
|---|---|---|
| A number in a message of an exception or in a line of the log, and in any other text which is made with `BL_MSG( )` | `8,443` and `1.234,5` | `8443` and `1234.5` |
| The time in both (`time::getLocalTimeISO( )`) | `2002-01-31T18:59:59.979,890-05:00` | `2002-01-31T18:59:59.979890-05:00`, which is ISO 8601 |
| How long something took, as `utils::ExecutionTimer` logs it | `00:00:00.12,906`, where the zero ahead is lost too | `00:00:00.012906` |
| The version of a plug-in in the log, where a part of it has more than three digits | `1.0.12,345` | `1.0.12345` |
| A number in a JSON document, with json-spirit, the backend of the toolchains before devenv7 | `2,000,000`, which cannot be read back | `2000000` |

**What still follows the locale:** the texts which Boost makes of the error infos of an exception, and with an older
Boost the number of an error code, the texts of the operating system, and the functions which write sizes and
percentages for people, `str::dataRateFormatter( )` and `str::formatPercent( )`, with `str::dataRateParser( )`, which
reads them.

**Who is affected:** a program with such a locale which reads the library's log or messages by a machine, or which makes
texts for its own users with `BL_MSG( )`: the numbers in them are no longer written as its locale has them. Without such
a locale nothing changes.

---

## 24. A connection which ran out of time says so in its failure (2027-01-01)

**Presents as:** more in an exception, and in the log a line with other words.

`tasks/TcpBaseTasks.h`, `tasks/TcpSslBaseTasks.h`, `httpserver/HttpServer.h`

- A TLS handshake or shutdown, and a read or a write of the HTTP server, which take too long end their connection with
  "Operation canceled", as before. Behind that there is a `TimeoutException` now, as the nested cause, which names the
  deadline and its length. The type and the code of the failure itself stay.
- The line which each of them writes at debug level has the same words. It began with "Cancelling" before.
- A task of a program's own which derives from `TcpSocketCommonBase` can do the same by `cancelOnDeadlineInternal( )`.

**Who is affected:** whoever looks for the old lines in a log.

---

## 25. A cancel which fails is an error in the log, and a server stops on a cancelled token (2027-01-01)

**Presents as:** a compile error for a task of a program's own which overrides `initiateClose( )`. And lines at level
`error`: from the library's own tasks only on Windows, and from a task of a program's own wherever its `cancelTask( )`
throws a system error.

`tasks/TaskBase.h`, `tasks/TcpBaseTasks.h`, `tasks/MultiOperationTask.h`, `tasks/utils/Pinger.h`,
`messaging/asyncrpc/ConversationProcessingTask.h`

- **A server which starts on a control token that was cancelled before** stops by itself. It went on accepting until the
  token was cancelled once more. This completes section 19.
- **`initiateClose( )` of `MultiOperationTaskT` is `NOEXCEPT`.** An override without it does not compile: add it, and
  let nothing out of the function. What came out of it before was logged at debug level and dropped.
- **A cancel which the operating system refuses** is logged at level `error`, whole, where it was at debug level. The
  task goes on, since it may still end by itself. The acceptor of a server is closed then, so the server stops in any
  case. On Linux and macOS a cancel cannot be refused.
- **A task of a program's own whose `cancelTask( )` throws** anything but a system error ends the process. It was logged
  at debug level and dropped before. Such an exception is a defect of the task.
- **A cancelled conversation** does not run its processing once more when the cancel comes between two turns.
- **A cancel of a pinger which runs as root,** on Linux or macOS, ends it at once. It waited until the time of the ping
  was over, 3 seconds by default.

**Who is affected:** a program with tasks of its own of these two kinds.

---

## 26. Some failures have another type (2027-01-02)

**Presents as:** a handler which does not catch any more what it has caught.

An `UnexpectedException` stands for misuse, and for what nobody expects. Some failures of a server or of the network had
that type as well, so a program could not tell whether it helps to try again. The texts are the same as before, but for
the type in front of them in the log.

| Failure | Before | Now |
|---|---|---|
| `SimpleHttpTask`, its TLS twin and the tasks which derive from them: the response cannot be read, or ends too early | `UnexpectedException` | `HttpException`, without a status |
| The same tasks: the response is larger than `setMaxResponseSize( )` allows | `UnexpectedException` | `BufferTooSmallException` |
| `ForwardingBackendProcessingFactory::create( )` reaches no broker | `UnexpectedException` | `ServerNoConnectionException` |
| A `ping` which fails (`ProcessPingerTask`) | `UnexpectedException` | `ExternalCommandException` |
| `ServerErrorHelpers::createExceptionFromObject( )`, by which a client makes the exception again of which a server of this library has told it, for an `Http2ProtocolException` or an `Http2StreamException` | `UnexpectedException` | the type which the server had. The text names the HTTP/2 error code, and `errinfo_http2_error_code` is not there |

The new HTTP client has changed as well: an `HttpException` for a server which sends what it may not, and for a proxy's
answer to `CONNECT` which cannot be read, a `ServerErrorException` for that of a SOCKS5 proxy, and an
`ArgumentException` for an HTTP/2 profile or an ALPN list which cannot be used. And a request ends with the code
`operation_aborted` only where somebody has cancelled it, or has disposed of the session. One which waits for a
connection that runs out of its own time ends with a `TimeoutException`. So an HTTP server of this library whose backend
passes that on answers a 500, where it answered a 504.

**Who is affected:** a program which catches `UnexpectedException` for one of these. And one which takes each
`HttpException` of `SimpleHttpTask` for one with a status: `httpStatusCode( )` can return null.

---

## 27. The fidelity report is logged at trace level, and two rules for profiles of a program's own (2027-01-02)

**Presents as:** the report of a browser profile is gone from a log at debug level. And an `ArgumentException` for a
header profile which was accepted before.

`httpclient/impersonation/FidelityReport.h`, `httpclient/HeaderProfileRules.h`, `httpclient/ClientSession.h`

- **The log of the report.** The first report of each profile and TLS backend goes to the log at trace level.
  `httpclient::impersonation::FidelityReports::logLevel( Logging::LL_DEBUG )` brings it back where it was, and
  `Logging::LL_NONE` turns it off. That is one setting for the process. The report on each response stays as it is.
- **A `headerMap` with `accept-encoding`** is refused. The session computes that field, and out of Chromium's table the
  profile's own text or the caller's would go out instead.
- **The length of a streamed body** which the caller gives goes out also where the profile has a place for the zero of
  an empty body and none for a length. So does the zero which a caller writes for a `POST` or a `PUT` without a body
  where there is a place for a length alone. Both were lost there.
- **The report** says now where the length of a streamed body goes, and that a `POST` or `PUT` without a body goes out
  without `content-length: 0` where the profile has no place for it. For the built-in profiles that is so for Safari's.

**Who is affected:** whoever reads the report in the log, and a program which makes header profiles of its own, in code
or as a JSON document. No built-in profile sends anything else than before.

---

## 28. Failures in `core/` say what they were (2027-01-02)

**Presents as:** two compile errors, more lines in the last words of a process, and a few other answers.

`core/CPP.h`, `core/ErrorHandling.h`, `core/ThreadPoolImpl.h`, `core/Utils.h`, `core/EcUtils.h`, `core/FsUtils.h`,
`core/NetUtils.h`, `core/DateTimeValidationUtils.h`, `core/JsonUtils.h`, `cmdline/EhUtils.h`

**What does not compile any more**

- **`utils::tryRetryOnAllErrors( )`** is gone, both of them. It answered `false` to every failure. `retryOnAllErrors( )`
  takes the same arguments, and throws the last failure when no try has succeeded.
- **The argument `abortIfUnhandled` of `ThreadPoolImpl`** is gone. A failure in a thread of the pool which nobody
  handles ends the process, as it always did, whatever the argument said. Leave it out.

**What answers in another way**

| What | Before | Now |
|---|---|---|
| A process which ends by an exception inside a `BL_NOEXCEPT` block, or in a thread of the pool | its text, the file and the line | the same line first, and behind it the type, the code, the error infos and the nested causes |
| One which ends by an exception out of any other function which may not throw, or which nobody handles | "Exception handling failure", and nothing of the exception | the same line first, and the same behind it |
| Either of them, while another thread writes to the log or to the console | the file alone | all of this too, but for the number of the line |
| `eh::diagnostic_information( )`, for a chain of causes with a null in it | the process ends | the chain as far as it goes, and a word that the rest is left out. So it is behind 32 links |
| The same, for an exception or a cause which is no `std::exception` | it throws that one | a sentence which says so |
| A program which cannot write the file with the technical details of a failure | says that, and not why | says why |
| `validateTime( )` with a sign, such as `+1:00:00` | accepted | refused |
| A JSON stream which cannot be read | a `JsonException`, "JSON parser error" | the failure of the stream |
| A JSON text which cannot be parsed, and a command line which cannot be split | the new exception alone | with the parser's own behind it, as its nested cause |
| The text of the `JsonException` for a malformed stream | the parser's reason | with its code and its place in Boost behind that, as for a text |
| With the older JSON backend, a malformed stream | always at line 1, column 1 | at its place, as for a text. The whole stream is read into memory first |
| With the same backend, a value which cannot be converted, for a reason which the library does not know | the reason | the reason, and which property it was |
| A plug-in which fails with an error code of zero | the program is told of a success | `no_message`, as for a failure without a code |
| `net::remoteEndpointIdNoWait( )` | `<unknown>` for every failure | that where there is no connection, and `<unknown: ` with the code for any other one |
| On Windows, `fs::safeRemove( )` and its kin for a file or a junction which somebody else has just removed | an `UnexpectedException` | no failure, as on Linux |
| A directory which was renamed to hide it, and can be neither hidden nor renamed back | nothing | a warning with both names |

**Who is affected:** a program which uses one of the two names, or whose tests pin one of the old answers. Whoever
watches for the line "ERROR: RIP" finds it as before.

---

## 29. A broker and its storage say what has failed (2027-01-02)

**Presents as:** lines at level `error` in the log of a broker, and other answers to some bad messages.

`messaging/BrokerBackendProcessing.h`, `messaging/BrokerDispatchingBackendProcessing.h`,
`messaging/BackendProcessingBase.h`, `messaging/TcpBlockTransferServer.h`, `messaging/DataChunkStorageFilesystem.h`,
`security/AuthorizationCacheImpl.h`, `security/AuthorizationServiceRest.h`, `security/SecurityInterfaces.h`

**What the log says**

| What happens | Before | Now |
|---|---|---|
| A failure of the broker's own, or of a backend behind it, which has no code | the failure, at debug level | the failure whole, at level `error` |
| The authorization service cannot be asked: no connection, no answer in time, a 5xx, a 407, a 408 or a 429 | nothing, or a line at debug level | the failure whole, at level `error`, once for each outage. The next line comes only after a sender was let in |
| The authorization cache itself fails | the failure, at debug level | the same as in the row above |
| The library's own authorization service gets an answer which it cannot read | the failure, at debug level | the same, without the answer, in which there can be a token |
| A backend loses a connection of its own, or another failure which the client is not told | nothing | the failure, at debug level |
| `tryUpdate( )` of the authorization cache, where the service has failed | nothing | the failure, at debug level |

Every sender is still told `AuthorizationFailed`, whatever has failed.

**What a client sees**

| What happens | Before | Now |
|---|---|---|
| A message without a required property, such as `messageId` | `AuthorizationFailed` | `ProtocolValidationFailed` |
| A message with a number which no double can hold, such as `1e999` | `AuthorizationFailed` | `ProtocolValidationFailed` |
| An identifier with white space ahead of it | accepted | `ProtocolValidationFailed`, as with white space behind it |
| The broker cannot dispatch a message: no dispatcher, or one which throws or returns no task | the connection ends, with the messages of others on it. Where no task was returned, the broker's process ended | `AuthorizationFailed`, and the connection goes on |
| A storage of files whose disk fails | "the chunk does not exist" | the connection ends, and the server stops, as it does for every other failure of a storage |

**What a broker does:** it stops at once where a cancel comes while it reads a message. Before, it could wait for the
check of the sender, as long as the authorization service took.

**Who is affected:**
- whoever watches the log of a broker for errors;
- a program with an authorization cache of its own, by `security::AuthorizationCache`. It says that a token is no good
  by a `SecurityException`, an `ArgumentException` or an `InvalidDataFormatException`. A failure of any other type
  without a code is taken for one of the cache, and logged at level `error`;
- a program with an authorization service of its own. The failure of its task goes to the log now, so it may not have
  the token in it. And the broker goes by it: a `SecurityException`, or an `HttpException` with a status from 400 to
  499, refuses the sender. Any other one but a cancel says that the service cannot be asked, and so do the statuses 407,
  408 and 429, which say nothing about the sender.

---

## 30. No failure is lost behind another one (2027-01-02)

**Presents as:** failures where a program saw none, and more lines in the log at debug level.

`reactive/InputConnector.h`, `reactive/ObservableBase.h`, `reactive/FanoutTasksObservable.h`,
`tasks/ExecutionQueueImpl.h`, `tasks/TasksUtils.h`, `tasks/MultiOperationTask.h`, `tasks/utils/Pinger.h`,
`tasks/AsioSslStreamWrapper.h`, `async/AsyncExecutorImpl.h`, `httpserver/HttpServer.h`, `httpclient/SimpleHttp2Task.h`,
`jni/JavaBridge.h`, `rest/BaseRestServerProcessingContext.h`, `messaging/ForwardingBackendProcessingFactory.h`,
`messaging/BrokerBackendProcessing.h`, `core/detail/OSImplWindows.h`

| What happens | Before | Now |
|---|---|---|
| The input of an `InputConnector` fails with an exception which cannot be copied | its target takes it for the end of the input, and succeeds | the target fails with the text of it, as an `UnexpectedException` |
| An observable fails | its observers get one exception between them | each gets a copy of its own |
| The last flush of a fan-out throws while it shuts down | it asks again and again, and never ends | a line at level `warning`, and it ends |
| A native callback for Java fails with an empty text, or its buffers cannot be used | Java hears of no failure, or the process ends | Java gets a `JniException` |
| The task which waits for the signals fails in a REST server behind a broker | the server goes down as if it had been asked to | `waitOnForwardingBackend( )` throws that failure |
| A `ping` fails, or does not end in time | the exit code alone, or nothing. One which does not end in time is a `SystemException` | an `ExternalCommandException` either way, with the command, the exit code and what it has said, up to 4 KB. One which does not end in time is terminated with its children |
| A request of the facade (`httpclient/SimpleHttp2Task.h`) fails inside a `RetryableWrapperTask` | it is not repeated | it is repeated, as one of `SimpleHttpTask` is |
| On Windows, `os::terminateProcess( )` for a process which has ended by itself | a `SystemException`, "access denied", unless it was to take the children along and had a job for that | no failure, as on Linux. `os::sendProcessStopEvent( )` is the same call there |
| The certificate of a server cannot be looked at | the text of the reason | the whole reason, behind the failure of the handshake |

**What the debug log has now,** whole: each of several failures where only one goes on, and the failure of a task which
its queue throws away before anybody has asked for it. An ordinary cancel has no line. The text which a server sends
with its `GOAWAY` is left out. What else an exception holds is there. For a request of the facade that is its path, and
the first 2 KB of its content and of the response, but for one in secure mode.

**Who is affected:**
- a program with an `InputConnector` or a native callback which relied on not being told;
- a program which repeats requests of the facade by a `RetryableWrapperTask`. One which fails takes as many tries as
  were asked for now;
- a program which compares the exception of an observer with that of its observable. They say the same, and are two;
- whoever includes `httpclient/OwnFailure.h`. The class is `bl::OwnFailure` in `core/OwnFailure.h` now.

---

## 31. `bl-tool` says when it could not write its output (2027-01-02)

**Presents as:** an exit code other than 0 from a script which had passed.

Seven commands write their result to standard output: `http request`, `generate base64resource`,
`crypto rsakeygenerate` and `crypto rsakeyexport` when no file is named, and `generate uuids`, `path spaceused` and
`processfiles printfilesbysize` always. Where that cannot be written, as with a full disk, they fail now, and say so at
standard error. They returned 0 before. `httpclient request` failed already where its body could not be written there.
Now it also fails where the report of `--report` could not.

**Who is affected:** a script which relied on that.
