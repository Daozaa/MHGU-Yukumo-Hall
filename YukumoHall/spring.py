"""Local Yukumo shader bindings and the village's native steam strips."""
from struct import unpack_from
import numpy as np
import gu

V4=r'stage\v04\v04a00\v04a00'

def ripple_mesh(xyz,uv,color,strips,steps=5):
    """Uniform barycentric subdivision keeps both banks and shared edges joined."""
    weights=[]
    for row in range(steps):
        strip=[]
        for col in range(steps-row+1):
            strip.append([steps-row-col,col,row])
            if row+col<steps:strip.append([steps-row-col-1,col,row+1])
        weights.append(np.array(strip,dtype=float)/steps)
    samples=[]
    spans=[]
    base=0
    vertices=np.column_stack([xyz,uv,color])
    for first,n,flip in strips:
        for j in range(n-2):
            tri=vertices[first+j:first+j+3]
            for w in weights:
                samples.append(w@tri)
                spans.append((base,len(w),bool(flip)^(j%2==0)))
                base+=len(w)
    a=np.concatenate(samples)
    return a[:,:3].copy(),a[:,3:5],a[:,5:],spans


def outlet(xyz,color,strips,mesh):
    """Use one world-space flow direction for the falling sheet and its foam."""
    xyz,_,color,strips=ripple_mesh(xyz,np.zeros((len(xyz),2)),color,strips,steps=4)
    x,y,z=xyz.T
    downstream=z-.52*(y+100)+.24*(x-3230)
    cross=x-(3227+.24*(z+63))
    if mesh==170:
        uv=np.column_stack(((downstream+115)/111.,.5+cross/320.))
        color[:,:3]=np.maximum(color[:,:3],[111,119,118])
        color[:,3]=np.minimum(205,color[:,3]*1.05)
    else:
        # The foam crosses the lips and follows the slope of the stone.
        # Concentrate it at the outlet and break it up as it enters the pool.
        channel=np.exp(-(cross/72.)**2)*np.exp(-((z+12)/146.)**2)
        uv=np.column_stack((.5+cross/205.,(downstream+115)/147.))
        color[:,:3]=[151,157,154]
        color[:,3]=np.minimum(164,color[:,3]*(.24+.99*channel))
    return xyz,uv,color,strips


def soften_outlet_surface(xyz,color):
    """Let the running water read clearly against the softer pool below it."""
    x,_,z=xyz.T
    cross=x-(3227+.24*(z+63))
    channel=np.exp(-(cross/174.)**4-((z+140)/141.)**4)
    color[:,3]*=1.-.94*channel


def impact_rings(groups,tracks):
    # The original fall meshes meet the water at these world-space points.
    # Build three soft bands per impact out of vertex alpha so the regular
    # stage pass can depth-test them against the rocks and the bather.
    batch=groups[69,47]
    for position in ((3013,-102.7,-225),(3325,-102.7,235),(3260,-101.2,87)):
        for phase in (0.,2.7):
            theta=np.linspace(0,np.pi*2,25)
            radius=np.array([.8,1.,1.19])
            xyz=np.zeros((3,25,3),dtype=float)
            xyz[:,:,0]=radius[:,None]*np.cos(theta)*42
            xyz[:,:,2]=radius[:,None]*np.sin(theta)*25
            xyz=xyz.transpose(1,0,2)
            v=np.concatenate((xyz[:,[0,1]].reshape(-1,3),xyz[:,[1,2]].reshape(-1,3)))
            v+=position
            # The base radius gives both entries identical geometry. The
            # runtime phases them through a spatial expansion.
            c=np.tile([168.,199.,198.,0.],(len(v),1))
            alpha=(31. if phase==0 else 24.)
            for i in range(len(theta)-1):
                c[2*i+1,3]=c[50+2*i,3]=alpha*(.7+.3*np.sin(theta[i]*3+phase)**2)
            c[49,3]=c[1,3];c[98,3]=c[50,3]
            uv=np.full((len(v),2),(.90,.095))
            tracks[id(v)]=191
            batch.append((v,uv,c,[(0,50,False),(50,50,False)]))


def mouth_foam(groups,tracks):
    # Broken patches of surface foam continue past the lip. They use the
    # original foam material and travel away from the rock at water height.
    for x,z,width,length in ((3228,47,15,47),(3258,44,22,62),(3282,40,17,48)):
        u=np.array([0.,.5,1.])
        s=np.array([0.,.25,.75,1.])
        rows=np.stack(np.meshgrid(u,s),axis=-1).reshape(-1,2)
        v=np.column_stack((x+(rows[:,0]-.5)*width,-100.3+0*rows[:,1],z+rows[:,1]*length))
        strips=np.array([[j,j+3,j+1,j+4,j+2,j+5] for j in range(0,9,3)]).ravel()
        v=v[strips]
        uv=rows[strips]
        alpha=64*np.sin(uv[:,0]*np.pi)*np.sin(uv[:,1]*np.pi)
        color=np.column_stack((np.tile([170,205,201],(len(v),1)),alpha))
        tracks[id(v)]=192
        groups[13,47].append((v,uv,color,[(j,6,False) for j in range(0,len(v),6)]))

    # Surface streaks accelerate from between the teeth into the pool.
    # A tapered footprint keeps the crests distinct on the running sheet.
    u=np.array([0.,.5,1.])
    s=np.array([0.,.22,.67,1.])
    rows=np.stack(np.meshgrid(u,s),axis=-1).reshape(-1,2)
    indices=np.array([[j,j+3,j+1,j+4,j+2,j+5] for j in range(0,9,3)]).ravel()
    uv=rows[indices]
    for x,z,width,length in ((3192,-91,18,38),(3221,-79,23,47),
                             (3250,-88,16,54),(3282,-77,28,43),(3308,-76,18,34)):
        v=np.column_stack((x+(uv[:,0]-.5)*width,-55+0*uv[:,1],z+uv[:,1]*length))
        alpha=124*np.sin(np.pi*uv[:,0])*np.sin(np.pi*uv[:,1])
        color=np.column_stack((np.tile([181,184,179],(len(v),1)),alpha))
        tracks[id(v)]=193
        groups[13,47].append((v,uv,color,[(j,6,False) for j in range(0,len(v),6)]))


def surface(scene,groups,textures,codec,tracks):
    raw=dict(gu.read_arc(scene))
    # Reuse the dappled water's own UV scale on the imported pool.
    surface_mesh=[]
    for xyz,uv,color,strips in groups.pop((44,47)):
        c=np.tile([73.,98.,105.,0.],(len(xyz),1))
        c[:,3]=np.minimum(119.,color[:,3]*.95)
        xyz=xyz.copy()
        xyz[:,1]-=np.maximum(0,1.-color[:,3]/60.)*18
        water=ripple_mesh(xyz,uv*.285,c,strips)
        soften_outlet_surface(water[0],water[2])
        tracks[id(water[0])]=163
        surface_mesh.append(water)
    for j,part in enumerate(groups[69,47]):
        if tracks.get(id(part[0]))==164:
            shimmer=ripple_mesh(*part)
            soften_outlet_surface(shimmer[0],shimmer[2])
            tracks[id(shimmer[0])]=164
            groups[69,47][j]=shimmer
    groups[44,1013]=surface_mesh
    impact_rings(groups,tracks)
    mouth_foam(groups,tracks)
    # These strips are taken from the village's kemuri group. Keep the
    # original UVs, wind direction and world-space depth test.
    model=raw[V4,gu.MOD]
    mo,vo=unpack_from('<2I',model,48)
    rec=unpack_from('<2HBH5B6I4B2HI',model,mo+48*40)
    assert rec[3]==30*16 and rec[7]==24 and rec[11]==0x207d603b
    verts=np.frombuffer(model,'u1',rec[1]*24,vo+rec[10]+rec[9]*24).reshape(-1,24)
    # Omit the former 190-4 steam quad at (3215, -48, 45). Its edge
    # crossed the stone mouth when viewed from inside the spring.
    clouds=[]
    for strip,x,y,z,scale,angle,light in (
            (136,2535,-68,190,1.28,.78,79),(156,2680,-54,-130,1.4,-.22,86),
            (144,3000,-72,-141,1.22,-.15,106),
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
                image[:,:,3]=148
                image[:,:,:3]=np.clip(image[:,:,:3]*np.array([.83,.77,.89])+[6,13,21],0,255)
            tex=codec.encode_tex(image,0x17)
        textures[i]=tex
    return raw[V4,gu.MRL]

