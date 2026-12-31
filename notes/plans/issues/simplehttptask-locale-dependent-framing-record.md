# `SimpleHttpTask` parses response framing through the global locale

**Found:** 2026-09-19, by the lane fixing the same class of defect in the new HTTP/1.1 codec
(`Http1Codec.h`). **Status:** FIXED 2026-12-24, in CS-18 (below). It was OPEN until then - pre-existing, in core
code, deliberately not fixed where it was found.
**Not introduced by the HTTP/2 work**, and not reachable from it: the new client does not use
`SimpleHttpTask`. *Decided 2026-12-21 by the maintainer: fixed after L8, as its own change-set gated on
the whole suite, with `str::ascii` (`core/StringUtils.h`), which the ASCII fold built.*
*Moved 2026-12-24 by the maintainer: it rides in CS-18, S8.1's core change-set, gated on the whole suite, which
moves the code it edits into rules the compatibility facade shares (`http/SimpleHttpResponseRules.h`), so that "not
reachable" above stops holding (`l8-s8-1-compatibility-facade-design.md` §3.5 and §3.8). CS-18 corrects this
record's site list and line numbers with the fix.*

*Fixed 2026-12-24, in CS-18's commit, on the whole-suite gate (the S8.1 note's §3.8 and §8 say what was built and
how it was validated).* The response is read by `http::SimpleHttpResponseRules`, and none of it reads
`std::locale( )`:
- names fold with `str::ascii`, and the charset upper-cases by the rules' own ASCII function;
- the field line's trim is the classic locale's six whitespace characters, not an OWS trim, since the line still
  ends in the CR `std::getline( )` leaves, and boost's trim stripped CR, VT and FF under the classic locale;
- a `Content-Length` is ASCII digits within `std::size_t`, read by the rules' own parse, not by `lexical_cast`;
- the two case-insensitive regexes were left as they were: they are static, made before `main( )` (the note's
  R3-2), and on Windows Boost.Regex's default traits read no `std::locale` at all (its code Round 2's CR2-1).

So under the classic locale nothing reads differently, but for one refusal which changed and one which is new. A
`Content-Length` its sign check passed and the cast refused now fails through the task's own
`UnexpectedException`, where it escaped as `bad_lexical_cast`. And `std::size_t`'s largest value, the task's own
mark for no `Content-Length`, is refused, where taking it let a short body pass as whole. "Not reachable" no longer
matters: the facade will read through these rules, fixed before it reads anything.

*Addendum, 2026-12-29, CS-42a of `../http2-full-review-implementation-plan.md`.* That was about what the task reads. A
locale which groups digits also kept every task of the library which connects or listens, this one included, from a port
from 1000 up: the port went to the resolver as "8,443" (`tasks/TcpBaseTasks.h`; finding 7 of
`http2-full-review-2026-12-27-record.md`). It is plain digits now. What this task writes, the `Content-Length` of a
request, still goes through the locale, and CS-38 fixes that.

*Addendum, 2026-12-30, CS-38 of the same plan.* It does no more: the `Content-Length` of a request is plain digits, and
so is the port which its `Host` has now.

One number was missing in all of the above: the status code. The task reads it from a stream (`doReadStatus( )`), which
takes the global locale, and not by the rules. Where that locale groups digits by a space, "200 OK" is no number to it,
and the task refused every response which has a reason phrase, as "HTTP status code is zero or invalid". The UTF-8
locales `fr_FR`, `ru_RU`, `pl_PL`, `sv_SE`, `cs_CZ`, `nb_NO`, `fi_FI` and `uk_UA` do so, with libc++ and with libstdc++.
The task reads the status line by the classic locale now. So no number which it sends, or takes from a response, goes
through the global one. Finding 7 has other parts, in the HTTP server (CS-39) and in the tunnel (CS-41).

## What is there

`src/include/baselib/http/SimpleHttpTask.h` parses a response using functions that take
`std::locale()`, so their behaviour depends on a global an embedder may install:

- `:808` — `utils::lexical_cast< std::size_t >( contentLength )` on the response **`Content-Length`**.
  This is the closest analogue of the defect just fixed: a **framing** field parsed through a
  locale-sensitive path. `lexical_cast` takes digit grouping from the global locale's `numpunct`, so
  what it accepts is a locale's to define.
- `:540`, `:773-774`, `:776`, `:784`, `:791`, `:815` — `str::to_lower_copy`, `str::trim`, `str::iequals`
  and `str::to_lower` on header names and values.
- `:1050` — `str::to_upper` on the charset `tryGetContentCharset( )` extracts.

*Corrected 2026-12-24, in CS-18: the line numbers had drifted, and are now those of the code CS-18 replaces
(`f998cd1`); the list adds `str::to_upper`, which it had missed. The two case-insensitive regexes, `:1063`
and `:1069`, are not on it: a `boost::regex` takes its locale when it is constructed, and these are static
members, made before `main( )` (`l8-s8-1-compatibility-facade-design.md` §3.8, R3-2).*

## Why it was not fixed where it was found

Three reasons, all of which still hold:

1. **It is core code on a path every existing user of `SimpleHttpTask` takes**, so by the rule this
   project already follows it lands as its own change-set, gated on the suite, rather than riding
   along with a slice of a feature.
2. **The lane's brief scoped it to `httpclient/`**, and widening a fix into a legacy client while
   two other lanes were writing in neighbouring files would have been exactly the collision the lane
   structure exists to avoid.
3. **Nothing in the HTTP/2 client reaches it.** `httpclient/Http1Codec.h` is a separate codec; this
   is the older task-based client. So this is a latent defect in existing code, not a gap in new
   work.

## What the fix would look like

The same shape as the one applied to `Http1Codec.h`: an ASCII-only OWS trim and an ASCII-only fold,
plus a digits-only check before converting `Content-Length` rather than handing it to `lexical_cast`.
`http::HeaderList` already exposes `equalsIgnoreCase`, `core/StringUtils.h` has the fold and the trim as
`str::ascii` (`to_lower_copy`, `is_ws`, `trim_ws_copy`), and `Http1Codec.h` has `isDigitsOnly` to copy the shape
from. *Corrected 2026-12-21, in the ASCII fold's unit: it had named `Http1Codec.h`'s own `isOws`, `trimOwsCopy`
and `toLowerAsciiCopy`, which are `str::ascii` now.*

**Whoever takes this should read the negative control in `Http1Codec_LocaleIndependenceTests`
first.** It shows how to install a hostile `ctype` facet, prove it actually perturbs the functions
under test so the case cannot pass vacuously, and compute inside the window while asserting outside
it. It also records a platform fact worth knowing before writing the test: libc++ short-circuits
`ctype<char>::is()` to false for every non-ASCII octet, so an obs-text spelling is not reachable
through a locale there, while libstdc++ indexes its table for all 256. A comma is reachable on both.

## The related seam, recorded here rather than lost

Six classes now carry a private copy of the same ASCII fold — `HeaderList`, `CookieJar`,
`ContentDecoder`, `HpackEncoder`, `Uri` and `Http1Codec`. Each arrived at it for the same reason and
each is correct, but the duplication is the kind that drifts. The generic home is `HeaderList`'s
public surface or a small ASCII companion beside `str`. Consolidating touches headers that several
slices are writing in, so it belongs to a quiet moment rather than to a layer in flight.
*Decided 2026-09-19: `str::ascii` in `core/StringUtils.h`
([`ascii-fold-consolidation-record.md`](ascii-fold-consolidation-record.md)), which rules out `HeaderList`'s
surface. Queued 2026-12-21 as its own unit, right after CS-11. Landed 2026-12-21, in that unit's commit,
across twelve headers by then; the record's "As built" says what landed.*

**Addendum, L2 second pass (2026-09-19), and its correction.** The second pass found that `Uri`
carried the ASCII fold for its reg-name host but still folded the scheme (`Uri.h:850`) and an IP
literal (`:735`) through `str::to_lower_copy`, and deferred them here for the same reason as
`SimpleHttpTask`. **That deferral was wrong on its own terms and both sites are now fixed**
(`cd01896`): `Uri.h` is not pre-existing core code. It was added by this work in `b2c0d3e`, neither
`core/PreCompiled.h` nor `core/BaseIncludes.h` names it, and every includer is an `httpclient/`
header or a test from this feature - so reason 1 above, the rule about core paths every existing
user takes, does not reach it. It was the same free fix the sibling classes got, and `Uri` now
carries `toLowerAsciiCopy` under the same name and signature as the others.

The reason they were called fail-safe also needs restating, because it matters to whoever fixes
`SimpleHttpTask`: **both `Uri` sites validate before folding**, so a perturbed locale cannot widen
what is accepted at all - it corrupts the normalized spelling that comes out, and the fail-safe is
downstream, where consumers compare against a known ASCII spelling which a corrupted one fails to
match. `SimpleHttpTask`'s `Content-Length` is **not** of that shape: `lexical_cast` parses and
converts in one step, so there the locale reaches the accept/reject decision itself. It is the more
urgent of the two, not the less.

Two things from `Uri_LocaleIndependenceTests` are worth copying, beyond what the `Http1Codec` control
already shows. Overriding `do_tolower` while keeping `classic_table()` sidesteps the
libc++/libstdc++ divergence entirely - that divergence affects only perturbations spelled through
the mask table, while a `do_tolower` override is a virtual the fold reaches on both. And one
perturbation rule may not reach every site: `'I'` is not a hexadecimal digit, so the Turkish rule
never reaches an IPv6 address, and the facet needs a second rule leaving the six hexadecimal
letters unfolded.
