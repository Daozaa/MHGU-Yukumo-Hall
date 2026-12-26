// Bind a local action to GU's own contextual command ribbon. The town
// message table is shared with other villages, so swap individual pointers
// only during a visit. Keep translated text out of unrelated actions.
static const char lobby_path[]="chS\\table\\LobbyMsg_chS";
static const char action_path[]="stage\\v00\\v00a00\\v00a00";
static U lobby,acn,hint_mem,old_caption,old_return,active_hint;
static _Atomic U native_hint;
static void restore_commands(void){
    if(rm_mhgu_resource_matches(api,lobby,lobby_path,0x242bb29a)&&get(lobby+136)==125){
        U list=get(lobby+152);
        if(list&&old_caption&&get(list+4*42)==hint_mem)put(list+4*42,old_caption);
        if(list&&old_return&&get(list+4*7)==hint_mem+48)put(list+4*7,old_return);
    }
    lobby=acn=active_hint=old_caption=old_return=native_hint=0;
}
static void village_command(U pl,U hint){
    if(!pl)return;
    if(!rm_mhgu_resource_matches(api,lobby,lobby_path,0x242bb29a)){
        if(lobby)restore_commands();
        lobby=find_res(lobby_path,0x242bb29a);
    }
    if(!rm_mhgu_resource_matches(api,acn,action_path,0x58ace42))
        acn=find_res(action_path,0x58ace42);
    if(!lobby||!acn||get(lobby+136)!=125||get(acn+100)!=10)return;
    U list=get(lobby+152),actions=get(acn+204);
    if(!actions||!list)return;
    if(!hint_mem)hint_mem=api->guest_alloc(api,96);
    if(!hint_mem)return;
    U row=actions+6*48+16;
    if(half(row+16)!=22||half(row+64)!=4||half(row+112)!=1||half(row+160)!=2)return;
    if(!old_caption){
        old_caption=get(list+4*42);old_return=get(list+4*7);
        if(!old_caption||!old_return){old_caption=old_return=0;return;}
        const char fwd[]="前往浴场区",back[]="返回集会区";
        api->guest_write_bytes(api,hint_mem,fwd,sizeof fwd);
        api->guest_write_bytes(api,hint_mem+48,back,sizeof back);
    }
    if(active_hint!=hint){
        // Different actions avoid GU keeping the previous cached string.
        if(hint==BATH&&get(list+4*42)==old_caption)put(list+4*42,hint_mem);
        if(hint==HOST&&get(list+4*7)==old_return)put(list+4*7,hint_mem+48);
        if(hint!=BATH&&get(list+4*42)==hint_mem)put(list+4*42,old_caption);
        if(hint!=HOST&&get(list+4*7)==hint_mem+48)put(list+4*7,old_return);
        const U kinds[]={BATH,HOST,PREPARE,EXIT};
        const float spots[][3]={{1080,-67,517},{1335,-73,539},{130,-64,282},{695,-64,900}};
        const float away[]={-5000,-78,-5000};
        native_hint=0;
        for(U i=0;i<4;i++){
            int on=hint==kinds[i];
            api->guest_write_bytes(api,row+48*i,on?spots[i]:away,sizeof away);
            if(on)native_hint=hint;
        }
        active_hint=hint;
    }
}
