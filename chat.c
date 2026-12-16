#include "chat.h"

// Convert binary bytes into hexadecimal text for sending.
void encodeHex(const unsigned char *data, int length, char *output) {
    static const char digits[] = "0123456789ABCDEF";
    int i;
    for (i = 0; i < length; i++) {
        output[i * 2] = digits[(data[i] >> 4) & 0x0F];
        output[i * 2 + 1] = digits[data[i] & 0x0F];
    }
    output[length * 2] = '\0';
}

// Convert one hexadecimal character into a number.
int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

// Convert hexadecimal text back into binary bytes.
int decodeHex(const char *input, unsigned char *output, int byteCount) {
    int i;
    for (i = 0; i < byteCount; i++) {
        int high = hexValue(input[i * 2]);
        int low = hexValue(input[i * 2 + 1]);
        if (high < 0 || low < 0) return 0;
        output[i] = (unsigned char)((high << 4) | low);
    }
    return 1;
}

/* One independent stop-and-wait stream per destination. The sender retains
   each message until the receiver acknowledges it. A session change starts
   a fresh stream; packets addressed to a previous process are rejected. */
typedef struct ChatItem {
    struct ChatItem *next;
    unsigned int seq;
    char kind, message[FEC_MAX_MESSAGE+1];
    ULONGLONG lastSend;
} ChatItem;
static CRITICAL_SECTION chatLock;
static ChatItem *head[MAX_PEERS+1], *tail[MAX_PEERS+1];
static unsigned int sendSeq[MAX_PEERS+1], recvSeq[MAX_PEERS+1];
static FECSlot incoming[MAX_PEERS+1];

void initChat(void) { InitializeCriticalSection(&chatLock); }
static void clearQueue(int p) {
    while(head[p]) { ChatItem *q=head[p]; head[p]=q->next; free(q); }
    tail[p]=NULL;
}
void cleanupChat(void) {
    for(int p=1;p<=MAX_PEERS;p++) clearQueue(p);
    DeleteCriticalSection(&chatLock);
}
void chatPeerReset(int p, unsigned long long session) {
    EnterCriticalSection(&chatLock);
    if(head[p]) printf("\n[CHAT] Peer %d restarted; pending old-session messages discarded.\n",p);
    peerSession[p]=session;
    clearQueue(p); sendSeq[p]=recvSeq[p]=0;
    memset(&incoming[p],0,sizeof(incoming[p]));
    LeaveCriticalSection(&chatLock);
}
void sendFECMessage(int destination, char kind, const char *message) {
    int count=0;
    size_t length=strlen(message);
    if(!length || length>FEC_MAX_MESSAGE) return;
    EnterCriticalSection(&chatLock);
    for(int p=1;p<=MAX_PEERS;p++) {
        ChatItem *q;
        if(p==peerID || !peerStatus[p] || !peerSession[p] || (destination && p!=destination)) continue;
        q=calloc(1,sizeof(*q));
        if(!q) { printf("[CHAT] Queue allocation failed for peer %d.\n",p); continue; }
        q->seq=++sendSeq[p]; q->kind=kind; memcpy(q->message,message,length+1);
        if(tail[p]) tail[p]->next=q; else head[p]=q;
        tail[p]=q; count++;
    }
    LeaveCriticalSection(&chatLock);
    printf("[CHAT] Queued reliable delivery to %d active peer(s).\n",count);
}
static void emitChat(int p,ChatItem *q) {
    unsigned char shards[3][FEC_MAX_SHARD]={{0}};
    char hex[FEC_MAX_SHARD*2+1], packet[BUFFER_SIZE];
    int len=(int)strlen(q->message), n=(len+1)/2;
    for(int j=0;j<n;j++) {
        shards[0][j]=(unsigned char)q->message[j];
        if(j+n<len) shards[1][j]=(unsigned char)q->message[j+n];
        shards[2][j]=shards[0][j]^shards[1][j];
    }
    for(int j=0;j<3;j++) {
        if(simulatedDropShard==j || (simulatedLossPercent>0 && rand()%100<simulatedLossPercent)) {
            InterlockedIncrement((volatile LONG*)&simulatedPacketsDropped); continue;
        }
        encodeHex(shards[j],n,hex);
        snprintf(packet,sizeof(packet),"FEC|%d|%llu|%llu|%u|%d|%c|%d|%d|%s",
                 peerID,localSession,peerSession[p],q->seq,p,q->kind,j,len,hex);
        sendToPeer(p,packet);
    }
}
void monitorChat(void) {
    ULONGLONG now=GetTickCount64();
    EnterCriticalSection(&chatLock);
    for(int p=1;p<=MAX_PEERS;p++) if(head[p] && peerStatus[p]) {
        ChatItem *q=head[p];
        if(!q->lastSend || now-q->lastSend>=500) { q->lastSend=now; emitChat(p,q); }
    }
    LeaveCriticalSection(&chatLock);
}
static void acknowledge(int sender,unsigned int seq,unsigned long long session) {
    char packet[128];
    snprintf(packet,sizeof(packet),"CHAT_ACK|%d|%llu|%llu|%u",peerID,localSession,session,seq);
    sendToPeer(sender,packet);
}
void processChatAck(const char *text) {
    int p; unsigned int seq; unsigned long long src,dst;
    if(sscanf(text,"CHAT_ACK|%d|%llu|%llu|%u",&p,&src,&dst,&seq)!=4 ||
       p<1 || p>MAX_PEERS || p==peerID || src!=peerSession[p] || dst!=localSession) return;
    EnterCriticalSection(&chatLock);
    if(head[p] && head[p]->seq==seq) {
        ChatItem *q=head[p]; head[p]=q->next; if(!head[p]) tail[p]=NULL; free(q);
    }
    LeaveCriticalSection(&chatLock);
}
void processFEC(const char *text) {
    int sender,destination,shard,len,off=0,n; unsigned int seq;
    unsigned long long src,dst; char kind,history[BUFFER_SIZE];
    unsigned char decoded[FEC_MAX_MESSAGE+1]; FECSlot *s;
    if(sscanf(text,"FEC|%d|%llu|%llu|%u|%d|%c|%d|%d|%n",&sender,&src,&dst,&seq,&destination,&kind,&shard,&len,&off)!=8 ||
       sender<1 || sender>MAX_PEERS || sender==peerID || destination!=peerID ||
       src!=peerSession[sender] || !src || dst!=localSession || !seq ||
       (kind!='C'&&kind!='P') || shard<0 || shard>2 || len<1 || len>FEC_MAX_MESSAGE) return;
    n=(len+1)/2; if(strlen(text+off)!=(size_t)n*2) return;
    EnterCriticalSection(&chatLock);
    if(seq<=recvSeq[sender]) { acknowledge(sender,seq,src); goto done; }
    if(seq!=recvSeq[sender]+1) goto done; /* sender will retry after earlier ACK */
    s=&incoming[sender];
    if(s->blockTag!=seq) { memset(s,0,sizeof(*s)); s->blockTag=seq; s->totalLength=len; s->kind=kind; }
    if(s->totalLength!=len || s->kind!=kind || !decodeHex(text+off,s->shards[shard],n)) goto done;
    s->have[shard]=1;
    if(s->have[0]+s->have[1]+s->have[2]<2) goto done;
    if(!s->have[0] || !s->have[1]) {
        int missing=!s->have[0]?0:1;
        for(int j=0;j<n;j++) s->shards[missing][j]=s->shards[1-missing][j]^s->shards[2][j];
        InterlockedIncrement((volatile LONG*)&fecRecovered);
        printf("\n[FEC RECOVERY] Chat sequence %u reconstructed.\n",seq);
    }
    memcpy(decoded,s->shards[0],n); memcpy(decoded+n,s->shards[1],len-n); decoded[len]=0;
    recvSeq[sender]=seq; InterlockedIncrement((volatile LONG*)&fecMessagesReceived);
    snprintf(history,sizeof(history),"Peer %d%s: %s",sender,kind=='P'?" (private)":"",decoded);
    EnterCriticalSection(&consoleLock); printf("\n%s\n",history); LeaveCriticalSection(&consoleLock);
    saveHistory(history);
    acknowledge(sender,seq,src);
done:
    LeaveCriticalSection(&chatLock);
}

/* The main program calls this once after startup. Keep it non-blocking so
   the normal PeerConnect menu remains available. */
// Keep chat startup non-blocking.
void liveChat(void) {
    printf("\n[LIVE CHAT] Ready. Use option 8 for group chat or option 9 for private chat.\n");
}

// Read and send a message to the group.
void sendGroupMessage(void) {
    char message[FEC_MAX_MESSAGE + 1];
    printf("Enter group message (max %d characters): ", FEC_MAX_MESSAGE);
    if (!fgets(message, sizeof(message), stdin)) return;
    message[strcspn(message, "\r\n")] = '\0';
    if (message[0] == '\0') {
        printf("Message cannot be empty.\n");
        return;
    }
    sendFECMessage(0, 'C', message);
    { char line[BUFFER_SIZE]; snprintf(line, sizeof(line), "You (group): %s", message); saveHistory(line); }
    printf("[CHAT] Group message queued (FEC + ACK/retry).\n");
}

// Read a peer ID and send a private message.
void sendPrivateMessage(void) {
    char message[FEC_MAX_MESSAGE + 1];
    char historyLine[BUFFER_SIZE];
    int destination;

    printf("Enter destination Peer ID (1-%d): ", MAX_PEERS);
    if (scanf("%d", &destination) != 1) {
        int ch;
        while ((ch = getchar()) != '\n' && ch != EOF) { }
        printf("Invalid Peer ID.\n");
        return;
    }
    { int ch; while((ch=getchar())!='\n' && ch!=EOF){} }
    if (destination < 1 || destination > MAX_PEERS || destination == peerID) {
        printf("Invalid destination Peer ID.\n");
        return;
    }

    printf("Enter private message (max %d characters): ", FEC_MAX_MESSAGE);
    if (!fgets(message, sizeof(message), stdin)) return;
    message[strcspn(message, "\r\n")] = '\0';
    if (message[0] == '\0') {
        printf("Message cannot be empty.\n");
        return;
    }

    sendFECMessage(destination, 'P', message);
    snprintf(historyLine, sizeof(historyLine), "You -> Peer %d: %s", destination, message);
    saveHistory(historyLine);
    printf("[CHAT] Private message queued for Peer %d (FEC + ACK/retry).\n", destination);
}

// Display saved chat messages.
void showHistory(void) {
    int i;
    printf("\n========== CHAT HISTORY ==========\n");
    if (historyCount == 0) {
        printf("No chat messages yet.\n");
        return;
    }
    for (i = 0; i < historyCount; ++i)
        printf("%d. %s\n", i + 1, chatHistory[i]);
}
