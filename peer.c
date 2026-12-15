#include "peer.h"

// Display the input prompt.
void printPrompt(void) {
    printf("\nPeer %d > ", peerID);
    fflush(stdout);
}

// Save a message in the chat history.
void saveHistory(const char *line) {
    EnterCriticalSection(&consoleLock);
    if (historyCount < 100) {
        strncpy(chatHistory[historyCount], line, BUFFER_SIZE - 1);
        chatHistory[historyCount][BUFFER_SIZE - 1] = '\0';
        historyCount++;
    }
    LeaveCriticalSection(&consoleLock);
}

// Update the status and last seen time of a peer.
void markPeerActive(int id) {
    if (id < 1 || id > MAX_PEERS || id == peerID) return;
    peerLastSeen[id] = GetTickCount64();
    dhtAddContact(id);
    if (!peerStatus[id]) {
        char ip[INET_ADDRSTRLEN] = "unknown";
        peerStatus[id] = 1;
        if (learnedPeerAddressValid[id])
            inet_ntop(AF_INET, &learnedPeerAddress[id].sin_addr, ip, sizeof(ip));
        if (!searchEnabled) return;
        EnterCriticalSection(&consoleLock);
        printf("\n[DEVICE FOUND] Peer %d detected at %s:%d\n", id, ip, BASE_PORT + id - 1);
        printf("[DISCOVERED] PeerConnect %d is online. Select option 31 to connect.\n", id);
        LeaveCriticalSection(&consoleLock);
    }
}

// Monitor peer activity, discovery and file transfers.
DWORD WINAPI monitorPeers(LPVOID arg) {
    char hello[64];
    ULONGLONG lastKeepAlive = 0;
    (void)arg;
    snprintf(hello, sizeof(hello), "HELLO|%d|%llu", peerID, localSession);
    while (InterlockedCompareExchange(&running, 1, 1)) {
        ULONGLONG now = GetTickCount64();
        int i;

        if (InterlockedCompareExchange(&searchEnabled, 1, 1)) {
            broadcastPacket(hello);
            /* Static bootstrap addresses are also contacted while search is on. */
            for (i = 1; i <= MAX_PEERS; ++i) {
                char key[64];
                if (i == peerID) continue;
                snprintf(key, sizeof(key), "PEERCONNECT_PEER_%d", i);
                if (getenv(key)) sendToPeer(i, hello);
            }
        }
        if (now - lastKeepAlive >= 2000) {
            /* Stop scanning broadcasts, but keep already discovered peers alive. */
            for (i = 1; i <= MAX_PEERS; ++i)
                if (i != peerID && peerStatus[i] && learnedPeerAddressValid[i])
                    sendToPeer(i, hello);
            lastKeepAlive = now;
        }

        now = GetTickCount64();
        for (i = 1; i <= MAX_PEERS; i++) {
            ULONGLONG seen=peerLastSeen[i];
            if (i != peerID && peerStatus[i] && now>=seen && now-seen>20000) {
                peerStatus[i] = 0;
                learnedPeerAddressValid[i] = 0;
                /* Membership changes are visible through option 4. */
            }
        }
        for (i=0;i<10 && running;i++) {
            monitorChat();
            EnterCriticalSection(&fileLock);
            monitorFileTransfers();
            LeaveCriticalSection(&fileLock);
            Sleep(100);
        }
    }
    return 0;
}

/* Convert binary shard bytes to hexadecimal so they can safely travel
   inside the text-based UDP packet format. */
// Display the known peers.
void showPeers(void) {
    int i;
    char ip[INET_ADDRSTRLEN];
    printf("\nID\tIP ADDRESS\t\tPORT\tSTATUS\n");
    for (i = 1; i <= MAX_PEERS; i++) {
        if (i == peerID) {
            printf("%d\t(local computer)\t%d\tYOU\n", i, BASE_PORT + i - 1);
        } else if (peerStatus[i] && learnedPeerAddressValid[i]) {
            if (!inet_ntop(AF_INET, &learnedPeerAddress[i].sin_addr, ip, sizeof(ip)))
                strcpy(ip, "unknown");
            printf("%d\t%-20s\t%d\tDISCOVERED\n", i, ip, BASE_PORT + i - 1);
        } else {
            printf("%d\t%-20s\t%d\tNOT FOUND\n", i, "-", BASE_PORT + i - 1);
        }
    }
}

// Enable device discovery.
void startPeerSearch(void) {
    if (InterlockedCompareExchange(&searchEnabled, 1, 1)) {
        printf("[SEARCH] Device search is already running. Select option 30 to stop it.\n");
        return;
    }
    InterlockedExchange(&searchEnabled, 1);
    printf("\n[SEARCH STARTED] Searching the local LAN for PeerConnect peers.\n");
    printf("[SEARCHING] UDP broadcast discovery is active. Select option 30 to stop.\n");
    {
        char hello[64];
        snprintf(hello, sizeof(hello), "HELLO|%d|%llu", peerID, localSession);
        broadcastPacket(hello);
    }
}

// Disable device discovery.
void stopPeerSearch(void) {
    if (!InterlockedCompareExchange(&searchEnabled, 0, 0)) {
        printf("[SEARCH] Device search is already stopped.\n");
        return;
    }
    InterlockedExchange(&searchEnabled, 0);
    printf("\n[SEARCH STOPPED] No more LAN-wide discovery broadcasts will be sent.\n");
    printf("[CONNECTIONS] Previously discovered peers remain active; keep-alive messages continue.\n");
}

// Start the peer discovery operation.
void discoverPeers(void) {
    startPeerSearch();
    Sleep(300);
    showPeers();
}

// Connect to a peer selected by the user.
void connectToDiscoveredPeer(void) {
    int destination;
    char hello[64];
    ULONGLONG previousSeen;
    int waited;

    showPeers();
    printf("\nEnter discovered Peer ID to connect to: ");
    if (scanf("%d", &destination) != 1) {
        int ch;
        while ((ch = getchar()) != '\n' && ch != EOF) { }
        printf("Invalid Peer ID.\n");
        return;
    }
    { int ch; while ((ch=getchar()) != '\n' && ch != EOF) {} }
    if (destination < 1 || destination > MAX_PEERS || destination == peerID) {
        printf("Invalid destination Peer ID.\n");
        return;
    }
    if (!peerStatus[destination] || !learnedPeerAddressValid[destination]) {
        printf("Peer %d has not been discovered yet. Start search (option 29) first.\n", destination);
        return;
    }

    previousSeen = peerLastSeen[destination];
    snprintf(hello, sizeof(hello), "HELLO|%d|%llu", peerID, localSession);
    printf("[CONNECTING] Sending UDP handshake to Peer %d...\n", destination);
    sendToPeer(destination, hello);

    for (waited = 0; waited < 60; ++waited) {
        Sleep(100);
        if (waited % 10 == 9 && running) sendToPeer(destination, hello);
        if (peerLastSeen[destination] != previousSeen) {
            printf("[CONNECTED] Handshake completed with Peer %d at ", destination);
            {
                char ip[INET_ADDRSTRLEN] = "unknown";
                inet_ntop(AF_INET, &learnedPeerAddress[destination].sin_addr, ip, sizeof(ip));
                printf("%s:%d\n", ip, BASE_PORT + destination - 1);
            }
            return;
        }
    }
    printf("[CONNECTION FAILED] Peer %d did not reply. Check its app, LAN and firewall.\n", destination);
}
// Send a connection test to a peer.
void testConnection(void) {
    int destination;
    char packet[64];
    printf("Peer ID to ping: ");
    if (scanf("%d", &destination) != 1) { while (getchar() != '\n'); return; }
    while (getchar() != '\n');
    if (destination < 1 || destination > MAX_PEERS || destination == peerID) {
        printf("Invalid Peer ID.\n"); return;
    }
    snprintf(packet, sizeof(packet), "PING|%d|%llu", peerID, localSession);
    sendToPeer(destination, packet);
    printf("Ping sent to Peer %d.\n", destination);
}

// Display network and recovery counters.
void networkStatistics(void) {
    printf("\n========== NETWORK STATISTICS ==========\n");
    printf("Datagrams sent: %d\n", messagesSent);
    printf("Datagrams received: %d\n", messagesReceived);
    printf("FEC messages reconstructed: %d\n", fecRecovered);
    printf("FEC messages completed: %d\n", fecMessagesReceived);
    printf("File blocks completed: %d\n", fileBlocksCompleted);
    printf("File blocks recovered by XOR FEC: %d\n", fileBlocksRecovered);
    printf("Simulated outgoing FEC/file packets dropped: %d\n", simulatedPacketsDropped);
    printf("Configured random loss: %d%% | Forced dropped shard: %d\n",
           simulatedLossPercent, simulatedDropShard);
}
