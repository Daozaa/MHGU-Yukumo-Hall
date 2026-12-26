"""MHGU 1.4.0 stage resource builder. The native mod merges deltas at load time."""
from collections import defaultdict
from struct import pack, pack_into, unpack_from
import zlib
import numpy as np

TEX, MRL, MOD, SBC = 0x241f5deb,0x2749c8a8,0x58a15856,0x51fc779f
STAGE = r'stage\v00\v00a00\v00a00'
ARC = 'nativeNX/arc/village/v00/a00.arc'


def read_arc(data):
    magic, ver, count = unpack_from('<4sHH',data)
    if magic != b'ARC\0' or ver != 17:
        raise ValueError('Requires a GU v17 archive')
    for i in range(count):
        name, typ, size, real, pos = unpack_from('<64s4I',data,12+80*i)
        name = name.rstrip(b'\0').decode()
        if typ not in (MRL, MOD, TEX, SBC, 0x79c47b59, 0x2543b93e, 0x4c0db839):
            continue
        raw = zlib.decompress(data[pos:pos+size])
        assert len(raw) == (real & 0x1fffffff)
        yield (name,typ),raw


def write_arc(files):
    assert len(files) < 409
    buf = bytearray(32768)
    pack_into('<4sHHI',buf,0,b'ARC\0',17,len(files),0)
    for i,((name,typ),data) in enumerate(files.items()):
        assert len(name.encode())<64
        block = zlib.compress(data,6)
        pack_into('<64s4I',buf,12+80*i,name.encode(),typ,len(block),len(data)|0x40000000,len(buf))
        buf.extend(block)
    return bytes(buf)


def hide_prop(raw):
    # Keep the animation target, materials and joint layout alive for SDL.
    data = bytearray(raw)
    start, end = unpack_from('<II',data,56)
    assert data[:4] == b'MOD\0' and start < end <= len(data)
    data[start:end] = bytes(end-start)
    return bytes(data)


def texture_slots(template):
    return [template[40+76*i:104+76*i].split(b'\0')[0].decode()
            for i in range(45) if i not in (24,29)]


def mat_name(i):
    return f'Yukumo_Hall_{i:03d}'.encode()


def materials(template, keys, names, yukumo):
    # Each entry references a standard GU village shader program by ID and
    # its own single albedo texture. No dynamic links to an external renderer.
    assert template[:4]==b'MRL\0' and unpack_from('<I',template,24)[0]==3448
    out = bytearray(template[:28])
    n = len(keys)
    for i, (tex, shader) in enumerate(keys):
        out += pack('<III64s', TEX,0,0,names[tex].encode())
    for k in ('normal','cube'):
        out+=pack('<III64s',TEX,0,0,names[k].encode())
    pack_into('<II',out,8,n,n+2)
    pack_into('<I',out,24,len(out))
    offset = (len(out) + 60*n + 15) & ~15
    commands = bytearray()
    for i,(tex,shader) in enumerate(keys):
        src=yukumo if shader>=1000 else template
        h=list(unpack_from('<15I',src,unpack_from('<I',src,24)[0]+60*(shader%1000)))
        block=bytearray(src[h[13]:h[13]+h[2]])
        if shader in (1015,1027):
            # Village opaque shader with the live shadow map sampler.
            assert h[2]==800 and unpack_from('<I',block,264)[0]==0x385dcdc3
            pack_into('<I',block,124,i+1)
            pack_into('<3f',block,len(block)-112,1.05,1.05,1.05)
        elif shader==1013:
            # Yukumo animated water, including its normal and environment maps.
            assert h[2]==848
            h[3:5]=[599454088,2100257211]
            h[7]=0x8f900000
            h[6]&=~0x20000000
            for pos,ref,slot in [(96,0x374dcdc3,n+1),(156,0x371dcdc3,i+1),(288,0x381dcdc3,n+2)]:
                assert unpack_from('<I',block,pos)[0]==ref
                pack_into('<I',block,pos+4,slot)
        else:
            assert h[2]==608 and unpack_from('<I',block,84)[0]==0x371dcdc3
            pack_into('<I',block,88,i+1)
            if shader==47:h[4]=0x7d2f61bb
            if shader<1000:pack_into('<3f',block,0x1f0,1.05,1.05,1.05)
        h[1] = zlib.crc32(mat_name(i)) ^ 0xffffffff
        h[12:15] = (0,offset+len(commands),0)
        out += pack('<15I',*h)
        commands += block
    return bytes(out) + bytes(offset-len(out)) + commands


def bounds(v):
    lo,hi = np.min(v,axis=0),np.max(v,axis=0)
    mid = (hi+lo)*.5
    return pack('<12f', *mid,np.linalg.norm(hi-mid)+1,*lo,0,*hi,0)


def model(template, groups):
    assert template[:8]==b'MOD\0\xd4\0\0\0'
    out = bytearray(template[:164])
    n = len(groups)
    for i in range(n):
        out.extend(pack('<128s',mat_name(i)))
    meshes = len(out)
    records,volumes,vb,ib = (bytearray() for _ in range(4))
    triangles = 0
    points = []
    for i, (key, batch) in enumerate(groups.items()):
        start, first = len(vb)//24, len(ib)//2
        for xyz, uv, color, strips in batch:
            points.append(xyz)
            base = len(vb)//24
            norms = np.zeros_like(xyz)
            for j,count,flip in strips:
                ids = np.arange(j,j+count)
                tri = np.stack([ids[:-2],ids[1:-1],ids[2:]],axis=1)
                norm = np.cross(xyz[tri[:,1]]-xyz[tri[:,0]],xyz[tri[:,2]]-xyz[tri[:,0]])
                norm[1::2] *= -1
                if flip:
                    norm *= -1
                for row in tri.T:
                    np.add.at(norms,row,norm)
                if flip:
                    ib.extend(pack('<H',base+j))
                ib.extend((ids+base).astype('<u2').tobytes())
                ib.extend(b'\xff\xff')
                triangles += count-2
            norms /= np.maximum(np.linalg.norm(norms,axis=1)[:,None],0.000001)
            v = np.empty((len(xyz),24),dtype='u1')
            v[:,:12] = xyz.astype('<f4').view('u1').reshape(-1,12)
            # Stage declaration 0x207d603b stores a biased 10:10:10:2
            # normal. Only the skinned character format uses signed bytes.
            x,y,z=((norms+1)*511).round().astype('<u4').T
            packed=(x|(y<<10)|(z<<20)|0xc0000000).astype('<u4')
            v[:,12:16]=packed.view('u1').reshape(-1,4)
            v[:,16:20] = np.ascontiguousarray(uv,dtype='<f2').view('u1').reshape(-1,4)
            v[:,20:24] = np.clip(color,0,255).astype('u1')
            vb.extend(v.tobytes())
        end = len(vb)//24
        assert end < 65535
        records += pack('<2HBH5B6I4B2HI',0xe5c5 if key[1] in (1015,1027) else 0xe4c1,end-start,0,i*16,255,1,1 if key[1]==1013 else 0,24,4,
                        start,0,0x207d603b,first,len(ib)//2-first-1,0,0,1,i+1,0,start,end-1,0)
        pos = np.concatenate([q[0] for q in batch])
        center = (pos.max(0)+pos.min(0))*.5
        obb = np.eye(4,dtype='<f4')
        obb[3,:3] = center
        volumes += pack('<4I',255,0,0,0) + bounds(pos) + obb.tobytes() + pack('<4f',*((pos.max(0)-center)+1),0)
    out.extend(records+volumes)
    vo = len(out)
    out.extend(vb)
    fo = len(out)
    out.extend(ib)
    pack_into('<HHIIII',out,8,n,n,len(vb)//24,len(ib)//2,triangles,len(vb))
    pack_into('<4I',out,48,meshes,vo,fo,len(out))
    out[64:112] = bounds(np.concatenate(points))
    out[148:164] = out[64:80]
    pack_into('<I',out,128,n)
    return bytes(out)+bytes(4)



def undyed(model):
    # GU reserves sym00 for armor pigment. Use the same texture's standard
    # cloth material for the towel. Skin, skeleton and the save stay untouched.
    out=bytearray(model)
    names,meshes=unpack_from('<II',out,44)
    labels=[out[names+i*128:names+i*128+128].split(b'\0')[0] for i in range(unpack_from('<H',out,10)[0])]
    cloth=next(i for i,n in enumerate(labels) if n.endswith(b'_bm00_'))
    dye=next(i for i,n in enumerate(labels) if n.endswith(b'_sym00_'))
    for i in range(unpack_from('<H',out,8)[0]):
        pos=meshes+48*i+5
        mat=unpack_from('<H',out,pos)[0]
        if mat>>4==dye:pack_into('<H',out,pos,cloth*16+(mat&15))
    assert out!=model
    return bytes(out)
