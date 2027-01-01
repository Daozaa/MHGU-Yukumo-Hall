// Relink / GU 1.4.0 on Windows and Android.
#include "platform.h"
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include "mod_native.h"
#include "mhgu_resource.h"
typedef uint32_t U;
static const RmHostApi *api;
static _Atomic U branch,loaded,prompt;
static void logmsg(const char *fmt,...){
    char line[320];va_list ap;va_start(ap,fmt);vsnprintf(line,sizeof line,fmt,ap);va_end(ap);
    api->log(api,1,line);
}
static U get(U addr){U v=0; if(addr)api->guest_read_u32(api,addr,&v);return v;}
static void put(U addr,U val){api->guest_write_u32(api,addr,val);}
static float real(U addr){float f=0;api->guest_read_bytes(api,addr,&f,4);return f;}
#include "stream.h"
enum { GC=0x1a8ca48, PLAYERS=0x1a85b58, AREA=0x1a979f0, PAD=0x1a8c670,
       A=0x2000, B=0x4000 };
enum { STOCK, ARRIVING, HALL, HUNT };
enum { NONE, BATH, EXIT, HOST, POOL, PREPARE, ROOM_EXIT };
enum { XKEY=0x1000,YKEY=0x8000,UP=16,RIGHT=32,DOWN=64,LEFT=128,LKEY=256 };
static U ticks,walk,ready,since,phase,in_pool,return_to_gate;
static U arriving_from_room,arriving_in_room;
static const float hall_room_spawn[]={195,-72.f,285};
static _Atomic U changing,invisible;
static uint64_t change_start;
static float change_position[3];
static U change_side;
static U part_kind=44;
static float ease(float x){float t=fmaxf(0,fminf(1,x));return t*t*(3-2*t);}
enum { IDLE, RISE, RECLINE, BOW, REST };
enum { SIT_DOWN=0x2d5, STAND_UP=0x2d6,
       LIE_DOWN=0x378, LEAN=0x374, FOOTBATH=0x333, SOAK=0x38c };
static _Atomic U seated;
static _Atomic U action;
static uint64_t sat_at,action_at;
static float anchor[3],sit,rise_from;
static _Atomic U busy,hide_weapon;
static U player(void);
// Hunter Wardrobe exposes the requested outfit on the game thread. Keep
// all five body slots under one owner, including cloth, collisions and waist.
// An older Relink can resolve the same v1 snapshot directly from the DLL.
typedef struct {
    U size,abi,flags,weapon_kind,weapon_model,weapon_key,outfit_key,mount_mode;
    char weapon_tag[64],outfit_tag[64];
} Outfit;
typedef int (*ReadOutfit)(Outfit*,U);
typedef struct {U size,version;const char *id,*name;U abi,min_size;} InterfaceQuery;
typedef struct {U size,abi;ReadOutfit query;} OutfitService;
static const OutfitService *(*interface_query)(const InterfaceQuery*);
static _Atomic U custom_outfit;
static U wardrobe_active(void){
    ReadOutfit query=NULL;
    if(interface_query){
        InterfaceQuery q={sizeof q,1,"hunter-wardrobe","wardrobe.selection",1,sizeof(OutfitService)};
        const OutfitService *s=interface_query(&q);
        if(s&&s->abi==1&&s->size>=sizeof *s)query=s->query;
    }
    if(!query)query=(ReadOutfit)wardrobe_symbol();
    if(!query)return 0;
    Outfit out={0};
    if(query(&out,sizeof out)!=1||out.abi!=1||(out.flags&1))return custom_outfit;
    return out.outfit_key!=0;
}
static void draw(RmCallHandle *c,const RmHostApi *a,void *unused){
    if(hide_weapon||invisible){
        U model=0;
        if(!a->call_arg(a,c,0,&model)&&model){
            U resource=get(model+0xf0);
            char path[65]={0};
            if(resource&&!a->guest_read_bytes(a,resource+8,path,64)){
                if(invisible&&(!strncmp(path,"player\\",7)||!strncmp(path,"otomo",5)||
                              !strncmp(path,"weapon\\",7)||model==player())){a->call_skip(a,c,0);return;}
                if(!strncmp(path,"otomo",5)&&(seated||strstr(path,"o_we"))){a->call_skip(a,c,0);return;}
                if(!strncmp(path,"weapon\\",7)||(!custom_outfit&&!strncmp(path,"player\\mod\\",11)&&strstr(path,"_wst"))){
                    a->call_skip(a,c,0);return;
                }
            }
        }
    }
    a->call_next(a,c);
}
static _Atomic U show;
static uint64_t change_at;
static _Bool (*network_up)(void);
static U player(void){
    U gc=get(GC),sp=get(PLAYERS);
    if(!gc||!sp)return 0;
    U slot=get(gc+0x30);
    return slot<4?get(sp+0x1c+slot*4):0;
}
static void clothing(RmCallHandle *c,const RmHostApi *a,void *u){
    if(!in_pool||wardrobe_active())return;
    U pl=0,kind=0,slot=0;
    a->call_arg(a,c,0,&pl);a->call_arg(a,c,2,&kind);a->call_arg(a,c,3,&slot);
    if(pl!=player())return;
    if((kind==42||kind==44)&&slot<5&&slot!=2){
        part_kind=kind;a->call_set_arg(a,c,4,620);
    }
}
static _Thread_local U partslot,sequence;
static void use_parts(RmCallHandle *c,const RmHostApi *a,void *u){
    U actor=0,slot=0;
    a->call_arg(a,c,0,&actor);a->call_arg(a,c,1,&slot);
    U prev=partslot,num=sequence;
    if(in_pool&&actor==player()&&slot<5&&slot!=2&&!wardrobe_active()){partslot=1+slot;sequence=0;}
    a->call_next(a,c);
    partslot=prev;sequence=num;
}
static void supply(RmCallHandle *c,const RmHostApi *a,void *u){
    if(!partslot){a->call_next(a,c);return;}
    U key=0,res=0,slot=partslot-1;
    a->call_arg(a,c,1,&key);
    U cache=get(0x2326a64),fn=cache?get(get(cache)+56):0;
    const char *pieces[]={"body","arm","","leg","helm"};
    U type=sequence++==0?0x58a15856:(key<0x106d0?get(0x17a0ce4+8*key):0);
    if(fn){
        char path[80],gender=part_kind==42?'m':'f';
        snprintf(path,80,"player\\mod\\%c\\pl620\\%c_%s620",gender,gender,pieces[slot]);
        U crc=~0u;
        for(char *p=path;*p;p++){
            crc^=*p;for(int b=0;b<8;b++)crc=(crc>>1)^((0-(crc&1))&0xedb88320);
        }
        U params[]={cache,fn,crc,type};a->guest_call(a,fn,params,4,&res);
    }
    if(res||sequence>1)a->call_skip(a,c,res);else a->call_next(a,c);
}
static U bath_keys;
static U captured_keys(U pad){
    if(changing||seated){
        U modifiers=pad?get(pad+0x6bf4):0;
        return 0xf000|((modifiers&LKEY)?0:UP|DOWN|LEFT|RIGHT);
    }
    return prompt==BATH||prompt==HOST||prompt==PREPARE||prompt==ROOM_EXIT||prompt==EXIT||
           (in_pool&&prompt==POOL)?A:0;
}
static void gameplay(RmCallHandle *c,const RmHostApi *a,void *u){
    if((phase!=HALL&&prompt!=ROOM_EXIT)||busy||!show)return;
    U key=0;
    U block=captured_keys(get(PAD));
    if(block&&!a->call_arg(a,c,1,&key))a->call_set_arg(a,c,1,key&~block);
}
static void walking(RmCallHandle *call,const RmHostApi *a, void *user){
    walk=ticks;
    if((phase!=HALL&&prompt!=ROOM_EXIT)||busy||!show)return;
    U pad=get(PAD);
    if(!pad)return;
    U key=get(pad+0x6bfc),block=captured_keys(pad);
    if(key&block){
        bath_keys|=key&block;
        put(pad+0x6bfc,key&~block);
    }
}
static void move(U pl,float x,float y,float z){
    float pos[]={x,y,z};
    api->guest_write_bytes(api,pl+64,pos,12);
}
static void face(U pl,uint16_t yaw){
    float half_angle=yaw*(3.141592654f/65536);
    const float rotation[]={0,sinf(half_angle),0,cosf(half_angle)};
    api->guest_write_bytes(api,pl+0xfec,&yaw,sizeof yaw);
    api->guest_write_bytes(api,pl+0x14a0,&yaw,sizeof yaw);
    api->guest_write_bytes(api,pl+80,rotation,sizeof rotation);
}
static void restore_offset(void);
static void unbind_motion(void);
static void clear_bath(void){
    unbind_motion();
    restore_offset();
    seated=action=bath_keys=0;
    sit=0;
}
static U find_res(const char *path,U type);
static const char staff_path[]="npc\\tables\\baseData\\base_v00";
enum { STAFF_COUNT=23, STAFF_STRIDE=28, COUNTER_CAT_ROW=4 };
static U seat_resource,seat_table,loc_table;
static uint8_t counter_cat_tail[(STAFF_COUNT-COUNTER_CAT_ROW)*STAFF_STRIDE];
static U row_id(U addr){return get(addr)&255;}
static U half(U addr){return get(addr)&0xffffu;}
static void set_row(U addr,uint8_t v){api->guest_write_bytes(api,addr,&v,1);}
// The village ACN has five actions. Borrow the distant type-16 action
// only while at the door. Never write back into a reloaded resource.
static U gate_resource,gate_row,gate_camera;
static unsigned char gate_backup[32];
static const float gate_pos[4]={-729,-874,-480,0};
static void gate_zone(int at_door){
    if(!at_door&&!gate_row)return;
    const char *path="stage\\v04\\v04a00\\v04a00";
    U r=gate_row&&rm_mhgu_resource_matches(api,gate_resource,path,0x58ace42)?
        gate_resource:find_res(path,0x58ace42);
    U rows=r&&get(r+100)==5?get(r+204):0,row=rows?rows+4*48+16:0;
    if(gate_row&&(gate_resource!=r||gate_row!=row))gate_row=0;
    if(gate_row&&!at_door){
        if(get(row+16)==3&&real(row)==gate_pos[0]&&real(row+8)==gate_pos[2])
            api->guest_write_bytes(api,row,gate_backup,sizeof gate_backup);
        gate_row=0;
    }else if(row&&at_door&&!gate_row&&row_id(row+16)==16&&fabsf(real(row)+1809)<5){
        if(api->guest_read_bytes(api,row,gate_backup,32))return;
        struct {float pos[4]; U type; float height,radius; U angle;} action={{-729,-874,-480,0},3,400,237,0};
        if(!api->guest_write_bytes(api,row,&action,sizeof action)){
            gate_row=row;gate_resource=r;
            logmsg("v04 native entrance enabled");
        }
    }
}
static void restore_staff(void){
    if(seat_table&&rm_mhgu_resource_matches(api,seat_resource,staff_path,0x6d5aaa39)&&
       get(seat_resource+108)==seat_table&&half(seat_resource+100)==STAFF_COUNT-1){
        api->guest_write_bytes(api,seat_table+COUNTER_CAT_ROW*STAFF_STRIDE,
                               counter_cat_tail,sizeof counter_cat_tail);
        set_row(seat_resource+100,STAFF_COUNT);
        if(row_id(seat_table+60)==91)set_row(seat_table+60,8);
        if(row_id(seat_table+88)==90)set_row(seat_table+88,116);
    }
    seat_resource=seat_table=0;
    if(loc_table&&get(loc_table+4)==(502u<<16)&&get(loc_table+16)==(503u<<16)){
        if(get(loc_table+28)==324u<<16)put(loc_table+28,9u<<16);
        if(get(loc_table+40)==323u<<16)put(loc_table+40,520u<<16);
    }
    loc_table=0;
}
static int recruit(void){
    U base=find_res(staff_path,0x6d5aaa39);
    U loc=find_res("npc\\tables\\npcLocateData",0x164f60ff);
    U p=base?get(base+108):0,q=loc?get(loc+108):0;
    if(!p||!q||half(base+100)!=STAFF_COUNT||half(loc+100)!=245||row_id(p+60)!=8||
       row_id(p+88)!=116||get(q+28)!=(9u<<16)||get(q+40)!=(520u<<16))return 0;
    // NPC 521 occupies the fifth stock hall cast row (base index 117).
    // Shorten the cast during the branch so GU never spawns the actor.
    U tail=p+COUNTER_CAT_ROW*STAFF_STRIDE;
    if(row_id(tail+4)!=117||api->guest_read_bytes(api,tail,counter_cat_tail,sizeof counter_cat_tail)||
       api->guest_write_bytes(api,tail,counter_cat_tail+STAFF_STRIDE,sizeof counter_cat_tail-STAFF_STRIDE))
        return 0;
    set_row(base+100,STAFF_COUNT-1);
    seat_resource=base;seat_table=p;loc_table=q;
    set_row(p+60,91);set_row(p+88,90);
    put(q+28,324u<<16);put(q+40,323u<<16);
    return 1;
}
#include "commands.h"
// v04a01 ACN has eight command rows (+204) and one spawn (+208).
// GU samples the latter before both the player and camera are initialized.
// Preserve the native ground probe height. Never redirect an ordinary visit.
static U spawn_owner,spawn_point;
static const float door_spawn[]={3349,-50,5996};
static const float curtain_spawn[]={3450,-50,5307};
static U home_marker(U r){
    if(!rm_mhgu_resource_matches(api,r,room_path,0x58ace42)||
       get(r+100)!=8||get(r+104)!=1)return 0;
    U list=get(r+208);
    return list&&!(list&3)&&rm_guest_span_valid(list,28)?list+16:0;
}
static int has_spawn(U p,const float *expected){
    float xyz[3];
    return p&&!api->guest_read_bytes(api,p,xyz,sizeof xyz)&&!memcmp(xyz,expected,sizeof xyz);
}
static void end_home_trip(void){
    if(spawn_point&&home_marker(spawn_owner)==spawn_point&&has_spawn(spawn_point,curtain_spawn))
        api->guest_write_bytes(api,spawn_point,door_spawn,sizeof door_spawn);
    spawn_owner=spawn_point=arriving_in_room=0;
}
static void prepare_home_spawn(U town){
    if(!arriving_in_room)return;
    if(ticks-arriving_in_room>900||phase!=STOCK||(town!=0&&town!=4&&town!=255)){
        end_home_trip();
        return;
    }
    if(town!=4)return;
    if(spawn_point&&home_marker(spawn_owner)==spawn_point)return;
    U r=find_res(room_path,0x58ace42),p=home_marker(r);
    if(has_spawn(p,door_spawn)&&!api->guest_write_bytes(api,p,curtain_spawn,sizeof curtain_spawn)){
        spawn_owner=r;
        spawn_point=p;
    }
}

static void reset(void){
    end_home_trip();
    restore_room_command();
    restore_commands();
    restore_staff();
    clear_bath();changing=invisible=0;
    phase=STOCK;branch=0;in_pool=0;arriving_from_room=0;
    show=prompt=hide_weapon=0;loaded=0;
    logmsg("stock route restored");
}
// Change view, projection and HUD marker view only during a Yukumo visit.
typedef struct {float x,y,z,w;} V4;
typedef struct {float fov; V4 eye,up,target;} Camera;

static U return_blend,view_active,stable_views,view_tick;

// The south spawn camera can lag hundreds of units behind a sprinting
// hunter. Check the entire native pose, once per update (three view hooks).
static float landing_follow(const Camera *v,float x,float y,float z){
    int close=fabsf(v->target.x-x)<24 && fabsf(v->target.z-z)<18 &&
              fabsf(v->target.y-y-195)<35 && fabsf(v->eye.x-x)<40 &&
              fabsf(v->eye.y-y-200)<40 && fabsf(v->eye.z-z-500)<18 &&
              fabsf(v->fov-57)<2;
    if(!close||z<1070||return_to_gate){
        stable_views=0;
        return 0;
    }
    if(view_tick!=ticks){
        view_tick=ticks;
        if(stable_views<16)stable_views++;
    }
    return ease((stable_views-5.f)/11.f)*ease((z-1070)/150);
}

static _Thread_local Camera saved;
static _Thread_local U changed;
static const float preset[]={339,485,55,202,-62,331,450,54,202,-104};
static void camera_before(RmCallHandle *c,const RmHostApi *a,void *user){
    changed=0;
    if(!view_active&&!gate_camera&&!return_blend)return;
    U cam=0,pl=player();
    if(!pl||a->call_arg(a,c,(int)(uintptr_t)user,&cam)||!cam)return;
    if(a->guest_read_bytes(a,cam+60,&saved,sizeof saved))return;
    if(!(saved.fov>8&&saved.fov<110&&real(cam+48)>600))return;
    float x=real(pl+64),y=real(pl+68),z=real(pl+72);
    Camera t=saved;
    if(!view_active){
        // Vanilla clamps the village camera to the foot of the stairs.
        if(phase!=STOCK)return;
        if(return_to_gate){x=-782;y=-874;z=-356;}
        // On leaving the guild GU can retain the *south village spawn*
        // as its target until the last step. Blend in player space to
        // v04's measured landing pose, never to the stale spawn camera.
        float top=ease((210-z)/455);
        float stairs=ease((1120-z)/690);
        float follow=landing_follow(&saved,x,y,z);
        float dx=(-.11f*x-91+top*(-.84f*x-751))*stairs;
        t.eye=(V4){x+dx,y+200+stairs*(-24+12*top),z+500-stairs*(52+96*top),saved.eye.w};
        t.target=(V4){x+top*(-820-x)*.30f,y+195-stairs*(31+49*top),z,saved.target.w};
        // The camera passes directly through the hanging bath sign at
        // z=910. Ease under its lower corner, without moving the prop.
        float arch=ease((z-175)/235)*ease((765-z)/225);
        t.eye.y-=72*arch;
        t.target.y-=13*arch;
        t.fov=57-6*stairs;
        t.eye.x+=follow*(saved.eye.x-t.eye.x);
        t.eye.y+=follow*(saved.eye.y-t.eye.y);
        t.eye.z+=follow*(saved.eye.z-t.eye.z);
        t.target.x+=follow*(saved.target.x-t.target.x);
        t.target.y+=follow*(saved.target.y-t.target.y);
        t.target.z+=follow*(saved.target.z-t.target.z);
        t.fov+=follow*(saved.fov-t.fov);
        t.up=(V4){0,1,0,saved.up.w};
        if(!a->guest_write_bytes(a,cam+60,&t,sizeof t))changed=cam;
        return;
    }
    float mix=1;
    if(changing){
        mix=ease(((float)(clock_ms()-change_start)-965)/620);
        x=change_position[0]*(1-mix)+x*mix;
        y=change_position[1]*(1-mix)+y*mix;
        z=change_position[2]*(1-mix)+z*mix;
    }
    float bath=changing?(change_side?mix:1-mix):(float)in_pool;
    float view[5];
    for(int i=0;i<5;i++)view[i]=preset[i]*(1-bath)+preset[i+5]*bath;
    const float *p=view;
    t.fov=p[2];
    t.eye=(V4){x+p[4],y+p[0],z+p[1],saved.eye.w};
    t.target=(V4){x,y+p[3],z,saved.target.w};
    if(bath<1){
        // Keep the player's silhouette clear of the foreground curtain and umbrella.
        float east=(1-bath)*fminf(1,fmaxf(0,(x-920)/455));
        t.eye.x+=east*36;
        t.eye.y-=east*28;
        t.target.y-=east*13;
        float dx=(x-1595)/560,dz=(z+100)/560;
        float lift=fmaxf(0,1-dx*dx-dz*dz);
        t.eye.y+=lift*lift*146;
        t.target.y+=lift*lift*28;
    }
    if(bath>0){
        float west=(1-ease((x-1420)/770))*bath,water=ease((x-2230)/450)*bath;
        float tea=1-ease(fabsf(x-1930)/340);
        t.eye.x-=west*12;
        t.eye.y+=tea*45*bath;
        t.eye.y+=west*16;
        t.target.y+=west*10;
        t.eye.z-=water*12;
        t.eye.y-=water*62;
        t.eye.x+=water*(28+(x-2700)*.24f);
        t.target.y-=water*30;

    }
    if(in_pool&&sit>0){t.target.y-=28*sit;t.eye.z-=17*sit;}
    t.up=(V4){0,1,0,saved.up.w};

    if(!a->guest_write_bytes(a,cam+60,&t,sizeof t))changed=cam;
}
static void camera_after(RmCallHandle *c,const RmHostApi *a,void *user){
    if(changed)a->guest_write_bytes(a,changed+60,&saved,sizeof saved);
    changed=0;
}

static U find_res(const char *path,U type){
    return rm_mhgu_resource_borrow(api,get(0x2326a64),path,type);
}
static _Thread_local U setting_clip;
static void keep_clip(RmCallHandle *c,const RmHostApi *a,void *user){
    if(seated&&!setting_clip&&phase==HALL){
        U model=0,layer=0;
        if(!a->call_arg(a,c,0,&model)&&!a->call_arg(a,c,1,&layer)&&!layer&&model==player()){
            a->call_skip(a,c,1);return;
        }
    }
    a->call_next(a,c);
}
static int play_clip(U pl,U code,float blend,float start,float speed){
    U args[]={pl,0,code,0},result=0;
    float floats[]={blend,start,speed};
    U res=get(pl+0xf04+4*(code>>8)),lmt=res?get(res+0x64):0;
    if(!lmt||get(lmt)!=0x544d4c||(code&255)>=get(lmt+4)>>16||!get(lmt+8+4*(code&255)))return 0;
    setting_clip=1;
    int ok=!api->guest_call_fp(api,0xb54640,args,4,floats,3,NULL,0,&result,NULL,NULL);
    setting_clip=0;return ok;
}
#include "native_poses.h"
#include "bath.h"
#include "scenery.h"
// Keep the curtain trigger south of the attendant's conversational area.
static int by_curtain(float x,float z){
    return x>893&&x<1120&&z>516&&z<686;
}
static int enter_yukumo(U area,int from_room){
    if(!recruit()){
        logmsg("NPC table mismatch, keeping stock route");
        return 0;
    }
    restore_room_command();
    end_home_trip();
    gate_zone(0);
    gate_camera=return_blend=stable_views=0;
    logmsg("Yukumo staff ready");
    loaded=0;branch=1;since=ticks;phase=ARRIVING;
    arriving_from_room=from_room;
    put(area+0x2f0,0);put(area+0x398,1);
    return 1;
}
static void frame(RmCallHandle *call,const RmHostApi *a, void *user){
    ticks++;
    if(!ready){
        ready=install_stream()?1:2;
        logmsg("route ready=%u, GU resource table=%s",ready,
               rm_mhgu_resource_table_layout(api)==2?"expanded":"stock");
    }
    if(ready!=1)return;
    U area=get(AREA),gc=get(GC),pl=player(),pad=get(PAD);
    U town=gc?get(gc+0x4c)&255:255;
    U key=pad?get(pad+0x6bfc):0;
    U q=area?get(area+0x398):0;
    U mode=area?get(area+0xb8):0;
    prompt=show=0;
    view_active=phase==HALL&&town==0&&mode==1&&pl;
    hide_weapon=view_active&&in_pool;
    if(town!=4||phase!=STOCK||network_up()){
        gate_camera=0;
        gate_zone(0);
        return_blend=stable_views=0;
    }
    uint64_t now=clock_ms();
    if(view_active&&!q)animate_stage(now);
    else if(phase!=HALL)vb_address=0;

    if(network_up()){
        restore_room_command();
        return_to_gate=0;end_home_trip();
        if(phase!=STOCK)reset();
        return;
    }
    prepare_home_spawn(town);
    if(return_to_gate&&town==4&&!return_blend)return_blend=1;
    if(phase==ARRIVING){
        if(town==0 && loaded==7){phase=HALL;logmsg("Yukumo loaded");}
        else if((town!=4&&town!=0)||ticks-since>1800)reset();
        return;
    }
    if(phase==HALL){
        if(q==1&&town==0&&area&&get(area+0xb8)==1){reset();return;}
        if(town==255){
            restore_commands();clear_bath();phase=HUNT;since=ticks;in_pool=0;
            logmsg("leaving for quest");
        }else if(town!=0){reset();return;}
    }
    if(phase==HUNT){
        if(town==255){
            if(!gc && ticks-since>3600)reset();
            return;
        }
        if(town!=0){reset();return;}
        phase=HALL;logmsg("returned from quest");
    }
    if(!area||!pl||mode!=1||q){
        restore_room_command();
        return;
    }
    float x=real(pl+64),y=real(pl+68),z=real(pl+72);
    busy=(get(area+0x2c8)&0x100)!=0;
    if(return_to_gate){
        if(ticks-return_to_gate>900||(town!=4&&town!=0))return_to_gate=return_blend=0;
        else if(town==4&&z>3500&&y< -1800){
            move(pl,-782,-874,-356);
            // GU rebuilds the pose from its current and target yaw each
            // tick. Set both once on spawn, then leave steering to the pad.
            face(pl,0);
            return_blend=1;stable_views=0;
            logmsg("returned to door, facing village");
            return_to_gate=0;
            return;
        }
    }
    if(arriving_in_room&&town==4){
        if(fabsf(x-curtain_spawn[0])<14&&fabsf(z-curtain_spawn[2])<14){
            face(pl,0);
            end_home_trip();
            logmsg("Yukumo native home spawn at the red curtain");
            return;
        }
        if(fabsf(x-door_spawn[0])<14&&fabsf(z-door_spawn[2])<14){
            end_home_trip();
            logmsg("Home marker unavailable, keeping native door");
        }
    }
    if(arriving_from_room&&phase==HALL&&town==0&&fabsf(x-681)<90&&fabsf(z-639)<115){
        move(pl,hall_room_spawn[0],hall_room_spawn[1],hall_room_spawn[2]);
        face(pl,0x4000);
        arriving_from_room=0;
        logmsg("Yukumo hall arrival at the green curtain");
        return;
    }
    if(arriving_from_room&&ticks-since>900)arriving_from_room=0;
    if(phase==STOCK&&town==4){
        gate_camera=x>-1210&&x< -425&&z> -550&&z<1260&&y> -1510;
        gate_zone(gate_camera&&z<330);
        if(gate_camera&&z<1000)return_blend=1;
        if(!gate_camera&&!return_to_gate&&return_blend&&
           (stable_views>=16||z>2700||z< -550||x< -2100||x>550)){
            logmsg("landing handoff after %u stable views at %.0f %.0f",stable_views,x,z);
            return_blend=stable_views=0;
        }
    }
    // The red curtain is clear of the original house exit and to the
    // left of the housekeeper's usual interaction point.
    if(phase==STOCK&&town==4&&!busy&&ticks-walk<=3&&
       x>3375&&x<3500&&y>-2&&y<52&&z>5220&&z<5380&&room_command(x,y,z)){
        show=1;prompt=ROOM_EXIT;
        if((key|bath_keys)&A){
            bath_keys=0;
            enter_yukumo(area,1);
        }
        return;
    }
    restore_room_command();
    if(phase!=HALL)bath_keys=0;
    if(ticks-walk>3){
        if(view_active)village_command(pl,NONE);
        return;
    }
    if(!busy&&phase==STOCK&&town==4&&gate_row&&
       (x+729)*(x+729)+(z+480)*(z+480)<=237*237){
        if((key&A)&&enter_yukumo(area,0))logmsg("gate requested %.0f %.0f",x,z);
    }
    if(phase!=HALL||town!=0)return;
    show=1;

    hide_weapon=in_pool;
    if(in_pool){
        U outfit=wardrobe_active();
        if(custom_outfit!=outfit){
            custom_outfit=outfit;
            logmsg("appearance owner changed to %s",outfit?"wardrobe":"bath");
        }
    }
    if(busy){bath_keys=0;village_command(pl,NONE);return;}
    key|=bath_keys;bath_keys=0;
    // Hunter Wardrobe's L + D-pad combinations are not spring gestures.
    if(pad&&(get(pad+0x6bf4)&LKEY)&&(key&(UP|DOWN|LEFT|RIGHT)))key&=~(UP|DOWN|LEFT|RIGHT|LKEY);
    if(changing){advance_change(pl,now);return;}
    if(in_pool)bath_frame(pl,key,x,y,z);
    else if(x<310&&z>110&&z<455){
        prompt=PREPARE;
        if(key&A){
            put(area+0x2f0,2);put(area+0x398,0xc);reset();
            arriving_in_room=ticks;
            logmsg("Yukumo home");
        }
    }else if(by_curtain(x,z)){
        prompt=BATH;
        if(key&A)change_clothes(pl,1);
    }else if(x>380&&x<967&&z>718){
        prompt=EXIT;
        if(key&A){
            put(area+0x2f0,2);put(area+0x398,0xb);reset();return_to_gate=ticks;
        }
    }
    if(phase==HALL)village_command(pl,changing||seated?NONE:prompt);
}
RM_NATIVE_EXPORT int rmod_init(const RmHostApi *a){
    api=a;
    if(!a||!RM_HOST_HAS_FIELD(a,last_error)||!a->guest_call_fp||a->game_base(a)!=0x200000)return -1;
    if(get(0xb54640)!=0xe92d4ff0||get(0x47b34c)!=0xe92d41f0||get(0x47b354)!=0xe1a06000)return -2;
    reg_service=(void*)host_symbol("hle_register");delegate=(void*)host_symbol("guest_call");
    interface_query=(void*)host_symbol("rm_native_query_interface");
    network_up=(void*)host_symbol("ldn_net_up");
    if(!network_up||!reg_service||!delegate){
        logmsg("Relink is missing a native file service or network status export");
        return -3;
    }
    int h;
    if(a->hook_add_addr(a,0x992728,RM_HOOK_BEFORE,0,walking,NULL,0,&h))return -5;
    if(a->hook_add(a,"game.update",RM_HOOK_AFTER,0,frame,NULL,0,&h))return -6;
    const U view[]={0x21c33c,0x21c358,0x21c380};
    for(U i=0;i<3;i++){
        if(a->hook_add_addr(a,view[i],RM_HOOK_BEFORE,0,camera_before,(void*)(uintptr_t)(i<2),0,&h)||
           a->hook_add_addr(a,view[i],RM_HOOK_AFTER,0,camera_after,NULL,0,&h))return -7;
    }
    if(a->hook_add(a,"game.model.draw",RM_HOOK_AROUND,0,draw,NULL,0,&h))return -8;
    if(a->hook_add_addr(a,0x47b34c,RM_HOOK_BEFORE,0,clothing,NULL,0,&h))return -9;
    if(a->hook_add_addr(a,0x488d10,RM_HOOK_AROUND,0,use_parts,NULL,0,&h))return -10;
    if(a->hook_add_addr(a,0x352960,RM_HOOK_AROUND,0,supply,NULL,0,&h))return -11;
    if(a->hook_add_addr(a,0x5de4b0,RM_HOOK_BEFORE,0,gameplay,NULL,0,&h))return -12;
    if(a->hook_add_addr(a,0xb54640,RM_HOOK_AROUND,0,keep_clip,NULL,0,&h))return -14;
    logmsg("Yukumo hall 0.9.7 ready");
    return 0;
}
RM_NATIVE_EXPORT void rmod_shutdown(void){end_home_trip();restore_room_command();restore_commands();if(hint_mem)api->guest_free(api,hint_mem);free_poses();restore_offset();restore_staff();release_stream();}
