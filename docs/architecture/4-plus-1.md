# 4+1 architectural views — Bn Chat Bot V2

Status: draft for team review. Baseline: dfd35dd.

## Logical view
Peer discovery and membership, reliable group/private chat, catalog and DHT lookup, distributed chunk storage, download reconstruction and SHA-256 integrity verification. The logical data entities are Catalog, Inventory, PartialChunk, Download, FilePacket, ChatItem and DHTRecord. See BCB-29, BCB-30 and BCB-31.

## Development view
C11 modules: main.c (startup/CLI), udp.c (transport and dispatch), peer.c (membership and monitoring), chat.c (ordered messaging and FEC), file_sharing.c (storage and transfer), dht.c (metadata routing), security.c (hashing). Headers expose module interfaces and peerconnect.h holds shared definitions. Build with MinGW-w64 and link Winsock, IP Helper and BCrypt. See BCB-28/31. Module dependencies are not strictly layered.

## Process view
Each peer is one Windows process with a main interactive thread, a UDP receiver thread and a monitor thread. The receiver dispatches protocol messages; the monitor handles discovery, liveness, chat retries and file-transfer scheduling. Critical sections protect portions of chat, file, DHT and console state. Shared peer-state synchronization requires further review (RV-05). Chat uses per-destination stop-and-wait sequencing; storage and download have separate request budgets. See BCB-33–37.

## Physical view
Identical executable deployed to Windows hosts or separate local processes with unique peer IDs 1–32, UDP ports 5001–5032. Hosts communicate over a trusted IPv4 LAN, without a central server. Each peer maintains its local catalog and chunk files. Four peers form the proposed demonstration topology. See BCB-32.

## +1 Scenarios
| Scenario | Interaction | Requirements / Jira |
|---|---|---|
| Discover peers | HELLO/WELCOME; list active peers | FR-01/02; BCB-20 |
| Chat | Queue, FEC shards, ACK, retry | FR-03/04; BCB-21/22 |
| Publish and locate | Stage chunks, exchange inventories, DHT metadata search | FR-05/07/08; BCB-23/24/25 |
| Download and failover | Request blocks, rotate holder after timeout, reconstruct, hash | FR-06/09/11; BCB-23/25/26 |
| Restart and repair | Restore inventory; resume placement; inspect copies | FR-09/10/12; BCB-25 |

## Validation
Cross-check the views against the editable UML drafts and actual source. These views describe the baseline design, not newly measured performance or completed tests. References: README.txt, PROTOCOL.txt, main.c, peerconnect.h, peer.c, udp.c, chat.c, file_sharing.c, dht.c, security.c. Team review pending.
