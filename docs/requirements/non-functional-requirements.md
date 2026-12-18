# Non-functional requirements — Bn Chat Bot V2

18 December 2026 | Draft for team validation, revised after source review and evidence review | BCB-17

This supplements the SRS in the parent requirements branch. Documented implementation parameters are distinguished from proposed acceptance targets. Statuses below reflect only the evidence listed in the Test evidence section. No new test run was performed for this revision.

| ID | Quality attribute | Requirement / constraint | Verification | Status |
|---|---|---|---|---|
| NFR-01 | Reliability | Deliver chat messages (1–700 characters) in sender order per active destination/session without duplicate delivery under recoverable loss. Delivery uses stop-and-wait with one outstanding message per destination and applies only to peers that were active when the message was queued. | Send numbered messages with forced single-shard loss (PEERCONNECT_DROP_SHARD=0) and 25% simulated random loss (PEERCONNECT_LOSS_PERCENT=25); record delivered sequence, duplicates and recovery counters. Note that the simulation drops data shards only, not HELLO, ACK or other control packets. BCB-21/22. | Not run |
| NFR-02 | Availability | Continue a download after a holder departs if every chunk retains an accessible copy and delivery eventually succeeds. | Four-peer test, terminate a holder during a large (8–16 MiB) transfer, record retries and final hash. BCB-25. | Partially evidenced (E5) |
| NFR-03 | Recovery | Mark a peer inactive after the documented 20-second heartbeat timeout, or immediately on LEAVE; inventories have 15-second freshness. A detected departure pauses storage placement until option 33 is run, a peer joins or a file is published. Excess replicas are removed only after membership has been stable for 8 seconds and at least 3 peers remain. | Measure detection and placement convergence; run option 33 on surviving peers and check option 32. Do not treat configured intervals as measured guarantees. BCB-25. | Partially evidenced (E4) |
| NFR-04 | Performance | Documented chat retry interval is 500 ms and file request timeout is 600 ms. Proposed benchmark: transfer an 8 MiB file under normal, 25% simulated loss and holder-departure conditions; record elapsed time and throughput for each. No minimum throughput asserted pending team agreement. | Record bytes, elapsed seconds, MiB/s, hosts and network conditions; repeat each scenario three times if feasible. BCB-41. | Not run (E5 is not native) |
| NFR-05 | Scalability | Support the configured ID range 1–32 (UDP ports 5001–5032), non-empty files up to 256 MiB, 256-entry catalog capacity, 50 locally shared files, 8 concurrent transfers and 256 DHT records. Demonstrate at least four peers; 32 simultaneous peers are not claimed as tested. | Inspect limits; test four peers, invalid IDs and selected boundary inputs (empty file, file over 256 MiB); record any resource limitations. BCB-20/23. | Blocked (E6) |
| NFR-06 | Integrity | Verify complete reconstructed files using SHA-256 before reporting verified completion. | Compare independent original/output hashes and test mismatch handling in a controlled environment. BCB-26. | Passed, limited scope (E3, E5) |
| NFR-07 | Security and privacy | Operate only on a trusted LAN with approved firewall access. Current protocol has no authentication or encryption; any host on the LAN can send well-formed PC2 or file packets. Session IDs and the packet magic only separate old and new processes and are not security controls. Hash verification is not sender authentication. Do not transmit confidential information. | Review scope, packet formats and threat limitations; document residual risks. | Passed (document review) |
| NFR-08 | Usability | Provide numbered command-line options and understandable status/error messages. Proposed acceptance: each teammate can follow the documented startup, discovery, chat, sharing and exit procedure without modifying source code. | Observe task completion, record confusing steps and revise instructions. | Not run |
| NFR-09 | Maintainability | Retain separate C modules and headers, documented interfaces, repeatable build instructions and issue-linked changes. | Review module boundaries and build command; peer review documentation and changes. BCB-18/42. | Not run (peer review pending) |
| NFR-10 | Portability and compatibility | Target Windows with MinGW-w64 GCC in C11 mode, Winsock and BCrypt over IPv4 UDP, built with build.bat (links ws2_32, iphlpapi and bcrypt). All participating peers must run protocol v2; v1 traffic is rejected. | Compile on a clean supported Windows environment; record compiler and OS versions; test version rejection if feasible. BCB-42. | Passed, limited scope (E1) |
| NFR-11 | Data persistence | Preserve source inputs and restore local metadata and complete, correctly sized stored chunks using the same peer ID and working directory. Downloaded output files are not advertised as storage replicas. Chat history is held in memory only and is not restored after restart. | Restart a peer, verify inventory and compare original input hash before/after. BCB-25. | Partially evidenced (E2) |
| NFR-12 | Resource constraints | Use documented 16 KiB chunks, 1024-byte transfer blocks, 512-byte data shards and 250-byte file header; maximum file packet 762 bytes. Text datagrams are limited to 1023 bytes, chat messages to 700 bytes and in-memory chat history to 100 lines. | Inspect constants and packet-header static assertion; capture representative UDP traffic if feasible. BCB-41. | Passed, inspection and compile (E1) |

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

## Test evidence

Evidence reviewed on 18 December 2026. Sources are the team's EC330 Computer Networks project report (December 2026) and the project working folder (CNFinalized) on Qazi's PC. Only what is visible in a screenshot, log or file is counted; statements in report text alone are not counted.

| ID | Evidence | Source and date | Supports | What it does not show |
|---|---|---|---|---|
| E1 | Windows PowerShell build: GCC 16.2.0 (MSYS2 UCRT64), build.bat, peerconnect.exe 198,750 bytes, no compiler errors | CN report Fig. 13 (11 Dec 2026) and Fig. 25 (10 Dec 2026); PC specs Fig. 10–12 (Windows 10 Home) | NFR-10, NFR-12 (static header assertion compiles) | Clean-machine build; version-rejection test |
| E2 | Peer 1 restart: "[STORAGE] Restored 397 complete local chunks", UDP port 5001 | CN report Fig. 15 | NFR-11 | Before/after hash comparison; build shown has 31 menu options, so it predates options 32/33 |
| E3 | Peer 2 download of game cover.jfif (50,021 bytes); SHA-256 of downloads_peer_2 output recomputed on 18 Dec 2026 and equal to catalog hash 2141372859bb…a7ea276f | CNFinalized folder, files dated 13 Dec 2026 | NFR-06 | Mismatch handling; two peers only |
| E4 | Log lines: Peer 1 disconnect detected, lab1.zip 0/201 chunks with two copies, later 201/201 replicated, Peer 1 rediscovered | CN report Fig. 17 (reformatted transcript of 9 Dec 2026 log) | NFR-03 (functional) | Detection and repair timing; native screenshot |
| E5 | Controlled test: 4 MiB file, Peer 2 killed at 0.408 s, 256/256 chunks verified at 4.556 s, 3 sources | CN report Table 22, Fig. 19–20 | NFR-02, NFR-06 (supporting) | Adapted code on Linux loopback, not the Windows application; not usable as NFR-04 measurement |
| E6 | Report states Peer 1 reached Peers 2 and 3 but Peers 2 and 3 could not connect to each other; four-peer mesh not established | CN report section 8.4 | NFR-05 (blocking issue) | Root cause |

Not counted: CN report Appendix D figures (labelled illustrative or examples) and Appendix E Wireshark figures. The Wireshark Info column decodes PeerConnect messages Wireshark has no dissector for, shows payloads such as "Hello from Peer 1" that do not match the PC2| wire format, and lists ports (5008, 5015) inconsistent with the peer IDs shown, so they are not treated as packet captures of this application.

Discrepancy: CN report section 6.2 gives a 7-second inactivity threshold; the current source (peer.c) uses 20 seconds. NFR-03 follows the source.

Status meanings: Passed (visible evidence meets the verification), Partially evidenced (some of the verification is covered; the rest is listed above), Not run, Blocked, Failed.

## Evidence rules
Record actual test dates, environment, expected and observed outcomes, evidence paths and status (Passed, Partially evidenced, Failed, Not run or Blocked). A requirement is not verified merely because the feature exists or the requirement is written. A complete outage or loss of all copies of a chunk is unrecoverable. Chat is not crash-persistent. Public Internet connectivity, cross-platform support and cryptographic peer authentication are excluded from this baseline. No invented latency, throughput, capacity or security results.

## References
README.txt; PROTOCOL.txt; peerconnect.h; main.c; chat.c; peer.c; file_sharing.c; build.bat; TERMINAL_TESTS.txt in baseline commit dfd35dd. Proposed targets require team approval.
