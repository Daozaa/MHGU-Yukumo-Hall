"""Local Yukumo shader bindings and the village's native steam strips."""
from struct import unpack_from
import numpy as np
import gu

V4=r'stage\v04\v04a00\v04a00'

def surface(scene,groups,textures,codec):
    raw=dict(gu.read_arc(scene))
    # Reuse the dappled water's own UV scale on the imported pool.
    surface_mesh=[]
    for xyz,uv,color,strips in groups.pop((44,47)):
        c=np.tile([75.,84.,94.,0.],(len(xyz),1))
        c[:,3]=np.minimum(75.,color[:,3]*.79)
        xyz=xyz.copy()
        xyz[:,1]-=np.maximum(0,1.-color[:,3]/60.)*18
        surface_mesh.append((xyz,uv*.235,c,strips))
    groups[44,1013]=surface_mesh
    # These strips are taken from the village's kemuri group. Keep the
    # original UVs, wind direction and world-space depth test.
    model=raw[V4,gu.MOD]
    mo,vo=unpack_from('<2I',model,48)
    rec=unpack_from('<2HBH5B6I4B2HI',model,mo+48*40)
    assert rec[3]==30*16 and rec[7]==24 and rec[11]==0x207d603b
    verts=np.frombuffer(model,'u1',rec[1]*24,vo+rec[10]+rec[9]*24).reshape(-1,24)
    clouds=[]
    for strip,x,y,z,scale,angle,light in (
            (136,2535,-68,190,1.28,.78,92),(156,2680,-54,-130,1.4,-.22,95),
            (144,3000,-68,-141,1.22,-.15,119),(136,3215,-39,45,1.67,-.98,97),
            (136,2640,-79,389,1.12,.21,56),(156,2862,-85,471,1.18,-.3,68),
            (144,3020,-84,276,1.09,.66,55),(136,2460,-51,42,1.20,.98,85)):
        v=verts[strip:strip+4]
        xyz=v[:,:12].view('<f4').astype(float)
        xyz-=xyz.mean(0)
        c,s=np.cos(angle),np.sin(angle)
        xyz=xyz@np.array([[c,0,s],[0,1,0],[-s,0,c]])*scale+[x,y,z]
        uv=v[:,16:20].view('<f2').astype(float)
        uv=(uv-uv.min(0))/np.ptp(uv,axis=0)
        col=np.tile([light*1.06,light,light*.94,180.],(4,1))
        clouds.append((xyz,uv,col,[(0,4,False)]))
    groups['mist',1030]=clouds
    # Draw the near surface before the waterfall and vapor meshes.
    for k in list(groups):
        if k[1] in (47,1030):groups[k]=groups.pop(k)
    bindings={44:'suimen00_BM','mist':'kemuri_BM','normal':'suimen00_NM','cube':'1_CM'}
    for i,label in bindings.items():
        tex=raw[V4+'-'+label,gu.TEX]
        if i in (44,'mist'):
            image=np.asarray(codec.decode_mip(codec.parse_tex(tex))).copy()
            if i=='mist':
                y,x=np.mgrid[-1:1:128j,-1:1:128j]
                alpha=np.clip(1.-x*x-y*y,0,1)*image[:,:,3]
                image[:,:,3]=np.clip(alpha*1.13,0,255)
                image[:,:,:3]=np.clip(image[:,:,:3].astype(float)*.55+137,0,255)
            else:
                image[:,:,3]=122
                image[:,:,:3]=np.clip(image[:,:,:3]*np.array([.83,.77,.89])+[6,13,21],0,255)
            tex=codec.encode_tex(image,0x17)
        textures[i]=tex
    return raw[V4,gu.MRL]
