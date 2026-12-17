"""Build all wet areas together, in world metres, before clipping to 24 m maps."""
from collections import defaultdict
from math import sin, cos, hypot, floor

def build_basins(pools, flat, add, pads, line, columns):
    # A voxel top of 4 puts the dry land at 4.5 m. A 2 m shoulder extends
    # past the sheet to join the surrounding hills. Subsequent road pads
    # are at this same height or higher. No noise enters the waterline.
    water = {}
    for x,y,X,Y,bed,level in pools:
        assert level + .5 < 4.5
        flat(x-2,y-2,X+2,Y+2,4,5)
        for j in range(y,Y):
            for i in range(x,X):
                assert water.setdefault((i,j),(bed,level)) == (bed,level)

    # Merge identical runs vertically inside each sector. Each square metre
    # gets a single surface and a single swim volume, including the inlets.
    tiles = defaultdict(dict)
    for (x,y),kind in water.items():
        tiles[y//24*columns+x//24][x%24,y%24] = kind
    for m,tile in sorted(tiles.items()):
        active = {}
        for j in range(25):
            spans = {}
            i = 0
            while i < 24:
                kind = tile.get((i,j))
                start = i
                i += 1
                while i<24 and tile.get((i,j))==kind:
                    i += 1
                if kind is not None:
                    key = (start,i,kind)
                    spans[key] = active.pop(key,j)
            for (a,b,kind),top in active.items():
                add(m,'WATER',a,top,b,j,*kind)
            active = spans

    # Compute distance to the outer boundary of the union, never to an
    # internal sector edge or to a submerged join between two lake boxes.
    rim = set()
    for x,y in water:
        for dx,dy in ((1,0),(-1,0),(0,1),(0,-1)):
            if (x+dx,y+dy) in water:
                continue
            i,j=x+(dx==1),y+(dy==1)
            rim.update(((i,j),(i+abs(dy),j+abs(dx))))
    distance = {}
    reach = 11
    for a,b in rim:
        for j in range(b-reach,b+reach+1):
            for i in range(a-reach,a+reach+1):
                if (i,j) in water:
                    distance[i,j] = min(distance.get((i,j),reach),hypot(i-a,j-b))

    def clearance(x,y,left,top,right,bottom):
        return hypot(max(0,left-x,x-right),max(0,top-y,y-bottom))

    # Keep the original shelter pads and the two shore-side fold sites dry.
    # The landing is a pier. Keep water beneath its outer end and the ferry.
    keep = [(177,134,185,142),(211,135,219,143),(290,206,298,214),
            (331,250,339,257),(269,239,274,247),(127,171,137,180)]
    grids = defaultdict(lambda:[0]*(24*24))
    for (x,y),(bed,level) in water.items():
        d = distance.get((x,y),reach)
        # Leave all eight neighbours of every perimeter vertex dry, so
        # Surface Nets and the player collision both bury the sheet edge.
        if d < 1.5:
            continue
        wave = .76*sin(.38*x+.24*y)+.57*cos(.24*x-.43*y)+.27*sin(.76*x-.58*y)
        start = 1.8+wave
        if 343<=x<=371 and 218<=y<=231:
            start = 1.4
        depth = min(d-max(1.28,start),min(clearance(x,y,*rect) for rect in keep)-.8)
        drop = min(4-bed, max(0, floor(depth*.88+.67)))
        # An offset is stored at (x+.5,y+.5) for voxel sample (x,y).
        if drop:
            grids[x//24,y//24][y%24*24+x%24] = -10*drop
    for (i,j),values in sorted(grids.items()):
        pads.append(line('TERRAIN_SCULPT',i*24,j*24,24,24,','.join(map(str,values))))
