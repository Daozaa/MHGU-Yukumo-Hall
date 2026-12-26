/* Standalone test of the bath state machine with a simulated GU clock. */
#include <assert.h>
#include <stdio.h>
#include "hall.c"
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
static void change_fake(U p,U e){assert(!e);}
static void ignore_move(U p,float x,float y,float z){}
#define GetTickCount64() ms
#define get read_fake
#define real clock_fake
#define gesture request_fake
#define stop_bath leave_fake
#define change_clothes change_fake
#define move ignore_move
#define logmsg(...) ((void)0)
#define bath_frame step_bath
#define BATH_LOGIC_ONLY
#include "bath.h"
static void step(int elapsed,U key){
    ms+=elapsed;prompt=0;step_bath(1,key,2665,-152,117);
}
static void seated_idle(void){
    step(600,A);assert(clip==SIT_DOWN&&seated);
    step(2050,0);step(300,0);assert(clip==SOAK&&prompt==NONE);
}
static void cancel(void){
    step(1,B);assert(action==RISE&&clip==STAND_UP);
    step(2050,0);assert(!seated&&clip==1&&!action);
}
static void test_landing(void){
    Camera c={57,{-746,-1257,1780,1},{0,1,0,0},{-746,-1262,1280,1}};
    const float x=-746,y=-1457,z=1280;
    // The player may already be past the old handoff on a sprint.
    ticks=1;
    c.target.z+=633;c.eye.z+=633;
    assert(landing_follow(&c,x,y,z)==0&&stable_views==0);
    c.target.z-=633;
    assert(landing_follow(&c,x,y,z)==0);
    c.eye.z-=633;
    for(int i=0;i<9;i++){
        ticks++;
        for(int j=0;j<3;j++)assert(landing_follow(&c,x,y,z)<1);
    }
    assert(stable_views==9);
    c.target.y-=500;ticks++;
    assert(landing_follow(&c,x,y,z)==0&&stable_views==0);
    c.target.y+=500;
    for(int i=0;i<16;i++){
        ticks++;
        float w=landing_follow(&c,x,y,z);
        assert(w>=0&&w<=1);
        if(i<5)assert(w==0);
    }
    assert(stable_views==16&&landing_follow(&c,x,y,z)==1);
    return_to_gate=1;
    assert(landing_follow(&c,x,y,z)==0);
    return_to_gate=0;
}
int main(void){
    test_landing();
    assert(by_curtain(994,595));
    assert(!by_curtain(1105,407)&&!by_curtain(871,392));
    assert(!by_curtain(1120,600)&&!by_curtain(965,719));
    step(0,0);assert(prompt==POOL&&!seated);
    in_pool=1;assert(captured_keys(0)==A);
    step(1,XKEY);step(1,YKEY);step(1,B);assert(!seated);
    step(1,A);assert(seated);
    cancel(); // During entry
    seated_idle();
    for(int i=0;i<1200;i++){
        step(16,0);assert(seated&&action==IDLE&&prompt==NONE&&clip==SOAK);
    }
    step(10,A);step(10,YKEY);assert(action==IDLE);
    cancel(); // A long soak ends with the same stand-up animation
    const U keys[]={UP,DOWN,LEFT,RIGHT},types[]={RECLINE,BOW,REST,REST};
    for(int i=0;i<4;i++){
        seated_idle();
        assert((captured_keys(0)&keys[i])&& (captured_keys(0)&B));
        step(1,keys[i]);assert(action==types[i]&&prompt==NONE);
        step(300,0);cancel();
        seated_idle();
        step(1,keys[i]);step(2100,0);assert(action==IDLE&&clip==SOAK);
        cancel();
    }
    step_bath(1,A,1930,-78,550);assert(!seated);
    prompt=0;step_bath(1,0,1479,-78,593);assert(prompt==HOST);
    prompt=0;step_bath(1,0,1548,-78,397);assert(prompt==NONE);
    puts("Camera, curtain, A, B, D-pad, long soak, idle and cancellation checks passed");
    return 0;
}
