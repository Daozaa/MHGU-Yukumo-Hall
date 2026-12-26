// Bind a local action to GU's own contextual command ribbon. The town
// message table is shared with other villages, so swap individual pointers
// only during a visit. Keep translated text out of unrelated actions.
static const char lobby_path[]="chS\\table\\LobbyMsg_chS";
static const char action_path[]="stage\\v00\\v00a00\\v00a00";
static U lobby,acn,hint_mem,old_caption,old_return,active_hint;
static const char npc_names[]="chS\\table\\NpcName_chS";
static U cast_names,former_name;
enum { FORWARD_TEXT=0, BACK_TEXT=48, SOAK_TEXT=96, VISITOR_NAME=144,
       HOME_TEXT=176, ROOM_TEXT=224, CAPTION_SIZE=272 };
static U room_resource,room_row,room_lobby,room_list,room_caption;
static unsigned char room_backup[32];
static const char room_path[]="stage\\v04\\v04a01\\v04a01";

static int command_buffer(void){
    if(!hint_mem)hint_mem=api->guest_alloc(api,CAPTION_SIZE);
    return hint_mem!=0;
}
static void restore_room_command(void){
    if(!room_row)return;
    if(rm_mhgu_resource_matches(api,room_resource,room_path,0x58ace42) &&
       get(room_resource+100)==8 && get(room_resource+204)+16==room_row &&
       get(room_row+16)==22)
        api->guest_write_bytes(api,room_row,room_backup,sizeof room_backup);
    if(rm_mhgu_resource_matches(api,room_lobby,lobby_path,0x242bb29a)&&
       get(room_lobby+136)==125&&get(room_lobby+152)==room_list&&
       get(room_list+4*42)==hint_mem+ROOM_TEXT)
        put(room_list+4*42,room_caption);
    room_row=room_list=room_resource=room_lobby=room_caption=0;
}
static int room_command(float x,float y,float z){
    U resource=room_resource;
    if(!rm_mhgu_resource_matches(api,resource,room_path,0x58ace42))
        resource=find_res(room_path,0x58ace42);
    if(!resource||get(resource+100)!=8||!command_buffer())return 0;
    U rows=get(resource+204),texts=room_lobby;
    if(!rm_mhgu_resource_matches(api,texts,lobby_path,0x242bb29a))
        texts=find_res(lobby_path,0x242bb29a);
    U list=texts&&get(texts+136)==125?get(texts+152):0;
    if(!rows||!list)return 0;
    U row=rows+16;
    if(room_row!=row||room_resource!=resource||room_list!=list){
        restore_room_command();
        if(half(row+16)!=2||fabsf(real(row)-3357)>1||
           api->guest_read_bytes(api,row,room_backup,sizeof room_backup))return 0;
        const char msg[]="返回结云集会所";
        if(api->guest_write_bytes(api,hint_mem+ROOM_TEXT,msg,sizeof msg))return 0;
        room_caption=get(list+4*42);
        if(!room_caption)return 0;
        room_row=row;room_resource=resource;room_lobby=texts;room_list=list;
        put(list+4*42,hint_mem+ROOM_TEXT);
        put(row+16,22);
        const float size[]={100,120};
        api->guest_write_bytes(api,row+20,size,sizeof size);
    }
    const float spot[]={x,y,z};
    return !api->guest_write_bytes(api,row,spot,sizeof spot);
}
static void rename_guest(void){
    if(!cast_names)cast_names=find_res(npc_names,0x242bb29a);
    if(!cast_names||get(cast_names+136)!=190||!hint_mem)return;
    U names=get(cast_names+152);
    if(!names||former_name)return;
    const char name[]="岛子乐";
    U prev=get(names+122*4);
    if(!prev||api->guest_write_bytes(api,hint_mem+VISITOR_NAME,name,sizeof name))return;
    former_name=prev;
    put(names+122*4,hint_mem+VISITOR_NAME);
}
static void restore_commands(void){
    if(former_name&&rm_mhgu_resource_matches(api,cast_names,npc_names,0x242bb29a)){
        U list=get(cast_names+152);
        if(list&&get(list+122*4)==hint_mem+VISITOR_NAME)put(list+122*4,former_name);
    }
    former_name=cast_names=0;
    if(rm_mhgu_resource_matches(api,lobby,lobby_path,0x242bb29a)&&get(lobby+136)==125){
        U list=get(lobby+152);
        if(list&&old_caption&&(get(list+4*42)==hint_mem||get(list+4*42)==hint_mem+SOAK_TEXT||get(list+4*42)==hint_mem+HOME_TEXT))put(list+4*42,old_caption);
        if(list&&old_return&&get(list+4*7)==hint_mem+BACK_TEXT)put(list+4*7,old_return);
    }
    lobby=acn=active_hint=old_caption=old_return=0;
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
    if(!command_buffer())return;
    rename_guest();
    U row=actions+6*48+16;
    if(half(row+16)!=22||half(row+64)!=4||half(row+112)!=1||half(row+160)!=2)return;
    if(!old_caption){
        old_caption=get(list+4*42);old_return=get(list+4*7);
        if(!old_caption||!old_return){old_caption=old_return=0;return;}
        const char fwd[]="前往浴场区",back[]="返回集会区",soak[]="泡温泉",home[]="前往结云自宅";
        api->guest_write_bytes(api,hint_mem,fwd,sizeof fwd);
        api->guest_write_bytes(api,hint_mem+BACK_TEXT,back,sizeof back);
        api->guest_write_bytes(api,hint_mem+SOAK_TEXT,soak,sizeof soak);
        api->guest_write_bytes(api,hint_mem+HOME_TEXT,home,sizeof home);
    }
    if(active_hint!=hint){
        // The footbath action supplies the game’s native confirm prompt.
        U previous=get(list+4*42);
        if(previous==old_caption||previous==hint_mem+FORWARD_TEXT||
           previous==hint_mem+SOAK_TEXT||previous==hint_mem+HOME_TEXT){
            U caption=old_caption;
            if(hint==BATH)caption=hint_mem+FORWARD_TEXT;
            if(hint==POOL)caption=hint_mem+SOAK_TEXT;
            if(hint==PREPARE)caption=hint_mem+HOME_TEXT;
            put(list+4*42,caption);
        }
        if(hint==HOST&&get(list+4*7)==old_return)put(list+4*7,hint_mem+BACK_TEXT);
        if(hint!=HOST&&get(list+4*7)==hint_mem+BACK_TEXT)put(list+4*7,old_return);
        const U kinds[]={BATH,HOST,NONE,EXIT};
        const float spots[][3]={{1080,-67,517},{1335,-73,539},{130,-64,282},{695,-64,900}};
        const float away[]={-5000,-78,-5000};
        for(U i=0;i<4;i++){
            int on=kinds[i]&&hint==kinds[i];
            api->guest_write_bytes(api,row+48*i,on?spots[i]:away,sizeof away);
        }
        active_hint=hint;
    }
    if(hint==POOL||hint==BATH||hint==HOST||hint==PREPARE){
        const float spot[]={real(pl+64),real(pl+68),real(pl+72)};
        api->guest_write_bytes(api,row+(hint==HOST?48:0),spot,sizeof spot);
    }
}
