#ifndef PEERCONNECT_H
#define PEERCONNECT_H

#define __USE_MINGW_ANSI_STDIO 1
#define _WIN32_WINNT 0x0601
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <bcrypt.h>
#include <direct.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <stdint.h>
#include <limits.h>
#include <errno.h>
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>

#define strtok_r strtok_s
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif

// Network limits and starting UDP port.
#define MAX_PEERS 32
#define BASE_PORT 5001
#define BUFFER_SIZE 1024
// Limits for forward error correction (FEC).
#define FEC_MAX_SHARD 400
#define FEC_MAX_MESSAGE 700
// File packet settings and storage limits.
#define PROTOCOL_VERSION 2
#define FILE_MAGIC 0x50434631u
#define FILE_INVENTORY 7
#define FILE_CHUNK_BYTES 16384u
#define FILE_BLOCK_BYTES 1024u
#define MAX_CATALOG 256
#define MAX_FILE_BYTES (256ULL * 1024 * 1024)
#define FILE_DATA_SIZE 512
#define MAX_SHARED_FILES 50
#define MAX_TRANSFERS 8
// Packet types used for file sharing.
#define FILE_ANNOUNCE 1
#define FILE_REQUEST 2
#define FILE_DATA 3
#undef FILE_END
#define FILE_END 4
#define FILE_NACK 5
#define FILE_ACK 6
#define FILE_ACK_COMPLETE_BLOCK UINT_MAX /* blockIndex value for whole-file verified ACK */
// Settings for retrying missing file data.
// Distributed hash table settings.
#define DHT_BUCKETS 5
#define DHT_K 3
#define DHT_RECORDS 256
#define DHT_TTL 3600

// Stores received message parts for FEC recovery.
typedef struct { int active, complete; int sender, destination; unsigned int blockTag; char kind; int totalLength, shardSize; int have[3]; unsigned char shards[3][FEC_MAX_SHARD]; ULONGLONG lastUpdate; } FECSlot;
#pragma pack(push, 1)
// Defines the binary format of a file packet.
typedef struct { uint32_t magic; uint8_t version, type, sender, destination, shard; uint32_t fileId, blockIndex, totalBlocks; uint64_t fileSize, senderSession, destinationSession; uint32_t membership, generation; uint16_t dataLen; unsigned char sourceIndex, sourceCount; char filename[128]; char hash[65]; unsigned char data[FILE_DATA_SIZE]; } FilePacket;
#pragma pack(pop)
#define FILE_HEADER_SIZE ((int)offsetof(FilePacket, data))
_Static_assert(offsetof(FilePacket, data) == 250, "Unexpected PeerConnect file packet header size");
// Stores information about a local shared file.
typedef struct { int used; unsigned int id; char path[MAX_PATH]; char name[128]; char hash[65]; unsigned long long size; } SharedFile;
// Stores a peer contact and its last seen time.
typedef struct { int used; int peer; ULONGLONG lastSeen; } DHTContact;
// Groups routing contacts.
typedef struct { DHTContact contacts[DHT_K]; } DHTBucket;
// Stores file information and its expiration time.
typedef struct { int used; char hash[65]; unsigned int fileId; unsigned long long size; int owner; char name[128]; ULONGLONG expires; } DHTRecord;

// Shared variables defined in the main source file.
extern SOCKET peerSocket;
extern int peerID;
extern volatile LONG running;
extern volatile LONG searchEnabled;
extern int peerStatus[MAX_PEERS + 1];
extern struct sockaddr_in learnedPeerAddress[MAX_PEERS + 1];
extern int learnedPeerAddressValid[MAX_PEERS + 1];
extern ULONGLONG peerLastSeen[MAX_PEERS + 1];
extern int messagesSent, messagesReceived, fecMessagesReceived, fecRecovered;
extern int fileBlocksCompleted, fileBlocksRecovered;
extern int simulatedLossPercent, simulatedDropShard, simulatedPacketsDropped;
extern SharedFile sharedFiles[MAX_SHARED_FILES];
extern CRITICAL_SECTION fileLock, consoleLock, dhtLock;
extern char chatHistory[100][BUFFER_SIZE];
extern int historyCount;
extern DHTBucket dhtBuckets[DHT_BUCKETS];
extern DHTRecord dhtRecords[DHT_RECORDS];
extern unsigned int dhtQueries, dhtStores, dhtHits;

/* UDP and peer discovery */
void getPeerAddress(struct sockaddr_in *address, int id);
void sendToPeer(int id, const char *packet);
void broadcastPacket(const char *packet);
void markPeerActive(int id);
DWORD WINAPI receiveMessages(LPVOID arg);
DWORD WINAPI monitorPeers(LPVOID arg);
void showPeers(void);
void discoverPeers(void);
void startPeerSearch(void);
void stopPeerSearch(void);
void connectToDiscoveredPeer(void);
void testConnection(void);
void networkStatistics(void);

/* Chat and FEC */
void saveHistory(const char *line);
void showHistory(void);
void sendGroupMessage(void);
void sendPrivateMessage(void);
void liveChat(void);
void sendFECMessage(int destination, char kind, const char *message);
void processFEC(const char *packetText);
void processChatAck(const char *packetText);
void monitorChat(void);
void initChat(void);
void cleanupChat(void);
void cleanupStorage(void);
void storagePeerReset(int id);
extern unsigned long long localSession;
extern unsigned long long peerSession[MAX_PEERS+1];
void chatPeerReset(int id, unsigned long long session);
void loadStorage(void);

/* File sharing */
int sha256File(const char *path, char output[65]);
void sendFilePacket(int peer, FilePacket *packet, int dataLength);
void announceSharedFilesToPeer(int peer);
void addRemoteFile(int peer, const FilePacket *packet);
void processFilePacket(const char *raw, int count);
void shareFile(void);
void listSharedFiles(void);
void listRemoteFiles(void);
void downloadFile(int multi);
void monitorFileTransfers(void);
void showStoredChunks(void);
void showReplicationStatus(void);
void resumeStorageRepair(void);
void showChunkLocations(void);
void showDownloadProgress(void);
void verifyDownloads(void);

/* DHT */
void dhtAddContact(int id);
void dhtStoreRecord(int owner, unsigned int fileId, unsigned long long size, const char *hash, const char *name);
void dhtPublishLocalFiles(void);
void dhtLookupFile(const char *hash);
void dhtLookupName(const char *name);
void dhtLookupPrompt(void);
void dhtHandleMessage(char *message, int sender);

/* Main menu */
const char *optionName(int n);
void menu(void);

#endif
