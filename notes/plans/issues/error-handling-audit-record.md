# Error handling in the code base: audit for ISSUE-3

**Date:** 2026-12-31, revised four times on 2027-01-01. **Status:** AUDIT of `7443a33`, made for
[ISSUE-3](README.md#issue-3) and for [the implementation plan](../http2-branch-review-implementation-plan.md). **Since
2027-01-02 every defect which it names is corrected,** and each says by which change-set. Its lines are those of
`7443a33`. What the plan has brought in is judged in §6.

**What was judged.** The rules are those of "Error Handling" in the root `AGENTS.md`. A handler is broad when it
catches `std::exception`, `eh::exception` or `...`.

| Code | Handlers | Broad | Of these defects |
|---|---|---|---|
| The library, `src/include` | 161 | 85 | 25 |
| The programs, `src/apps`, `src/local` and `src/plugins` | 13 | 3 | 0 |
| The tests, `src/utests` | 344 | 130 | 30 |

- **Each broad handler** was read, and has its row below.
- **Broad handling can hide behind a call or a macro.** In the library each of these was read too (§2).
- **Of the narrower handlers,** those of the programs were all read, and those of the library which neither rethrow nor
  keep what they caught. Those of the tests were not read one by one (§4 says why).
- **The other searches** which ISSUE-3 asks for are in §2, and what they gave for the programs and the tests in §3 and
  §4. The scripts which made them, and what these print, are in the evidence of the plan (its Appendix C).
- **No script shows that the list is complete.** A handler which keeps a failure is right by itself, and the failure
  can still be lost later. Astra's first review of the plan found some which are. So each row which says "keeps it" was
  followed to the end of what was kept, and so was every question whether a task has failed. The second review found
  what that had missed: a failure which is kept and logged, and then told to the client as a success, and failures
  which a queue throws away before anybody asks. So each queue which keeps no task was gone through as well. What all
  this gave is in §2, "A failure which is told as a success" and "Failures of which nobody hears".

**What the judgements mean**
- *keeps it:* the handler takes the exception with `std::current_exception( )`, for the code which has to see it.
  Nothing is lost there, nor behind it, unless the row says so.
- *undoes and rethrows:* it gives something back, and lets the exception go on. A scope guard would often be less code.
- *looks into a held one:* the exception was rethrown to find out its type or its code, and somebody else still holds
  it.
- *translates it, with the cause:* a new exception has the old one behind it.
- *the end of the line:* no exception may pass there, or an answer is made of it, and it is recorded whole first.
- *the text is what the case compares:* in the tests, a failure which is not expected shows itself in the comparison.

A place which is corrected gets the change-set and the day in its row.

## 1. The library

| Place | Function | Judgement |
|---|---|---|
| `async/AsyncExecutorImpl.h:337` | `onExecute( )` | right: keeps it |
| `async/AsyncExecutorImpl.h:456` | `onOperationTaskReady( )` | **defect:** keeps it, and puts it in the place of the task's own failure, which is lost. CS-54b, step 4, done 2027-01-02 |
| `async/AsyncExecutorImpl.h:518` | `scheduleCall( )` | right: keeps it |
| `async/AsyncExecutorImpl.h:1089` | `asyncBeginImpl( )` | right: undoes and rethrows |
| `async/AsyncOperation.h:130` | `isCanceled( )` | right: looks into a held one |
| `cmdline/CmdLineAppBase.h:163` | `tryExecuteCommand( )` | right: the end of the line |
| `cmdline/CmdLineAppBase.h:255` | `main( )` | right: the end of the line |
| `cmdline/EhUtils.h:142` | `processException( )` | **defect:** does not say why the file with the details could not be written. CS-53, step 2, done 2027-01-02 |
| `core/CPP.h:106` | `BL_NOEXCEPT_END` | **defect:** the last words of the process are `what( )` alone. CS-53, step 1, done 2027-01-02 |
| `core/CPP.h:117` | `BL_WARN_NOEXCEPT_END` | right: the end of the line |
| `core/EcUtils.h:50` | `getErrorCode( )` | **defect:** the end of the line, recorded whole. But a failure whose error code is a zero of the generic category becomes a 0, which a plug-in's caller takes for success. CS-53, step 11, done 2027-01-02 |
| `core/ErrorHandling.h:537` | `diagnostic_information( )` | **defect:** looks into a held one, and ends the process where a link of the chain is null. For a chain which comes back to itself it never ends. CS-53, step 1, done 2027-01-02 |
| `core/ErrorHandling.h:554` | `diagnostic_information( )` | right: looks into a held one |
| `core/ErrorHandling.h:618` | `errorCodeFromExceptionPtr( )` | right: looks into a held one |
| `core/ThreadPoolImpl.h:223` | `run( )` | right: keeps it |
| `core/ThreadPoolImpl.h:268` | `ThreadPoolImplT( )` | right: undoes and rethrows |
| `core/ThreadPoolImpl.h:289` | `~ThreadPoolImplT( )` | **defect:** drops a failure without a word, if a setting says so. CS-53, step 3, done 2027-01-02 |
| `core/Transaction.h:77` | `run( )` | right: undoes and rethrows |
| `core/Utils.h:205` | `tryRetryOnAllErrors( )` | **defect:** every failure is an answer, and the last one is logged only when the caller asks. Nobody calls it, and it goes. CS-53, step 4, done 2027-01-02 |
| `core/Utils.h:258` | `tryRetryOnAllErrors( )` | **defect:** as the one above. CS-53, step 4, done 2027-01-02 |
| `core/detail/OSImplPlatformCommon.h:661` | `terminateHandler( )` | **defect:** the end of the line for an exception which nobody handles, or which leaves a function that may not throw, and it says nothing of it. CS-53, done 2027-01-02. *Found by its review* |
| `core/detail/OSImplWindows.h:3172` | `setAbstractPriority( )` | **defect:** empty: the old priority could not be restored. CS-53, step 5, done 2027-01-02 |
| `data/eh/ServerErrorHelpers.h:169` | `createServerErrorResultObject( )` | right: looks into a held one |
| `http2/Http2ConnectionTask.h:968` | `applyCommands( )` | right: undoes and rethrows |
| `httpclient/ClientConnectionTaskBase.h:883` | `chainCancelReason( )`, `chainCancelReasonInternal( )` in `tasks/TcpBaseTasks.h` since CS-50 | right: looks into a held one |
| `httpclient/ClientConnectionTaskBase.h:890` | `chainCancelReason( )`, `chainCancelReasonInternal( )` in `tasks/TcpBaseTasks.h` since CS-50 | right: looks into a held one |
| `httpclient/ConnectionPool.h:2380` | `startConnection( )` | right: keeps it |
| `httpclient/Http1ConnectionTask.h:803` | `onStartRequest( )` | right: keeps it |
| `httpclient/Http1ConnectionTask.h:876` | `onStartRequest( )` | right: keeps it |
| `httpclient/Http1ConnectionTask.h:1134` | `scheduleRead( )` | right: keeps it |
| `httpclient/Http1ConnectionTask.h:2015` | `deferStreamEnd( )` | right: keeps it |
| `httpclient/Http1ConnectionTask.h:2224` | `chkArmIdleTimer( )` | right: keeps it |
| `httpclient/HttpClientRequestTask.h:812` | `runDeferred( )` | right: keeps it |
| `httpclient/HttpClientRequestTask.h:1087` | `applyAcquired( )` | right: keeps it |
| `httpclient/OwnFailure.h:106` | `copyOfLink( )` | right: keeps it |
| `httpclient/OwnFailure.h:123` | `copyOfLink( )` | right: looks into a held one |
| `httpclient/OwnFailure.h:131` | `copyOfLink( )` | right: looks into a held one |
| `httpclient/SimpleHttp2Task.h:711` | `withoutDebugData( )` | right: looks into a held one |
| `httpclient/SimpleHttp2Task.h:734` | `rethrowEnhanced( )` | right: undoes and rethrows |
| `httpclient/SimpleHttp2Task.h:822` | `mapResponse( )` | right: looks into a held one |
| `httpclient/SimpleHttp2Task.h:931` | `createWrappedTask( )` | right: keeps it |
| `httpclient/SimpleHttp2Task.h:941` | `createWrappedTask( )` | right: keeps it |
| `httpclient/SimpleHttp2Task.h:1066` | `continuationTask( )` | **defect:** keeps it, and puts it in the place of the failure of the last try, which is lost. CS-54b, step 4, done 2027-01-02 |
| `httpclient/impersonation/FidelityReport.h:1821` | `logOnce( )` | right: the end of the line |
| `httpserver/HttpServer.h:627` | `getProcessingErrorStatusCode( )` | right: looks into a held one |
| `httpserver/HttpServer.h:737` | `continuationTask( )` | **defect:** keeps it, and the processing's own failure is lost. CS-54b, step 4, done 2027-01-02 |
| `httpserver/HttpServer.h:827` | `continuationTask( )` | right: keeps it |
| `httpserver/HttpServer.h:856` | `continuationTask( )` | right: keeps it |
| `jni/JavaBridge.h:292` | `javaCallback( )` | **defect:** an empty text means no failure, and the set-up is outside the `try`. CS-54b, step 7, done 2027-01-02 |
| `messaging/BackendProcessingBase.h:244` | `chkToWrapInServerErrorAndThrowT( )` | right: translates it, with the cause |
| `messaging/BackendProcessingBase.h:276` | `chkToRemapToServerError( )` | right: looks into a held one |
| `messaging/BrokerErrorCodes.h:124` | `isExpectedException( )` | right: looks into a held one |
| `messaging/DataChunkStorageFilesystem.h:257` | `load( )` | **defect:** catches more than the call throws. CS-54a, step 3, done 2027-01-02 |
| `messaging/DataChunkStorageFilesystem.h:309` | `remove( )` | **defect:** as the one above. CS-54a, step 3, done 2027-01-02 |
| `messaging/MessagingClientImpl.h:283` | `checkIfReconnected( )` | right: looks into a held one |
| `messaging/MessagingUtils.h:118` | `isRetryableMessagingBrokerError( )` | right: looks into a held one |
| `messaging/TcpBlockTransferServer.h:331` | `chk4ServerErrors( )` | right: undoes and rethrows |
| `reactive/FanoutTasksObservable.h:116` | `chk2InitAndBeginProcessing( )` | right: undoes and rethrows |
| `reactive/FanoutTasksObservable.h:243` | `chk2LoopUntilDoneInternal( )` | **defect:** drops the failure of the last flush, and asks again and again. CS-54b, step 3, done 2027-01-02 |
| `reactive/InputConnector.h:175` | `copyForTarget( )` | **defect:** the failure of a copy becomes "the input is complete". CS-54b, step 2, done 2027-01-02 |
| `reactive/InputConnector.h:180` | `copyForTarget( )` | **defect:** a failure which cannot be copied becomes the same. CS-54b, step 2, done 2027-01-02 |
| `reactive/InputConnector.h:184` | `copyForTarget( )` | right: looks into a held one |
| `reactive/InputConnector.h:218` | `copyForTarget( )` | **defect:** as the first of these three. CS-54b, step 2, done 2027-01-02 |
| `reactive/InputConnector.h:229` | `copyForTarget( )` | right: keeps it |
| `reactive/InputConnector.h:299` | `onCompleted( )` | **defect:** keeps it, and gives the same exception to the target and to its own caller, which end on different threads. Each writes into it. CS-54b, step 2, done 2027-01-02 |
| `reactive/InputConnector.h:338` | `onNext( )` | **defect:** as the one above. CS-54b, step 2, done 2027-01-02 |
| `reactive/ObservableBase.h:528` | `checkSubscribersQueues( )` | **defect:** keeps the first of several observers which have failed. The others go away with their tasks, and leave no trace. CS-54b, step 5, done 2027-01-02 |
| `reactive/ObservableBase.h:1035` | `chk2WaitAllEvents2Flush( )` | **defect:** keeps it, and drops it where the observable has a failure already. CS-54b, step 4, done 2027-01-02 |
| `reactive/ObservableBase.h:1141` | `run( )` | right: keeps it |
| `rest/BaseRestServerProcessingContext.h:458` | `processingImpl( )` | right: the end of the line |
| `security/AuthorizationCacheImpl.h:265` | `tryGetRefreshedPrincipal( )` | right: translates it, with the cause |
| `tasks/Algorithms.h:78` | `scheduleAndExecuteInParallelInternal( )` | right: undoes and rethrows |
| `tasks/AsioSslStreamWrapper.h:279` | `verifyCertificate( )` | **defect:** recorded whole in the log, but only its text goes on. CS-54b, step 8, done 2027-01-02 |
| `tasks/ExecutionQueueImpl.h:522` | `onReady( )` | **defect:** keeps it, and puts it in the place of the task's own failure, which is lost (*tried*). CS-54b, step 4, done 2027-01-02 |
| `tasks/TaskBase.h:237` | `BL_TASKS_HANDLER_END_IMPL_EX` | right: keeps it |
| `tasks/TaskBase.h:247` | `BL_TASKS_HANDLER_END_IMPL_EX` | right: keeps it |
| `tasks/TaskBase.h:575` | `notifyReadyImpl( )` | right: keeps it |
| `tasks/TaskBase.h:633` | `notifyReadyImpl( )` | right: looks into a held one |
| `tasks/TaskBase.h:644` | `notifyReadyImpl( )` | right: looks into a held one |
| `tasks/TaskBase.h:1257` | `scheduleNothrow( )` | right: keeps it |
| `tasks/TasksUtils.h:240` | `executeQueueAndCancelOnFailure( )` | right: undoes and rethrows |
| `tasks/TcpBaseTasks.h:2671` | `processIncomingConnection( )` | right: undoes and rethrows |
| `tasks/TcpBaseTasks.h:2745` | `processConfiguredConnection( )` | right: undoes and rethrows |
| `tasks/TcpSslBaseTasks.h:392` | `isProtocolHandshakeRetryableError( )` | right: looks into a held one |
| `tasks/utils/Pinger.h:386` | `timedWait( )` | **defect:** a failure to terminate the process takes the place of the first one. CS-54b, step 6, done 2027-01-02 |
| `tasks/utils/ScanDirectoryTask.h:164` | `onExecute( )` | right: undoes and rethrows |

## 2. The other searches in the library

**Handlers of one type which neither rethrow nor keep what they caught.** There are 41. Six are defects:

| Place | Judgement |
|---|---|
| `core/DateTimeValidationUtils.h:75` | **defect:** a conversion which throws decides whether a text is a number. CS-53, step 8, done 2027-01-02 |
| `core/detail/BoostJsonImpl.h:367`, `:449` | **defect:** the new exception has no cause. And the second handler misses what it is there for: the parser of a stream is asked for a code, and a fault of the text passes the handler by. What it gets is a failure of the stream itself, which it tells as a fault of the text (*tried*). CS-53, step 6, done 2027-01-02. That the first one writes the text to the log at trace level stays: decided by the maintainer on 2027-01-01 (D9 of the plan) |
| `core/detail/JsonSpiritImpl.h:685` | **defect:** for a stream it says the same of every fault: "not a value", at line 1 and column 1 (*tried*). The first pass has read the stream to its end, and the second one, which is there to say what is wrong, finds nothing any more. CS-53, step 6, done 2027-01-02 |
| `core/detail/OSImplUNIX.h:1518` | **defect:** the cause is cut off, as in the first of the two above. CS-53, step 6, done 2027-01-02 |
| `reactive/ObservableBase.h:515` | **defect:** only the text goes to the log. CS-54b, step 5, done 2027-01-02 |

The others name the condition which they expect and know what to do about it, hand its code on to the caller, or look
into a failure which somebody still holds.

**A condition which is told by the text of a message:** one place, `remapIncorrectValueTypeException( )` of the older
JSON backend (`core/detail/JsonSpiritImpl.h:1033`). The text decides the wording of the new message, and also whether
it is one for users, whose text a server shows to its client (`data/eh/ServerErrorHelpers.h:171`). The cause goes along
either way, and json-spirit gives nothing but the text. The maintainer has allowed it on 2027-01-01, as the one
exception from that rule (D12 of the plan). The code says so since CS-53 (2027-01-02).

**Broad handling written as a call.** `tryCatchLog( )` catches `std::exception` unless it is given a type, logs the
failure whole, and then goes on, or answers with what its second callback gives. Its own handler (`core/Utils.h:412`)
is right, since each call decides what it means. So the calls have to be judged, all 16 of them:

| Call | Judgement |
|---|---|
| `core/ThreadPoolImpl.h:104` | right: the process ends behind it. Since CS-53 (2027-01-02) the whole failure is in its last words too |
| `core/Transaction.h:97` | right: one for each step which is rolled back, so that no failure skips the rest. `run( )` rethrows the first failure |
| `messaging/BrokerBackendProcessing.h:217`, `:273` | **defect:** a new exception without the cause, and the second one takes any exception for a bad UUID. CS-54a, step 1, done 2027-01-02 |
| `messaging/BrokerDispatchingBackendProcessing.h:281` | right: a teardown on which nothing depends |
| `messaging/ProxyDataChunkStorageImpl.h:556`, `messaging/asyncrpc/ConversationProcessingBaseImpl.h:775` | **defect:** `throw;` stands in the callback, and so outside its handler (`ProxyDataChunkStorageImpl.h:580`, `ConversationProcessingBaseImpl.h:783`). The failure itself goes on. CS-54a, step 2, done 2027-01-02 |
| `messaging/asyncrpc/ConversationProcessingBaseImpl.h:246` | right: the end of the line. The answer to the client is made of it |
| `reactive/ObservableBase.h:578` | right: the first failure is kept for the caller, and each is logged |
| `reactive/ObserverBase.h:54` | right: what an observer does with a failure unless it is told otherwise. The observable still holds it |
| `tasks/MultiOperationTask.h:181` | **defect:** a cancel which fails is dropped at debug level. CS-51, step 3, done 2027-01-01: the handler is gone |
| `tasks/TaskBase.h:590` | right: of two failures one has to give way, and that one is logged: a warning, and the whole at debug level. For a TLS task it is the failure of the shutdown, since the first one is rethrown. For the connector it is the failure of the handshake, when the next try cannot be started (`tasks/TcpBaseTasks.h:1615-1621`). The comment says why it is not chained |
| `tasks/TaskBase.h:1050`, `:1097` | **defect:** as the one of `MultiOperationTask.h`. CS-51, step 4, done 2027-01-01: only a system error is caught, and logged at `error` |
| `tasks/TcpBaseTasks.h:386` | right: `eh::system_error` only, for an option of the socket without which the connection works too |
| `tasks/TcpBaseTasks.h:1168` | right: the failure of one connection must not end the server, and the comment says so |

**The functions which try again** (`core/Utils.h:95`) catch the type which the caller names, and throw the last
failure. `retryOnAllErrors( )` names `std::exception`, and nobody calls it. The one use in the library names
`eh::system_error` (`tasks/TcpBaseTasks.h:390`). Right, and they stay. The two which answer `false` in place of the
last failure are in §1.

**Cleanup which only warns.** `BL_WARN_NOEXCEPT_BEGIN( )` with its end, and the scope guards `…_WARN_ON_FAILURE( )`,
catch `std::exception`, log it whole as a warning, and go on. There are 13. All are right, since nothing depends on
what they stand around:
- *something is given back, closed or deleted:* `core/FsUtils.h:580`, `core/ObjModel.h:951`,
  `httpclient/SimpleHttp2Task.h:248`, `messaging/DataChunkStorageFilesystem.h:85` and `:404`,
  `messaging/TcpBlockTransferServer.h:189`, `tasks/TcpBaseTasks.h:2180`;
- *one connection or one observer fails, and the others go on:* `tasks/TcpBaseTasks.h:2200` and `:2241`,
  `reactive/ObservableBase.h:624` and `:869`;
- *a callback which no exception may leave:* `tasks/AsioSslStreamWrapper.h:390`, which only reads the opening of a TLS
  connection for the report;
- *a timer which goes on:* `tasks/TasksUtils.h:64`. Its comment says that a failure becomes a warning, and that the
  next run comes.

**Causes which are cut off.** 15 handlers throw an exception of their own. Nine of them do so without the one which
they caught:

| Place | Judgement |
|---|---|
| `core/detail/BoostJsonImpl.h:367`, `:449`, `core/detail/OSImplUNIX.h:1518` | **defect,** as above. CS-53, step 6, done 2027-01-02 |
| `core/detail/JsonSpiritImpl.h:685` | right: what the parser throws is no `std::exception` and cannot be chained. Its line, column and reason are in the error infos. That these are wrong for a stream is in the table above |
| `httpclient/OwnFailure.h:123` | right: this one cannot be copied, so its whole text goes on |
| `httpclient/SimpleHttp2Task.h:690` | right: it is made again without the server's text, which secure mode keeps out. Its code and its other infos go along |
| `httpclient/impersonation/BrowserProfiles.h:656`, `:660` | right: the message goes on, made printable. Chained it would come out again as the document has it, and the comment says so |
| `httpclient/impersonation/FidelityReport.h:433` | right: the message becomes a line of the report, which says what could not be read |

Two more stand in callbacks, those of the broker above.

**A failure which is told as a success.** The handler for a `ServerErrorException` in `chk4ServerErrors( )`
(`messaging/TcpBlockTransferServer.h:275`) writes the failure to the log and hands the client a number, if it has one.
Where there is none the client hears of a success: that its message was delivered, or that it is signed in (*tried*),
or, by the code, that its chunk was stored. No script shows it, since the handler asks for `std::current_exception( )`
and so looks like one which keeps the failure. The comment of a test had described it
(`Test_AsyncDataChunkStorageStatsUncodedException`). **Defect.** *Done 2027-01-01, CS-58:* the client hears of each
such failure. The code beside it is the failure's own where it has one. Otherwise it is `AuthorizationFailed` in
messaging (P38 of the plan), and none where the server is a storage's.

**Failures of which nobody hears.** Where two things fail and one failure goes on, the other one must be found
somewhere. And where a task goes away with its queue, somebody must have asked for its failure, unless the task has a
name and has written it to the log itself. At sixteen places that is not so, whatever the level of the log. The names
are those of the functions:

| Place | What is lost |
|---|---|
| `onReady( )` (`tasks/ExecutionQueueImpl.h:537`), `onOperationTaskReady( )` (`async/AsyncExecutorImpl.h:471`), and for the authorization task, since CS-54a, `continueWithTheNextTask( )` (`messaging/BrokerBackendProcessing.h`) | **defect:** the failure of a task whose continuation throws. And that of the continuation where the task has a name, or where the queue does not keep it |
| `clearQueue( )` (`tasks/ExecutionQueueImpl.h:830`) | **defect:** the failures of all ready tasks at which nobody has looked when the queue is flushed, cancelled or disposed. Every `scheduleAndExecuteInParallel( )` ends there, and so do a fan-out and the queues of the observers |
| `executeQueueAndCancelOnFailure( )` (`tasks/TasksUtils.h:224`) | **defect:** what fails once the rest has been cancelled |
| `onOperationCompleted( )` (`tasks/MultiOperationTask.h:415`) | **defect:** the failure of each operation behind the first one which has failed |
| `chk2WaitAllEvents2Flush( )` and `dispatchException( )` (`reactive/ObservableBase.h:1040`, `:1258`) | **defect:** the failure of an observer, or one which is dispatched, where the observable has one already or has ended |
| `continuationTask( )` of the HTTP server (`httpserver/HttpServer.h:749`, `:766`) and of the facade (`httpclient/SimpleHttp2Task.h:1080`) | **defect:** the failure of the processing, that of a response which cannot be sent, and that of the last try |
| `ForwardingBackendProcessingFactory.h:194` in `messaging/` | **defect:** of several endpoints which cannot be reached all failures but one |
| `stop( )` of `SimpleTimerT` (`tasks/TasksUtils.h:165`) | **defect:** that of the timer's own task, which stands still from then on. *Found by Astra's third review of the plan, 2027-01-01,* as the two below |
| `startAcceptor( )` (`tasks/TasksUtils.h:336`), `waitOnForwardingBackend( )` (`rest/BaseRestServerProcessingContext.h:613`) | **defect:** that of the task which waits for the signals. In the second one the server goes down with it, and does not say why |
| `scheduleIncomingRequest( )` of the REST server (`rest/BaseRestServerProcessingContext.h:547`) | **defect:** that of a request whose message cannot be read, and that of a reply which cannot be sent (*tried*). *Done 2027-01-01, CS-47:* the log has both, and the failure of a processing for which not even an answer can be made |

All but the last one: CS-54b, step 4, done 2027-01-02. These are right:
- *the tasks which have a name write their own failure to the log,* whole (`tasks/TaskBase.h:617-692`), unless they
  call it expected, as that of a cancel or of a peer which has gone. So nothing is lost where the connector of a
  transfer, of a proxy or of a server fails (`transfer/ChunksSendRecvBase.h:472`,
  `messaging/ProxyDataChunkStorageImpl.h:282`, `tasks/TcpBaseTasks.h:2195`);
- *a failure which another try follows is handled,* as the rules have it: `RetryableWrapperTaskT`
  (`tasks/TaskBase.h:2274`), a TLS handshake which is started over (`tasks/TcpBaseTasks.h:1599`), a request of the
  session which is sent again (`httpclient/ClientSession.h:2557`);
- `messaging/MessagingClientImpl.h:245`, `messaging/TcpBlockTransferClient.h:2024` and
  `messaging/ProxyBrokerBackendProcessingFactory.h:493` ask for the failure and keep it or log it;
- *the other queues which keep no task* (`OptionKeepNone`) have tasks with a name in them, or somebody who asks each
  task. They were gone through again on 2027-01-01. One of these leaves a failure out on purpose: the messaging client
  logs a broker which is out of reach once for each error, and not at each attempt
  (`messaging/MessagingClientImpl.h:283`).

**One exception which two threads hold.** Whoever writes a failure out, or adds to it, writes into the exception. So
each thread needs one of its own. `OwnFailure` makes such a copy, and three places go without: the two of
`reactive/InputConnector.h` in §1, and `notifyOnErrorNothrow( )` (`reactive/ObservableBase.h:882`), which hands the
same one to every observer. **Defect.** CS-54b, step 2, done 2027-01-02. *Found by the review of CS-54a,* which made it
matter: a fourth place, the messages which wait for a connection when it ends
(`messaging/TcpBlockTransferClient.h:1877`, `:1884`). Done 2027-01-02, by the same change-set.

**`throw;` outside a handler:** the two callbacks above. **`throw e;`:** one place,
`core/detail/JsonSpiritImpl.h:1083`, which is never reached. CS-53, step 7, done 2027-01-02: it is gone.

**Error codes which nobody looks at.** The library declares 43 variables for a code, and the rest of their block does
not read 16 of them. 96 functions are given one, and three do not look at it. The places with a code which is read, but
which means the same whatever it says, came from reading.

| Place | Judgement |
|---|---|
| The cancel of a socket, in `tasks/TaskBase.h:1050`, `:1097`, `tasks/TcpBaseTasks.h:372`, `httpclient/Http1ConnectionTask.h:2339` and `http2/Http2ConnectionTask.h:3976` | **defect:** a cancel which fails is hardly seen, and the task may wait for good. CS-51, done 2027-01-01 |
| `onIdleDeadline( )` of `httpclient/Http1ConnectionTask.h:2260`, `onTimer( )` of `http/SimpleHttpTask.h:397` | **defect:** a code which a timer does not have is taken for a cancel, or for an expiry. CS-50, done 2027-01-01 |
| `messaging/DataChunkStorageFilesystem.h:233` | **defect:** every code means "the chunk does not exist". CS-54a, step 3. Ahead of it the first look at `:198` has no code at all: it throws, and ends the server on Windows over a chunk which is just being deleted. **Defect.** The same step. Both: done 2027-01-02 |
| `core/NetUtils.h:167` | **defect:** every code means "unknown". CS-53, step 9, done 2027-01-02 |
| The cancel of a timer, nine times | right: it cannot fail in Boost 1.90, and nothing depends on it |
| `tasks/TcpBaseTasks.h:1471`, the close ahead of an attempt to connect | right: the handle is gone whatever it says, and the attempt opens a new one |
| `tasks/TcpSslBaseTasks.h:496`, the receive side on a forced shutdown | right: best effort, and the comment says so |
| `tasks/utils/Pinger.h:933`, the cancel of the receive | **defect:** the comment called it best effort, but without it the task waits for a packet which has nothing to do with it. CS-51, done 2027-01-01. *Found by its review* |
| `async/AsyncExecutorImpl.h:298`, and two members (`http2/Http2ConnectionTask.h:530`, `httpclient/HttpClientRequestTask.h:315`) | right: they are read, where the search does not look |
| A code which is thrown away with `( void )`: one place, `makeHidden( )` (`core/FsUtils.h:653`) | **defect:** a rename which has to be undone and cannot be. The directory has a name which nobody knows, and nothing says so. CS-53, step 12, done 2027-01-02 |
| The three functions: the constructors at `async/AsyncOperation.h:91` and `core/ErrorHandling.h:825`, and `isFileInUseError( )` for Linux (`core/detail/OSImplUNIX.h:3093`) | right: the two keep the code, and the third throws that it does not exist there |

**Failures which are an answer.** Seven handlers answer with a value and log nothing:
- `async/AsyncOperation.h:121` and `core/Uri.h:1063` are right. The first asks a held failure whether it is a cancel,
  and the second is `tryParse( )`, which says no to a text which is no URL and lets everything else out;
- `core/Utils.h:205` and the four of `reactive/InputConnector.h` (`:169`, `:175`, `:180`, `:218`) are in §1 or belong
  to those: CS-53, step 4, done 2027-01-02, and CS-54b, step 2, done 2027-01-02.

Two more have no handler. An answer of the authorization service which cannot be read is a refusal like any other, and
only the debug log says what it was (`security/AuthorizationServiceRest.h:244`, `:575`). Decided by the maintainer on
2027-01-01: it is logged at `error` (D11 of the plan). **Defect.** CS-54a, step 6, done 2027-01-02. And `tryUpdate( )`
of the authorization cache answers null when the authorization task has failed, for whatever reason
(`security/AuthorizationCacheImpl.h:254`). That is its contract, and stays. But nobody hears of the failure.
**Defect.** CS-54a, step 5, done 2027-01-02.

The other `try…` functions answer `false` for the one thing which they ask, and let the rest out.
`getServerErrorAsJson( )` and the two formatters make a document of a failure which the server has logged.

One code stands for every failure which has none: the broker tells its client `AuthorizationFailed`
(`messaging/BrokerBackendProcessing.h:526`, `messaging/BrokerDispatchingBackendProcessing.h:384`). That stays, decided
by the maintainer on 2027-01-01 (D10 of the plan). But nothing tells the operator what has failed. **Defect.** And a
failure which the broker's continuation throws itself (`messaging/BrokerBackendProcessing.h:586`, `:593`, and that of a
backend's own task at `messaging/BrokerDispatchingBackendProcessing.h:106`) does not even get this code: the client's
connection ends. **Defect.** Both: CS-54a, step 4, done 2027-01-02. At a third place the broker gives no code at all
(`messaging/BrokerDispatchingBackendProcessing.h:116`), and the block server then tells of a success (above).
**Defect.** *Done 2027-01-01, CS-58:* the server itself gives this code now where a failure has none.

**A failure which comes out as the wrong type:** `trySafeRemove( )` (`core/FsUtils.h:371`) answers with a code. But on
Windows it throws an `UnexpectedException` for a file which has just gone. The storage of chunks relies on the code.
**Defect.** CS-53, step 12, done 2027-01-02.

## 3. The programs

| Place | Function | Judgement |
|---|---|---|
| `src/local/apps/bl-tool/commands/HttpClient.h:497` | `causeOf( )` | right: looks into a held one. It looks for the innermost cause |
| `src/local/apps/bl-tool/commands/HttpClient.h:501` | `causeOf( )` | right: looks into a held one, a cause which is no `std::exception` |
| `src/local/apps/bl-tool/commands/HttpClient.h:837` | `runRequest( )` | right: keeps it |

The other ten handlers name one type each, and all are in the same file. One rethrows (`:833`). The nine others say to
the user what was wrong, and `throwToUser( )` chains the failure behind that. The programs have no `tryCatchLog( )`, no
cleanup which only warns, and no error code which is not looked at.

**A failure which nobody looks at:** whether standard output took the result of `bl-tool http request`
(`src/local/apps/bl-tool/commands/HttpRequest.h:261`) and of `bl-tool generate base64resource`
(`GenerateBase64Resource.h:266` there). **Defect.** CS-56, done 2027-01-02, with five commands more whose result goes
there by the log, and the report of `bl-tool httpclient request`.

## 4. The tests

Paths are relative to `src/utests/`, and those without a directory are in `src/utests/include/utests/baselib/`.

| Place | Function or case | Judgement |
|---|---|---|
| `Http1DriverTestUtils.h:773` | `run( )` | **defect:** keeps `e.what( )` alone. CS-55, step 2, done 2027-01-02 |
| `Http1DriverTestUtils.h:1113` | `taskFailureText( )` | right: looks into a held one |
| `Http1DriverTlsTestUtils.h:473` | `run( )` | **defect:** keeps `e.what( )` alone. CS-55, step 2, done 2027-01-02 |
| `Http2BlockedWriteTestUtils.h:352` | `run( )` | right: the end of the line, recorded whole |
| `Http2DirectedPeer.h:563` | `run( )` | right: the end of the line, recorded whole |
| `Http2DriverTestUtils.h:908` | `exceptionMessageOf( )` | right: looks into a held one |
| `Http2TestServer.h:1329` | `responseFor( )` | **defect:** keeps `e.what( )` alone. CS-55, step 2, done 2027-01-02 |
| `HttpClientRequestTaskTestUtils.h:869` | `messageOf( )` | right: looks into a held one |
| `MachineGlobalTestLock.h:200` | `acquireWithWatchdog( )` | right: keeps it |
| `RawFrameScriptPeer.h:569` | `run( )` | right: the end of the line, recorded whole |
| `SimpleHttp2TestUtils.h:157` | `messageOf( )` | right: looks into a held one |
| `TestAuthorizationCacheImplUtils.h:446` | `fullTests( )` | right: the text is what the case checks |
| `TestBlobTransferUtils.h:839` | `executeTheFilesPackagerAndTransmitterPipelineInternal( )` | right: keeps it |
| `TestBlobTransferUtils.h:1317` | `executeTheFilesPackagerAndTransmitterPipelineInternal( )` | right: undoes and rethrows |
| `TlsEndingPeer.h:523` | `run( )` | **defect:** keeps `e.what( )` alone. CS-55, step 2, done 2027-01-02 |
| `TlsWirePeer.h:657` | `serveConnection( )` | **defect:** keeps `e.what( )` alone. CS-55, step 2, done 2027-01-02 |
| `UtfMain.h:528` | `~DefaultUtfConfigT` | right: the end of the line, recorded whole |
| `utf_baselib/TestBaselibDefault.h:771` | `BaseLib_TestErrorCodeFromExceptionPtr` | right: keeps it |
| `utf_baselib/TestBaselibDefault.h:784` | `BaseLib_TestErrorCodeFromExceptionPtr` | right: keeps it |
| `utf_baselib/TestBaselibDefault.h:796` | `BaseLib_TestErrorCodeFromExceptionPtr` | right: keeps it |
| `utf_baselib/TestBaselibDefault.h:5921` | `FsUtils_TestCopyErrorCodeOverload` | **defect:** takes any exception for the one which is expected, or does not say which came. CS-55, step 4, done 2027-01-02 |
| `utf_baselib/TestBaselibDefault.h:5935` | `FsUtils_TestCopyErrorCodeOverload` | **defect:** takes any exception for the one which is expected, or does not say which came. CS-55, step 4, done 2027-01-02 |
| `utf_baselib/TestBaselibDefault3.h:464` | `BaseLib_TestUserFriendlyExceptionMacros` | right: looks into a held one |
| `utf_baselib/TestBaselibDefault3.h:493` | `BaseLib_TestNestedExceptionDiagnostics` | right: keeps it |
| `utf_baselib/TestBaselibDefault3.h:510` | `BaseLib_TestNestedExceptionDiagnostics` | right: keeps it |
| `utf_baselib/TestBaselibDefault5.h:533` | `BaseLib_NamedMutexRobustnessTests` | **defect:** takes any exception for the one which is expected, or does not say which came. CS-55, step 4, done 2027-01-02 |
| `utf_baselib/TestBaselibDefault5.h:702` | `BaseLib_MachineGlobalTestLockExcludesConcurrentAcquirerTests` | **defect:** takes any exception for the one which is expected, or does not say which came. CS-55, step 4, done 2027-01-02 |
| `utf_baselib/TestBaselibDefault5.h:2337` | `BaseLib_OSChildStdinEpipeTests` | **defect:** takes any exception for the one which is expected, or does not say which came. CS-55, step 4, done 2027-01-02 |
| `utf_baselib/TestBaselibDefault9.h:268` | `BaseLib_OSUserLookupTests` | **defect:** takes any exception for the one which is expected, or does not say which came. CS-55, step 4, done 2027-01-02 |
| `utf_baselib/TestObjModel.h:811` | `ObjModel_LoaderResetTests` | **defect:** takes any exception for the one which is expected, or does not say which came. CS-55, step 4, done 2027-01-02 |
| `utf_baselib_async/TestAsyncCB.h:419` | `executePerfTests( )` | right: looks into a held one |
| `utf_baselib_async/TestAsyncCB.h:471` | `executePerfTests( )` | right: undoes and rethrows |
| `utf_baselib_async/TestAsyncCB.h:497` | `executePerfTests( )` | right: undoes and rethrows |
| `utf_baselib_async/TestAsyncCB.h:1570` | `AsyncOperation_ResultSemanticsTests` | right: keeps it |
| `utf_baselib_async/TestAsyncCB.h:1584` | `AsyncOperation_ResultSemanticsTests` | right: keeps it |
| `utf_baselib_async/TestAsyncCB.h:1597` | `AsyncOperation_ResultSemanticsTests` | right: keeps it |
| `utf_baselib_async/TestAsyncV2.h:501` | `executePerfTests( )` | right: looks into a held one |
| `utf_baselib_async/TestAsyncV2.h:553` | `executePerfTests( )` | right: undoes and rethrows |
| `utf_baselib_async/TestAsyncV2.h:579` | `executePerfTests( )` | right: undoes and rethrows |
| `utf_baselib_cmdline/TestCmdLineEhUtils.h:169` | `CmdLineEhUtils_ProcessExceptionWritesPrivateDumpFile` | right: the end of the line: it is given to the function under test |
| `utf_baselib_cmdline/TestCmdLineEhUtils.h:227` | `CmdLineEhUtils_ProcessExceptionWritesPrivateDumpFile` | right: the end of the line: it is given to the function under test |
| `utf_baselib_cmdline/TestCmdLineEhUtils.h:322` | `CmdLineEhUtils_ProcessExceptionWritesPrivateDumpFile` | right: the end of the line: it is given to the function under test |
| `utf_baselib_data/TestServerErrorHelpers.h:206` | `ErrorToJsonTests` | right: looks into a held one |
| `utf_baselib_data/TestServerErrorHelpers.h:506` | `ErrorToJsonExceptionTypeMappingTests` | right: keeps it |
| `utf_baselib_data/TestServerErrorHelpers.h:638` | `ErrorToJsonExceptionTypeMappingTests` | right: keeps it |
| `utf_baselib_data/TestServerErrorHelpers.h:1204` | `ServerErrorHelpersTests` | right: keeps it |
| `utf_baselib_data/TestServerErrorHelpers.h:1599` | `ServerErrorHelpersExceptionCallbackTests` | right: keeps it |
| `utf_baselib_h2client/TestClientConnectionTaskBase.h:732` | `chkTaskSucceeded( )` | right: looks into a held one |
| `utf_baselib_h2client/TestClientConnectionTaskBase.h:752` | `exceptionMessageOf( )` | right: looks into a held one |
| `utf_baselib_h2client/TestClientConnectionTaskBase.h:803` | `chainNamesTheConnectDeadline( )` | right: looks into a held one |
| `utf_baselib_h2client/TestClientConnectionTaskBase.h:809` | `chainNamesTheConnectDeadline( )` | **defect:** answers "no" to everything it does not know, without a word. CS-55, step 3, done 2027-01-02 |
| `utf_baselib_h2client/TestTcpStrandedStreams.h:947` | `chkTaskSucceeded( )` | right: looks into a held one |
| `utf_baselib_h2client/TestTcpStrandedStreams.h:975` | `exceptionCodeOf( )` | right: looks into a held one. Since CS-55 it says what the failure is, where that is another one |
| `utf_baselib_h2client10/TestHttpClientLostCancel.h:274` | `chainHasMessage( )` | right: looks into a held one |
| `utf_baselib_h2client10/TestHttpClientLostCancel.h:291` | `chainHasMessage( )` | **defect:** answers "no" to everything it does not know, without a word. CS-55, step 3, done 2027-01-02 |
| `utf_baselib_h2client14/TestSimpleHttp2SslTask.h:447` | `SimpleHttp2_SslStatusTests` | **defect:** answers "no" to everything it does not know, without a word. CS-55, step 3, done 2027-01-02 |
| `utf_baselib_h2client14/TestSimpleHttp2SslTask.h:709` | `SimpleHttp2_SslCancelTests` | right: looks into a held one. Since CS-55 it says what the failure is, where that is another one |
| `utf_baselib_h2client15/TestSimpleHttp2Task.h:438` | `SimpleHttp2_TruncatedBodyTests` | right: looks into a held one |
| `utf_baselib_h2client19/TestHttp2FailureCauses.h:117` | `textOf( )` | right: looks into a held one |
| `utf_baselib_h2client19/TestHttp2FailureCauses.h:150` | `chkApart( )` | right: looks into a held one |
| `utf_baselib_h2client4/TestConnectionPool.h:1204` | `errorCodeOf( )` | right: looks into a held one |
| `utf_baselib_h2client4/TestConnectionPool.h:1213` | `errorCodeOf( )` | **defect:** answers "no" to everything it does not know, without a word. CS-55, step 3, done 2027-01-02 |
| `utf_baselib_h2client4/TestConnectionPool.h:1233` | `isTimeoutException( )` | **defect:** answers "no" to everything it does not know, without a word. CS-55, step 3, done 2027-01-02 |
| `utf_baselib_h2client4/TestConnectionPoolRequestTask.h:129` | `submit( )` | right: undoes and rethrows |
| `utf_baselib_h2client4/TestConnectionPoolRequestTask.h:241` | `failureOf( )` | right: looks into a held one |
| `utf_baselib_h2client4/TestConnectionPoolRetiredEntry.h:485` | `H2Pool_ANeverUsableEntryRetiredByAnUnusableReleaseIsChargedTests` | right: looks into a held one |
| `utf_baselib_h2client6/TestHttp2DriverWritePeerClose.h:544` | `run( )` | **defect:** keeps `e.what( )` alone. CS-55, step 2, done 2027-01-02 |
| `utf_baselib_h2client7/TestHttp2DriverAccounting.h:374` | `H2Driver_AnInitiatorWhichThrowsLeavesNoPhantomOperationTests` | **defect:** takes any exception for the one which is expected, or does not say which came. CS-55, step 4, done 2027-01-02 |
| `utf_baselib_http/TestClientHttpTasks.h:309` | `Client_SimpleHttpTests` | right: looks into a held one |
| `utf_baselib_http/TestClientHttpTasks.h:939` | `Client_SimpleHttpContentLengthValidationTests` | right: looks into a held one |
| `utf_baselib_http/TestClientHttpTasks.h:1790` | `Client_SimpleHttpSecureModeRedactionTests` | right: looks into a held one |
| `utf_baselib_http/TestTlsHandshakeVerification.h:263` | `attemptConnection( )` | right: looks into a held one |
| `utf_baselib_http2/TestTlsHandshakeRetryClassifier.h:139` | `handshakeFailure( )` | right: keeps it |
| `utf_baselib_http3/TestSimpleHttpHandshakeDeadline.h:664` | `runToTheEnd( )` | right: looks into a held one |
| `utf_baselib_httpclient/TestHttpClientRequestTaskOutstandingCap.h:82` | `isBufferTooSmall( )` | **defect:** answers "no" to everything it does not know, without a word. CS-55, step 3, done 2027-01-02 |
| `utf_baselib_httpclient11/TestRequestFields.h:307` | `submitAndRecord( )` | right: the text is what the case compares |
| `utf_baselib_httpclient15/TestOwnFailure.h:41` | `nestedOf( )` | right: looks into a held one |
| `utf_baselib_httpclient2/TestTcpTunnelStage.h:326` | `run( )` | right: the end of the line, recorded whole |
| `utf_baselib_httpclient2/TestTcpTunnelStage.h:753` | `exceptionMessageOf( )` | right: looks into a held one |
| `utf_baselib_httpclient2/TestTcpTunnelStage.h:777` | `messageOfThrown( )` | right: the text is what the case compares |
| `utf_baselib_httpclient4/TestClientSession.h:202` | `isTimeoutException( )` | **defect:** answers "no" to everything it does not know, without a word. CS-55, step 3, done 2027-01-02 |
| `utf_baselib_httpclient6/TestClientSessionCancel.h:272` | `messageOf( )` | right: looks into a held one |
| `utf_baselib_httpclient6/TestClientSessionCancel.h:302` | `isExpectedOperationAborted( )` | right: looks into a held one |
| `utf_baselib_httpclient6/TestClientSessionCancel.h:313` | `isExpectedOperationAborted( )` | **defect:** answers "no" to everything it does not know, without a word. CS-55, step 3, done 2027-01-02 |
| `utf_baselib_httpclient6/TestClientSessionIdle.h:216` | `run( )` | **defect:** keeps `e.what( )` alone. CS-55, step 2, done 2027-01-02 |
| `utf_baselib_httpclient9/TestClientSessionEstablishmentFailure.h:147` | `nestedCauseOf( )` | right: looks into a held one |
| `utf_baselib_httpclient9/TestClientSessionEstablishmentFailure.h:156` | `nestedCauseOf( )` | **defect:** answers "no" to everything it does not know, without a word. CS-55, step 3, done 2027-01-02 |
| `utf_baselib_httpclient9/TestClientSessionEstablishmentFailure.h:183` | `chainNamesThePort( )` | right: looks into a held one |
| `utf_baselib_httpclient9/TestClientSessionEstablishmentFailure.h:192` | `chainNamesThePort( )` | **defect:** answers "no" to everything it does not know, without a word. CS-55, step 3, done 2027-01-02 |
| `utf_baselib_httpclient9/TestClientSessionEstablishmentFailure.h:226` | `chainNamesTheEstablishmentTimeout( )` | **defect:** answers "no" to everything it does not know, without a word. CS-55, step 3, done 2027-01-02 |
| `utf_baselib_httpclient9/TestClientSessionOutstandingCap.h:71` | `isBufferTooSmall( )` | **defect:** answers "no" to everything it does not know, without a word. CS-55, step 3, done 2027-01-02 |
| `utf_baselib_io/TestIO.h:1315` | `simpleConnectAndTransmitDataTest( )` | right: undoes and rethrows |
| `utf_baselib_io/TestIO.h:1557` | `runClientPerfTest( )` | right: undoes and rethrows |
| `utf_baselib_io/TestIO.h:1775`, in `utf_baselib_io2` since CS-60 | `recordBlockCallback( )` | right: looks into a held one |
| `utf_baselib_io/TestIO.h:1781`, in `utf_baselib_io2` since CS-60 | `recordBlockCallback( )` | right: looks into a held one |
| `utf_baselib_io/TestIO.h:2444`, in `utf_baselib_io2` since CS-60 | `simpleConnectAndTransmitDataOutgoingTest( )` | right: undoes and rethrows |
| `utf_baselib_io2/TestIO2.h:536` | `IO_MessagingBackendProcessingHelpers` | right: keeps it |
| `utf_baselib_io2/TestIO2.h:711` | `IO_MessagingBackendProcessingHelpers` | right: looks into a held one |
| `utf_baselib_io2/TestIO2.h:1267` | `IO_ConnectorFailureEndpointErrorInfoTests` | right: looks into a held one |
| `utf_baselib_messaging/TestMessagingDefault.h:1622` | `BrokerErrorCodesTests` | right: keeps it |
| `utf_baselib_messaging/TestMessagingDefault.h:3583` | `ForwardingBackendConnectFailureTests` | right: looks into a held one |
| `utf_baselib_messaging2/TestServerMonitoring.h:116` | `asyncDataChunkStorageTest( )` | right: hands it to a callback of the case |
| `utf_baselib_rest/TestRestDefault.h:52` | `RestUtils_HttpStatusMappingTests` | right: looks into a held one |
| `utf_baselib_rest/TestRestDefault.h:1905` | `RestServiceSslGatewayInboundFilterTests` | **defect:** takes any exception for the one which is expected, or does not say which came. CS-55, step 4, done 2027-01-02 |
| `utf_baselib_rest/TestRestDefault.h:2137` | `RestServiceSslGatewayGraphQLErrorRenderingTests` | **defect:** takes any exception for the one which is expected, or does not say which came. CS-55, step 4, done 2027-01-02 |
| `utf_baselib_rest/TestRestDefault2.h:1003` | `RestServiceGatewayShutsDownWhenBackendDisconnectedTests` | right: keeps it |
| `utf_baselib_rest2/TestRestServerReplies.h:525`, in `utf_baselib_rest3` since CS-47 | `RestServer_TheStatusSaysWhoseFaultItIsTests` | right: keeps it |
| `utf_baselib_tasks/TestTasks.h:724` | `completeNext( )` | right: keeps it |
| `utf_baselib_tasks/TestTasks.h:878` | `onEvent( )` | right: keeps it |
| `utf_baselib_tasks/TestTasks.h:3143` | `runReactiveTest( )` | **defect:** takes any exception for the one which is expected, or does not say which came. CS-55, step 4, done 2027-01-02 |
| `utf_baselib_tasks/TestTasks.h:5382` | `pingerAutoTests( )` | right: looks into a held one |
| `utf_baselib_tasks/TestTasks2.h:172` | `Tasks_ReactiveFanoutFailBeforeFirstIterationTests` | right: keeps it |
| `utf_baselib_tasks/TestTasks3.h:65` | `makeOperationAbortedExceptionPtr( )` | right: keeps it |
| `utf_baselib_tasks/TestTasks5.h:1453` | `Tasks_ReactiveInputConnectorTests` | right: keeps it |
| `utf_baselib_tasks/TestTasks5.h:1485` | `Tasks_ReactiveInputConnectorTests` | right: keeps it |
| `utf_baselib_tasks/TestTasks5.h:1524` | `Tasks_ReactiveInputConnectorTests` | right: looks into a held one |
| `utf_baselib_tasks/TestTasks5.h:1533` | `Tasks_ReactiveInputConnectorTests` | right: looks into a held one |
| `utf_baselib_tasks/TestTasks5.h:1602` | `Tasks_ReactiveInputConnectorTests` | right: keeps it |
| `utf_baselib_tasks/TestTasks5.h:1634` | `Tasks_ReactiveInputConnectorTests` | right: keeps it |
| `utf_baselib_tasks/TestTasks5.h:1650` | `Tasks_ReactiveInputConnectorTests` | right: keeps it |
| `utf_baselib_tasks/TestTasks5.h:1682` | `Tasks_ReactiveInputConnectorTests` | right: looks into a held one |
| `utf_baselib_tasks/TestTasks5.h:1709` | `Tasks_ReactiveInputConnectorTests` | right: looks into a held one |
| `utf_baselib_tasks/TestTasks5.h:1718` | `Tasks_ReactiveInputConnectorTests` | right: looks into a held one |
| `utf_baselib_tasks/TestTasks5.h:1750` | `Tasks_ReactiveInputConnectorTests` | right: keeps it |
| `utf_baselib_tasks/TestTasks5.h:1774` | `Tasks_ReactiveInputConnectorTests` | right: looks into a held one |
| `utf_baselib_tasks/TestTasks5.h:1809` | `Tasks_ReactiveInputConnectorTests` | right: keeps it |
| `utf_baselib_tasks/TestTasks5.h:1848` | `Tasks_ReactiveInputConnectorTests` | right: keeps it |
| `utf_baselib_tasks/TestTasks5.h:1877` | `Tasks_ReactiveInputConnectorTests` | right: looks into a held one |
| `utf_baselib_tasks2/TestTcpPreHandshakeStage.h:577` | `exceptionMessageOf( )` | right: looks into a held one |
| `utf_baselib_tasks2/TestTcpPreHandshakeStage.h:606` | `exceptionCodeOf( )` | right: looks into a held one. Since CS-55 it says what the failure is, where that is another one |

**The narrower handlers.** 194 of them neither rethrow nor keep what they caught, and were not read one by one. Such a
handler names the type which its case expects, and any other failure fails the case by itself.

**The other searches,** whose hits were read:
- No handler makes an exception of its own out of another one. The seven which the script shows only check what they
  caught.
- Nine answer and log nothing. Eight are in the helpers which CS-55, step 3, has changed (2027-01-02). The ninth,
  `utf_baselib_utils/TestSimpleHttpResponseRules.h:119`, names the one type which the conversion there throws.
- Of the nine calls of `tryCatchLog( )`, eight are in the case on that function. Behind the ninth,
  `TestAuthorizationCacheImplUtils.h:396`, the case asks for the type and the text of the same failure.
- 81 cleanups only warn. Nearly all of them end a session or a peer. A warning fails the test case, so none is lost.
- Of 216 variables for an error code 71 are not read by the rest of their block. 13 are members. 42 belong to a close,
  a shutdown or a cancel with which a peer or a probe ends. Eleven are for the thirteen cancels which hold a bound, and
  only they end a wait. **Defect.** CS-55, step 8, which names them, done 2027-01-02. This record had three of them
  first, and took the ten others for a teardown, until Astra's third review of the plan found them. The five others are
  right: three writes of a peer, which fail where the client has gone, and the case looks at what the client got
  (`Http1DriverTestUtils.h:656`, `Http1DriverTlsTestUtils.h:319`, `TlsWirePeer.h:561`); a read whose count is checked
  (`utf_baselib_httpclient6/TestClientSessionIdle.h:146`); and an option which is put back
  (`utf_baselib_http/TestHttpServer.h:1990`). Of 20 functions which are given a code one does not look at it, and the
  case does not ask for it (`utf_baselib_tasks3/TestTlsShutdownEndings.h:912`).
- `pump( )` of the small HTTP/2 peer (`utf_baselib_h2core/TestHttp2TestPeer.h:214`) reads the code, and answers the
  same "no" to every one. **Defect.** CS-55, step 3, done 2027-01-02.

## 5. Which type a failure has

*Added 2027-01-02 with CS-59, for ISSUE-4.* The question is whether the type says whose failure it is (P41 of the plan).
A script listed the places in the library which throw an exception or make one: 1230, of which 290 are in the HTTP code.
It knows the macros, the factories such as `createException( )`, and `std::make_exception_ptr( )`. Those which only
check a code of the operating system or of OpenSSL have their type from the macro, and that is right. Of the others each
was looked at with its text, and with its code where the text left a doubt. The programs (`src/local` and `src/apps`)
have 28 such places. All but a few tell the user that his own input is wrong, as a `UserMessageException`.

**What had the wrong type,** all of it corrected by CS-59:

| Place | It was | It is | Why |
|---|---|---|---|
| `httpclient/Http1ConnectionTask.h:1231`, `:1305` | `UnexpectedException` | `HttpException` | the server sends what it may not |
| `http/SimpleHttpTask.h:231`, `:1141` | `UnexpectedException` | `HttpException` | the same: a response which cannot be read, or ends too early |
| `http/SimpleHttpTask.h:179`, `httpclient/SimpleHttp2Task.h:304` | `UnexpectedException` | `BufferTooSmallException` | the response is larger than the caller allows, for which the session has this type |
| `tasks/TcpTunnelStage.h:804`, `:831`, `:893` | `InvalidDataFormatException` | `HttpException` | a proxy's answer to `CONNECT`. The old type stands for bad input, and the REST server answers a 400 to it |
| `tasks/TcpTunnelStage.h:1301`, `:1355` | `InvalidDataFormatException` | `ServerErrorException` | the same for SOCKS5, whose refusal has that type |
| `tasks/TcpTunnelStage.h:742`, `:789`, `:1158`, `:1946` | `InvalidDataFormatException` | `UnexpectedException` | checks on our own code |
| `messaging/ForwardingBackendProcessingFactory.h:203`, `:313` | `UnexpectedException` | `ServerNoConnectionException` | no broker can be reached |
| `tasks/utils/Pinger.h:379` | `UnexpectedException` | `ExternalCommandException` | the host does not answer, or `ping` has failed |
| `runRequest( )` of `bl-tool` (`src/local/apps/bl-tool/commands/HttpClient.h:839`) | `UnexpectedException` | `HttpException` | the request which the user has asked for has failed |
| `http2/Session.h:676-711`, `:1464`, `:1564`, `:3071-3095`, `http2/FlowControlWindow.h:519` | `UnexpectedException` | `ArgumentException` | the caller's HTTP/2 profile, as with a header profile |
| `tasks/AsioSslStreamWrapper.h:920`, `:938`, `crypto/CryptoBase.h:1057`, `:1072`, `tasks/TcpSslStrandedStreams.h:168` | `UnexpectedException` | `ArgumentException` | the caller's ALPN list, and its two contexts |

Three places gave a request the code of a cancel, `operation_aborted`, where nobody had cancelled it: one in the
HTTP/1.1 driver and two in the HTTP/2 driver (`Http1ConnectionTask.h:714`, `Http2ConnectionTask.h:1571`, `:4070`).
Callers know their own cancel by that code. They give `connection_aborted` now, or the code of the connection's own
failure. A fourth place passed such a code on: a request which waits in the pool got the failure of its connection as it
was, also where a deadline had cancelled that one. It gets a `TimeoutException` now, with that failure behind it
(`httpclient/ConnectionPool.h`, `taskFailure( )`).

The script does not show a place which gets the type as an argument, or has it as a variable. There are 37
(`logs/reviewer/cs61/out/types-as-arguments-71bcb70.txt`), and one was wrong: the last branch of
`createExceptionFromObject( )` (`data/eh/ServerErrorHelpers.h:550`), by which a client makes the exception again of
which its server has told it. The two types of HTTP/2 came out as an `UnexpectedException`. *Found by the review of
CS-57. Done 2027-01-02, CS-61.* Every type which `core/ErrorHandling.h` declares has its branch there now. No test shows
one which is declared without a branch: the case on these types counts its own rows, and was green without the two.

The lines are those of `dac9983`. The branch `hotfixes` had corrected five places of the first kind before: three in
`httpclient/ConnectionPool.h` and two in `httpclient/HttpClientRequestTask.h`.

**What stays, although another type would fit:**

- *A cancel in the new HTTP client* is an `UnexpectedException` with the code `operation_aborted`. The code says what it
  is, and the design has it so.
- *Misuse:* a task which is run twice, a pool, a queue or a backend which was disposed, a sink which does not take what
  it has asked for, an engine which is fed in the wrong order.
- *What a backend hands to a response* (`httpserver/Response.h:105`, `:200-218`, `:282`). An `ArgumentException` would
  make a 400 of it in the REST server, and the client is not at fault.
- *A broken message* in the block transfer (`messaging/TcpBlockTransferClient.h`, `TcpBlockTransferServer.h`,
  `TcpBlockTransferCommon.h`) and in a conversation (`messaging/asyncrpc/ConversationProcessingBaseImpl.h`), and a chunk
  which is damaged or missing (`transfer/FilesUnpackagerUnit.h`). Both ends are this library. So it is a defect of one
  of them, or a damaged store, and it does not help to try again.
- *A wrong argument* which `BL_CHK( )` refuses, and a file, a directory, a registry value, a time zone or a manifest
  which is missing or cannot be read, in the code which is older than the devenv7 work (P42). A user may see most of
  these texts as they are.
- *Headers which cannot be sent* (`http/HeaderList.h`, `httpclient/Http1Codec.h`) are an `InvalidDataFormatException`,
  as ever. That is the caller's input, and nothing of a server's has this type in the HTTP clients any more. A decoder
  for coded content, which a program brings along, throws an `HttpException` for a body which was cut short: so says
  the contract since CS-59 (`httpclient/ContentDecoder.h:138`).
- *An answer of the authorization service which cannot be read* is a `SecurityException`. It has its line in the log
  since CS-54a (D11).
- *A broker which is not connected* (`messaging/MessagingUtils.h:716`, `MessagingClientImpl.h:571`,
  `TcpBlockTransferClient.h:1922`) is a `NotSupportedException`. Callers know it by the error uuid which goes with it,
  `ErrorUuidNotConnectedToBroker( )`, and the code is older (P42).
- *A server which chooses no ALPN protocol, or one which this build does not speak*
  (`httpclient/ClientConnectionTaskBase.h:300`, `ClientTypes.h:168`) is a `NotSupportedException`: what the connection
  was opened for cannot be had there, and another try does not change that.
- *A body which decodes to more than the limits allow* (`httpclient/ContentDecoder.h:373`, `:397`) is a
  `SecurityException`, since these limits stand against a compression bomb.
- *A client of the block server whose connection breaks in the middle of a command*
  (`messaging/TcpBlockTransferServer.h:564`) is an `UnexpectedException`, although the network has failed. Only the task
  of that connection has it, and with it the log. With the code of the close it would count as expected, and the log
  would not have it any more.
- *Checks whose text speaks of the network, and which it never reaches:* the other calls of `chkPartialDataTransfer( )`
  (`messaging/TcpBlockTransferCommon.h:340`), and `ensureChannelIsOpen( )` (`tasks/TcpBaseTasks.h:696`,
  `TcpSslBaseTasks.h:235`), which is about a socket that this side has closed.

## 6. After the plan

*Added 2027-01-02 with CS-57.* The scripts were run again on `71bcb70`, behind CS-60. The lines here are those of that
commit. CS-61, which came later, adds no handler.

| Code | Handlers | Broad | Broad at `7443a33` |
|---|---|---|---|
| The library | 177 | 88 | 85 |
| The programs | 13 | 3 | 3 |
| The tests | 350 | 119 | 130 |

**The library.** 13 of the broad handlers are gone, and 16 are new. The others are the ones of §1, a few of them in
another file. All of the new ones are right:

| Place | Function | Judgement |
|---|---|---|
| `core/ErrorHandling.h:595` | `nestedExceptionFromExceptionPtr( )` | looks into a held one |
| `core/detail/DiagnosticInformation.h:113`, `:155` | `writeNestedExceptions( )`, `diagnostic_information( )` | look into a held one, which is no `std::exception`, and say so |
| `core/detail/DiagnosticInformation.h:177`, `:198` | `unrecoverableErrorText( )`, both | the end of the line. The process ends, its first line is written already, and the details cannot be had, for want of memory as a rule |
| `httpclient/ClientSession.h:2621` | `scheduleNothrow( )` | keeps it |
| `httpclient/SimpleHttp2Task.h:1129` | `continuationTask( )` | keeps it |
| `jni/JavaBridge.h:339` | `javaCallback( )` | the end of the line. Java gets it as an exception |
| `messaging/BrokerBackendProcessing.h:603` | `checkSender( )` | logs it where the authorization cache itself has failed, and rethrows it |
| `messaging/BrokerBackendProcessing.h:700`, `:731`, `:755` | `isOutageOfTheService( )`, `isTimeoutBehind( )`, `chkToLogOutageOfTheService( )` | look into a held one |
| `messaging/BrokerBackendProcessing.h:794` | `continueWithTheNextTask( )` | keeps it |
| `messaging/ProxyDataChunkStorageImpl.h:566`, `messaging/asyncrpc/ConversationProcessingBaseImpl.h:779` | `executeCommand( )`, `onProcessing( )` | log it and rethrow it. They were calls of `tryCatchLog( )` |
| `security/AuthorizationCacheImpl.h:267` | `tryGetRefreshedPrincipal( )` | looks into a held one, and logs it whole |

**The other searches in the library**

| Search | `7443a33` | Now | What is new |
|---|---|---|---|
| Handlers of one type which neither rethrow nor keep what they caught | 41 | 41 | seven are gone and seven new, all right. `core/FsUtils.h:395` and `:479` name "no such file" and hand every other code on. `tasks/TaskBase.h:565` takes a cancel which the system refuses, and logs it at `error` (D5). `reactive/ObservableBase.h:518` logs the whole failure of an observer which has gone. The three of the broker (`messaging/BrokerBackendProcessing.h:682`, `:686`, `:727`) look into a held one |
| Handlers which throw an exception of their own without the cause | 9 | 6 | none. The script also counts `tasks/TaskBase.h:565`, which throws nothing |
| Handlers which answer and say nothing | 7 | 7 | the two of `unrecoverableErrorText( )`, and the three of the broker |
| `throw <name>;` | 1 | 0 | |
| Calls of `tryCatchLog( )` | 16 | 9 | none |
| Cleanup which only warns | 13 | 14 | `core/detail/OSImplWindows.h:3181`, for the old priority which cannot be restored. It was an empty handler |
| Variables for an error code which the rest of their block does not read | 16 of 43 | 16 of 44 | two are gone and two new, both right. `core/FsUtils.h:382` asks for the type of a path, and what it may not see comes out of the call behind it. `tasks/TcpBaseTasks.h:1371` closes an acceptor whose cancel was refused, and the handle is gone whatever the code says (P27 of the plan) |
| Functions which are given a code and do not look at it | 3 of 96 | 3 of 99 | none |
| Queues which keep no task | 15 | 15 | none |

**Which type a failure has.** The script of §5 was run again too, on the commit of CS-59, `4e8a5c1`, and on `71bcb70`
(`logs/reviewer/cs57/out/throws-*.txt`). Seven of the places which make an exception are new since then, and each has
the type which P41 of the plan asks for: a `SystemException` (`core/detail/OSImplWindows.h:1279`,
`messaging/DataChunkStorageFilesystem.h:222`), an `ArgumentException`
(`httpclient/impersonation/FidelityReport.h:1811`), a `ServerErrorException` with a code
(`messaging/BrokerBackendProcessing.h:351`, `:564`), an `ExternalCommandException` (`tasks/utils/Pinger.h:331`) and a
`UserMessageException` (`src/local/apps/bl-tool/commands/StandardOutput.h:43`).

**The programs.** Nothing new. The handler of `runRequest( )` makes another type of exception than before, with the
cause as before.

**The tests.** 19 of the broad handlers are gone, and eight are new. All are right:

| Place | Function or case | Judgement |
|---|---|---|
| `DeadlineTestUtils.h:55` | `deadlineTextOf( )` | looks into a held one. What it does not know goes to the log of the test, whole |
| `FailureTestUtils.h:71` | `isFailureOf( )` | the same |
| `utf_baselib_cmdline/TestCmdLineEhUtils.h:347` | `CmdLineEhUtils_ProcessExceptionWritesPrivateDumpFile` | the end of the line: it is given to the function under test |
| `utf_baselib_h2client15/TestSimpleHttp2RefusedHost.h:138` | `urlInTheFailure( )` | looks into a held one |
| `utf_baselib_httpclient16/TestHttp1DriverFailureCauses.h:101` | `chkIsNoDefect( )` | looks into a held one |
| `utf_baselib_messaging2/TestBlockServerFailures.h:193` | `answerOf( )` | the text is what the case compares |
| `utf_baselib_rest2/TestRestBridgeFailures.h:111` | `failureOf( )` | the text is what the case compares |
| `utf_baselib_tasks5/TestBrokerOwnFailures.h:295` | `toldOf( )` | looks into a held one |

Of 207 variables for an error code 61 are not read by the rest of their block, where it was 71 of 216. Those of the
cancels which hold a bound are gone, and one is new, a member which the case reads. Of 22 functions which are given a
code one does not look at it, the same as before. The other searches gave nothing new: six handlers throw an exception
of their own without the cause, and each only checks what it has caught. Seven answer and say nothing. Six of these look
for something in a failure which the function writes to the log of the test when it finds nothing, and the seventh names
the one type which a conversion throws. One case throws a number, to have an exception of which nothing can be asked
(`utf_baselib/TestBaselibDefault3.h:645`).
