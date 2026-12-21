# CS-11 / Decision 4 — what one HPACK header block may insert, and the work it may cost: design note

**Date:** 2026-12-20. **Status:** revision 5. No code for Decision 4 is written before the agreement line at the end.
The maintainer answered C1-6 on 2026-12-20: (A), §6.3.

**Revisions.**
- r1, lane 3's `ac324e6` on branch `cs-11`, for review.
- **r2** carries review round 1 (`l7/reviews/cs11-note-r1.md`: 0 blockers, 1 major, 7 minor and 8 nits, all
  accepted), each folded as the review words it. Two follow the orchestrator's refinements: C1-12's rewrite of
  `Globals.h`, three lines for three, and C1-16's trigger for the fallback. Two items are the lane's own checks: §4's
  deque claim, now VERIFIED, and §9's factor. The mechanism, §1 to §5.2, is unchanged.
- **The workflow changed during r2.** On 2026-12-20 the maintainer moved the rest of L7 to a sequential workflow: one
  unit at a time in the main worktree, one reviewer, and one commit per unit. So r2 was finished in the main worktree,
  and §10's commits are now the steps of one commit, each step's red or green still logged.
- **r3** carries the unit review's round 1 (`l7/reviews/cs11-unit-review.md`, "Round 1": 0 blockers, 1 major,
  7 minor and 10 nits, all accepted) and the maintainer's answer on C1-6. The major is §5.3's: the allocation counter
  is compiled out under a sanitizer, and its case skips itself there. Decision 3's two comments are corrected with it
  (U1-8, U1-16), so its evidence is taken again in the main worktree (§10, step 2).
- **r4** carries the unit review's round 2 (0 blockers, 0 majors, 3 minor and 4 nits, all accepted): §7.6's
  affected set measured from the `.d` files, and how the two cells without a baseline are read; the two decided
  consolidations that were on no owed list added to it; and §11's records worded. §7.6's breadth is put to the
  maintainer again, with what changed.
- **r5 (this)** carries the unit review's round 3 (0 blockers, 0 majors, 1 minor and 8 nits, all accepted, each as
  the review words it) and the maintainer's decision on §7.6. The minor is §7.6's: the diagnostic's runs after the
  fixes apply and remove the patch with `-C2`, and prove the restore against the unit's own files.

**The decision.** Decision 4 of [`http2-l7-execution-plan.md`](../http2-l7-execution-plan.md) §3, taken by the
maintainer on 2026-09-30 as shape (ii): a per-block cap on what a header block inserts into the dynamic table, ending
the connection with `ENHANCE_YOUR_CALM`, in a dedicated core change-set gated on the whole suite, first after the
pause. `Fingerprint.h` inherits the bound. The threshold is fixed: a block that inserts more than the larger of the
decoded-header-list bound and twice the table's capacity. **Refined 2026-12-20 and taken as (c)** (the plan's §3,
"Refined 2026-12-20", `67625ba` on `lazari2`; lane 3's Q1 in `l7/decision-lane3.md`): (ii) bounds memory only. So past
the decoded bound the decoder also stops building the fields it would drop, and a deterministic test shows it,
preferably with no production API. The shapes are not reopened here; this note settles their mechanism.

**Provenance.** Line numbers are `ac729c4`'s, the branch base; `lazari2` has changed nothing under `src/` or `projects/`
since. VERIFIED means read at the source named, or measured where the log is named; INFERRED means it follows from
verified facts and the rule named, and was not checked by a run. Paths that begin `l7/` or `logs/` are in the session's
state directory, `/home/lazar/dev/github/http2-l0-state/`, outside the repository.

**The defect, stated at the level of its bound.**
- While a block is open, the table evicts LOGICALLY, so that a failure can roll the block back with no allocation
  (`HpackDynamicTable.h:411-414`).
  - `evictUntilAtMost( )` pops an entry only when no block is open (`:689-692`), and `insert( )` pushes every entry
    that fits (`:598-600`); one larger than the capacity empties the table instead (`:591-596`).
  - The evicted entries are dropped only by `commitBlock( )` (`:723-734`).
- The decoder keeps decoding and inserting past the decoded bound, so that the table ends the block where the peer's
  encoder did (`HpackDecoder.h:452-484`).
- So during one block the table holds what it held at the start plus everything the block inserted. The capacity bounds
  only the live part. VERIFIED.
- Lane 3 measured it scaled down on every path (`logs/l7/d/hpack-amplification/output.log`): the peak tracks what the
  block inserts. Extrapolated, that is about 6.0 GiB per 256 KB block at a 64 KB table, and about 0.5 GiB at the
  default 4 KB table.
- Past the bound the decoder also builds every field it then drops. It copies name and value out of the table for an
  indexed field (`:514-519`) and the name for an indexed-name literal (`:554`), before `emit( )` returns (`:465-468`).
  The work one block costs is therefore bounded only by the block's size times the table's capacity: about 16 GiB of
  copying per 256 KB block at a 64 KB table, and about 1 GiB at 4 KB. INFERRED from the code.

---

## 1. Where the insertion counter lives, and what it counts

**In the decoder's block state:** `BlockState::insertedSize`, beside `decodedSize`, zeroed by `decode( )` with the rest
of it (`HpackDecoder.h:229-235`). Not in the table's transaction, for four reasons, each VERIFIED:
1. **The threshold needs the decoded bound, and only the decoder has it.** It is `decode( )`'s parameter (`:221`); the
   table never sees it.
2. **`BlockState` is per block by construction.** It is "passed along rather than held as members so that a decoder is
   never left carrying half a block's worth of accounting after a failure" (`:434-438`). So a counter there needs no
   reset on any path, the throw included.
3. **The table's transaction is shared with the encoder** (`HpackEncoder.h:184`), whose insertions are our own header
   list. A cap in the table would reach the encoder too.
4. **`m_insertedInBlock` counts the ENTRIES PUSHED, so that rollback can pop them** (`HpackDynamicTable.h:605-608`,
   `:751-756`). An entry larger than the capacity is never pushed (`:591-596`), so it is not in that count, and must not
   be: rollback pops exactly what was pushed. Octets requested and entries pushed are different quantities.

The table changes only in a comment (§8).

**What it counts.** It counts the RFC 7541 §4.1 size of the entry each literal with incremental indexing asks the
table to add: the name's length, plus the value's length, plus 32. §6.2.1 is the only representation that inserts
(`HpackDecoder.h:561-566`). The 32 is `HpackField::ENTRY_SIZE_OVERHEAD` (`HpackDynamicTable.h:95`), the formula of
`hpackSize( )` (`:141-144`). Indexed fields (§6.1), literals without indexing (§6.2.2), never-indexed literals (§6.2.3)
and size updates (§6.3) insert nothing and count nothing.

**An entry larger than the capacity counts at its full §4.1 size**, though `insert( )` keeps nothing of it. RFC 7541
§4.4 has it empty the table instead (`:591-596`). Why:
- **The cap bounds what the peer asks the table to absorb**, and the decoder knows that before `insert( )` decides what
  to keep. Counting what is asked keeps the counter independent of the table's retention rule: if `insert( )` ever kept
  more, the cap would still hold.
- **It keeps §6.1's proof exact by construction.** Every counted entry is also emitted, at the same size, so "counted is
  at most emitted" holds for every block, with no case split on `insert( )`'s internals.
- **It costs a legitimate peer nothing.** The same octets count against the decoded bound, which a legitimate block
  stays within (§6.1).
- **It errs only in the safe direction.** A counted octet that is not retained makes the cap fire sooner, never later.
- **Counting zero, because nothing is kept, would also be sound for memory.** It is not taken because it ties the
  decoder's arithmetic to the table's §4.4 rule, and a change in one would then silently change the other.

## 2. The threshold, exactly

### 2.1 The rule

At each insertion, before `insert( )` is called:

```cpp
const auto limit = insertionLimit( state.maxDecodedSize, m_dynamicTable.capacity() );
    // max( maxDecodedSize, 2 x capacity ), where 2 x capacity saturates at size_t's maximum

if( state.insertedSize > limit || entrySize > limit - state.insertedSize )
{
    /* section 3's connection error */
}

state.insertedSize += entrySize;    /* then the insert( ) of today */
```

- **"More than" is strict.** A block that inserts exactly `limit` octets is not refused; one that inserts `limit + 1`
  is (§7.3's edges).
- **The check sits after the representation's name and value are decoded**, since their lengths are the entry's size,
  and before the copies handed to `insert( )` are made (`HpackDecoder.h:563-565`). So the entry that crosses the limit
  never enters the table.
- **The doubling saturates**, because `size_t` is 32 bits on x86 and the capacity comes from a 32-bit setting
  (`Session.h:1284-1305`). There, a profile advertising a header table size of 2^31 or more - which only a profile
  built in code can, since the loader refuses more than 65536 - would wrap `2 x capacity` to a small number. That is
  INFERRED for x86, which is not built here; a characterization case pins the saturation at this host's 64 bits (§7.2).
- **`insertedSize > limit` is defensive.** The limit cannot fall within a block today, because a size update cannot
  follow a field representation (`HpackDecoder.h:593-599`). The subtraction must still not underflow if that ever
  changes.

### 2.2 Which decoded bound

The `maxDecodedHeaderListSize` given to this `decode( )` call: the bound in force for this block, and the only one the
decoder has.
- **The session** passes `m_localMaxHeaderListSize` (`Session.h:2154-2159`).
  - From construction, it is the larger of the limits row and what the profile advertises as
    `SETTINGS_MAX_HEADER_LIST_SIZE` (`:1307-1329`).
  - From the peer's acknowledgement, it is the advertised value exactly, when the profile advertises one
    (`:2792-2802`).
  - So the acknowledgement can move this term between blocks, never within one: a block is decoded in one call, once
    it is whole.
- **The fingerprint** passes `MAX_DECODED_FIRST_HEADER_BLOCK_SIZE`, 65536 (`Fingerprint.h:282-283`, `:837-842`).
- **A caller that passes `size_t`'s maximum** - "no limit", the decoder's own convention (`HpackDecoder.h:66-68`) -
  gets a cap at `size_t`'s maximum, which the check's form keeps from overflowing, and which no block reaches at 64
  bits. Two tests do that, on our own encoder's output (§3.4); the session and the fingerprint never do.

### 2.3 Which capacity

The table's capacity when the entry is inserted, `m_dynamicTable.capacity( )`: the capacity the block's entries go into.
- **A size update inside the block moves it, and the limit follows.** An update may only open a block
  (`HpackDecoder.h:593-599`), so every insertion of a block sees one capacity: the one its leading updates left, or else
  the one the previous block left. A block that lowers the capacity lowers its own limit's second term, never below the
  decoded bound. One that raises it, as far as the ceiling allows, raises it.
- **The SETTINGS acknowledgement does not move it.** The acknowledgement moves the decoder's CEILING
  (`HpackDecoder.h:201-204`, `setMaxDynamicTableSize( )`, called at `Session.h:2779-2781`), which bounds what a size
  update may ask for (`HpackDecoder.h:603-609`). It deliberately does not touch the table (`HpackDecoder.h:149-153`).
  So the acknowledgement reaches the limit only through the next size update the peer sends.
- **Not the ceiling.** A ceiling the acknowledgement lowered can sit below the capacity until the peer's update
  arrives, and the table really holds up to the capacity meanwhile (`HpackDecoder.h:174-182`).
- **Not the capacity at the block's start.** That would ignore the update the block itself made, under which its
  entries live.

### 2.4 The values

| Decoder | Capacity | Decoded bound | Limit |
| --- | --- | --- | --- |
| Session, default `Http2Profile( )` | 4096 | 65536, the row; nothing advertised | **65536** |
| Session, Chrome-shaped: table size 65536, header list size 262144 | 65536 | 262144, before and after the ack | **262144** |
| Session, `SessionLimits::maxDecodedHeaderListSize` 1000, default table | 4096 | 1000 | **8192** |
| `Fingerprint.h`'s first block | 65536, `HPACK_TABLE_SIZE_CEILING` | 65536 | **131072** |
| The same, opening with a size update to 32768 or less | 32768 or less | 65536 | **65536** |
| `HpackDecoder( )` given no decoded bound | 4096 | `size_t`'s maximum | **`size_t`'s maximum**, which no block reaches at 64 bits |

Sources: `Session.h:553`, `:1284-1305`, `:1307-1329` and the ack at `:2772-2802`; `Fingerprint.h:282-283`, `:301`,
`:834-842`.

- **In the session, at the defaults and under the Chrome shape, the second term never governs.** A size update cannot
  raise the capacity past the ceiling, and twice the ceiling is below the decoded bound in both.
- **It governs only when a configured or acknowledged decoded bound is below twice the capacity, and that is what it is
  there for.** With the decoded bound alone, the session's existing cases with a bound of 80 would turn their stream
  resets into connection errors at the first insertion: `Session_LimitsTests`' last block, and
  `Session_DecodedHeaderListBoundTests` (`utf_baselib_h2core/TestSession.h`). Their peer encoder indexes by default
  (`HpackEncoder.h:93`), and their response inserts a 158-octet entry. VERIFIED by reading.

## 3. How the cap's refusal travels

### 3.1 The raise

The decoder raises it through `FrameCodec::throwConnectionError( Globals::ERROR_CODE_ENHANCE_YOUR_CALM, reason )`
(`FrameCodec.h:520-535`). That is the raiser the session's own `ENHANCE_YOUR_CALM` caps reach, through
`SessionT::throwConnectionError` (`Session.h:1532-1538`, `:2087-2091`, `:2112-2116`). So the exception is exactly
theirs: `Http2ProtocolException` carrying `eh::errinfo_http2_error_code`, with the message
"HTTP/2 connection error ENHANCE_YOUR_CALM - <reason>".
*As built, since the shared raiser's unit (2026-12-21, right after CS-11): the decoder calls
`Globals::throwConnectionError`, to which `FrameCodec`'s raisers and the session's now forward, and the include below
is gone. The exception and its message are unchanged
([`http2-error-raiser-consolidation-record.md`](http2-error-raiser-consolidation-record.md), "As built").*
- **The reason** is "a header block inserts more than <limit> octets into the HPACK dynamic table". That is a fixed
  string plus our own number and no peer byte, as `HpackErrorT::throwCompressionError`'s rule asks
  (`HpackHuffman.h:63-70`).
- **`HpackDecoder.h` gains `#include <baselib/http2/FrameCodec.h>`.**
  - FrameCodec.h includes no HPACK header (`FrameCodec.h:20-31`), so there is no cycle.
  - Every translation unit that includes `HpackDecoder.h` today already reaches FrameCodec.h first:
    - `Session.h:21`, `Fingerprint.h:20` and `PreCompiled.h:22`;
    - `utf_baselib_h2core`, through `PreCompiled.h` (`UtfBaselibH2CoreMain.cpp:44`);
    - `utf_baselib_h2client8`, through `Http2ConnectionTask.h` (`TestHttp2RequestBoundary.h:20`).
  - So the edge adds nothing to any closure. VERIFIED by reading; the build's `.d` files confirm it (§7.6).
- **Not `HpackErrorT`.** By its contract it raises `COMPRESSION_ERROR` (`HpackHuffman.h:34-50`), its file is not this
  change-set's, and this is not a decoding error: RFC 7541 has no such limit; it is this endpoint's.
- **Not a new formatter in `HpackDecoder.h`.** The two formats are already rendered six times, in three headers
  (`FlowControlWindow.h:94`, `:112`; `FrameCodec.h:530`, `:549`; `StreamStateMachine.h:179`, `:895`).
  - The maintainer's decided consolidation
    ([`http2-error-raiser-consolidation-record.md`](http2-error-raiser-consolidation-record.md), DECIDED 2026-09-19,
    not implemented at this note's date) moves the shared pair into `Globals.h` and makes `FrameCodec`'s two private.
    *Implemented 2026-12-21, as above.*
  - Reusing `FrameCodec`'s adds a call site, not a seventh copy. It is a call site the consolidation must move to the
    shared pair, and this include goes with it.
  - The record gains the call site in the unit's commit (§11).
- **Not a third `Outcome`.** Every caller that tests `!= Complete` would read it as "over the decoded size": the
  session would reset the stream (`Session.h:2247`), and the fingerprint would refuse with its decoded-size message
  (`Fingerprint.h:844-853`). That is a wrong answer, given silently. Besides, a block left undecoded part way must end
  the connection: RFC 9113 §10.5.1, "The field block MUST be processed to ensure a consistent connection state, unless
  the connection is closed." A throw through `feed( )` does exactly that.

### 3.2 To the session's connection error

**No change in `Session.h`.** The path, VERIFIED:
- **The throw leaves `m_decoder.decode( )` in `completeHeaderBlock( )`** (`:2154`). That function has already moved the
  block into a local and closed the block state (`:2137-2144`), so nothing of the block survives the unwind.
- **It passes `beginHeaderBlock( )` or `continueHeaderBlock( )`, then `handleFrame( )`, then `feed( )`'s inner
  handler.** That handler takes `Http2StreamException` only (`:802`), which is a sibling of `Http2ProtocolException`,
  not a base: both are `BL_DECLARE_EXCEPTION` over `BaseExceptionDefault` (`ErrorHandling.h:778-779`).
- **`feed( )`'s outer handler** (`:810-813`) calls `raiseConnectionErrorFromException( )` (`:1550-1556`). That reads the
  code from the exception (`errorCodeOf( )`, `:1540-1548`) and calls `raiseConnectionError( ENHANCE_YOUR_CALM, what )`
  (`:1566-1606`):
  - the session is closed;
  - a GOAWAY with `ENHANCE_YOUR_CALM` is queued;
  - the queued header blocks are dropped, and every stream is closed with `ENHANCE_YOUR_CALM`;
  - one `ConnectionError` event carries the code and the message.

This is the path the compressed-block and `CONTINUATION` caps take (`:2085-2115`).

### 3.3 To `Fingerprint.h`'s refusal

**No change in `Fingerprint.h`'s code.** The path, VERIFIED:
- **The throw leaves `decoder.decode( )` in `completeFirstBlock( )`** (`:834-842`). Its decoder is a local, destroyed in
  the unwind.
- **`feed( )`'s handler for `Http2ProtocolException`** (`:394-397`) calls `refuseFromCodec( )` (`:589-609`). That throws
  `InvalidDataFormatException`, with `errinfo_http2_error_code` copied from the codec's exception, so
  `ENHANCE_YOUR_CALM`, and the cause as `errinfo_nested_exception_ptr`. The message is "The HTTP/2 fingerprint cannot
  be taken - the opening is not well formed: HTTP/2 connection error ENHANCE_YOUR_CALM - a header block inserts more
  than 131072 octets into the HPACK dynamic table".
- **`m_failed` is set before the try and cleared only on a normal return** (`:388`, `:403`), so the reader is spent, as
  after any refusal. `m_block`, at most 256 KB, stays until the reader is destroyed, also as after any refusal.
- **"Not well formed" reads oddly for a limit.** `refuseFromCodec( )`'s comment already says the same of HPACK's
  size-update phrasing (`:580-585`). Proposed: keep the code, and extend that comment (§8). The alternative is a branch
  on the code, for a second phrasing of a message every codec refusal shares, for one wording.

### 3.4 What every other user sees

`grep -rln HpackDecoder src` finds `Session.h` and `Fingerprint.h`, above. `PreCompiled.h` only includes it, and
`HpackHuffman.h` names it in a comment. The rest are three test modules:
- **`utf_baselib_h2core`, `TestHpack.h`.** Every `decode( )` there passes a decoded bound of 8192 or less, at capacity
  4096 or 256, so its limit is 8192 or 512.
  - Every block either decodes `Complete`, and so inserts at most its decoded bound (§6.1), or is one of three
    `ExceededDecodedSizeLimit` cases (`:1944-2123`). Those insert 53, 53 and 222 octets, against limits of 8192, 8192
    and 512.
  - The `COMPRESSION_ERROR` cases' blocks are a few octets each (`:1704-1825`, `:2125-2245`).
  - None reaches the cap. VERIFIED by reading every call.
- **`TestSession.h:4149` and `utf_baselib_h2client8`'s `TestHttp2RequestBoundary.h:175`** pass `size_t`'s maximum,
  so a cap that no block reaches (§2.2).
- **`utf_baselib_h2core2`'s fingerprint cases** decode through `Fingerprint.h`. The largest insertion among them is a
  session opening's `x-large` field, 30,039 octets (`TestHttp2Fingerprint.h:1165`, `:1250`), against a limit of
  131072.
- **`TestSession.h`'s sessions** are covered by §2.4's note on the cases with a bound of 80.
- **The type is the one `decode( )` already throws for `COMPRESSION_ERROR`**, so every handler that catches one catches
  the other. Both callers read the code from the exception rather than assume it.

Evidence: `utf_baselib_h2core` and `utf_baselib_h2core2` run green after the fix (§7.6), and the gate runs the rest.

## 4. The transaction on that path

- **The throw comes before `insert( )` for the entry that would cross the limit** (§2.1), so that entry never enters the
  deque. `decodeLiteral( )`'s name and value are destroyed in the unwind; they are at most one table entry's name and
  one string of the block.
- **The rollback.** `decode( )`'s `Transaction` (`HpackDecoder.h:237`) is destroyed without `commit( )`, so its
  destructor (`HpackDynamicTable.h:633-639`) runs `rollbackBlock( )` (`:744-763`). That:
  - pops `m_insertedInBlock` entries from the front: every entry this block pushed, and only those (`:605-608`);
  - restores the live count, the size and the capacity saved when the block opened (`:709-711`), including a capacity
    the block's own size update had set.

  Every step is noexcept.
- **The memory released.** Every entry the block inserted is destroyed. What remains is exactly what the table held when
  the block opened: its live entries, at most the capacity of that moment. The entries the block had evicted logically
  are live again. This is the class note's guarantee, unchanged (`:401-421`). The deque's own memory goes with them,
  VERIFIED at the source for this toolchain: libc++ 20.1's `deque::pop_front( )` frees a front block of elements once
  two are spare, and keeps one, with its map of block pointers (`include/c++/v1/deque:2288-2299` and `:1162-1171`, in
  the devenv7 clang dist).
- **The caller's `fields`** keeps what was emitted before the throw, at most the decoded bound, as on every throw from
  `decode( )` today. Both callers hold it in a local that the unwind destroys (`Session.h:2152`, `Fingerprint.h:835`).
- **The decoder stays consistent and usable** (the class note's claim, `HpackDynamicTable.h:416-420`). The session is
  closed and decodes nothing more; the fingerprint's decoder is gone.

## 5. The work past the decoded bound: the refinement taken as (c)

### 5.1 The rule

Once a block is past its decoded bound (`state.exceeded`), the decoder - every line cited here is `HpackDecoder.h`'s:
- **keeps validating every index.** A bad one is still `COMPRESSION_ERROR` (`:500-512`, `:541-547`).
- **keeps decoding every string**, name and value, so Huffman and length errors still fire (`decodeString( )`,
  `:379-417`).
- **keeps inserting**, which the cap bounds (§2), and keeps the table exactly in step.
- **stops building the fields `emit( )` would drop.**
  - `decodeIndexed( )` validates the index, marks the block as having seen a field, and returns, copying nothing.
  - `decodeLiteral( )` does not copy an indexed name out of the table for a literal that inserts nothing.

  A literal that inserts still copies its name and value, since `insert( )` needs them, and the cap bounds that.
- **keeps marking `sawField` for every field representation**, as `emit( )` does today (`:463`). So a size update after
  a skipped field is still `COMPRESSION_ERROR` (`:593-599`).

Nothing observable changes but the work: the outcome, the table, `fields`, and every error and its code stay as they
are. A field `emit( )` drops is never read (`:465-468`), and nothing else reads what `decodeIndexed( )` copied.

### 5.2 The bound on the work per block

The octets one block makes the decoder copy or decode are at most:
- **the fields it keeps**, at most the decoded bound. Every copy out of the table before the bound is passed is part of
  a kept field.
- **its insertions twice**: an indexed name copied, then the name and value handed to `insert( )`. That is at most twice
  the limit.
- **its own string literals**, decoded once each. That is at most 8/5 of the block's octets, since RFC 7541 Appendix B's
  shortest code is 5 bits (ten symbols).
- **plus the one field that crosses the bound.**

Index checks and bookkeeping are constant per representation, and there is at most one representation per octet. So
the work is linear in the block and the two limits, and no longer in the block times the capacity:

| | Before | After, at most |
| --- | --- | --- |
| Default session | about 1 GiB | about 0.6 MB |
| Chrome-shaped session | about 16 GiB | about 1.2 MB |
| The fingerprint's first block | about 13.5 GiB | about 0.8 MB |

All for a 256 KB block, in MB of 2^20 octets: the decoded bound, plus twice the limit, plus 8/5 of the block, plus one
entry. INFERRED from the code as §5.1 changes it; the diagnostic's timing (§7.6) is indicative only. The fingerprint's
table is empty when its block opens, so its block must also carry the entry it copies. That is why its figure before is
below the session's, whose entry can come from an earlier block.

### 5.3 The deterministic control: allocations counted in the test binary, with no production API

**Candidate 1 is the control, and it works on this toolchain.** It is a replacement of the global scalar
`operator new( std::size_t )` and `operator delete( void* )`, in a translation unit of its own in `utf_baselib_h2core2`,
`AllocationCounter.cpp`. It:
- forwards to `std::malloc` and `std::free`, and throws `std::bad_alloc` when `malloc` fails;
- counts the octets requested while a `thread_local` flag is armed. A case arms it around one `decode( )` call and
  reads the count.

Its three entry points are declared in the cases' header. `armAllocationCount( )` zeroes the count and arms it on the
calling thread; `disarmAllocationCount( )` disarms it and returns the count; a scope guard disarms on every path. The
third, `isAllocationCountAvailable( )`, says whether this build replaced the allocation functions at all (below). Where
it did not, the other two still exist, so the cases compile, and count nothing. A request of zero octets asks `malloc`
for one.
- **Legal.** C++11 [replacement.functions] (17.6.4.6) lets a program replace these, once, not inline and at global
  scope, for the whole program. Nothing in `src` replaces them today (grep). Containers and `std::string` allocate
  through `std::allocator`, which calls the scalar form.
- **Every form reaches it on libc++ and libstdc++ at C++11.** The array, nothrow and nothrow-array forms, and
  `std::string`, `std::vector` and `std::deque`, all reach the scalar pair, measured with only that pair replaced
  (`logs/l7/cs11/review/oc1-probe.log`).
  - The module's own code never names a sized delete at C++11. But libc++.a's compiled code frees `std::string`'s
    heap blocks through `operator delete( void*, std::size_t )`.
  - libc++abi's default of that operator forwards to the replaced unsized one, so the pair still sees every release
    (`logs/l7/cs11/review/u1-sized-and-symbols.log`).
  - MSVC compiles at C++14, where its STL frees through the sized delete too. That its CRT's default forwards the same
    way is the Windows round's to see.
- **Measured** (`logs/l7/cs11/cpu-control-probe.log`). The probe is a program built with the module's own compile and
  link lines, `-Werror` included, against the unfixed decoder - a standalone program, so that it is harmless to the
  module is step 8's evidence (§10), not this probe's. It showed:
  - a field kept by `decode( )` is counted: 256 octets, with `fields` reserved before arming;
  - a block whose decoded bound is passed at its second field allocates 512 octets;
  - the same block, with 8 indexed fields and 8 indexed-name literals appended past the bound, allocates 2944 octets.
    The 2432 more are exactly the dropped fields' copies: 8 x (48 + 208) for name and value, and 8 x 48 for the name.
    Those are libc++'s allocation sizes for 44 and 200 characters;
  - with another thread allocating 21.9 MB all the while, both counts come out the same 200 times out of 200.

  After the fix, those dropped fields cost 0 octets. That is the red and the green.
- **Per thread, because the module's process is not single threaded.** The global fixture starts the library's thread
  pools (`UtfMain.h:196-205`). A process-wide count could be fed by their threads; a `thread_local` one, armed and read
  on the case's own thread, cannot. The flag and the count are trivially initialized `thread_local`s, so touching them
  inside `operator new` allocates nothing.
- **Harmless to the rest of the module, in every build that compiles it.**
  - Disarmed, it is `malloc` and `free` and one branch. That is what libc++abi's and libstdc++'s default definitions
    come to, since nothing in `src` installs a new-handler. MSVC's is INFERRED, for the Windows round.
  - **Under a sanitizer it is compiled out, and §7.3.5 skips itself.** A sanitizer's runtime defines the global
    operators itself. Measured with this replacement (`logs/l7/cs11/review/u1-san-probe.log`):
    - clang 20's ThreadSanitizer and MemorySanitizer and gcc 15's ThreadSanitizer do not link:
      `operator new( std::size_t )` and `operator delete( void* )` are defined twice;
    - clang 20's AddressSanitizer links, and aborts at the first heap string libc++ releases
      (`alloc-dealloc-mismatch`);
    - gcc 15's AddressSanitizer runs, and misses `operator new[ ]`.

    So `AllocationCounter.cpp` defines the replacement only when neither `__SANITIZE_ADDRESS__` nor
    `__SANITIZE_THREAD__` is defined and, where `__has_feature` exists, none of `address_sanitizer`,
    `thread_sanitizer` and `memory_sanitizer` is on. Clang defines no `__SANITIZE_*` macro
    (`logs/l7/cs11/review/u1-detect.log`), and the feature test is nested, since `__has_feature` is not defined
    everywhere. §7.3.5 opens with `UTF_SKIP_UNLESS( isAllocationCountAvailable( ), ... )` (`Utf.h:633-650`), so a
    sanitizer run lists it under SKIPPED CASES rather than passing it (`Utf.h:195-215`). Every other case still runs
    there, §7.2.4 included. The project's sanitizer builds are these: `clang-analysis.mk:6-9` and
    `gcc-default-debug.mk:3-20`. UndefinedBehaviorSanitizer defines no allocation function. Built with clang 20 and
    `clang-analysis.mk`'s standalone UBSan flags, the replacement links and counts as it does unsanitized
    (`logs/l7/cs11/review/u2-ubsan-probe.log`), so the case runs there. gcc's makefile offers no UBSan
    (`gcc-default-debug.mk:5-6`).
  - Baselib's leak report counts object-model references, not allocations (`UtfMain.h:226`, `:347`), so it is
    untouched.
  - Boost.Test brings no allocator of its own. Its leak detection exists only on MSVC's debug CRT, which still sees
    `malloc`'s blocks. INFERRED, Windows only.
  - Shown by the module's other cases running green with it in place, before and after the fix (§7.6), in the
    unsanitized builds the matrix runs.
- **What an optimizer can change.** An optimizer may drop an allocation it can prove unused, which can only lower a
  count. Whether clang does so in this build is not checked here, and it does not matter:
  - The green, no octets for dropped fields, therefore holds at the gate's clang release.
  - The red is shown at clang debug.
  - The positive control counts fields `decode( )` hands back, which escape into `fields` and cannot be left out.
- **Candidate 2, the fallback, is used only if the Windows round finds candidate 1 unusable in a build that compiles
  it.** A sanitizer build skips §7.3.5 by design (above), and is not that trigger. Candidate 2 is a read-only
  `std::size_t` on `HpackDecoderT`: the octets copied out of the dynamic table, while a block is past its decoded
  bound, by a representation that inserts nothing, summed over the decoder's life. It would be added at those two copy
  sites (`decodeIndexed( )` and `decodeLiteral( )`'s indexed name), and after the fix it reads 0. It is production API,
  which the maintainer allowed as the fallback.
  - It is NOT built in this change-set. Candidate 1 is measured on both libraries the gate builds, and only MSVC's
    CRT is left to see (§11).
  - If the Windows round finds candidate 1 unusable, candidate 2 is built then, as this pre-agreed remedy. Its red
    then comes from an uncommitted diagnostic that removes the fix, and it is logged.

## 6. What does not change, and the evidence that it does not

### 6.1 No block within the decoded bound reaches the cap

- In `decodeLiteral( )`, the entry inserted and the field emitted are built from the same name and value
  (`HpackDecoder.h:561-575`; every unnamed line in §6 is that file's). So each counted entry is emitted at exactly the
  size it was counted at.
- So at the check for insertion k: (counted so far + entry k) is at most (emitted so far + field k), which is at most
  the block's whole emitted size.
- A block whose outcome is `Complete` emitted at most the decoded bound. `emit( )` sets `exceeded` on the first field
  that does not fit (`:470-479`), and the outcome is then `ExceededDecodedSizeLimit` (`:278-283`).
- So every check made while decoding a `Complete` block sees at most the decoded bound, and the limit is never smaller.
  VERIFIED from the code; the characterization cases pin it (§7.2).

**The cases a real peer sends**, each read against that inequality:
- **Re-insertion of an evicted name.** The name is copied out of the table (`:554`), and both the entry and the field
  carry it: one insertion counted, one field emitted, the same size. A name whose entry this block has already evicted
  cannot be named by index, because `isValidIndex( )` counts live entries (`HpackDynamicTable.h:487-497`). Sending it
  again as a literal is the same accounting. Each re-insertion counts once, because it is emitted once.
- **Table-size updates.** They insert nothing, emit nothing and count nothing. They change only the capacity, and only
  before the block's first field (`:593-611`), so they move only the limit's second term, which never takes it below the
  decoded bound. Clearing the table with an update to zero and restoring it adds nothing to the count: the entries it
  evicts were already held.
- **An entry larger than the capacity** is counted at its full size, and emitted at the same size (§1).
- **Fields that insert nothing** count nothing: indexed fields, literals without indexing, never-indexed literals.
- **The count is per block.** What earlier blocks inserted does not count, so a peer that re-populates its table block
  after block is never refused for it.

### 6.2 A block over the decoded bound but within the cap keeps today's behaviour

The outcome is `ExceededDecodedSizeLimit`, the block is consumed to its last octet and the table is in step
(`:278-283`). The session resets the stream with `ENHANCE_YOUR_CALM` and keeps the connection (`Session.h:2247-2261`).
Lane 3 measured that on the session's own path before this change-set: "streams closed 1 (ENHANCE_YOUR_CALM),
connection open" on every session row (`logs/l7/d/hpack-amplification/output.log`). The characterization cases pin it,
at the cap's edge, before the fix and after.

### 6.3 What the cap changes

A block that inserts more than the limit ends the connection instead of its stream. By §6.1, such a block is always
over the decoded bound, so it is refused already.
- **Who loses by it:** a peer that sends a field section larger than the bound we advertise or apply, AND inserts more
  of it than the limit. At the default profile we advertise no `SETTINGS_MAX_HEADER_LIST_SIZE`
  (`Http2Profile::settings` ships empty, `HpackDecoder.h:194-196`; `TestSession.h:3305-3307`), so such a peer can be
  conformant (RFC 9113 §6.5.2 makes the setting's initial value unlimited, `Globals.h:244-245`), and every stream on
  its connection is closed with it (`Session.h:1594-1596`). That is the case the recommendation of shape (ii) named
  for reversing to shape (i) (`l7/decision-lane3-l7d.md:84-85`).
  - **Taken 2026-12-20, C1-6: (A).** The cap stays exactly as decided, and its consequence is documented where a
    reader of the code and the design meets it. At the default profile, a conformant peer whose response header block
    inserts more than 65536 octets into the dynamic table, counted as RFC 7541 §4.1 counts them, loses its connection
    and every stream on it. Before CS-11 it lost only that stream. The reversal to shape (i) is not taken.
  - **It reverses** to advertising a 64 KB `SETTINGS_MAX_HEADER_LIST_SIZE` in the default profile, if a real server
    is seen sending more than 64 KB of indexed headers to it. If the default SETTINGS must not change, it reverses
    instead to raising the cap's floor to 256 KB.
- **RFC 9113 allows it.** §10.5.1 lets a receiver refuse such a block, and §10.5 names `ENHANCE_YOUR_CALM` for activity
  that is suspicious.
- **RFC 9113 §4.3 asks for `COMPRESSION_ERROR` from a receiver that does not decompress a field block**
  (`rfc9113.txt:590-592`, in `logs/l7/d/sources/`). The cap ends the connection with `ENHANCE_YOUR_CALM` instead, as
  decided. The session's compressed-block and `CONTINUATION` caps already do the same for a block they never
  decompress (`Session.h:2085-2116`). Either way the connection ends, so no later block is read against a table that
  is out of step. The code names the reason, which §10.5's MAY covers.
- **A real response is far below it.** A real header section is orders of magnitude below 64 KB: that is the judgement
  of `Globals.h:258-261`, which this change-set does not move.

### 6.4 What is untouched

- the encoder: it uses the same transaction (`HpackEncoder.h:184`), but the cap is not in the table;
- the table and its transaction;
- `decode( )`'s signature and `Outcome`;
- the session's and the fingerprint's code;
- every other limit.

## 7. The tests

### 7.1 The module

- **`utf_baselib_h2core2`.** `utf_baselib_h2core` is past the 40 MB target and takes no case
  (`UtfBaselibH2Core2Main.cpp:28-30`). `h2core2` is 22.9 MB at clang debug a64, 24,009,840 bytes at `8061a3e`
  (`:37-38`). Measured again before the first case is added and after the last step.
- **One new header, `TestHpackBlockBounds.h`**, appended to the Main's include block under its append convention
  (`:47-50`). Its cases' names start `HpackBlockBounds_`.
- **The new translation unit `AllocationCounter.cpp`** (§5.3), picked up by the module's wildcard over `*.cpp`
  (`src/utests/AGENTS.md`, "Creating a new test module"). Its precedents are `utf_baselib/TestPublicHeaderInstantiation.cpp`,
  the messaging modules' `ImplTestMessagingUtils.cpp`, and this unit's own
  `utf_baselib_data/TestDataModelSelfContainment.cpp`.
  A translation unit of its own, not the cases' header, because a replacement allocation function must be defined
  exactly once in the program and must not be inline. The rule that a module is one translation unit is about the
  size of its objects, and this one is a few hundred octets of code. *Measured after step 11: its object is 706,048
  bytes at clang debug a64, of which 49 KB is text, nearly all of it the static initializers of
  `core/BaseIncludes.h`, which it includes for `NOEXCEPT` - `core/BaseDefs.h` alone does not compile first, since it
  needs `core/Annotations.h` ahead of it.*
- **The bytes are built by hand**, never by `HpackEncoder` or `FrameCodec`. The header includes "TestHttp2Fingerprint.h"
  and uses its hand-written frame and HPACK writers. The precedent for including a sibling header is
  `utf_baselib_h2core/TestSessionHeadMethod.h:36`. Its own helpers sit in a namespace of their own.
- **One `notes.txt` recipe per case.** That index declares itself complete (`notes.txt:1`).

### 7.2 Characterization, added first, green before each fix and after it

For the cap:
1. **`HpackBlockBounds_InsertionHeavyBlocksDecodeTests`**, the decoder alone:
   - every field inserted, summing to exactly the decoded bound, at a capacity of a quarter of it: `Complete`, every
     field, the table holding the newest entries;
   - names re-inserted by index from the dynamic table, while each insertion evicts the oldest: `Complete`;
   - a block opening with size updates to 0 and back to the ceiling, then insertions up to the decoded bound: `Complete`;
   - a block lowering the capacity to an eighth of the decoded bound, then inserting up to it: `Complete`;
   - an entry larger than the capacity within the decoded bound: `Complete`, the table emptied;
   - ten blocks in a row, each inserting up to the decoded bound: every one `Complete`, since the count is per block.
2. **`HpackBlockBounds_OverDecodedBoundWithinCapTests`:**
   - **the decoder:** a block inserting exactly its limit, over its decoded bound, gives `ExceededDecodedSizeLimit`. The
     table holds what the block left, and the next block decodes against it.
   - **the session**, default profile: a response that inserts exactly 65536 and emits 65578 gives one `StreamClosed`
     with `ENHANCE_YOUR_CALM` and one `RST_STREAM` written, and the connection stays open. The next response, on a
     second stream, names an entry the refused block inserted and decodes to it.
   - **the fingerprint:** a first block inserting exactly 131072 is refused for its decoded size, with no code: today's
     refusal.
3. **`HpackBlockBounds_EnormousCapacityTests`:** a decoder whose capacity is exactly `SIZE_MAX / 2 + 1`, so that a
   doubling that wrapped would give 0 and refuse any insertion, with a decoded bound of zero, decodes an inserting
   block without the cap firing. Twice its capacity must not wrap (§2.1). The decoder and the table accept that
   capacity, since neither checks it (`HpackDecoder.h:110-118`, `HpackDynamicTable.h:431-445`).

For the work, every one past the decoded bound:
4. **`HpackBlockBounds_PastTheBoundBehaviourTests`:**
   - each kind of bad index is `COMPRESSION_ERROR`: 0, and beyond both tables, in an indexed field; a name index beyond
     both tables in each of the three literals;
   - a malformed Huffman string, and a string running past the block, are `COMPRESSION_ERROR`;
   - a size update after a field is `COMPRESSION_ERROR`;
   - inserting literals still insert: the table after the block equals the table after the same block decoded with no
     bound;
   - the outcome is `ExceededDecodedSizeLimit`, and `fields` is empty.

### 7.3 The cases red against the unfixed code, green after

Each is deterministic: a pure input, whose outcome before the fix is a return or a stream reset, or a count above zero,
and after it a throw, a connection error, or zero.

For the cap:
1. **`HpackBlockBounds_InsertionCapEdgesTests`**, the decoder. Each limit is tested at the limit, which is not refused,
   and at the limit plus one, which raises `Http2ProtocolException` with `ENHANCE_YOUR_CALM` read from
   `eh::errinfo_http2_error_code`:
   - **the decoded-bound term:** capacity 4096, decoded bound 65536, limit 65536;
   - **the capacity term:** capacity 4096, decoded bound 1000, limit 8192;
   - **a size update moving the capacity inside the block, both ways:**
     - an update to 1024 gives a limit of 2048, against a decoded bound of 100;
     - after a block that lowered the capacity to 512, an update back to 4096 gives 8192, not 1024;
   - **an entry larger than the capacity:** capacity 256, decoded bound 0, limit 512. One 300-octet entry and one of
     212 are not refused; 300 and 213 are. Counting the 300 as nothing would not refuse them.
2. **`HpackBlockBounds_RollbackOnRefusalTests`:** a decoder primed by one block, then a refused block that opens with a
   size update and inserts past its limit. Afterwards the table is exactly the primed one: every entry, the size, and the
   capacity before the update. A block naming the primed entries then decodes to them.
3. **`HpackBlockBounds_SessionConnectionErrorTests`.** Each profile is tested at its limit, which resets the stream and
   keeps the connection open, and at the limit plus one. That ends the connection:
   - `isClosed( )` and `connectionErrorCode( )`;
   - the `ConnectionError` event and its code;
   - the stream's `StreamClosed` with `ENHANCE_YOUR_CALM`;
   - a GOAWAY with `ENHANCE_YOUR_CALM` written, and no `RST_STREAM`.

   The profiles:
   - the default profile, at 65536;
   - the Chrome-shaped profile, at 262144;
   - `SessionLimits::maxDecodedHeaderListSize` 1000 at the default table, at 8192: the capacity term at the session.
4. **`HpackBlockBounds_FingerprintRefusalTests`.** Each is checked with `requireRefused( )`
   (`TestHttp2Fingerprint.h:554-620`): whole, where the code must be `ENHANCE_YOUR_CALM`, and an octet at a time, where
   the reason is checked. The cap's reason is its own, so both tell its refusal from the decoded-size one. Each first
   block carries the request's pseudo-headers ahead of its insertions, so that it is over its decoded bound at its edge:
   - a first block inserting 131073;
   - a first block opening with a size update to 16384 and inserting 65537. The same block inserting 65536 is refused
     for its decoded size instead, with no code.

For the work:
5. **`HpackBlockBounds_DroppedFieldsAreNotBuiltTests`** uses §5.3's counter. It compares two decoders primed alike, given
   one block and the same block with representations appended past its bound. The appended representations name one
   entry, whose 100-octet name and 900-octet value are both past any library's inline string capacity: 64 indexed
   fields, and 64 literals without indexing naming it by index. Each of those literals carries an empty value, not
   Huffman coded. After the fix the decoder still decodes every value (§5.1), so a value longer than a library's
   inline capacity would still be allocated, and the green would fail on that library. That capacity is 22 characters
   on libc++, and 15 on libstdc++ and MSVC: libc++'s measured (`logs/l7/cs11/entry-layout-probe.log`), libstdc++
   15.2's read at its `bits/basic_string.h:218` (VERIFIED), and MSVC's INFERRED.
   - **The positive control comes first.** `fields` is reserved before the counter is armed, and the count must be at
     least the kept fields' name and value lengths, each of which is past any library's inline capacity. Every library
     meets that lower bound, since a kept string past the inline capacity costs at least its length plus one.
   - **Then the two decodes:** the appended representations cost more than 64 x 1000 octets before the fix, and 0
     after.
   - The outcome and the table are identical for the two blocks.
   - Under a sanitizer the case skips itself, and is listed under SKIPPED CASES (§5.3).

### 7.4 The inputs

- **The cap's inputs are plain literals with incremental indexing**: a new name and a value, never Huffman coded. So
  every counted octet is carried in the block, plus RFC 7541 §4.1's 32 per entry.
- **§7.3.5 is the one input that names a table entry repeatedly**, at 64 times, which is what it exists to measure.
  *As built: 64 indexed fields and 64 literals name the entry; §7.2.1's second block also names the newest entry ten
  times, as an inserting literal's name.*
- **The largest block is about 210 KB**, inside the session's 256 KB block bound and its 64 `CONTINUATION` frames.
  Nothing a case allocates reaches a few megabytes. *As built: the largest is the Chrome-shaped session's at the limit
  plus one, 261,714 octets in 16 frames, 430 under the block bound; each block at the cap's edge is asserted within the
  bound before it is fed (`requireSessionAtTheEdge( )`), and §7.2.2's session block is about 64 KB.*
- **Each count is computed in the case** from the entry sizes and asserted, so a change in an entry's size cannot move
  an edge unseen.

### 7.5 Recipes

One `--log_level=message --run_test=<case>` line per case in `notes.txt`, appended under a "# CS-11" heading.

### 7.6 Runs, tier 1 and the diagnostic

- **Each red and each green is logged**, the case run alone. Then `utf_baselib_h2core2` runs whole, and
  `utf_baselib_h2core` once, since it holds the HPACK and session cases that already exist.
- **50 runs of `utf_baselib_h2core2` at the end**, the default regression count. The cases are deterministic and need
  no rate. The runs are recounted from the raw log.
- **The `.d` files of the modules built** show that FrameCodec.h was already in every closure that includes
  `HpackDecoder.h` (§3.1).
- **Before the commit, the matrix**, as the maintainer decided on 2026-12-21 (`l7/LEDGER.md`, "MAINTAINER, asked
  AGAIN"):
  - **At gcc debug and clang release, the whole suite, through the gate.** It is compared against the baseline the
    gate captured at the parent (`l7/cs11-gate.sh`), since this is a core change-set.
  - **At clang debug and gcc release, the 44 affected modules.** This is the reading
    `parallel-implementation-workflow.md` §4.5 gives "affected": every module whose object depends on a header this
    unit changes, read from the `.d` files.
    - The headers are `DataModelObjectDefs.h`, `BrowserProfiles.h`, `HpackDecoder.h`, `HpackDynamicTable.h`,
      `Fingerprint.h` and `http2/Globals.h`. `utf_baselib_data` and `utf_baselib_h2core2`, whose own files change,
      are among the modules they reach.
    - 26 modules reach the data model, and the same 19 reach each of the three HPACK and HTTP/2 headers.
      `utf_baselib_httpclient4` is in both, so together they are 44.
    - `Fingerprint.h` and `BrowserProfiles.h` each reach one module, already among them. The other 16 modules reach
      nothing this unit changes.
    - The set is read from the gcc debug tree the gate built at the parent
      (`logs/l7/cs11/affected-modules-dfiles.log`).
    - A static walk of the includes gives the same 44 (`logs/l7/cs11/review/u2-affected-modules-static.log`). It
      ignores `#if`, so no other module reaches a changed header in any cell.
    - If the unit comes to change any other file, the set is read again from the `.d` files at the change.
  - **The maintainer first answered "the whole suite"**, against this note's premise, since withdrawn, that Decision 3
    reaches almost every module (U2-1). Asked again with the measured set, the maintainer took the 44, and took the
    rule below in place of parent baselines for those two cells.
  - **Reading the two cells that have no baseline.** A failure at clang debug or gcc release is pre-existing only in
    two cases:
    - the gate's parent captures show it: a case in their `nondet` lists, or `utf_baselib_jni`'s exit 200 at
      teardown;
    - the module fails the same way when it is built and run at the parent in that cell. That build is made in a
      worktree of its own at the parent commit. The main worktree holds the unit, and is never stashed or reverted
      for it.

    A timing case is first checked against the clock steps and re-run (`l7/LEDGER.md`, 00:32:40). Anything else is a
    regression. In every cell, `utf_baselib_h2core2` lists no SKIPPED CASES: in an unsanitized build, a skip is a
    failure of §5.3's detection, not a pass. The gate's compare reports a newly skipped case
    (`utf_runlog.py:542-545`); the other two cells would not.

    *As built, 2026-12-21: the gcc release cell found `utf_baselib_h2client4` not compiling. gcc 15 at release
    inlines `TestConnectionPool.h:2547`, cannot rule out a null task there, and its `-Wstringop-overflow` fails the
    build. Built at the parent in a worktree of its own, by the rule above, it fails the same way, so it is
    pre-existing. It is folded into this unit as the nearest open change-set: that call site now checks the task
    before using it, and the module is run again in the other three cells. Its header is included only inside
    `utf_baselib_h2client4`, which is already one of the 44, so the set read again is the same.*
- **Tier 1:** `utf_inventory.py --compare` against the committed baseline, with every line explained in the unit's
  record (`l7/LEDGER.md`). The cases this unit adds are reported by construction, so the baseline is then refreshed
  with `--capture`, in the unit's one commit.
- **Lane 3's diagnostic** (`logs/l7/d/hpack-amplification/diagnostic.patch`) is applied unchanged at clang debug,
  before the fixes and after them. Its output goes to `logs/l7/cs11/`. The patch is cited there by path and sha256
  and is not copied (the unit review's P2-2).
  - **Before the fixes** it ran in lane 3's clean worktree at `cd22d24`, and each restored tree was proven against
    HEAD's blobs.
  - **After the fixes** it runs in the main worktree, on the unit's uncommitted tree.
    - Step 3 has appended `TestHpackBlockBounds.h` to the Main, and a hunk with no trailing context must end the
      file.
    - So the patch goes on with `git apply -C2`, which puts its include just before the unit's, and comes off with
      `git apply -R -C2` (`logs/l7/cs11/review/u3-diag-apply-probe*.log`).
    - The restored tree is proven by the hashes of the module's files and of the headers it reads, and by its list
      of untracked files. Each must equal what it was just before the patch went on.
  - After the cap's fix, it ends at its first row, refused by the cap, because its decoder-only rows expect
    `ExceededDecodedSizeLimit`.
  - A copy changed only in that expectation, and scaled exactly as before, measures each row's refusal and peak
    (`logs/l7/cs11/diag-variant/`). It is run at clang release too, before the fixes and after them.

## 8. The comments this makes false

Each is rewritten in a comment-only step after its fix (§10). Where the passage allows it the rewrite is line for line,
so that the objects the fix produced do not change, and the identity of `utf_baselib_h2core2`'s object is proven by a
forced compile.

Two passages gain text: `HpackDecoder.h:48-61` and `HpackDynamicTable.h:411-414`. Unless each block of comment is
reflowed to its old length, lines added there move the `__LINE__` that `BL_CHK_ARG` bakes in below them
(`HpackDecoder.h:225`, `:305`; `HpackDynamicTable.h:478`, `:501`). For such a step the proof is the preprocessed source
instead: `-E -P` before and after, whose diff holds only those line numbers. `Fingerprint.h`'s passages lie above its
`BL_CHK` and `BL_THROW` sites, and stay line for line.
- **`Fingerprint.h:183-184`:** "yet the first block's HPACK decode can hold gigabytes before refusing" becomes the bound.
- **`Fingerprint.h:294-299`, the "IT BOUNDS THE LIVE TABLE, NOT MEMORY" paragraph:** it states the bound and that HPACK
  raises it. This is `c34a7ac`'s paragraph, which the plan's §3 requires rewritten.
- **`Fingerprint.h:577-585`, `refuseFromCodec( )`'s comment:** the cap's refusal reads "not well formed" for a limit
  (§3.3).
- **`HpackDecoder.h`:**
  - `:48-61`, "THE TWO FAILURE MODES": the second mode now holds within the cap, and the third, the cap, is named,
    with C1-6's consequence (§6.3): a block within the decoded bound never reaches the cap, but at the default
    profile, which advertises no `SETTINGS_MAX_HEADER_LIST_SIZE`, a conformant peer may send one over the bound that
    does, and then loses the connection rather than the one stream;
  - `:62-68`: "a caller with no limit ... bounds nothing" adds that it caps nothing either;
  - `:189-191`: "The table stays bounded by what we once advertised" becomes "The live table stays bounded ...",
    within its three lines: within a block the table also holds what the block inserted, up to the cap;
  - `:452-459`, `emit( )`'s note: "the caller of this keeps decoding" becomes "until the block ends or its insertions
    pass the cap, and builds nothing it would drop".
- **`HpackDynamicTable.h:411-414`:** add what logical eviction costs - an open block holds all it inserted - and that
  the decoder bounds it. The passage claims no bound today, but it is where the mechanism is described, and the L7-D
  review's R2-3 records that the bound was misread for want of reading it.
- **`Session.h`:** no comment claims the memory is bounded (grep for "memory", "bounded", "unbounded" and "without a
  bound"), so none changes.
- **`Globals.h:254-256`** ("Exceeding it is a STREAM reset ...") is made incomplete by the cap: a block that also
  inserts past the cap ends the connection, and is not decoded to its last octet. The three lines are rewritten,
  three for three, in §10's step 6, keeping the 17 spaces before each `*`:

  ```
                   * Decoded header-list octets - name, value and 32 per field (RFC 9113 6.5.2).
                   * Exceeding it is a STREAM reset with ENHANCE_YOUR_CALM, the block decoded to
                   * its end - unless it also passes HpackDecoder's insertion cap: a connection error
  ```

- **Each fix step** carries comments only on the lines it adds.

## 9. Security considerations

**The bound on memory.** While one header block is decoded, the dynamic table holds at most:
- what it held when the block opened: its live entries, at most the capacity of that moment;
- what the block inserts: at most the larger of the decoded bound and twice the capacity, counted in RFC 7541 §4.1
  octets.

Beside the table, there are the fields kept, at most the decoded bound; the compressed block, at most 256 KB; and one
representation in flight. So per block:

| Decoder | Table during one block, at most |
| --- | --- |
| The session, default profile | 4096 + 65536 octets of entries |
| The session, Chrome-shaped | 65536 + 262144 octets |
| `Fingerprint.h`'s first block, on a fresh table | 131072 octets |

**The Chrome-shaped row is the worst case for every loaded profile.** The profile loader refuses one that advertises
more than 65536 for `SETTINGS_HEADER_TABLE_SIZE` or more than 262144 for `SETTINGS_MAX_HEADER_LIST_SIZE`
(`BrowserProfiles.h:224-225`, `:983-1001`). A profile or `SessionLimits` built in code raises the cap with its own
decoded bound, and is bounded only by the settings' 32 bits.

- **Real memory is a small constant times the counted octets.** §4.1 counts 32 octets per entry.
  - On this build's libc++ an entry costs its 56-octet `HpackField`, plus a heap block for any string past 22
    characters. That is at most 1.75 times the count in what libc++ requests, and about 1.95 times with glibc's
    overhead per allocation (INFERRED).
  - On libstdc++, the gate's gcc, `HpackField` is 72 octets, since its strings are 32. So an entry of short strings
    costs up to about 2.3 times its count there, with the deque's 512-octet nodes (INFERRED; the node size is
    libstdc++ 15.2's `bits/stl_deque.h:95`, VERIFIED).
  - The libc++ layout is VERIFIED (`logs/l7/cs11/entry-layout-probe.log`: `HpackField` 56 octets, `std::string` 24
    with an inline capacity of 22, a deque block of 73 entries). The diagnostic's peak after the fix is the
    measurement.
- **Before this change-set** the same quantity was bounded only by about half the block bound times the capacity: 8 GiB
  at a 64 KB table, as `Fingerprint.h:296` says, and 0.5 GiB at 4 KB. Lane 3's shape, extrapolated, held about 6.0 GiB
  and 0.5 GiB.

**The bound on work.** It is §5.2's: linear in the block and the two limits, at most about 1.2 MB of copying and
decoding per block under the Chrome-shaped profile. Before, it was about 16 GiB in the session at a 64 KB table.

**The fix.**
- The per-block insertion cap: a connection error with `ENHANCE_YOUR_CALM`, raised as the session's other per-block caps
  are, and kept as the refusal's code by `Fingerprint.h`.
- No field built, past the decoded bound, that would be dropped.

**Not changed:** the encoder side, whose blocks are our own header lists; and RFC 9113 §4.3's handling of a block that
cannot be decoded.

## 10. The steps of the one commit

The unit lands as ONE commit, by the maintainer's workflow. Its work is done in these steps, in this order, in the
working tree. Each step's red or green is logged before the next step begins.

That is the maintainer's decision of 2026-12-20: one commit per unit, chosen over a series split by kind
(`l7/LEDGER.md`). For this workflow it sets aside three written rules: AGENTS.md's "Never Mix Changes", the parallel
workflow's "comment-only changes never ride in a logic commit" (`parallel-implementation-workflow.md:111`), and tier
1's "refreshes the baseline, in a commit of its own" (`src/utests/AGENTS.md:133`). The steps keep what those rules
protect:
- each comment-only step carries its own proof that no code moved (§8);
- the baseline refresh is the commit's only change under `notes/reviews/`, so its manifest diff is still read line by
  line on its own.

1. This note, agreed.
2. Decision 3, which is independent of this note: the include, its guard, and `BrowserProfiles.h`'s history.
   - Its red, its green and `utf_baselib_h2profiles`' object identity were measured at lane 3's `cd22d24`
     (`logs/l7/cs11/d3-*.log`), and its three files were carried into the main worktree byte for byte, checked by hash.
   - The unit review's round 1 then corrected two of its comments: the guard's claim to fire on every compiler (U1-8)
     and the date both files gave (U1-16). So the evidence is taken again in the main worktree, after those edits:
     the guard's red and green, one translation unit compiled without the include and with it; and
     `utf_baselib_h2profiles`' object identity between the parent's two headers and the unit's.

After the agreement line:

3. The cap's characterization cases (§7.2, 1 to 3), green on the unfixed code.
4. The cap's red cases (§7.3, 1 to 4), red on the unfixed code, logged.
5. The cap: `HpackDecoder.h` only. It adds the counter, the limit, the check, the raise and the FrameCodec.h include.
6. The cap's comments (§8), comment-only, with the identity proof. `Globals.h:254-256`'s three lines are among them.
7. The work's characterization case (§7.2, 4), green on the unfixed code.
8. The work's red case (§7.3, 5), with `AllocationCounter.cpp`, red on the unfixed code, logged. The module's whole run
   at this step shows the replacement harmless to every other case, in an unsanitized build. Under a sanitizer it is
   compiled out (§5.3).
9. The work: `HpackDecoder.h`'s `decodeIndexed( )` and `decodeLiteral( )`.
10. The work's comments (§8's `emit( )` note), comment-only.
11. `utf_baselib_h2core2`'s size note in its Main, comment-only, with the measured sizes.
12. The validation before the commit (§7.6), then the records (§11) and tier 1's baseline refresh.

## 11. What this note leaves open

- **The records change in the unit's commit** (§10's step 12). They were found by searching `notes/plans/` for
  `CS-11`, `Decision 3` and `Decision 4`. The search for the two consolidations used their records' names, `raiser`,
  `str::ascii` and `ASCII fold`. *The texts below are those records as CS-11's commit left them. The raiser's and the
  ASCII fold's moved on with their own units, on 2026-12-21: their records, their owed list entries, the locale record
  and the plan now say that both landed.*
  - The plan, `http2-l7-execution-plan.md`:
    - `:400-402`, "each as its own commit", is superseded by the maintainer's one commit per unit (2026-12-20). The
      plan records that decision there, with the rest of the 2026-12-20 workflow change: sequential units, one
      reviewer, and the order of the units. The order is CS-11; then the two decided consolidations; then L7-B's part
      2, L7-F, L7-E, L7-G and L7-H; then L8. The phase table (`:554-560`) gains a dated line: what remains of phase
      1, L7-B's part 2, and phases 2 and 3 now run as those units, one at a time, in the main worktree;
    - Decision 4 and its refinement (`:418-437`) gain C1-6's answer (§6.3), with its two reversing conditions, and
      what landed;
    - Decision 3's "its own commit in CS-11" (`:444-446`) is superseded likewise, and gains what landed;
    - the L7-D row (`:485`) says that its memory bound came from CS-11, and where it landed.
  - The design, `http2-design.md`: the "Bounded work" note (`:682-692`) becomes what landed, and §4.6 (`:755-768`)
    gains the cap below its table, not as a row of it: its rows are configurable (`:757`) and the cap is derived. The
    text:
    > One bound is derived rather than configured: the octets one header block inserts into the HPACK dynamic table,
    > at most the larger of the decoded bound and twice the table's capacity. Beyond it the connection ends with
    > `ENHANCE_YOUR_CALM`. At the default profile, which advertises no `SETTINGS_MAX_HEADER_LIST_SIZE`, a conformant
    > peer can reach it (CS-11, C1-6).

    The first row's "On breach" becomes "stream reset; block still consumed, unless it also passes the insertion cap
    below". So placed, `Session.h:68-77` stays true, and `Session.h` keeps no comment change (§8).
  - The consolidation record gains the new call site (§3.1), as a text correction:
    - its `FrameCodec.h:521` row, "public **only** because `FrameReaderT` in the same header uses them", names the
      new caller: "static, and public because `FrameReaderT` in the same header uses them, and, since CS-11,
      `HpackDecoderT` in `HpackDecoder.h` calls `throwConnectionError`";
    - its `Session.h:1337` row becomes the forwarder it now is (`Session.h:1532-1538`);
    - its "all of them render one of two message formats" excepts `HpackHuffman.h:79`'s third;
    - its `:35` names `HpackDecoderT` beside `FrameReaderT`, as a caller that must move to the shared pair before
      `FrameCodec`'s two become private;
    - its status line becomes: "**Decided:** 2026-09-19, by the maintainer. **Status:** DECIDED, **not yet
      implemented.** It is its own change-set. It was scheduled after L4, which has landed. On 2026-12-21 it was
      queued as its own unit, right after CS-11, whose decoder now calls `FrameCodec`'s raiser. Nothing is blocked on
      it."
  - The consolidated owed list, `astra-remediation-owed-work.md`, gains the two decided consolidations that were on
    no owed list: `http2-error-raiser-consolidation-record.md` and `ascii-fold-consolidation-record.md` (the sweep of
    2026-12-21). Both were DECIDED 2026-09-19 and scheduled after L4. Each stays owed as core work the maintainer
    requires as its own change-set, and is queued as its own unit right after CS-11. The entry goes under "Not part
    of this remediation at all" (`:788`), after the decompression paragraph:
    > **Added 2026-12-21, by CS-11's sweep: two decided consolidations that were on no owed list.** They are the
    > shared HTTP/2 error raiser in `Globals.h`
    > ([`http2-error-raiser-consolidation-record.md`](http2-error-raiser-consolidation-record.md)) and `str::ascii`
    > in `core/StringUtils.h` ([`ascii-fold-consolidation-record.md`](ascii-fold-consolidation-record.md)). Both were
    > DECIDED 2026-09-19, each as its own change-set, "scheduled after L4", which has landed. Each is owed as core work
    > the maintainer requires as its own change-set, and is queued 2026-12-21 as its own unit, right after CS-11. Not
    > done.

    The ASCII fold record's status line becomes: "**Decided:** 2026-09-19, by the maintainer. **Status:** DECIDED,
    **not yet implemented.** It is its own change-set, gated on the whole suite. It was scheduled after L4, which has
    landed. On 2026-12-21 it was queued as its own unit, right after CS-11. Nothing is blocked on it."
  - The locale record, `simplehttptask-locale-dependent-framing-record.md`: its "related seam" paragraph (`:48-54`)
    gains a dated line: "*Decided 2026-09-19: `str::ascii` in `core/StringUtils.h`
    ([`ascii-fold-consolidation-record.md`](ascii-fold-consolidation-record.md)), which rules out `HeaderList`'s
    surface. Queued 2026-12-21 as its own unit, right after CS-11. Not done.*"
  - The Windows matrix handoff, `windows-matrix-handoff.md`, gains the items below.
- **C1-6 is decided:** (A), taken 2026-12-20 (§6.3). The unit's commit records it, with its two reversing conditions,
  in the plan's §3 Decision 4. It documents the consequence in `HpackDecoder.h`'s third failure mode (§8) and below
  the design's §4.6 table (above).
- **The limit is derived from two configured values**, so it needs no `SessionLimits` row of its own. Making it
  configurable on its own would be a decision.
- **x86 and Windows**, which the Windows round runs. They are recorded in the Windows matrix handoff in the unit's
  commit:
  - The saturation of §2.1 is a 32-bit concern, and §7.2.3 runs it on every platform at that platform's width.
  - The allocation counter under MSVC's CRT is INFERRED. Windows compiles at C++14, where the STL frees through the
    sized delete, and its default should forward to the replaced unsized one (§5.3).
  - If the counter is unusable there, candidate 2 is built then, as §5.3 specifies.
  - Decision 3's guard is inert under cl.exe without `/permissive-`, and under clang-cl below C++20, which parse a
    template's member bodies only when one is instantiated (U1-8). The Windows round needs only to build it.

**Agreement: 2026-12-21.**
- **Reviewed:** three rounds by an Opus reviewer (`l7/reviews/cs11-unit-review.md`, "Round 1" to "Round 3"). They
  covered revisions 2 to 4 of this note, and Decision 3's three files as they stand in the main worktree, by sha256:
  `DataModelObjectDefs.h` `bcabd41c...`, `BrowserProfiles.h` `1a42db81...` and `TestDataModelSelfContainment.cpp`
  `dfb6afce...`.
- **Agreed by the reviewer** on revision 4 (sha256 `be09fbaf...`). Round 3's U3-1 to U3-9, text only, are taken in
  this revision as the review words them.
  - §7.6 records the maintainer's decision of 2026-12-21. The 44 affected modules are built and run at clang debug and
    gcc release, and read by §7.6's rule. The whole suite runs at gcc debug and clang release, through the gate.
  - The reviewer read this revision against revision 4 before this line was added (sha256 `8415a7f8...`), and
    confirmed it.
- **Agreed by the orchestrator**, who checks this revision against the review.
- **The mechanism, §1 to §5.2, is r1's.** The rounds changed §5.3's control, §6.3 (C1-6's answer), §7.6, §10, §11 and
  the text. Decision 4 is implemented to this note, in §10's steps 3 to 12.
