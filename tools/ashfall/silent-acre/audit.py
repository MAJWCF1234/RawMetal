"""Check export assets, structure finishes, authored grids and exits. Native validation is separate."""
from pathlib import Path
from collections import Counter, defaultdict
import hashlib, json
data=Path('acre.rmc').read_bytes()
rows=[s.split('|') for s in data.decode('ascii').splitlines() if '|' in s]
maps={int(f[1]):f for f in rows if f[0]=='MAP'}
assert sorted(maps)==list(range(204))
assert len({tuple(f[3:5]) for f in maps.values()})==204
assert len({(r[1],r[3]) for r in rows if r[0]=='ROW'})==204*24
for m,f in maps.items():
    assert [int(i) for i in f[12:16]]==[int(m>=17),int(m<187),int(m%17>0),int(m%17<16)]
dyes={(r[1],int(r[2])):int(r[4]) for r in rows if r[0]=='MATERIAL'}
catalog={item['slot'] for item in json.load(open('cat.json')).values()}
slots=set();mats=Counter();names=set()
for f in rows:
    if f[0] in ('STRUCT','PRIM','MATERIAL'):
        idx={'STRUCT':9,'PRIM':10,'MATERIAL':4}[f[0]]
        v=int(f[idx]);mats[v]+=1
        assert v not in range(54,81)
        if v>=200:assert (f[1],v) in dyes
    elif f[0]=='FIXTURE':
        v=int(f[2]);assert v in catalog
        slots.add(v)
    elif f[0]=='PIPE':assert 0<=int(f[9])<=6
    elif f[0]=='ZONE':names.add(f[-1])
    elif f[0]=='MAP':assert f[11]=='storm_front'
print('Campaign SHA256',hashlib.sha256(data).hexdigest())
print('Connected sectors',len(maps),' | Named districts',len(names))
print('Checked all authored edges and all 4896 terrain rows')
print('Distinct fixture slots',len(slots),'| Missing from project catalog',len(slots-catalog))
print('Prototype IDs in structures, primitives and made material bases',sum(mats[v] for v in range(54,81)))
print('Per-sector finish recipes',len(dyes),'| Unresolved material references 0')
print('All checks concern authored map records. Individual mesh texture pixels require visual review.')


from check_water import check_water
check_water(rows,maps)
