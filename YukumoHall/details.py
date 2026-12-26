"""World-space contact decals and local GU particles."""
import numpy as np
import gu,layout

def add(groups,tex,marks,archive,codec):
    # All four sprites share one mip-safe texture page.
    q=np.zeros((256,256,4),'u1')
    imgs={path.split('\\')[-1][:9]:data for (path,t),data in gu.read_arc(archive) if t==gu.TEX}
    y,x=np.mgrid[-1:1:128j,-1:1:128j]
    q[:128,:128,3]=np.clip(np.maximum(0,1-x*x-y*y)**2*250,0,255)
    from PIL import Image
    for i,key in enumerate(('cm100_001','cm100_015','cm099_001'),1):
        a=np.asarray(codec.decode_mip(codec.parse_tex(imgs[key])))
        h=(i//2)*128;w=i%2*128
        tile=q[h:h+128,w:w+128]
        tile[:,:,:3]=255
        v=np.asarray(Image.fromarray(a[:,:,0]).resize((128,128)))
        tile[:,:,3]=v*np.maximum(0,1-x*x-y*y)**(3 if i==1 else 1)
    tex['local']=q
    batch=[]
    def quad(code,pos,radius,tile=0):
        x,y,z=pos
        u=np.array([[0,0],[1,0],[0,1],[1,1.]])
        xyz=np.array([[x,y,z]])+(u-.5)@np.array([[2*radius,0,0],[0,0,radius*1.4]])
        uv=(u*.98+.01+[tile%2,tile//2])*.5
        colour=np.tile([16,14,14,194 if not tile else 0],(4,1))
        batch.append((xyz,uv,colour,[(0,4,True)]))
        if code:marks[id(xyz)]=code
    quad(191,(681,-64,639),68)
    for pos,r in [((-827,74,-288),63),((-958,105,-163),46),((-126,165,218),52),
                  ((90,33,-715),66),((-517,3,372),56),((770,3,-630),61)]:
        quad(0,layout.world(*pos),r)
    for i in range(22):
        quad(200+i,(2690,-52,114),18,1 if i<10 else (2 if i%3 else 3))
    groups['local',47]=batch