// The generated spans refer exclusively to the stage produced by build.py.
// No screen-space rendering. GU consumes the updated positions, per-vertex
// colours and texture coordinates through its normal village render passes.
typedef struct {float x,y,z; U normal; _Float16 u,v; uint8_t c[4];} Vertex;
_Static_assert(sizeof(Vertex)==24,"Unexpected stage stride");
typedef struct {U first,count,mesh,lamp; float x,y,z;} Track;
#include "generated_motion.h"
static Vertex source[HALL_VERTICES];
static U vb_address,stage_model;
static uint64_t vb_start,last_update;
static float fract(float x){return x-floorf(x);}
// Capillary waves follow the two spillways. A moving hunter leaves a
// decaying wake in world coordinates even after the camera comes to rest.
typedef struct {float x,z,t,force;} Wake;
static Wake rings[4];
static U ring_index;
static float last_step,previous_x,previous_z;
static U immersed,last_posture;
static void disturb(float t,float x,float y,float z){
    U wet=in_pool&&!changing&&x>2200&&y< -116;
    U posture=seated?1+action:0;
    float dx=x-previous_x,dz=z-previous_z;
    int step=(dx*dx+dz*dz>760&&t-last_step>.23f);
    if(wet&&(!immersed||posture!=last_posture||step||t-last_step>1.76f)){
        float force=(!immersed||posture!=last_posture)?1.45f:step?.95f:.36f;
        rings[ring_index++%4]=(Wake){x,z,t,force};
        previous_x=x;previous_z=z;last_step=t;
    }
    immersed=wet;last_posture=posture;
}
static void wave(Vertex *p,U layer,float t){
    float x=p->x,z=p->z;
    float a=.017f*x+.043f*z-2.24f*t,b=.032f*x-.018f*z+1.63f*t;
    float h=.77f*sinf(a)+.53f*cosf(b);
    float sx=.0131f*cosf(a)-.0170f*sinf(b),sz=.0331f*cosf(a)+.0095f*sinf(b);
    float crest=0;
    for(U k=0;k<4;k++){
        const Wake *w=rings+k;
        float age=t-w->t;
        if(!w->force||age<0||age>2.25f)continue;
        float dx=x-w->x,dz=z-w->z,r=sqrtf(dx*dx+dz*dz+1);
        float q=r-36-age*116;
        if(fabsf(q)>=92)continue;
        float force=w->force*ease(1-age/2.25f)*ease(1-fabsf(q)/92);
        float ridge=force*cosf(.072f*q);
        h+=2.7f*ridge;
        float slope=-.195f*force*sinf(.072f*q)/r;
        sx+=dx*slope;sz+=dz*slope;
        crest+=fmaxf(0,ridge);
    }
    p->y+=h;
    float k=511.f/sqrtf(1+sx*sx+sz*sz);
    p->normal=0xc0000000u|(U)(511.5f-k*sx)|((U)(511.5f+k)<<10)|((U)(511.5f-k*sz)<<20);
    float u=(layer==163?.009f:-.016f)*t,v=(layer==163?-.035f:.014f)*t;
    p->u+=fract(u)+.008f*cosf(a)+sx*.08f;
    p->v+=fract(v)+.009f*sinf(b)+sz*.08f;
    float shine=1+.058f*h+crest*.44f;
    for(U i=0;i<3;i++)p->c[i]=(uint8_t)fminf(255,p->c[i]*shine);
    p->c[3]=(uint8_t)fminf(220,p->c[3]*(1+.37f*crest));
}
static float swing_x(float t){
    return .047f*sinf(t*1.81f)+.015f*sinf(t*2.69f+.7f);
}

static void hang(Vertex *p,const Track *g,float t){
    const float a=swing_x(t),b=.031f*sinf(t*1.48f+.6f);
    const float x=p->x-g->x,y=p->y-g->y,z=p->z-g->z;
    float ya=y*cosf(a)+x*sinf(a);
    p->x=g->x+x*cosf(a)-y*sinf(a);
    p->y=g->y+ya*cosf(b)-z*sinf(b);
    p->z=g->z+z*cosf(b)+ya*sinf(b);
}

static void splash_ring(Vertex *p,const Track *g,float t){
    float age=fract(t*.53f+.381966f*((g->first/100)%13));
    float spread=.48f+2.03f*age;
    p->x=g->x+(p->x-g->x)*spread;
    p->z=g->z+(p->z-g->z)*spread+23*age;
    p->y=g->y+1.0f*sinf(.041f*p->z-t*2)+.4f*cosf(.018f*p->x+t*1.5f);
    p->c[3]=(uint8_t)(p->c[3]*ease(age*8)*ease((1-age)*2.0f));
}

static void animate_stage(uint64_t now){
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
        vb_address=data;vb_start=now;immersed=0;memset(rings,0,sizeof rings);
        logmsg("P3 stage %u animated spans, %u vertices",(U)(sizeof tracks/sizeof *tracks),HALL_VERTICES);
    }
    U pl=player();
    float px=real(pl+64),py=real(pl+68),pz=real(pl+72);
    float t=(now-vb_start)*.001f;
    disturb(t,px,py,pz);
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
            }else if(m==41){
                hang(&p,g,t);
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
                    // The atlas has 60 pixels per frame, with a guard band.
                    p.u+=(sprite&3)*(60.f/1024);p.v+=(sprite>>2)*(60.f/1024);
                    float height=p.y-g->y;
                    p.x+=height*.084f*sinf(t*5.7f+torch*.92f);
                    p.y=g->y+height*(.98f+.13f*sinf(t*7.2f+torch*.71f));
                    p.c[3]=(uint8_t)fminf(255,p.c[3]*(.89f+.12f*flicker));
                }else{
                    p.c[3]=(uint8_t)fminf(255,p.c[3]*flicker);
                    p.c[1]=(uint8_t)(p.c[1]*(.85f+.15f*flicker));
                }
            }else if(m==165){
                p.v-=fract(.46f*t);
            }else if(m==171){
                p.v-=fract(1.07f*t);
            }else if(m>=166&&m<=175){
                // Waterfall U goes uphill. The mouth's reprojected U
                // instead increases downstream, so it scrolls in reverse.
                p.u+=m==170?-fract(1.18f*t):fract(t*(1.22f+.11f*(m%4)));
            }else if(m==163||m==164){
                wave(&p,m,t);
            }else if(m>=117&&m<=119){
                p.u+=fract(t*.065f);
                p.v-=fract(t*.034f);
            }else if(m>=176&&m<=182){
                p.y-=fall*420;
                p.x+=58*sinf(t*2.2f+m);
                p.z+=54*cosf(t*1.48f+m);
                p.c[3]*=ease(fall*9)*ease((1-fall)*8);
            }else if(m==184){
                float crossing=ease((223-fabsf(px-1965))/112)*ease((pz-244)/123);
                p.c[3]=(uint8_t)(p.c[3]*(1-.78f*crossing));
            }else if(m==190){
                p.x+=21*sinf(.57f*t+k);
                p.y+=9*sinf(t*.73f+k*1.6f);
                p.c[3]=(uint8_t)(p.c[3]*(.89f+.11f*sinf(t*.68f+k)));
            }else if(m==191){
                splash_ring(&p,g,t);
            }else if(m==192){
                float drift=fract(t*.85f+g->x*.045f);
                p.x+=6*drift;
                p.z+=96*drift;
                p.y+=.8f*sinf(.039f*p.z-t*2);
                p.c[3]=(uint8_t)(p.c[3]*ease(drift*6)*ease((1-drift)*3));
            }else if(m==193){
                float age=fract(t*.91f+g->x*.029f);
                float drift=age*(.62f+.38f*age);
                p.x+=25*drift;
                p.z+=137*drift;
                p.y=-98.5f+.49f*fmaxf(0,58-p.z);
                p.c[3]=(uint8_t)(p.c[3]*ease(age*7)*ease((1-age)*5));
            }
            out[j%160]=p;
            if(j%160==159||j+1==g->count){
                U len=j%160+1;
                if(api->guest_write_bytes(api,data+(index+1-len)*24,out,len*24))return;
            }
        }
    }
}
