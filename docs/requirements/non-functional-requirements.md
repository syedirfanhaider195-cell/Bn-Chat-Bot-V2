# Non-functional requirements — Bn Chat Bot V2

17 December 2026 | Draft for team validation, revised after source review | BCB-17

This supplements the SRS in the parent requirements branch. Documented implementation parameters are distinguished from proposed acceptance targets. None of the tests below has been executed as part of this draft; every verification status is therefore "Not run" until real evidence is recorded.

| ID | Quality attribute | Requirement / constraint | Verification | Status |
|---|---|---|---|---|
| NFR-01 | Reliability | Deliver chat messages (1–700 characters) in sender order per active destination/session without duplicate delivery under recoverable loss. Delivery uses stop-and-wait with one outstanding message per destination and applies only to peers that were active when the message was queued. | Send numbered messages with forced single-shard loss (PEERCONNECT_DROP_SHARD=0) and 25% simulated random loss (PEERCONNECT_LOSS_PERCENT=25); record delivered sequence, duplicates and recovery counters. Note that the simulation drops data shards only, not HELLO, ACK or other control packets. BCB-21/22. | Not run |
| NFR-02 | Availability | Continue a download after a holder departs if every chunk retains an accessible copy and delivery eventually succeeds. | Four-peer test, terminate a holder during a large (8–16 MiB) transfer, record retries and final hash. BCB-25. | Not run |
| NFR-03 | Recovery | Mark a peer inactive after the documented 20-second heartbeat timeout, or immediately on LEAVE; inventories have 15-second freshness. A detected departure pauses storage placement until option 33 is run, a peer joins or a file is published. Excess replicas are removed only after membership has been stable for 8 seconds and at least 3 peers remain. | Measure detection and placement convergence; run option 33 on surviving peers and check option 32. Do not treat configured intervals as measured guarantees. BCB-25. | Not run |
| NFR-04 | Performance | Documented chat retry interval is 500 ms and file request timeout is 600 ms. Proposed benchmark: transfer an 8 MiB file under normal, 25% simulated loss and holder-departure conditions; record elapsed time and throughput for each. No minimum throughput asserted pending team agreement. | Record bytes, elapsed seconds, MiB/s, hosts and network conditions; repeat each scenario three times if feasible. BCB-41. | Not run |
| NFR-05 | Scalability | Support the configured ID range 1–32 (UDP ports 5001–5032), non-empty files up to 256 MiB, 256-entry catalog capacity, 50 locally shared files, 8 concurrent transfers and 256 DHT records. Demonstrate at least four peers; 32 simultaneous peers are not claimed as tested. | Inspect limits; test four peers, invalid IDs and selected boundary inputs (empty file, file over 256 MiB); record any resource limitations. BCB-20/23. | Not run |
| NFR-06 | Integrity | Verify complete reconstructed files using SHA-256 before reporting verified completion. | Compare independent original/output hashes and test mismatch handling in a controlled environment. BCB-26. | Not run |
| NFR-07 | Security and privacy | Operate only on a trusted LAN with approved firewall access. Current protocol has no authentication or encryption; any host on the LAN can send well-formed PC2 or file packets. Session IDs and the packet magic only separate old and new processes and are not security controls. Hash verification is not sender authentication. Do not transmit confidential information. | Review scope, packet formats and threat limitations; document residual risks. | Not run |
| NFR-08 | Usability | Provide numbered command-line options and understandable status/error messages. Proposed acceptance: each teammate can follow the documented startup, discovery, chat, sharing and exit procedure without modifying source code. | Observe task completion, record confusing steps and revise instructions. | Not run |
| NFR-09 | Maintainability | Retain separate C modules and headers, documented interfaces, repeatable build instructions and issue-linked changes. | Review module boundaries and build command; peer review documentation and changes. BCB-18/42. | Not run |
| NFR-10 | Portability and compatibility | Target Windows with MinGW-w64 GCC in C11 mode, Winsock and BCrypt over IPv4 UDP, built with build.bat (links ws2_32, iphlpapi and bcrypt). All participating peers must run protocol v2; v1 traffic is rejected. | Compile on a clean supported Windows environment; record compiler and OS versions; test version rejection if feasible. BCB-42. | Not run |
| NFR-11 | Data persistence | Preserve source inputs and restore local metadata and complete, correctly sized stored chunks using the same peer ID and working directory. Downloaded output files are not advertised as storage replicas. Chat history is held in memory only and is not restored after restart. | Restart a peer, verify inventory and compare original input hash before/after. BCB-25. | Not run |
| NFR-12 | Resource constraints | Use documented 16 KiB chunks, 1024-byte transfer blocks, 512-byte data shards and 250-byte file header; maximum file packet 762 bytes. Text datagrams are limited to 1023 bytes, chat messages to 700 bytes and in-memory chat history to 100 lines. | Inspect constants and packet-header static assertion; capture representative UDP traffic if feasible. BCB-41. | Not run |

## Source validation

Each documented parameter was checked against the baseline source in commit dfd35dd. This confirms the configured values only; it is not test evidence.

| Parameter | Value | Location |
|---|---|---|
| Peer ID range, base port | 1–32, 5001 | peerconnect.h (MAX_PEERS, BASE_PORT); README.txt |
| Chunk, block, shard sizes | 16384 / 1024 / 512 bytes | peerconnect.h (FILE_CHUNK_BYTES, FILE_BLOCK_BYTES, FILE_DATA_SIZE) |
| File header size | 250 bytes | peerconnect.h (_Static_assert on FilePacket) |
| File, catalog, share, transfer, DHT limits | 256 MiB / 256 / 50 / 8 / 256 | peerconnect.h (MAX_FILE_BYTES, MAX_CATALOG, MAX_SHARED_FILES, MAX_TRANSFERS, DHT_RECORDS) |
| Chat message limit | 700 bytes | peerconnect.h (FEC_MAX_MESSAGE); chat.c |
| Chat retry interval | 500 ms | chat.c (monitorChat) |
| File request timeout | 600 ms | file_sharing.c |
| Inventory freshness | 15 s | file_sharing.c |
| Stable membership before replica removal | 8 s | file_sharing.c |
| Heartbeat timeout | 20 s | peer.c |
| Build | gcc -std=c11 -O2, -lws2_32 -liphlpapi -lbcrypt | build.bat |

## Evidence rules
Record actual test dates, environment, expected and observed outcomes, evidence paths and status (Passed, Failed, Not run or Blocked). A requirement is not verified merely because the feature exists or the requirement is written. A complete outage or loss of all copies of a chunk is unrecoverable. Chat is not crash-persistent. Public Internet connectivity, cross-platform support and cryptographic peer authentication are excluded from this baseline. No invented latency, throughput, capacity or security results.

## References
README.txt; PROTOCOL.txt; peerconnect.h; main.c; chat.c; peer.c; file_sharing.c; build.bat; TERMINAL_TESTS.txt in baseline commit dfd35dd. Proposed targets require team approval.
