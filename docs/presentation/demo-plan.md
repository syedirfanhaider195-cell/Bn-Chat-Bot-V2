# Bn Chat Bot V2 — presentation and demonstration plan
EC360 | Draft for team rehearsal | Baseline dfd35dd

## Proposed presentation (10 minutes, adjust to instructor instructions)
| Slide | Topic | Proposed presenter | Time |
|---|---|---|---|
| 1 | Title, team and objective | Irfan | 0:30 |
| 2 | Problem, scope and requirements | Irfan | 1:00 |
| 3 | Scrum, Jira and GitHub traceability | Irfan | 1:00 |
| 4 | P2P architecture and 4+1 views | Qazi | 1:00 |
| 5 | Selected structural/behavioral UML models | Qazi | 1:00 |
| 6 | Reliable UDP, chunk replication and integrity | Qazi | 1:00 |
| 7 | Live demonstration | Shahzad, supported by team | 3:00 |
| 8 | Test evidence, CI, limitations and conclusion | Shahzad | 1:30 |

These are proposed speaking assignments, not evidence of completed contributions. Include validated diagram images, real Jira/GitHub evidence and verified test outcomes only.

## Before demonstration
- Agree on release commit and build Windows executable.
- Use four peer processes with IDs 1–4 and UDP ports 5001–5004 on trusted IPv4 LAN or one machine.
- Confirm local firewall permissions, executable startup, and sample files. Use non-sensitive data.
- Stage a sample file and confirm replication before starting timed demonstration.
- Keep original SHA-256 hash and existing genuine evidence available.
- Verify CI outcome and prepare selected screenshots if live network is unavailable.

## Live sequence (illustrative)
1. Launch peers, start search (29) and show membership (4); stop search (30) if desired.
2. Send group chat (8) and private chat (9); inspect receiving peers.
3. Show available files (16), lookup by filename (27) and chunk locations (18).
4. Start multi-source download (20), inspect progress (21) and SHA-256 verification (22).
5. If time permits, show a controlled departure of a holder during a transfer with surviving replicas, then manual repair (33) and replication status (32). Do not promise convergence within the presentation slot.
6. Explain configured FEC loss tests using real evidence or demonstrate separately if rehearsed.

## Contingency
If LAN connectivity or transfer completion fails, explain the observed result accurately, use prior verified logs/screenshots where available, and distinguish prerecorded evidence from current live output. Never present simulated examples as actual results.

## Completion checklist
- [ ] Confirm presentation duration/rubric and team CMS IDs.
- [ ] Render and validate selected UML models; assemble final slides.
- [ ] Verify source and CI release evidence.
- [ ] Rehearse timings with all three members.
- [ ] Obtain genuine review and acceptance; preserve actual demo results.
