"""Transfer typed SDL stage tracks. Preserve GU's target IDs and key times."""
from struct import unpack_from, pack

def fields(b):
    assert b[:6]==b'SDL\0\x16\0'
    base=unpack_from('<I',b,20)[0]
    names=[]
    for i in range(unpack_from('<H',b,6)[0]):
        kind,t,count,parent,name,_,_,_,time,ptr=unpack_from('<BBH7I',b,24+i*32)
        name=b[base+name:].split(b'\0')[0].decode()
        names.append(name)
        if count==1 and ptr and kind in (6,8,9,11):
            n=16 if kind==8 else 4
            yield (names[parent],name,kind,t),ptr,b[ptr:ptr+n]

def transfer(base,source):
    values={k:d for k,_,d in fields(source)}
    tuning={('ColorFog','mColor'): (.94,.79,.677,0.),
            ('ColorFog','mDensity'):(.445,), ('ColorFog','mStart'):(220.,),
            ('ColorFog','mEnd'):(1810.,),
            ('BloomFilter','mThrethold'):(.818,),
            ('BloomFilter','mBloomColor'):(.85,.78,.70,0.)}
    data=bytearray(base)
    for k,offset,previous in fields(base):
        group,name,kind,t=k
        if group.startswith(('PL0','NPC0','MhFilter','ColorFog','BloomFilter','StageDataSet')):
            data[offset:offset+len(previous)]=values.get(k,previous)
        if k[:2] in tuning:
            a=tuning[k[:2]]
            assert len(a)*4==len(previous)
            data[offset:offset+len(previous)]=pack('<%df'%len(a),*a)
        # First color corrector is the color balance. Other correctors keep
        # their own enumerator/values (several share the same property name).
        if group=='mCorrector' and name=='mFactor' and kind==8 and previous==pack('<4f',.53,.53,.53,0):
            data[offset:offset+16]=pack('<4f',.555,.537,.527,0)
    assert len(data)==len(base) and data!=base
    return bytes(data)

