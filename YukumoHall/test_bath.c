/* Standalone test of the bath state machine with a simulated GU clock. */
#include <assert.h>
#include <stdio.h>
#include "hall.c"
// A fully populated hunter may exist for many frames before the quest is
// active. GU can still reinitialize the stats during this interval.
enum { TEST_QUEST=0x1000, TEST_DATA=0x2000, TEST_PL=0x3000, TEST_PD=0x5000 };
static U quest_phase,hunter_ready;
static uint16_t health[3]={100,100,100};
static float stamina[2]={600,600};
static int read_word(const RmHostApi *a,U addr,U *value){
    switch(addr){
        case QUEST:*value=TEST_QUEST;break;
        case TEST_QUEST+0xa4:*value=TEST_DATA;break;
        case TEST_QUEST+224:case TEST_DATA+8:*value=10301;break;
        case TEST_QUEST+80:*value=quest_phase;break;
        case TEST_PL:*value=0x8000;break;
        case TEST_PL+4:*value=1;break;
        case TEST_PL+5068:*value=hunter_ready;break;
        case TEST_PL+0x13c4:*value=TEST_PD;break;
        case 0x8000+94*4:*value=0x4a2444;break;
        default:*value=0;break;
    }
    return 0;
}
static int read_stat(const RmHostApi *a,U addr,void *dst,int len){
    if(addr==TEST_PL+0x13d6&&len==6)memcpy(dst,health,6);
    else if(addr==TEST_PL+0x13e0&&len==4)memcpy(dst,stamina,4);
    else if(addr==TEST_PL+0x13e4&&len==4)memcpy(dst,stamina+1,4);
    else assert(0);
    return 0;
}
static int write_stat(const RmHostApi *a,U addr,const void *src,int len){
    if(addr==TEST_PL+0x13d6&&len==6)memcpy(health,src,6);
    else if(addr==TEST_PL+0x13e0&&len==8)memcpy(stamina,src,8);
    else assert(0);
    return 0;
}
static void discard_log(const RmHostApi *a,int level,const char *msg){}
static void test_quest_start(void){
    static const RmHostApi fake={.guest_read_u32=read_word,.guest_read_bytes=read_stat,
                               .guest_write_bytes=write_stat,.log=discard_log};
    api=&fake;pending=1;stable=0;quest_phase=1;hunter_ready=1;
    for(int i=0;i<600;i++)boost(TEST_PL);
    assert(pending&&health[1]==100&&stamina[1]==600);
    quest_phase=2;hunter_ready=0;
    for(int i=0;i<60;i++)boost(TEST_PL);
    assert(pending&&health[1]==100&&stamina[1]==600);
    hunter_ready=1;
    for(int i=0;i<3;i++)boost(TEST_PL);
    assert(!pending&&health[0]==140&&health[1]==140&&health[2]==140);
    assert(stamina[0]==900&&stamina[1]==900);
    health[0]=85;stamina[0]=300;boost(TEST_PL);
    assert(health[0]==85&&stamina[0]==300);
    pending=1;stable=0;health[1]=150;stamina[1]=960;
    for(int i=0;i<3;i++)boost(TEST_PL);
    assert(!pending&&health[0]==85&&health[1]==150&&stamina[0]==300&&stamina[1]==960);
    puts("quest startup and one-shot checks passed");
}
static ULONGLONG ms=10000;
static U clip;
static U read_fake(U addr){return addr==1+0x4b4?clip:0;}
static float clock_fake(U addr){
    return addr==1+0x504?120.f:(ms-action_at)*.060f;
}
static void request_fake(U pl,U id,U code,float start,float lower){
    action=id;action_at=ms;clip=code;
}
static void leave_fake(U pl){seated=action=0;sit=0;clip=1;}
static void notify_fake(U id,int duration){message=id;}
static void change_fake(U p,U e){assert(!e);}
static void ignore_move(U p,float x,float y,float z){}
#define GetTickCount64() ms
#define get read_fake
#define real clock_fake
#define gesture request_fake
#define stop_bath leave_fake
#define announce notify_fake
#define change_clothes change_fake
#define move ignore_move
#define logmsg(...) ((void)0)
#define bath_frame step_bath
#define BATH_LOGIC_ONLY
#include "bath.h"
static void step(int elapsed,U key){
    ms+=elapsed;prompt=0;step_bath(1,key,2665,-152,117);
}
int main(void){
    step(0,0);assert(prompt==POOL&&!pending&&!seated);
    step(1,XKEY);assert(!seated&&!action);
    step(1,YKEY);assert(clip==SIT_DOWN);
    step(2050,0);step(300,0);assert(clip==SOAK&&prompt==SOAKING);
    step(10,YKEY);step(2200,0);assert(!pending&&!seated);
    step(100,YKEY);
    for(int i=0;i<1200;i++){
        step(16,0);assert(seated&&action==IDLE&&!pending);
    }
    step(1,YKEY);step(2200,0);assert(clip==STRETCH&&!pending);
    step(2200,0);assert(pending&&!seated);
    pending=0;step(100,YKEY);step(2050,0);step(250,XKEY);assert(action==IDLE&&clip==SOAK);
    step(2600,0);assert(seated&&!pending&&action==IDLE&&clip==SOAK);
    step(300,UP);assert(action==RECLINE);
    step(600,B);assert(seated&&!action);
    step(200,DOWN);assert(action==BOW);
    step(700,B);assert(clip==SOAK);
    step(300,A);assert(action==REST);
    step(600,B);step(300,YKEY);step(2050,0);step(2100,0);
    assert(!seated&&pending);
    pending=0;step_bath(1,A,1930,-78,550);assert(!pending&&!seated);
    puts("native bath state checks passed");
    test_quest_start();
    return 0;
}
