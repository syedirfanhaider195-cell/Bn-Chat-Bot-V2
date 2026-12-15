#include "dht.h"

// Create a routing key from the file hash.
static unsigned int dhtKey(const char *hash) {
    unsigned int key = 0; int i;
    for (i=0; i<8 && hash[i]; i++) {
        char c=hash[i]; unsigned int v=(c>='0'&&c<='9')?(unsigned int)(c-'0'):
          (c>='a'&&c<='f')?(unsigned int)(c-'a'+10):(c>='A'&&c<='F')?(unsigned int)(c-'A'+10):0;
        key=(key<<4)|v;
    }
    return key;
}

/* Create a stable 32-bit routing key from a filename (case-insensitive). */
// Create a routing key from the filename.
static unsigned int dhtNameKey(const char *name) {
    unsigned int key = 2166136261u;
    while (*name) {
        unsigned char c = (unsigned char)*name++;
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        key ^= c;
        key *= 16777619u;
    }
    return key;
}
// Choose a routing bucket using the distance between keys.
static int dhtBucketIndex(unsigned int a, unsigned int b) {
    unsigned int x=a^b; int n=-1;
    while(x){n++;x>>=1;} return n<0?0:(n>=DHT_BUCKETS?DHT_BUCKETS-1:n);
}
// Add or update a peer in the routing table.
void dhtAddContact(int id) {
    int b,i,slot=-1; if(id<1||id>MAX_PEERS||id==peerID)return;
    b=dhtBucketIndex((unsigned int)peerID,(unsigned int)id);
    EnterCriticalSection(&dhtLock);
    for(i=0;i<DHT_K;i++){
        if(dhtBuckets[b].contacts[i].used && dhtBuckets[b].contacts[i].peer==id){slot=i;break;}
        if(!dhtBuckets[b].contacts[i].used && slot<0)slot=i;
    }
    if(slot<0)slot=0;
    dhtBuckets[b].contacts[slot].used=1; dhtBuckets[b].contacts[slot].peer=id;
    dhtBuckets[b].contacts[slot].lastSeen=GetTickCount64();
    LeaveCriticalSection(&dhtLock);
}
// Save information about a file and its owner.
void dhtStoreRecord(int owner,unsigned int fileId,unsigned long long size,const char *hash,const char *name) {
    int i,slot=-1; ULONGLONG now=GetTickCount64();
    if(strlen(hash)!=64 || owner<1 || owner>MAX_PEERS)return;
    EnterCriticalSection(&dhtLock);
    for(i=0;i<DHT_RECORDS;i++){
        if(dhtRecords[i].used && strcmp(dhtRecords[i].hash,hash)==0 && dhtRecords[i].owner==owner){slot=i;break;}
        if((!dhtRecords[i].used || dhtRecords[i].expires<now) && slot<0)slot=i;
    }
    if(slot>=0){DHTRecord *r=&dhtRecords[slot];memset(r,0,sizeof(*r));r->used=1;r->owner=owner;r->fileId=fileId;r->size=size;
      strncpy(r->hash,hash,64);r->hash[64]=0;strncpy(r->name,name,127);r->name[127]=0;r->expires=now+(ULONGLONG)DHT_TTL*1000;dhtStores++;}
    LeaveCriticalSection(&dhtLock);
}
// Forward a packet to nearby routing contacts.
static void dhtSendClosest(int key,int except,const char *packet) {
    int i, sent=0, best=-1; unsigned int bestDist=UINT_MAX; int used[MAX_PEERS+1]={0};
    while(sent<DHT_K){best=-1;bestDist=UINT_MAX;
      for(i=1;i<=MAX_PEERS;i++)if(i!=peerID&&i!=except&&!used[i]&&peerStatus[i]){
        unsigned int dist=((unsigned int)i)^(unsigned int)key;
        if(dist<bestDist){bestDist=dist;best=i;}}
      if (best < 0) {
          break;
      }
      used[best] = 1;
      sendToPeer(best, packet);
      sent++;
    }
}
// Publish information about locally shared files.
void dhtPublishLocalFiles(void) {
    int i; char packet[512];
    for(i=0;i<MAX_SHARED_FILES;i++)if(sharedFiles[i].used){
      snprintf(packet,sizeof(packet),"DHT_PUT|%d|3|%u|%llu|%s|%s",peerID,sharedFiles[i].id,
        sharedFiles[i].size,sharedFiles[i].hash,sharedFiles[i].name);
      dhtStoreRecord(peerID,sharedFiles[i].id,sharedFiles[i].size,sharedFiles[i].hash,sharedFiles[i].name);
      dhtSendClosest((int)dhtKey(sharedFiles[i].hash),0,packet);
    }
}
// Search the distributed table using a file hash.
void dhtLookupFile(const char *hash) {
    char packet[160]; int i,found=0; ULONGLONG now=GetTickCount64();
    if(!hash||strlen(hash)!=64)return;
    __atomic_add_fetch(&dhtQueries,1,__ATOMIC_SEQ_CST);
    EnterCriticalSection(&dhtLock);
    for(i=0;i<DHT_RECORDS;i++)if(dhtRecords[i].used && dhtRecords[i].expires>now && strcmp(dhtRecords[i].hash,hash)==0){
      DHTRecord r=dhtRecords[i]; FilePacket fp; memset(&fp,0,sizeof(fp));fp.type=FILE_ANNOUNCE;fp.sender=(unsigned char)r.owner;
      fp.fileId=r.fileId;fp.fileSize=r.size;strncpy(fp.filename,r.name,127);strncpy(fp.hash,r.hash,64);
      addRemoteFile(r.owner,&fp);found++;dhtHits++;
    }
    LeaveCriticalSection(&dhtLock);
    snprintf(packet,sizeof(packet),"DHT_GET|%d|3|%s",peerID,hash);
    dhtSendClosest((int)dhtKey(hash),0,packet);
    printf("[DHT] Lookup started for %.12s; local records found: %d\n",hash,found);
}
// Search for a file using its name.
void dhtLookupName(const char *name) {
    char packet[256];
    int i, found = 0;
    ULONGLONG now = GetTickCount64();

    if (!name || name[0] == '\0' || strlen(name) > 127 || strchr(name, '|')) {
        printf("Invalid filename. Use 1-127 characters and do not use |.\n");
        return;
    }

    __atomic_add_fetch(&dhtQueries, 1, __ATOMIC_SEQ_CST);

    EnterCriticalSection(&dhtLock);
    for (i = 0; i < DHT_RECORDS; i++) {
        if (dhtRecords[i].used && dhtRecords[i].expires > now &&
            _stricmp(dhtRecords[i].name, name) == 0) {
            DHTRecord r = dhtRecords[i];
            FilePacket fp;
            memset(&fp, 0, sizeof(fp));
            fp.type = FILE_ANNOUNCE;
            fp.sender = (unsigned char)r.owner;
            fp.fileId = r.fileId;
            fp.fileSize = r.size;
            strncpy(fp.filename, r.name, sizeof(fp.filename) - 1);
            strncpy(fp.hash, r.hash, sizeof(fp.hash) - 1);
            addRemoteFile(r.owner, &fp);
            found++;
            dhtHits++;
        }
    }
    LeaveCriticalSection(&dhtLock);

    snprintf(packet, sizeof(packet), "DHT_GET_NAME|%d|3|%s", peerID, name);
    dhtSendClosest((int)dhtNameKey(name), 0, packet);

    printf("[HASH TABLE] Searching for: %s\n", name);
    printf("[HASH TABLE] Local matches: %d\n", found);
    printf("[HASH TABLE] Search request sent to active peers.\n");
}

// Read a filename from the user and start a search.
void dhtLookupPrompt(void) {
    char name[128];
    printf("Enter filename to search: ");
    if (!fgets(name, sizeof(name), stdin)) return;
    name[strcspn(name, "\r\n")] = '\0';
    dhtLookupName(name);
}

// Handle incoming distributed hash table messages.
void dhtHandleMessage(char *message,int sender) {
    char copy[BUFFER_SIZE],*save=NULL,*tok; int origin,hops; unsigned int id; unsigned long long size; char hash[65],name[128];
    dhtAddContact(sender);
    strncpy(copy,message,sizeof(copy)-1);copy[sizeof(copy)-1]=0;
    tok=strtok_r(copy,"|",&save); if(!tok)return;
    if(strcmp(tok,"DHT_PUT")==0){
      tok=strtok_r(NULL,"|",&save);if(!tok)return;origin=atoi(tok);
      tok=strtok_r(NULL,"|",&save);if(!tok)return;hops=atoi(tok);
      tok=strtok_r(NULL,"|",&save);if(!tok)return;id=(unsigned int)strtoul(tok,NULL,10);
      tok=strtok_r(NULL,"|",&save);if(!tok)return;size=strtoull(tok,NULL,10);
      tok=strtok_r(NULL,"|",&save);if(!tok||strlen(tok)!=64)return;strncpy(hash,tok,64);hash[64]=0;
      tok=strtok_r(NULL,"|",&save);if(!tok)return;strncpy(name,tok,127);name[127]=0;
      dhtStoreRecord(origin,id,size,hash,name);
      if(hops>0){char fwd[512];snprintf(fwd,sizeof(fwd),"DHT_PUT|%d|%d|%u|%llu|%s|%s",origin,hops-1,id,size,hash,name);dhtSendClosest((int)dhtKey(hash),sender,fwd);}
    } else if(strcmp(tok,"DHT_GET")==0){
      tok=strtok_r(NULL,"|",&save);if(!tok)return;origin=atoi(tok);
      tok=strtok_r(NULL,"|",&save);if(!tok)return;hops=atoi(tok);
      tok=strtok_r(NULL,"|",&save);if(!tok||strlen(tok)!=64)return;strncpy(hash,tok,64);hash[64]=0;
      {int i;ULONGLONG now=GetTickCount64();EnterCriticalSection(&dhtLock);
       for(i=0;i<DHT_RECORDS;i++)if(dhtRecords[i].used&&dhtRecords[i].expires>now&&!strcmp(dhtRecords[i].hash,hash)){
         char value[512];snprintf(value,sizeof(value),"DHT_VALUE|%d|%u|%llu|%s|%s",dhtRecords[i].owner,dhtRecords[i].fileId,dhtRecords[i].size,dhtRecords[i].hash,dhtRecords[i].name);sendToPeer(origin,value);}
       LeaveCriticalSection(&dhtLock);}
      if(hops>0){char fwd[160];snprintf(fwd,sizeof(fwd),"DHT_GET|%d|%d|%s",origin,hops-1,hash);dhtSendClosest((int)dhtKey(hash),sender,fwd);}
    } else if(strcmp(tok,"DHT_GET_NAME")==0){
      tok=strtok_r(NULL,"|",&save);if(!tok)return;origin=atoi(tok);
      tok=strtok_r(NULL,"|",&save);if(!tok)return;hops=atoi(tok);
      tok=strtok_r(NULL,"|",&save);if(!tok||strlen(tok)>127)return;
      strncpy(name,tok,127);name[127]=0;
      {int i;ULONGLONG now=GetTickCount64();EnterCriticalSection(&dhtLock);
       for(i=0;i<DHT_RECORDS;i++)if(dhtRecords[i].used&&dhtRecords[i].expires>now&&_stricmp(dhtRecords[i].name,name)==0){
         char value[512];
         snprintf(value,sizeof(value),"DHT_NAME_VALUE|%d|%u|%llu|%s|%s",dhtRecords[i].owner,dhtRecords[i].fileId,dhtRecords[i].size,dhtRecords[i].hash,dhtRecords[i].name);
         sendToPeer(origin,value);
       }
       LeaveCriticalSection(&dhtLock);}
      if(hops>0){char fwd[256];snprintf(fwd,sizeof(fwd),"DHT_GET_NAME|%d|%d|%s",origin,hops-1,name);dhtSendClosest((int)dhtNameKey(name),sender,fwd);}
    } else if(strcmp(tok,"DHT_NAME_VALUE")==0){
      FilePacket fp;tok=strtok_r(NULL,"|",&save);if(!tok)return;origin=atoi(tok);
      tok=strtok_r(NULL,"|",&save);if(!tok)return;id=(unsigned int)strtoul(tok,NULL,10);
      tok=strtok_r(NULL,"|",&save);if(!tok)return;size=strtoull(tok,NULL,10);
      tok=strtok_r(NULL,"|",&save);if(!tok||strlen(tok)!=64)return;strncpy(hash,tok,64);hash[64]=0;
      tok=strtok_r(NULL,"|",&save);if(!tok||strlen(tok)>127)return;strncpy(name,tok,127);name[127]=0;
      dhtStoreRecord(origin,id,size,hash,name);memset(&fp,0,sizeof(fp));fp.type=FILE_ANNOUNCE;fp.sender=(unsigned char)origin;fp.fileId=id;fp.fileSize=size;
      strncpy(fp.hash,hash,64);strncpy(fp.filename,name,127);addRemoteFile(origin,&fp);dhtHits++;
      printf("\n[HASH TABLE] File found: %s | Owner Peer: %d | File ID: %u | Size: %llu bytes\n",name,origin,id,size);
    } else if(strcmp(tok,"DHT_VALUE")==0){
      FilePacket fp;tok=strtok_r(NULL,"|",&save);if(!tok)return;origin=atoi(tok);
      tok=strtok_r(NULL,"|",&save);if(!tok)return;id=(unsigned int)strtoul(tok,NULL,10);
      tok=strtok_r(NULL,"|",&save);if(!tok)return;size=strtoull(tok,NULL,10);
      tok=strtok_r(NULL,"|",&save);if(!tok||strlen(tok)!=64)return;strncpy(hash,tok,64);hash[64]=0;
      tok=strtok_r(NULL,"|",&save);if(!tok)return;strncpy(name,tok,127);name[127]=0;
      dhtStoreRecord(origin,id,size,hash,name);memset(&fp,0,sizeof(fp));fp.type=FILE_ANNOUNCE;fp.sender=(unsigned char)origin;fp.fileId=id;fp.fileSize=size;
      strncpy(fp.hash,hash,64);strncpy(fp.filename,name,127);addRemoteFile(origin,&fp);dhtHits++;
    } else if(strcmp(tok,"DHT_FIND_NODE")==0){
      char reply[256];snprintf(reply,sizeof(reply),"DHT_NODE|%d",peerID);sendToPeer(sender,reply);
    } else if(strcmp(tok,"DHT_NODE")==0){tok=strtok_r(NULL,"|",&save);if(tok)dhtAddContact(atoi(tok));}
}

