# L8, S8.2 — the bl-tool command over the HTTP client: design note

**Date:** 2026-12-25. **Status:** revision 6, written by S8.3: the body is written exactly as it was received, by the
maintainer's decision of 2026-12-25 after S8.3's interop (§3.5, `--out`'s row, §6 and T7). **S8.2 is done: it
landed 2026-12-25, in its one commit,** validated as §7 says: bl-tool, `utf_baselib_apps` and both new modules at gcc
release and then clang debug with no warning, 50 of 50 runs of each new module, 27 controls each red where it
should be, tier 1 refreshed and the manual runs (`http2-l0-state/logs/l8/s8-2/`). Revision 5 folds the code's
first review round, C1-1 to C1-9 and its proposals P1 and P2 (`http2-l0-state/l8/reviews/s8-2-unit-review.md`): the
comment check's reason, T12's reversing condition, the as-built sizes from a file, §7's two modules, §3.4's order,
§3.7's two changes to the old command, the reasons no case pins T10 and T11, T11's exit code beside
`tryParseCommandLine( )`'s, and §6's renamed case and closed module. Revision 4 recorded the code's first
refinements, each marked "As built, revision 4": the run split by transport through a policy and the tests in two
modules (§3.7, §6), `--headers` taking several values (§3.2), and bl-tool's exit code on an invalid command line
(§3.7), with T10 to T12. Revision 3 was **agreed** in review Round 2 on the condition of R2-1 to R2-5, folded as
worded; their check rides with the code round's first review. Nothing in it needs the maintainer: every choice is
taken in §8, each with what would reverse it, under `AGENTS.md` v2.18. Revision 3 folds Round 2: the comment check
reads the preprocessed unit or the gcc object; the comment's wording; every refusal `profile( )` documents; the
1.1.1w entry's case; and §6's peers. Revision 2 folds review Round 1, N1-1 to N1-11
(`http2-l0-state/l8/reviews/s8-2-unit-review.md`): `--cookies` stays the request's `Cookie` field, which the session
merges rather than drops; the URL leaves the default port out, as the facade's does; §3.7's constraints, the
refusals the user reads, §6's size line, peers and manual server, §2.3's units, T8's reading, §7's 1.1.1w entry, and
T9.

**Why it exists:** S8.2 (`notes/plans/http2-implementation-plan.md` §10; design §11 P7): "an `http2`/`httpclient`
command in `bl-tool` for manual runs and interop, mirroring `HttpRequest.h`. Dep: S6.1. Accept: manual GET/POST; not a
unit-test dependency." The maintainer took it into L8 on 2026-12-24, after S8.1 ("Yes, after S8.1"). The row leaves
open the command's name, what it adds to the old command's options, and where its code goes. The last one turns on a
measurement (§2.3): the client doubles any translation unit that includes it, and one of bl-tool's test modules
includes the whole command tree.

**In plain terms.** `bl-tool httpclient request --host example.com --path / --ssl` does what `bl-tool http request`
does with the same options, but through the new client: HTTP/2 over TLS where the server offers it, and HTTP/1.1
otherwise. Four options more let a person choose the protocol, present as a built-in browser profile, and read what
the client negotiated and how close it came to the browser.

## 1. The goal

- One command, `bl-tool httpclient request`, which takes every option of `bl-tool http request` with the same name,
  short form and meaning (§3.2), and four of its own: `--profile`, `--alpn`, `--h2c` and `--report` (§3.3).
- Every request goes through a session of its own, made for the run and disposed before the command returns.
- **What it does not do:** replace or change `bl-tool http request`, which stays as it is but for making
  `saveResponse( )` static (§3.7), or add anything to the library. No header under `src/include/` changes, but for
  a wrong comment in `ClientSession.h` (§3.2), whose line count is kept.
  - *As built, revision 4:* two things more change outside the command, both found by its code: the old command's
    `--headers` takes the several values its help names (§3.2, T10), and bl-tool exits non-zero on an invalid
    command line (§3.7, T11).

## 2. What exists today

### 2.1 The old command

`src/local/apps/bl-tool/commands/HttpRequest.h`:
- **Options** (`:55-71`): `--host,-h` and `--path`, both required; `--port,-p`; `--ssl,-s`; `--out,-o`; `--in,-i`;
  `--method,-m`, GET by default; `--cookies,-c`; `--headers`, as `name1=value1 name2=value2`; `--agent,-a`; and
  `--verify-root-ca`.
- **Derivations** (`:225-227`): TLS when `--ssl` is given or the port is 443; the port 443 or 80 when none is given.
- **The request** (`:121-185`): the path is encoded with `str::uriEncodeUnsafeOnly( path, false )`; `--headers`
  becomes the header map, `--cookies` its `Cookie` field, and a non-empty `--in` its body, read as a text file, with
  a `Content-Type` of UTF-8 plain text. `--agent` replaces the process's default user agent for the run.
  `--cookies` or `--headers` puts the task in secure mode, so that its exception dumps hold no URL, request or
  response.
- **The trust** (`:229-247`): `--verify-root-ca` registers one more trusted root before the request.
- **The run** (`:118-191`): one task on an execution queue, waited for by `flush( )`, which throws its failure. The
  old task fails on any status but 200 (`src/include/baselib/http/SimpleHttpTask.h:879-881`).
- **The output** (`:196-217`, `:254-262`): the body, line by line, to `--out` or standard output.
- **A failure** is an exception. `CmdLineAppBase::main( )` logs it and exits with `ERROR_CODE_DEFAULT`
  (`src/include/baselib/cmdline/CmdLineAppBase.h:234-275`): the message alone when it is user friendly, a generic one
  otherwise, and the full diagnostic information at debug level only.

### 2.2 bl-tool and its tests

- **One translation unit:** `src/apps/bl-tool/BaselibToolMain.cpp` includes `BaselibToolApp.h`, which builds the
  command tree `CmdLine.h` declares. Each group is a member of `CmdLineT`, and each command a member of its group
  (`commands/Http.h` holds `HttpRequest`).
- **A command joins its parent as it is made** (`src/include/baselib/cmdline/CommandBase.h:92-99`), and leaves it as it
  is destroyed (`:103-109`), so a command can be added to a tree which already exists.
- **`utf_baselib_apps` includes the whole tree** (`TestBlTool.h:26`). It tests the tree's command lines
  (`BlTool_CmdLineTreeTests`) and the old command's output (`BlTool_HttpRequestSaveResponseTests`), never its
  network. Its object is 38.45 MiB at clang debug and 51.89 MiB at gcc debug: at the 40 MB target already
  (`src/utests/AGENTS.md`). Both are as they stand in `bld/`, recorded with their objects' dates in
  `http2-l0-state/logs/l8/s8-2/probe/apps-module-sizes.txt`; the clang debug one predates CS-18.
- **The build** compiles every `.cpp` in an app's directory into its binary (`projects/make/common.mk:498-506`), as
  it already does for the seven test modules with several; bl-tool would be the first app with two. The size gate
  judges only targets named `utf*` (`common.mk:525`), so it never judges bl-tool.
- **bl-tool builds on every devenv.** The client does not: it needs Boost 1.72
  (`src/include/baselib/tasks/TcpSslStrandedStreams.h:34-36`) and OpenSSL 1.1.1
  (`src/include/baselib/httpclient/ClientConnectionTaskBase.h:50-52`), and every module which tests it - all 35
  `utf_baselib_h2*` and `utf_baselib_httpclient*` - carries the `devenv7_only` marker, which the makefiles honour for
  test modules only (`common.mk:300-309`).

### 2.3 What the client costs a translation unit

Measured 2026-12-24 at `f5ed334` (`http2-l0-state/logs/l8/s8-2/probe/`). Each object was compiled with bl-tool's own
command line, once from `BaselibToolMain.cpp` as it is and once with a request added on each transport's session,
through the S8.1 facade, which makes both sessions:

| Cell | bl-tool as it is | With both sessions | Peak compile memory (GiB) |
|---|---|---|---|
| clang debug | 27.05 MiB | 51.01 MiB (+23.96) | 0.89 to 1.34 |
| gcc debug | 38.29 MiB | 71.19 MiB (+32.90) | 1.34 to 2.08 |
| gcc release | 59.28 MiB | 118.70 MiB (+59.42) | 1.47 to 2.39 |

So the client doubles whatever includes it. Put into the tree as the old command is, it would double bl-tool's one
translation unit, past 2.3 GiB of compile memory at gcc release, and `utf_baselib_apps` with it. Adding the measured
delta to the module's own size - an estimate, since it was not compiled so - takes it from 38.45 MiB to about
62 MiB at clang debug, which is about 72 to 78 MiB on `win-x86-*-debug` by estimate, at or past the 75 MiB ceiling
which fails the build there, the one platform which enforces it. And these are tests which never touch the client.

## 3. The design

### 3.1 The command

- **Its name is `httpclient request`:** a group `httpclient`, with one command `request` - the shape of
  `http request`. `httpclient` is the library's name for the client (`bl::httpclient`), and the client speaks
  HTTP/1.1 as well as HTTP/2, so `http2` would misname a run which negotiates HTTP/1.1.
- **The group is added to the tree at run time,** not declared in `CmdLine.h` (§3.7).

### 3.2 The old command's options, mapped

| Option | On the new command |
|---|---|
| `--host,-h`, `--path`, `--port,-p`, `--ssl,-s` | As before, and the URL as the facade builds its own (`SimpleHttp2Task.h:505-545`): the scheme, the host - an IPv6 literal in brackets - the port only where it is not the scheme's default, and the path encoded as before, refused where it is empty or does not begin with `/` |
| `--method,-m` | As before: the request's method, GET by default |
| `--in,-i` | As before: the body, with the same `Content-Type`, from the file read as text |
| `--headers` | As before: each `name=value` a field of the request, through `http::HeaderList::fromMap( )` as the facade's are, under the session's rules on a caller's fields (the S8.1 note's §3.6) |
| `--cookies,-c` | As before: the request's `Cookie` field. The session merges it with its jar's, which a run with a session of its own leaves empty, and sends one `Cookie` field, last (`ClientSession.h:761-816`, `:976-986`) |
| `--agent,-a` | The request's `User-Agent` field, rather than the process's default. With `--profile` it takes the profile's place for the field, as every caller value does (`ClientSession.h:821-866`) |
| `--verify-root-ca` | As before: one more trusted root, registered before the session is made |
| `--out,-o` | As before: where the body goes. *Changed by S8.3, 2026-12-25:* exactly as it was received, see §3.5 |

*As built, revision 4:* **`--headers` takes several values** (`bl::cmdline::MultiValue`), in both commands (T10). Its
help has always named the form `name1=value1 name2=value2`, which the old command refused, "too many positional
options"; a repeated `--headers` still parses (`http2-l0-state/logs/l8/s8-2/headers-option-probe.txt`, before and
after). `HttpClient_CmdLineTreeTests` pins both forms on the new command. The old command's has no case.
`utf_baselib_apps`, which holds bl-tool's tree, is at its 40 MB target (`src/utests/AGENTS.md`). A case in
`utf_baselib_apps3` or `4` would compile the old task into a module which carries none of it. The probe shows it.

*Since CS-37 (2026-12-30):*
- **In both commands** `--cookies` and `--agent` take the place of a field of `--headers`, however that is spelled, and
  the `Content-Type` of UTF-8 text is set only where `--headers` has none (`HttpCommandHelpers.h`).
- **On the new command** the URL comes from `http::RequestFields::makeRequestUrl( )`, as the facade's does: a host which
  is none, such as `h/x`, is refused, and an IPv6 address may come with its brackets.
- **A refusal** which is said to the user has the exception which it comes from behind it, and a failure which is not
  the user's, such as a lack of memory over a large `--in`, is no longer one. Of `profile( )`'s refusals (§3.3) those
  are the user's which a built-in profile can meet. Any other would be said as the run's failure.

**A wrong comment is put right.** `isIgnoredCallerHeader( )` names `cookie` so that both copies skip it - the
profile's defaults (`ClientSession.h:876-880`) and the caller's own (`:955-964`) - and its comment says the opposite,
"cookie is not here" (`:1143-1144`), as it has since `19d93c2`. Its two lines read:
> cookie is here only so that the copies above - the profile's defaults and the caller's - skip it:
> its value is taken first, merged with the jar's and sent once, last. It is never dropped.

A comment is gone before translation, and with its lines kept no `__LINE__` moves, so no code changes: the code
round shows it by the preprocessed unit, or the gcc object, being the same before and after.

**No secure mode.** The old task's mode kept the URL, the request and the response out of its exception dumps. The
session has no such dumps to keep them out of. Its messages render a URL as scheme, authority and path, with no
query, fragment or user information (`ClientTypes.h:723-768`, astra H20). And nothing in the session's stack attaches
a header, a body or a URL to an exception: outside the facade, the only `errinfo_http_*` it names are a proxy's
status code (`tasks/TcpTunnelStage.h`) and `RedirectPolicy`'s redirect URL, which a run that follows no redirect
never reaches. So a command line with `--cookies` or `--headers` fails with no more in its message than one without
them.

### 3.3 The new options

- **`--profile <id or family>`** - the built-in browser profile `BrowserProfiles::get( )` names
  (`impersonation/BrowserProfiles.h:1814-1826`), applied to the session with `profile( BrowserProfile )`. A
  cleartext run with it is refused before anything is made (§3.4). Every refusal `profile( )` documents
  (`ClientSession.h:256-270`) is rethrown as a `UserMessageException` carrying its message, so that the user reads
  it without `--debug`: `CmdLineAppBase` prints the message only of an exception meant for a user
  (`CmdLineAppBase.h:245-268`), and none of these is marked so - the `NotSupportedException`s at
  `ClientSession.h:3321-3326` and `:3332-3350` among them. `get( )`'s own refusal is marked user friendly already
  (`BrowserProfiles.h:1845-1848`).
- **`--alpn <list>`** - the TLS offer, comma-separated in order of preference: `h2`, `http/1.1`, or both. The
  session's default, both with `h2` first (`ClientConnectionTaskBase.h:159-160`), when it is not given. A cleartext
  run with it is refused before anything is made, since ALPN is a TLS extension.
- **`--h2c`** - a cleartext run speaks HTTP/2 by prior knowledge (`cleartextProtocol`, RFC 9113 §3.3). A TLS run with
  it is refused before anything is made.
- **`--report`** - when the response carries a fidelity report, which only a profiled TLS session builds, its
  `render( )` is logged at the end. Without a profile the command logs that there is none.

### 3.4 How a run goes

1. Refuse a contradictory command line: `--alpn` or `--profile` on cleartext, and `--h2c` on TLS, with a
   `UserMessageException` each.
2. Register `--verify-root-ca`'s root.
3. Make the `ClientRequest`. A malformed host, path or header is refused here, as the user's.
4. Make the session for the transport from a `ClientSessionConfig`, refusing a malformed `--alpn` list first:
   `ClientSessionImplT< TcpSocketAsyncStrandedBase >` for cleartext and
   `ClientSessionImplT< TcpSslSocketAsyncStrandedBase >` for TLS. Apply `--profile`, and run the request task
   on an execution queue, as the old command runs its task. With no body sink, the session buffers the body,
   under its 64 MB cap (`HttpClientRequestTask.h`, `DEFAULT_MAX_RESPONSE_BODY_SIZE`). The session is disposed
   when the run returns, whichever way it returns.
5. Log the status, and the protocol which was negotiated. Write the body (§3.5), and log the report if asked for.

### 3.5 The output and the exit status

- **The body** goes to `--out` or standard output, line by line, through the same routine as the old command's
  (`saveResponse( )`), whatever the status.
  - *Changed by S8.3, 2026-12-25, by the maintainer's decision:* the body is written **exactly as it was received**,
    to `--out` or standard output (`writeBody( )`). S8.3's interop against nginx and nghttpd showed that the
    line-by-line copy ends a body which lacks a final newline with one, so every binary download came out one byte
    longer than the file served (`issues/http2-manual-interop-procedure.md`). `--out` is opened `"wb"`, so it is exact
    on every platform. Standard output keeps the C runtime's text mode on Windows, unless a program sets it to
    binary, which this one does not. Standard output also carries the command's own lines, its banner and its status
    line, before the body, since bl-tool logs to standard output. Only `--out` holds the body alone; *the maintainer
    decided on 2026-12-25 to leave standard output so*, rather than log elsewhere while a body goes there.
  - A write to `--out` which fails now fails the command (`flushAndCheck( )`), where the old routine's failure was
    lost; and a write to standard output which fails fails it too (S8.3's review, P1, taken under `AGENTS.md`
    v2.18; it reverses if the maintainer keeps standard output as the old command left it).
  - The old command keeps `saveResponse( )`, which stays static, as §3.7 made it, and `HttpClient.h` no longer
    includes `HttpRequest.h`. `HttpClient_BodyIsWrittenByteForByteTests` (`utf_baselib_apps4`) pins the new behaviour.
- **A 2xx status succeeds,** and the command exits 0. **Any other status fails it** after the body is written, with a
  `UserMessageException` naming the status, so that `CmdLineAppBase::main( )` logs it and exits with
  `ERROR_CODE_DEFAULT`. The old command took only 200, since its task throws on any other status (§2.1). The
  session returns every status as a response, and a POST's 201 is a success.
- **A transport failure** fails as the old command's does: the exception, logged and turned into the exit code.
  - *Changed by CS-21, 2026-12-26, by the maintainer's decision:* a failed request is said in one line,
    `The HTTP request to <host>:<port> failed: <cause>`, its cause the innermost exception of the chain, and the chain
    is logged under `--debug` as before. A `--verify-root-ca` file which cannot be read, is a directory or holds no
    PEM certificate is refused as the user's mistake, before it is registered. The exit status is unchanged
    (`issues/cs21-default-windows-and-bl-tool-failures-design.md` §2.2).

### 3.6 Security

- **Nothing about verification changes.** The session verifies the peer as every session does, and the command offers
  no switch to turn verification off. `--verify-root-ca` adds a root, as before.
- **A profile changes how the client presents itself, and nothing about what it verifies** (design §7,
  "Impersonation is a capability, not a policy").
- **What a failure prints** is §3.2's: no header, body or query.
- **The bounds** are the session's own: the 64 MB body cap and the session's deadlines. The command adds none and
  lifts none.

### 3.7 Where the code goes

- **`src/local/apps/bl-tool/commands/HttpClient.h`** - the group and its command: the options, the mapping, the run
  and the output. Only the files named below include it.
- **`src/apps/bl-tool/HttpClientCommand.cpp`** - a second translation unit of bl-tool, which includes `HttpClient.h`
  and defines one function, which makes the group under a given parent and returns it.
- **`src/local/apps/bl-tool/commands/HttpClientAttach.h`** - that function's declaration, and nothing else.
  `BaselibToolApp.h` includes it, and its `appMain( )` makes the group right after the tree, so that the group is
  destroyed first.
- The function returns the group as a `std::shared_ptr< void >`, made in `HttpClientCommand.cpp` where the group's
  type is complete, since a command's destructor is protected (`CommandBase.h:101-110`); `appMain( )` holds it in a
  local declared after the tree.
- `HttpClientCommand.cpp` includes `HttpClient.h` and the library's headers alone, never `CmdLine.h`, whose
  `CmdLineStrings.h` defines two namespace-scope pointers with external linkage (`:22-23`) that a second
  translation unit would duplicate.
- `saveResponse( )` becomes a static member of `HttpRequest.h`, which `BlTool_HttpRequestSaveResponseTests` keeps
  pinned. It is one of the old command's two changes; T10 is the other (§3.2).
- **So no translation unit doubles,** and `utf_baselib_apps` does not grow: `CmdLine.h` does not include the client,
  and no test module includes `BaselibToolApp.h`. bl-tool's binary holds the client. The main object stays as it is,
  27.05 MiB at clang debug. The second holds the client, and is measured as soon as it is written, at each cell of
  §7.
- **A precedent:** bl-tool becomes the first app with two translation units (§2.2).
- *As built, revision 4:* **the run is split by transport through a policy,** a template parameter of the command
  and its group: `HttpClientBothTransports`, which bl-tool's second unit names, and `HttpClientTlsTransport` and
  `HttpClientTcpTransport`, which each test module names one of, so that each makes one session (§6). A policy is a
  class with one static `run( )`, which hands the request to the command's `runOver< STREAM >( )`. The main object
  measured 27.05 MiB at clang debug, as before, and the second 42.58 MiB
  (`http2-l0-state/logs/l8/s8-2/sizes-as-built.txt`).
- *As built, revision 4:* **`appMain( )` no longer catches an invalid command line,** which it logged and then
  exited 0 on. `CmdLineAppBase::main( )` logs a `po::error` and a `UserMessageException` with the same text, and
  exits with `ERROR_CODE_DEFAULT` (T11). The built binary shows both, before and after
  (`http2-l0-state/logs/l8/s8-2/headers-option-probe.txt`). No case pins it. A module would need `BaselibToolApp.h`
  and bl-tool's second unit, or a stand-in for it, and the one which holds bl-tool's tree is at its 40 MB target.
  The framework's own `CmdLineAppBase::tryParseCommandLine( )` was passed over: it logs the same two texts, but exits
  2 for a `po::error` and 3 for a `UserMessageException` (`ExitCodes.h:31-33`), and no app calls it. As built, an
  invalid command line exits `ERROR_CODE_DEFAULT`, 1, as a failure without a system error code does; one with a code
  exits with it (`CmdLineAppBase.h`'s catch-all), as a refused connection's 111 shows in the probe log.
- **Where the client cannot build,** the second translation unit compiles the function to make nothing, and the tree
  has no `httpclient` group. It is guarded on `BL_DEVENV_VERSION` being 7 or more, the same line the `devenv7_only`
  marker draws for the client's test modules (`common.mk:300-309`). That makefile define may be read here and
  nowhere else: the records forbid it in any new header and require no public header to need it, and this is a
  source built only by the project's makefiles. The guard reads
  `#if defined( BL_DEVENV_VERSION ) && BL_DEVENV_VERSION >= 7`, since devenv2 defines none.

## 4. The alternatives

- **In the tree, as the old command is** (`commands/Http.h` or a group in `CmdLine.h`). The plan's text reads most
  naturally this way, and it is the simplest code. It doubles bl-tool's one object and `utf_baselib_apps`'s (§2.3).
  The module's tests never touch the client, so a split cannot help: every module including `CmdLine.h` would carry
  it.
- **A binary of its own,** such as `bl-httpclient`. It isolates everything, but the plan puts the command in bl-tool,
  and two translation units of one binary give the same isolation.
- **Over the S8.1 facade.** Its sessions are the process's, with fixed defaults - no redirect, no cookie kept, no
  header profile and no decoder (`SimpleHttp2Task.h:124-127`) - so the new options could not reach them.

## 5. Out of scope

Redirects, proxies, timeouts other than the session's, decoders, strict content-encoding, a persistent cookie jar and
streaming the body. Each is a session capability a later command option could expose; the old command had none of
them, and the plan's acceptance names GET and POST only.

## 6. Tests

A new module, `utf_baselib_apps3`, with the `devenv7_only` marker. It includes `HttpClient.h` and the in-process peers
of the client's own modules: `Http2TlsTestServer.h`, with the cleartext HTTP/2 server it includes,
`Http1DriverTlsTestUtils.h` and `Http1DriverTestUtils.h`. It makes the group under a bare `CmdLineBase` of its own,
so that it does not include `CmdLine.h`'s other commands.
- **Over TLS:** a GET which negotiates h2; `--alpn http/1.1`, against `Http1DriverTlsTestUtils.h`'s peer, which
  negotiates HTTP/1.1; a POST with `--in`, whose body and `Content-Type` the peer sees; `--headers`, `--agent` and
  `--cookies`, as the peer sees them; `--profile`, with `--report` logging a report; `--out`, whose file holds the
  body exactly as it was received (*changed by S8.3*).
- **Over cleartext:** a GET over HTTP/1.1; `--h2c` against `Http2TestServer.h`'s peer, which speaks HTTP/2 by prior
  knowledge; `--profile`, refused with the command's message.
- **The refusals:** `--alpn` on cleartext and `--h2c` on TLS, before anything is made.
- `--verify-root-ca` has no case: every test binary registers the dev root, so its effect cannot be seen; the manual
  TLS run uses it.
- **The status:** a 404 writes its body and fails with the status; a 201 succeeds.
- **The tree:** the group appears under its parent and its command line parses, as `BlTool_CmdLineTreeTests` checks
  the old tree.
- **Controls:** each case is shown red against a control which breaks what it checks, as the facade's were.
- **Its size** is estimated before its cases are written, from a probe of `HttpClient.h` with the peers, and
  measured as it links. The line is the maintainer's of 2026-12-23 on the `win-x86-*-debug` estimate, x1.15 to
  x1.25 from a64 clang debug, against 63.5 MiB (65,000 KB). Since every unit which includes `HttpClient.h` makes
  both sessions, a module past the line is split only after the command's run is split by transport: each
  transport's session made in a header of its own, as the facade's siblings do, so that each module includes one.
  - *As built, revision 4:* the probe - the module with both transports and its first six cases - measured
    60.93 MiB at a64 clang debug, about 70 to 76 MiB on `win-x86-*-debug`: past the line. So the run is split by
    transport, through a policy rather than a header (§3.7), and the module in two. **`utf_baselib_apps3`** holds
    the six cases over TLS, at 53.75 MiB, about 61.8 to 67.2 on x86; **`utf_baselib_apps4`** the seven over
    cleartext and those which need no peer, at 48.73 MiB, about 56.0 to 60.9
    (`http2-l0-state/logs/l8/s8-2/sizes-as-built.txt`). Their shared helpers are
    `src/utests/include/utests/baselib/BlToolHttpClientTestUtils.h`.
  - **`utf_baselib_apps3` straddles the line, and is kept (T12),** as `utf_baselib_h2client14` was, though further
    past it: about 61.8 to 67.2 MiB on x86, where h2client14 was 58.9 to 64.0. A split by peer would leave the TLS
    session, the profiles and the report in both halves, since the command's run makes all three; and its x86
    estimate stays under the 75 MiB ceiling. The Windows section measures it, and a measure over the line puts its
    split to the maintainer. Until then its main takes no new case: one over cleartext or with no peer belongs in
    `utf_baselib_apps4`.
  - **A case was added, `HttpClient_TlsAlpnH2OnlyTests`.** The HTTP/1.1 peer over TLS prefers http/1.1 alone, so it
    settles HTTP/1.1 whatever the client offers, and its case, named for what it shows, `HttpClient_TlsHttp11Tests`,
    could not show `--alpn` doing anything. The h2 peer preferring http/1.1 settles h2 only for an offer which names
    nothing else, so that case reads the offer.

**The manual runs** the plan's acceptance names - a GET and a POST with the built binary - are made against a local
server of the session's own: Python's `http.server` with a `do_POST` which echoes the body, and the same server
wrapped in `ssl.SSLContext` for TLS, with its certificate's root given by `--verify-root-ca`. Python's own
`http.server` refuses a POST with 501, and `openssl s_server -www` answers none. The server speaks no HTTP/2, and no
HTTP/2 server is installed here, so HTTP/2 is shown by the module's cases against the in-process peer. A run against
a public HTTP/2 server would need the maintainer's word, since it leaves this host.

## 7. The steps, and their validation

One unit and one commit. It changes no library code - `ClientSession.h`'s comment changes no translation (§3.2) - so
there is no whole-suite gate.
- **During review:** bl-tool, `utf_baselib_apps3` and `utf_baselib_apps4` at clang debug, one at a time, with the
  controls.
- **Once before the first code review round:** the same three at gcc release.
- **Before the commit:** bl-tool, `utf_baselib_apps`, `utf_baselib_apps3` and `utf_baselib_apps4` at gcc release and
  then at clang debug; 50 runs of each new module; tier 1 refreshed for the new cases; the manual runs, logged.
- **The Windows section:** bl-tool and both new modules on the twelve cells, with the x86 sizes of bl-tool's two
  objects and of both modules, since no host here can measure them.
- **The 1.1.1w flavor:** an entry in `openssl-1x-flavor-deferral.md` - build and run `utf_baselib_apps3` under
  `BL_USE_OPENSSL_1X=1`, and read its TLS `--profile` case as the refusal, by the OpenSSL 3.5 floor, and the rest
  as passes.

## 8. Decisions taken

Each is taken under v2.18, with what would reverse it.

| # | Taken | Reverses if |
|---|---|---|
| T1 | `httpclient request`, a group of its own (§3.1) | the maintainer prefers `http2`, or the command under `http` |
| T2 | A second translation unit, attached at run time (§3.7), which makes bl-tool the first app with two | the maintainer would rather pay §2.3's doubling for the simpler code, or wants a binary of its own |
| T3 | Every old option, mapped as the old command maps it, `--agent` as a field (§3.2) | the session's merge of a caller's `Cookie` changes |
| T4 | No secure mode (§3.2) | the maintainer wants the path out of failure messages too, under `--cookies` or `--headers` |
| T5 | Four options more, and nothing else of the session's (§3.3, §5) | an interop run needs one of §5's |
| T6 | Any 2xx succeeds; any other status fails after the body is written (§3.5) | the maintainer wants the old command's 200 alone |
| T7 | The body through `saveResponse( )`, as the old command writes it (§3.5). *Reversed by the maintainer on 2026-12-25, after S8.3's interop:* written exactly as it was received | binary bodies are wanted byte for byte |
| T8 | Guarded on `BL_DEVENV_VERSION` 7 (§3.7) | the client is shown to build on an older devenv |
| T9 | A test module of its own, with controls, beyond the plan's manual runs (§6); as built, two, split by transport | the maintainer would keep S8.2 to the plan's manual acceptance |
| T10 | `--headers` takes several values, in both commands, as its help has always said (§3.2) | the maintainer would keep the old command's parsing, and correct its help instead |
| T11 | An invalid command line exits non-zero: `ERROR_CODE_DEFAULT`, 1, rather than `tryParseCommandLine( )`'s 2 and 3 (§3.7) | the maintainer wants bl-tool to keep exiting 0 on one, or wants the exit code to tell a refused command line from a failed run |
| T12 | `utf_baselib_apps3` is kept whole at 53.75 MiB, straddling the line (§6) | the Windows section measures it over 63.5 MiB (65,000 KB): its split is then put to the maintainer, as every session module's is |
