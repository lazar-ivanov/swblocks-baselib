# L7-H — the vectors and the refresh procedure: design note

**Date:** 2026-12-24. **Status: landed 2026-12-24, in L7-H's one commit** (§8's As built): revision 8, agreed in
review Round 8, and the code agreed in its Round 2. **Both of §9's questions were taken on 2026-12-24, as
recommended, by the implementer** - Q1 (A), every value; Q2 (B), the browsers' fingerprints computed - after the
maintainer answered them with "Why are you asking me to decide in the first place if the correct recommended choice
is clear?" (LH4-2). Revision 8 folds Round 7's LH7-1: the opening keeps every frame before the first HEADERS, since
no SETTINGS acknowledgement can be among them (§3.1). Revision 7 folded Round 6's LH6-1, LH6-2, LH6-10 and LH6-11, as
worded; the rest of Round 6 is the refresh document's. It also settled the details the code needs, each marked
"revision 7": the first HEADERS pinned in each state, the connection's vectors read from one session, the sessions
set up no further, and each file's `profile` section (§3.1, §3.3). Revision 6 folded
Round 5's LH5-1, the plain terms at the top, and moved the refresh procedure into a document of its own, which the
maintainer asked for (§3.5). Revision 5 folded Round 4, LH4-1 to LH4-4;
revision 4 folded Round 3, LH3-1 to LH3-4, as worded.
Revision 2 folded
review Round 1, LH1-1 to LH1-11, as worded but for LH1-3's bullet, which it took further in two places that Round 2
agreed: the browser files carry the recording's hello as code points, from which the case computes, and Edge's is
Chrome 150's recording's (`http2-l0-state/l7/reviews/l7h-unit-review.md`). Q2 was put again with its cost corrected
(LH1-6), and its recommendation moved to (B). Revision 3 folds Round 2, LH2-1 to LH2-8, and its proposal P1.

**Why it exists:** the plan's L7-H row (S7.5, `notes/plans/http2-l7-execution-plan.md` §4.2). The plan gives L7-H no
design note. This one exists because the row leaves the vectors' shape open, as L7-E's row left its profiles' shape,
and L7-E's note settled that before its code.

**In plain terms** (the maintainer's questions of 2026-12-24; LH5-1).
- **What the vectors are.** Text files committed in `utf_baselib_h2profiles5/data/`: what the library sends for each
  built-in profile, written out literally. They are data, which every run compares the wire with, and not code.
- **Who writes them.** Nobody types them. Run with `-- --output-path DIR` (Boost.Test needs the `--`), the test
  module writes them itself, from the wire (§3.3; LHC1-1). The browsers' own values beside them,
  `browser-<family>.txt`, are written by `builtin_profiles.py` from the stored recordings. The one hand-kept piece is
  the generator's table of extension and version names to their code points (§5).
- **When they change.**
  - At each refresh of the built-in profiles, which the maintainer runs by hand when curl-impersonate publishes
    newer browsers: Chrome, Edge and Firefox about monthly, Safari about yearly (D10, the plan's §6). The
    `user-agent` and `sec-ch-ua` values move, and under Q1's (A) the header vectors move with them.
  - In a change-set which alters what is sent on purpose, to a profile or to the library. It re-pins them itself, so
    that its diff shows the change.
  - After an OpenSSL update, which may move the TLS vectors (§3.5, step 5).

  Otherwise they do not change, and a vector which fails is a change nobody meant.
- **How.** §3.5's procedure: one run in the pin mode, a review of the `git diff`, a second run to compare, and a
  commit. The whole refresh, every file it touches included, is written out step by step in
  `scripts/impersonation/refreshing-the-builtin-profiles.md`, which the maintainer asked for on 2026-12-24.

## 1. The goal

The row, and the slice it carries:
- **The vectors per profile.** S7.5 asks for "exact opening bytes from `Session`, the fingerprint string, header order
  per request kind, and the effective JA3/JA4 pinned against OpenSSL 3.5.x with the browser's own values recorded
  beside them" (`http2-implementation-plan.md`, S7.5).
  - They are pinned in two decoder states (D-L7-3, taken 2026-09-29).
  - They pin the profile's `accept-encoding` order, whatever the order the decoders were registered in (F17).
- **The `NotSupportedException` rule** asserted at version numbers either side of 3.5, as S3.4's test does, and the
  1.1.1w run, which stays owed (F14).
- **The version-string refresh procedure** (F15): what is re-captured, which JSON fields change, and which vectors
  re-pin. A refresh must not move the TLS or HTTP/2 vectors. Its owner was taken on 2026-12-23: the maintainer runs it
  by hand when curl-impersonate publishes a release with newer browsers (the plan's §6).

## 2. What exists today

- **`utf_baselib_h2profiles4`** (L7-E) puts each built-in profile through a session at a loopback wire peer. It holds
  the wire to the profile by rules the test works out: the TLS lists, the SETTINGS, the WINDOW_UPDATE, and each
  request's HEADERS, over HTTP/2 and over HTTP/1.1. **It pins no literal**, so a profile and the wire which changed
  together would pass.
- **`utf_baselib_h2profiles5`** (L7-G) holds each built-in profile's fidelity report to the wire: its JA3, JA4 and
  HTTP/2 fingerprint are the peer's own computation. It pins no literal either.
- **`utf_baselib_h2profiles3`** (L7-E) stores the sources, curl-impersonate v2.4.2, and holds the built-ins to them.
  - Three recordings carry the browser's own JA3, JA3N and Akamai HTTP/2 strings: Chrome 120's, Edge 120's and Firefox
    144's.
  - Chrome 150's and Safari 26.0.1's carry none.
  - None carries a JA4.
  - So only Firefox's built-in has the browser's own values at the profile's own version. Chrome's and Edge's
    recordings of those values are of version 120, and Edge's profile is derived (L7-E's §3.3).
- **The support rule is already asserted.**
  - S3.4's case asserts `TlsProfileContext::isSupportedOnOpenSslVersion( )` false at `0x10100000`, `0x30000000` and
    `0x304FFFFF`, and true at `0x30500000` and `0x40000000` (`utf_baselib_h2profiles/TestTlsClientContext.h:953-958`).
  - L7-F's `ClientSessionTls_BrowserProfileAnswersAsTheBuildSupportsTests` asserts that a session applies a profile
    where the build supports it, and refuses one with `NotSupportedException` where it does not
    (`utf_baselib_h2profiles2/TestSessionBrowserProfile.h:599-614`).
- **The profiles' half of the refresh** is written down already, in `scripts/impersonation/builtin_profiles.py`'s
  docstring: "A refresh is: a clone of the fork's new release; an edit of FAMILIES and EDGE, and of any text here
  which no longer holds; import, then generate; a review of both diffs; and the data directory's README.md brought up
  to date".
- **A test binary takes `--output-path`** (`utests/baselib/UtfArgsParser.h:326`), which `utf_baselib_parsing` uses
  to write a result file.

## 3. The design

### 3.1 What a vector is

**A vector is a value the library sends, written out literally and committed,** so that any change to what goes on
the wire is a diff which someone reads. Each is read off the wire: a session with the profile, at a loopback wire
peer, as in `h2profiles4` and `h2profiles5`. There are three kinds per built-in profile.
- **TLS:**
  - the JA3 string, its hash and the JA4 of the ClientHello the peer received, on OpenSSL 3.5.x;
  - and beside them, the browser's own values, from the generated `browser-<family>.txt` (§3.3): what its recording
    states at the profile's version, which is Firefox's JA3, its hash and JA3N alone (§2); and, under Q2's (B), the
    JA4 and JA3N computed from each recording's hello, and its JA3 where the recording does not permute its
    extensions (LH2-2).
- **HTTP/2:**
  - the fingerprint string, as L7-D renders it (S|WU|P|PS);
  - the opening's bytes before the first HEADERS frame, as hex: the preface, the SETTINGS, the WINDOW_UPDATE and any
    PRIORITY frames - every frame before the first HEADERS, as sent. No acknowledgement of the peer's SETTINGS can be
    among them: the first request's HEADERS rides the opening's own write, which the connection makes before it
    schedules its first read (`Http2ConnectionTask.h`, `pumpWrites( )` then `scheduleRead( )`), and the peer sends its
    SETTINGS only once it has read the preface (`TlsWirePeer.h`). One there would be a change in what is sent, and
    the vector shows it (LH7-1, which reverses revision 7's leaving one out);
  - the first HEADERS frame's flags and priority fields, and its header block's representation, field by field and
    without the values: each field's kind (indexed, or a literal with incremental indexing, without indexing or never
    indexed), the index its name or field takes, and whether its strings are Huffman-coded. It is pinned in each
    decoder state, since `accept-encoding`'s presence is part of the block (revision 7).

  That keeps the whole opening pinned while a version refresh moves none of it: the block's values are the header
  vectors', which change with the version strings, and its representation is the HTTP/2 vector's, which does not
  (LH1-1). Beside the vector goes the browser's HTTP/2 fingerprint, from the same generated file: the recording's
  Akamai string where it states one at the profile's version, which is Firefox's alone; and, under Q2's (B), the
  fingerprint rendered from each recording's opening (LH2-2).

  The TLS vectors and the opening are read from the HTTP/2 session with no decoder registered, and the case requires
  the other HTTP/2 session to have sent the same, since a decoder changes nothing below the header layer
  (revision 7).
- **Headers:** per request kind (navigation, fetch and subresource), over HTTP/2 and over HTTP/1.1, in each decoder
  state (§3.2). Each is the fields as the peer received them, in order, with the authority's port written as
  `{port}`, since the peer listens on an ephemeral one (LH1-2).
  - Over HTTP/2, the decoded HEADERS, pseudo-header fields included, so that their order is pinned with them.
  - Over HTTP/1.1, the head's field lines, with their casing, from a session which offers http/1.1 alone, as
    `h2profiles4`'s does.
  - The sessions are set up no further: no caller languages, initiator or caller header, so that the vectors are what
    a caller gets by default. `h2profiles4` holds the rules for the rest, the ladder and the initiator's walk
    (revision 7).

### 3.2 The two decoder states, and the registration order (D-L7-3, F17)

- **State A: no decoder registered.** `accept-encoding` is not sent (D9), and the vectors pin its absence. The report
  lists the deviation (L7-G); that is `h2profiles5`'s case already.
- **State B: a test decoder registered for each coding the profile's list names,** in the reverse of the profile's
  order: `gzip`, `deflate`, `br` and `zstd` for Chrome, Edge and Firefox, and the first three for Safari. Then
  `accept-encoding` goes out as the profile writes it, in its order, and the vectors pin that.
- Both states run on a session which is not strict, since a strict one sends the profile's list whatever is
  registered.

### 3.3 Where they live, and how they are pinned

- **In `utf_baselib_h2profiles5`, and not where the row put them** (`h2profiles` and `…2`, or `…3` for headroom):
  `…2` is closed to new slices, `h2profiles` and `…3` carry no session, and `h2profiles5` already pays for the session
  and the peer, so the cases add little object. The maintainer left a session module's size to the implementer on
  2026-12-23 ("if this comes up you make a decision"); §7 estimates the growth, and the matrix measures it (LH1-9).
- **One text file per profile, by family**, in the module's new `data/` directory: `vectors-chrome.txt`,
  `vectors-edge.txt`, `vectors-firefox.txt` and `vectors-safari.txt`.
  - Each file is a list of named sections, such as `tls.ja4`, `http2.opening` and
    `headers.http2.navigation.decoders`. It opens with `profile`, the profile's id, so that the file says which
    version of the profile it pins (revision 7).
  - The files are named by family, not by the profile's versioned id, so a version refresh changes their contents and
    not their names.
  - A `.gitattributes` beside `data/`, `data/** -text`, keeps it from line-end conversion, as `h2profiles3`'s does
    (LH1-8).
  - The case names each of its eight data files whole - the four vector files and the four `browser-<family>.txt` -
    as a string literal, since tier 1's C7 knows a data file as referenced only by its quoted name (LH2-7, LH3-2).
- **Comparing.** Each case builds its sections from the wire and compares each with the file's. A mismatch fails
  naming the section, and prints both values.
- **Pinning.** Given `--output-path` after a `--`, which Boost.Test needs to leave it alone, the cases write the
  files they built to that directory, rather than compare (LHC1-1).
  - A refresh runs the module that way, into `data/`, and `git diff` is the review.
  - So the generator of these committed files is the module itself, which is in the repository.
  - A pin run writes every file and then fails, naming what it wrote and asking for a comparison run, so that a run
    given `--output-path` for another module's sake can never pass these cases unseen (LH1-7). Three modules read
    that option already, each with its own meaning.
- **The browser's own values are generated, not pinned** (LH1-3). `builtin_profiles.py generate`, which reads the
  recordings, also writes `h2profiles5`'s `data/browser-<family>.txt`: the JA3, JA3N and Akamai string the profile's
  own recording states, which only Firefox's does (§2); and, under Q2's (B), that recording's hello as code points,
  with GREASE as `0x0a0a`, and its ALPN protocols as strings (LH3-3), and its opening's SETTINGS, WINDOW_UPDATE and
  pseudo-header order. From those the case
  computes the browser's JA4 with `TlsClientHello::computeJa4( )`; its JA3N with `computeJa3String( )` and
  `computeJa3Hash( )` over the extensions sorted, and its JA3 unsorted where the recording does not permute them; and
  its HTTP/2 fingerprint with `Http2Fingerprint::render( )` (LH2-3). Where the recording states a value as well, the
  case asserts that the computed one equals it (P1). Edge's file is Chrome 150's
  recording's, since Edge's profile takes its TLS and HTTP/2 layers from Chrome's (L7-E's §3.3), and it says so.
  `check` and the pytest drift check hold these files as they hold the header. The case reads them and writes them
  beside its vectors in the failure output and the log; the pin mode never writes them.

### 3.4 The `NotSupportedException` rule

**It is asserted already** (§2): the predicate at version numbers either side of 3.5, which is S3.4's case; the
session refuses through that predicate (`ClientSession.h:3322`), so its rule is the same one, which is what F14
asked of L7-H; and the session's answer on this build, which is L7-F's case (LH1-11). L7-H adds no case for it. The
1.1.1w run stays owed (F14), in `openssl-1x-flavor-deferral.md`.

### 3.5 The refresh procedure (F15)

**A document of its own, `scripts/impersonation/refreshing-the-builtin-profiles.md`,** beside the tools it runs,
which writes the whole refresh out step by step, with every file it touches. *(Revision 6: revision 5 put the
procedure in a section of `utf_baselib_h2profiles3/data/README.md`. The maintainer asked on 2026-12-24 for a document
describing the procedure in full; the README, the generator's docstring and `scripts/impersonation/README.md` will
point to it (LH6-10).)* Its steps, in outline:
1. **Re-capture:** clone the fork's new release outside the repository, as data which stays untrusted.
2. **The profiles:** edit `FAMILIES` and `EDGE` if the cited files changed; then `import`, `generate` and `check`.
   `generate` stops on any code point, extension or field it does not know, and what it stops on is edited before it
   runs again: a new extension goes into `EXTENSIONS`, and under Q2's (B) into the table with its code point, and such
   a refresh is step 5's (LH3-4, LH4-4). Build and run `utf_baselib_h2profiles3`, whose match check holds the
   built-ins to the new sources. Update the
   hand-written pins - the ids and the citation in `h2profiles`' `TestBrowserProfiles.h`, the recordings' names and
   each family's target in `h2profiles3`'s `TestBuiltinProfileSources.h` (LH6-2), and the release, commit and parts
   in the impersonation pytest file -
   and `README.md`, which that file and `h2profiles3` hold to the new release and commits (LH1-4).
3. **The vectors:** build and run `utf_baselib_h2profiles5`.
   - The header vectors fail where the version strings moved.
   - The TLS and HTTP/2 vectors must pass unchanged.
4. **Re-pin** with `--output-path` into its `data/`. Then review `git diff`: only the `profile` section's id and the
   header sections may change, and in those only the values which carry a version; and the generated
   `browser-<family>.txt`, where the new recording
   moved them. Then build the module, which copies `data/` to its build directory, and run it again to compare; and
   refresh tier 1, whose C7 holds every data file's content.
5. **Anything which moves beyond the version-carrying values means the refresh is not a version-string refresh:** a
   TLS or HTTP/2 vector, a header value which carries no version, or a JSON field the paragraph below does not name.
   The browser changed what it sends, and the change is reviewed as a profile change, with its deviations and grade,
   before it is pinned. A JSON field can move while no vector does, since a recording can change in what the library
   never sends: an extension a deviation names, or a SHA-1 scheme which security level 2 keeps out of the hello. A
   vector which moves after an OpenSSL update also means the refresh is not a version-string refresh, and the change
   is reviewed as that update (LH2-1, LH3-1).

**Which JSON fields a version-string refresh changes:** the profile's versioned id; the version-carrying header
values, which are `user-agent`, and `sec-ch-ua` in Chrome's and Edge's profiles; the source citations, with their
patch line ranges; and Edge's two derived deviations, which name Chrome's version. The header's comments name the
release and the versions too (LH6-1). Nothing else: a change to any other field is step 5's profile change, whether a
vector moves or not.

## 4. The alternatives

- **Vectors as C++ literals in the test header,** edited by hand from a failure's output. That is simple, but a
  monthly refresh re-pins about 48 header vectors by copying, which the pin mode does in one run.
- **Vectors computed from the session's own functions** (`SessionHeaders::buildRequestHeaders( )`, a ClientHello
  written to a memory BIO) rather than read off the wire. That is a lighter module, but it pins what the session
  builds, not what the drivers send: HTTP/2 drops `Host` and `Connection`, and HTTP/1.1 adds `Host` and
  `Content-Length` and drops a TE.
- **A new module** for the vectors. It is a clean separation, at about 30 MB of a64 clang debug paid again - the
  floor of a module which names the TLS session (LH1-10) - for no case that needs it.

## 5. Where the code goes

- `src/utests/utf_baselib_h2profiles5/TestProfileVectors.h`, new, appended to the module's include block.
- `src/utests/utf_baselib_h2profiles5/data/`, new: the four vector files and the four generated
  `browser-<family>.txt`; and `src/utests/utf_baselib_h2profiles5/.gitattributes`, `data/** -text`, as
  `h2profiles3`'s (LH1-8).
- `src/utests/utf_baselib_h2profiles5/notes.txt`: a recipe per new case.
- `scripts/impersonation/refreshing-the-builtin-profiles.md`, new: the procedure (§3.5); and a pointer to it in
  `src/utests/utf_baselib_h2profiles3/data/README.md` and `scripts/impersonation/README.md`.
- `scripts/impersonation/builtin_profiles.py`: `generate` and `check` cover `browser-<family>.txt`, and under Q2's
  (B) a table of the recordings' extension and version names to their code points; its docstring points to the
  refresh document (LH6-10). And `scripts/tests/test_impersonation_builtin_profiles_unit.py`, which drift-checks them
  (LH2-5).
- No library code changes.

## 6. Tests

In `utf_baselib_h2profiles5`, one case per built-in profile, by family: `ProfileVectors_ChromeTests`,
`ProfileVectors_EdgeTests`, `ProfileVectors_FirefoxTests` and `ProfileVectors_SafariTests`, whose common prefix the
refresh document's pin run selects (LH6-11). Each case runs one session per state and
protocol at a loopback wire peer: the three request kinds over HTTP/2 and over HTTP/1.1, in states A and B. It
compares or writes the profile's vector file.
- **The controls, each red on what it pins:**
  - a vector file with one value changed, in each kind of section;
  - the session's `accept-encoding` taken in the order the decoders were registered rather than the profile's (a
    control on `SessionHeaders::acceptEncodingValue( )`), which state B's reverse registration turns red - the F17
    property;
  - and, as a check rather than a control, a pin run into a scratch directory, which fails as §3.3 has every pin run
    fail, and whose files equal the committed ones byte for byte: the pin mode writes what the comparison reads
    (LH2-6).

## 7. Sizes

`utf_baselib_h2profiles5` is 49.33 MiB at a64 clang debug. The new cases reuse its session, peer and decoders, so
the growth should be under 1 MiB; the matrix measures it. That keeps it inside the line the maintainer drew for a
session module on 2026-12-23, "if it fits without breaching 65K - 70K that's fine too", by the x86 estimate.

## 8. The steps, and their validation

One unit and one commit, with no library code, so no whole-suite gate. By the L7 plan's §3:
- clang debug through the review loop, and `h2profiles5` once at gcc release before the first round;
- before the commit, `h2profiles5` and `h2profiles3`, whose README gains a pointer to the refresh document, at gcc
  release and then clang debug; and the impersonation pytest file, which holds that README and the generator's
  docstring (LH1-5). The README may still name no 40-hex string but the two commits, by those checks (LH6-10);
- 50 runs of `h2profiles5`, and tier 1 refreshed;
- a Windows section: the vectors on every flavor, since a TLS vector is pinned against one OpenSSL build.

### As built (2026-12-24)

- **The cases.** `utf_baselib_h2profiles5/TestProfileVectors.h` holds the four `ProfileVectors_*` cases.
  - Each puts its profile through four sessions at the wire peer: over HTTP/2 and over HTTP/1.1, each with no
    decoder registered and with the profile's codings registered in reverse.
  - Each session sends the three kinds. From what the peer received the case builds its family's 20 sections, holds
    the committed file to them, and logs the browser's fingerprints beside ours.
  - They reuse L7-G's wire readers, `fieldsOf( )` and `openingOf( )`, by including its header rather than copying
    them.
- **The files.**
  - `data/vectors-<family>.txt` was pinned by the pin mode at a64 clang debug, against OpenSSL 3.5.4. Chrome's and
    Edge's are 258 lines, Firefox's 224 and Safari's 204. The same files hold at gcc release.
  - `data/browser-<family>.txt` is written by `generate`.
- **What the gap shows**, from the log on this build:
  - **Every family's HTTP/2 fingerprint is its browser's, string for string.** Firefox's recording states its own,
    and P1 holds the computed one to it.
  - **JA4's cipher part is the browser's for Chrome, Edge and Firefox.** Safari's differs by the three suites the
    linked OpenSSL compiles out: 17 against 20.
  - **The extension counts and the last part differ in every family,** by the extensions the deviations name. Chrome's
    is `t13d1513h2` against the browser's `t13d1516h2`, and Firefox's `t13d1713h2` against `t13d1717h2`.
- **Found by the code, and folded:**
  - **Boost.Test 1.90 refuses `--output-path` unless it follows `--`.** It reads it as a misspelt `--output_format`.
    The refresh document's step 9 and §8, this note, the module's `notes.txt` and the header comment pass
    `-- --output-path` (LHC1-1).
  - **A check beyond §3:** the walk of the first HEADERS block must produce as many field lines as HPACK decodes from
    that block.
  - **Put to the maintainer, since it is not L7-H's:** 37 recipes in 7 other modules' `notes.txt` pass the tests'
    own options without the `--`, which Boost 1.90 refuses. *Taken 2026-12-24 by the maintainer, "Fix all 37, after
    S8.1", and landed that day as CS-19: 38 recipes, since the count had missed one whose option was in brackets; and
    blobtransfer2's two lose a `--keyspace` which no parser defines. devenv3 to devenv6 take the `--` as devenv7 does.
    devenv2's Boost 1.58 does not: it hands every token it does not know to the test, the `--` among them, and the
    test's own parser ends its options at the `--` and drops what follows. So there these recipes, the nine which had
    the `--` already, and `Tasks_ReactiveUnsubscribeFromCallbackTests`' child run without their options - read from
    Boost's sources, not run. Recorded rather than fixed: `Utf.h`'s `main( )`, which already handles the `--`, can
    drop it below Boost 1.60 once a devenv2 host is to run the suite.*
- **Validation.**
  - **Controls** (`http2-l0-state/l7/l7h-reds.sh`; evidence in `logs/l7/l7h/reds/`, run again in full on the
    reviewed tree):
    - a changed value in each kind of section, a missing section, an extra one, the comment, and a missing file:
      each turns the expected case red, and names what moved;
    - P1: a stated value which is not the computed one, and a wrong transcription of the hello, each turn Firefox
      red;
    - a changed hello in a recording which states nothing stays green, as Q2's record says;
    - the session's `accept-encoding` in the order the decoders were registered turns all four red, in their
      decoders sections;
    - the pin check: all four cases fail, saying what they wrote, and the files equal the committed ones byte for
      byte.
  - **The final matrix:** `h2profiles5` and `h2profiles3` at gcc release and then at clang debug, 18 of 18 and 7 of
    7 at each, with no warning.
  - **The pytest file:** 68 passed, 14 of them new.
  - **50 runs:** 50 of 50 clean, at 2925 assertions each, of the matrix's clang debug binary.
  - **Tier 1:** before the refresh, exactly the four cases ADDED, the namespace `profilevectors` ADDED, and
    `h2profiles3`'s README's content CHANGED; after it, PASS. `check_split.sh` is GREEN.
- **Sizes.** `h2profiles5` is 52,557,032 B (50.12 MiB) at a64 clang debug, 0.79 MiB more than at L7-G. By the plan's
  ratio that is about 57.6 to 62.7 MiB on x86 (inferred), inside the line the maintainer drew for a session module.
  At gcc release it is 119,941,496 B (114.39 MiB), which no gate reads.

## 9. Questions for the maintainer

Both were put to the maintainer on 2026-12-24 and taken as recommended, by the implementer; each one's last bullet
records how, and what would reverse it (LH4-3). The maintainer then asked whether the vectors are hard-coded, who
updates them, when, and how; "In plain terms", at the top, is the answer (LH5-1).

**Q1. What a header vector pins.**
- **What it is.** A header vector can pin every field's value, or the fields' names and order with only the values
  which carry no version.
- **If it is not decided,** the header vectors cannot be written: the choice is their content.
- **Risk, complexity and blast radius.** Test-only, in one module.
  - (A) is every value. Each version refresh re-pins about 48 header vectors, in one pin run, reviewed as a diff.
  - (B) is names, order and the version-free values. A version refresh re-pins nothing, and the version-carrying
    values stay pinned only by `h2profiles3`'s match check. But the list of version-carrying fields is itself kept by
    hand, and a field missing from it shows as a spurious failure at the next refresh.
- **The undecided part:** (A) or (B).
- **Recommendation: (A).** The vectors exist to show any change in what is sent, and a refresh is a reviewed diff
  anyway. It reverses to (B) if you want a version refresh to leave the vectors untouched.
- **Taken 2026-12-24, (A), as recommended, by the implementer.** Put to the maintainer, who answered both
  questions: "Can you explain more details about these choices and what are the ramifications? Why are you
  recommending what you are recommending? Why are you asking me to decide in the first place if the correct
  recommended choice is clear?" The ramifications were explained in reply, and both were taken as recommended. This
  choice is not close: (A)'s cost is one pin run in a refresh which reviews diffs anyway, and (B)'s saving comes with
  a hand-kept list. It reverses as above if the maintainer prefers (B) (LH4-2).

**Q2. The browser's own fingerprints, where no recording states them.** *(Put again in revision 2, LH1-6: revision 1
costed (B) as a ClientHello writer, which it does not need, and recommended (A) on that cost. Widened in revision 3,
LH2-2, to every fingerprint a recording determines.)*
- **What it is.** S7.5 records the browser's own values beside ours, so that the gap is visible (design §6.7). The
  recordings carry a JA3, JA3N and an Akamai string for Firefox 144 at the profile's version, and no JA4 for any
  family (§2).
- **If it is not decided,** the vectors record only what the recordings carry.
- **Risk, complexity and blast radius.** Test-only.
  - (A) records what the recordings carry, and says what they lack. Only Firefox has any browser value at its
    version, and no family has a JA4.
  - (B) computes from each recording every fingerprint its fields determine:
    - the JA4, through `TlsClientHello::computeJa4( )` on a hello filled from the recording;
    - the JA3N, and the JA3 where the recording does not permute its extensions, through `computeJa3String( )` and
      `computeJa3Hash( )`;
    - and the HTTP/2 fingerprint, through `Http2Fingerprint::render( )` on the recording's SETTINGS, WINDOW_UPDATE
      and pseudo-header order.

    It needs a table of the recordings' extension and version names to their code points, and no ClientHello
    writer, since the recordings give the rest already: the suites, groups, schemes and point formats as code points,
    and the ALPN protocols as strings (LH3-3, LH4-4). Every family then has its browser's JA4, JA3N and
    HTTP/2 fingerprint at the profile's version, Chrome's and Safari's included, whose recordings carry no
    third-party values. Edge's are Chrome 150's, as its profile's TLS and HTTP/2 layers are (L7-E's §3.3; LH2-4).
    Chrome's and Edge's JA3 is not computed, since a Chromium recording's extension order is one sample of a
    permuted order; it stays where a recording states it.
- **The undecided part:** (A) or (B).
- **Recommendation: (B),** with the gap shown as numbers for all four families, in all three fingerprints. It
  reverses to (A) if you want only values a recording states.
- **Taken 2026-12-24, (B), as recommended, by the implementer,** on the same exchange as Q1's. It delivers what S7.5
  and design §6.7 ask - the gap visible - for all four families rather than one. Its cost is small: the table, the
  files' format and the case's computation once, and a table entry at a refresh which brings a new extension (§3.5,
  step 2). The browser values are informational: no vector compares them, so a wrong transcription cannot make a
  vector pass or fail. It can mislead a reader, and P1's assertion fails the case where the recording states the
  value, which today is Firefox's alone. It reverses as above if the maintainer prefers (A) (LH4-1).
