# BCB-41 — Functional test evidence and remaining verification

Evidence reviewed on 20 December 2026. Source: original Computer Networks report, `BnChatBotCNProject2K26.docx`, especially Appendix D. Existing observations are historical and do not establish a new run on the current Windows build. The report distinguishes illustrative examples from recorded logs. The adapted Linux harness is not equivalent to the native Windows application running across a LAN.

Current integration baseline: `894e356e1125712b7fb68460d0d529a449e7c051`.
- [Windows build and smoke workflow](https://github.com/syedirfanhaider195-cell/Bn-Chat-Bot-V2/actions/runs/50655787601)
- [UML validation workflow](https://github.com/syedirfanhaider195-cell/Bn-Chat-Bot-V2/actions/runs/50655787558)

## Traceability and test cases

| Case / story | Procedure and expected result | Historical evidence | Current native result |
|---|---|---|---|
| FT-01 / BCB-20 | Start discovery (29), list peers (4), stop outgoing discovery (30), confirm inbound HELLO still works and direct handshake (31) succeeds. | Earlier Windows discovery/departure/rediscovery; Fig. 41. Four-peer examples illustrative. | Not yet recorded |
| FT-02 / BCB-21 | Send a distinctive group message and a private message; compare receiver histories and confirm non-target peers do not receive the private message. | Figs. 28–30 illustrate behavior; group report describes testing but no independent current trace. | Not yet recorded |
| FT-03 / BCB-22 | Enable documented simulated loss and XOR FEC; send ordered numbered messages, compare received sequence and counters. Record permanent loss limitations. | Fig. 31 illustrative; no measured sequence/loss trace. | Not yet recorded |
| FT-04 / BCB-23 | Publish a nonempty test file below 256 MiB, list it, download from available chunk locations and compare reconstructed hash. | Fig. 37: earlier Windows transfer 114/201 chunks (56.72%), one contributing remote source; controlled adapted Linux test 256/256. | Not yet recorded |
| FT-05 / BCB-24 | Publish a uniquely named file; search its filename and a nonexistent filename using DHT. Expect present/absent results. | Fig. 40 illustrative. | Not yet recorded |
| FT-06 / BCB-25 | With sufficient peers, inspect replica counts (32), resume placement (33), confirm two active copies and remove a source during download while all chunks have surviving copies. Verify completion. | Fig. 41: earlier Windows coverage 0/201 to 201/201. Figs. 42–43: adapted Linux loopback failover test. | Not yet recorded |
| FT-07 / BCB-26 | Verify reconstructed SHA-256 against published hash, then deliberately alter a test copy and verify mismatch handling. | Controlled Linux reconstruction matched SHA-256; Fig. 38 illustrative. | Not yet recorded |

## Recorded controlled experiment

The earlier report describes a four-process **adapted Linux loopback** experiment with preseeded replicas, 256 chunks total. A source was terminated at 0.408 s after 32/256 chunks completed. Completion occurred at 4.556 s, with three cumulative contributing sources and a matching SHA-256 digest (reported goodput 7.36 Mbps). This supports controlled failover and integrity behavior only; it does not demonstrate automatic replica placement or failover in the final unmodified Windows build.

## Execution record for outstanding native tests

For each test, record the commit SHA, date/time, tester, environment, peer IDs and ports, reproduction steps, actual output, pass/fail/not run, evidence filename, and limitations. Preserve the original logs or screenshots; do not use illustrative examples as observed outputs. Review results against each linked Jira acceptance criterion before closure.

## Review

Team review of this evidence matrix and remaining tests is pending. A review of this document does not attest that unexecuted test cases passed.
