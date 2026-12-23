# Bn-Chat-Bot-V2

A decentralized peer-to-peer (P2P) communication and distributed file-sharing project for EC360 Software Engineering. Peers discover one another over a local network, exchange chat messages, and publish/download files using distributed chunks.

## Features

- LAN peer discovery and direct peer handshakes
- Group and private chat
- Distributed file catalog and chunk placement
- Chunk replication and repair after a peer disconnects
- XOR forward-error correction (FEC) and retransmission for supported data transfers
- SHA-256 integrity verification for downloaded files

## Requirements

- Windows
- MinGW-w64 GCC available on PATH
- Windows PCs on the same LAN for the multi-peer demonstration
- Allow the application through Windows Firewall on private networks

This project uses Winsock and Windows BCrypt APIs; the supplied build command is Windows-specific.

## Build

Open Command Prompt in the repository directory and run:

```bat
build.bat
```

The script compiles the C source modules into peerconnect.exe. You can also build directly:

```bat
gcc -std=c11 -O2 main.c udp.c peer.c chat.c file_sharing.c dht.c security.c -o peerconnect.exe -lws2_32 -liphlpapi -lbcrypt
```

## Run a local multi-peer demonstration

Open a separate Command Prompt window for each peer. Start each instance with a unique ID:

```bat
peerconnect.exe 1
peerconnect.exe 2
peerconnect.exe 3
peerconnect.exe 4
```

At each peer, select **29** to start LAN discovery, then **4** to view discovered peers. Use **31** to perform a direct handshake with another peer ID.

Useful menu options:

| Option | Purpose |
| --- | --- |
| 4 | View known peers |
| 8 | Send a group message |
| 9 | Send a private message |
| 10 | View local chat history |
| 14 | Publish a file or folder |
| 16 | List available files |
| 17 / 18 | Inspect local storage and chunk locations |
| 20 | Download a selected file |
| 21 / 22 | Inspect download progress and verify integrity |
| 29 / 30 | Start / stop discovery |
| 32 / 33 | Check replication / resume storage repair |

For the complete demonstration procedure, file-size limits, environment variables, troubleshooting notes, and storage behavior, see [README.txt](README.txt) and [TERMINAL_TESTS.txt](TERMINAL_TESTS.txt). Wire-format details are documented in [PROTOCOL.txt](PROTOCOL.txt).

## Source layout

| Files | Responsibility |
| --- | --- |
| main.c | Interactive menu and application lifecycle |
| peer.c, peer.h | Peer membership and monitoring |
| udp.c, udp.h | UDP discovery and message dispatch |
| chat.c, chat.h | Chat delivery, acknowledgements, retries, and FEC |
| file_sharing.c, file_sharing.h | File catalog, chunks, replication, repair, and downloads |
| dht.c, dht.h | Distributed hash table and filename lookup |
| security.c, security.h | SHA-256 hashing through Windows BCrypt |
| peerconnect.h | Shared definitions and protocol structures |

## Limitations

This is a trusted-LAN academic project. Peers are not authenticated and network traffic is not encrypted. Firewalls, access-point isolation, NAT, or network policy can prevent peer discovery or communication. All participating peers must use the same protocol version and rebuilt executable.
