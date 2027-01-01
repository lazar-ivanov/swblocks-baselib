# The shared HTTP/2 error raiser goes in `Globals.h`

**Decided:** 2026-09-19, by the maintainer. **Status:** IMPLEMENTED 2026-12-21, as its own unit right
after CS-11, in that unit's one commit; what landed is under "As built" at the end. It was scheduled
after L4, which had landed, and on 2026-12-21 it was queued as its own unit. Nothing was blocked on it.
The sections before "As built" are the record as decided, and describe the code before it.

## What is duplicated

Five headers in `http2/` carry error raisers, and all of them but `HpackHuffman.h` render one of two
message formats - `"HTTP/2 connection error <code> - <reason>"` and the stream equivalent - each
attaching `Http2ProtocolException` or `Http2StreamException` plus the same `errinfo` pair.
`HpackHuffman.h:79` renders a third, `"HPACK decoding error - <reason>"` (*corrected 2026-12-21, CS-11:
this said "all of them"*):

| Header | Helpers |
|---|---|
| `FrameCodec.h:521` | `throwConnectionError`, `throwStreamError` - static, and public because `FrameReaderT` in the same header uses them, and, since CS-11, `HpackDecoderT` in `HpackDecoder.h` calls `throwConnectionError` |
| `FlowControlWindow.h:84` | `throwConnectionError`, `throwStreamError`, `throwAtThisLevel` |
| `StreamStateMachine.h:169` | `throwConnectionError`, `throwUnexpectedStreamId` |
| `HpackHuffman.h:56` | `HpackErrorT::throwCompressionError`, already shared with `HpackDecoder.h` |
| `Session.h:1337` | `throwConnectionError` - since then a forwarder to `FrameCodec`'s (`Session.h:1532-1538` at `ac729c4`) |

## They are not interchangeable, and that shapes the fix

This is **not** "delete four of five". `FrameCodec`'s helpers are `static` and take the stream id as
an argument; `FlowControlWindow`'s are instance methods binding `m_streamId`, and attach the stream
id **even to a connection error**, because a window knows which level it belongs to.

So: extract the common core - exception type, errinfo attachment, message format - and leave a thin
forwarder wherever a class supplies its own state.

**What must NOT be absorbed**, because it is class-specific logic and not duplication:

- `FlowControlWindow::throwAtThisLevel`, which encodes design §6.9's standing rule about which level
  a fault belongs to.
- `StreamStateMachine::throwUnexpectedStreamId`. *`StreamRegistry`'s, in that header; corrected
  2026-12-21.*

`FrameCodec`'s two become **private** once `FrameReaderT`, and since CS-11 `HpackDecoderT`, call the
shared pair instead - so `HpackDecoderT`'s call must move to the shared pair before they do, and the
`FrameCodec.h` include it brought into `HpackDecoder.h` can then go.

## Why `Globals.h` and not a new `Http2Errors.h`

1. **Zero new include edges.** `Globals.h` already defines `errorCodeToString` (`:338`) - the exact
   function every raiser calls - and already reaches both exception classes and the errinfo through
   `BaseIncludes.h` → `ErrorHandling.h:778`. **All six `http2/` headers already include it.** The
   consolidation is purely subtractive everywhere else.
2. **The cohesion is genuine.** The message format and the code-to-string table are one concern. A
   separate `Http2Errors.h` would have to include `Globals.h` anyway, so every consumer would end up
   including both - one idea split across two files for no gain.
3. **It matches the precedent already set inside this feature, and the reason given for it.**
   `HpackErrorT` went into `HpackHuffman.h` rather than a file of its own, and its comment says why:
   *"a fifth header carrying twelve lines would be harder to find than this comment."*

**The honest cost:** `Globals.h` stops being purely constants. It is 411 lines and this adds roughly
40. Nothing pays extra at compile time, since everything in `http2/` already includes it.

## Before starting

**Grep for tests asserting on exception message text.** The extracted strings must stay byte
identical, or cases that match on the message will fail for a reason that has nothing to do with the
refactor. Check this first rather than discovering it in the run.

## Why it was deferred rather than done when found

It was raised at the close of L2, when three lanes were writing into `http2/` concurrently -
creating a shared header mid-flight would have conflicted for no gain. That is the condition to
avoid repeating, so the clean window is after L4 lands, not during it.

## As built, 2026-12-21

**The shared raisers** are in `Globals.h:437-508`, after `errorCodeToString`, and are now the only
place in `http2/` that renders either format. There are three of them, all `static`:

- `throwConnectionError( errorCode, reason )`;
- `throwConnectionError( errorCode, streamId, reason )`;
- `throwStreamError( errorCode, streamId, reason )`.

The record's "pair" is three functions because a connection error carries a stream identifier only
when its raiser supplies one. `FlowControlWindow`'s and `StreamStateMachine`'s always did and
`FrameCodec`'s never did, and that stays as it was. The rule against echoing what arrived on the
wire moved with the format, into the shared block's comment, worded for every caller. It used to say
that a reason is a fixed string, and some callers' reasons carry a length or a frame type.

**Every forwarder keeps its name and its signature, and its own class's calls:**

- `FrameCodecT`'s two (`FrameCodec.h:505-527`) are now **private**. `FrameReaderT`'s two calls
  (`:1527`, `:1536`) and the HPACK cap (`HpackDecoder.h:516`) call the shared raiser directly, and the
  `#include <baselib/http2/FrameCodec.h>` that CS-11 added to `HpackDecoder.h` for that call is gone.
- `FlowControlWindowT`'s two (`FlowControlWindow.h:83-104`) forward with the window's stream
  identifier, which they attach to a connection error as before. `throwAtThisLevel` is unchanged.
- `StreamStateMachine::throwConnectionError` (`StreamStateMachine.h:168-184`) forwards with its
  stream identifier, and appends the state suffix " (stream is <state>)" to the reason.
- `StreamRegistry::throwUnexpectedStreamId` (`:881-898`) keeps its rule, `PROTOCOL_ERROR` with that
  identifier attached, and forwards. Only its copy of the format went, so it is not absorbed.
- `SessionT::throwConnectionError` (`Session.h:1532-1538`) forwards to the shared raiser instead of
  to `FrameCodec`'s.

**Left as it was, because neither renders either format:**

- `HpackErrorT::throwCompressionError` (`HpackHuffman.h`) raises RFC 9113 §4.3's
  `COMPRESSION_ERROR` in the third format, and was already shared.
- `Http2ConnectionTask.h`'s throw reports the session's connection error to the task's caller as
  "The HTTP/2 connection failed: <reason>". The reason is the session's own, which a shared raiser
  had already rendered.

**One comment elsewhere followed.** `Fingerprint.h`'s `refuseFromCodec( )` named
`FrameCodecT::throwConnectionError` and called the codec's message a fixed string. It now names
`GlobalsT`'s raisers, and says the message copies nothing off the wire, line for line.

**Byte identity is now pinned.** Before the change, no test asserted on either format, and none
called `FrameCodec`'s raisers. So the unit first added `Http2ErrorRaisers_ConnectionErrorsTests` and
`Http2ErrorRaisers_StreamErrorsTests` (`utf_baselib_h2core2/TestHttp2ErrorRaisers.h`). Each raiser
is reached through public behaviour, and each case pins:

- the exact `what( )`;
- the exception type and the error code;
- the stream identifier, or its absence.

Both cases were green on the parent's raisers before the change, and are green after it. The run on the
parent's raisers predates the stream case's array growing from four octets to five (see "Validation"). That
changes no path the case takes: the codec throws before it reads an octet.

What changed is only the throw site each exception records: `Globals.h`'s, for every one of them.
The reason, the error code and the stream identifier still tell one layer's error from another's.

**The cost** is 72 lines in `Globals.h`, not the roughly 40 estimated. The extra lines are the third
raiser and the comment saying why the two formats have one renderer. The class's brief now names
its raisers, on the same line, so no line before the shared block moves.

**Validation, before the commit**, on the tree that is committed:

- **The whole-suite gate**, at gcc debug and clang release, against the parent `9af9dd4`. Its only
  differences, in both, are the two new cases, registered and run.
- **The 19 affected modules**, at clang debug and gcc release: green in both, 290 cases each, every
  module exiting 0. These are every module whose object depends on a header the unit changes, read
  from the build's `.d` files.
- **Tier 1**, `utf_inventory.py --compare` against the committed baseline. It reported the two new cases and the
  test's helper namespace, which a new test file adds by construction, and then, after the fix, the stream case's
  changed body. Nothing else was reported. The baseline is refreshed with them, in this commit.
- **What the first run of the matrix found.** Its gcc release cell found `utf_baselib_h2core2` not
  compiling. Once gcc 15 inlines `parsePriority( )` into the new stream case, its `-Warray-bounds`
  sees the case's four-octet array read at its fifth octet. That is on a path the check before the
  read never lets run, but at release the warning is an error. The fix is in the case: its array now
  holds the five octets of a PRIORITY payload, and the view still claims four, so the case takes the
  same path and pins the same message. The other 18 modules had compiled. The matrix then ran again
  whole, on the tree that is committed.
