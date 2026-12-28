# Issue list

The bugs, design issues, improvements and features that baselib does not deal with right away. After the two lists and the
rules, each item has a section with its details.

## Open issues

| Item | Type | Title | Planned for |
|---|---|---|---|

None.

## Closed issues

| Item | Type | Title | Resolution | Commit |
|---|---|---|---|---|
| [ISSUE-1](#issue-1) | Bug | A TLS cancel test of `utf_baselib_h2client` sometimes hangs forever | Fixed | `d034915` |

## Rules

**Only the maintainer decides that an item is added, closed or reopened.** The rule "Fold what the implementation finds into
the implementation" in the root [AGENTS.md](../../../AGENTS.md) stays: an agent reports what it finds and never moves it here
on its own.

**To add an item,** give it the next number, a row in the list of open issues, and a section that says what is wrong or
wanted, why it matters, and when it is done. A new item is always open, also when nothing is planned for it. **To close
one,** move its row to the list of closed issues, where it stays, and add the date to its section with the reason, the commit
or the other item. The row of a reopened item moves back.

**Closing an item as deferred** is always an explicit decision of the maintainer. It usually gets a deferral record, a file of
its own in this folder (`*-deferral.md`). The record explains the reasons and, where there are any, the conditions for
reopening the item.

The list began on 2026-12-28. Work that was put off before that day, and that is not in the list, stands only in the document
where it came up, such as the deferral records here and [what the astra remediation leaves
owed](astra-remediation-owed-work.md). The other files in this folder are plans, designs, reviews and records.

| Column | What it says |
|---|---|
| Item | The numbers are given in order, across both lists, and never used again |
| Type | **Bug:** something works wrongly. **Design issue:** it works as built, but the design has a weakness. **Improvement:** something that works becomes better. **Feature:** something new |
| Planned for | When the item is to be done: **Now**, a named piece of work, or "Not chosen yet" |
| Resolution | **Fixed:** the commit in the last column has the change. **Deferred:** the maintainer has put it aside, and it can be reopened. **Won't fix:** it stays as it is. **Duplicate:** another item covers it. **Not an issue:** there is nothing to change |
| Commit | The commit that has the change, where there is one |

## ISSUE-1

**What was wrong.** `TcpSslStrandedStreams_TlsCancelPostsShutdownToStrandTests` in
[TestTcpSslStrandedStreams.h](../../../src/utests/utf_baselib_h2client/TestTcpSslStrandedStreams.h) sometimes never ended. The
process then slept with no CPU use, and nothing in the test or in `make` stopped it. Normally the case takes about 0.3 s.

**Why it mattered.** One hang stopped a whole `make test` from ever finishing, and the module's remaining cases did not run. It
said nothing new about the library, so a hang here cost time and hid other results.

**How often.** Measured on 2026-12-28 with clang debug on `ub24-arm64-base-m6`, on the case alone:

| Session tickets of the test's server | Runs that hung |
|---|---|
| On, as the test had it | 13 of 300 |
| Off, through an OpenSSL configuration file | 0 of 300 |

**The cause.** The test's server sends TLS 1.3 session tickets right after the handshake. The case assumes that its server has
sent nothing, so that the client's read stays registered until the cancel ends it. A ticket breaks that:

1. The ticket completes one step of the client's read, and Asio has to start another. In between, no read is registered.
2. If the forced cancel runs in that gap, it shuts the sending side down, but finds no read to end.
3. The next read then waits for a server that sends nothing more and, in this test, does not close either.

A probe proved this order. Its server sent no tickets at first, and then a single one right after the cancel was requested. The
case hung in 5 of 5 runs, and in none of 5 when the same program did not send that ticket.

**What it is not.** It is not a new defect of the library. A cancel lost in the gap of a TLS read is window W3 of the
[lost forced cancel design](astra2-cs6-lost-forced-cancel-design.md), and section 5 there records it as a known limit, which the
maintainer accepted on 2026-09-28. This item is only about the test, which hits that limit by accident.

**The solution.** The test's server sends no session tickets, as
[TlsEndingPeer.h](../../../src/utests/include/utests/baselib/TlsEndingPeer.h) already does for the same reason.

**Where it stands.** The change was made on 2026-12-28, in the commit that began this list. With it, all 300 runs of the case
ended, under the conditions in which 13 of 300 had hung, and so did 50 runs of the whole module. The whole test suite then
passed with gcc release and with clang debug. Three other modules also cancel tasks against servers that send tickets:
`utf_baselib_h2client13`, `utf_baselib_httpclient5` and `utf_baselib_httpclient8`. Each passed 50 of 50 runs, so they were left
as they are.

**Done when** the test's server sends no tickets, 300 runs of the case end without a hang, and the change is committed.

**Closed as fixed** by the maintainer on 2026-12-28, in `d034915`.

**Where it comes from.** Found on 2026-12-28, when a timed run of the whole test suite with clang debug hung. The stacks of the
hung process, the results of the runs and the probe (`after-fix/forced-ticket-probe.diff`) are in
`logs/build-timing-2026-12-28/h2client-hang`, on `ub24-arm64-base-m6` only. The maintainer added the item on the same day.
