# CS-15 — a caller's `Accept-Encoding` went out when the session's was empty: record

**Date:** 2026-12-23. **Status:** taken by the maintainer on 2026-12-23, "Now, own change-set": a core change-set,
gated on the whole suite, before L7-G's note. Found while mapping the code L7-G's report draws on. **Landed
2026-12-23, in its one commit (§4's As built).**

## 1. The defect

Its lines are cited at `2c73b28`.

- **Where.** `httpclient/ClientSession.h`, `SessionHeadersT::buildRequestHeaders( )`. The profile's `accept-encoding`
  default was placed only when the session's value was non-empty (`:866-876`). `acceptEncodingValue( )` (`:667-693`)
  is empty when no coding is registered and the session is not strict - design §6.5's "with no decoder registered (D9)
  the header is omitted", which is today's default. The caller's own headers then go out unless placed (`:928-942`),
  so a caller's `Accept-Encoding` went out, where `callerHeaderPlacement` puts a caller's header.
- **The rule it broke.** The function's own doc (`:814-816`): a caller's value wins for a computed name "except
  accept-encoding, which is always the session's"; and the L7-F note's R1-9 (`l7-f-wiring-design.md` §3.7, and its
  test list: "a caller's value against each computed name: it wins, except for `accept-encoding`").
- **What it did,** on a session with a browser profile, not strict, and no decoder registered:
  - the request carried the caller's value where the profile sends none - a header the profile does not describe,
    at the caller's placement rather than the browser's;
  - a body the server coded by it came back undecoded, since `decodeBody( )` hands back any coding it cannot decode
    with the body as it arrived. A session which is not strict advertises only the codings it can decode - none
    while no decoder is registered - and an absent field leaves a server free to code (RFC 9110 §12.5.3; astra H29),
    so the rule rests on R1-9, not on decodability.
- **Why no test caught it.** `SessionHeaders_CallerValueWinsExceptAcceptEncodingTests`
  (`utf_baselib_h2profiles2/TestSessionHeaderValues.h:433`) registers `gzip`, so the session's value is never empty
  there.

## 2. The fix

The profile's `accept-encoding` default is placed whatever its value, so a caller's own `Accept-Encoding` never goes
out on a session whose profile marks it: not beside the session's value, and not instead of the session's choice to
send none. A caller's `identity` is dropped too: the session sends none, which RFC 9110 §12.5.3 leaves any coding
free to answer, and a coding it cannot decode comes back labelled. Unchanged:
- strict mode, which sends the profile's list exactly;
- a profile kind with no `accept-encoding` default, where the session claims nothing and a caller's goes out as any
  caller header does;
- a session with no profile, which sends the caller's headers as written.

## 3. The test

The same case gains the empty row: the same caller headers with no coding registered, not strict, give no
`accept-encoding` at all; and strict, the profile's list, with the caller's dropped. The row is red at `2c73b28`'s
`ClientSession.h`: the control, this tree with the fix taken out, whose file is byte-identical to the parent's
(`http2-l0-state/logs/l7/cs15/reds/`). `utf_baselib_h2profiles2` is closed to new slices, and this extends the rule's
own case rather than adding one.

## 4. Validation

A core change-set, by the L7 plan's §3:
- clang debug through the review loop, and the module whose case changes, `utf_baselib_h2profiles2`, once at gcc
  release before the first round;
- before the commit, the modules whose objects carry `buildRequestHeaders( )`, read by symbol, at gcc release and
  then clang debug;
- the whole-suite gate, gcc debug and clang release, against a composite baseline: CS-14's change captures
  (`http2-l0-state/logs/l7/cs14/gate/`), which are `5246f80`'s tree, with L7-E's four modules captured at `2c73b28`
  (`http2-l0-state/logs/l7/l7e/matrix-cs15-base/`), since L7-E changed nothing else;
- 50 runs of `utf_baselib_h2profiles2`, and tier 1 refreshed.

*As built (2026-12-23):*
- the row is red at the parent's `ClientSession.h` (§3);
- the 8 modules whose objects carry `buildRequestHeaders( )` - `utf_baselib_h2profiles2` and `h2profiles4`, and
  `utf_baselib_httpclient`, `httpclient4`, `5`, `6`, `9` and `10` - are green at gcc release and then clang debug: 151
  of 151 cases, with no warning;
- the whole-suite gate, gcc debug and clang release, against the composite baseline: nothing moved but the extended
  case, from 1 assertion to 3. 1265 of 1265 cases pass in each, and `utf_baselib_jni` exits 200 at teardown on both
  sides, as at the parent;
- `utf_baselib_h2profiles2` is 50 of 50 clean. Its object is 53,649,200 B at a64 clang debug (51.16 MiB), 4,664 B
  over L7-E's, and 120,877,800 B at gcc release (115.28 MiB). Tier 1 is refreshed.

Evidence goes to `http2-l0-state/logs/l7/cs15/`. What Linux cannot settle - `utf_baselib_h2profiles2`'s size on
`win-x86-*-debug`, and the 8 modules on every flavor - is `issues/windows-matrix-handoff.md`'s CS-15 section, U1 and U2.
