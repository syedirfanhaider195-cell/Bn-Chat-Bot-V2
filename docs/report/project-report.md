# Bn Chat Bot V2 — EC360 Software Engineering
## Semester project report — working draft
Team: Syed Irfan Hussain (534613), Qazi Ehsan Ul Haq (CMS ID pending), Shahzad Umar (CMS ID pending).
Baseline: dfd35dd. Draft date: 16 December 2026.

## 1. Executive summary
Bn Chat Bot V2 is a decentralized Windows C application for LAN messaging and distributed file sharing over UDP. It combines peer discovery, reliable chat, XOR forward error correction (FEC), distributed metadata lookup, chunk replication, multi-source transfer and SHA-256 file verification. The software engineering work organizes the existing implementation into traceable requirements, UML models, architectural views, review findings and verification plans.

## 2. Problem and scope
A central server creates a dependency for local collaboration. The application permits peers to exchange messages and files directly without central infrastructure. Scope is a trusted IPv4 LAN and Windows hosts, with IDs 1–32 mapped to UDP ports 5001–5032. No authenticated identity, encryption, Internet NAT traversal or guaranteed recovery after all chunk copies are lost is claimed.

## 3. Requirements engineering
The SRS (BCB-16, PR 2) defines 12 functional requirements; the quality specification (BCB-17, PR 3) defines 12 non-functional requirements and proposed verification methods. Core stories BCB-20–26 cover discovery, messaging, UDP recovery, file transfer, DHT, replication/recovery and integrity. Acceptance criteria must be validated against actual evidence.

## 4. Scrum and configuration management
Jira project BCB has 14 epics, seven stories and 23 tasks at the initial planning snapshot. The four planned sprints cover requirements/baseline, structural UML, behavioral UML/architecture, and testing/release. The compressed schedule is a project plan, not evidence of completed ceremonies. Role rotation and DoR/DoD are recorded in PR 5. GitHub uses issue-key feature branches, descriptive commits and reviewable pull requests. Independent reviews, acceptance and sprint closure must reflect actual team activity.

## 5. System design
The application comprises main.c (startup and CLI), udp.c (packet dispatch), peer.c (membership/monitor), chat.c (reliable chat), file_sharing.c (distributed storage), dht.c (metadata) and security.c (SHA-256). Shared definitions are in peerconnect.h. Each peer runs main, receiver and monitor threads. Text messages use PC2 framing; binary file packets carry protocol version, sessions and file identity. Chat retains messages until ACK and retries; file blocks use two data shards and XOR parity. Files are split into 16 KiB chunks and 1 KiB blocks. Fresh inventories identify available chunks; placement aims at two replicas, with manual repair after departure and automatic placement on joins. DHT records are hints rather than proof of data availability.

## 6. UML models
| Diagram | Jira | Pull request |
|---|---|---|
| Use case | BCB-27 | 6 |
| Package | BCB-28 | 7 |
| Class (C structures) | BCB-29 | 8 |
| Object (illustrative snapshot) | BCB-30 | 9 |
| Component | BCB-31 | 10 |
| Deployment | BCB-32 | 11 |
| Activity | BCB-33 | 12 |
| State machine | BCB-34 | 13 |
| Sequence | BCB-35 | 14 |
| Communication | BCB-36 | 15 |
| Timing | BCB-37 | 16 |
| Interaction overview | BCB-38 | 17 |

Insert validated rendered figures and captions after review. Editable PlantUML drafts are in their respective branches; illustrative values are not measured data.

## 7. Architecture
The primary pattern is peer-to-peer, with modular procedural implementation, message-driven dispatch, request/response roles and replicated storage. The 4+1 model covers logical services, development modules, concurrent process behavior, physical LAN deployment and use-case scenarios (PR 18). Pattern trade-offs and alternatives appear in PR 19. Strict layering, MVC, microservices and agentic AI are not claimed as implemented.

## 8. Implementation review
PR 1 contains the imported source baseline. PR 4 records static inspection of seven C modules and 11 findings. Findings include bounded history, misleading queue feedback, input boundaries, synchronization review, storage/hash consistency, stalled transfers, routing replacement and restored chunk integrity. They are not all reproduced runtime defects. Keep the working baseline intact until the team agrees corrective scope.

## 9. Testing and continuous integration
PR 20 documents 13 planned tests, including four-peer discovery, chat, forced shard loss, 25% simulated data loss, publication, DHT, failover, manual repair, hash verification, restart, invalid IDs, input validation and benchmarking. The team reports prior successful operation; individual results, timestamps, logs and exact baseline correspondence remain pending. PR 21 adds Windows GCC compilation, invalid ID checks and startup/exit smoke automation with artifacts. The CI run outcome is not yet verified. This is CI/build delivery, not automatic deployment.

## 10. Limitations and future work
Trusted LAN only; finite peer, catalog and transfer capacity; no authentication/encryption; possible input and concurrency issues from static review; no recovery if all replicas are lost. Future work includes stronger validation, synchronized membership snapshots, safe storage handling and authenticated communication. These are proposals, not implemented claims.

## 11. Conclusion
The baseline demonstrates a decentralized communication and file-sharing design according to its source and the team's reported operation. Requirements, diagrams, architecture and verification plans provide a structured engineering record. Final acceptance depends on verified tests, reviewed models, genuine team participation and instructor requirements.

## 12. Evidence checklist
- [ ] Confirm remaining CMS IDs and course submission rubric.
- [ ] Record genuine team reviews and sprint outcomes.
- [ ] Render and validate all UML diagrams.
- [ ] Capture existing or new test logs/screenshots with actual outcomes.
- [ ] Verify GitHub Actions result and artifact.
- [ ] Merge approved changes and identify final release commit.
- [ ] Add references, evidence screenshots and final report formatting.

References: repository README.txt, PROTOCOL.txt, TERMINAL_TESTS.txt, C source and headers; Jira BCB; GitHub PRs 1–21. No fabricated approvals or screenshots. AI assistance used for drafting and static inspection; team validation required.
