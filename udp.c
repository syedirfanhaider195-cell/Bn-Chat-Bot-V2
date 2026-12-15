#include "udp.h"

// Get the network address and UDP port of a peer.
void getPeerAddress(struct sockaddr_in *address, int id) {
    char key[64]; const char *ip;
    memset(address, 0, sizeof(*address)); address->sin_family = AF_INET;
    address->sin_port = htons(BASE_PORT + id - 1);
    if (id >= 1 && id <= MAX_PEERS && learnedPeerAddressValid[id]) {
        *address = learnedPeerAddress[id];
        address->sin_port = htons(BASE_PORT + id - 1);
        return;
    }
    /* Optional static bootstrap override; normally addresses are learned
       automatically from incoming UDP HELLO/WELCOME/PEER packets. */
    snprintf(key,sizeof(key),"PEERCONNECT_PEER_%d",id);
    ip=getenv(key);
    if (ip && *ip && inet_pton(AF_INET,ip,&address->sin_addr)==1) return;
    address->sin_addr.s_addr=htonl(INADDR_LOOPBACK);
}
// Remember the address of a peer from an incoming packet.
static void learnPeerEndpoint(int id, const struct sockaddr_in *from) {
    if (id < 1 || id > MAX_PEERS || id == peerID || !from) return;
    learnedPeerAddress[id] = *from;
    learnedPeerAddress[id].sin_port = htons(BASE_PORT + id - 1);
    learnedPeerAddressValid[id] = 1;
}

// Send a text packet to a specific peer.
void sendToPeer(int id, const char *packet) {
    struct sockaddr_in address;
    char wire[BUFFER_SIZE];
    int n = snprintf(wire, sizeof(wire), "PC2|%s", packet);
    if (n < 0 || n >= (int)sizeof(wire)) return;
    if (id < 1 || id > MAX_PEERS || id == peerID) return;
    getPeerAddress(&address, id);
    if (sendto(peerSocket, wire, n, 0,
               (struct sockaddr *)&address, sizeof(address)) != SOCKET_ERROR) {
        InterlockedIncrement((volatile LONG *)&messagesSent);
    }
}
// Send a discovery packet across available network addresses.
void broadcastPacket(const char *packet) {
    int i;
    struct sockaddr_in dst;
    ULONG len = 0;
    PIP_ADAPTER_INFO info, a;
    char wire[BUFFER_SIZE];
    int n = snprintf(wire, sizeof(wire), "PC2|%s", packet);
    if (n < 0 || n >= (int)sizeof(wire)) return;

    /* Local peers and LAN peers are both supported. */
    for (i=1;i<=MAX_PEERS;i++) if(i!=peerID) sendToPeer(i,packet);
    /* Fallback: original limited broadcast. */
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_addr.s_addr = htonl(INADDR_BROADCAST);
    for (i = 1; i <= MAX_PEERS; i++) {
        if (i == peerID) continue;
        dst.sin_port = htons(BASE_PORT + i - 1);
        if (sendto(peerSocket, wire, n, 0,
                   (struct sockaddr *)&dst, sizeof(dst)) != SOCKET_ERROR)
            InterlockedIncrement((volatile LONG *)&messagesSent);
    }

    /* CHANGED: per-adapter subnet-directed broadcast. */
    GetAdaptersInfo(NULL, &len);
    if (len == 0) return;
    info = (PIP_ADAPTER_INFO)malloc(len);
    if (!info) return;
    if (GetAdaptersInfo(info, &len) == NO_ERROR) {
        for (a = info; a; a = a->Next) {
            PIP_ADDR_STRING ip;
            for (ip = &a->IpAddressList; ip; ip = ip->Next) {
                struct in_addr addr, mask;
                if (inet_pton(AF_INET, ip->IpAddress.String, &addr) != 1 ||
                    inet_pton(AF_INET, ip->IpMask.String, &mask) != 1 ||
                    addr.s_addr == 0) continue;
                dst.sin_addr.s_addr = addr.s_addr | ~mask.s_addr;
                for (i = 1; i <= MAX_PEERS; i++) {
                    if (i == peerID) continue;
                    dst.sin_port = htons(BASE_PORT + i - 1);
                    if (sendto(peerSocket, wire, n, 0,
                               (struct sockaddr *)&dst, sizeof(dst)) != SOCKET_ERROR)
                        InterlockedIncrement((volatile LONG *)&messagesSent);
                }
            }
        }
    }
    free(info);
}

// Share known peer information with another peer.
static void announceKnownPeersTo(int destination) {
    int i; char packet[128], ip[INET_ADDRSTRLEN];
    for (i = 1; i <= MAX_PEERS; ++i) {
        if (i != peerID && i != destination && peerStatus[i] && learnedPeerAddressValid[i]) {
            if (!inet_ntop(AF_INET, &learnedPeerAddress[i].sin_addr, ip, sizeof(ip))) continue;
            snprintf(packet, sizeof(packet), "PEER|%d|%s", i, ip);
            sendToPeer(destination, packet);
        }
    }
}


// Receive UDP packets and pass them to the correct handler.
DWORD WINAPI receiveMessages(LPVOID arg) {
    char buffer[BUFFER_SIZE];
    (void)arg;
    while (InterlockedCompareExchange(&running, 1, 1)) {
        struct sockaddr_in from;
        int fromLength = sizeof(from), newPeer=0;
        int count = recvfrom(peerSocket, buffer, BUFFER_SIZE - 1, 0,
                             (struct sockaddr *)&from, &fromLength);
        if (count == SOCKET_ERROR) {
            if (!InterlockedCompareExchange(&running, 1, 1)) break;
            continue;
        }
        buffer[count] = '\0';
        InterlockedIncrement((volatile LONG *)&messagesReceived);
        if (count >= 4) {
            uint32_t packetMagic;
            memcpy(&packetMagic, buffer, sizeof(packetMagic));
            if (ntohl(packetMagic) == FILE_MAGIC) {
                processFilePacket(buffer, count);
                continue;
            }
        }
        if (count < 4 || memcmp(buffer,"PC2|",4)) continue;
        memmove(buffer,buffer+4,(size_t)(count-3));
        if (!strncmp(buffer,"HELLO|",6) || !strncmp(buffer,"WELCOME|",8)) {
            int id=0; unsigned long long session=0;
            if (sscanf(strchr(buffer,'|')+1,"%d|%llu",&id,&session)!=2 ||
                id<1 || id>MAX_PEERS || id==peerID || !session) continue;
            if (peerSession[id] && session < peerSession[id]) continue;
            newPeer=(peerSession[id]!=session || !peerStatus[id]);
            if (peerSession[id]!=session) {
                storagePeerReset(id);
                chatPeerReset(id,session);
            }
            learnPeerEndpoint(id,&from);
        }
        if (strncmp(buffer, "HELLO|", 6) == 0) {
            int id = atoi(buffer + 6);
            if (id >= 1 && id <= MAX_PEERS && id != peerID) {
                markPeerActive(id);
                /* HELLO is answered with WELCOME, never another HELLO. */
                {
                    char reply[64];
                    snprintf(reply, sizeof(reply), "WELCOME|%d|%llu", peerID, localSession);
                    sendToPeer(id, reply);
                    if(newPeer){announceKnownPeersTo(id);announceSharedFilesToPeer(id);}
                }
            }
        } else if (strncmp(buffer, "WELCOME|", 8) == 0) {
            int id = atoi(buffer + 8); markPeerActive(id);
            if(newPeer){announceKnownPeersTo(id);announceSharedFilesToPeer(id);}
        } else if (strncmp(buffer, "PEER|", 5) == 0) {
            char *sep = strchr(buffer + 5, '|');
            if (sep) {
                int id;
                struct sockaddr_in known;
                *sep++ = '\0';
                id = atoi(buffer + 5);
                memset(&known, 0, sizeof(known));
                known.sin_family = AF_INET;
                known.sin_port = htons(BASE_PORT + id - 1);
                if (id >= 1 && id <= MAX_PEERS && id != peerID && !peerStatus[id] && inet_pton(AF_INET, sep, &known.sin_addr) == 1) {
                    learnedPeerAddress[id] = known;
                    learnedPeerAddressValid[id] = 1;
                    { char hello[64]; snprintf(hello, sizeof(hello), "HELLO|%d|%llu", peerID, localSession); sendToPeer(id, hello); }
                }
            }
        } else if (strncmp(buffer, "DHT_", 4) == 0) {
            int sender = 0; char *end = strchr(buffer, '|');
            if (end) { char *p = end + 1; sender = atoi(p); }
            dhtHandleMessage(buffer, sender > 0 ? sender : 1);
        } else if (strncmp(buffer, "FEC|", 4) == 0) {
            processFEC(buffer);
        } else if (strncmp(buffer, "CHAT_ACK|", 9) == 0) {
            processChatAck(buffer);
        } else if (strncmp(buffer, "PING|", 5) == 0) {
            int id=0; unsigned long long session=0; char reply[64];
            if(sscanf(buffer+5,"%d|%llu",&id,&session)!=2 || id<1||id>MAX_PEERS||id==peerID||session!=peerSession[id]||!session) continue;
            markPeerActive(id);
            snprintf(reply, sizeof(reply), "PONG|%d|%llu", peerID,localSession);
            sendToPeer(id, reply);
        } else if (strncmp(buffer, "PONG|", 5) == 0) {
            int id=0; unsigned long long session=0;
            if(sscanf(buffer+5,"%d|%llu",&id,&session)!=2 || id<1||id>MAX_PEERS||id==peerID||session!=peerSession[id]||!session) continue;
            markPeerActive(id);
            EnterCriticalSection(&consoleLock);
            printf("\n[ONLINE] Peer %d replied to ping.\n", id);
            LeaveCriticalSection(&consoleLock);
        } else if (strncmp(buffer, "LEAVE|", 6) == 0) {
            int id=0; unsigned long long session=0;
            if(sscanf(buffer+6,"%d|%llu",&id,&session)==2 && id>=1&&id<=MAX_PEERS&&id!=peerID&&session&&session==peerSession[id]) {
                if(!peerStatus[id])continue;
                peerStatus[id] = 0;
                peerLastSeen[id] = 0;
                EnterCriticalSection(&consoleLock);
                printf("\n[DISCONNECTED] PeerConnect %d has left.\n", id);
                LeaveCriticalSection(&consoleLock);
            }
        }
    }
    return 0;
}
