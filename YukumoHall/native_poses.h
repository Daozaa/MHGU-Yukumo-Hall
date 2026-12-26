// Convert local offsets to live LMT pointers once. Only one hunter motion
// slot is temporarily rebound. The GU event list stays owned by its LMT.
#include "generated_poses.h"
typedef struct {U slot,id;const unsigned char *buf;U size,ptr;} Pose;
#define POSE(code,id) {code,id,pose##id,sizeof(pose##id),0}
static Pose poses[]={
    POSE(SIT_DOWN,60),POSE(SOAK,61),POSE(STAND_UP,62),
    POSE(LIE_DOWN,64),POSE(LEAN,66),POSE(FOOTBATH,63)
};
#undef POSE
static U bound_addr,old_clip,new_clip,owner_lmt;
static void unbind_motion(void){
    if(bound_addr&&get(owner_lmt)==0x544d4c&&get(bound_addr)==new_clip)put(bound_addr,old_clip);
    bound_addr=0;
}
static void free_poses(void){
    unbind_motion();
    for(U i=0;i<sizeof poses/sizeof *poses;i++){
        if(poses[i].ptr)api->guest_free(api,poses[i].ptr);
        poses[i].ptr=0;
    }
}
static int bind_motion(U pl,U code){
    Pose *p=NULL;
    for(U i=0;i<sizeof poses/sizeof *poses;i++)if(poses[i].slot==code)p=&poses[i];
    if(!p||!api->guest_alloc||!api->guest_free)return 0;
    U r=get(pl+0xf04+4*(code>>8)),lmt=r?get(r+0x64):0;
    if(!lmt||get(lmt)!=0x544d4c||(code&255)>=get(lmt+4)>>16)return 0;
    U entry=lmt+8+4*(code&255),original=get(entry);
    if(!original)return 0;
    if(!p->ptr){
        U count=0,fixups[65]={0};
        memcpy(&count,p->buf+4,4);
        if(count>32||p->size<64+count*36)return 0;
        for(U j=0;j<count;j++){
            fixups[1+j*2]=64+j*36+12;
            fixups[2+j*2]=64+j*36+32;
        }
        p->ptr=rm_guest_upload_relative(api,p->buf,p->size,fixups,1+count*2);
        if(!p->ptr)return 0;
    }
    // Use the prop-free idle event list. A tavern gesture's prop events
    // would otherwise spawn mugs on unrelated imported animations.
    U idle=get(pl+0xf04+4*(SOAK>>8)),list=idle?get(idle+0x64):0;
    if(!list||get(list)!=0x544d4c||get(list+4)>>16<=(SOAK&255))return 0;
    U clip=get(list+8+4*(SOAK&255));
    if(!clip||!get(clip+52))return 0;
    put(p->ptr+52,get(clip+52));
    owner_lmt=lmt;bound_addr=entry;old_clip=original;new_clip=p->ptr;
    put(entry,new_clip);
    if(get(entry)!=new_clip){bound_addr=0;return 0;}
    logmsg("P3 4283 / 6 / %u -> %x (%u frames)",p->id,code,get(new_clip+8));
    return 1;
}