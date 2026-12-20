# Software Requirements Specification — Bn Chat Bot V2

Version 0.1 | 16 December 2026 | Draft for team review

## 1. Purpose and scope
A decentralized Windows command-line peer-to-peer application for LAN discovery, messaging and distributed file exchange over IPv4 UDP. Each peer runs the same executable. There is no central coordinator or file store. The academic demonstration uses at least four peers with distinct IDs. Stakeholders are peer users, the project team and academic evaluators. The source baseline is the existing protocol-v2 implementation at commit dfd35dd. Requirements below describe intended behavior, not new test results.

## 2. Environment and boundaries
Windows, C11, MinGW-w64, Winsock and BCrypt; unique peer IDs 1–32 and UDP ports 5001–5032. LAN connectivity and permitted firewall traffic are prerequisites. Protocol v1 interoperability, authentication, encryption, public Internet/NAT traversal and crash-persistent chat are outside the current scope. A graphical interface is not required.

## 3. Functional requirements

| ID | Requirement | Jira | Verification criterion |
|---|---|---|---|
| FR-01 | Start a peer with a valid ID and bind its UDP socket; reject invalid IDs or occupied ports. | BCB-20 | Start four distinct IDs; try an out-of-range ID and duplicate local port. |
| FR-02 | Enable or disable LAN discovery and establish direct handshakes; list active peers and support liveness checks and departure. | BCB-20 | Exercise menu 29, 30, 31, 4, 25 and graceful exit; observe membership changes. |
| FR-03 | Send group messages to active recipients, private messages to a selected peer, and display local chat history. | BCB-21 | Send both message types; check intended recipients, ordering and history. |
| FR-04 | Use acknowledgments, retransmissions, session-aware sequencing and XOR FEC for recoverable UDP loss. | BCB-22 | Force loss of one shard; check message delivery and recovery counters; exercise retry under simulated loss. |
| FR-05 | Publish nonempty files up to 256 MiB; support folder publication via local ZIP creation; expose shared and available file listings. | BCB-23 | Publish files and a folder; check catalog visibility and invalid input handling. |
| FR-06 | Retrieve distributed chunks from available holders, reconstruct a file at correct offsets and display progress. | BCB-23 | Download a published file from multiple available holders and compare output with original. |
| FR-07 | Locate published file metadata by filename using the Kademlia-inspired DHT and expose search statistics. | BCB-24 | Query an existing and an absent filename using option 27; inspect option 28. |
| FR-08 | Maintain two target copies of each chunk when sufficient peers exist and converge on distributed placement. | BCB-25 | With four active peers inspect options 17, 18 and 32 after convergence. |
| FR-09 | Retry failed block requests against available alternate replicas; permit manual repair after a peer departs. | BCB-25 | Terminate a holder during download while every chunk retains a copy; resume repair on survivors using option 33 and inspect replication. |
| FR-10 | Restore persistent catalog and complete local chunks when a peer restarts. | BCB-25 | Restart with the same ID and working directory; inspect restored inventory. |
| FR-11 | Compare SHA-256 of reconstructed output with the catalog hash; report successful verification only on a match. | BCB-26 | Compare original/output hashes and exercise mismatch handling in a controlled test. |
| FR-12 | Provide menu-driven status, network statistics, FEC counters, chunk locations and download progress. | BCB-20, BCB-22, BCB-23, BCB-25 | Exercise applicable menu options and record output. |

## 4. Non-functional requirements
BCB-17 owns the detailed quality requirements and measurable acceptance criteria. Pending team review. Existing documented parameters include 20-second heartbeat timeout, 15-second inventory freshness, 500 ms chat retransmission interval and 600 ms file block request timeout. These are configuration/protocol values, not measured performance guarantees.

## 5. Assumptions and limitations
Reliability requires eventual packet delivery and at least one surviving copy of every chunk. Discovery may be blocked by firewall rules or access-point isolation. Departure pauses background placement until manual resumption, a new peer joins, or local publication occurs. Active downloads continue independently. With fewer than three surviving peers, two copies and absence of a complete-file holder cannot both be guaranteed. DHT records are metadata hints, not proof of current storage. Chat ordering applies per destination and session, not across crashes.

## 6. Verification and traceability
All requirements require actual test evidence or documented review before closure. BCB-41 owns system-level verification. Record test environment, inputs, expected/actual results and evidence references. No new execution results are asserted in this draft.

## 7. Source references
- README.txt: build, operation, storage and scope.
- PROTOCOL.txt: message formats, membership, FEC, placement and failover.
- main.c: startup, socket binding and menu dispatch.
- Jira BCB-16 and feature stories BCB-20 through BCB-26.
