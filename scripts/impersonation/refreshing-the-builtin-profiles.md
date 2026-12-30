# Refreshing the built-in browser profiles

**For:** whoever refreshes the library's four built-in browser profiles, by hand. Since 2026-12-23 that is the
maintainer (the L7 plan's §6). This page assumes you know the repository's build, and nothing of the work that wrote
the profiles.

**The designs behind it:** `notes/plans/issues/l7-e-builtin-profiles-design.md` (the profiles and their sources) and
`notes/plans/issues/l7-h-vectors-and-refresh-design.md` (the vectors and this procedure). The second set of pinned
files, for ordinary requests, comes from CS-23 of `notes/plans/http2-full-review-implementation-plan.md`.

---

## 1. What a refresh is

The library ships four browser profiles: Chrome, Edge, Firefox and Safari. Each one says how the library's TLS and
HTTP/2 connections and its request headers should look so that a server sees that browser. They are not written by
hand. They are derived from the published recordings of [lexiforest/curl-impersonate](https://github.com/lexiforest/curl-impersonate),
the maintained fork of the original curl-impersonate, which records real browsers' handshakes.

When the fork publishes a release with newer browsers, a refresh brings the profiles up to those versions. It
re-imports the recordings, regenerates every file derived from them, re-pins the test vectors which record what the
library sends, and commits it all as one change.

A refresh which only moves the browsers' versions is routine: the profiles' ids, the `user-agent` values, Chrome's
and Edge's `sec-ch-ua` values, and the texts which name the release or the versions - the citations, two of Edge's
deviations and the header's comments - change, and nothing else. A refresh in which anything else changes is a
**profile change**, which needs more care (§6).

## 2. When to refresh

- **When curl-impersonate publishes a release with newer browsers.** Browsers release about monthly (Chrome, Edge,
  Firefox) or yearly (Safari), and the fork follows them; the profiles go stale as the browsers move on (design
  D10). There is no scheduled job: a refresh imports downloaded data, which is untrusted, so it is reviewed by a
  person each time.
- **Not for any other reason.** Two other kinds of change also re-pin the vectors (§6.2, §6.3), but they are not a
  refresh: they change the library, not the profiles.

## 3. The files a refresh touches

Every file below is either imported, generated, pinned or hand-written. **Nothing generated or pinned is ever edited
by hand**: re-run what writes it.

| File | What it is | Written by | Held by |
|---|---|---|---|
| `src/utests/utf_baselib_h2profiles3/data/*.yaml` | The cited recordings, byte for byte | `builtin_profiles.py import` | PROVENANCE's sha256s; the pytest file |
| `src/utests/utf_baselib_h2profiles3/data/curl.patch.excerpt` | The fork's target-table entries and their struct, cut from `patches/curl.patch` | `import` | the same |
| `src/utests/utf_baselib_h2profiles3/data/LICENSE`, `LICENSE.original` | The fork's and the original project's MIT notices | `import` | the same |
| `src/utests/utf_baselib_h2profiles3/data/PROVENANCE` | Each stored file's origin and sha256, the release, the commits, the excerpt's line ranges | `import` | the pytest file |
| `src/utests/utf_baselib_h2profiles3/data/README.md` | The sources' story, for a reader | **by hand** | the pytest file and `utf_baselib_h2profiles3`: it must name the release and both commits, and no other full commit |
| `src/include/baselib/httpclient/impersonation/BuiltinProfileDocuments.h` | The four profiles, as the library compiles them | `builtin_profiles.py generate` | `builtin_profiles.py check`; the pytest file |
| `src/utests/utf_baselib_h2profiles5/data/browser-<family>.txt` | The browsers' own fingerprints, or what they are computed from | `generate` | `check`; the pytest file |
| `src/utests/utf_baselib_h2profiles5/data/vectors-<family>.txt` | What the library sends for each profile, written out | the test module's **pin mode** (§5, step 9) | every run of `utf_baselib_h2profiles5` |
| `src/utests/utf_baselib_h2profiles6/data/shapes-<family>.txt` | What the library sends for each profile's ordinary requests: with a body, a cookie or the caller's fields, behind a redirect, and after a cancel | the test module's **pin mode** (§5, step 9) | every run of `utf_baselib_h2profiles6` |
| `src/utests/utf_baselib_h2profiles/TestBrowserProfiles.h` | The four ids, and the citation's prefix | **by hand** | its own case |
| `src/utests/utf_baselib_h2profiles3/TestBuiltinProfileSources.h` | The cited recordings' names, every stored file's, and each family's target | **by hand** | its own cases |
| `scripts/tests/test_impersonation_builtin_profiles_unit.py` | The release, its commit and the excerpt's parts, which its cases pin | **by hand** | itself |
| `scripts/impersonation/builtin_profiles.py` | `FAMILIES` and `EDGE` (what is cited), and the tables of names it knows | **by hand**, when a refresh needs it | the pytest file |
| `notes/reviews/major/update_2026/baseline/inventory.json` | Tier 1's baseline, which holds every test data file's content | `scripts/utests/utf_inventory.py --capture` | tier 1 (`scripts/utests/check_split.sh`) |

## 4. Before you start

- **A Linux host with this repository, and its build working,** with the devenv7 distribution the makefiles use.
- **The project's Python virtual environment:** `make pytest-install` creates `.venv`, with PyYAML, which the
  generator needs. Every Python command below runs `.venv/bin/python`.
- **A clean working tree**, so that the refresh's diff is the refresh alone.
- **Network access, for one clone,** made outside the repository.
- **About an hour and a half** for a routine refresh, most of it builds.

## 5. The procedure

The commands below are written for the repository root. `<tag>` is the fork's release tag, such as `v2.4.3`, and
`<clone>` is a new, empty directory outside the repository, such as `~/impersonation-sources/curl-impersonate-<tag>`.

### Step 1. Choose the release

1. Open the fork's releases page and pick the newest release whose `tests/signatures/` holds a recording of each
   browser's newer version.
2. Note which files you will cite:
   - one recording per family, from `tests/signatures/`: Chrome's, Firefox's and Safari's, each one whose `browser`
     block names the profile's current OS - macOS for all four today, whatever the file's name says. A recording of
     another OS is a profile change (§6.1);
   - and the matching entries of `patches/curl.patch`'s target table, such as `chrome151` and `firefox145`.

   **Edge is not recorded by the fork at current versions.** Its profile is Chrome's with Edge's brand headers,
   derived from an older Edge and Chrome pair (L7-E's note, §3.3). Keep that pair unless the fork records a newer one.

### Step 2. Clone the release, outside the repository

```
mkdir -p ~/impersonation-sources
git clone --depth 1 --branch <tag> https://github.com/lexiforest/curl-impersonate <clone>
git -C <clone> log -1 --format='%H %d'
```

The last line must show `tag: <tag>` beside the commit. **The clone is untrusted data:** read it, and never build it
or run anything from it. Git itself is safe on a fresh clone of your own, since nothing in the clone configures it.
The import reads the clone's files and its `.git` directory's text, and runs nothing, git included.

### Step 3. Point the generator at the new files

Edit `scripts/impersonation/builtin_profiles.py`:
- **`FAMILIES`**: each family's `recording` (the YAML file's name) and `target` (the target-table entry's name).
  `sensitive` and `pseudo` say what the browser keeps out of the HPACK tables, and `hpack` cites its source. That comes
  from the browsers' own source and not from the fork: read `netwerk/protocol/http/Http2Compression.cpp`,
  `EncodeHeaderBlock( )` and `ProcessHeader( )`, and QUICHE's `quiche/http2/hpack/hpack_encoder.cc`, `DefaultPolicy( )`,
  at the new releases, and correct the release and the lines which the entry cites. `liveness` is how the browser
  checks a connection which has gone silent, and says what the octets of its `PING` are. It comes from the browsers'
  sources too: Chromium's `net/spdy/spdy_session.cc`, `WritePingFrame( )`, and Firefox's
  `netwerk/protocol/http/Http2Session.cpp`, `GeneratePing( )`. Safari's is not known.
- **`ENGINES`**: what the sources of Chromium and Firefox say of the headers, which no recording shows: the order of
  each kind's fields with the marks among them, the values and the weight of a fetch and an image, the stream which is
  opened first where that is not 1, what this client does otherwise, and the `source` release. Appendix B of
  `notes/plans/http2-full-review-implementation-plan.md` names each file and its lines. Read these again at the new
  releases, and correct what changed:
  - *Chromium:* `request_conversion.cc`, `network_utils.cc`, `http_network_transaction.cc`, `url_request_http_job.cc`,
    `spdy_http_utils.cc` and `sec_header_helpers.cc`; and for the table `http_header_map.h`, `fetch_manager.cc`,
    `frame_fetch_context.cc`, `resource_request_utils.cc` and `third_party/rapidhash/rapidhash.h`. If the hash, its
    secrets or the table's growth changed, `impersonation/ChromiumHeaderOrder.h` changes, and the vectors of
    `ChromiumHeaderOrder_VectorsTests` with it. That is a profile change (§6.1);
  - *Firefox:* `nsHttpHandler.cpp`, `HttpChannelParent.cpp`, `FetchDriver.cpp`, `HttpBaseChannel.cpp`,
    `nsHttpHeaderArray.h`, `nsHttpChannel.cpp`, `nsHttp.cpp` and `Http2Stream.cpp`.
  `generate` stops when a page load's order here is not the recording's.
- **`EDGE`**: only if the fork now records a newer Edge and Chrome pair, as `evidence`.

Leave everything else alone for now: step 5 tells you if more is needed.

### Step 4. Import

```
.venv/bin/python -I scripts/impersonation/builtin_profiles.py import --release <tag> <clone>
```

It replaces the stored sources in `src/utests/utf_baselib_h2profiles3/data/` and writes `PROVENANCE`. It refuses,
naming the reason, a clone whose HEAD is not the tag's commit. The original project's licence is kept from the
earlier import unless you pass `--original-licence <file> --original-commit <full-commit>`. To refresh it as well:
take the commit from `git ls-remote https://github.com/lwthiker/curl-impersonate HEAD`, download
`https://raw.githubusercontent.com/lwthiker/curl-impersonate/<commit>/LICENSE` into a new directory outside the
repository, and pass that file and that commit.

### Step 5. Generate, and check

```
.venv/bin/python -I scripts/impersonation/builtin_profiles.py generate
.venv/bin/python -I scripts/impersonation/builtin_profiles.py check
```

`generate` rewrites `BuiltinProfileDocuments.h` and the four `browser-<family>.txt`. `check` must then say the header
is what `generate` writes.

**`generate` stops on anything it does not know, or cannot express,** and names it: a cipher suite, a group, a
signature algorithm, an extension, an HTTP/2 frame or a field, or a value the library cannot send. That is
deliberate. A new thing in a recording needs a decision about what it means, and the refresh is then a profile change
(§6.1), not a routine one.
- **A new cipher suite, group or signature algorithm** goes into `CIPHER_SUITES`, `GROUPS` or
  `SIGNATURE_ALGORITHMS`, with its IANA name. A suite the linked OpenSSL compiles out goes into `COMPILED_OUT` as
  well.
- **A new extension** goes into `EXTENSIONS`, with `None` if the library sends it, or with the deviation text which
  says why it is not sent; and into `EXTENSION_CODES`, the table of extension names to their code points, which the
  browser files use.
- **A value the library cannot express** - a SETTINGS value above the loader's ceiling, a TLS version other than 1.3
  and 1.2, key shares out of the groups' order, a header the loader cannot compose - is not an edit here. It needs
  the library changed first, in a change-set of its own gated as core code, or a decision to list it as a deviation
  (§6.1).
- **A new frame, field or key** means the recording's format changed: read the generator's reader for it first.

Then run `generate` again.

### Step 6. Update the hand-written pins

- **`src/utests/utf_baselib_h2profiles/TestBrowserProfiles.h`:**
  - the four ids in `builtIns[]`, which carry the browsers' versions, such as `chrome-151-macos`;
  - the citation's prefix, `"source: lexiforest/curl-impersonate <tag> <short commit> tests/signatures/"`, in the same
    case.
- **If `ENGINES` changed,** the lists which are written by hand: `requireKindsAreTheBrowsers( )` in
  `src/utests/utf_baselib_h2profiles3/TestBuiltinProfileSources.h`, and
  `src/utests/utf_baselib_h2profiles6/TestProfileBrowserOrder.h`. Write them from the browser's source, never from what
  the client sends.
- **`src/utests/utf_baselib_h2profiles3/TestBuiltinProfileSources.h`:** `g_chrome`, `g_firefox` and `g_safari`; the
  file names `storedFiles( )` lists, Edge's pair included; and the target each of the four
  `BuiltinProfiles_*MatchesItsSourcesTests` names, such as `"chrome151"` (Edge's case names Chrome's).
- **`scripts/tests/test_impersonation_builtin_profiles_unit.py`:** the release's tag, wherever it is written as a
  string; `COMMIT`, its full commit; the citation's prefix; and the excerpt's parts: the new targets' labels, in
  `FAMILIES`' order, and Chrome's pair, `((4, L + 3), (1, L))` while Chrome's part is the excerpt's first. `(1, L)`
  is the excerpt range the new `PROVENANCE` gives that part, and `(4, L + 3)` its range in the stand-in patch, which
  writes three filler lines before each part. The file's import cases build that stand-in clone at the pinned tag, so
  they move with it; a failing assertion on the pair prints the one the stand-in gives.
- **If a licence changed** - the original project's, refreshed in step 4, or the fork's `LICENSE` - its first lines
  are pinned: `LICENSE.original`'s by the pytest file and by `TestBuiltinProfileSources.h`'s licence case, and
  `LICENSE`'s first line by the same case. Read what changed before editing those pins: a licence which is no longer
  MIT changes whether the files may be stored at all.

A search finds them: `git grep -n "<old tag>\|<old short commit>\|<old browser version>" src scripts`.

### Step 7. Update the sources' story

Edit `src/utests/utf_baselib_h2profiles3/data/README.md`, by hand: the release, the commit and the files in its table,
and the browsers' versions. It must name the release and both commits in full - the fork's and the original
project's, as `PROVENANCE` records them - **and no other 40-character hex string**: the pytest file and
`utf_baselib_h2profiles3` both check it.

### Step 8. Run the Python checks

```
.venv/bin/pytest scripts/tests/test_impersonation_builtin_profiles_unit.py
```

Every case must pass. A failure names the file or the pin which still says the old release.

### Step 9. Build the profile modules, and re-pin the vectors and the shapes

Build each module at clang debug, one at a time, and run it. `<platform>` is this host's build directory's prefix,
such as `ub24-a64`.

```
make -k -j1 utf_baselib_h2profiles3 TOOLCHAIN=clang2010 VARIANT=debug
( cd bld/<platform>-clang2010-debug/utests/utf_baselib_h2profiles3 && ./utf-baselib-h2profiles3 --log_level=test_suite )
```

Do the same for `utf_baselib_h2profiles`, `utf_baselib_h2profiles4`, `utf_baselib_h2profiles5` and
`utf_baselib_h2profiles6`. All but `utf_baselib_h2profiles5`'s vector cases and the cases of `utf_baselib_h2profiles6`
must pass.
- `utf_baselib_h2profiles3` holds the profiles to the new sources;
- `utf_baselib_h2profiles` holds the ids and the citation;
- `utf_baselib_h2profiles4` puts each profile through a session;
- `utf_baselib_h2profiles5` holds each profile's fidelity report to the wire, and its four `ProfileVectors_*` cases hold
  what is sent to the committed vectors;
- `utf_baselib_h2profiles6`'s four `ProfileShapes_*` cases with a data file do the same for ordinary requests, and its
  `ProfileShapes_FetchMatches…` cases hold them to lists written by hand from the browsers' source.

The `ProfileVectors_*` and the `ProfileShapes_*` cases fail now, printing each section which moved, ours and the
committed one side by side.

**Re-pin both sets** with the modules' pin mode, which writes each module's four files from what it sees on the wire:

```
REPO=$(git rev-parse --show-toplevel)
( cd bld/<platform>-clang2010-debug/utests/utf_baselib_h2profiles5 && \
  ./utf-baselib-h2profiles5 --log_level=test_suite --run_test='ProfileVectors_*' \
      -- --output-path "$REPO/src/utests/utf_baselib_h2profiles5/data" )
( cd bld/<platform>-clang2010-debug/utests/utf_baselib_h2profiles6 && \
  ./utf-baselib-h2profiles6 --log_level=test_suite --run_test='ProfileShapes_*' \
      -- --output-path "$REPO/src/utests/utf_baselib_h2profiles6/data" )
```

The `--` matters: it hands what follows to the module's own arguments. Without it, Boost.Test reads `--output-path`
as a misspelt `--output_format`, and stops before any case runs.

A pin run always fails, saying what it wrote: a run given `--output-path` must never look like a pass.

### Step 10. Review the diff - this is the review that matters

```
git diff --stat
git diff src/utests/utf_baselib_h2profiles5/data/ src/utests/utf_baselib_h2profiles6/data/
```

**For a routine refresh, the vectors and the shapes may change only in these lines:** the profile's id in each file's
`profile` section, the `user-agent` lines of every section which holds a request's fields, and the `sec-ch-ua` lines of
Chrome's and Edge's. Everything else in them must be unchanged:
- in the vectors, every `tls.*` and `http2.*` section;
- in the shapes, every line on a frame, on a field's representation and on a body, and the one on how a cancelled
  request's connection ends (`ending: none`);
- every other header line, its order, its casing and its presence.

**And the profiles may change only in what names the versions or the release** (`BuiltinProfileDocuments.h`): the
ids; the `user-agent` and `sec-ch-ua` values; the source citations, with their patch line ranges; Edge's two derived
deviations, which name Chrome's version; and the comments which name the release, the commit and each profile's
version.

If anything else moved, stop: this is a profile change (§6.1).

The `browser-<family>.txt` files change as the new recordings do. That is expected, since they are the browsers' own
values. Read them for sense: a browser's JA4 moving between two versions is normal, and what the files are for.

### Step 11. Compare, and refresh tier 1

Build `utf_baselib_h2profiles5` and `utf_baselib_h2profiles6` again, which copies each one's `data/` into its build
directory, and run them: **every case must pass now.**

```
make -k -j1 utf_baselib_h2profiles5 utf_baselib_h2profiles6 TOOLCHAIN=clang2010 VARIANT=debug
( cd bld/<platform>-clang2010-debug/utests/utf_baselib_h2profiles5 && ./utf-baselib-h2profiles5 --log_level=test_suite )
( cd bld/<platform>-clang2010-debug/utests/utf_baselib_h2profiles6 && ./utf-baselib-h2profiles6 --log_level=test_suite )
```

Then tier 1, whose baseline holds every test data file's content:

```
.venv/bin/python scripts/utests/utf_inventory.py --compare notes/reviews/major/update_2026/baseline/inventory.json
.venv/bin/python scripts/utests/utf_inventory.py --capture notes/reviews/major/update_2026/baseline/inventory.json
.venv/bin/python scripts/utests/utf_inventory.py --compare notes/reviews/major/update_2026/baseline/inventory.json
```

The first comparison reports the data files which changed, and step 6's edits: `TestBrowserProfiles.h`'s built-ins
case, and `TestBuiltinProfileSources.h`'s three names and its four match cases. Anything else needs explaining before
the capture. The last must print `PASS`.

### Step 12. Validate as for any change

By `AGENTS.md`'s rules: the five modules above at clang release and at gcc debug as well
(`TOOLCHAIN=clang2010 VARIANT=release`, then `TOOLCHAIN=gcc1520 VARIANT=debug`), and `scripts/utests/check_split.sh`,
which must print `GREEN`. A refresh changes only generated data in the library, `BuiltinProfileDocuments.h`, so it needs
no whole-suite gate. Besides the five modules only `bl-tool` compiles it, and `utf_baselib_apps3` and
`utf_baselib_apps4` with its commands: build `bl-tool` and run the two modules in all three cells. The Windows matrix runs
the same modules on its next round.

### Step 13. Commit

One commit holds the whole refresh: the stored sources, the regenerated header and browser files, the re-pinned
vectors and shapes, the hand-written pins, the README, the generator's edits if any, and tier 1's baseline. The baseline
rides in the same commit, as every L7 unit's has, by the maintainer's rule of one commit per unit, rather than in the
companion commit `src/utests/AGENTS.md` describes. For example:

```
impersonation: refresh the built-in profiles to curl-impersonate <tag>

Chrome <old> -> <new>, Edge <old> -> <new>, Firefox <old> -> <new>, Safari <old> -> <new>. A version-string
refresh: only what names the versions or the release moved, and the vectors and the shapes with it.
```

---

## 6. When it is not a routine refresh

### 6.1 A profile change

**Anything which moves beyond the version-carrying values** is a profile change: a TLS or HTTP/2 vector, a shape, another
header value, a header's order or presence, or any other field of a profile. So is anything `generate` stopped on.
The browser changed what it sends, or the recordings changed what they record.

1. **Find what changed**, from the recordings' diff (`git diff src/utests/utf_baselib_h2profiles3/data/`) and the diff
   of the vectors and the shapes.
2. **Decide what it means for each profile.**
   - Can the library send it? If not, the profile gains a deviation saying so, through `EXTENSIONS` or the
     generator's other tables.
   - Does it move the profile's grade? The grades are the generator's `GRADE` (design D10 and Decision 2).
3. **Write the change down** before pinning it: a design note for anything beyond a new deviation, as L7-E's note was
   for the profiles.
4. Then finish the refresh from step 5, and say in the commit what changed besides the versions.

A recording can change without moving any vector: an extension the library cannot send, which only adds a deviation,
or a SHA-1 scheme which security level 2 keeps out of the hello. That is still a profile change, since a profile's
field moved.

### 6.2 An OpenSSL update

Updating the OpenSSL the library builds against can move the TLS vectors, since OpenSSL writes the ClientHello. Re-pin
in the update's own change, with step 9's pin run and step 10's review: only `tls.*` sections may move, and each moved
value is explained in that change. It is not a refresh.

### 6.3 A library change which alters what is sent

A change to the library which alters what it sends on purpose - the header order, the HTTP/2 encoding, a profile
knob's handling - re-pins the vectors and the shapes in that same change, so that its diff shows exactly what moved, and
its review judges it. The commit message names the source of each line which moved. A vector or a shape which fails in any
other change is a change nobody meant: fix the code, not the file.

---

## 7. Troubleshooting

| Symptom | Cause | What to do |
|---|---|---|
| `import` says the clone has no tag, HEAD names no commit, or HEAD is not the release | The clone is not a fresh clone at the release's tag | Clone again, into a new empty directory, with step 2's `git clone --depth 1 --branch <tag>` |
| `generate` stops, naming a suite, an extension, a frame or a field | The recording carries something the generator does not know | Step 5's list; the refresh is a profile change (§6.1) |
| `generate` stops in the Edge derivation | The Edge and Chrome evidence pair differs in a way `EDGE` does not describe | Read the difference; change `EDGE` only with a reason written beside it |
| `check` fails | The header was edited by hand, or `generate` was not re-run after an edit | Run `generate` again; never edit the header |
| `utf_baselib_h2profiles3` fails | The profiles and the stored sources disagree, or a hand-written pin is stale | Re-run `generate`; finish step 6 |
| The pytest file fails on the README | It names another full commit, or not the new ones | Step 7 |
| `ProfileVectors_*` or `ProfileShapes_*` still fail after a pin run | The build tree's copy of `data/` is the old one | Build the module again (step 11) |
| Tier 1 reports more than step 11 lists | Something else changed in the test tree | Explain it before capturing |

## 8. The commands at a glance

```
git clone --depth 1 --branch <tag> https://github.com/lexiforest/curl-impersonate <clone>     # step 2
$EDITOR scripts/impersonation/builtin_profiles.py                                            # step 3: FAMILIES, EDGE
.venv/bin/python -I scripts/impersonation/builtin_profiles.py import --release <tag> <clone>  # step 4
.venv/bin/python -I scripts/impersonation/builtin_profiles.py generate                       # step 5
.venv/bin/python -I scripts/impersonation/builtin_profiles.py check
$EDITOR <the hand-written pins> src/utests/utf_baselib_h2profiles3/data/README.md            # steps 6 and 7
.venv/bin/pytest scripts/tests/test_impersonation_builtin_profiles_unit.py                   # step 8
make -k -j1 utf_baselib_h2profiles3 TOOLCHAIN=clang2010 VARIANT=debug                       # step 9, and the others
./utf-baselib-h2profiles5 --run_test='ProfileVectors_*' -- --output-path "$REPO/src/utests/utf_baselib_h2profiles5/data"
./utf-baselib-h2profiles6 --run_test='ProfileShapes_*' -- --output-path "$REPO/src/utests/utf_baselib_h2profiles6/data"
                         # step 9's pin runs, each from its build directory, with REPO set as in step 9
git diff                                                                                     # step 10
make -k -j1 utf_baselib_h2profiles5 utf_baselib_h2profiles6 TOOLCHAIN=clang2010 VARIANT=debug # step 11, then run both again
.venv/bin/python scripts/utests/utf_inventory.py --compare notes/reviews/major/update_2026/baseline/inventory.json
                         # step 11, then --capture, then --compare again
```
