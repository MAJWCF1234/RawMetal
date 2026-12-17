"""Check the exported shoreline, including all joins across sectors.

TerrainField.h samples (x+.5,y+.5), rounds to a voxel top and walks at
top+.5. Every perimeter sample and its eight neighbours must be on a
known dry flat. A later pad may only raise that lower bound. The outdoor
renderer puts each WATER surface at level+.004.
"""
from math import floor, hypot
from collections import defaultdict

def check_water(rows, maps):
    flats, offsets, wet = [], {}, {}
    owners = {}
    count = 0
    for f in rows:
        if f[0]=='TERRAIN_FLAT':
            flats.append(tuple(map(float,f[1:])))
        elif f[0]=='TERRAIN_SCULPT':
            a,b,w,h=map(int,f[1:5])
            values=[]
            for item in f[5].split(','):
                n,_,v=item.rpartition('*')
                values.extend([int(v)/10]*int(n or 1))
            assert len(values)==w*h
            offsets.update({(a+i%w,b+i//w):v for i,v in enumerate(values)})
        elif f[0]=='WATER':
            count+=1
            m,x,y,X,Y=map(int,f[1:6])
            ox,oy=map(int,maps[m][3:5])
            lo,hi=map(float,f[6:8])
            assert lo<hi and 0<=x<X<=24 and 0<=y<Y<=24
            for i in range(ox+x,ox+X):
                for j in range(oy+y,oy+Y):
                    assert (i,j) not in wet, ('overlapping water',i,j)
                    wet[i,j]=(lo,hi)
                    owners[i,j]=m

    # Do not depend on favourable procedural noise for containment.
    def ground_min(i,j):
        wx,wy=i+.5,j+.5
        bound=-1000.
        for l,t,r,b,height,blend in flats:
            d=hypot(max(0,l-wx,wx-r),max(0,t-wy,wy-b))
            if d==0:
                bound=height
            elif d<blend:
                bound=min(bound,height)
        return floor(bound+offsets.get((i,j),0)+.5)+.5

    edge=set()
    joins=0
    for (x,y),kind in wet.items():
        for dx,dy in ((1,0),(0,1),(-1,0),(0,-1)):
            p=x+dx,y+dy
            if p in wet:
                assert wet[p]==kind, ('water level mismatch',p)
                if owners[p]!=owners[x,y] and dx+dy==1:
                    joins+=1
                continue
            a,b=x+(dx==1),y+(dy==1)
            edge.add((a,b,kind[1]))
            edge.add((a+abs(dy),b+abs(dx),kind[1]))
    clearance=min((ground_min(x+i,y+j)-surface-.004,x,y)
                  for x,y,surface in edge for i in (-1,0,1) for j in (-1,0,1))
    assert clearance[0]>=.5, ('unprotected water edge',clearance)
    assert (len(wet),len(set(owners.values())),joins,len(edge))==(10498,42,830,994)
    print('Water',count,'volumes in',len(set(owners.values())),'sectors | 0 overlaps')
    print('Checked',joins,'metres of sector joins and',len(edge),'perimeter vertices')
    print('Minimum dry margin including adjacent samples %.3f m' % clearance[0])

