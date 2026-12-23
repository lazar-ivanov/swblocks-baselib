# The built-in browser profiles' sources

This directory holds the files the library's four built-in browser profiles were derived from: Chrome 150, Edge 150,
Firefox 144 and Safari 26.0.1, all on macOS. They are stored unchanged, so that the derivation can be re-run and
checked. `PROVENANCE`, beside this file, is the machine-readable record of where each one came from; this file tells
the story behind it. The design is `notes/plans/issues/l7-e-builtin-profiles-design.md`.

## Where they come from

- **The project.** curl-impersonate is a build of curl which performs a real browser's TLS and HTTP/2 handshakes. It
  was created in 2022 by lwthiker, at [lwthiker/curl-impersonate](https://github.com/lwthiker/curl-impersonate). That
  repository's last release is v0.6.1, and its data stops long before the browser versions used here.
- **The fork.** [lexiforest/curl-impersonate](https://github.com/lexiforest/curl-impersonate) describes itself as "an
  active fork of curl-impersonate". It is maintained by the developers of `curl_cffi`, its Python binding. Its release
  numbers are its own: v2.4.2 is a release of the fork, which the original project never had. Of the two, only the
  fork carries recordings of current browsers.
- **The choice.** The L7 plan's D-L7-1, as the maintainer revised it on 2026-12-20: there is no hand capture, and the
  ground truth is the fork's published data. The release used is v2.4.2, commit
  `71b5a036cb3dfa390a6625fc74685dae226908b8`.
- **How they were fetched.** The fork was cloned at that release, outside the repository, and its files were copied
  from the clone by `scripts/impersonation/builtin_profiles.py import`, which reads a clone and runs nothing in it. The
  original project's licence was downloaded on its own, at commit `822dbefe42e077fb9f3f16eaf0eca24944e5aadc`.

## The files

| File | What it is | Where it is from |
|---|---|---|
| `chrome_150.0.7871.127_macOS.yaml` | Chrome 150's recording: its ClientHello as fields, its first SETTINGS, its connection WINDOW_UPDATE and a navigation's HEADERS | the fork's `tests/signatures/` |
| `firefox_144.0.0_linux.yaml` | Firefox 144's recording, made on macOS despite the file's name, as its `browser` block says | the fork's `tests/signatures/` |
| `safari_26.0.1_macOS.yaml` | Safari 26.0.1's recording | the fork's `tests/signatures/` |
| `edge_120.0.2210.61_linux.yaml` and `chrome_120.0.6099.71_linux.yaml` | Edge 120's and Chrome 120's recordings, a pair: the evidence for deriving Edge 150 from Chrome 150 with Edge's own brand headers, since the fork records no Edge newer than 120 | the fork's `tests/signatures/` |
| `curl.patch.excerpt` | Four parts of the fork's `patches/curl.patch`, line for line: the target table's entries for `chrome150`, `firefox144` and `safari2601`, and the struct `impersonate_opts` which defines their fields. The table supplies what a recording lacks: the HEADERS priority, cookie splitting, and the header names' spelling over HTTP/1.1 | the fork's `patches/curl.patch`, at the lines `PROVENANCE` gives |
| `LICENSE` | The fork's MIT notice, "Copyright (c) 2026 curl_cffi developers" | the fork's `LICENSE` |
| `LICENSE.original` | The original project's MIT notice, "Copyright (c) 2022 lwthiker" | lwthiker/curl-impersonate's `LICENSE`, at its commit above |
| `PROVENANCE` | Each file's origin and sha256, the release and the commits, and the excerpt's line ranges | written by the import |
| `README.md` | This file | written by hand |

## The licences

- **Both projects are MIT-licensed.** The fork's `LICENSE` names the curl_cffi developers alone. Its history shows it
  edited in 2024, 2025 and 2026, and it no longer carries the original author's line.
- **So both notices are stored.** The excerpt's table and struct are the fork's code, which grew out of the original
  project's patches (INFERRED: not traced line by line), and the MIT licence asks that the copyright notice go with
  copies of substantial portions. The original project's notice is therefore stored beside the fork's, from a pinned
  commit: the maintainer's decision of 2026-12-23, the L7-E note's Q9.
- **The excerpted files carry no licence of their own.** `lib/impersonate.c` and `lib/impersonate.h`, which the
  excerpt is cut from, are new files in the patch with no licence header (`patches/curl.patch:3657-3667` and
  `:6666-6676`), so the fork's `LICENSE` is the notice they come with in this release. The fork's README says the
  patches to curl are maintained in a separate repository, `lexiforest/curl-chrome`, forked from lwthiker's fork
  of the upstream curl (its `README.md:207`).
- **None of these files is built into the library.** They are test data. The built-in profiles in
  `httpclient/impersonation/BuiltinProfileDocuments.h` are JSON documents in the library's own profile format, derived
  from them, and each cites its sources in its first deviation:
  `source: lexiforest/curl-impersonate v2.4.2 71b5a036 tests/signatures/<file> patches/curl.patch:<lines>`.

## How they are used

- `scripts/impersonation/builtin_profiles.py generate` reads these files and writes the header.
  `scripts/tests/test_impersonation_builtin_profiles_unit.py` fails unless the committed header is exactly its output.
- `utf_baselib_h2profiles3`'s match check reads them with readers of its own, and holds each built-in profile to them.
  It also holds each file to its sha256 in `PROVENANCE`.
- The `.gitattributes` in this directory's module keeps a checkout from converting their line ends, which would break
  those sha256s.

## Refreshing them

1. Clone the fork at its new release, outside the repository:
   `git clone --depth 1 --branch <tag> https://github.com/lexiforest/curl-impersonate <dir>`. The clone is untrusted;
   the script only reads it.
2. Edit `FAMILIES` and `EDGE` in the script, which name each family's recording and target-table entry, and any text
   there which no longer holds.
3. Import: `.venv/bin/python -I scripts/impersonation/builtin_profiles.py import --release <tag> <dir>`. The original
   project's licence is carried over. To refresh it as well, take the commit from
   `git ls-remote https://github.com/lwthiker/curl-impersonate HEAD`, download
   `https://raw.githubusercontent.com/lwthiker/curl-impersonate/<commit>/LICENSE`, and add
   `--original-licence <file> --original-commit <commit>`.
4. Generate: `.venv/bin/python -I scripts/impersonation/builtin_profiles.py generate`. Then review both diffs.
5. Bring this file up to date. The pytest file and the match check's module both fail unless it names
   `PROVENANCE`'s release and both its commits in full, and every full commit it names is one of those two.
