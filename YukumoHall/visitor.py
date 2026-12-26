"""Dress a local hall visitor in the stock GU male Yukumo set (131).
Keep the GU NPC skeleton, face, animations, talk behaviour and material slots.
"""
from struct import pack_into,unpack_from
import numpy as np
from PIL import Image
import gu

BASE=r'npc\mod\npc526\npc526'
MESH='<2HBH5B6I4B2HI'
PIECES=('helm','body','arm','wst','leg')
LO=np.array([-94.,-110.,-55.])
SCALE=210.


def bones(d):
    n=unpack_from('<H',d,6)[0]
    return list(d[132:132+24*n:24]),np.ndarray((n,4,4),'<f4',d,132+88*n)


def face_indices(ids,pos):
    # Retain 526's head and fringe only. Preserve winding at strip boundaries.
    mask=(pos[:,1]>43)&(pos[:,1]<70.2)&(abs(pos[:,0])<14)
    out=[]
    for strip in np.split(ids,np.flatnonzero(ids==65535)+1):
        for i in range(len(strip)-2):
            a,b,c=strip[i:i+3]
            if c==65535 or a==b or a==c or b==c:continue
            if mask[a] and mask[b] and mask[c]:
                out.extend((b,a,c,65535) if i%2 else (a,b,c,65535))
    return np.array(out,dtype='<u2')


def build(base,root,codec):
    npc=base[BASE,gu.MOD]
    mo,vo=unpack_from('<II',npc,48)
    result=bytearray(npc[:vo])
    skeleton,bind=bones(result)
    assert sorted(skeleton)==list(range(20))
    # Each skinned MOD has its own quantization transform baked into its
    # inverse binds. Give all the pieces one common, slightly larger box.
    transform=np.eye(4)
    transform[:3,:3]*=SCALE/bind[0,0,0]
    transform[3,:3]=(LO-np.frombuffer(npc,'<f4',3,80))/bind[0,0,0]
    bind[:]=transform@bind
    hi=LO+[188,SCALE,100]
    result[64:112]=gu.bounds(np.stack([LO,hi]))
    sheet=np.zeros((1024,2048,4),dtype='u1')
    batches=[[] for _ in range(6)]

    def tile(slot,tex):
        rgb=codec.decode_mip(codec.parse_tex(tex))[:,:,:3]
        pic=Image.fromarray(rgb).resize((496,496),Image.Resampling.LANCZOS)
        x,y=slot%4*512,slot//4*512
        sheet[y:y+512,x:x+512,:3]=np.pad(np.asarray(pic),((8,8),(8,8),(0,0)),mode='edge')
        sheet[y:y+512,x:x+512,3]=255

    def collect(d,part,slot):
        mesh,vb,ib=unpack_from('<III',d,48)
        ids,mat=bones(d)
        remap=np.array([skeleton.index(i if i<20 else 4) for i in ids],dtype='u1')
        for j in range(unpack_from('<H',d,8)[0]):
            a=unpack_from(MESH,d,mesh+j*48)
            if a[0] not in (0xefff,0x20) or (part=='head' and j not in (3,5)):continue
            n,step,fmt=a[1],a[7],a[11]
            start=vb+a[10]+a[9]*step
            raw=np.frombuffer(d,'u1',step*n,start).reshape(n,step)
            def field(k,dtype,size):
                return np.ndarray((n,size),dtype,d,start+k,(step,np.dtype(dtype).itemsize))
            pos=field(0,'<i2',3)/32767*mat[0,0,0]+np.frombuffer(d,'<f4',3,80)
            idx=np.frombuffer(d,'<u2',a[13],ib+2*a[12]).copy()
            idx[idx!=65535]-=a[9]
            if part=='head':idx=face_indices(idx,pos)
            if not len(idx):continue
            if idx[-1]!=65535:idx=np.append(idx,np.uint16(65535))
            shadow=a[0]==0x20
            out=np.zeros((n,20 if shadow else 28),'u1')
            coords=np.rint((pos-LO)*32767/SCALE)
            assert coords.min()>=0 and coords.max()<=32767
            out[:,:6]=coords.astype('<i2').view('u1').reshape(-1,6)
            if shadow:
                # Convert both GU shadow declarations to the NPC's 4-weight layout.
                if fmt==0x0cb68015:
                    out[:,8:12]=remap[raw[:,8:12]]
                    out[:,12:20]=raw[:,12:20]
                else:
                    assert fmt==0xdb7da014
                    out[:,8:10]=remap[field(12,'<u2',2)]
                    out[:,12]=np.rint(field(6,'<i2',1).ravel()* (255./32767))
                    out[:,13]=255-out[:,12]
                    out[:,16:20]=raw[:,8:12]
                group=0 if part=='helm' else 2
            else:
                out[:,8:16]=raw[:,8:16]
                uv=field(20 if step in (28,36) else 16,'<f2',2).astype(float)
                if fmt==0x14d40022:
                    out[:,6:8]=raw[:,6:8]
                    out[:,16:20]=remap[raw[:,16:20]]
                    out[:,24:28]=raw[:,24:28]
                elif fmt in (0xc31f201d,0xb3921020):
                    out[:,6:8]=raw[:,6:8]
                    pair=field(20 if step==24 else 16,'<f2',2).astype(int)
                    out[:,16:20]=remap[pair[:,[0,1,1,1]]]
                    out[:,24:26]=(1-field(6,'<i2',1)/32767.).astype('<f2').view('u1')
                else:
                    assert fmt in (0xa8fab018,0xd877801b)
                    out[:,6:8]=[255,127]
                    out[:,16:20]=remap[raw[:,6:7]]
                which=5 if part in ('body','arm') and a[3]==0 else slot
                uv=(np.clip(uv,0,1)*496+[8+which%4*512,8+which//4*512])/[2048,1024]
                out[:,20:24]=uv.astype('<f2').view('u1').reshape(-1,4)
                group=5 if part=='head' and j==5 else 1 if part=='helm' else 3
            keep,inv=np.unique(idx[idx!=65535],return_inverse=True)
            idx[idx!=65535]=inv
            batches[group].append((out[keep],idx))

    for slot,part in enumerate(PIECES):
        data=dict(gu.read_arc((root/f'player/com/m/131/{part}.arc').read_bytes()))
        path=fr'player\mod\m\pl131\m_{part}131'
        tile(slot,data[path+'_BM',gu.TEX])
        if part=='body':tile(5,data[r'player\mod\common\m_skin_BM',gu.TEX])
        collect(data[path,gu.MOD],part,slot)
    tile(6,base[BASE+'_00_BM',gu.TEX])
    collect(npc,'head',6)
    vb,ib=bytearray(),bytearray()
    count=triangles=0
    # Retain the original invisible animation proxy in its own draw slot.
    old=unpack_from(MESH,npc,mo+4*48)
    start=vo+old[10]+old[9]*28
    proxy=np.frombuffer(npc,'u1',old[1]*28,start).copy().reshape(-1,28)
    pos=proxy[:,:6].view('<i2')/32767*bones(npc)[1][0,0,0]+np.frombuffer(npc,'<f4',3,80)
    proxy[:,:6]=np.rint((pos-LO)*32767/SCALE).astype('<i2').view('u1')
    index=np.frombuffer(npc,'<u2',old[13],unpack_from('<I',npc,56)[0]+2*old[12]).copy()
    index[index!=65535]-=old[9]
    batches[4].append((proxy,np.append(index,np.uint16(65535))))
    for i,batch in enumerate(batches):
        a=list(unpack_from(MESH,npc,mo+i*48))
        a[9],a[10],a[12]=0,len(vb),len(ib)//2
        n=0
        for data,idx in batch:
            assert a[7]==data.shape[1] and n+len(data)<65535
            idx[idx!=65535]+=n
            vb.extend(data.tobytes())
            ib.extend(idx.tobytes())
            n+=len(data)
            triangles+=len(idx)-3*int(np.count_nonzero(idx==65535))
        assert n
        if i in (1,3,5):a[3]=16
        a[1],a[13],a[19],a[20]=n,len(ib)//2-a[12]-1,0,n-1
        pack_into(MESH,result,mo+i*48,*a)
        count+=n
    pack_into('<4I',result,12,count,len(ib)//2,triangles,len(vb))
    pack_into('<II',result,56,vo+len(vb),vo+len(vb)+len(ib))
    return {(BASE,gu.MOD):bytes(result+vb+ib+bytes(4)),
            (BASE+'_00_BM',gu.TEX):codec.encode_tex(sheet,0x17)}
