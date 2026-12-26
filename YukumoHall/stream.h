// Local GU archives stay on the player's machine. Merge in the patch
// only for the Yukumo trip. All other paths delegate to the previous layer.
typedef struct { char path[64]; U type, size, flags, offset; } Entry;
typedef struct { U magic; uint16_t version,count; U reserved; Entry entries[]; } GuArchive;
_Static_assert(sizeof(Entry)==80 && sizeof(GuArchive)==12,"GU ARC layout");
typedef struct {const char *path,*patch; unsigned char *data; U len;} Scene;
static Scene scenes[]={
 {"app:/nativeNX/arc/village/v00/a00.arc","hall.arc",NULL,0},
 {"app:/nativeNX/arc/npc/v00.arc","actors.arc",NULL,0},
 {"app:/nativeNX/arc/village/v00/v00.arc","actions.arc",NULL,0},
 {"app:/nativeNX/arc/village/v04/a00.arc","village.arc",NULL,0},
 {"app:/nativeNX/sound/bgm/map/v00/wav/bgm_v00.opus","hall.opus",NULL,0},
 {"app:/nativeNX/sound/bgm/map/v00/wav/v00a00.opus",NULL,NULL,0},
 {"app:/nativeNX/chS/table/npc/script/npc_502_td_chS.gmd","clerk502.gmd",NULL,0},
 {"app:/nativeNX/chS/table/npc/script/npc_503_td_chS.gmd","clerk503.gmd",NULL,0},
 {"app:/nativeNX/arc/npc/v04.arc","landing.arc",NULL,0},
 {"app:/nativeNX/arc/player/com/f/620/body.arc","towel.arc",NULL,0},
 {"app:/nativeNX/arc/player/com/f/620/leg.arc","towel.arc",NULL,0},
 {"app:/nativeNX/arc/player/com/m/620/body.arc","towel.arc",NULL,0},
 {"app:/nativeNX/arc/player/com/m/620/leg.arc","towel.arc",NULL,0},
 {"app:/nativeNX/chS/table/npc/script/npc_526_td_chS.gmd","clerk526.gmd",NULL,0},
 {"app:/nativeNX/loc/arc/npc/talk.arc","visitor.arc",NULL,0},
 {"app:/nativeNX/chS/table/npc/script/npc_323_td_chS.gmd","clerk323.gmd",NULL,0}
};
static int archive_slot(U i){
    return i<4||(i>=8&&i<13)||i==14;
}
static int valid(const GuArchive *a, int n){
    if(!a || n<12 || a->magic!=0x435241 || a->version!=17 || a->count>818 || 12+80*a->count>n)return 0;
    for(int i=0;i<a->count;i++){
        const Entry *e=a->entries+i;
        if(!memchr(e->path,0,64)||e->offset>(U)n||e->size>(U)n-e->offset)return 0;
    }
    return 1;
}
static int merge(Scene *scene) {
    GuArchive *base=NULL,*delta=NULL;
    int a=0,b=0,ok=0;
    if(scene->data)return 1;
    if(api->romfs_read(api,scene->path,(void**)&base,&a,64<<20) ||
       api->asset_read(api,scene->patch,(void**)&delta,&b) ||
       !valid(base,a)||!valid(delta,b))goto end;
    // The full v04 NPC archive has 418 entries. Its original directory
    // occupies two pages, whereas the hall fits into a single page.
    U directory=base->count>409?65536:32768;
    size_t cap=(size_t)a+b+directory;
    unsigned char *dest=calloc(1,cap);
    if(!dest)goto end;
    memcpy(dest,base,12);
    U pos=directory,changed=0;
    for(int i=0;i<base->count;i++){
        Entry e=base->entries[i];
        const GuArchive *source=base;
        for(int j=0;j<delta->count;j++){
            Entry *d=delta->entries+j;
            if(e.type==d->type && !strcmp(e.path,d->path)){e=*d;source=delta;changed++;break;}
        }
        if(pos+e.size>cap){free(dest);goto end;}
        memcpy(dest+pos,(const unsigned char*)source+e.offset,e.size);
        e.offset=pos;
        ((GuArchive*)dest)->entries[i]=e;
        pos+=e.size;
    }
    GuArchive *out=(GuArchive*)dest;
    for(int j=0;scene<scenes+9&&j<delta->count;j++){
        Entry e=delta->entries[j];int found=0;
        for(int i=0;i<base->count;i++){
            const Entry *p=base->entries+i;
            if(p->type==e.type&&!strcmp(p->path,e.path)){found=1;break;}
        }
        if(found)continue;
        if(12+80*(out->count+1)>directory||e.size>cap-pos){free(dest);goto end;}
        memcpy(dest+pos,(const unsigned char*)delta+e.offset,e.size);
        e.offset=pos;
        out->entries[out->count++]=e;
        pos+=e.size;changed++;
    }
    if(changed!=(scene>=scenes+9?1:delta->count)){free(dest);goto end;}
    scene->len=pos;scene->data=dest;ok=1;
end:
    if(base)api->asset_free(base);
    if(delta)api->asset_free(delta);
    return ok;
}
typedef struct { U r[16]; } Registers;
typedef void (*Service)(Registers *);
static void (*delegate)(Registers *,U);
static U (*reg_service)(const char*, Service);
enum { HANDLE_BASE=0x594b1000, NSCENE=sizeof(scenes)/sizeof(Scene) };
static U const slots[]={0x1a38280,0x1a3825c,0x1a38258,0x1a38268};
static U previous[4],entries[4];
static void scene_open(Registers *c){
    U *r=c->r;
    if(r[2]==1&&r[0]&&r[1]){
        for(U i=0;i<NSCENE;i++){
            if(i!=3&&i!=8&&!atomic_load(&branch))continue;
            Scene *s=scenes+i;
            char candidate[64];
            int n=(int)strlen(s->path)+1;
            if(s->data && n<=(int)sizeof candidate &&
               !api->guest_read_bytes(api,r[1],candidate,n) && !memcmp(candidate,s->path,n)){
                if(api->guest_write_u32(api,r[0],HANDLE_BASE+i)){r[0]=1;return;}
                r[0]=0;
                if(i>=4){static _Atomic U noted; if(!(atomic_fetch_or(&noted,1u<<i)&(1u<<i)))logmsg("stream %u %u",i,s->len);}
                if(i<3)atomic_fetch_or(&loaded,1u<<i);
                return;
            }
        }
    }
    delegate(c,previous[0]);
}
static void scene_read(Registers *c){
    U *r=c->r, ix=r[1]-HANDLE_BASE;
    if(ix>=NSCENE){delegate(c,previous[1]);return;}
    const Scene *s=scenes+ix;
    uint64_t off=((uint64_t)r[3]<<32)|r[2];
    U params[2];if(api->guest_read_bytes(api,r[13],params,8)){r[0]=1;return;}
    U n=off<s->len?s->len-(U)off:0;
    if(n>params[1])n=params[1];
    if(params[0]+n<params[0]){r[0]=1;return;}
    for(U i=0;i<n;i+=4096){
        U len=n-i>4096?4096:n-i;
        if(api->guest_write_bytes(api,params[0]+i,s->data+off+i,len)){r[0]=1;return;}
    }
    if(r[0]&&api->guest_write_u32(api,r[0],n)){r[0]=1;return;}
    r[0]=0;
}
static void scene_size(Registers *c){
    U ix=c->r[1]-HANDLE_BASE;
    if(ix>=NSCENE){delegate(c,previous[2]);return;}
    uint64_t n=scenes[ix].len;
    c->r[0]=api->guest_write_bytes(api,c->r[0],&n,8)?1:0;
}
static void scene_close(Registers *c){
    if(c->r[0]-HANDLE_BASE>=NSCENE){delegate(c,previous[3]);return;}
    c->r[0]=0;
}
static int install_stream(void){
    Service fn[]={scene_open,scene_read,scene_size,scene_close};
    for(int i=4;i<NSCENE;i++){
        if(archive_slot(i))continue;
        Scene *s=scenes+i;
        void *data=NULL;int n=0;
        int failed=s->patch?api->asset_read(api,s->patch,&data,&n):
            api->romfs_read(api,"app:/nativeNX/sound/bgm/map/v04/wav/v04a00.opus",&data,&n,8<<20);
        if(failed||n<64){logmsg("missing stream %d",i);return 0;}
        s->data=data;s->len=n;
    }
    for(int i=0;i<NSCENE;i++)if(archive_slot(i)&&!merge(scenes+i)){logmsg("cannot prepare %s",scenes[i].patch);return 0;}
    for(int i=0;i<4;i++){
        char label[64];snprintf(label,sizeof label,"YukumoHall.fs.%d",i);
        previous[i]=get(slots[i]);
        entries[i]=reg_service(label,fn[i]);
        if(!previous[i]||!entries[i])return 0;
    }
    for(int i=0;i<4;i++)put(slots[i],entries[i]);
    return 1;
}
static void release_stream(void){
    for(int i=0;i<4;i++)if(entries[i]&&get(slots[i])==entries[i])put(slots[i],previous[i]);
    for(U i=0;i<NSCENE;i++){if(archive_slot(i))free(scenes[i].data);else if(scenes[i].data)api->asset_free(scenes[i].data);scenes[i].data=NULL;}
}
