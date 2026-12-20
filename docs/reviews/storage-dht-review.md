# Storage and DHT static review

16 December 2026 | BCB-18 | Baseline dfd35dd | Independent team review pending

Reviewed file_sharing.c and dht.c alongside protocol documentation. This supplements baseline-review.md; no live tests executed.

| ID | Priority | Evidence and concern | Proposed verification or remedy |
|---|---|---|---|
| RV-07 | Medium | publishPath hashes the source before reopening and staging it. A concurrent source modification may make staged data inconsistent with the catalog hash. | Test a changing source; stage a stable snapshot or hash staged bytes before publication. |
| RV-08 | Medium | maintainDownload retains partial chunks when all remote sources disappear and no local copy exists. At the in-flight limit, unavailable chunks may delay otherwise available chunks. | Test interrupted transfers and bounded progress; consider reclaiming stalled slots and explicit unavailable status. |
| RV-09 | Medium | dhtLookupPrompt reads a bounded filename using fgets but does not drain remaining overlong input. | Reject and drain overlong lines; test 127/128-byte names. |
| RV-10 | Medium | dhtAddContact replaces slot zero when a bucket is full, without checking contact age. This is simplified routing, not full Kademlia replacement behavior. | Document design trade-off and test routing under churn. |
| RV-11 | Medium | loadStorage validates restored chunk length, not per-chunk content; same-length corruption is discovered by final file hash rather than during restore. | Test controlled disk corruption; consider per-chunk integrity metadata and recovery policy. |

Positive observations: full SHA-256 catalog identity; bounded datagram and shard validation; rotating sources; separate storage/download request budgets; stable-view replica deletion guard; final file hash gate; DHT metadata separate from actual chunk inventories.

All concerns are based on static inspection. Runtime impact, release priority and team approval remain pending. No original source changes were made.
