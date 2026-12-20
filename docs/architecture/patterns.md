# Architectural patterns and trade-offs

Bn Chat Bot V2 | Baseline dfd35dd | Draft for review | BCB-40

## Primary pattern: decentralized peer-to-peer
Every peer runs the same application and can request and provide messages, metadata and file chunks. No central coordinator or repository is required. Peer membership and inventories are maintained independently. This improves autonomy and avoids a single central service dependency, but introduces divergent membership views, discovery constraints and replica convergence complexity.

## Supporting design choices
| Choice | Implementation evidence | Benefit | Trade-off |
|---|---|---|---|
| Modular procedural architecture | Seven C modules and headers | Separation of responsibilities and reviewability | Shared globals and cyclic module dependencies limit isolation |
| Request/response roles | HELLO/WELCOME, FILE_REQUEST/FILE_DATA, CHAT_ACK | Explicit protocol interactions | UDP loss requires timeouts and retries; roles are temporary, not a centralized client-server architecture |
| Message-driven dispatch | receiveMessages dispatches incoming UDP messages | Network work can proceed separately from menu input | Concurrent state requires synchronization; no external event broker |
| Distributed metadata routing | Kademlia-inspired DHT, bounded forwarding, TTL | Filename/hash metadata discovery | Simplified routing; metadata is not proof of current chunk possession |
| Replicated chunk storage | Deterministic two-target placement and fresh inventories | Recovery when surviving copies are available | Additional disk/network overhead; consistent membership needed before deletion |
| Application-layer reliability | Stop-and-wait chat, XOR FEC and request rotation | Recovery from some UDP loss | Extra traffic, latency and limited guarantees during permanent outages |

## Comparison with alternative patterns
Strict layered architecture is not claimed: networking, storage and DHT have cross-module calls. MVC is not implemented as distinct model/view/controller units. Repository architecture is not used as a central shared store; catalogs are local. Microservices, serverless and RAG/agentic architecture are not present. Pipe-and-filter describes isolated transformations such as splitting and reconstruction only loosely, not the overall control architecture.

## Constraints and consequences
Trusted IPv4 LAN, Windows APIs, fixed ID range, no authentication or encryption. SHA-256 provides integrity checking, not authenticated identity. No guarantee of recovering a chunk after every copy is lost. Manual repair after departure is part of the documented baseline. Future improvements may include safer synchronization, stronger input handling and authenticated peer identity; these are proposals, not implemented features.

## Decision
Retain the working P2P modular baseline for submission; prioritize traceable models, testing evidence and documented limitations over unnecessary redesign. Validate with team review and actual tests. References: README.txt, PROTOCOL.txt and source modules; BCB-18 static review.
