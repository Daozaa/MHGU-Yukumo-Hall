// The generated spans refer exclusively to the stage produced by build.py.
// No screen-space rendering. GU consumes the updated positions, per-vertex
// colours and texture coordinates through its normal village render passes.
typedef struct {float x,y,z; int8_t n[4]; _Float16 u,v; uint8_t c[4];} Vertex;
_Static_assert(sizeof(Vertex)==24,"Unexpected stage stride");
typedef struct {U first,count,mesh,lamp; float x,y,z;} Track;
#include "generated_motion.h"
static Vertex source[HALL_VERTICES];
static U vb_address,stage_model;
static ULONGLONG vb_start,last_update;
static float fract(float x){return x-floorf(x);}
static void animate_stage(ULONGLONG now){
    if(now-last_update<31)return;
    last_update=now;
    const char *path="stage\\v00\\v00a00\\v00a00";
    if(!vb_address||!rm_mhgu_resource_matches(api,stage_model,path,0x58a15856))
        stage_model=find_res(path,0x58a15856);
    U r=stage_model;
    if(!r||get(r+0x8c)!=HALL_VERTICES||get(r+0x9c)!=sizeof source)return;
    U vb=get(r+0xa4),data=vb?get(vb+0x18):0;
    if(!data||get(vb+0x14)!=sizeof source)return;
    if(data!=vb_address){
        if(rm_guest_buffer_read(api,data,source,sizeof source))return;
        vb_address=data;vb_start=now;
        logmsg("P3 stage %u animated spans, %u vertices",(U)(sizeof tracks/sizeof *tracks),HALL_VERTICES);
    }
    U pl=player();
    float px=real(pl+64),py=real(pl+68),pz=real(pl+72);
    float t=(now-vb_start)*.001f;
    for(U k=0;k<sizeof tracks/sizeof *tracks;k++){
        const Track *g=&tracks[k];
        U m=g->mesh,i=g->lamp,torch=m<141?0:m<145?1:m<149?2:m<154?3:m<159?4:5;
        float phase=t*(1.86f+.12f*(i%5))+2.48f*i;
        float angle=.068f*sinf(phase)+.019f*sinf(.64f*phase+1.4f);
        float flicker=.94f+.21f*sinf(t*12.31f+torch)+.13f*sinf(t*24.94f+1.6f*torch);
        U sprite=((U)(t*15)+torch*7)&15;
        float fall=fract(t*.139f+m*.383f);
        Vertex out[160];
        for(U j=0;j<g->count;j++){
            U index=g->first+j;
            Vertex p=source[index];
            if(i){
                float x=p.x-g->x,y=p.y-g->y;
                p.x=g->x+x*cosf(angle)-y*sinf(angle);
                p.y=g->y+y*cosf(angle)+x*sinf(angle);
                p.z+=.026f*y*sinf(phase*.71f);
                if(m>=128&&m<=134)p.c[3]*=.93f+.06f*sinf(phase);
            }else if(m==33){
                float a=.074f*sinf(t*1.93f),x=p.x-326,y=p.y-44;
                p.x=326+x*cosf(a)-y*sinf(a);
                p.y=44+y*cosf(a)+x*sinf(a);
            }else if(m==2)p.u+=fract(t*.004f);
            else if(m==5||m==6||m==7){
                float a=t*(m==7?.084f:.044f),x=p.x-1380,z=p.z-73;
                p.x=1380+x*cosf(a)-z*sinf(a);
                p.z=73+z*cosf(a)+x*sinf(a);
                p.y+=15*sinf(t*1.4f+j/4);
                if(m==7&&((j/4)&1))p.y+=5*sinf(t*9+j/4);
            }else if(m>=136&&m<=162){
                if(m==136||m==137||m==141||m==142||m==145||m==146||
                   m==149||m==150||m==154||m==155||m==159||m==160){
                    // Each 4x4 flipbook occupies 240 pixels of the 1024 atlas.
                    p.u+=(sprite&3)*(60.f/1024);p.v+=(sprite>>2)*(60.f/1024);
                }else{
                    p.c[3]=(uint8_t)fminf(255,p.c[3]*flicker);
                    p.c[1]=(uint8_t)(p.c[1]*(.85f+.15f*flicker));
                }
            }else if(m==165||m==171){
                p.v-=fract(.46f*t);
            }else if(m>=166&&m<=175){
                if(m==170)p.v-=fract(.39f*t);
                else p.u+=fract(t*(1.22f+.11f*(m%4)));
            }else if(m==164||(m>=117&&m<=119)){
                p.u+=fract(t*.065f);
                p.v-=fract(t*.034f);
            }else if(m>=176&&m<=182){
                p.y-=fall*420;
                p.x+=58*sinf(t*2.2f+m);
                p.z+=54*cosf(t*1.48f+m);
                p.c[3]*=ease(fall*9)*ease((1-fall)*8);
            }else if(m==191){
                p.x+=px-681;
                p.z+=pz-639;
                p.y=py+3.8f;
                if(invisible||py< -128)p.c[3]=0;
            }else if(m>=200&&m<222){
                if(recovery&&now-recovery<1820){
                    U n=m-200;
                    float life=((now-recovery)*.001f-.065f*(n%8))/1.25f;
                    float alpha=ease(life*6)*ease((1-life)*2.2f);
                    float a=n*2.39996f+life*1.16f,r=(40+43*life)*(n<10?.78f:1);
                    float size=n<10?32:8+4*(n%3);
                    float h=j&1?size:-size,v=j&2?-size:size;
                    p.x=px+r*cosf(a)+h;
                    p.y=py+34+life*178+(n%5)*9+v;
                    p.z=pz+r*sinf(a)+.19f*h-.32f*v;
                    p.c[0]=n<10?28:107;p.c[1]=159;p.c[2]=62;
                    p.c[3]=(uint8_t)(alpha*(n<10?48:174));
                }
            }else if(m==190){
                p.x+=24*sinf(.62f*t+k);
                p.y+=12*sinf(t*.9f+k*1.6f);
            }
            out[j%160]=p;
            if(j%160==159||j+1==g->count){
                U len=j%160+1;
                if(api->guest_write_bytes(api,data+(index+1-len)*24,out,len*24))return;
            }
        }
    }
}
