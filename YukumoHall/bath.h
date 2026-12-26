#ifndef BATH_LOGIC_ONLY
// P3 pauses at the desk, hides the model, then tracks the revealed hunter.
static void change_clothes(U pl,U enter){
    clear_bath();
    change_side=enter;
    for(int i=0;i<3;i++)change_position[i]=real(pl+64+4*i);
    changing=1;change_start=GetTickCount64();
    logmsg("changing room %s",enter?"in":"out");
}
static void advance_change(U pl,ULONGLONG now){
    ULONGLONG age=now-change_start;
    invisible=age>=376&&age<935;
    if(changing==1&&age>=480){
        changing=2;
        in_pool=hide_weapon=change_side;
        custom_outfit=wardrobe_active();
        if(!custom_outfit)put(pl+0x2480,get(pl+0x2480)|62);
        logmsg("changed at %llu",age);
    }
    if(changing==1)move(pl,change_position[0],change_position[1],change_position[2]);
    else if(change_side)move(pl,1479,-72,593);
    else move(pl,994,-67,595);
    if(age>=1590){changing=invisible=0;change_at=now;bath_keys=0;}
}
static void announce(U id,int duration){
    message=id;news_until=GetTickCount64()+duration;
}
// Native town motion lists, in GU's (slot << 8) | motion format.
// Only a constant placement change is needed for seated tavern motions:
// the pool floor is below the seat of GU's bench. Keep every keyed track,
// event, attached model and interpolation curve from the game.
static U saved_bounds,owner_track;
static float adjusted[3];
static float original[3];
static void restore_offset(void){
    if(saved_bounds){
        float current[3];
        if(get(owner_track+32)==saved_bounds-16&&
           !api->guest_read_bytes(api,saved_bounds,current,sizeof current)&&
           !memcmp(current,adjusted,sizeof current))
            api->guest_write_bytes(api,saved_bounds,original,sizeof original);
        saved_bounds=0;
    }
}
static int seat_offset(U pl,U code,float height){
    U res=get(pl+0xf04+4*(code>>8)),lmt=res?get(res+0x64):0;
    if(!lmt||get(lmt)!=0x544d4c||(code&255)>=get(lmt+4)>>16)return 0;
    U clip=get(lmt+8+(code&255)*4);
    if(!clip)return 0;
    U tracks=get(clip),count=get(clip+4);
    if(!tracks||count>128)return 0;
    for(U j=0;j<count;j++){
        U track=tracks+j*36,k=get(track);
        if((k>>24)!=0||((k>>8)&255)!=1||((k&255)!=4&&(k&255)!=5))continue;
        U pos=get(track+32);
        if(!pos||api->guest_read_bytes(api,pos+16,original,sizeof original))return 0;
        float xyz[]={original[0],original[1]-height,original[2]-33};
        if(api->guest_write_bytes(api,pos+16,xyz,sizeof xyz))return 0;
        memcpy(adjusted,xyz,sizeof adjusted);
        owner_track=track;saved_bounds=pos+16;return 1;
    }
    return 0;
}
static void stop_bath(U pl){
    unbind_motion();
    restore_offset();
    seated=action=leaving=0;sit=0;
    play_clip(pl,1,6,0,1);
}
static void gesture(U pl,U type,U code,float from,float lower){
    restore_offset();
    unbind_motion();
    if(bind_motion(pl,code)){lower=0;from=0;}
    if((lower&&!seat_offset(pl,code,lower))||!play_clip(pl,code,10,from,1)){
        logmsg("native motion unavailable %x",code);
        stop_bath(pl);return;
    }
    action=type;action_at=GetTickCount64();
    logmsg("native motion %x start %.0f",code,from);
}
#endif
static void bath_frame(U pl,U key,float x,float y,float z){
    ULONGLONG now=GetTickCount64();
    if(now-change_at<360)return;
    if(seated){
        move(pl,anchor[0],anchor[1],anchor[2]);
        float frame=real(pl+0x4fc),end=real(pl+0x504);
        ULONGLONG age=now-action_at,elapsed=now-sat_at;
        int finished=age>180&&frame>=end-2;
        if(action==RISE){
            sit=1-ease(frame/fmaxf(1,end-1));
            if(finished||age>3500){
                if(leaving)gesture(pl,FLEX,STRETCH,0,0);
                else stop_bath(pl);
            }
            return;
        }
        if(action==FLEX){
            if(!recovery&&age>410)recovery=now;
            if(finished||age>3500){
                stop_bath(pl);pending=1;announce(1,2450);logmsg("bath ready on standing");
            }
            return;
        }
        sit=ease(elapsed/1900.f);
        if(action!=IDLE){
            if((age>350&&(key&(A|B|YKEY)))||finished||age>8000){
                gesture(pl,IDLE,SOAK,0,47);
            }
            return;
        }
        if((get(pl+0x4b4)&0xffff)==SIT_DOWN){
            if(finished||elapsed>4500)gesture(pl,IDLE,SOAK,0,47);
            return;
        }
        if(age<150)return;
        prompt=SOAKING;
        if(key&YKEY){
            leaving=elapsed>=4000&&!pending;
            gesture(pl,RISE,STAND_UP,0,0);
            logmsg("stood after %llu ms earn=%u",elapsed,leaving);
        }else if(key&UP)gesture(pl,RECLINE,LIE_DOWN,0,16);
        else if(key&DOWN)gesture(pl,BOW,LEAN,0,24);
        else if(key&A)gesture(pl,REST,FOOTBATH,195,8);
        return;
    }
    if(x>2200&&y< -136){
        prompt=POOL;
        if(key&YKEY){
            seated=1;sat_at=now;
            anchor[0]=x;anchor[1]=y;anchor[2]=z;
            gesture(pl,IDLE,SIT_DOWN,0,0);
            logmsg("sat down %.0f %.0f %.0f",x,y,z);
        }
    }else if(x<1610&&z>428){
        prompt=HOST;
        if(key&A)change_clothes(pl,0);
    }
}
