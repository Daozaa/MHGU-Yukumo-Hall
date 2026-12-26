// Standard GU village commands, map, dialogue and inventory remain enabled.
// A short contextual prompt covers only actions GU does not have.
static void prompt_line(const RmHudFrame *f,const char *text,float y,float size,U colour){
    float scale=f->height/720.f,w,h;
    f->measure(size*scale,text,&w,&h);
    float x=(f->width-w)*.5f;
    f->text(x+scale,(y+1)*scale,size*scale,0x000000ff,text);
    f->text(x,y*scale,size*scale,colour,text);
}
static void hud(const RmHostApi *a,void *u,const RmHudFrame *f){
    if(!show||busy||changing||f->menu_open||f->height<1)return;
    float s=f->height/720.f,c=f->width*.5f;
    if(message){
        f->rect(c-201*s,303*s,c+201*s,396*s,0x13131aee,3);
        f->rect(c-199*s,305*s,c+199*s,307*s,0xb69a64ff,0);
        f->rect(c-199*s,392*s,c+199*s,394*s,0xb69a64ff,0);
        prompt_line(f,"温度正好！",316,25,0xffdd85ff);
        prompt_line(f,"体力和耐力提升了！",351,24,0xfff7ebff);
        return;
    }
    const char *msg=NULL;
    switch(prompt){
        case BATH:msg="A   前往浴场区";break;
        case EXIT:msg="A   返回结云村";break;
        case HOST:msg="A   返回集会区";break;
        case PREPARE:msg="A   前往结云村自宅";break;
        case POOL:msg="Y   泡温泉";break;
        case SOAKING:msg="Y   起身     ↑ 伸展     ↓ 擦脸     A 搓肩";break;
    }
    if(action==RECLINE||action==BOW||action==REST)msg="B   回到坐姿";
    if(msg&&(native_hint!=prompt||!native_hint)){
        float w,h;f->measure(22*s,msg,&w,&h);
        f->rect(c-w*.5f-19*s,632*s,c+w*.5f+19*s,670*s,0x101014d8,2);
        prompt_line(f,msg,637,22,0xfffff2ff);
    }
}
