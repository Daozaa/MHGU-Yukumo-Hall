"""Repackage the owner's hall stream with native GU loop/sample metadata."""
from struct import pack, unpack_from, pack_into
from subprocess import run, PIPE
from pathlib import Path

def packets(ogg):
    at=0
    chunk=bytearray()
    while at<len(ogg):
        assert ogg[at:at+4]==b'OggS'
        n=ogg[at+26]
        lengths=ogg[at+27:at+27+n]
        at+=27+n
        for size in lengths:
            chunk+=ogg[at:at+size]
            at+=size
            if size<255:
                yield bytes(chunk)
                chunk.clear()
    assert not chunk

def encode(path,stock):
    raw=path.read_bytes()
    assert len(raw)==1375252 and raw[:4]==b'RIFF' and raw[72:76]==b'smpl'
    # The RIFF loop end is inclusive. GU uses sample offsets at 48 kHz.
    start,end=unpack_from('<2I',raw,124)
    skip=unpack_from('<I',raw,68)[0]
    assert (start-skip,end-skip)==(667265,3606846)
    def ff(cmd,data):
        return run(['ffmpeg','-v','error','-i','pipe:0',*cmd,'pipe:1'],
                   input=data,stdout=PIPE,check=True).stdout
    pcm=ff(['-ar','48000','-ac','2','-f','s16le'],raw)
    pos=lambda x: round((x-skip)*48000/44100)
    pcm=pcm[4*round((skip+69)*48000/44100):]
    ogg=ffmpeg_opus(pcm)
    head,tags,*frames=packets(ogg)
    assert head.startswith(b'OpusHead') and tags.startswith(b'OpusTags')
    delay=unpack_from('<H',head,10)[0]
    assert delay==120
    body=b''.join(packed(frames))
    assert all(len(x)==240 for x in frames)
    ref=stock.read_bytes()
    assert unpack_from('<I',ref,28)[0]==48
    out=bytearray(ref[:88])
    pack_into('<5I',out,0,len(pcm)//4,2,pos(start),pos(end+1),248)
    pack_into('<I',out,76,delay)
    pack_into('<I',out,84,len(body))
    assert len(pcm)//4>pos(end+1) and len(frames)*960>=len(pcm)//4+delay
    return bytes(out)+body

def ffmpeg_opus(pcm):
    return run(['ffmpeg','-v','error','-f','s16le','-ar','48000','-ac','2',
                '-i','pipe:0','-c:a','libopus','-application','lowdelay','-b:a','96k','-vbr','off',
                '-frame_duration','20','-f','opus','pipe:1'],
                input=pcm,stdout=PIPE,check=True).stdout

def ambience(stock,local):
    # Keep GU's native sound triggers and attenuation. Only remap their waves.
    import gu
    waves={n.split('\\')[-1]:(t,d) for (n,t),d in gu.read_arc(local) if t==0x79c47b59}
    mapping={'v00_gaya_01':'v04_gaya_01','v00_gaya_02':'v04_gaya_02',
             'kitchen_fire_l':'nabe_fire','river_ss01':'waterfall_m01',
             'kitchen_cheese':'v04_water','kitchen_cheese02':'v04bird_01',
             'kitchen_cheese03':'v04bird_02'}
    result={}
    for key in stock:
        name=key[0].split('\\')[-1]
        if name in mapping:
            t,d=waves[mapping[name]]
            assert t==key[1]
            result[key]=d
    assert len(result)==7
    key=next(k for k in stock if k[1]==0x2543b93e and k[0].endswith("v00a00"))
    positions=[(526,125,-145),(1510,110,-705),(1225,94,452),(1061,38,221),(3168,25,-111)]
    calls=bytearray(stock[key])
    assert len(calls)==596 and calls[:4]==b'SES\0'
    for j,p in enumerate(positions):
        pack_into('<3f',calls,56+j*108+92,*p)
    result[key]=calls
    return result

def dialogue(root,dest):
    lines={502:{0:'欢迎来到结云集会浴场。\r\n恭喜您完成了猎人登记。',2:'这里一边是任务柜台，\r\n另一边就是温泉。\r\n出发前可以去泡一泡哦。',
                 8:'为了大家的安全，\r\n公会对承接任务设有严格限制。',128:'欢迎来到结云集会浴场。\r\n这里是任务柜台。',
                 130:'请先在集会所完成登记，\r\n再回来找我吧。',131:'欢迎来到结云集会浴场。\r\n今天想接什么任务？',132:'欢迎回来！\r\n要看看新到的委托吗？',
                 133:'慢慢挑吧，\r\n村里还有不少人等着您帮忙呢。',134:'辛苦啦，去泡个温泉吧。'},
           503:{0:'欢迎来到结云集会浴场！\r\n这里是“<COL FF0000FF>公会商店</COL>”。',14:'欢迎光临！\r\n要补充些出发用的道具吗？',16:'祝您一路平安！'}}
    for i,changes in lines.items():
        raw=(root/f'chS/table/npc/script/npc_{i}_td_chS.gmd').read_bytes()
        count,_,length,name=unpack_from('<4I',raw,24)
        start=41+name
        assert start+length==len(raw)
        items=raw[start:].decode('utf8').split('\0')
        assert len(items)==count+1
        for k,text in changes.items():
            assert '<SE' not in items[k] and items[k].count('<')==text.count('<')
            items[k]=text
        body='\0'.join(items).encode('utf8')
        head=bytearray(raw[:start])
        pack_into('<I',head,32,len(body))
        (dest/f'clerk{i}.gmd').write_bytes(head+body)
def packed(frames):
    # Nintendo's decoder validates the entropy coder range of EACH packet.
    import ctypes as ct,os
    lib=ct.CDLL(os.getenv('YUKUMO_OPUS','opus.dll'))
    create=lib.opus_decoder_create
    create.restype=ct.c_void_p
    error=ct.c_int()
    state=ct.c_void_p(create(48000,2,ct.byref(error)))
    if not state or error.value:raise RuntimeError('Opus decoder initialization failed')
    samples=(ct.c_int16*1920)()
    try:
        for packet in frames:
            last=ct.c_uint32()
            n=lib.opus_decode(state,packet,len(packet),samples,960,0)
            if n!=960 or lib.opus_decoder_ctl(state,4031,ct.byref(last)):
                raise RuntimeError('Bad Opus packet')
            yield pack('>II',len(packet),last.value)+packet
    finally:
        lib.opus_decoder_destroy(state)
