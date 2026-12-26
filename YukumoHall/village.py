"""Open the Yukumo stairway. Preserve the actual GU floor and side streets."""
import numpy as np
from struct import unpack_from,pack,pack_into
import gu,layout
V4=r'stage\v04\v04a00\v04a00'

def stairs(d):
    assert unpack_from('<HHIII',d,16)==(1,1,54,104,104)
    start=164+54*28
    bvh=bytearray(d[start:start+176])
    off=start+176
    ids=np.ndarray((104,3),'<H',d,off+12,(32,2))
    verts=np.ndarray((104,3),'<f4',d,off+32*104,(16,4))
    seen=set()
    segments=[]
    for i,face in enumerate(ids):
        a,b=np.unique(verts[face][:,[0,2]],axis=0)
        key=tuple([*a,*b])
        if key in seen:continue
        seen.add(key)
        normal=np.frombuffer(d,'<f4',3,off+32*i)[[0,2]]
        if i in (4,39):continue
        segments.append((a,b,normal))
    assert len(segments)==50
    corners=[verts[14,[0,2]],(-1030,958),(-1018,520),(-967,193),
             (-900,-120),(-894,-455),(-533,-455),(-525,5),(-522,285),
             (-531,544),(-524,861),(-490,1030),verts[83,[0,2]]]
    for a,b in zip(corners,corners[1:]):
        dx,dz=np.subtract(b,a)
        segments.append((a,b,np.array([-dz,dx])/np.hypot(dx,dz)))
    head=bytearray(d[:164])
    n=len(segments)
    pack_into('<3I',head,20,n,2*n,4*n)
    pack_into('<6I',head,128,0,n,0,2*n,0,4*n)
    boxes,faces,points,links=(bytearray() for _ in range(4))
    for k,(a,b,normal) in enumerate(segments):
        if (a[1]-b[1])*normal[0]+(b[0]-a[0])*normal[1]<0:a,b=b,a
        pts=np.array([(x,y,z) for (x,z),y in ((a,-2400),(b,-2400),(b,2000),(a,2000))])
        boxes+=pack('<3fI3f',*(pts.min(0)-1),k,*(pts.max(0)+1))
        points+=b''.join(pack('<4f',*p,0) for p in pts)
        j=4*k
        for idx,f in (((j,j+1,j+2),0x10200),((j,j+2,j+3),0x20001)):
            faces+=pack('<3f4H3I',normal[0],0,normal[1],*idx,0,0,f,0)
        links+=pack('<5H',2*k,2*k+1,2,0x201,0)
    pos=np.frombuffer(points,'<f4').reshape(-1,4)[:,:3]
    lo,hi=pos.min(0)-1,pos.max(0)+1
    box=pack('<8f',*lo,0,*hi,0)
    head[48:80]=head[84:116]=bvh[16:48]=box
    for i,x in enumerate([*lo,*hi]):pack_into('<4f',bvh,80+i*16,x,x,x,x)
    grid=d[7416:7424]+box+pack('<HHBBHIHHH',1,1,1,1,n,0,0,n,0)+pack('<%dH'%n,*range(n))
    return bytes(head+boxes+bvh+faces+points+d[6844:6876]+links+grid)

def build(arc):
    resources=dict(gu.read_arc(arc))
    wall=next(k for k in resources if k[1]==gu.SBC and k[0].endswith('v04a00-a-w00'))
    stage=V4,gu.MOD
    material=V4,gu.MRL
    return gu.write_arc({wall:stairs(resources[wall]),stage:strip(resources[stage]),
                         material:landing_material(resources[material])})

def landing_material(raw):
    # jimen3_BM was never meant to be walkable. Use the stairs' receiver
    # program while retaining the original landing's albedo and material ID.
    out=bytearray(raw)
    offset=unpack_from('<I',raw,24)[0]
    dst=list(unpack_from('<15I',raw,offset))
    src=list(unpack_from('<15I',raw,offset+60*15))
    assert dst[2]==608 and src[2]==800
    cmd=bytearray(raw[src[13]:src[13]+800])
    assert unpack_from('<I',cmd,264)[0]==0x385dcdc3
    pack_into('<I',cmd,124,unpack_from('<I',raw,dst[13]+88)[0])
    src[1]=dst[1]
    out.extend(bytes(-len(out)%16))
    src[13]=len(out)
    pack_into('<15I',out,offset,*src)
    return bytes(out+cmd)

def strip(d):
    mesh,vo,fo=unpack_from('<3I',d,48)
    out=bytearray(d)
    slot=mesh+39*48
    assert unpack_from('<H',d,slot)[0]==0xe4c1 and unpack_from('<H',d,slot+5)[0]==29*16
    pack_into('<H',out,slot,0xe5c5)
    removed=0
    for i in (43,45):
        a=unpack_from('<2HBH5B6I4B2HI',d,mesh+i*48)
        v=np.ndarray((a[1],3),'<f4',d,vo+a[10]+a[9]*a[7],(a[7],4))
        ids=np.frombuffer(out,'<H',a[13],fo+2*a[12])
        for seg in np.split(ids,np.flatnonzero(ids==65535)+1):
            f=seg[:-1] if len(seg) and seg[-1]==65535 else seg
            if not len(f):continue
            q=v[f.astype(int)-a[9]]
            lo,hi=q.min(0),q.max(0)
            if np.any((abs(q[:,2]-864)<15)&(abs(q[:,0]+736)<158)&(q[:,1]<-1190)&(q[:,1]>-1420)):
                assert lo[0]>-1012 and hi[0]<-415 and lo[2]>856 and hi[2]<878
                f[:]=f[0]
                removed+=1
    assert removed==15
    return bytes(out)

def clear_landing(arc):
    # The vanilla clerk stands directly across the foot of the newly opened path.
    key,row=next((k,b) for k,b in layout.source(arc) if k[0].endswith('move_npc302_v04'))
    assert len(row)==52 and unpack_from('<3f',row,30)==(-713.,-1459.,1122.)
    pack_into('<3f',row,30,-395,-1457,1230)
    pack_into('<f',row,12,-22.)
    return gu.write_arc({key:row})
