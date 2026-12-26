"""Portable 3rd HD Yukumo gathering hall, from the user's own NPJB40001 image."""
from dataclasses import dataclass
from struct import unpack_from as read
import numpy as np


@dataclass
class Part:
    mesh: int
    name: str
    tex: int
    xyz: np.ndarray
    uv: np.ndarray
    rgba: np.ndarray
    strips: list


def textures(tmh):
    magic, count = read('<8sI', tmh)
    if magic != b'.TMH0.14' or count != 70:
        raise ValueError('Expected the hall TMH from NPJB40001')
    pos = 16
    for _ in range(count):
        total, _, _, clut, size, _, mode, w, h = read('<7I2H', tmh, pos)
        assert clut == 1 and mode in (4, 5)
        start = pos + 16
        _, _, fmt, n = read('<4I', tmh, start + size)
        assert fmt == 3
        pal = np.frombuffer(tmh, np.uint8, 4*n, start + size + 16).reshape(-1, 4)
        ids = np.frombuffer(tmh, np.uint8, size-16, start+16)
        # PSP tiles are 16 bytes wide and 8 scanlines high.
        ids = ids.reshape(h//8, -1, 8, 16).transpose(0, 2, 1, 3).reshape(h, -1)
        if mode == 4:
            ids = np.stack((ids & 15, ids >> 4), axis=2).reshape(h, w)
        yield pal[ids]
        pos += total
    assert pos == len(tmh)


def nodes(tree):
    world = []
    for i in range(read('<I', tree, 4)[0]-1):
        node = read('<7i12fiI8s', tree, 28+92*i)
        parent, mesh = node[4], node[19]
        rx, ry, rz = node[11:14]
        x, y, z = np.cos([rx,ry,rz])
        u, v, w = np.sin([rx,ry,rz])
        mat = np.eye(4)
        mat[:3,:3] = (np.array([[z,-w,0],[w,z,0],[0,0,1]]) @
                      np.array([[y,0,v],[0,1,0],[-v,0,y]]) @
                      np.array([[1,0,0],[0,x,-u],[0,u,x]]) @ np.diag(node[7:10]))
        mat[:3,3] = node[15:18]
        if parent != -1:
            mat = world[parent] @ mat
        world.append(mat)
        if mesh >= 0:
            yield mesh, node[-1].rstrip(b'\0').decode('ascii'), mat


def primitives(ge, start):
    """Read only the hall's unindexed GU_TRIANGLE_STRIP display lists."""
    cursor = start
    faces = []
    count = 0
    while True:
        cmd = read('<I', ge, cursor)[0]
        cursor += 4
        op = cmd >> 24
        if op == 1:
            vertex = start + (cmd & 0xffffff)
        elif op == 0x12:
            if cmd != 0x1200011a:
                raise ValueError('Unexpected PMO vertex format')
        elif op == 0x9b:
            flip = bool(cmd & 1)
        elif op == 4:
            n = cmd & 65535
            kind = (cmd >> 16) & 7
            if kind == 4:
                faces.append((count, n, flip))
            else:
                assert kind == 3 and n % 3 == 0
                faces.extend((i, 3, flip) for i in range(count, count+n, 3))
            count += n
        elif op == 11:
            break
        elif op not in (0, 16, 19, 20):
            raise ValueError(f'Unexpected PMO command {cmd:#x}')
    assert vertex >= cursor and vertex + count*12 <= len(ge)
    return np.frombuffer(ge, '<u2', count*6, vertex).reshape(count,6), faces


def unpack(package, ge):
    def item(i):
        offset, length = read('<II', package, 4+i*8)
        return package[offset:offset+length]
    model, tree = item(0), item(1)
    if model[:8] != b'pmo\0' + b'102\0' or tree[112:120] != b'P_V00A01':
        raise ValueError('Expected P_V00A01 in the user-supplied HD disc')
    meshes, groups, mp, gp, _, _, materials, end = read('<HH6I', model, 28)
    assert (meshes, groups) == (185, 313) and end == len(model)
    result = []
    for mesh, name, mat in nodes(tree):
        h = read('<8f2I4H', model, mp+mesh*48)
        for j in range(h[13],h[13]+h[12]):
            slot, _, _, start, _, _ = read('<2BH3I', model, gp+j*16)
            tex = read('<I', model, materials+(h[11]+slot)*16+8)[0]
            data, faces = primitives(ge, start)
            xyz = data[:,3:].view('<i2') * np.array(h[:3])/32767.
            xyz = xyz @ mat[:3,:3].T + mat[:3,3]
            uv = data[:,:2] / 32768. * h[4:6] + h[6:8]
            rgba = ((data[:,2,None] >> np.array([0,4,8,12])) & 15) * 17
            result.append(Part(mesh,name,tex,xyz,uv,rgba,faces))
    assert len(result) == groups + 2  # mesh 140 has three instances
    return result, list(textures(item(3)))

