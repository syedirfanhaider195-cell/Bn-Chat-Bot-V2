# Non-functional requirements — Bn Chat Bot V2

16 December 2026 | Draft for team validation | BCB-17

This supplements the SRS in the parent requirements branch. Documented implementation parameters are distinguished from proposed acceptance targets; none of the tests below has been executed as part of this draft.

| ID | Quality attribute | Requirement / constraint | Verification |
|---|---|---|---|
| NFR-01 | Reliability | Deliver messages in sender order per active destination/session without duplicate delivery under recoverable loss. | Send numbered messages with forced single-shard loss and 25% simulated random loss; record delivered sequence, duplicates and recovery counters. BCB-21/22. |
| NFR-02 | Availability | Continue a download after a holder departs if every chunk retains an accessible copy and delivery eventually succeeds. | Four-peer test, terminate a holder during a large transfer, record retries and final hash. BCB-25. |
| NFR-03 | Recovery | Detect heartbeat absence after the documented 20-second timeout; inventories have 15-second freshness. Permit manual repair after departure. | Measure detection and placement convergence; do not treat configured intervals as measured guarantees. BCB-25. |
| NFR-04 | Performance | Documented chat retry interval is 500 ms and file request timeout is 600 ms. Proposed benchmark: transfer an 8 MiB file under normal, 25% simulated loss and holder-departure conditions; record elapsed time and throughput for each. No minimum throughput asserted pending team agreement. | Record bytes, elapsed seconds, MiB/s, hosts and network conditions; repeat each scenario three times if feasible. BCB-41. |
| NFR-05 | Scalability | Support the configured ID range 1–32, 256 MiB file limit and 256-entry catalog capacity. Demonstrate at least four peers; 32 simultaneous peers are not claimed as tested. | Inspect limits; test four peers, invalid IDs and selected boundary inputs; record any resource limitations. BCB-20/23. |
| NFR-06 | Integrity | Verify complete reconstructed files using SHA-256 before reporting verified completion. | Compare independent original/output hashes and test mismatch handling in a controlled environment. BCB-26. |
| NFR-07 | Security and privacy | Operate only on a trusted LAN with approved firewall access. Current protocol has no authentication or encryption; hash verification is not sender authentication. Do not transmit confidential information. | Review scope, packet formats and threat limitations; document residual risks. |
| NFR-08 | Usability | Provide numbered command-line options and understandable status/error messages. Proposed acceptance: each teammate can follow the documented startup, discovery, chat, sharing and exit procedure without modifying source code. | Observe task completion, record confusing steps and revise instructions. |
| NFR-09 | Maintainability | Retain separate C modules and headers, documented interfaces, repeatable build instructions and issue-linked changes. | Review module boundaries and build command; peer review documentation and changes. BCB-18/42. |
| NFR-10 | Portability and compatibility | Target Windows with MinGW-w64 C11, Winsock and BCrypt over IPv4 UDP. All participating peers must run protocol v2. | Compile on a clean supported Windows environment; record compiler and OS versions; test version rejection if feasible. BCB-42. |
| NFR-11 | Data persistence | Preserve source inputs and restore local metadata and complete stored chunks using the same peer ID and working directory. | Restart a peer, verify inventory and compare original input hash before/after. BCB-25. |
| NFR-12 | Resource constraints | Use documented 16 KiB chunks, 1024-byte transfer blocks, 512-byte data shards and 250-byte file header; maximum file packet 762 bytes. | Inspect constants and packet-header static assertion; capture representative UDP traffic if feasible. BCB-41. |

## Evidence rules
Record actual test dates, environment, expected and observed outcomes, evidence paths and pass/fail/not-run status. A complete outage or loss of all copies of a chunk is unrecoverable. Chat is not crash-persistent. Public Internet connectivity, cross-platform support and cryptographic peer authentication are excluded from this baseline. No invented latency, throughput, capacity or security results.

## References
README.txt; PROTOCOL.txt; peerconnect.h; main.c; build.bat; TERMINAL_TESTS.txt in baseline commit dfd35dd. Proposed targets require team approval.
