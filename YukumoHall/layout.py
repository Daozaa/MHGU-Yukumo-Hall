"""Hall coordinates use P3's X / Y / Z axes, with Y up. One shared transform
for scenery, collision, NPC routes, and GU's area-action table."""
from struct import pack, pack_into, unpack_from
from math import hypot
import numpy as np
import zlib
import gu,p3_motion

S = 1.14
ORIGIN = (1380., -78., 73.)
def world(x,y,z):
    return tuple(a*S+b for a,b in zip((x,y,z),ORIGIN))


def collision(scene, idx):
    start,length=unpack_from('<II',scene,4+idx*8)
    count,_,offset=unpack_from('<3I',scene,start+56)
    fmt=np.dtype([('flags','<u4'),('tag','<u4'),('v','<f4',(3,3)),('norm','<f4',4)])
    if count!={13:571,14:140}[idx] or offset+count*fmt.itemsize>length:
        raise ValueError('Unexpected P3 hall collision block')
    return np.frombuffer(scene,fmt,count,start+offset)


def floor_sbc(raw,scene):
    assert unpack_from('<HH3I',raw,16)==(1,8,847,870,440)
    src=collision(scene,13)
    # 0x04 is the surface of the pool. Keep the submerged ground and
    # omit three downward facing rock overhangs at the back of the pool.
    src=src[(src['flags']!=4)&(src['norm'][:,1]>0)]
    tris=src['v'].astype(float)*S+ORIGIN
    # The PSP walk mesh rides above the cobbles and carpets. Lower the
    # contact surface a little under the imported hall. The transition to
    # the natural stone steps on the pool bank stays continuous.
    tris[:,:,1]-=np.clip((2100-tris[:,:,0])/850,0,1)*8.5
    if len(tris)%2: tris=np.concatenate((tris,tris[-1:]))
    v,indices=np.unique(tris.reshape(-1,3).astype('<f4'),axis=0,return_inverse=True)
    indices=indices.reshape(-1,3)
    head=bytearray(raw[:164])
    bvh=bytearray(raw[164+28*847:164+28*847+176])
    boxes,faces,links=bytearray(),bytearray(),bytearray()
    n=len(tris)//2
    pack_into('<3I',head,20,n,2*n,len(v))
    pack_into('<6I',head,128,0,n,0,2*n,0,len(v))
    lo,hi=v.min(0)-2,v.max(0)+2
    bbox=pack('<8f',*lo,0,*hi,0)
    head[48:80]=head[84:116]=bvh[16:48]=bbox
    for i,val in enumerate([*lo,*hi]):
        pack_into('<4f',bvh,80+i*16,val,val,val,val)
    for k in range(n):
        q=tris[2*k:2*k+2].reshape(-1,3)
        boxes+=pack('<3fI3f',*(q.min(0)-1),k,*(q.max(0)+1))
        for j,flags in enumerate((0x10200,0x20001)):
            ids=indices[2*k+j]
            x,y,z=v[ids]
            normal=np.cross(y-x,z-x)
            assert normal[1]>0
            faces+=pack('<3f4H3I',*(normal/np.linalg.norm(normal)),*ids,0,0,flags,0)
        links+=pack('<5H',2*k,2*k+1,2,0x201,0)
    verts=b''.join(pack('<4f',*p,0.) for p in v)
    grid=raw[67662:67670]+bbox+pack('<HHBBHIHHH',1,1,1,1,n,0,0,n,0)+pack('<%dH'%n,*range(n))
    return bytes(head+boxes+bvh+faces+verts+raw[58936:59192]+links+grid)


def boundaries(scene):
    # P3 uses overlapping lines at corners. Trim the active side of each
    # plane to its neighbour. IDs index the original wall triangle pairs.
    src=collision(scene,14)
    def corner(a,b):
        m=src[[a,b]]['norm'][:,[0,2]].astype(float)
        pt=src[[a,b]]['v'][:,0,:][:,[0,2]]
        return tuple(np.linalg.solve(m,(m*pt).sum(1)))
    def chain(*ids):
        return [corner(i,j) for i,j in zip(ids,ids[1:])]
    hall=chain(34,68,24,42,2,138,136,134)
    hall+=[(301,-653),(490,-918)]+chain(18,58,56,26,16,98,74,36,72,22)
    hall+=[(-238,345),(-238,542),(-386,574)]+chain(120,20,12,80,34)
    # West end of the bath, around the attendant and the changing curtain.
    pool=[(20,413),(50,413)]+chain(4,100,110,102,52,112)
    pool+=[(825,125)]+chain(108,96,90,64,38,84,88,82,50,116,104,48)+[(639,618),(424,616)]+chain(92,8)
    pool+=[(20,540)]
    return pool,hall[:-1]


def walls(raw,scene):
    # Two independent SBC sectors. Rebuild both face ranges, AABBs and
    # a one-cell grco index per sector instead of keeping Bherna's barriers.
    assert unpack_from('<HH3I',raw,16)==(2,1,41,82,86)
    header=bytearray(raw[:244])
    sections=boundaries(scene)
    count=sum(map(len,sections))
    pack_into('<3I',header,20,count,count*2,count*4)
    boxes,faces,verts,links,grids=(bytearray() for _ in range(5))
    bvh=bytearray(raw[0x570:0x620])
    pts=[]
    start=0
    for g,poly in enumerate(sections):
        n=len(poly)
        points=np.array([world(x,y,z) for x,z in poly for y in (-250,550)])
        pts.extend(points)
        bbox=pack('<8f',*points.min(0),0,*points.max(0),0)
        p=84+80*g
        header[p:p+32]=bbox
        pack_into('<6I',header,p+44,start,n,2*start,2*n,4*start,4*n)
        grids+=b'grco'+raw[6014:6018]+bbox+pack('<HHBBHIHHH',1,1,1,1,n,0,0,n,0)
        grids+=pack('<'+'H'*n,*range(n))
        for k,(a,c) in enumerate(zip(poly,poly[1:]+poly[:1])):
            x,z=a; dx,dz=c[0]-x,c[1]-z
            l=hypot(dx,dz)
            corners=np.array([world(x,-250,z),world(c[0],-250,c[1]),
                              world(c[0],550,c[1]),world(x,550,z)])
            verts+=b''.join(pack('<4f',*v,0) for v in corners)
            boxes+=pack('<3fI3f',*(corners.min(0)-1),k,*(corners.max(0)+1))
            j=4*k
            for ids,flags in [((j,j+1,j+2),0x10200),((j,j+2,j+3),0x20001)]:
                faces+=pack('<3f4H3I',-dz/l,0,dx/l,*ids,0,0,flags,0)
            links+=pack('<5H',2*k,2*k+1,2,0x201,0)
        start+=n
    lo=np.min(pts,axis=0); hi=np.max(pts,axis=0)
    header[48:80]=bvh[16:48]=pack('<8f',*lo,0,*hi,0)
    for i,v in enumerate([*lo,*hi]):
        pack_into('<4f',bvh,80+i*16,v,v,v,v)
    return bytes(header+boxes+bvh+faces+verts+raw[5568:5600]+links+grids)


def source(arc):
    for i in range(unpack_from('<H',arc,6)[0]):
        path,t,n,_,off=unpack_from('<64s4I',arc,12+i*80)
        name=path.rstrip(b'\0').decode()
        if 'moveData' in name or name==gu.STAGE:
            yield (name,t),bytearray(zlib.decompress(arc[off:off+n]))


def npcs(arc,yukumo,staff,root,codec):
    import visitor
    pos={502:(-827,24,-288,41),503:(69,54,-676,0),
         9:(-958,102,-163,60),520:(-83,163,355,13),
         521:(-735,71,-390,35),524:(7900,-600,-400,307),
         525:(7900,-600,-750,36),526:(-435,14,-556,12),
         701:(-517,0,372,30),805:(770,0,-630,325)}
    out={}
    for key,b in source(arc):
        n=key[0].split('\\')[-1]
        if not n.endswith('_v00') or not n.startswith('move_npc') or len(b)!=52:
            continue
        pid=int(n[8:11])
        if pid not in pos: continue
        x,y,z,yaw=pos[pid]
        pack_into('<f',b,12,yaw)
        pack_into('<3f',b,30,*world(x,y,z))
        out[key]=b
    assert len(out)>=7
    for i in range(unpack_from('<H',yukumo,6)[0]):
        path,t,n,_,off=unpack_from('<64s4I',yukumo,12+80*i)
        name=path.rstrip(b'\0').decode()
        if 'npc323' not in name and 'npc324' not in name and 'ykm_' not in name:
            continue
        data=bytearray(zlib.decompress(yukumo[off:off+n]))
        if 'moveData' in name:
            name=name.replace('_v04','_v00')
            x,y,z,yaw=pos[520 if 'npc323' in name else 9]
            pack_into('<f',data,12,yaw)
            pack_into('<3f',data,30,*world(x,y,z))
        out[name,t]=data
        if name==r'npc\mot\ykm_0':
            # Keep the quest clerk's service ID. Reorder the Yukumo greeting
            # and conversation clips for the guild's state indices.
            assert data[:4]==b'LMT\0' and unpack_from('<H',data,6)[0]==104
            bank=bytearray(data)
            clips=np.frombuffer(bank,'<u4',104,8)
            clips[[12,13,14,15,16,18]]=clips[[13,14,12,15,18,16]]
            out[r'npc\mot\mtp_0',t]=p3_motion.seated_vendor(bytearray(bank),staff['seated'])
    # Use the Yukumo office staff in the two working service slots. The
    # archive loads the two original body textures before each corresponding
    # MRL. Both clerks can reference the first clerk's resident face texture.
    local=dict(gu.read_arc(yukumo))
    base=dict(gu.read_arc(arc))
    out.update(visitor.build(base,root,codec))
    for src,dst in ((302,502),(302,503)):
        old=fr'npc\mod\npc{src}\npc{src}'
        new=fr'npc\mod\npc{dst}\npc{dst}'
        face=r'npc\mod\npc502\npc502_01_BM'
        def hierarchy(b):
            n=unpack_from('<H',b,6)[0]
            off=unpack_from('<I',b,36)[0]
            return b[off+1:off+24*n:24]
        assert hierarchy(local[old,gu.MOD])==hierarchy(base[new,gu.MOD])
        body=new+('_BM' if dst==525 else '_00_BM')
        assert (body,gu.TEX) in base
        mrl=bytearray(local[old,gu.MRL])
        for k,path in enumerate((body,face)):
            pack_into('<64s',mrl,40+k*76,path.encode())
        if src==302:
            # Guild staff have no village dye. Set the uniform material's
            # own tint and keep the original face and embroidered trim.
            h=unpack_from('<I',mrl,24)[0]+60
            flags=unpack_from('<I',mrl,h+24)[0]
            block=unpack_from('<I',mrl,h+52)[0]
            assert unpack_from('<3f',mrl,block+352)==(1.,1.,1.)
            pack_into('<I',mrl,h+24,flags&~0x400000)
            dye=(.025,.59,.70) if dst==502 else (.86,.026,.30)
            pack_into('<3f',mrl,block+352,*dye)
        out[new,gu.MRL]=mrl
        out[new,gu.MOD]=local[old,gu.MOD]
        out[body,gu.TEX]=local[old+'_body_BM',gu.TEX]
        if dst==502:out[face,gu.TEX]=local[old+'_face_BM',gu.TEX]
    voice=r'sound\se\npc\npc526\wav\npc526_vo_talk_com01',0x79c47b59
    # DSP ADPCM frames of silence. Preserve the sample count and metadata
    # so the normal dialogue timing and sound resource loader still work.
    clip=base[voice]
    sample_size=unpack_from('<I',clip,8)[0]
    assert sample_size==0x965 and len(clip)==0xa78
    payload=0x78
    assert sample_size <= len(clip)-payload < sample_size+256
    out[voice]=clip[:payload]+bytes(len(clip)-payload)
    for dst,src in ((502,302),(503,302)):
        for (path,kind) in base:
            if fr'sound\se\npc\npc{dst}\wav' in path and '_vo_' in path:
                voice=fr'sound\se\npc\npc{src}\wav\npc{src}_vo_talk_com01'
                if (voice,kind) in local:out[path,kind]=local[voice,kind]
    for i in (323,324):
        k=fr'npc\mod\npc{i}\npc{i}_00_BM',gu.TEX
        assert k in out
        out[k]=staff[i]
    return gu.write_arc(out)


def actions(arc):
    key,b=next((k,b) for k,b in source(arc) if k[0]==gu.STAGE)
    assert len(b)==383 and b.startswith(b'acn\0')
    data=[(-3000,188,40),(-655,1250,108),(614,-865,236),
          (-322,-612,218),(88,-689,157),(899,-771,175),
          (-4800,-4600,360),(-4900,-4700,350),(-5200,-4900,280),(-5100,-4800,380)]
    for i,(x,z,r) in enumerate(data):
        off=108+i*26
        pack_into('<3f',b,off,*world(x,0,z))
        pack_into('<f',b,off+18,r)
        if i>=6:pack_into('<H',b,off+12,(22,4,1,2)[i-6])
    pack_into('<3f',b,368,*world(-690,0,458))
    return gu.write_arc({key:b})

