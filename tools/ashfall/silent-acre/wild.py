# Regrowth. The peat shore, golden waste and black pines use different ground and canopy populations.
# Bucket exclusion boxes so generation remains quick even with all 204 sectors in use.
zones=collections.defaultdict(list)
def protect(rect):
    for m,*a in cells(*rect):zones[m].append(rect)
for area in kept+solid:protect(area)
for a,b,d,e in [(51,223,68,260),(146,175,164,211),(236,105,266,145),(331,48,366,76),(339,148,357,206)]:protect((a,b,d,e))
def clear(x,y):
    return not any(a<=x<=X and b<=y<=Y for a,b,X,Y in zones[at(x,y)[0]])
def wet(x,y):return any(a-4<x<X+4 and b-4<y<Y+4 for a,b,X,Y in lakes)
def types(x,y):
    if wet(x,y):return 0
    if 132<x<198 or y<73 and x>120 or x>315:return 1
    if x<135 and y<199 or 212<x<280 and 72<y<180 or y>226 and x<134:return 2
    return 3
blades=[['tall_grass_l','tall_grass_m','dogbane','bracken','fern_big'],
        ['grass_c','grass_b','tall_grass_m','grass_l','bracken','stump'],
        ['bracken','fern_a','grass_a','grass_patch','mushrooms','leafy_a','fern_big'],
        ['tall_grass_l','grass_b','wheat','goldenrod','aster','grass_l','clover_patch']]
shrubs=['bush_c','bush_d','bush_a','sumac','grass_bush','sapling']
canopy=[['dead_tree_a','aspen_b','dead_tree_b'],
        ['dead_tree_a','dead_tree_b','dead_tree_a','pine_b','aspen_a'],
        ['pine_a','pine_b','pine_b','oak_a','aspen_b','pine_a'],
        ['oak_b','oak_c','aspen_a','dead_tree_b','pine_b']]
for row in range(H):
    for col in range(W):
        X=col*24;Y=row*24
        local=[]
        def scatter():return X+U(.26,23.74),Y+U(.26,23.74)
        bio=types(X+12,Y+12)
        if bio==2 and clear(X+12,Y+12):ground.insert(0,line('GROUND',X,Y,X+24,Y+24,5,3))
        for i in range([9,8,26,12][bio]+(12 if row in (0,11) or col in (0,16) else 0)):
            x,y=scatter()
            if not clear(x,y) or any((x-p)**2+(y-q)**2<8 for p,q in local):continue
            if (sin(x*.098+y*.14)+sin(y*.17-x*.03)<-.95 and 7<x<401 and 8<y<281):continue
            local.append((x,y))
            k=choice(canopy[types(x,y)])
            s=U(.82,1.52)
            prop(k,x,y,U(-pi,pi),s,-.18,True,.115 if 'dead' not in k else .12)
        for i in range(11):
            x,y=scatter()
            if not clear(x,y):continue
            prop(choice(['rock_mossy','rock_mid','rock_small','stump','rock_small','log']),x,y,U(0,6),U(.5,1.22),-.24,i<2,.65)
        for i in range(38):
            x,y=scatter()
            if not clear(x,y):continue
            k=types(x,y)
            for j in range(rng.randint(2,5)):
                a=x+U(-1.65,1.65);b=y+U(-1.45,1.45)
                if 0<a<408 and 0<b<288 and clear(a,b):
                    prop(choice(shrubs if j==0 and rng.random()<.46 else blades[k]),a,b,U(0,6),U(.52,1.21),-.05)
# Ribbons of grass and flowers along compacted tracks; stay below the sightline.
for x,y,X,Y,d in roads:
    for i in range(int((X-x+Y-y)*.72)):
        off=choice([-1,1])*(d+U(.1,1.06))
        a=U(x,X)+(off if x==X else 0);b=U(y,Y)+(off if y==Y else 0)
        if any(abs(a-p)<12 and abs(b-q)<11 for p,q,_ in plots):continue
        prop(choice(['grass_b','grass_l','clover_patch','grass_c','bracken','goldenrod']),a,b,U(0,6),U(.35,.74),-.045)
for x,y,X,Y in lakes:
    for j in range(55):
        a,b=choice([(U(x,X),y-.3),(U(x,X),Y+.32),(x-.5,U(y,Y)),(X+.45,U(y,Y))])
        if any(p<a<q and t<b<r for p,t,q,r in lakes) or (340<a<354 and y>200):continue
        prop(choice(blades[0]),a,b,U(-pi,pi),U(.65,1.28))
for x,y in [(50,258),(52,248),(65,254.6),(71,257),(57,260),(137,201),(157,212),(152,130),(238,130),(260,134),(345,64),(352,64),(353,211)]:
    for i in range(14):prop(choice(['grass_c','grass_b','bracken','aster','clover_patch']),x+U(-1,1),y+U(-1.2,1.2),U(0,6),U(.35,.85))

