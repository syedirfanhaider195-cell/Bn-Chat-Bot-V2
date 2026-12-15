#include "peerconnect.h"

// Shared socket and network state.
SOCKET peerSocket = INVALID_SOCKET;
unsigned long long localSession;
unsigned long long peerSession[MAX_PEERS+1];
int peerID = 0;
volatile LONG running = 1;
volatile LONG searchEnabled = 0;
int peerStatus[MAX_PEERS + 1] = {0};
struct sockaddr_in learnedPeerAddress[MAX_PEERS + 1];
int learnedPeerAddressValid[MAX_PEERS + 1] = {0};
ULONGLONG peerLastSeen[MAX_PEERS + 1] = {0};
int messagesSent = 0, messagesReceived = 0;
int fecMessagesReceived = 0, fecRecovered = 0;
int fileBlocksCompleted = 0, fileBlocksRecovered = 0;
int simulatedLossPercent = 0, simulatedDropShard = -1, simulatedPacketsDropped = 0;
SharedFile sharedFiles[MAX_SHARED_FILES];
CRITICAL_SECTION fileLock, consoleLock, dhtLock;
char chatHistory[100][BUFFER_SIZE];
int historyCount = 0;
DHTBucket dhtBuckets[DHT_BUCKETS];
DHTRecord dhtRecords[DHT_RECORDS];
unsigned int dhtQueries = 0, dhtStores = 0, dhtHits = 0;

// Return the name of the selected menu option.
const char *optionName(int n) {
    static const char *names[34] = {"", "Start Server", "Start Client", "Discover Peers", "View Active Peers",
    "View Peer Details", "Join Network", "Leave Network", "Send Group Message", "Send Private Message",
    "View Chat History", "Send FEC Message", "View FEC Status", "View FEC Recovery Statistics",
    "Share File/Folder", "View Shared Files", "View Available Files", "View Stored Chunks", "View Chunk Locations",
    "Download File", "Multi-Source Download", "View Download Progress", "Verify File Integrity",
    "View Network Statistics", "View Connected Clients", "Test Peer Connection", "Exit", "Hash Table Search by Filename", "Hash Table Statistics", "Start Device Search", "Stop Device Search", "Connect to Discovered Peer", "Check Replication Status", "Resume Storage Repair"};
    return (n >= 1 && n <= 33) ? names[n] : "Invalid option";
}

// Display all available menu options.
void menu(void) {
    printf("\n============================================\n");
    printf("          PEERCONNECT P2P SYSTEM\n");
    printf("============================================\n");
    printf("Peer ID: %d | UDP Port: %d | Hash Table search enabled\n", peerID, BASE_PORT + peerID - 1);
    printf("1. Start Server                 2. Start Client\n");
    printf("3. Discover Peers               4. View Active Peers\n");
    printf("5. View Peer Details            6. Join Network\n");
    printf("7. Leave Network                8. Send Group Message\n");
    printf("9. Send Private Message        10. View Chat History\n");
    printf("11. Send FEC Message          12. View FEC Status\n");
    printf("13. View FEC Recovery Stats   14. Share File/Folder\n");
    printf("15. View Shared Files          16. View Available Files\n");
    printf("17. View Stored Chunks         18. View Chunk Locations\n");
    printf("19. Download File              20. Multi-Source Download\n");
    printf("21. View Download Progress     22. Verify File Integrity\n");
    printf("23. Network Statistics         24. Connected Clients\n");
    printf("25. Test Peer Connection       26. Exit\n");
    printf("27. Hash Table Search by Filename\n");
    printf("28. Hash Table Statistics\n");
    printf("29. Start Device Search\n");
    printf("30. Stop Device Search\n");
    printf("31. Connect to Discovered Peer\n32. Check Replication Status\n33. Resume Storage Repair\n");
    printf("============================================\n");
    printf("Enter option: ");
}

// Set up networking, start background threads and handle menu choices.
int main(int argc, char *argv[]) {
    WSADATA wsa;
    struct sockaddr_in local;
    HANDLE receiver, monitor;
    DWORD timeout = 500;
    int choice;

    if (argc != 2) { printf("Usage: peerconnect.exe [1-%d]\n",MAX_PEERS); return 1; }
    peerID = atoi(argv[1]);
    if (peerID < 1 || peerID > MAX_PEERS) { printf("Peer ID must be 1-%d.\n",MAX_PEERS); return 1; }

    /* Read optional packet-loss test settings from environment variables. */
    {
        const char *lossText = getenv("PEERCONNECT_LOSS_PERCENT");
        const char *shardText = getenv("PEERCONNECT_DROP_SHARD");
        if (lossText) {
            int value = atoi(lossText);
            if (value >= 0 && value <= 100) simulatedLossPercent = value;
        }
        if (shardText) {
            int value = atoi(shardText);
            if (value >= 0 && value <= 2) simulatedDropShard = value;
        }
        srand((unsigned int)time(NULL) ^ (unsigned int)peerID);
    }

    { FILETIME ft; ULARGE_INTEGER u; GetSystemTimeAsFileTime(&ft); u.LowPart=ft.dwLowDateTime; u.HighPart=ft.dwHighDateTime; localSession=u.QuadPart; }
    initChat();
    // Initialize locks to protect shared data.
    InitializeCriticalSection(&consoleLock);
    InitializeCriticalSection(&fileLock);
    InitializeCriticalSection(&dhtLock);
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { printf("Winsock startup failed.\n"); DeleteCriticalSection(&fileLock); DeleteCriticalSection(&consoleLock); return 1; }

    // Create a UDP socket for peer communication.
    peerSocket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (peerSocket == INVALID_SOCKET) { printf("Socket creation failed.\n"); WSACleanup(); DeleteCriticalSection(&fileLock); DeleteCriticalSection(&consoleLock); return 1; }
    {
        int socketBufferSize = 4 * 1024 * 1024;
        if (setsockopt(peerSocket, SOL_SOCKET, SO_RCVBUF, (const char *)&socketBufferSize, sizeof(socketBufferSize)) == SOCKET_ERROR)
            fprintf(stderr, "setsockopt(SO_RCVBUF) failed\n");
        if (setsockopt(peerSocket, SOL_SOCKET, SO_SNDBUF, (const char *)&socketBufferSize, sizeof(socketBufferSize)) == SOCKET_ERROR)
            fprintf(stderr, "setsockopt(SO_SNDBUF) failed\n");
    }
    setsockopt(peerSocket, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof(timeout));
    { int broadcastEnabled = 1;
      if (setsockopt(peerSocket, SOL_SOCKET, SO_BROADCAST, (const char *)&broadcastEnabled, sizeof(broadcastEnabled)) == SOCKET_ERROR)
          fprintf(stderr, "SO_BROADCAST failed\n");
    }
    /* CHANGED: Windows reports ICMP "port unreachable" from dead peers as a
       recvfrom() error (WSAECONNRESET). Turn that off for this UDP socket. */
    { DWORD bytesReturned = 0; BOOL newBehavior = FALSE;
      WSAIoctl(peerSocket, SIO_UDP_CONNRESET, &newBehavior, sizeof(newBehavior),
               NULL, 0, &bytesReturned, NULL, NULL);
    }
    // Set the local address and port before binding.
    memset(&local, 0, sizeof(local));
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    local.sin_port = htons(BASE_PORT + peerID - 1);
    if (bind(peerSocket, (struct sockaddr *)&local, sizeof(local)) == SOCKET_ERROR) {
        printf("Port %d is already in use. Close the old PeerConnect process.\n", BASE_PORT + peerID - 1);
        closesocket(peerSocket); WSACleanup(); DeleteCriticalSection(&fileLock); DeleteCriticalSection(&consoleLock); return 1;
    }

    // Restore this peer's durable chunk inventory before advertising it.
    loadStorage();
    // Start separate threads for receiving and monitoring.
    receiver = CreateThread(NULL, 0, receiveMessages, NULL, 0, NULL);
    monitor = CreateThread(NULL, 0, monitorPeers, NULL, 0, NULL);
    if (!receiver || !monitor) {
        printf("Could not create background threads.\n");
        InterlockedExchange(&running, 0); closesocket(peerSocket);
        if (receiver) { WaitForSingleObject(receiver, 1000); CloseHandle(receiver); }
        if (monitor) { WaitForSingleObject(monitor, 1000); CloseHandle(monitor); }
        WSACleanup(); DeleteCriticalSection(&fileLock); DeleteCriticalSection(&consoleLock); return 1;
    }

    printf("\nPeerConnect %d started on UDP port %d.\n", peerID, BASE_PORT + peerID - 1);
    printf("[DEVICE SEARCH] Ready. Select option 29 to start searching for other PeerConnect devices.\n");
    printf("[DEVICE SEARCH] Select option 30 to stop searching and option 31 to connect to a discovered peer.\n");
    if (simulatedDropShard >= 0)
        printf("[TEST MODE] Always dropping shard %d of every FEC message and file block.\n", simulatedDropShard);
    if (simulatedLossPercent > 0)
        printf("[TEST MODE] Random FEC/file-data packet loss: %d%%.\n", simulatedLossPercent);
    printf("UDP listener and Kademlia-inspired DHT are running. Device scanning is controlled from the menu.\n");
    printf("Peer IP addresses are learned automatically from incoming UDP packets.\n");
    printf("For different LANs/the public Internet, configure bootstrap/NAT traversal or a relay.\n");
    liveChat();

    // Keep showing the menu while the program is running.
    while (InterlockedCompareExchange(&running, 1, 1)) {
        menu();
        if (scanf("%d", &choice) != 1) {
            if(feof(stdin)){ InterlockedExchange(&running,0); break; }
            int ch; while ((ch = getchar()) != '\n' && ch != EOF) { }
            printf("Please enter a number from 1 to 33.\n"); continue;
        }
        { int ch; while((ch=getchar())!='\n' && ch!=EOF){} }
        printf("\n[SELECTED] Option %d: %s\n", choice, optionName(choice));
        switch (choice) {
            case 1: printf("This peer's UDP listener is already running.\n"); break;
            case 2: printf("Peer client is ready.\n"); break;
            case 3: case 6: startPeerSearch(); break;
            case 4: case 5: case 24: showPeers(); break;
            case 7: InterlockedExchange(&running, 0); break;
            case 8: sendGroupMessage(); break;
            case 9: case 11: sendPrivateMessage(); break;
            case 10: showHistory(); break;
            case 12: printf("FEC messages completed: %d | Reconstructed: %d\n", fecMessagesReceived, fecRecovered); break;
            case 13: printf("FEC recovery count: %d\n", fecRecovered); break;
            case 14: shareFile(); break;
            case 15: listSharedFiles(); break;
            case 16: listRemoteFiles(); break;
            case 17: showStoredChunks(); break;
            case 18: showChunkLocations(); break;
            case 19: downloadFile(0); break;
            case 20: downloadFile(1); break;
            case 21: showDownloadProgress(); break;
            case 22: verifyDownloads(); break;
            case 23: networkStatistics(); break;
            case 25: testConnection(); break;
            case 26: InterlockedExchange(&running, 0); break;
            case 27: dhtLookupPrompt(); break;
            case 28: { int i,contacts=0,records=0; for(i=0;i<DHT_BUCKETS;i++){int j;for(j=0;j<DHT_K;j++)if(dhtBuckets[i].contacts[j].used)contacts++;}for(i=0;i<DHT_RECORDS;i++)if(dhtRecords[i].used)records++;printf("\nHash Table: XOR routing buckets=%d | contacts=%d | records=%d | searches=%u | stores=%u | hits=%u\n",DHT_BUCKETS,contacts,records,dhtQueries,dhtStores,dhtHits);break; }
            case 29: startPeerSearch(); break;
            case 30: stopPeerSearch(); break;
            case 31: connectToDiscoveredPeer(); break;
            case 32: showReplicationStatus(); break;
            case 33: resumeStorageRepair(); break;
            default: printf("Invalid option. Select 1-33.\n"); break;
        }
    }

    {
        char leave[64];
        snprintf(leave, sizeof(leave), "LEAVE|%d|%llu", peerID, localSession);
        broadcastPacket(leave);
    }
    Sleep(100);
    closesocket(peerSocket);
    WaitForSingleObject(receiver, INFINITE);
    WaitForSingleObject(monitor, INFINITE);
    CloseHandle(receiver); CloseHandle(monitor);
    WSACleanup();
    cleanupStorage();
    cleanupChat();
    DeleteCriticalSection(&dhtLock);
    DeleteCriticalSection(&fileLock);
    DeleteCriticalSection(&consoleLock);
    printf("\nPeerConnect %d closed.\n", peerID);
    return 0;
}
