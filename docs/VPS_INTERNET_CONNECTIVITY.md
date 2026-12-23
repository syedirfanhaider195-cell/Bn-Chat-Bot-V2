# Internet-Wide PeerConnect Connectivity with a VPS

## Purpose

This document explains why the current PeerConnect build is designed for a trusted local area network (LAN), and proposes a practical path to let peers on different home, campus, mobile, and office networks communicate over the public internet.

**Status:** Architecture and implementation proposal. No VPS has been provisioned, no public endpoint has been configured, and this document does not claim that the current executable works across the internet.

## 1. Why the current application works on the same LAN

The current source and protocol show several LAN-oriented assumptions:

1. **LAN broadcast discovery.** `udp.c::broadcastPacket()` sends limited broadcast and per-adapter subnet-directed broadcast datagrams. Routers normally do not forward these broadcasts to other networks. A peer on a different Wi-Fi, campus, or mobile network therefore will not hear the discovery HELLO.
2. **Direct peer-to-peer UDP.** After discovery, `sendToPeer()` sends datagrams directly to the address stored for that peer. There is no always-reachable rendezvous or relay service in the current protocol.
3. **Private addresses and NAT.** The address learned from a received datagram may be a private address or a NAT-mapped endpoint. A peer behind a home/campus/mobile NAT generally cannot accept an unsolicited inbound packet from an arbitrary internet host. The current code also sets the destination port to the peer's fixed `BASE_PORT + id - 1` rather than maintaining a separately negotiated public mapped port.
4. **Fixed per-peer UDP ports.** Peer IDs map to UDP ports 5001–5032. This is convenient on one LAN, but it does not create router port-forwarding rules or guarantee that those ports are reachable from the public internet.
5. **Firewall and network policy.** Windows Firewall, campus firewalls, carrier-grade NAT (CGNAT), guest Wi-Fi isolation, and access-point client isolation can block packets even when the application is running.
6. **No internet-facing bootstrap or relay.** The README and protocol describe LAN discovery and direct UDP exchanges; they do not define a public registration API, a server-side peer directory, or a relay packet protocol.

### Current connection flow

```text
Peer A -- LAN broadcast HELLO --> Peer B
Peer A <-- direct UDP WELCOME -- Peer B
Peer A <------ direct UDP chat / file packets ------> Peer B
```

This works when both peers can reach each other's LAN addresses and UDP ports. A broadcast from Peer A does not normally cross the router to reach Peer B on another network.

## 2. Recommended design: public VPS rendezvous plus UDP relay

Use a small Linux VPS with a stable public IPv4 address as an always-reachable coordination and relay node. Every client makes an outbound UDP registration to the VPS. Outbound traffic is normally permitted through NAT, and the NAT creates a temporary mapping for the return traffic.

The VPS maintains a short-lived mapping between an authenticated PeerConnect identity/session and the public source IP:port observed for that client's registration. When two peers cannot establish a direct path, the VPS forwards their application datagrams.

```text
        Peer A (home Wi-Fi / NAT)       Peer B (campus / CGNAT)
                  |                              |
          outbound registration          outbound registration
                  |                              |
                  +---------- Internet ----------+
                                 |
                      +--------------------+
                      | Public Linux VPS   |
                      |                    |
                      | 1. Rendezvous       |
                      | 2. Peer directory  |
                      | 3. UDP relay       |
                      | 4. Health/metrics  |
                      +--------------------+
                          ^            ^
                          |            |
                    relayed packets / control
                          |            |
                       Peer A        Peer B
```

### Connection strategy

1. On startup, each client opens an outbound connection to the VPS and registers its peer ID, session ID, protocol version, and authentication proof.
2. The VPS records the public source IP:port observed for that registration, with a short expiry and periodic refresh.
3. The VPS informs both peers that the other is online and provides candidate endpoints.
4. The clients may attempt a direct UDP path using a coordinated hole-punching procedure. This is an optimization, not a guarantee; some NATs and firewalls prevent it.
5. If direct connectivity fails, both peers keep their outbound VPS mappings alive and exchange chat/file packets through the VPS relay.
6. The relay forwards opaque application payloads between registered peers. The relay should not need to understand file contents.
7. When a peer exits or its registration expires, the VPS removes its endpoint mapping and notifies connected peers.

A relay is the reliable baseline for internet-wide reachability. Hole punching can reduce relay bandwidth when it succeeds. A VPS rendezvous service without a relay fallback will still fail for many NAT/CGNAT combinations.

## 3. Required application changes

The following work is needed before this project can be described as internet-ready.

### Client changes

- Add a configurable VPS hostname/IP and UDP service port; do not hard-code a personal VPS address in source.
- Add registration, lease renewal, deregistration, and reconnect/backoff handling.
- Add a server-mediated peer lookup and presence update.
- Add a relay transport path for chat, DHT, acknowledgements, FEC, file inventory, and file data packets.
- Preserve the existing peer ID/session validation while adding server-side authenticated identity binding.
- Add direct-connect probing only after the relay path works.
- Keep LAN broadcast as an optional fast discovery method for local demonstrations.
- Add connection status output such as `DIRECT`, `RELAYED`, `OFFLINE`, and `RECONNECTING`.

### VPS service changes

- Implement a small UDP rendezvous/relay daemon (or a separately maintained service) on a supported Linux distribution.
- Listen on a documented public UDP port and restrict management access to SSH.
- Maintain a bounded, expiring peer directory keyed by authenticated identity and active session.
- Validate message lengths, protocol versions, peer IDs, rate limits, and destination membership before forwarding.
- Forward only to the registered endpoint for the intended destination; never trust an arbitrary client-supplied IP:port as a relay destination.
- Add rate limits, maximum datagram sizes, connection quotas, abuse controls, and basic operational metrics.
- Provide service logs that avoid recording message/file payloads or private keys.

### Protocol design

A new protocol version should define at least:

- `REGISTER` / `REGISTER_OK`: authenticate a client and establish a time-limited endpoint lease.
- `KEEPALIVE`: refresh a lease and detect dead clients.
- `LOOKUP` / `PEER_ONLINE`: request and announce peer presence.
- `RELAY_DATA`: identify the authenticated source and intended destination, then carry the existing PeerConnect payload.
- `UNREGISTER` / `PEER_OFFLINE`: remove stale presence cleanly.

The server must derive the sender identity from the authenticated registration/session, not trust a sender ID supplied inside an untrusted relay packet. Define replay protection, sequence handling, message size limits, and protocol version negotiation before deployment.

## 4. Security requirements

The current README explicitly describes this as a trusted-LAN project: peers are not authenticated and traffic is not encrypted. Exposing the current UDP ports directly to the internet would make that limitation more serious.

Before public deployment:

- Authenticate peer identities (for example, per-peer public/private keys and signed registration challenges).
- Encrypt peer-to-peer application traffic end-to-end. The relay should forward ciphertext and should not be able to read chat or file contents.
- Authenticate relay control messages and prevent spoofing/replay.
- Apply strict packet validation and rate limits to reduce denial-of-service and malformed-packet risks.
- Keep private keys on clients; never commit secrets, VPS credentials, or private keys to Git.
- Use a firewall to expose only the required service port(s), and restrict SSH to trusted administrator addresses where possible.
- Define how peer IDs are assigned so that two users cannot impersonate the same ID.

**Do not expose the current unauthenticated protocol to the public internet as-is.**

## 5. VPS deployment outline

This is a deployment checklist, not a live deployment:

1. Provision an Ubuntu/Debian Linux VPS with a public IPv4 address and SSH access.
2. Create a non-root service account and install only the required runtime/build dependencies.
3. Deploy the rendezvous/relay service as a systemd unit with automatic restart.
4. Configure the VPS provider firewall and host firewall to allow the chosen UDP service port and restricted SSH.
5. Configure DNS (optional) to point a hostname to the VPS public IP.
6. Configure clients with the VPS hostname and service port.
7. Test two clients from genuinely different networks (for example, one home broadband connection and one mobile network), not two devices on the same router.
8. Verify registration, peer discovery, direct-connect attempt, relay fallback, chat, file transfer, reconnect after network changes, and clean offline detection.
9. Monitor bandwidth, CPU, memory, packet rates, relay errors, and abuse limits.

The VPS needs sufficient bandwidth for relayed file transfers. If all traffic is relayed, the VPS carries both inbound and outbound traffic for every transfer; costs can grow with large files or many peers.

## 6. Acceptance tests

The internet-connectivity work should not be considered complete until all of these pass:

| Test | Expected result |
| --- | --- |
| Two peers on different ISPs | Both register with the VPS and see one another online |
| LAN broadcast disabled | Internet discovery still works through rendezvous |
| Direct UDP path blocked | Relay fallback still carries chat and file packets |
| One peer changes Wi-Fi/mobile network | It re-registers and becomes reachable without restarting all peers |
| Peer closes unexpectedly | Its lease expires and presence becomes offline |
| Invalid or spoofed registration | VPS rejects it |
| Oversized or malformed relay packet | VPS rejects it without crashing |
| File transfer through relay | Download completes and existing SHA-256 verification passes |
| Multiple simultaneous peers | Server enforces quotas and remains responsive |

## 7. Suggested implementation phases

1. **Phase 1 — Server protocol and tests:** specify the registration/relay wire format and build a testable Linux VPS daemon.
2. **Phase 2 — Client rendezvous:** add registration, leases, peer lookup, and connection-state reporting.
3. **Phase 3 — Relay fallback:** route all existing control/chat/file datagrams through the relay when a direct route is unavailable.
4. **Phase 4 — Security hardening:** identity authentication, end-to-end encryption, replay protection, validation, rate limiting.
5. **Phase 5 — NAT traversal optimization:** add coordinated UDP hole punching and retain relay fallback.
6. **Phase 6 — Cross-network validation:** run the acceptance tests on independent ISPs and document actual results.

## 8. References

- libp2p, [What are NATs?](https://libp2p.io/docs/nat-overview) — explains why inbound connections are difficult behind NAT and the available traversal approaches.
- libp2p, [Circuit Relay](https://libp2p.io/docs/circuit-relay) — describes a public relay forwarding connections for peers that cannot accept direct inbound connections.
- libp2p, [Hole Punching](https://libp2p.io/docs/hole-punching) — describes connectivity checks, relay discovery, and coordinated hole punching.
- IETF, [RFC 8656 — TURN](https://www.rfc-editor.org/rfc/rfc8656) — standard relay model for clients behind NAT.

## 9. Repository files reviewed

- `README.md` and `README.txt`: explicitly scope the current demonstration to a shared LAN.
- `udp.c`: broadcast discovery, learned endpoint handling, and direct UDP sends.
- `peer.c`: LAN-oriented discovery status and fixed peer connection flow.
- `peerconnect.h`: fixed peer count and per-peer UDP port definitions.
- `PROTOCOL.txt`: current v2 UDP wire protocol and discovery sequence.

This proposal is intended to guide a safe implementation PR. It does not modify the existing protocol or claim that a VPS has already been configured.
