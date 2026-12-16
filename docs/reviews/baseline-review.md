# Preliminary baseline review

16 December 2026 | BCB-18 | Baseline dfd35dd | Team review pending

Scope: static inspection of main.c, peerconnect.h, udp.c, peer.c, chat.c, security.c, build.bat and protocol/build documentation. This is an assisted preliminary review, not Shahzad Umar's approval. Detailed file_sharing.c and dht.c review and Windows execution remain pending.

## Positive observations
- Separate networking, chat, file sharing, DHT and hashing modules; reproducible compiler command documented.
- UDP version prefix, session checks and bounded peer IDs are present in inspected receive paths.
- Chat retains messages until ACK, reconstructs from two distinct FEC shards and suppresses old sequence delivery.
- SHA-256 routine checks file read errors and releases cryptographic resources.

## Findings
| ID | Priority | Evidence | Proposed action |
|---|---|---|---|
| RV-01 | Medium | peer.c saveHistory stops adding entries when historyCount reaches 100; showHistory has no matching consoleLock. | Define history retention and use synchronized snapshots; test over 100 messages. |
| RV-02 | Medium | chat.c sendPrivateMessage prints queued confirmation and saves history even if sendFECMessage finds zero active recipients; group confirmation has similar ambiguity. | Return recipient count or queue result and distinguish queued, delivered and unavailable. Test inactive destination. |
| RV-03 | Medium | chat.c fgets reads at most 700 bytes; excess input or a remaining newline can enter the next menu read. | Detect and drain overlong input; test 699, 700 and 701-byte messages. |
| RV-04 | Medium | peer.c testConnection drains input with while(getchar() != '\\n'); without EOF handling. | Stop at EOF and test redirected/truncated input. |
| RV-05 | Medium | peerStatus, peerLastSeen and learnedPeerAddress are accessed across receiver, monitor and menu threads without a consistent shared lock in inspected code. | Review synchronization and test concurrent membership changes; avoid claiming a reproduced race before execution. |
| RV-06 | Scope limitation | udp.c learns endpoints from unauthenticated HELLO/WELCOME messages; protocol has no encryption. | Keep trusted-LAN restriction explicit; authentication is outside current baseline. |

## Review gates
1. Shahzad or another authorized teammate reviews PR #1 and records independent findings.
2. Inspect remaining file-sharing and DHT modules.
3. Execute Windows build and smoke test; record actual compiler and output.
4. Triage findings into follow-up issues and agree which block release.
5. Approve and merge only after required review; no approvals or test results asserted here.
