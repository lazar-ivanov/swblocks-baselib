# Browser impersonation leaves core crypto: design note

**Date:** 2026-12-21; revisions 2 and 3, 2026-12-22. **Status:** revision 3, **agreed 2026-12-22** (the agreement
line is at the end), and **implemented 2026-12-22** as its two commits (§8). Where the implementation refines the
text, "As built" at the end says so.
- Revision 2 carries review Round 1 (`http2-l0-state/l7/reviews/iso-unit-review.md`), R1-1 to R1-14 and the
  proposals P-1 and P-2, each marked where it landed, e.g. *(R1-1)*. It also records the maintainer's three
  answers: §9's Q1 and Q2 of 2026-12-21, and the dependency direction of 2026-12-22 (§5.1).
- Revision 3 carries Round 2's R2-1 to R2-5, marked the same way.

**What is decided, and by whom.** The maintainer decided on 2026-12-21 (`http2-l7-execution-plan.md` §3, "Taken on
2026-12-21: browser impersonation leaves core crypto"):
- the goal, in their words below;
- the order: after L7-B part 2, which landed as `1ae4109`, and before L7-F;
- the place: a new `httpclient/impersonation/`;
- a design note first, agreed before any code, and a gate on the whole suite.

The shape that section records was put to the maintainer as an outline, and "its detail is the unit's design
note's to settle". This note settles it. Its two questions for the maintainer are §9, both answered.

**Line numbers** are `1ae4109`'s.

## 1. The goal

> "I don't like the idea and current design where the browser impersonation stuff is dragged into the core
> library and TLS crypto code. Can't this code be isolated only to the new HTTP2 code and ideally even to the
> browser impersonation part of it? If the core libraries need to be used maybe some sort of template based
> pluggable interface design could solve it such as the base crypto code doesn't need to know anything about
> browser impersonation?"

So, after this unit:
- nothing under `crypto/` names a browser profile, a profile field, or a profile rule;
- core offers one generic way to build a client context whose advertised shape a caller supplies. After the
  caller's shaper runs, core re-checks the floor on everything a shape moves through the context's lists and
  switches, and D4 checks what each connection negotiated. What only code could change is outside it (§4.3)
  *(R1-3)*;
- everything that knows about profiles lives in `httpclient/impersonation/`, and depends on core, never the
  other way round.

## 2. What core crypto holds today that knows about profiles

| In core today | Added by | Its users | After |
|---|---|---|---|
| `crypto/TlsClientProfile.h`: `TlsGroup`, `TlsClientProfile` | S3.4; `encryptThenMac` L7-B part 2 | `CryptoBase.h`, L7-C's loader and `BrowserProfile.h`, `utf_baselib_h2profiles` | moves |
| `crypto/TlsNameRules.h` | L7-C | `CryptoBase.h:23`, the loader, `utf_baselib_h2profiles` | moves |
| `crypto/TlsClientHello.h`: the ClientHello parser, JA3 and JA4 | S3.6; key shares L7-B part 2 | `utf_baselib_h2profiles`; `http2/Fingerprint.h:168` names it in a comment | moves |
| `CryptoBase.h:481-501`: the 3.5 threshold (D2) | S3.4 | the builder, `utf_baselib_h2profiles` | moves |
| `CryptoBase.h:537-540`, `:571-627`: `isCipherSuiteNameSafe`, `buildCipherListFromNames` | S3.4; their L7-C rules L7-B part 2 | the builder, `utf_baselib_h2profiles` | moves |
| `CryptoBase.h:742-1209`: the 3.5 block of name checks, list builders and switches | L7-B part 2 | the builder | moves |
| `CryptoBase.h:1237-1390`: `createAsioSslClientContext( profile )` | S3.4; L7-B part 2 | `utf_baselib_h2profiles` only | moves, and core gains the hook of §4 |
| `CryptoBase.h:2096`, `:2108`, `:2120`: the public forwarders `isTlsClientProfileSupported`, `isCipherSuiteNameSafe`, `createAsioSslClientContext` | S3.4 | `utf_baselib_h2profiles` only | move |
| `httpclient/BrowserProfile.h` and `httpclient/BrowserProfiles.h`, L7-C's typed profile and its loader | L7-C | each other and `utf_baselib_h2profiles`; the loader reads the data model | move, by Q1 (§9) *(R1-12)* |

Outside `crypto/` itself, only L7-C's loader and its typed profile, `BrowserProfile.h`, use any of it: the profile
data and the name rules *(R1-14)*. No library code calls the builder or the parser. L7-F, the builder's first
caller, has not landed. *(Dated: L7-F landed on 2026-12-22, and `ClientSession::profile( BrowserProfile )` calls
the builder, `TlsProfileContext::create( )`.)*

## 3. What stays in core, and why

Each item here is general: it is used, or useful, without any profile.
- **The floor check after the handshake** (D4): `doNegotiatedParametersMeetFloor` and
  `chkNegotiatedParametersMeetFloor` (`CryptoBase.h:670-740`, the forwarder at `:2135`). The HTTP client runs it on
  every TLS connection, profile or not (`httpclient/ClientConnectionTaskBase.h:202`, `:624-627`).
- **The three steps** of the context policy: `initNativeSslProtocolPolicy`, `initNativeSslDefaultCipherPolicy`
  with `chkUsableCipherSuitesAvailable`, and the trust anchors of the process global client context.
- **ALPN**: the client offer, per stream (`tasks/AsioSslStreamWrapper.h:851`), and `setAlpnServerPreference`
  (S4.2), the server's side.
- **The ClientHello capture hook** (`tasks/AsioSslStreamWrapper.h:983`, S1.6). It captures the first hello a
  stream writes and knows nothing about browsers.

## 4. The core hook

### 4.1 Its contract

One new public entry point, `crypto::CryptoBase::createShapedAsioSslClientContext( shaper )`, forwarding to a
static member template of `CryptoInitT`:

```
template< typename SHAPER >
static auto createShapedAsioSslClientContext( SAA_in const SHAPER& shaper )
    -> cpp::SafeUniquePtr< asio::ssl::context >;
```

`SHAPER` is anything callable as `shaper( nativeSslContext )`, with a `::SSL_CTX*`. It is a template parameter,
not a `std::function`, as the maintainer asked: core holds no type of the caller's, and a module which never
shapes a context instantiates nothing (G8).

What it does, in order:
1. **Step 1**, `initNativeSslProtocolPolicy`: the protocol floor, the hardening options, level 2. Before it, core
   clears the OpenSSL error queue, so that §4.2's queue check reads the shaper's errors only *(R2-1)*.
2. **Step 2's default**, `initNativeSslDefaultCipherPolicy`: the hardened cipher list, so a shaper which names no
   TLS 1.2 suites leaves it in place. That is today's behaviour for a profile that names none (`:1295-1297`).
   Running it first is harmless, because it sets only the TLS 1.2 list: never TLS 1.3's, the groups, the
   algorithms or the options (`:382-431`; its comment says why it leaves TLS 1.3's alone) *(R1-14)*.
3. **The shaper**, on the native context.
4. **The floor, re-checked** (§4.2).
5. **Step 3**, the trust anchors, shared from the process global client context (`:1364-1372`: the comment at
   `:1364`, the store at `:1367-1372`) *(R1-14)*.
6. **The session cache off** (`:1376`).

It is declared in the 1.1.1 region that holds the floor check (`:453`), because it needs only 1.1.1's API. It is
not gated on 3.5: whether a shape needs 3.5 is the shaper's business.

### 4.2 The floor re-check

After the shaper returns, core asserts each of these, every one in every build:
- **The security level is 2.** This is today's check (`:1358-1361`), now after any shaper. Only a cipher list can
  move it, through a `@SECLEVEL` token.
- **The minimum protocol version is what step 1 set**, TLS 1.2. Nothing needs to move it. A shaper which raised
  it would be refused, which can be relaxed if a need appears.
- **Every option bit is as step 1 left it, except three.** Core reads the options before calling the shaper, and
  requires `0 == ( ( after ^ before ) & ~movable )` *(R1-8)*, where `movable` is `SSL_OP_NO_TICKET`,
  `SSL_OP_TLSEXT_PADDING` and `SSL_OP_NO_ENCRYPT_THEN_MAC`. None of the three is a hardening bit:
  - the ticket bit only advertises tickets, and the cache stays off (D22);
  - padding is a bug workaround (RFC 7685);
  - encrypt-then-MAC applies only to CBC suites, which the floor refuses (RFC 7366).
- **At least one TLS 1.2 suite configured**, by `chkUsableCipherSuitesAvailable`, as today after a profile's TLS 1.2
  list *(R1-9)*.
- **The OpenSSL error queue is empty.** Core clears the queue before step 1, so that what it finds after the
  shaper is the shaper's: the queue is per thread, and Boost.Asio, for one, leaves all but the first error of a
  failed operation on it (`asio/ssl/detail/impl/engine.ipp:287-290`) *(R2-1)*. Every refusal of today's builder
  clears it, so that nothing is left for the next handshake on the thread (`:757-779`). A shaper that returned with
  an error still queued would be a bug that only a later connection showed, so the hook fails it at once *(P-2)*.

A breach throws exactly as today's level check does, through `BL_CHK_CRYPTO_API`, and the context is destroyed
with the exception. So for every profile the library accepts today, nothing a caller sees changes.

### 4.3 What it does not check, and why

The shaper is trusted library code, the impersonation module's, and the untrusted input is the profile data it
reads. So core checks what data can move: the level, the version floor, the option bits, and that a TLS 1.2 suite
is configured. The suite floor is level 2's at handshake time and D4's after it *(R1-9)*. It does not police what
only code could do, such as installing a verify callback *(R1-3)*:
- core sets the trust store after the shaper, so the anchors are the global context's, whatever the shaper did to
  the store. The context's verification parameters and its chain-verification callback
  (`SSL_CTX_set_cert_verify_callback`) are not reset, and only code can set them;
- the verify mode and the verify callback that each stream sets are its own (`AsioSslStreamWrapper.h:698-755`).

A caller holds the returned context's native handle in any case. So the re-check guards against a shaper's
mistake, not against its caller.

## 5. The impersonation side

### 5.1 The directory and namespace

`src/include/baselib/httpclient/impersonation/`, namespace `bl::httpclient::impersonation`. Subdirectories map
to nested namespaces already, for example `httpclient/detail` is `bl::httpclient::detail`.

**The dependency direction** *(R1-4; the maintainer, 2026-12-22)*. The directory depends on `core/`, `crypto/`,
`data/` (the profile's data model), `http/HeaderList.h`, `http2/` and `httpclient/`'s leaf header
`HeaderProfile.h` *(R2-2)*. Nothing in `crypto/`, `tasks/` or `http2/` depends on it, and
nothing in `httpclient/` does after this unit. L7-F's `session -> profile( BrowserProfile )` (design §5.8) will make
`ClientSession.h` include it *(and does since L7-F, 2026-12-22)*. That is the direction allowed: the session sits
above `impersonation/`, and no header under `impersonation/` includes one that includes it back. Put to the
maintainer on 2026-12-22, with the stricter alternative of an HTTP client that knows nothing of profiles and an
`impersonation/` call that applies one to a session, the maintainer took the session taking a profile, the planned
API.

**No umbrella header** *(R1-13)*. Two of the directory's headers reach OpenSSL, and "Optional dependencies like
OpenSSL should not be added to the pre-compiled headers" (`httpclient/PreCompiled.h`). So the directory has none,
and a consumer includes each header it uses directly.

### 5.2 The files

| File | What | How |
|---|---|---|
| `impersonation/TlsClientProfile.h` | `TlsGroup`, `TlsClientProfile`, unchanged in content | `git mv` from `crypto/`; namespace `crypto` becomes `httpclient::impersonation` |
| `impersonation/TlsNameRules.h` | the name rules, unchanged | `git mv` from `crypto/`; its "why a header of its own" and "why a fake template" comments are rewritten, since core no longer includes it and `utf_baselib_io` no longer compiles it *(R1-7)* |
| `impersonation/TlsClientHello.h` | the parser, JA3 and JA4, unchanged | `git mv` from `crypto/` |
| `impersonation/BrowserProfile.h` | L7-C's loaded profile, unchanged *(R1-12)* | `git mv` from `httpclient/`, by Q1; namespace `httpclient` becomes `httpclient::impersonation` |
| `impersonation/BrowserProfiles.h` | L7-C's loader with its validation, unchanged *(R1-12)* | `git mv` from `httpclient/`, by Q1; the same namespace change |
| `impersonation/TlsProfileContext.h` | new: `TlsProfileContextT< E = void >`, a fake template whose static members are what §2 lists from `CryptoBase.h`: D2's threshold, the cipher list composition, the name checks, the list builders and the switches. Its `create( profile )` checks D2's threshold, then calls core's hook with a shaper that applies the profile. Its `isSupported( )` replaces `CryptoBase::isTlsClientProfileSupported( )` | the code moves from `CryptoBase.h` verbatim, except for the qualifiers its new home needs, and the builder's body becomes the shaper. It guards on the capability it needs, OpenSSL 1.1.1, with a clear `#error` below it, as `ClientConnectionTaskBase.h:49-50` does below 1.1.0, and keeps the 3.5 block inside, as `CryptoBase.h` has it today *(R1-13)* |

"Unchanged in content" means apart from the namespace and the include guard. Each moved header's guard follows its
new path, as `httpclient/detail/`'s do: `__BL_HTTPCLIENT_IMPERSONATION_TLSCLIENTPROFILE_H_`, for example *(R1-13)*.

`isCipherSuiteNameSafe` is not carried. It forwards to `TlsNameRules::isNameSafe( )` since L7-B part 2, and a
second spelling of one rule is what L7-C's header exists to prevent.

### 5.3 The builder as a shaper

`create( profile )`'s shaper does what today's builder does between step 1 and the level check, in the same order:
1. every name rule;
2. the per-name probes;
3. the whole lists, with the TLS 1.2 count post-condition;
4. the groups and the algorithms;
5. the switches.

Core then does the re-check, the trust store and the cache. Three things move relative to today:
- **The switches now come before trust, not after.** The settings are independent, so the context is the same.
- **The probes now start from the hardened default list,** not from `SSL_CTX_new`'s, because step 2's default now
  runs first (§4.1). A TLS 1.2 probe replaces the whole list, and a TLS 1.3 probe's half is read alone, so no
  probe's result depends on the list it starts from. The whole lists then replace everything.
- **Step 2's default now always runs,** where today it runs only for a profile that names no TLS 1.2 suites. It
  sets only the TLS 1.2 list, which a profile's own list then replaces *(R1-14, Round 1's verdict)*.

§6.3 measures all three, rather than leaving them argued, and P-1's case pins the state the shaper is handed.

### 5.4 What does not move

- **`http2/Http2Profile.h` and `httpclient/HeaderProfile.h`** are each layer's own configuration for every
  connection, not only for impersonation. The HTTP/2 session, codec, HPACK coder and flow control read the first,
  and the HTTP client's session, codec and types the second. They are in the new HTTP code, which the goal
  accepts, and moving them would make the HTTP/2 engine - the codec, HPACK and the session, which read the first -
  depend on `httpclient/`, which design §2.2 forbids; its one exception is the task, `Http2ConnectionTask.h`
  *(R1-4)*.
- **`http2/Fingerprint.h`** renders frames a session produced, and is OpenSSL-free. It stays beside the HTTP/2
  code it reads.
- **The data model**, `data/models/HttpClientProfiles.h`: every data model lives in `data/models/`.
- **L7-C's `BrowserProfile.h` and `BrowserProfiles.h`** are impersonation-only, and move, by Q1 (taken
  2026-12-21) *(R1-12)*.

## 6. Tests

### 6.1 The moved cases

`utf_baselib_h2profiles` keeps its 40 cases. Their bodies change only in names, but for two (the last bullet
below) *(R2-3)*: `crypto::TlsClientProfile` becomes `httpclient::impersonation::TlsClientProfile`,
`CryptoBase::createAsioSslClientContext( profile )` becomes
`httpclient::impersonation::TlsProfileContext::create( profile )`, and so on. The cases that test core itself keep
core's names: the floor predicate, `setAlpnServerPreference` and `initNativeSslProtocolPolicy`. The include lines
change with the moved headers. Tier 1 reports each such body and include as a change, not a relocation, and each
is explained before the baseline is refreshed.
- **How a test spells the new namespace** *(R1-12)*: in full, `httpclient::impersonation::X`, after the
  `using namespace bl;` the cases already have. `impersonation::X` alone does not resolve from it, and a file-scope
  alias would be new file-scope text that tier 1's C11 reports. So no alias is added.
- **`TestBrowserProfiles.h`'s qualifiers**, by Q1 *(R1-12)*: `httpclient::BrowserProfiles` (34 uses),
  `httpclient::BrowserProfile` (2), `httpclient::BrowserProfileGrade` (2) and `crypto::TlsNameRules` (6) gain
  `impersonation`. `httpclient::HttpRequestKind`, `CallerHeaderPlacement` and `HeaderProfileForKind` stay, since
  they are `HeaderProfile.h`'s.
- **Two cases change beyond names, because `isCipherSuiteNameSafe` is not carried (§5.2)** *(R1-2)*. In
  `TlsClientContext_UnsafeCipherSuiteNamesAreRefusedTests` its 13 checks call `TlsNameRules::isNameSafe` instead.
  In `TlsNameRules_PlainNameRuleIsTheBuildersRuleTests` the comparison with it goes, since the builder now calls
  the rule itself. That is 32 assertions fewer.

### 6.2 The hook's own cases

The hook is core, so its cases go in a core module. `utf_baselib_http2`'s `TestTlsProtocolPolicy.h` is where
core's TLS policy is tested. The module is 38.85 MB at a64 gcc debug and 58.82 MB at gcc release, counted as
`src/utests/AGENTS.md` counts. The 40 MB target is calibrated on `win-x86-*-debug`, and the module already
instantiates everything the hook composes. So the cases go there, in a header of their own,
`TestTlsShapedClientContext.h`, each with its `notes.txt` recipe, as the module lists every case *(R1-5)*. Five
cases:
- **a shaper that does nothing** gets the default policy, the floor, the shared trust and the cache off;
- **the state a shaper is handed** *(P-1)*: a shaper that records the context it is given sees level 2, the TLS 1.2
  minimum, step 1's options and the hardened TLS 1.2 list. That pins the order §5.3 relies on, and fails if the
  hook ever calls the shaper before step 2;
- **a shaper that moves the floor is refused**, three ways: a cipher list with `@SECLEVEL=0`, a lowered minimum
  version, and a cleared hardening bit (`SSL_OP_NO_TLSv1`); and a fourth refusal, a shaper that returns with an
  error still queued, beside the same shaper doing nothing after an error was queued before the call, which is
  accepted *(P-2)*. The pair is red against a hook that does not clear the queue on entry *(R2-1)*;
- **a shaper that moves the three movable bits is accepted**, and the rest of the options are unchanged;
- **a shaper that leaves no TLS 1.2 suite is refused.**

The cases sit under `#if OPENSSL_VERSION_NUMBER >= 0x10101000L`, the hook's own region, because the module is
built on every devenv. So devenv2 compiles none of them. Their runs on the 1.1.1 flavors - devenv4 to devenv6, and
devenv7's 1.1.1w - are owed: the 1.1.1w run in `openssl-1x-flavor-deferral.md`, the others beside the other-host
debt the implementation plan's status line keeps *(R1-1)*.

### 6.3 The proof that behaviour does not change

1. **The cases.** `utf_baselib_h2profiles` is run at `1ae4109` and after, with per-case assertion counts captured by
   `utf_runlog.py --run --bld bld/ub24-a64-clang2010-debug --only utf_baselib_h2profiles --capture`, and compared by
   `--compare` with `--against` *(R1-10)*. Every case must pass with the same count of assertions, except
   `TlsNameRules_PlainNameRuleIsTheBuildersRuleTests`, which has 32 fewer (§6.1) *(R1-2)*.
2. **The hellos.** The spike's diagnostic (its source is kept in `http2-l0-state/logs/l7/b2/spike/src/`) is re-run,
   adapted only to the new names. `capture.py hello`'s summary of each of the 21 hellos must equal the one in
   `spike/capture-py/` field for field. A summary carries no random, session id or key share bytes, which TLS
   draws fresh for each connection, so equal summaries are what can be compared.
3. **`utf_baselib_io`'s object**: its code, read-only data and data sections unchanged in size *(R1-10)*, and its
   debug sections no larger (G8). Removing the region moves every later `__LINE__` that `BL_THROW` and the checks
   bake in, so the bytes change while the sizes do not. Core no longer includes the profile headers, so the debug
   sections are expected to shrink.

## 7. Sizes

- `utf_baselib_io` compiles `CryptoBase.h` and is within a megabyte of its ceiling on `win-x86-ccl16-debug`. It loses
  the profile region and the `TlsNameRules.h` include, so it shrinks (§6.3 item 3).
- `utf_baselib_h2profiles` instantiates the same code from a new place, so it should stay about the same:
  63.98 MB at gcc release against the maintainer's 65 MB.
- `utf_baselib_http2` gains five small cases *(R1-5)*.

## 8. The unit's steps and validation

**Two commits**, by the maintainer's answer of 2026-12-22 (`http2-l7-execution-plan.md` §3, "The commit shape"):
a first that holds only the five `git mv`s of §5.2 and the `#include` lines that name the old paths, so that git
records each as a move, and then the unit's, which changes the namespaces in place. One commit was the plan: the
namespace change shifts every line of the five right by one indent, and git then sees five deleted files and five
new ones. The work is done in these steps, each step's red or green logged *(R1-11)*:
1. **The hook and its five cases** (§6.2), core only. Each refusal is red against a hook without that re-check,
   and green with it.
2. **In one step:** the five headers moved, `TlsProfileContext.h`, the profile region and its forwarders removed
   from `CryptoBase.h`, and `utf_baselib_h2profiles` following the names (§6.1). It is green, and then §6.3's three
   comparisons are logged.
3. **The records sweep:**
   - design §2.2's layout table and its `httpclient/*.h` row's "profiles", §3.3, §3.8, §5.8's sketch, §6.2, §7 and
     §10's table *(R1-7)*;
   - the implementation plan's S3.4 and S3.6;
   - both plans' rows and §5;
   - the l7-b note's and the spike record's placement text;
   - the 1.1.1w deferral record: its L7-B entry, its S3.4 and S3.6 entries' names, and the hook's 1.1.1 path
     *(R1-7)*;
   - L7-C's comments in the loader, and the data model's three comments naming `crypto::TlsClientProfile` and
     `crypto::TlsGroup` (`HttpClientProfiles.h:34`, `:45`, `:64`) *(R1-7)*;
   - `http2/Fingerprint.h:168` *(R1-7)*;
   - `capture.py`'s and its README's references to `crypto/TlsClientHello.h`, and
     `scripts/tests/test_impersonation_capture_unit.py:260`, `:327` *(R1-7)*;
   - in `CryptoBase.h`, the comments that still speak of profiles: `:387`, `:437-438`, `:454-463` and `:714-716`;
     and `:403`'s module name, `utf_baselib_http` for `utf_baselib_http2`, pre-existing and folded here since the
     unit edits the file *(R1-7)*;
   - `httpclient/PreCompiled.h`'s comment, which says it leaves out three headers where it leaves out eight,
     pre-existing, comment only *(R1-13)*;
   - the Windows handoff, with a section for this unit.

**Validation**, by the rule in force (plan §3, the validation bullet). Clang debug while the review loop runs, and,
before the first code review round, `utf_baselib_h2profiles` and `utf_baselib_http2` built once at gcc release (the
first refinement) *(R1-6)*. The unit changes existing core code, so the whole-suite gate runs at gcc debug and clang
release against `1ae4109`. The callers of a changed function are `utf_baselib_h2profiles` and `utf_baselib_http2`,
and they run at gcc release first, then clang debug (the third and fourth refinements). `utf_baselib_h2profiles`
then runs 50 times. Tier 1 is refreshed in the commit, and §6.3's three comparisons are logged.

## 9. Questions for the maintainer, answered

Both were put on 2026-12-21, and the maintainer took each recommendation the same day: **Q1, yes**, the two loader
headers move (§5.2); **Q2, record**, which closes L7-B part 2's P3-2. The text below is the questions as put,
except Q1's description of the data model, which Round 1's R1-12 corrected after the answer; it does not bear on
it *(R2-4)*.

**Q1. Do L7-C's two loader headers join `httpclient/impersonation/`?**
- **What it is.** `httpclient/BrowserProfile.h` (the loaded profile: its id, family, grade, deviations and three
  layers) and `httpclient/BrowserProfiles.h` (the JSON loader with its validation) are used by nothing but each
  other and `utf_baselib_h2profiles`; the loader reads the data model, not the other way round *(R1-12)*. They are
  impersonation-only.
- **If not:** impersonation is split across `httpclient/` and `httpclient/impersonation/`, and the new
  directory holds only the TLS pieces.
- **Risk, complexity and blast radius.** Two `git mv`s, a namespace change from `httpclient` to
  `httpclient::impersonation`, and `TestBrowserProfiles.h`'s qualifiers. It reaches only
  `utf_baselib_h2profiles`, since no library code calls them yet. L7-F, which will call them, has not landed, so
  it is cheaper now than after. *(As at the decision; L7-F landed on 2026-12-22.)*
- **The undecided part:** only whether. The shape is a move.
- **Recommendation: yes, move them**, so the directory is the impersonation part the goal names. It reverses if you
  read "the browser impersonation part" as the TLS layer's only.

**Q2. Should the cases that build a profile context skip below OpenSSL 3.5?** This is L7-B part 2's P3-2,
carried here.
- **What it is.** 13 of `utf_baselib_h2profiles`' cases build a profile context, which D2 refuses below 3.5. So
  on the deferred 1.1.1w run they fail by design. `openssl-1x-flavor-deferral.md` lists them as expected.
- **If not decided:** the record stands, and that run's reader sorts 13 designed failures from real ones.
- **Risk, complexity and blast radius.** Skipping is about 13 one-line early returns, or one helper, in one test
  module, and nobody here can run that path. Recording is text. Neither reaches library code.
- **The undecided part:** whether the 1.1.1w run should pass as run.
- **Recommendation: record (b), as now.** Nothing waits on that flavor, and a skip written now cannot be run here.
  It reverses if you want that run to pass clean as a plain build-and-run.

## 10. What this note leaves open

Nothing of its own. Revision 1's two open choices are settled by Round 1:
- **The hook's name** stays `createShapedAsioSslClientContext`. A distinct name keeps a greedy template out of an
  overload set with the remaining overloads.
- **The module for §6.2's cases** is `utf_baselib_http2`, in `TestTlsShapedClientContext.h` (§6.2). That reverses
  to `utf_baselib_security` if the Windows section measures `utf_baselib_http2` near the 40 MB target on
  `win-x86-*-debug` *(R1-5)*.

**Not taken:** Round 1's P-3, re-checking the verification parameters as well. No data path reaches them, so
§4.3's wording covers them, as it covers the chain-verification callback, which has no getter.

**Agreement: 2026-12-22.**
- **Reviewed:** revisions 1 and 2 by the sequential workflow's Opus reviewer, in two rounds
  (`http2-l0-state/l7/reviews/iso-unit-review.md`, "Round 1" and "Round 2").
- **Agreed by the reviewer** on revision 3: Round 2's R2-1 to R2-5 are folded as the review words them, and with
  them it has nothing further.
  - The maintainer's answers are recorded where they bear: §9's Q1 and Q2 (2026-12-21) and the dependency
    direction (2026-12-22, §5.1).
- **Agreed by the implementer**, who checked this revision against the review.
- **The unit is implemented to this note**, in §8's steps, as two commits (§8, by the maintainer's answer of
  2026-12-22).

## As built

Implemented 2026-12-22, to the note above, with these refinements. Evidence is under
`http2-l0-state/logs/l7/iso/`: `step1/` for the hook and its reds, `step2/` for the move and §6.3, `tier1/`, and
`gate/` for the whole suite.
- **R2-1's pair is red only against a hook in which nothing clears the queue** (§4.1, §4.2, §6.2). Boost.Asio's
  `context::context( method )` clears it too, first thing (`boost/asio/ssl/impl/context.ipp:68` in the dist's
  1.90), so a hook without its own clear stays green. The pair is red against one which also builds its context
  from a native handle, whose constructor does not clear (`:373`). The hook keeps its own clear, so that it does
  not rest on what Boost's constructor happens to do, and says so.
- **The re-check reads the error queue first**, then the level, the minimum version, the option bits and the TLS
  1.2 suites (§4.2 gives no order). So no later check's exception carries an error the shaper left as its cause.
- **Every other refusal is red against a hook without its check** (§8 step 1), and P-1's case is red against a
  hook which calls the shaper before step 2.
- **`TlsProfileContext.h`'s 3.5 block is private.** Only the threshold pair, `buildCipherListFromNames`,
  `isSupported( )` and `create( )` are public, the members `utf_baselib_h2profiles` calls. The moved code is
  verbatim but for its qualifiers and for comments whose "above", "below" or "step 1" named a place in
  `CryptoBase.h`.
- **Two edits are mechanical, done by script and checked**: re-nesting the five moved headers' bodies, which
  `git diff -w` shows as namespace lines only, and the pure deletions from `CryptoBase.h`, each range's boundary
  lines checked before anything was cut. Every other edit was made by hand.
- **§6.2's "as the module lists every case"** is "as 33 of the module's 35 cases have one". `notes.txt` also listed
  two `PeerCloseErrorCodes` recipes twice, since `c9c330e`; the duplicate is gone.
- **§8 step 3's `PreCompiled.h` count** is six, not eight: eight at `1ae4109`, less the two loader headers this
  unit moves.
- **The hook's 1.1.1 path compiles against a real 1.1.1** (§4.1, §6.2). Its two calls beyond what the region
  used are 1.1.1's, `SSL_CTX_set1_cert_store` and the getter `SSL_CTX_get_min_proto_version`. Against devenv5's
  OpenSSL 1.1.1k headers, which are on the development machine, the change's headers and the five cases compile
  clean at `-Werror` with the 1.x configuration's defines. Nothing was linked or run there; the 1.1.1w record has
  the details and what is still owed.
- **§6.3's comparisons:**
  1. `utf_baselib_h2profiles` at `1ae4109`, built in a scratch worktree, and at the change: every case the same
     but `TlsNameRules_PlainNameRuleIsTheBuildersRuleTests`, 128 to 96 assertions;
  2. the spike's diagnostic, adapted to the new names only and built as a temporary module: 21 hellos, whose
     `capture.py hello` summaries equal `spike/capture-py/`'s field by field;
  3. `utf_baselib_io`'s object, from the gate's trees: code, read-only data and data the same size at gcc debug and
     at clang release, and the debug sections smaller by 36,118 and 3,539 bytes (`step2/io-sections-*.txt`).
- **The whole-suite gate** ran at gcc debug and clang release against `1ae4109` (`gate/report-*.txt`). It found the
  five new cases and `PlainNameRule`'s 32 fewer assertions, and two things that are not this unit's:
  - `BaseLib_Base64UrlTests`' count moved at clang release, 16390 to 16396. The case sizes its buffers at random,
    the committed curated list names it, and the parent's own two gcc debug passes disagreed on it (16390, 16384).
  - `utf_baselib`'s `BaseLib_OSProcessTerminationStatusTests` aborted on both sides, so this gate is no evidence
    about it either way *(P3-1)*. The gate was launched in a form that leaves SIGINT ignored, which that case sends a
    child; it fails so at the parent's own binary, and passes there with SIGINT at its default
    (`gate/sigint-artifact-*.log`). Later gates launch through `http2-l0-state/gate-launch.sh`, which restores it
    (`review/r4-gate-launch-probe.log`).
- **Validation after the last edit:** `utf_baselib_h2profiles` and `utf_baselib_http2` rebuilt at gcc release and
  then clang debug, green with no warning, and `utf_baselib_h2profiles` 50 of 50 runs clean (`final/`); tier 1
  refreshed in the unit's commit.
- **Folded with the review's Round 3:** `ClientConnectionTaskBase.h`'s floor-check guard said 1.1.0 where
  `CryptoBase.h` has declared the check from 1.1.1 since L7-B part 2; it says 1.1.1 now, line for line, and a
  translation unit including it preprocesses to the same bytes (`review-r3/r35-proof.txt`).
