# CS-21 — Chrome's receive windows under no browser profile, and bl-tool's failures in one line: design note

**Date:** 2026-12-26. **CS-21 is done: it landed 2026-12-26, in its one commit,** validated as §4 says, with its
evidence under `http2-l0-state/logs/l8/cs21/`:
- **the code,** agreed in two review rounds; the four modules whose cases changed, `utf_baselib_apps3` and bl-tool at
  gcc release, then clang debug, with no warning (`code/final-gccrel/`, `code/final-clangdbg/`);
- **the discovery,** every module whose object includes `Http2ConnectionTask.h` at clang debug (`code/discovery/`),
  and **the reds** at the parent (`red/`);
- **the whole-suite gate** at gcc debug and clang release against CS-20's change captures, `c179ee7`'s tree: every
  module passed, 69 of 69, 1342 cases and 36 manual skips in each cell, and nothing moved that §4 does not explain
  (`gate/`).

The Windows section is `issues/windows-matrix-handoff.md`'s "CS-21". **Status:** revision 3, **agreed** in review
Round 2 on the condition of R2-1 to R2-3, folded as worded: §2.3's bound said once, the D3 line's scope, and the
handoff's list of runs (`http2-l0-state/l8/reviews/cs21-unit-review.md`). Revision 2 folded Round 1's C1-1 to C1-6
and P1 as worded: the line is a user friendly `UnexpectedException`'s message, so a failed request exits as before
(C1-1, P1); the trial re-run with a bl-tool of the final tree (C1-2); the bound worded as the allowance's (C1-3); a
closed request's code said as such (C1-4); and the sizes and widths (C1-5, C1-6). Revision 1 was the first review's.

**Decided by the maintainer on 2026-12-26**, in answer to two questions put the same day:
- "Should I open a change-set that makes Chrome's windows the default for HTTP/2 connections without a browser
  profile, the facade's included?" - "the answer is yes".
- "Should I open that bl-tool error-output unit after CS-21?" - "Yes", and then: "you should fold both changes in the
  same CS - CS-21".

So CS-21 is one change-set, in one commit. It changes core code, so it is gated on the whole suite. Nothing else here
needs the maintainer: each choice is taken in §6 with what would reverse it, under `AGENTS.md` v2.18.

**Why it exists.** The maintainer tried the client with bl-tool on 2026-12-25 and 2026-12-26 and met two things:
- **W:** a plain HTTP/2 connection lets a server have no more than 64 KiB in flight, on the whole connection, per
  round trip.
- **B:** every way `bl-tool httpclient request` can fail prints the same "An unexpected error has occurred".

The evidence is under `http2-l0-state/logs/l8/cs21/` and `http2-l0-state/logs/bltool-try/`.

## 1. What is so

### 1.1 W: a connection under no browser profile advertises the protocol's windows (core)

- **The default.** At the parent, `tasks::Http2ConnectionConfig::profile` is a default-constructed `http2::Http2Profile`
  (`Http2ConnectionTask.h:112`; the constructor, `:129-139`, sets the durations and the read buffer only). Its
  SETTINGS list is empty, and its connection increment is zero.
- **What the engine makes of it.** The engine advertises only D11's `SETTINGS_ENABLE_PUSH` of zero, which it appends to
  a list that lacks it (`Session.h:1486-1535`). It writes no connection `WINDOW_UPDATE` for a zero increment
  (`:1539-1546`). So both receive windows stay at RFC 9113's 65,535 octets (`Globals.h:243`;
  `connectionReceiveWindowSize( )`, `Session.h:1423-1445`).
- **Who gets it.**
  - `makeConnectionFactory( )` copies the session's `http2Config` into every connection it makes. It replaces the
    profile only for a key whose HTTP/2 profile id the session's registry holds (`ClientSession.h:2991-3017`).
  - So it is every session made with `ClientSessionConfig( )`: the facade's two (`SimpleHttp2Task.h:133-142`), and
    bl-tool's without `--profile`.
- **On the wire.** S8.3's interop against nghttpd shows it
  (`http2-l0-state/logs/l8/s8-3/interop/nghttpd-tls-all.log:52-99`). The client's SETTINGS hold one entry,
  `ENABLE_PUSH` 0. nghttpd sends four DATA frames, 65,535 octets in all. It sends more only after the client's
  `WINDOW_UPDATE`s.
- **What it costs.**
  - No more than 65,535 octets are in flight per round trip on a whole connection, shared by every stream on it:
    about 3.3 MB/s at a 20 ms round trip, and 655 KB/s at 100 ms, whatever the link can carry.
  - The old `SimpleHttpTask` speaks HTTP/1.1, which TCP alone paces. So a caller who moves to the facade, as S8.1
    intends, can download more slowly than before.
- **Browser profiles are not affected.** Each built-in one carries its own windows. Chrome's and Edge's are 6 MiB per
  stream with an increment of 15,663,105 (design §6.4's table).

### 1.2 B: `httpclient request` does not say why a request failed (bl-tool)

- **How a failure is printed.**
  - At the parent, `execute( )` lets the run's exception go (`HttpClient.h:681`) to `CmdLineAppBase::main( )`.
  - That prints the message of a `UserMessageException`, or of an exception marked user-friendly. For anything else
    it prints `BL_GENERIC_FRIENDLY_UNEXPECTED_MSG`, "An unexpected error has occurred", and logs the chain only at
    debug level (`CmdLineAppBase.h:245-268`). That is bl-tool's `--debug`, which `--help` does not list.
  - S8.2 decided so: "A transport failure fails as the old command's does" (`issues/l8-s8-2-bl-tool-command-design.md`
    §3.5, its last bullet).
- **What the user sees.** A refused connection, a certificate which fails verification, and a TLS handshake against a
  cleartext port all print the same line. `--verbose` adds nothing.
- **What the maintainer met.** On 2026-12-26 they ran the TLS command lines of a how-to with
  `--verify-root-ca` and a real file. Every one gave that line: the connection was refused, since the interop's
  servers were not running, or the root was not the server's. Both were reproduced on loopback the same day
  (`http2-l0-state/logs/bltool-try/2026-12-26-local-tls-runs.log`, its runs 9 to 15).
- **`--verify-root-ca`'s file.** It is read outside the user-message wrapping that `createRequest( )`'s own reads have
  (`HttpClient.h:639-657`, against `:663-679`).
  - A file which does not exist gives the same generic line.
  - A file which holds no PEM certificate is registered as it is, for the whole process (`crypto::registerTrustedRoot(
    )`). It then fails the run's first TLS context, and the run reports that as the request's failure: "no start line"
    under `--debug` (`http2-l0-state/logs/l8/cs21/code/bl-tool-trial.log`).

## 2. The design

### 2.1 W, in `http2/Http2ConnectionTask.h`

- **The default layer.** `Http2ConnectionConfig::defaultProfile( )` (`:150-182`) returns:
  - a SETTINGS list holding `SETTINGS_INITIAL_WINDOW_SIZE` = `DEFAULT_STREAM_RECEIVE_WINDOW_SIZE` alone, 6 MiB
    (6,291,456);
  - a connection increment of `DEFAULT_CONNECTION_RECEIVE_WINDOW_SIZE`, 15 MiB, less the protocol's 65,535: 15,663,105.
  - These are Chrome's two numbers (design §6.4: `1:65536;2:0;4:6291456;6:262144|15663105|0|m,a,s,p`), and nothing
    else of its fingerprint. The constructor initializes `profile` with it (`:184-195`). The constants' comment
    (`:84-100`) states the cost of the protocol's windows and the bound in §2.3.
- **On the wire.**
  - The opening write's SETTINGS are `4=6291456,2=0`: the engine appends D11's `ENABLE_PUSH` as before. The
    connection `WINDOW_UPDATE` of 15,663,105 follows them in the same write (design §5.1).
  - Measured end to end against Node's HTTP/2 server, which is nghttp2's (`bl-tool-trial.log`, the server's lines).
    The parent's bl-tool grants 65,535 per stream and 65,535 for the connection. The working tree's grants 6,291,456
    and 15,728,640, over TLS and over h2c alike.
- **What it reaches.**
  - Every connection a session makes under no browser profile, the facade's and bl-tool's included.
  - Every caller of `Http2ConnectionTask` who default-constructs its configuration.
  - A browser profile replaces the member whole (`ClientSession.h:3017` at the parent), as a caller who assigns a
    profile of their own does.
- **What does not move.**
  - The engine's defaults: `Http2Profile( )` itself, the server role, the test peers, and `SessionT`'s default
    argument.
  - Every browser profile.
  - The update threshold: half the window, which follows the window (`FlowControlWindow.h`, H15).
  - Contract 3: a stream window takes effect when the peer acknowledges our SETTINGS, and the connection window at
    once (`Session.h:1568-1575` at the parent).
- **The way back.** A caller who wants the protocol's windows assigns a default-constructed `http2::Http2Profile`. The
  comment at `:150-163` says so, and `utf_baselib_h2client8`'s raw-peer cases do it (§3).

### 2.2 B, in bl-tool's `commands/HttpClient.h`

- **`runRequest( )`** (`:845-907`) runs the request through the TRANSPORTS policy.
  - A `UserMessageException` passes as it is.
  - Anything else is thrown again as a user friendly `UnexpectedException`, since CS-59 (2027-01-02) as an
    `HttpException`, whose message is the line:
    `The HTTP request to <host>:<port> failed: <cause>`. `endpointText( )` (`:473-504`) writes the host as the user
    gave it, an IPv6 literal in brackets.
  - The failure is chained to it, so `CmdLineAppBase`, which prints a user friendly exception's message alone
    (`CmdLineAppBase.h:257-261`), logs the whole chain under `--debug` as before.
- **`causeOf( )`** (`:506-572`) takes the innermost exception of the chain, walking `errinfo_nested_exception_ptr` as
  `eh::diagnostic_information( )` does. For that exception, in order:
  - the message of its error code, where it carries one: `errinfo_error_code_message`, which `SystemException::create(
    )` writes;
  - for an `HttpException` which chains nothing, the code the connection closed the request with, said as such: "the
    connection closed the request (<message>)". The connection task maps an HTTP/2 stream's end onto those codes
    (`Http2ConnectionTask.h:1205-1225`), `REFUSED_STREAM` onto `connection_refused`, so the code's words alone would
    read as the connection's;
  - for a `system_error`, its code's message. A file system error carries no message of the library's;
  - its `what( )`.
- **What `causeOf( )` gives, measured** with a bl-tool of the final tree (`bl-tool-trial.log`, its third part):
  - "Connection refused";
  - "certificate verify failed (SSL routines)", for no root and for the wrong one;
  - "wrong version number (SSL routines)", for TLS against a cleartext port;
  - "the connection closed the request (Software caused connection abort)", for h2c against a TLS port.
- **`readRootCertificate( )`** (`:619-677`) refuses `--verify-root-ca`'s file as the user's mistake, before it is
  registered:
  - "The root CA file "<path>" cannot be read: <cause>";
  - "... is a directory" (the read's own error for a directory is "Function not implemented");
  - "... holds no PEM certificate".
- **`isPemCertificate( )`** (`:574-617`) parses the text as the TLS context will: `PEM_read_bio_X509_AUX( )` on the
  first certificate (`CryptoBase.h:144-180`). After a failed parse it clears the thread's OpenSSL error queue, so that
  no later failure of the library's reports that parse's errors as its own.
- **What does not move.**
  - A 2xx succeeds, and anything else fails after the body is written (S8.2 §3.5).
  - Every refusal S8.2 made keeps its words.
  - A failed request exits as before: with the system error code at the head of its failure where it carries one, as
    a cleartext connection's own failure does, 111 for a refused one on Linux (S8.2 §3.7), and with 1,
    `ERROR_CODE_DEFAULT`, otherwise. `runRequest( )` copies the head's `errinfo_system_code`, `errinfo_errno` and
    `errinfo_is_expected` to the exception it throws, which is marked user friendly and is no `UserMessageException`,
    since `CmdLineAppBase` exits 1 on one (`CmdLineAppBase.h:245-253`, `:286-310`). So under `BL_EH_UNHANDLED=1` an
    unexpected failure is still left unhandled for a crash dump, after its line is logged.
  - Measured with that bl-tool (`bl-tool-trial.log`, its third part): a refused cleartext connection exits 111, as
    the parent's bl-tool does, and a refused TLS connection exits 1.

### 2.3 What the change bounds

- **Memory.**
  - A request's memory stays bounded by `HttpClientRequestConfig`'s two caps, 64 MB each
    (`HttpClientRequestTask.h:80-127`): the buffered body; and what has arrived and is not yet taken, each held block
    charged its payload and `OUTSTANDING_BLOCK_ALLOWANCE`.
  - The windows bound only the payload a peer may send ahead of the consumer: 65,535 octets per stream and per
    connection before; 6 MiB per stream and 15 MiB per connection now.
  - That 6 MiB is under the 64 MiB cap, but the cap also charges each held block its allowance (D3 §6): where 65,535
    octets kept a stream's whole charge under the cap, 6 MiB does not. So on such a connection the cap can now be
    reached over HTTP/2, as over HTTP/1.1. Past it the request fails with `BufferTooSmallException` and the
    connection is kept: D3's answer.
  - So `issues/astra2-cs2-d3-unread-bytes-cap-design.md` §5's "the 64 MiB default cannot fire over HTTP/2" no longer
    holds on a connection under no browser profile. It gets a dated line (§5).
- **What a peer can do.** Nothing new. The client offers the windows and the peer sends within them. Credit is still
  given only as the consumer takes bytes (design §4.4, §5.3).
- **Verification.** Unchanged. bl-tool gains no switch. A root file which does not parse is refused before it
  reaches the process's trust anchors.
- **What the line can show.**
  - The host and port as the user typed them, and the innermost exception's code message or `what( )`.
  - The session renders a URL in a message as its scheme, authority and path alone, and attaches no header, body or
    URL to an exception (S8.2 §3.2, "No secure mode"). So the line holds no cookie, header, query or body, and its
    own words add no path.

## 3. The cases

| Module | Case | What it pins | At the parent |
|---|---|---|---|
| `utf_baselib_h2profiles2` | `ClientSessionTls_BrowserProfileReachesTheConnectionTests`, extended | An unprofiled session's connection sends `4=6291456,2=0` and a connection `WINDOW_UPDATE` of 15,663,105. A session whose configuration empties the layer sends `2=0` and no `WINDOW_UPDATE` | red at `TestSessionProfileWire.h:206`: the plain connection sent `2=0` |
| `utf_baselib_h2client14` | `SimpleHttp2_SslSessionHasTheDefaultWindowsTests`, new | The facade's TLS session, the one its TLS tasks run on, carries `defaultProfile( )` | red at `TestSimpleHttp2SslTask.h:1058`: no settings |
| `utf_baselib_apps4` | `HttpClient_RootCaFileRefusalsTests`, new | The three refusals of §2.2, with their words | red: the parent throws `boost::filesystem::filesystem_error` |
| `utf_baselib_apps4` | `HttpClient_FailureCauseTests`, new | End to end: `The HTTP request to 127.0.0.1:1 failed: ` and `connection_refused`'s own message, as the message of a user friendly `UnexpectedException` which carries the refusal's system error code and chains the failure | red: the parent throws the raw `SystemException` |
| `utf_baselib_apps4` | `HttpClient_FailureCauseRuleTests`, new | `causeOf( )`'s four rules, over chains the case makes, two deep among them; a closed request's code said as such | new API: it does not compile at the parent. Its end-to-end sibling above is the red |
| `utf_baselib_h2client8` | `H2Driver_DataBlockIsSizedToItsPayloadTests`, `H2Driver_PooledDataBlockIsUsedOrReplacedTests`, adjusted | Nothing new. Their configuration empties the profile, since their raw peer reads exactly four client frames and the default's `WINDOW_UPDATE` would be a fifth | green both at the parent and now |

- **Where they go, and why.**
  - `utf_baselib_h2profiles2` is "closed to new slices" (its main), so its case is extended rather than a case added.
    It is the case which already compares a profiled connection with a plain one, through the wire peer which records
    a client's frames (`utests/baselib/TlsWirePeer.h`).
  - The facade's TLS cases are `utf_baselib_h2client14`'s. bl-tool's cleartext cases are `utf_baselib_apps4`'s, where
    S8.3 appended its own.
- **Why the facade's case is structural.** The shared TLS peer consumes the client's SETTINGS without recording them
  (`Http2TestServer.h`, its `drainEvents( )`). So the case reads the session's configuration.
  `utf_baselib_h2profiles2`'s case shows that a default session's connection sends that layer as it is.
- **The TLS failure has no case of its own.** `utf_baselib_apps3` is the heavier of the command's two modules: 76.0 MB
  at gcc debug (a64) and 125.1 at gcc release. The rule case and the cleartext end-to-end case pin the mechanism, and
  the TLS line was measured by hand (`bl-tool-trial.log`, its third part). See T-c in §6.
- **What CS-21 adds to each object** (clang debug, a64, `http2-l0-state/logs/l8/cs21/red/progress.txt` and
  `code/object-sizes-clang-debug-working-tree.txt`, the latter of revision 1's code):
  - `utf_baselib_apps4`: 51,282,296 bytes at the parent and 51,408,744 with revision 1, 49.03 MiB: its cases and the
    command's new code;
  - `utf_baselib_h2profiles2`: 54,634,240 and 54,653,312, 52.12 MiB;
  - `utf_baselib_h2client14`: 53,819,208 and 53,841,408, 51.35 MiB;
  - `utf_baselib_h2client8`: 35,642,464 and 35,655,272.
  - The three which gain a case are past the 40 MB target, each with the reason in its main; `utf_baselib_h2client8`
    is under it and gains none. By the L7 plan's 1.15 to 1.25, `utf_baselib_h2profiles2` and `utf_baselib_h2client14`
    are about 59.9 to 65.1 and 59.0 to 64.2 MiB on `win-x86-*-debug` at the parent (inferred, not measured). That is
    around the 63.5 MiB (65,000 KB) line the maintainer drew for a session module on 2026-12-23 (the Windows
    handoff's U1). CS-21 adds 0.02 MiB to each, and its Windows section measures them (X4).

## 4. Validation

As the L7 plan's §3 sets it ("Taken on 2026-12-20"), with the evidence under `http2-l0-state/logs/l8/cs21/`:
- **The discovery** (`code/discovery/`).
  - It ran every module whose object includes `Http2ConnectionTask.h`, by the gcc debug tree's dependency files, at
    clang debug, one at a time, with bl-tool: 25 modules.
  - 24 passed. `utf_baselib_h2client8` failed two cases, the four-frame peer of §3. With their profile emptied, it
    passes 6 of 6 (`code/fix1/`).
- **The reds at the parent** (`red/`).
  - `c179ee7` was built in a worktree of its own, first as it is, then with CS-21's test files and the parent's
    library. The rule case was cut from the copied apps4 header, since it needs the new API.
  - Each case of §3 whose property is the change failed where the table says.
  - `utf_baselib_h2client8`'s two pass there as well, so their change is neutral to them.
- **Before review Round 1:** one gcc release build of the modules whose tests change, `utf_baselib_apps4`,
  `utf_baselib_h2profiles2`, `utf_baselib_h2client14` and `utf_baselib_h2client8`, and of bl-tool. No warning, and
  every case passes: 11, 26, 12 and 6 (`code/gccrel-r1/`).
- **Round 1's folds** (`code/fold1/`): bl-tool, `utf_baselib_apps4` and `utf_baselib_apps3`, the three which compile
  `HttpClient.h`, at clang debug. No warning, and 11 and 6 cases pass. The trial's command lines were run again with
  that bl-tool (`code/bl-tool-trial.log`, its third part, which records the binary's build time).
- **The gate:** the whole suite at gcc debug and at clang release (`gate/`, its change half run on revision 3).
  - The baseline is CS-20's change captures (`logs/l8/cs20/gate/change-*.json`). They are `c179ee7`'s tree under
    `src/` byte for byte: the sha256 of the seven files `change-tree.log` records equals that of `c179ee7`'s blobs,
    and `c179ee7` changed nothing else under `src/` or `projects/` (G-a in §6).
  - The nondeterministic lists are CS-20's.
  - **Every module passed in each cell,** 69 of 69, 1342 cases and 36 manual skips (`verdict2-change-*.txt`). Against
    the baseline, in each cell (`report-*.txt`):
    - the four new cases register and run;
    - `ClientSessionTls_BrowserProfileReachesTheConnectionTests`, the extended case, 44 assertions to 63;
    - `ClientSessionTls_ConnectionGetsTheLayersItsRequestWasPlannedUnderTests`, 30 to 31. Its session's own
      connection now sends one more setting, the default's, and `settingsText( )` reads each setting through
      `uint32At( )`, which asserts once (`TlsWirePeer.h:721-726`).
  - **And at clang release alone,** `BlobTransfer_FilesPackagerInMemoryCancelDownloadTests`, 44 assertions to 42. Its
    module compiles no file CS-21 changed (its dependency file names neither header), so its code is the baseline's.
    Twenty quiet runs of the gate's binary gave 44 each (`gate/blobtransfer-reruns.txt`). The repository's
    nondeterministic list records the same case as observed to vary with load, on Windows
    (`notes/reviews/major/update_2026/baseline/nondeterministic.json`, "observed").
    - *Decided 2026-12-27 by the maintainer, on the records review's RR1-1:* CS-22 makes the three cancel cases'
      counts fixed (`issues/cs22-blobtransfer-cancel-counts-design.md`).
- **Before the commit:** the modules whose tests change, `utf_baselib_apps3` and bl-tool at gcc release, then at
  clang debug, on revision 3: no warning, and every case passes, 11, 6, 26, 12 and 6 (`code/final-gccrel/`,
  `code/final-clangdbg/`). Tier 1 is refreshed: one extended case, four new ones, two include lists and one helper
  member, each CS-21's (`code/tier1-before-refresh-2.txt`, `code/tier1-after.txt`).
- **Run counts.** Every property here is deterministic: a frame's content, a configuration's value, a message. So
  each is shown red once and green once (`AGENTS.md`), and no rate is the question. The gate's single pass is the
  regression check. The blob transfer case's twenty reruns are none of the three: its dependency file settles that
  the move is not CS-21's, and the runs show only that a quiet run gives the baseline's count.

## 5. Records

- **`http2-l7-execution-plan.md` and `http2-implementation-plan.md`:** CS-21's place after CS-20 and its landing, and
  the status line's owed Windows sections.
- **`http2-design.md` §4.4:** the receive windows a connection under no profile advertises.
- **The S8.2 note, §3.5:** a dated line under its last bullet.
- **The S8.1 note, §3.6:** what a facade caller sees change gains the windows.
- **`issues/http2-manual-interop-procedure.md` §4, run 13:** a dated line.
- **`issues/astra2-cs2-d3-unread-bytes-cap-design.md` §5:** a dated line under "That window is small today".
- **`issues/windows-matrix-handoff.md`:** a CS-21 section.

## 6. Choices taken under `AGENTS.md` v2.18

| # | Choice | Reverses if |
|---|---|---|
| W-a | The default lives in `Http2ConnectionConfig`'s constructor, through `defaultProfile( )`. Not in `Http2Profile`, which is a browser profile's layer and the server role's too; not in the engine, which would alter a caller's own profile; not in `ClientSessionConfig`, which would give one field two defaults | the maintainer wants direct users of the connection task to keep the protocol's windows; then `ClientSessionConfig` sets them |
| W-b | Chrome's two windows, and nothing else of its fingerprint | the maintainer wants the whole of a browser's HTTP/2 layer as the default |
| W-c | `SETTINGS_INITIAL_WINDOW_SIZE` alone in the list, so the engine's `ENABLE_PUSH` follows it: `4=6291456,2=0` | a server is found which minds the order |
| W-d | The way back is a default-constructed profile, with no knob of its own | a caller needs the protocol's windows and cannot assign a profile |
| B-a | Every failure of the run but a `UserMessageException` is said as the request's, in one line, with its cause | a failure is found whose line misleads where the generic one did not |
| B-b | The cause is the innermost exception's, its code's message first | a chain is found whose innermost exception is less telling than an outer one |
| B-c | The root CA file's text is parsed before it is registered, as the context parses it | none: registering it unparsed poisons every later context of the process |
| B-d | A directory is said as one, before the read | none |
| B-e | The line is the message of a user friendly `UnexpectedException`, not a `UserMessageException`: it carries the failure's system error code, errno and expectedness, and chains the failure, so the exit status and `BL_EH_UNHANDLED`'s crash dump stay as they were (Round 1's P1) | the maintainer wants one exit code for every failed request |
| T-a | `utf_baselib_h2profiles2`'s case extended, rather than a case added: the module is closed to new slices | none |
| T-b | The facade's case reads the session's configuration | a shared peer comes to record the client's SETTINGS; then the case reads the wire |
| T-c | No TLS case for the failure line | the reviewer or the maintainer wants the TLS line pinned; then a numbered sibling of `utf_baselib_apps3` holds it |
| G-a | The gate's baseline is CS-20's change captures, which are `c179ee7`'s tree | the captures are found not to be `c179ee7`'s |

## 7. Owed

- The Windows section, by host (`issues/windows-matrix-handoff.md`, "CS-21").
