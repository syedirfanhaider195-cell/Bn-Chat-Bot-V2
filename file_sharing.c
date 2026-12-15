#include "file_sharing.h"
#include <ctype.h>

/* Each stored chunk is a separate 16 KiB file (last chunk can be shorter).
   Transfers use 1 KiB blocks, each sent as two 512-byte shards and XOR parity.
   Inventory is a per-peer bitmap of COMPLETE chunks, never whole-file claims.
   All storage state is serialized by fileLock. */
#define BLOCKS_PER_CHUNK (FILE_CHUNK_BYTES/FILE_BLOCK_BYTES)
#define INVENTORY_BITS (FILE_DATA_SIZE*8u)
#define INVENTORY_PAGES ((MAX_FILE_BYTES/FILE_CHUNK_BYTES+INVENTORY_BITS-1)/INVENTORY_BITS)
#define REQUEST_BUDGET 128
#define MAX_INFLIGHT_CHUNKS 32
#define INVENTORY_INTERVAL 1000ULL
#define INVENTORY_FRESH 15000ULL
#define RETRY_MS 600ULL
#define VIEW_STABLE_MS 8000ULL

typedef struct {
    unsigned char have[BLOCKS_PER_CHUNK]; /* bits for D1/D2/parity */
    unsigned char data[FILE_CHUNK_BYTES];
    unsigned char parity[FILE_CHUNK_BYTES/2];
    ULONGLONG last[BLOCKS_PER_CHUNK];
    unsigned int attempt[BLOCKS_PER_CHUNK];
    unsigned int complete;
} PartialChunk;
typedef struct {
    unsigned char *bits;
    ULONGLONG seen[INVENTORY_PAGES];
    uint32_t view[INVENTORY_PAGES], gen[INVENTORY_PAGES];
} Inventory;
typedef struct {
    int used, owner, announcedReady, metadataSaved;
    unsigned int id, chunks, blocks, cursor;
    unsigned long long size;
    char name[128], hash[65];
    unsigned char *local;
    PartialChunk **partial;
    Inventory peers[MAX_PEERS+1];
} Catalog;
typedef struct {
    Catalog *file;
    FILE *fp;
    unsigned char *done;
    unsigned int completed, cursor;
    uint32_t sourceMask;
    PartialChunk **partial;
    char path[MAX_PATH];
    int verified;
} Download;
static Catalog catalog[MAX_CATALOG];
static Download downloads[MAX_TRANSFERS];
static unsigned int catalogCursor, downloadCursor;
static uint32_t currentView, generation;
static ULONGLONG viewSince, lastInventory;
static int storagePaused;

static int bit(const unsigned char *a,unsigned int i) { return a && (a[i/8]&(1u<<(i%8))); }
static void putbit(unsigned char *a,unsigned int i,int v) {
    if(v) a[i/8]|=(unsigned char)(1u<<(i%8)); else a[i/8]&=(unsigned char)~(1u<<(i%8));
}
static uint32_t peerBit(int p) { return UINT32_C(1)<<(p-1); }
static uint32_t view(void) {
    uint32_t v=peerBit(peerID);
    for(int p=1;p<=MAX_PEERS;p++) if(p!=peerID && peerStatus[p] && peerSession[p]) v|=peerBit(p);
    return v;
}
static int countBits(uint32_t v) { int n=0; while(v){n++;v&=v-1;} return n; }
static uint32_t targets(Catalog *f,unsigned int c,uint32_t v) {
    int ids[MAX_PEERS],n=0;
    for(int p=1;p<=MAX_PEERS;p++) if(v&peerBit(p)) ids[n++]=p;
    if(n<2) return v;
    unsigned int k=(c+f->id)%((unsigned int)n);
    return peerBit(ids[k])|peerBit(ids[(k+1)%n]);
}
static unsigned int chunkLen(Catalog *f,unsigned int c) {
    unsigned long long left=f->size-(unsigned long long)c*FILE_CHUNK_BYTES;
    return (unsigned int)(left>FILE_CHUNK_BYTES?FILE_CHUNK_BYTES:left);
}
static unsigned int chunkBlocks(Catalog *f,unsigned int c) { return (chunkLen(f,c)+FILE_BLOCK_BYTES-1)/FILE_BLOCK_BYTES; }
static unsigned int bitmapLen(Catalog *f) { return (f->chunks+7)/8; }
static unsigned int pages(Catalog *f) { return (bitmapLen(f)+FILE_DATA_SIZE-1)/FILE_DATA_SIZE; }
static int validHash(const char *s) {
    if(s[64] || strlen(s)!=64) return 0;
    for(int i=0;i<64;i++) if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f'))) return 0;
    return 1;
}
static void chunkPath(Catalog *f,unsigned int c,char out[MAX_PATH]) {
    snprintf(out,MAX_PATH,"peer_%d_store/chunk_%.64s_%u.chk",peerID,f->hash,c);
}
/* Append a self-contained record before writing any durable chunk. On restart,
   only complete, correctly sized .chk files are advertised. */
static int persistEntry(Catalog *f,int owner) {
    char dir[40],path[MAX_PATH]; FILE *fp; int ok;
    if(f->metadataSaved && !owner)return 1;
    snprintf(dir,sizeof(dir),"peer_%d_store",peerID);_mkdir(dir);
    snprintf(path,sizeof(path),"%s/catalog.txt",dir);
    fp=fopen(path,"a");if(!fp)return 0;
    ok=fprintf(fp,"PC2|%llu|%s|%d|%s\n",f->size,f->hash,owner,f->name)>0;
    if(fclose(fp)!=0)ok=0;
    if(ok)f->metadataSaved=1;
    return ok;
}
static int writeChunk(Catalog *f,unsigned int c,const unsigned char *data) {
    char path[MAX_PATH],temp[MAX_PATH+8]; FILE *fp; int ok;
    if(!persistEntry(f,0))return 0;
    chunkPath(f,c,path);snprintf(temp,sizeof(temp),"%s.part",path);
    fp=fopen(temp,"wb");if(!fp)return 0;
    ok=fwrite(data,1,chunkLen(f,c),fp)==chunkLen(f,c);
    if(fclose(fp)!=0)ok=0;
    if(ok){remove(path);ok=rename(temp,path)==0;}
    if(!ok)remove(temp);else putbit(f->local,c,1);
    return ok;
}
static int readChunk(Catalog *f,unsigned int c,unsigned char *data) {
    char path[MAX_PATH]; FILE *fp; int ok;
    if(!bit(f->local,c)) return 0;
    chunkPath(f,c,path); fp=fopen(path,"rb");
    if(!fp) { putbit(f->local,c,0); return 0; }
    ok=fread(data,1,chunkLen(f,c),fp)==chunkLen(f,c); fclose(fp);
    if(!ok) putbit(f->local,c,0);
    return ok;
}
static void dropChunk(Catalog *f,unsigned int c) {
    char path[MAX_PATH]; chunkPath(f,c,path);
    if(remove(path)==0 || errno==ENOENT) putbit(f->local,c,0);
}
static Catalog *lookup(const char *hash) {
    for(int i=0;i<MAX_CATALOG;i++) if(catalog[i].used&&!strcmp(catalog[i].hash,hash)) return &catalog[i];
    return NULL;
}
static Catalog *registerFile(const FilePacket *p) {
    Catalog *f;
    if(!validHash(p->hash)||p->filename[127]||!p->filename[0]||strpbrk(p->filename,"|\r\n")||!p->fileSize||p->fileSize>MAX_FILE_BYTES) return NULL;
    f=lookup(p->hash);
    if(f) return f->size==p->fileSize?f:NULL;
    for(int i=0;i<MAX_CATALOG;i++) if(!catalog[i].used) {
        f=&catalog[i]; memset(f,0,sizeof(*f));
        f->size=p->fileSize; f->chunks=(unsigned int)((f->size+FILE_CHUNK_BYTES-1)/FILE_CHUNK_BYTES);
        f->blocks=(unsigned int)((f->size+FILE_BLOCK_BYTES-1)/FILE_BLOCK_BYTES);
        { char key[9]; memcpy(key,p->hash,8); key[8]=0; f->id=(unsigned int)strtoul(key,NULL,16); }
        memcpy(f->hash,p->hash,65); memcpy(f->name,p->filename,128);
        f->local=calloc(bitmapLen(f),1); f->partial=calloc(f->chunks,sizeof(*f->partial));
        if(!f->local||!f->partial) { free(f->local);free(f->partial);memset(f,0,sizeof(*f));return NULL; }
        f->used=1; return f;
    }
    return NULL;
}
static void rememberPublication(Catalog *f) {
    f->owner=1;
    for(int i=0;i<MAX_SHARED_FILES;i++) {
        if(sharedFiles[i].used && !strcmp(sharedFiles[i].hash,f->hash))return;
        if(!sharedFiles[i].used){sharedFiles[i].used=1;sharedFiles[i].id=f->id;sharedFiles[i].size=f->size;
            strcpy(sharedFiles[i].name,f->name);strcpy(sharedFiles[i].hash,f->hash);return;}
    }
}
void loadStorage(void) {
    char path[MAX_PATH],line[256]; FILE *fp; unsigned int recovered=0;
    snprintf(path,sizeof(path),"peer_%d_store/catalog.txt",peerID);fp=fopen(path,"r");if(!fp)return;
    while(fgets(line,sizeof(line),fp)) {
        char *save=NULL,*version,*size,*hash,*owner,*name,*end;FilePacket p;Catalog *f;
        line[strcspn(line,"\r\n")]=0;
        version=strtok_r(line,"|",&save);size=strtok_r(NULL,"|",&save);hash=strtok_r(NULL,"|",&save);
        owner=strtok_r(NULL,"|",&save);name=strtok_r(NULL,"|",&save);
        if(!version||strcmp(version,"PC2")||!size||!hash||strlen(hash)!=64||!owner||!name||strlen(name)>127)continue;
        memset(&p,0,sizeof(p));p.fileSize=strtoull(size,&end,10);if(*end)continue;
        strcpy(p.hash,hash);strcpy(p.filename,name);f=registerFile(&p);if(!f)continue;
        f->metadataSaved=1;if(!strcmp(owner,"1"))rememberPublication(f);
    }
    fclose(fp);
    for(int i=0;i<MAX_CATALOG;i++)if(catalog[i].used){Catalog *f=&catalog[i];
        for(unsigned int c=0;c<f->chunks;c++){struct _stat64 st;chunkPath(f,c,path);
            if(!_stat64(path,&st)&&(st.st_mode&_S_IFREG)&&st.st_size==chunkLen(f,c)){putbit(f->local,c,1);recovered++;}}
    }
    printf("[STORAGE] Restored %u complete local chunks.\n",recovered);
}
static uint64_t swap64(uint64_t v) { /* Winsock network order; works on either host byte order */
    uint32_t words[2]={(uint32_t)(v>>32),(uint32_t)v}; uint64_t out;
    words[0]=htonl(words[0]);words[1]=htonl(words[1]);memcpy(&out,words,8);return out;
}
static uint64_t from64(uint64_t v) { uint32_t words[2];memcpy(words,&v,8);return ((uint64_t)ntohl(words[0])<<32)|ntohl(words[1]); }
static void encodePacket(FilePacket *p) {
    p->magic=htonl(p->magic);p->fileId=htonl(p->fileId);p->blockIndex=htonl(p->blockIndex);p->totalBlocks=htonl(p->totalBlocks);
    p->fileSize=swap64(p->fileSize);p->senderSession=swap64(p->senderSession);p->destinationSession=swap64(p->destinationSession);
    p->membership=htonl(p->membership);p->generation=htonl(p->generation);p->dataLen=htons(p->dataLen);
}
static void decodePacket(FilePacket *p) {
    p->magic=ntohl(p->magic);p->fileId=ntohl(p->fileId);p->blockIndex=ntohl(p->blockIndex);p->totalBlocks=ntohl(p->totalBlocks);
    p->fileSize=from64(p->fileSize);p->senderSession=from64(p->senderSession);p->destinationSession=from64(p->destinationSession);
    p->membership=ntohl(p->membership);p->generation=ntohl(p->generation);p->dataLen=ntohs(p->dataLen);
}
void sendFilePacket(int p,FilePacket *packet,int length) {
    FilePacket wire=*packet;struct sockaddr_in address;
    if(p<1||p>MAX_PEERS||p==peerID||length<0||length>FILE_DATA_SIZE||!peerSession[p]) return;
    if(wire.type==FILE_DATA && (simulatedDropShard==wire.shard || (simulatedLossPercent>0&&rand()%100<simulatedLossPercent))) {
        InterlockedIncrement((volatile LONG*)&simulatedPacketsDropped);return;
    }
    wire.magic=FILE_MAGIC;wire.version=PROTOCOL_VERSION;wire.sender=(uint8_t)peerID;wire.destination=(uint8_t)p;
    wire.senderSession=localSession;wire.destinationSession=peerSession[p];wire.dataLen=(uint16_t)length;
    encodePacket(&wire);getPeerAddress(&address,p);
    if(sendto(peerSocket,(const char*)&wire,FILE_HEADER_SIZE+length,0,(struct sockaddr*)&address,sizeof(address))!=SOCKET_ERROR)
        InterlockedIncrement((volatile LONG*)&messagesSent);
}
static void packetFor(FilePacket *p,Catalog *f,int type) {
    memset(p,0,sizeof(*p));p->type=(uint8_t)type;p->fileId=f->id;p->fileSize=f->size;p->totalBlocks=f->blocks;
    memcpy(p->hash,f->hash,65);memcpy(p->filename,f->name,128);
}
/* DHT entries are metadata hints only. Only a real inventory proves availability. */
void addRemoteFile(int peer,const FilePacket *p) {
    (void)peer;EnterCriticalSection(&fileLock);registerFile(p);LeaveCriticalSection(&fileLock);
}
static void sendInventory(Catalog *f,int p,uint32_t v,uint32_t gen) {
    FilePacket packet;
    for(unsigned int page=0;page<pages(f);page++) {
        unsigned int n=bitmapLen(f)-page*FILE_DATA_SIZE;if(n>FILE_DATA_SIZE)n=FILE_DATA_SIZE;
        packetFor(&packet,f,FILE_INVENTORY);packet.blockIndex=page;packet.membership=v;packet.generation=gen;
        memcpy(packet.data,f->local+page*FILE_DATA_SIZE,n);sendFilePacket(p,&packet,(int)n);
    }
}
void announceSharedFilesToPeer(int p) {
    EnterCriticalSection(&fileLock);
    for(int i=0;i<MAX_CATALOG;i++) if(catalog[i].used) sendInventory(&catalog[i],p,view(),++generation);
    LeaveCriticalSection(&fileLock);
}
void storagePeerReset(int p) {
    EnterCriticalSection(&fileLock);
    for(int i=0;i<MAX_CATALOG;i++) if(catalog[i].used) {
        Inventory *a=&catalog[i].peers[p];free(a->bits);memset(a,0,sizeof(*a));
    }
    viewSince=GetTickCount64();
    LeaveCriticalSection(&fileLock);
}
static int peerHas(Catalog *f,int p,unsigned int c,int matchingView) {
    unsigned int page=c/INVENTORY_BITS; Inventory *a=&f->peers[p];
    if(p==peerID)return bit(f->local,c)!=0;
    return peerStatus[p]&&a->seen[page]&&GetTickCount64()-a->seen[page]<INVENTORY_FRESH&&
        (!matchingView||a->view[page]==currentView)&&bit(a->bits,c);
}
static int pickSource(Catalog *f,unsigned int c,unsigned int b,unsigned int attempt) {
    int peers[MAX_PEERS],n=0;
    for(int p=1;p<=MAX_PEERS;p++) if(p!=peerID&&peerHas(f,p,c,0))peers[n++]=p;
    return n?peers[(c+b+attempt)%n]:0;
}
static void serveBlock(Catalog *f,const FilePacket *request) {
    unsigned int b=request->blockIndex,c=b/BLOCKS_PER_CHUNK,offset=(b%BLOCKS_PER_CHUNK)*FILE_BLOCK_BYTES;
    unsigned char chunk[FILE_CHUNK_BYTES]={0};FilePacket p;
    if(b>=f->blocks||!readChunk(f,c,chunk))return;
    packetFor(&p,f,FILE_DATA);p.blockIndex=b;
    p.sourceIndex=request->sourceIndex; /* 0=storage, 1=download */
    for(int j=0;j<3;j++) {
        p.shard=(uint8_t)j;
        if(j<2)memcpy(p.data,chunk+offset+j*FILE_DATA_SIZE,FILE_DATA_SIZE);
        else for(int k=0;k<FILE_DATA_SIZE;k++)p.data[k]=chunk[offset+k]^chunk[offset+FILE_DATA_SIZE+k];
        sendFilePacket(request->sender,&p,FILE_DATA_SIZE);
    }
}
static int acceptShard(Catalog *f,PartialChunk *a,const FilePacket *p) {
    unsigned int b=p->blockIndex%BLOCKS_PER_CHUNK, offset=b*FILE_BLOCK_BYTES;
    unsigned char mask=a->have[b];
    if(mask==7)return 0;
    if(p->shard<2)memcpy(a->data+offset+p->shard*FILE_DATA_SIZE,p->data,FILE_DATA_SIZE);
    else memcpy(a->parity+b*FILE_DATA_SIZE,p->data,FILE_DATA_SIZE);
    mask|=(unsigned char)(1u<<p->shard);a->have[b]=mask;
    if(mask!=3&&mask!=5&&mask!=6&&mask!=7)return 0;
    if(mask==5||mask==6) {
        int missing=mask==5?1:0;
        for(int k=0;k<FILE_DATA_SIZE;k++)a->data[offset+missing*FILE_DATA_SIZE+k]=a->data[offset+(1-missing)*FILE_DATA_SIZE+k]^a->parity[b*FILE_DATA_SIZE+k];
        InterlockedIncrement((volatile LONG*)&fileBlocksRecovered);
    }
    a->have[b]=7;a->complete++;InterlockedIncrement((volatile LONG*)&fileBlocksCompleted);
    (void)f;return 1;
}
static void finishDownload(Download *d) {
    char actual[65];FilePacket ack;
    if(!d->fp||d->completed!=d->file->chunks)return;
    {int ok=fflush(d->fp)==0; if(fclose(d->fp)!=0)ok=0; d->fp=NULL;
     d->verified=ok&&sha256File(d->path,actual)&&!strcmp(actual,d->file->hash);}
    if(!d->verified){printf("\n[VERIFY FAILED] %s\n",d->path);return;}
    printf("\n[VERIFIED] Download complete: %s | remote sources: %d | SHA-256 matches.\n",d->path,countBits(d->sourceMask));
    packetFor(&ack,d->file,FILE_ACK);ack.blockIndex=FILE_ACK_COMPLETE_BLOCK;ack.sourceIndex=1;
    for(int p=1;p<=MAX_PEERS;p++)if(d->sourceMask&peerBit(p))sendFilePacket(p,&ack,0);
}
static int saveDownloadChunk(Download *d,unsigned int c,const unsigned char *data) {
    if(!d->fp||bit(d->done,c))return 0;
    if(_fseeki64(d->fp,(__int64)c*FILE_CHUNK_BYTES,SEEK_SET)||fwrite(data,1,chunkLen(d->file,c),d->fp)!=chunkLen(d->file,c)) {
        printf("\n[DOWNLOAD ERROR] Could not write %s\n",d->path);fclose(d->fp);d->fp=NULL;return 0;
    }
    putbit(d->done,c,1);d->completed++;finishDownload(d);return 1;
}
void processFilePacket(const char *raw,int count) {
    FilePacket p;Catalog *f;unsigned int c;PartialChunk **slot;Download *d=NULL;int dhtRecord=0;
    if(count<FILE_HEADER_SIZE||count>(int)sizeof(p))return;
    memset(&p,0,sizeof(p));memcpy(&p,raw,count);decodePacket(&p);
    if(p.magic!=FILE_MAGIC||p.version!=PROTOCOL_VERSION||p.sender<1||p.sender>MAX_PEERS||p.sender==peerID||p.destination!=peerID||
       !p.senderSession||p.senderSession!=peerSession[p.sender]||p.destinationSession!=localSession||
       p.dataLen!=count-FILE_HEADER_SIZE||!validHash(p.hash)||p.filename[127])return;
    EnterCriticalSection(&fileLock);
    if(p.type==FILE_INVENTORY||p.type==FILE_ANNOUNCE) {
        f=registerFile(&p);if(!f)goto done;
        if(p.type==FILE_INVENTORY) {
            Inventory *a=&f->peers[p.sender];unsigned int page=p.blockIndex,n;
            if(page>=pages(f))goto done;
            n=bitmapLen(f)-page*FILE_DATA_SIZE;if(n>FILE_DATA_SIZE)n=FILE_DATA_SIZE;
            if(p.dataLen!=n||!p.generation||(a->gen[page]&&p.generation<a->gen[page]))goto done;
            if(!a->bits)a->bits=calloc(bitmapLen(f),1);
            if(!a->bits)goto done;
            memcpy(a->bits+page*FILE_DATA_SIZE,p.data,n);a->seen[page]=GetTickCount64();a->view[page]=p.membership;a->gen[page]=p.generation;
            for(unsigned int k=0;k<n;k++)if(p.data[k]){dhtRecord=1;break;}
        }
        goto done;
    }
    f=lookup(p.hash);if(!f||p.fileSize!=f->size||p.totalBlocks!=f->blocks||p.fileId!=f->id)goto done;
    if(p.type==FILE_ACK) {
        if(p.blockIndex==FILE_ACK_COMPLETE_BLOCK)printf("\n[FILE COMPLETE ACK] Peer %d verified %s.\n",p.sender,f->name);
        goto done;
    }
    if(p.blockIndex>=f->blocks||p.sourceIndex>1)goto done;
    if((p.type==FILE_REQUEST||p.type==FILE_NACK)&&p.dataLen==0){serveBlock(f,&p);goto done;}
    if(p.type!=FILE_DATA||p.shard>2||p.dataLen!=FILE_DATA_SIZE)goto done;
    c=p.blockIndex/BLOCKS_PER_CHUNK;
    if(p.sourceIndex==1) {
        for(int i=0;i<MAX_TRANSFERS;i++)if(downloads[i].file==f&&downloads[i].fp){d=&downloads[i];break;}
        if(!d||bit(d->done,c))goto done;
        slot=&d->partial[c];
    } else {if(bit(f->local,c))goto done;slot=&f->partial[c];}
    if(!*slot)goto done; /* only accept requested chunks */
    if(acceptShard(f,*slot,&p)) {
        FilePacket ack;packetFor(&ack,f,FILE_ACK);ack.blockIndex=p.blockIndex;ack.sourceIndex=p.sourceIndex;
        sendFilePacket(p.sender,&ack,0);
    }
    if(d)d->sourceMask|=peerBit(p.sender);
    if((*slot)->complete==chunkBlocks(f,c)) {
        if(d)saveDownloadChunk(d,c,(*slot)->data);else writeChunk(f,c,(*slot)->data);
        free(*slot);*slot=NULL;
    }
done:
    LeaveCriticalSection(&fileLock);
    if(dhtRecord)dhtStoreRecord(p.sender,p.fileId,p.fileSize,p.hash,p.filename);
}
static int requestChunk(Catalog *f,unsigned int c,PartialChunk **slot,int isDownload,int budget,ULONGLONG now) {
    int sent=0;unsigned int n=chunkBlocks(f,c);
    if(!*slot){if(!pickSource(f,c,0,0))return 0;*slot=calloc(1,sizeof(**slot));if(!*slot)return 0;}
    PartialChunk *a=*slot;
    for(unsigned int b=0;b<n&&sent<budget;b++) {
        int p;FilePacket req;
        if(a->have[b]==7||(a->last[b]&&now-a->last[b]<RETRY_MS))continue;
        p=pickSource(f,c,b,a->attempt[b]);if(!p)continue;
        packetFor(&req,f,a->attempt[b]?FILE_NACK:FILE_REQUEST);req.blockIndex=c*BLOCKS_PER_CHUNK+b;req.sourceIndex=(uint8_t)isDownload;
        /* Retry silently; download progress remains available in option 21. */
        a->attempt[b]++;a->last[b]=now;sendFilePacket(p,&req,0);sent++;
    }
    return sent;
}
/* Rebalance only after the view is stable and BOTH designated replicas have
   advertised complete chunks under that same membership view. Never remove
   an assigned replica, or reduce storage while fewer than three peers remain. */
static void maintainFile(Catalog *f,int *budget,ULONGLONG now) {
    unsigned int checked=0,good=0,local=0,inflight=0;
    for(unsigned int c=0;c<f->chunks;c++) {
        uint32_t target=targets(f,c,currentView);int copies=0,targetCopies=0;
        for(int p=1;p<=MAX_PEERS;p++)if(peerHas(f,p,c,0))copies++;
        if(copies>=2)good++;
        if(bit(f->local,c)) {
            for(int p=1;p<=MAX_PEERS;p++)if((target&peerBit(p))&&peerHas(f,p,c,1))targetCopies++;
            if(!(target&peerBit(peerID))&&countBits(currentView)>=3&&targetCopies==2&&now-viewSince>=VIEW_STABLE_MS)dropChunk(f,c);
        }
        if(bit(f->local,c))local++;
        if(f->partial[c])inflight++;
    }
    f->announcedReady = (good == f->chunks);
    (void)local;
    while(*budget>0&&checked<f->chunks) {
        unsigned int c=f->cursor++%f->chunks;checked++;
        if(bit(f->local,c))continue;
        if(!(targets(f,c,currentView)&peerBit(peerID))) {if(f->partial[c])inflight--;free(f->partial[c]);f->partial[c]=NULL;continue;}
        if(!f->partial[c]&&inflight>=MAX_INFLIGHT_CHUNKS)continue;
        {int was=f->partial[c]!=NULL;*budget-=requestChunk(f,c,&f->partial[c],0,*budget,now);if(!was&&f->partial[c])inflight++;}
    }
}
static void maintainDownload(Download *d,int *budget,ULONGLONG now) {
    unsigned int checked=0,inflight=0;Catalog *f=d->file;
    for(unsigned int c=0;c<f->chunks;c++)if(d->partial[c])inflight++;
    while(d->fp&&*budget>0&&checked<f->chunks) {
        unsigned int c=d->cursor++%f->chunks;checked++;
        if(bit(d->done,c))continue;
        /* Prefer remote fetch even for local chunks, to demonstrate multiple
           concurrent providers; local fallback prevents a needless stall. */
        if(!pickSource(f,c,0,0)&&bit(f->local,c)) {
            unsigned char data[FILE_CHUNK_BYTES];
            if(readChunk(f,c,data)){if(d->partial[c]){free(d->partial[c]);d->partial[c]=NULL;inflight--;}saveDownloadChunk(d,c,data);}
            continue;
        }
        if(!d->partial[c]&&inflight>=MAX_INFLIGHT_CHUNKS)continue;
        {int was=d->partial[c]!=NULL;*budget-=requestChunk(f,c,&d->partial[c],1,*budget,now);if(!was&&d->partial[c])inflight++;}
    }
}
void monitorFileTransfers(void) {
    ULONGLONG now=GetTickCount64();uint32_t v=view();int storageBudget=REQUEST_BUDGET,downloadBudget=REQUEST_BUDGET;
    if(v!=currentView){
        /* Joining requires automatic placement; departure repair is manual. */
        if (currentView & ~v) storagePaused=1;
        else if (v & ~currentView) storagePaused=0;
        currentView=v;viewSince=now;
    }
    if(now-lastInventory>=INVENTORY_INTERVAL) {
        uint32_t gen=++generation;lastInventory=now;
        for(int i=0;i<MAX_CATALOG;i++)if(catalog[i].used)
            for(int p=1;p<=MAX_PEERS;p++)if(p!=peerID&&(v&peerBit(p)))sendInventory(&catalog[i],p,v,gen);
    }
    for(int i=0;i<MAX_TRANSFERS;i++) {
        unsigned int x=(downloadCursor+i)%MAX_TRANSFERS;
        if(downloads[x].fp)maintainDownload(&downloads[x],&downloadBudget,now);
    }
    downloadCursor=(downloadCursor+1)%MAX_TRANSFERS;
    for(int i=0;i<MAX_CATALOG;i++) {
        unsigned int x=(catalogCursor+i)%MAX_CATALOG;
        if(!storagePaused && catalog[x].used)maintainFile(&catalog[x],&storageBudget,now);
    }
    catalogCursor=(catalogCursor+1)%MAX_CATALOG;
}
static void publishPath(const char *path,const char *base) {
    char hash[65];struct _stat64 st;FilePacket p;Catalog *f;FILE *fp;int slot=-1,ok=1,published=0;
    if(_stat64(path,&st)||!(st.st_mode&_S_IFREG)||st.st_size<1||(unsigned long long)st.st_size>MAX_FILE_BYTES){printf("Choose a nonempty regular file up to 256 MiB.\n");return;}
    if(!sha256File(path,hash)){printf("SHA-256 failed.\n");return;}
    if(!*base||strlen(base)>127||strpbrk(base,"|\r\n")){printf("Filename must be at most 127 bytes and not contain |.\n");return;}
    fp=fopen(path,"rb");if(!fp)return;
    EnterCriticalSection(&fileLock);
    if(lookup(hash)){printf("File content is already in the catalog.\n");goto end;}
    for(int i=0;i<MAX_SHARED_FILES;i++)if(!sharedFiles[i].used){slot=i;break;}
    if(slot<0){printf("Local publication limit reached.\n");goto end;}
    memset(&p,0,sizeof(p));p.fileSize=(unsigned long long)st.st_size;strcpy(p.hash,hash);strcpy(p.filename,base);
    f=registerFile(&p);if(!f){printf("Catalog full or allocation failed.\n");goto end;}
    for(unsigned int c=0;c<f->chunks;c++) {
        unsigned char data[FILE_CHUNK_BYTES];unsigned int n=chunkLen(f,c);
        if(fread(data,1,n,fp)!=n||!writeChunk(f,c,data)){ok=0;break;}
    }
    if(!ok){for(unsigned int c=0;c<f->chunks;c++)if(bit(f->local,c))dropChunk(f,c);free(f->local);free(f->partial);memset(f,0,sizeof(*f));printf("Staging failed.\n");goto end;}
    rememberPublication(f);
    if(!persistEntry(f,1))printf("[STORAGE WARNING] Could not persist publication ownership.\n");
    /* Original user file is never deleted or used to answer network requests. */
    published=1;
    printf("[SHARED] %s: %u chunks staged locally.\n",f->name,f->chunks);
    if(countBits(view())<2)printf("[LOCAL ONLY] No other peer is online. Replication starts when peers join.\n");
    else printf("Check replication using option 32 and chunk locations using option 18.\n");
    storagePaused=0;
    lastInventory=0;
end:
    fclose(fp);LeaveCriticalSection(&fileLock);
    if(published)dhtPublishLocalFiles();
}
/* Archive a directory with Windows' bundled bsdtar, without invoking a shell.
   The archive is a normal file on the existing wire protocol. Its contents
   are extracted manually by the recipient, never automatically. */
static void publishFolder(const char *folder,const char *name) {
    char tempRoot[MAX_PATH],tempDir[MAX_PATH],archive[MAX_PATH],systemDir[MAX_PATH];
    char tar[MAX_PATH],command[4*MAX_PATH],label[128];
    STARTUPINFOA si; PROCESS_INFORMATION pi; DWORD result=1,n;
    size_t len=strlen(folder),rootLen; int written;
    if(!*name||strlen(name)>123||strpbrk(name,"|\r\n")) {
        printf("Choose a named folder of at most 123 bytes.\n");return;
    }
    snprintf(label,sizeof(label),"%s.zip",name);
    n=GetSystemDirectoryA(systemDir,MAX_PATH);
    if(!n||n>=MAX_PATH||snprintf(tar,sizeof(tar),"%s\\tar.exe",systemDir)>=MAX_PATH||GetFileAttributesA(tar)==INVALID_FILE_ATTRIBUTES) {
        printf("Folder sharing needs Windows tar.exe. Create a ZIP manually and share it instead.\n");return;
    }
    n=GetTempPathA(MAX_PATH,tempRoot);
    if(!n||n>=MAX_PATH){printf("Cannot locate temporary directory.\n");return;}
    /* Avoid archiving the temporary archive into itself. */
    rootLen=strlen(tempRoot);
    if(rootLen>=len&&!_strnicmp(tempRoot,folder,len)&&(tempRoot[len]=='\\'||tempRoot[len]=='/'||tempRoot[len]==0||folder[len-1]=='\\')) {
        printf("Choose a folder that does not contain the Windows temporary directory.\n");return;
    }
    if(!GetTempFileNameA(tempRoot,"pcf",0,tempDir)){printf("Cannot reserve temporary archive path.\n");return;}
    if(!DeleteFileA(tempDir)||!CreateDirectoryA(tempDir,NULL)){printf("Cannot create temporary archive directory.\n");return;}
    written=snprintf(archive,sizeof(archive),"%s\\folder.zip",tempDir);
    if(written<0||written>=MAX_PATH){RemoveDirectoryA(tempDir);return;}
    /* Appending \\. avoids a trailing backslash immediately before a quote. */
    written=snprintf(command,sizeof(command),"\"%s\" -a -cf \"%s\" -C \"%s\\.\" .",tar,archive,folder);
    memset(&si,0,sizeof(si));si.cb=sizeof(si);memset(&pi,0,sizeof(pi));
    printf("[FOLDER] Creating %s ...\n",label);
    if(written>=0&&written<(int)sizeof(command)&&CreateProcessA(tar,command,NULL,NULL,FALSE,0,NULL,NULL,&si,&pi)) {
        if(WaitForSingleObject(pi.hProcess,INFINITE)==WAIT_OBJECT_0)GetExitCodeProcess(pi.hProcess,&result);
        CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
        if(result==0)publishPath(archive,label);else printf("Folder archive failed (tar exit %lu).\n",(unsigned long)result);
    } else printf("Could not launch Windows tar.exe.\n");
    DeleteFileA(archive);RemoveDirectoryA(tempDir);
}
void shareFile(void) {
    char input[MAX_PATH+4],path[MAX_PATH];char *start,*base;size_t len;DWORD n,attrs;
    printf("Full file or folder path to share: ");if(!fgets(input,sizeof(input),stdin))return;
    if(!strchr(input,'\n')&&!feof(stdin)){int ch;while((ch=getchar())!='\n'&&ch!=EOF){}printf("Path too long.\n");return;}
    input[strcspn(input,"\r\n")]=0;start=input;len=strlen(start);
    if(len>=2&&start[0]=='"'&&start[len-1]=='"'){start[len-1]=0;start++;}
    if(!*start||strchr(start,'"')){printf("Invalid path.\n");return;}
    n=GetFullPathNameA(start,MAX_PATH,path,NULL);
    if(!n||n>=MAX_PATH){printf("Invalid or too long path.\n");return;}
    len=strlen(path);while(len>3&&(path[len-1]=='\\'||path[len-1]=='/'))path[--len]=0;
    attrs=GetFileAttributesA(path);
    if(attrs==INVALID_FILE_ATTRIBUTES){printf("File or folder not found.\n");return;}
    base=strrchr(path,'\\');if(!base)base=strrchr(path,'/');base=base?base+1:path;
    if(attrs&FILE_ATTRIBUTE_DIRECTORY)publishFolder(path,base);else publishPath(path,base);
}
static void safeName(const char *name,char *out) {
    int j=0;for(int i=0;name[i]&&j<120;i++){unsigned char c=name[i];if(c>=32&&!strchr("/\\:*?\"<>|",c))out[j++]=(char)c;}
    out[j]=0;if(!j||!strcmp(out,".")||!strcmp(out,".."))strcpy(out,"file.bin");
}
void listSharedFiles(void) {
    EnterCriticalSection(&fileLock);printf("\nPUBLISHED BY THIS PEER\n");
    for(int i=0;i<MAX_CATALOG;i++)if(catalog[i].used&&catalog[i].owner)printf("[%d] %s | %llu bytes | SHA %.12s\n",i+1,catalog[i].name,catalog[i].size,catalog[i].hash);
    LeaveCriticalSection(&fileLock);
}
void listRemoteFiles(void) {
    EnterCriticalSection(&fileLock);printf("\nGROUP FILE CATALOG\n");
    for(int i=0;i<MAX_CATALOG;i++)if(catalog[i].used){Catalog *f=&catalog[i];printf("[%d] %s | %llu bytes | %u chunks | SHA %.12s\n",i+1,f->name,f->size,f->chunks,f->hash);}
    LeaveCriticalSection(&fileLock);
}
void downloadFile(int multi) {
    int choice,ch,slot=-1;Catalog *f;Download *d;char name[128],dir[40];(void)multi;
    listRemoteFiles();printf("Enter file list number: ");if(scanf("%d",&choice)!=1){while((ch=getchar())!='\n'&&ch!=EOF){}return;}while((ch=getchar())!='\n'&&ch!=EOF){}
    EnterCriticalSection(&fileLock);
    if(choice<1||choice>MAX_CATALOG||!catalog[choice-1].used){printf("Invalid selection.\n");goto end;}
    f=&catalog[choice-1];
    for(int i=0;i<MAX_TRANSFERS;i++)if(downloads[i].fp&&downloads[i].file==f){printf("Already downloading.\n");goto end;}
    for(int i=0;i<MAX_TRANSFERS;i++)if(!downloads[i].file){slot=i;break;}
    if(slot<0)for(int i=0;i<MAX_TRANSFERS;i++)if(!downloads[i].fp){slot=i;break;}
    if(slot<0){printf("Too many downloads.\n");goto end;}
    d=&downloads[slot];if(d->file){for(unsigned int c=0;c<d->file->chunks;c++)free(d->partial[c]);free(d->partial);free(d->done);}
    memset(d,0,sizeof(*d));d->file=f;d->done=calloc(bitmapLen(f),1);d->partial=calloc(f->chunks,sizeof(*d->partial));
    snprintf(dir,sizeof(dir),"downloads_peer_%d",peerID);_mkdir(dir);safeName(f->name,name);
    snprintf(d->path,sizeof(d->path),"%s/%.12s_%s",dir,f->hash,name);
    if(d->done&&d->partial)d->fp=fopen(d->path,"wb+");
    if(!d->fp){free(d->done);free(d->partial);memset(d,0,sizeof(*d));printf("Cannot create download.\n");goto end;}
    printf("[DOWNLOAD] %s: parallel chunk requests, rotating replica retries, SHA-256 verification.\n",f->name);
end:LeaveCriticalSection(&fileLock);
}
void showStoredChunks(void) {
    EnterCriticalSection(&fileLock);printf("\nLOCAL DISTRIBUTED CHUNK STORAGE\n");
    for(int i=0;i<MAX_CATALOG;i++)if(catalog[i].used){Catalog *f=&catalog[i];unsigned int n=0;for(unsigned int c=0;c<f->chunks;c++)if(bit(f->local,c))n++;
        printf("%s: %u/%u local chunks\n",f->name,n,f->chunks);}
    LeaveCriticalSection(&fileLock);
}
void showChunkLocations(void) {
    EnterCriticalSection(&fileLock);printf("\nCHUNK LOCATIONS (fresh complete-chunk inventories)\n");
    for(int i=0;i<MAX_CATALOG;i++)if(catalog[i].used) {
        Catalog *f=&catalog[i];unsigned int good=0,counts[MAX_PEERS+1]={0};printf("%s\n",f->name);
        for(unsigned int c=0;c<f->chunks;c++) {
            int copies=0;printf("  Chunk %u:",c);
            for(int p=1;p<=MAX_PEERS;p++)if(peerHas(f,p,c,0)){printf(" P%d",p);counts[p]++;copies++;}
            printf(" (%d replicas)\n",copies);if(copies>=2)good++;
        }
        printf("  Replication: %u/%u chunks with >=2 copies\n",good,f->chunks);
        for(int p=1;p<=MAX_PEERS;p++)if(counts[p])printf("  Peer %d: %u/%u chunks\n",p,counts[p],f->chunks);
    }
    LeaveCriticalSection(&fileLock);
}
void showDownloadProgress(void) {
    EnterCriticalSection(&fileLock);
    for(int i=0;i<MAX_TRANSFERS;i++)if(downloads[i].file){Download *d=&downloads[i];printf("%s: %u/%u chunks | %d remote sources | %s\n",d->file->name,d->completed,d->file->chunks,countBits(d->sourceMask),d->fp?"downloading":d->verified?"verified":"failed");}
    LeaveCriticalSection(&fileLock);
}
void verifyDownloads(void) {
    EnterCriticalSection(&fileLock);
    for(int i=0;i<MAX_TRANSFERS;i++)if(downloads[i].file){Download *d=&downloads[i];char actual[65];printf("%s: %s\n",d->path,d->fp?"INCOMPLETE":sha256File(d->path,actual)&&!strcmp(actual,d->file->hash)?"SHA-256 VERIFIED":"HASH MISMATCH");}
    LeaveCriticalSection(&fileLock);
}
void cleanupStorage(void) {
    for(int i=0;i<MAX_TRANSFERS;i++)if(downloads[i].file){Download *d=&downloads[i];if(d->fp)fclose(d->fp);for(unsigned int c=0;c<d->file->chunks;c++)free(d->partial[c]);free(d->partial);free(d->done);}
    for(int i=0;i<MAX_CATALOG;i++)if(catalog[i].used){Catalog *f=&catalog[i];for(unsigned int c=0;c<f->chunks;c++)free(f->partial[c]);free(f->partial);free(f->local);for(int p=1;p<=MAX_PEERS;p++)free(f->peers[p].bits);}
}

void showReplicationStatus(void) {
    EnterCriticalSection(&fileLock);
    printf("\nStorage placement: %s\n",storagePaused?"paused after departure (option 33 to resume)":"enabled");
    for(int i=0;i<MAX_CATALOG;i++) if(catalog[i].used) {
        Catalog *f=&catalog[i]; unsigned int good=0;
        for(unsigned int c=0;c<f->chunks;c++) {
            int copies=0; for(int p=1;p<=MAX_PEERS;p++) if(peerHas(f,p,c,0)) copies++;
            if(copies>=2) good++;
        }
        printf("%s: %u/%u chunks with >=2 active copies\n",f->name,good,f->chunks);
    }
    LeaveCriticalSection(&fileLock);
}
void resumeStorageRepair(void) {
    EnterCriticalSection(&fileLock); storagePaused=0; LeaveCriticalSection(&fileLock);
    printf("Storage placement resumed on this peer. Use option 32 to check progress.\n");
}
