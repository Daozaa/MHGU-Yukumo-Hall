"""Build a Relink RomFS overlay using the two local games as inputs."""
import argparse
import village
from pathlib import Path
from collections import defaultdict
import sys
import numpy as np
import sound
import p3, gu, layout, lighting, spring, p3_motion


def compose(parts,tracks):
    groups = defaultdict(list)
    for p in parts:
        v = p.xyz * layout.S + layout.ORIGIN
        if p.mesh==184:
            v[:,1]+=np.clip(p.xyz[:,1]/150.,0,1)*97
        if p.mesh in (61,68,69,70,71):
            v[:,1]=layout.ORIGIN[1]+(v[:,1]-layout.ORIGIN[1])*.61
        color = p.rgba.astype(float)
        color[:,:3] = np.clip(color[:,:3]*.465+21,22,121)
        # P3 bakes its amber light into the vertex colors. Compensate for
        # GU's colder daylight, keeping the exterior rocks neutral.
        if 17<=p.mesh<163 and p.tex not in (13,59):
            color[:,:3] *= [1.09,1.015,.94]
            color[:,:3] += [4,2,1]
            if p.tex==67:
                color[:,:3]*=[1.03,1.15,1.12]
            if p.tex==20:
                color[:,:3]=np.clip(color[:,:3]*[1.26,1.14,1.04],0,170)
        if p.mesh==20 and p.tex==24:
            color[:,:3]*=[.80,.87,.98]
        if p.mesh<17:
            color[:,:3]=color[:,:3]*.76+18
        if p.tex==17:
            color[:,:3]=[116,83,47]
        if p.tex==31:
            color[:,:3]=[148,100,49]
        if p.mesh==163:
            color[:,:3] = [138,133,146]
            # Preserve P3's feathered alpha at the water/shore junction.
        shader = 17
        if p.tex in (0,1,4,5,7,8,10,11,13,14,15,20,21,26,28,29,34,36,39,40,41,42,46,48,51,52,53,54,56,58,62,63,66,67):
            shader = 55
        if p.tex in (13,17,31,59,44):
            shader = 47
        tex=p.tex
        strips=p.strips
        if p.mesh==29:
            # P008_DEI carries the original painted light across the arch,
            # threshold and carpet. Keep the west curtain's existing shading.
            light=[]
            shade=[]
            for strip in strips:
                first,count,_=strip
                q=p.xyz[first:first+count]
                target=light if q[:,0].min()>250 and q[:,2].max()<-420 else shade
                target.append(strip)
            if light:
                exposed=color.copy()
                exposed[:,:3]=np.clip(p.rgba[:,:3]*.99+[3,0,-9],0,210)
                exposed[:,3]*=np.where(p.xyz[:,1]<25,.38,.29)
                lit=v.copy()
                lit[p.xyz[:,1]<14,1]+=2.8
                groups['daylight',47].append((lit,np.full_like(p.uv,.5),exposed,light))
            strips=shade
        if p.mesh in (24,27,28,29,36,46,127):
            # P3 uses untextured diffuse polygons in these groups.
            tex,shader=69,47
            if p.mesh in (29,127):
                color[:,:3]=[87,81,67]
                color[:,3]*=.49
            else:
                color[:,:3]=[4,3,2]
                color[:,3]*=.57
        if p.tex==69:
            shader=47
            if p.mesh in (140,153,158):
                color[:,:3]=[198,120,42]
                color[:,3]*=1.26
            elif p.mesh==164:
                color[:,:3]=[92,119,130]
                v[:,1]+=.7
                color[:,3]*=.49
            else:
                color[:,:3]=[109,102,91]
                color[:,3]*=.65 if p.mesh!=135 else .18
        if p.tex==18:
            shader=47
            color[:,:3]=[189,163,140]
        if p.mesh in range(128,135):
            # Re-centre the luminous plane on the lantern, allowing for
            # parallax between the plane and the visible lantern shell.
            v[:,1]-=2
            v[:,2]-=23 if p.mesh in (128,129,131,132,134) else 0
            color[:,3]*=.79
        if shader==17 and 17<=p.mesh<136:shader=1015
        if shader==55 and p.mesh in (18,25,26,37,40,60,63,66):shader=1027
        if p.mesh==184:
            # Retain the parasol in the scene but let it fade at the
            # one crossing where its post can hide the player.
            shader=47
        if p.mesh==2:
            # The PSP cloud strip fades out with vertex alpha. An opaque
            # pass cuts the ridgeline off along the edge of the strip.
            shader=47
            color[:,3]*=.66
        if p.mesh in (1,4,8,9):
            color[:,:3]=color[:,:3]*[.94,1.01,1.05]+[4,5,7]
        if p.mesh in (2,11):
            color[:,:3]=color[:,:3]*1.07+[3,3,2]
        uv=p.uv
        if p.mesh in (170,171):
            v,uv,color,strips=spring.outlet(v,color,strips,p.mesh)
        if p.mesh==165:
            v,uv,color,strips=spring.ripple_mesh(v,uv,color,strips,steps=4)
            spring.soften_outlet_surface(v,color)
        if 136<=p.mesh<=160 and p.tex in (18,20):
            # The original sprite top vertices have zero alpha. On GU this
            # combines with the cutout pass and removes the flame tips.
            # Use the frame's transparent outline in the blended pass.
            shader=47
            foot=v[:,1].min()
            v[:,1]=foot+(v[:,1]-foot)*(1.32 if p.tex==20 else 1.42)
            color[:,3]=216 if p.tex==20 else 140
            if p.tex==20:
                color[:,:3]=[243,187,113]
        tracks[id(v)]=p.mesh
        if strips:
            groups[tex,shader].append((v,uv,color,strips))
    # The PSP renderer uses additive highlights. Move each luminous
    # core just outside the shell so it survives GU's depth test.
    src=next(q for q in parts if q.mesh==128)
    for lamp in (54,55,56,57,58,103,110,112,113):
        pts=np.concatenate([q.xyz for q in parts if q.mesh==lamp])
        center=(pts.min(0)+pts.max(0))*.5
        radius=np.ptp(pts[:,0])*.5
        v=(src.xyz-src.xyz.mean(0))*(radius/235)+center+[0,4,radius*1.11]
        v=v*layout.S+layout.ORIGIN
        tracks[id(v)]=lamp
        groups[17,47].append((v,src.uv,np.tile([129,99,66,179.],(len(v),1)),src.strips))
    # The outdoor lamps have no separate bloom mesh in the PMO.
    src=next(q for q in parts if q.mesh==128)
    for lamp in (57,58):
        pts=np.concatenate([q.xyz for q in parts if q.mesh==lamp])
        center=(pts.min(0)+pts.max(0))*.5
        v=(src.xyz-src.xyz.mean(0))*.92+center+[0,1,62]
        v=v*layout.S+layout.ORIGIN
        tracks[id(v)]=lamp
        groups[17,47].append((v,src.uv,np.tile([140,85,48,180.],(len(v),1)),src.strips))
    return dict(sorted(groups.items(),key=lambda kv:(kv[0][1]==47,kv[0][1]==55)))


def flipbook(image):
    """Keep a transparent sampling margin inside each 60-pixel frame."""
    from PIL import Image
    tile=np.zeros((240,240,4),dtype=np.uint8)
    height,width=image.shape[:2]
    for row in range(4):
        for col in range(4):
            frame=image[row*height//4:(row+1)*height//4,col*width//4:(col+1)*width//4]
            frame=np.asarray(Image.fromarray(frame).resize((50,50),Image.Resampling.LANCZOS))
            x,y=col*60+5,row*60+5
            tile[y:y+50,x:x+50]=frame
    return tile


def atlas(groups,textures):
    # Relink appends new entries at the end of the ARC. The stage MRL
    # expects resident textures, so place them in existing earlier TEX slots.
    images = {}
    out = defaultdict(list)
    tile = 0
    for (tex,shader),batch in groups.items():
        uv = np.concatenate([p[1] for p in batch])
        if uv.min() < -.032 or uv.max() > 1.032:
            images[tex] = textures[tex]
            out[tex,shader].extend(batch)
            continue
        if tile%16==0:
            sheet = 100+tile//16
            images[sheet] = np.zeros((1024,1024,4),dtype=np.uint8)
        ox,oy = tile%4*256, tile//4%4*256
        img = textures[tex]
        from PIL import Image
        sprite=tex in (18,20) and shader==47
        if sprite:
            img=flipbook(img)
        else:
            img=np.asarray(Image.fromarray(img).resize((240,240),Image.Resampling.LANCZOS))
        images[sheet][oy:oy+256,ox:ox+256] = np.pad(img,((8,8),(8,8),(0,0)),mode='wrap' if tex in (19,22,28) else 'edge')
        for xyz,uv,color,strips in batch:
            cell_uv=uv*200+5 if sprite else uv*240
            out[sheet,shader].append((xyz,(cell_uv+[ox+8,oy+8])/1024,color,strips))
        tile += 1
    return dict(out),images


def emit_tracks(path,groups,tracks):
    # Keep offsets in the exact same order as gu.model, after atlas packing.
    rows=[]
    lamps={54:(52,53,134),55:(48,49,129),56:(50,51,128),57:(),58:(),
           103:(101,102,133),110:(108,109,130),112:(106,107,131),113:(104,105,132)}
    pivot={}
    for m,extra in lamps.items():
        q=np.concatenate([v for batch in groups.values() for v,*_ in batch
                          if tracks.get(id(v))==m and len(v)>8])
        for i in (m,*extra):pivot[i]=(m,q[:,0].mean(),q[:,1].max(),q[:,2].mean())
    chain=next(v for batch in groups.values() for v,*_ in batch if tracks.get(id(v))==41)
    attachment=chain[chain[:,1]>=chain[:,1].max()-3].mean(0)
    pivot[41]=(0,*attachment)
    first=0
    for (tex,_),batch in groups.items():
        for xyz,*_ in batch:
            m=tracks.get(id(xyz),190 if tex=='mist' else -1)
            if m in pivot or m in (2,5,6,7,33,117,118,119,190,191,192,193) or 136<=m<=182 or m==184:
                lamp,x,y,z=pivot.get(m,(0,0,0,0))
                if m in (191,192,193):
                    x,y,z=xyz.mean(0)
                elif 136<=m<=160:
                    x,y,z=xyz[:,0].mean(),xyz[:,1].min(),xyz[:,2].mean()
                rows.append('{%d,%d,%d,%d,%.4ff,%.4ff,%.4ff},'%(first,len(xyz),m,lamp,x,y,z))
            first+=len(xyz)
    path.write_text('#define HALL_VERTICES %d\nstatic const Track tracks[]={\n'%first+
                    '\n'.join(rows)+'\n};\n',encoding='ascii')


def build(package,ge,arc,texcodec,lighting_arc,header):
    parts, textures = p3.unpack(package,ge)
    # P3 uses additive foam. Map luminance to transparency for GU's
    # alpha blend, so the transparent parts do not paint black polygons.
    foam=textures[13].copy()
    foam[:,:,3]=foam[:,:,0]
    foam[:,:,:3]=[255,234,225]
    textures[13]=foam
    glow=textures[17].copy()
    glow[:,:,3]=glow[:,:,0]
    glow[:,:,:3]=[255,219,167]
    textures[17]=glow
    stock = dict(gu.read_arc(arc))
    sparks=textures[18].copy()
    sparks[:,:,3]=sparks[:,:,0]
    sparks[:,:,:3]=[255,185,82]
    textures[18]=sparks
    # Preserve the mountain cutout. Cool the most distant ridge toward
    # the horizon and retain the warmer, higher-contrast autumn foreground.
    textures=dict(enumerate(textures))
    textures['daylight']=np.full((16,16,4),255,dtype=np.uint8)
    # Match the daylight seen through the departure arch without changing
    # indoor exposure or replacing the P3 ridge and cloud artwork.
    sky=textures[57].copy()
    sky_rgb=sky[:,:,:3].astype(float)
    sky[:,:,:3]=sky_rgb+(255-sky_rgb)*[.14,.115,.08]
    textures[57]=sky
    for key,strength in ((5,.43),(6,.16),(7,.22),(1,.16)):
        layer=textures[key].copy()
        rgb=layer[:,:,:3].astype(float)
        haze=np.array([151.,188.,207.])
        blend=strength*(.90+.22*np.linspace(0,1,len(layer))[:,None,None])
        layer[:,:,:3]=np.clip((rgb*(1-blend)+haze*blend)*[1.14,1.11,1.085]+[8,7,5],0,255)
        textures[key]=layer
    tracks={}
    groups = compose(parts,tracks)
    groups,textures = atlas(groups,textures)
    y_mrl=spring.surface(lighting_arc,groups,textures,texcodec,tracks)
    emit_tracks(header,groups,tracks)
    slots = gu.texture_slots(stock[gu.STAGE,gu.MRL])
    print(len(textures),'TEX needed,',len(slots),'available')
    assert len(textures)<=len(slots)
    names = dict(zip(textures,slots))
    files = sound.ambience(stock,lighting_arc)
    for i,img in textures.items():
        files[names[i],gu.TEX] = img if isinstance(img,bytes) else texcodec.encode_tex(img,0x17)
    for k,data in stock.items():
        if k[1]==gu.MOD and k[0].startswith(gu.STAGE+'-'):
            files[k] = gu.hide_prop(data)
    files[gu.STAGE,gu.MRL] = gu.materials(stock[gu.STAGE,gu.MRL],list(groups),names,y_mrl)
    files[gu.STAGE,gu.MOD] = gu.model(stock[gu.STAGE,gu.MOD],groups)
    for k,raw in stock.items():
        if k[1]==gu.SBC:
            files[k]=(layout.floor_sbc if k[0].endswith('-g00') else layout.walls)(raw,package)
    ykm=next(b for (name,typ),b in gu.read_arc(lighting_arc) if typ==0x4c0db839 and name.endswith('00-f'))
    for k,raw in stock.items():
        if k[1]==0x4c0db839 and k[0].endswith('00-f'):
            files[k]=lighting.transfer(raw,ykm)
    data = gu.write_arc(files)
    assert dict(gu.read_arc(data))==files
    print(len(groups),'draw groups,',len(files),'resources,',len(data),'bytes')
    return data


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    for arg in ('scene','geometry','motion','romfs','mt','out'):
        ap.add_argument('--'+arg,type=Path,required=True)
    args=ap.parse_args()
    sys.path.insert(0,str(args.mt))
    import MTframework_MHGU_tex as texcodec
    args.out.mkdir(parents=True,exist_ok=True)
    p3_motion.write_header(args.motion.read_bytes(),args.out/"generated_poses.h")
    data=build(args.scene.read_bytes(),args.geometry.read_bytes(),(args.romfs/gu.ARC).read_bytes(),texcodec,(args.romfs/"nativeNX/arc/village/v04/a00.arc").read_bytes(),args.out/"generated_motion.h")
    dest=args.out/'runtime_mods/yukumo-hall'
    dest.mkdir(parents=True,exist_ok=True)
    root=args.romfs/'nativeNX/arc'
    (dest/'actors.arc').write_bytes(layout.npcs((root/'npc/v00.arc').read_bytes(),(root/'npc/v04.arc').read_bytes(),p3_motion.staff(args.motion.parent,texcodec),root,texcodec))
    (dest/'actions.arc').write_bytes(layout.actions((root/'village/v00/v00.arc').read_bytes()))
    (dest/'landing.arc').write_bytes(village.clear_landing((root/'npc/v04.arc').read_bytes()))
    (dest/'village.arc').write_bytes(village.build((root/'village/v04/a00.arc').read_bytes()))
    (dest/'hall.arc').write_bytes(data)
    sound.dialogue(root.parent,dest)
    (dest/'hall.opus').write_bytes(sound.encode(args.scene.parent/'hall06.at3',root.parent/'sound/bgm/map/v00/wav/v00a00.opus'))


    pieces={}
    for gender in 'fm':
        for part in ['leg','body']:
            archive=root/f'player/com/{gender}/620/{part}.arc'
            key,model=next((k,b) for k,b in gu.read_arc(archive.read_bytes()) if k[1]==gu.MOD)
            pieces[key]=gu.undyed(model)
    (dest/'towel.arc').write_bytes(gu.write_arc(pieces))
