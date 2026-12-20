# Functional and reliability test plan
Bn Chat Bot V2 | Baseline dfd35dd | Draft for review

Team reports successful prior testing. Exact baseline correspondence, logs and individual outcomes are not yet verified; every case below is planned, not recorded as passed.

## Setup
Windows, MinGW-w64, four peer processes (IDs 1–4, UDP 5001–5004), trusted LAN or local test hosts, separate working storage per peer ID. Use non-sensitive sample files and retain original SHA-256 hashes. Record date, commit, compiler version, topology, test operator, actual result and evidence path.

| ID | Jira | Procedure | Expected result |
|---|---|---|---|
| T01 | BCB-20 | Build; launch IDs 1–4; option 29; inspect option 4; stop scan with 30; connect via 31 | Unique ports, discovery, known-peer keepalive and handshake |
| T02 | BCB-21 | Send group message via 8; private via 9; inspect history via 10 | Intended recipients receive each message once; private not displayed by other peers |
| T03 | BCB-22 | Restart sender with PEERCONNECT_DROP_SHARD=1; send chat via 11; inspect 13 | Message reconstructed from two remaining shards and acknowledged |
| T04 | BCB-22/23 | Restart test peers with PEERCONNECT_LOSS_PERCENT=25 and no forced shard; transfer sample file and send messages | Retry/recovery counters and eventual valid delivery, subject to surviving sources |
| T05 | BCB-23 | Publish two files per peer, including a file >=2 MiB, via 14; inspect 16–18; download via 20 | Catalog and chunk sources visible; downloaded bytes match original |
| T06 | BCB-24 | Search existing filename via 27 and inspect 28; search missing name | Matching metadata for existing entry; no false successful download claim for missing entry |
| T07 | BCB-25 | Wait for two copies per chunk (32); close one holder during download; inspect progress 21 | Surviving copies allow transfer to continue; storage placement paused after departure |
| T08 | BCB-25 | Resume repair with 33 on surviving peers; inspect 18/32 | Replication converges where surviving copies exist and enough peers remain |
| T09 | BCB-26 | Verify via 22; independently compare Get-FileHash SHA256 of original/download; modify a disposable downloaded copy and verify again | Original matches; changed copy reports mismatch |
| T10 | BCB-25 | Restart same ID from same working directory; inspect 17 | Complete stored chunks restored |
| T11 | BCB-20 | Try ID 0, 33 and duplicate active ID | Invalid ID and bind conflict rejected |
| T12 | BCB-23 | Share nonexistent/empty file and folder via 14 | Invalid inputs rejected; valid folder archived if Windows tar available |
| T13 | BCB-41 | Compare 8 MiB transfers under normal, loss and departure conditions | Record duration, throughput, recovery counts and hash; no unmeasured claims |

## Evidence record
For each case: actual outcome, Pass/Fail/Blocked/Not run, tester, date, baseline commit and screenshot/log filename. Keep failure evidence and retest after any correction. Prior team-reported successful operation is not a substitute for per-case evidence. Review RV-01–11 separately as static findings. No source changes made.
