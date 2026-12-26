"""Portable 3rd HD unmodified actor archives and skeletal curves.

Input is the material supplied by the player, exported using Yakumo's
normal archive reader. Output includes no executable code from the game.
"""
from pathlib import Path
import argparse
from struct import pack, pack_into, unpack_from
import json
import numpy as np


def actor_parts(raw):
    if unpack_from('<I',raw)[0]!=4:
        raise ValueError('Expected a P3 NPC container')
    parts=[]
    for i in range(4):
        start,n=unpack_from('<II',raw,4+i*8)
        if start+n>len(raw):raise ValueError('Invalid actor extent')
        parts.append(raw[start:start+n])
    if parts[1][:4]!=b'pmo\0' or parts[2][:8]!=b'.TMH0.14':
        raise ValueError('Missing NPC model or texture')
    return parts


def actor_textures(raw):
    tmh=actor_parts(raw)[2]
    if unpack_from('<8s',tmh)[0]!=b'.TMH0.14':raise ValueError('Expected P3 HD actor TMH')
    pos=16
    out=[]
    for _ in range(unpack_from('<I',tmh,8)[0]):
        total,_,_,clut,size,_,mode,w,h=unpack_from('<7I2H',tmh,pos)
        start=pos+16
        _,_,fmt,n=unpack_from('<4I',tmh,start+size)
        if (mode,clut,n)!=(5,1,256):raise ValueError('Unexpected actor texture')
        ids=np.frombuffer(tmh,'u1',size-16,start+16)
        ids=ids.reshape(h//8,-1,8,16).transpose(0,2,1,3).reshape(h,w)
        if fmt==1:
            c=np.frombuffer(tmh,'<u2',n,start+size+16).astype('u4')
            pal=np.column_stack([((c>>i)&31)*255//31 for i in (0,5,10)])
        elif fmt==3:
            pal=np.frombuffer(tmh,'u1',4*n,start+size+16).reshape(-1,4)[:,:3]
        else:raise ValueError('Unexpected actor palette')
        out.append(pal[ids].astype('u1'))
        pos+=total
    return out


def staff(root,codec):
    def raw(i):return actor_textures((root/str(i)).read_bytes())
    cat,elder=raw(4089),raw(4087)
    images={323:np.hstack([cat[1],cat[0]]),324:elder[0]}
    result={}
    for key,image in images.items():
        rgba=np.dstack((image,np.full(image.shape[:2],255,dtype='u1')))
        result[key]=codec.encode_tex(rgba,0x17)
    result["seated"]=actor_parts((root/"4086").read_bytes())[3]
    return result


def clips(data):
    table=unpack_from('<I',data,4)[0]
    if table not in (24,72):raise ValueError('Unexpected bank count')
    for bank in range(table//8):
        count,p=unpack_from('<II',data,8*bank)
        for slot,offset in enumerate(unpack_from('<%dI'%count,data,p)):
            if offset==0xffffffff:continue
            n=unpack_from('<I',data,offset+4)[0]
            if n<16 or offset+n>len(data):raise ValueError('Invalid motion extent')
            yield bank,slot,data[offset:offset+n]


def curves(blob):
    count,size=unpack_from('<II',blob)
    if size!=len(blob) or count>64:raise ValueError('Unrecognized skeleton')
    pos=16
    tracks={}
    for bone in range(count):
        n,length=unpack_from('<HH',blob,pos)
        cursor=pos+4
        for _ in range(n):
            channel,keys,stride=unpack_from('<HHI',blob,cursor)
            if stride!=8+keys*8:raise ValueError('Invalid key format')
            a=np.frombuffer(blob,'<i2',4*keys,cursor+8).reshape(-1,4)
            if not len(a) or np.any(np.diff(a[:,1])<0):raise ValueError('Invalid times')
            tracks[bone,channel]=a
            cursor+=stride
        if cursor!=pos+length:raise ValueError('Invalid bone block')
        pos=cursor
    if pos!=size:raise ValueError('Unparsed motion data')
    return tracks


def evaluate(a,t):
    if a is None:return np.zeros_like(t)
    if len(a)==1:return np.full_like(t,float(a[0,0]))
    value,time,enter,leave=a.astype(float).T
    i=np.clip(np.searchsorted(time,t,'right')-1,0,len(time)-2)
    dt=np.maximum(1,time[i+1]-time[i])
    u=np.clip((t-time[i])/dt,0,1)
    return ((2*u**3-3*u**2+1)*value[i]+(3*u**2-2*u**3)*value[i+1]+
            (u**3-2*u**2+u)*dt*leave[i]+(u**3-u**2)*dt*enter[i+1])


def multiply(a,b):
    v,w=a[:,:3],a[:,3:]
    x,y=b[:,:3],b[:,3:]
    return np.column_stack((w*x+y*v+np.cross(v,x),w*y-(v*x).sum(1,keepdims=True)))


def rotate(angles):
    # PSP local transforms are Z * Y * X. One turn is 16384 units.
    x,y,z=angles.T*(np.pi/16384)
    a,b,c=np.cos([x,y,z])
    u,v,w=np.sin([x,y,z])
    return np.column_stack((u*b*c-a*v*w,a*v*c+u*b*w,a*b*w-u*v*c,a*b*c+u*v*w))


def sample(blob,clerk=False):
    d=curves(blob)
    if unpack_from('<I',blob)[0]!=21:raise ValueError('Expected hunter skeleton')
    end=max(int(v[:,1].max()) for v in d.values())
    t=np.arange(0,end+1,2,dtype=float)
    if t[-1]!=end:t=np.append(t,end)
    def vec(bone,base):
        return np.stack([evaluate(d.get((bone,base<<i)),t) for i in range(3)],axis=1)
    # P3's null translation is world movement. Fold it into the local
    # translation as a seated hunter stays anchored in GU.
    pos=(vec(0,64)+vec(1,64))/16.
    # GU has no waist parent on the legs. Its COG carries the P3 waist
    # rotation. Remove that rotation from the first spine joint.
    q={i:rotate(vec(i,8)) for i in range(1,21)}
    if clerk:
        # Office staff retain both COG and WST, unlike the player rig.
        mapping=(1,2,3,12,13,4,5,6,7,8,9,10,11,14,15,16,17,18,19,20)
        return t,pos,{j:q[k] for j,k in enumerate(mapping)}
    mapping=(14,2,3,12,13,4,5,6,7,8,9,10,11,None,15,16,17,18,19,20)
    rot={i:q[b] for i,b in enumerate(mapping) if b is not None}
    rot[0]=multiply(q[1],q[14])
    rot[1]=multiply(q[14]*[-1,-1,-1,1],q[2])
    return t,pos,rot


def to_lmt(blob,loop):
    return encode_lmt(sample(blob),0 if loop else -1)


def encode_lmt(motion,loop_start):
    t,pos,rot=motion
    dt=np.diff(t,append=t[-1]).astype('uint64')
    count=len(rot)+2
    buf=bytearray(64+36*count)
    pack_into('<IIIi',buf,0,64,count,int(t[-1])+1,loop_start)
    pack_into('<fI',buf,44,1.,0x800000)
    def track(index,kind,prop,bone,base,stream=b'',bounds=0):
        off=len(buf) if stream else 0
        buf.extend(stream)
        pack_into('<4BfII4fI',buf,64+index*36,kind,prop,0,bone,1.,len(stream),off,*base,bounds)
    track(0,1,4,255,[0,0,0,1])
    for i,(bone,track_keys) in enumerate(rot.items(),1):
        q=track_keys.copy()
        # 4 signed 14-bit quaternion members and one duration byte.
        assert np.allclose((q*q).sum(1),1.)
        signs=np.where((q[:-1]*q[1:]).sum(1)<0,-1,1)
        q[1:]*=np.cumprod(signs)[:,None]
        bits=(np.rint(q*4096).astype('int64')&0x3fff).astype('uint64')
        keys=dt<<56
        for j in range(4):keys|=bits[:,j]<<(42-14*j)
        track(i,6,0,bone,q[0],keys.astype('<u8').tobytes())
    bounds=len(buf)
    lo=pos.min(0)
    scale=pos.max(0)-lo
    buf.extend(pack('<8f',*scale,0,*lo,0))
    values=np.rint(255*(pos-lo)/np.maximum(scale,.0001))
    track(count-1,5,1,0,[*pos[0],1],np.column_stack((values,dt)).astype('u1').tobytes(),bounds)
    return bytes(buf)


def blend_clips(clips,blend_frames=12):
    """Join source clips with eased translations and shortest-arc rotations."""
    time,pos,rot=clips[0]
    rot=dict(rot)
    starts=[int(time[0])]
    for next_time,next_pos,next_rot in clips[1:]:
        start=int(time[-1])+blend_frames
        starts.append(start)
        middle=np.arange(2,blend_frames,2,dtype=float)
        weights=(middle/blend_frames)[:,None]
        weights=weights**2*(3-2*weights)
        time=np.concatenate((time,time[-1]+middle,start+next_time))
        pos=np.concatenate((pos,(1-weights)*pos[-1]+weights*next_pos[0],next_pos))
        for bone,track_keys in rot.items():
            a,b=track_keys[-1],next_rot[bone][0]
            if a@b<0:b=-b
            transition=(1-weights)*a+weights*b
            transition/=np.linalg.norm(transition,axis=1,keepdims=True)
            rot[bone]=np.concatenate((track_keys,transition,next_rot[bone]))
    return (time,pos,rot),starts


def seated_vendor(bank,motions):
    """Use the P3 greeting and return once, then loop only seated idle."""
    src={slot:sample(data,clerk=True) for group,slot,data in clips(motions)
         if group==0 and slot in (50,51,54)}
    idle=src[50]
    # The GU shop holds slot 22 for as long as its menu is open. The
    # loop begins after the P3 greeting (51) and its seated return (54).
    neutral=(idle[0][:1],idle[1][:1],{bone:q[:1] for bone,q in idle[2].items()})
    greeting,starts=blend_clips((neutral,src[51],src[54],idle))
    data_by_slot={21:encode_lmt(idle,0),22:encode_lmt(greeting,starts[-1])}
    for slot,data in data_by_slot.items():
        assert bank[:4]==b'LMT\0' and len(bank)%4==0
        old=unpack_from('<I',bank,8+4*slot)[0]
        assert old and unpack_from('<I',bank,old+4)[0]==21
        # Preserve the resident GU event table and its single reference.
        event=unpack_from('<I',bank,old+52)[0]
        base=len(bank)
        count=unpack_from('<I',data,4)[0]
        buf=bytearray(data)
        for off in [0]+[64+j*36+field for j in range(count) for field in (12,32)]:
            addr=unpack_from('<I',buf,off)[0]
            if addr:pack_into('<I',buf,off,addr+base)
        pack_into('<I',buf,52,event)
        pack_into('<I',bank,8+4*slot,base)
        bank.extend(buf)
        bank.extend(bytes(-len(bank)%16))
    return bank


def write_header(motion,path):
    data={(bank,k):v for bank,k,v in clips(motion)}
    with path.open('w',encoding='ascii') as f:
        for k in (60,61,62,63,64,66):
            b=to_lmt(data[6,k],k==61)
            f.write('static const unsigned char pose%d[]={\n'%k)
            for j in range(0,len(b),32):
                f.write(','.join(map(str,b[j:j+32]))+',\n')
            f.write('};\n')


def export(root,out):
    index=[]
    for i in (4086,4087,4089,4090,4091,4092,4093,4278,4280,4282,4283,4284):
        p=root/str(i)
        if not p.exists():continue
        dest=out/str(i)
        dest.mkdir(parents=True,exist_ok=True)
        raw=p.read_bytes()
        if i<4200:
            skel,model,tex,raw=actor_parts(raw)
            for name,b in zip(('bones.bin','model.pmo','textures.tmh'),(skel,model,tex)):
                (dest/name).write_bytes(b)
        if not raw:continue
        for bank,k,blob in clips(raw):
            d=curves(blob)
            name=f'{bank}_{k:03}'
            (dest/(name+'.bin')).write_bytes(blob)
            np.savez_compressed(dest/(name+'.npz'),**{f'b{b}_c{c}':v for (b,c),v in d.items()})
            index.append(dict(resource=i,bank=bank,slot=k,channels=len(d),
                              end=max(int(v[:,1].max()) for v in d.values())))
    (out/'index.json').write_text(json.dumps(index,indent=2),encoding='ascii')
    print(len(index),'skeletal clips validated and exported')


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('root',type=Path)
    ap.add_argument('out',type=Path)
    args=ap.parse_args()
    export(args.root,args.out)
