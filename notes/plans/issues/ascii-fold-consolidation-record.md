# The ASCII fold and whitespace trim go in `core/StringUtils.h`, as `str::ascii`

**Decided:** 2026-09-19, by the maintainer. **Status:** IMPLEMENTED 2026-12-21, as its own unit after
the shared error raiser's, in that unit's one commit, on the whole suite at gcc debug against the
parent and at clang debug, as its "Validation" says; what landed is under "As built" at the end. It
was scheduled after L4, which had landed, and on 2026-12-21 it was queued as its own unit. Nothing
was blocked on it. The sections before "As built" are the record as decided, and describe the code
before it.

Companion to `notes/plans/issues/http2-error-raiser-consolidation-record.md`, which settles the same
kind of question inside `http2/`. This one is the seam recorded in
`simplehttptask-locale-dependent-framing-record.md`.

## What is duplicated, and how far it has already drifted

Three helper families. **Two of the three have already drifted in name**, which is why this is not a
hypothetical tidy-up:

| Family | Copies | Names |
|---|---|---|
| Char fold `char -> char` | 4 | `toLowerAsciiChar` (`http/HeaderList.h:223`) vs `toLowerAscii` (`httpclient/CookieJar.h:228`, `httpclient/ContentDecoder.h:445`, `core/Uri.h:213`) — **drifted** |
| String fold `string -> string` | 4 | `toLowerAsciiCopy` (`httpclient/Http1Codec.h:1211`, `CookieJar.h:233`, `http2/HpackEncoder.h:308`, `core/Uri.h:238`) — consistent |
| Whitespace trim | 2 | `trimOwsCopy` (`Http1Codec.h:856`) vs `trimOws` (`CookieJar.h:270`) — **drifted** |

`Http1Codec.h` also carries `isOws:833` and `isDigitsOnly:765`.

Each copy arrived for the same reason - `str::to_lower_copy` is `boost::to_lower_copy` and folds
through `std::locale()`, a process-wide global an embedder may replace - and each is correct.

## The decision

**`core/StringUtils.h`, in a nested `str::ascii` namespace.**

1. **The two folds become `str::ascii::to_lower_copy`**, char and string overloads. Eight copies
   collapse to two functions.
2. **The whitespace pair goes to core too, named for what it does rather than for the RFC that
   wanted it**: `str::ascii::is_ws` and `str::ascii::trim_ws_copy`. They are pure "strip SP and
   HTAB"; the only thing HTTP about them is the name. An HTTP caller may keep a one-line `isOws`
   alias where the RFC vocabulary is worth having at the call site, documenting that RFC 9110's OWS
   is exactly SP and HTAB.
3. **`isDigitsOnly` stays put.** One copy, nothing to consolidate.

## Why `core/StringUtils.h`

- **`StringUtils.h:55` is literally where `str::to_lower_copy` is re-exported from boost** - the
  exact function all six classes had to stop using. The ASCII alternative belongs beside the
  locale-bound one it replaces, so anyone reaching for one sees the other. That adjacency is the
  point: this whole defect class was "someone reached for the obvious one and got the locale".
- **Zero new include edges.** All six classes already use `str::`, so all six already reach it.
- It is `core/`, so every layer above can use it.

**The nested namespace is deliberate.** `str::ascii::to_lower_copy( s )` differs from
`str::to_lower_copy( s )` by exactly one qualifier, so the call site *shows* which was chosen and a
reviewer knows it is locale-independent without opening anything.

## Two homes that were considered and rejected

**`http::HeaderList`'s public surface** - the seam note's original suggestion. **Ruled out by
layering, twice over.** `core/Uri.h` carries two of these folds, so a fold living in `http/` would
make `core/` depend on `http/`, which is backwards and which nothing in `core/` does today. And
`httpclient/CookieJar.h` depends on **`core/` only** - its includes are `Uri.h`, `TimeUtils.h`,
`OS.h`, `BaseIncludes.h` - so it would gain an `http/` edge it does not have.

**A new `core/AsciiUtils.h`.** It would avoid growing a 1391-line header that every translation unit
compiles, but nothing includes it, so all six would need a new include, and it loses the adjacency
to `to_lower_copy` that makes the right choice visible.

## The cost, stated honestly

`StringUtils.h` is core and reaches **every translation unit**, so by this project's rule this is a
core change and **lands as its own change-set gated on the whole suite** - unlike the `Globals.h`
consolidation, which is `http2/`-only.

What makes that cheap rather than risky: the core half is **purely additive** (new names, nothing
existing touched) and the six-class half is **purely subtractive with identical behaviour**, so the
gate should show no pre-existing case moving at all. Roughly +40 lines in core, -60 across six
headers.

## Two things for whoever implements it

- **The copies do not agree on idiom.** `Uri::toLowerAscii` compares `char` directly while
  `HpackEncoder::toLowerAsciiCopy` casts to `unsigned char` first. Both are correct for ASCII today -
  a negative `char` fails `>= 'A'` either way - but **the `unsigned char` form is the one to keep**,
  since it stays correct if anyone later compares against a value above 127.
- **Grep for tests asserting on the helpers by name** before starting. Several of these have
  locale-independence cases with hostile `ctype` facets pointed at them
  (`Http1Codec_LocaleIndependenceTests`, `Uri_LocaleIndependenceTests`); those cases must end up
  pointed at the shared function, not deleted with the private copy.

## Timing

Same window as the error raiser: **after L4**, when no lane is writing in these files. The seam was
recorded rather than fixed in the first place because closing it mid-layer would have conflicted
with lanes writing in neighbouring code for no gain.
*2026-12-21: that window is open - L4 has landed, and since 2026-12-20 the units run one at a time with
no lanes - and the change-set is queued as its own unit, right after CS-11 (the status line above).*

## As built, 2026-12-21

**The shared functions** are `str::ascii` in `core/StringUtils.h:59-129`, directly after
`using boost::to_lower_copy` and its siblings, with a comment saying why they exist:

- `to_lower_copy( char )`, in the `unsigned char` form, and `to_lower_copy( const std::string& )`;
- `is_ws( char )`, SP and HTAB only;
- `trim_ws_copy( const std::string& )`.

All four are `inline` at namespace scope, like the rest of `StringUtils.h`'s functions.

**The copies were twelve headers, not six.** Five came after this record was written, with L4 to L7:

- `httpclient/BrowserProfiles.h`, whose copy nothing called;
- `httpclient/ClientSession.h`, a char fold, a string fold and a trim;
- `crypto/TlsNameRules.h`, a char fold;
- `httpclient/Http1ConnectionTask.h` and `http2/Http2ConnectionTask.h`, an `isOws` each.

`http/HeaderList.h` also had `isSpaceOrTab`, and `http2/Session.h`, the twelfth, had both an
`isSpaceOrTab` and an inline fold, whose comment said it was waiting for this change-set. All of
them are gone. Each call site calls `str::ascii` directly, and no class keeps an `isOws` alias. The
other inline copies went the same way:

- `Http1Codec`'s obsolete-folding scanner tested SP and HTAB by hand;
- `ClientSession`'s Content-Encoding count trimmed by hand.

Three of the copies were not private: `HpackEncoderT::toLowerAsciiCopy` and
`Http2ConnectionTaskT::isOws` were public, and `Http1ConnectionTaskT::isOws` protected. None had a
caller outside its own header, so they went with the rest.

**Left as it was:**

- the class-specific comparisons, `HeaderList::equalsIgnoreCase` and `lessIgnoreCase`, `CookieJar`'s
  `equalsIgnoreCaseAscii`, `ClientSession::equalsIgnoreCase` and `Session::equalsAsciiToken`, which
  now fold through `str::ascii`;
- `ContentDecoderRegistry::normalizeCoding`, which is public and now forwards;
- `hasUpperAscii` (`HpackEncoder.h`, `Session.h`), a test and not a fold;
- `isDigitsOnly`, as decided;
- the test tree's own copies, in `src/utests/`.

**The record's "zero new include edges" was wrong, and the maintainer kept the decision.**
`http/HeaderList.h` and `http2/HpackEncoder.h` did not reach `StringUtils.h` - their `str::` was in
comments - and neither did `crypto/TlsNameRules.h`. Put to the maintainer on 2026-12-21:

- the measured cost was about 17,600 preprocessed lines, or 9%, for a translation unit including one
  of the three alone;
- it was nothing in this repository's builds, where every translation unit that includes one of the
  three already reached it.

**Taken: (A)**. The three include `core/StringUtils.h`. The other nine, `Session.h` among them,
reach it through headers they already include.

**The two cases the record names** are unchanged, and still exercise the fold and the trim through
their classes: `Http1Codec_LocaleIndependenceTests` and `Uri_LocaleIndependenceTests`. The shared
functions have their own two cases, in `utf_baselib_utils/TestStringUtilsAscii.h`:

- `StringUtilsAscii_FoldAndTrimTests`, over every octet;
- `StringUtilsAscii_LocaleIndependenceTests`, under a hostile facet built the way those two build
  theirs. Its negative control requires that `str::to_lower_copy` and `str::trim_copy` are
  perturbed before it asserts that `str::ascii` is not.

Both are green at clang debug, which uses libc++, and at gcc release, which uses libstdc++. The
module was 26.0 MB at a64 gcc debug before them, and is 26.3 MB with them (27,585,688 bytes), well
under the target.

**The cost** is 72 lines in `core/StringUtils.h`, against the roughly 40 estimated, and the twelve
headers are 208 lines shorter, against the roughly 60 estimated.

**Validation, before the commit.** Every module has an object that includes `core/StringUtils.h` (the
build's `.d` files), so the plan was the whole suite in every cell. On 2026-12-21 the maintainer cut
it, for this change only, to what had run by then, and the unit commits on that:

- **the whole suite at gcc debug**, the gate's first half, against the parent `9820246`. Its only
  differences are the two new cases, registered and run, and two assertion counts that vary from run
  to run at the parents too: `BaseLib_Base64UrlTests` and
  `IO_MessagingClientObjectDispatchTcpDispatcherTests`, which pass in every capture;
- **the whole suite at clang debug**, run while the review went on: 58 of 59 modules exit 0, and
  `utf_baselib_jni` has its exit 200 at teardown, as at the parent. The one `src/` change after it
  is a comment, two lines for two;
- **`utf_baselib_utils` and `utf_baselib2` at gcc release**, the two modules whose tests the unit
  changes;
- **Tier 1**, `utf_inventory.py --compare` against the committed baseline. It reported the two new
  cases and the test's helper namespace, which a new test file adds by construction, and nothing
  else. The baseline is refreshed with them, in this commit.

Not run, by that decision: the gate's clang release half and the whole suite at gcc release, each
stopped part-way through its build, and a second run at clang debug. Before it was stopped, the gcc
release build had compiled and linked 28 of the 29 modules that include one of the twelve headers,
with no error or warning line. The 29th, `utf_baselib2`, had been built and run whole at gcc release
above. So every module the change can affect compiled at `-O3 -Werror`; only the runs of 28 of them
at gcc release are missing.
