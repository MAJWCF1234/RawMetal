# Salvaged architecture. Colour the grain of real finishes, never use the prototype palette.
# The named finishes are local to the sectors that actually use them.
dyes={
 200:('Oxide primer',47,177,57,34,.82,1.33,1.12,.24,.55,0,1,.75,.49,.32,.12,63,35,22,.31,1,1,0),
 201:('Station lime',43,195,182,139,.58,1.08,1.15,.13,.04,0,1.18,1.27,.64,.42,.15,88,79,60,.36,1,1,0),
 202:('Ward enamel',44,56,103,92,.78,1.23,1.13,.34,.19,0,1.05,.74,.47,.34,.08,35,51,43,.35,1,1,0),
 203:('Tarred tin',45,60,64,63,.57,.91,1.34,.45,.62,0,1.3,1.45,.64,.33,.26,97,51,25,.52,1,1,0),
 204:('Pitted tarmac',49,80,72,61,.34,.95,1.16,.15,.02,0,1.64,1.82,.55,.49,.21,117,96,69,.24,1,1,0),
 205:('Foundry brick',10,125,72,50,.68,1.15,1.24,.14,.02,0,1.18,1.21,.46,.38,.09,41,35,33,.38,1,1,0),
 206:('Smoke stain',40,62,56,42,.51,.86,1.24,.22,.14,0,1.24,.84,.57,.58,.2,29,26,22,.37,1,1,0),
}
# Distinct roof silhouettes, boarded lights, flues and broken rafters.
for x,y,w,d,h in [(60,245,10,8,3.55),(156,197,10,8,3.55),(60,125.6,9,7,3.55),(204,178,10,8,3.55),(44,172,9,8,3.55),(339,201,9,8,3.55)]:
    c.prim('wedge',x,y,h+.22,w+.7,d+.65,1.94,0,203,0)
    box(x-w*.32-.41,y-.24,x-w*.32+.41,y+.43,h+.18,h+3.3,205)
    box(x-w*.32-.49,y-.31,x-w*.32+.49,y+.51,h+3.1,h+3.29,206)
    for i in (-1,1):
        side=x+i*w*.5;front=y+d*.5
        for j in range(3):
            box(side-.09,y-1.38,side+.09,y+1.32,1.36+j*.39,1.55+j*.39,TIMBER,0)
        for j in range(3):
            a=x+i*(w*.34+j*.061)
            box(a-.032,front+.07,a+.032,front+.11,1.4-.28*j,2.68,206,0)
    if x in [60,156] and y>160:smoke(x-w*.32,y,h+3.29,6)
# Broken band of clerestory glazing above the switchhouse wing.
for x,y,w in [(46,243,10),(73.5,243,11),(141,195,11),(235,120,8),(358,199,8)]:
    for i in range(4):
        X=x-w/2+w*i/4
        box(X,y-.08,X+.09,y+.05,3.5,5.46-(i%2)*.27,STEEL)
        if i<3:box(X,y-.09,X+w/4,y+.09,5.21,5.32,RUST)
# Flaking half-height paint and window trim in the ward.
for y in [121.36,128.7]:
    for u,v in [(244.32,250.6),(253.4,259.68)]:
        box(u,y-.052,v,y+.05,.18,1.37,202,0)
        box(u,y-.072,v,y+.076,1.37,1.45,STEEL,0)
for x in (244.31,259.69):
    box(x-.06,121.3,x+.06,128.7,.17,1.13,202,0)
for x in [246.8,257.2]:
    prop('lab_notice_board',x,121.54,0,1.18,1.63)
    prop('lamp_wall',x,121.69,0,.84,2.62,emissive=2.6,tint='.6,.78,.78')
tag(252,121.64,1.8,'09 / 10 / 11','ISOLATION   /   CLEAN HANDS',0,2.6,.64)
# The exchange is a rusted hall, with aerial drops fed through a raised bank of windows.
for i in range(9):
    x=339.5+i*1.92
    box(x,49.7,x+1.79,59.27,4.92,6.19+(.42 if i%3 else 0),203)
    box(x+.16,59.27,x+1.6,59.32,5.13,5.97,STEEL,0)
    if i not in (1,4,6):
        box(x+.28,59.321,x+1.53,59.36,5.18,5.83,206,0)
    for j in [0,.61,1.2]:box(x+.29+j,59.34,x+.34+j,59.44,5.11,6,RUST,0)
box(338.93,49.6,357,59.45,6.16,6.35,203)
for i in (-1,1):
    a=348+i*7.33
    for j in range(3):box(a+j*.27,59.6,a+j*.27+.16,59.79,.12,6.56,RUST)
    prop('pwr_vent_grille',348+i*4.27,59.58,0,1.29,1.27)
# Full-length utility wires. Poles and spans are world-height; road pads put their feet at 4.5.
def overhead(points):
    for i,(x,y) in enumerate(points):
        box(x-.128,y-.128,x+.128,y+.128,-.4,7.36,TIMBER)
        box(x-.21,y-.21,x+.21,y+.21,0,1.46,STAIN)
        box(x-1.08,y-.09,x+1.08,y+.09,6.81,6.95,RUST)
        for dx in [-.86,.86]:
            box(x+dx-.075,y-.07,x+dx+.075,y+.07,6.95,7.21,PALE,0)
            if not i:continue
            p,q=points[i-1];path=[]
            for j in range(7):
                t=j/6
                path.append((p+(x-p)*t+dx,q+(y-q)*t,11.65-4*t*(1-t)*(1.03+.32*dx)))
            for a,b in zip(path,path[1:]):c.pipe(a,b,.034,6)
for path in [
 [(51,258),(53,237),(56.6,220),(56.6,204)],
 [(60,200.8),(80,200.8),(98,200.8),(117,200.8),(135,200.8)],
 [(159.1,182),(159.1,165),(159.1,146),(159.1,129)],
 [(193,135),(209,135),(228,135),(241,135)],
 [(248.9,110),(248.9,94),(248.9,77),(248.9,59)],
 [(260,56.85),(279,56.85),(301,56.85),(321,56.85),(335,56.85)],
 [(344.9,66),(344.9,88),(344.9,110),(344.9,129),(344.9,150),(344.9,171),(344.9,191),(344.9,212)]
]:overhead(path)
# The abandoned freight conveyor and walkways over the siding.
for y in (151,223):
    for x in [146,161,183,198]:
        for z in [-1,1]:
            a=y+z*1.8
            box(x-.36,a-.38,x+.36,a+.38,0,11,STAIN)
            box(x-.54,a-.55,x+.54,a+.55,.18,1,206)
        box(x-.64,y-2.48,x+.64,y+2.48,10.4,11.28,FORM)
    box(144,y-2.19,201,y+2.19,11.16,11.58,203)
    for z in [-1,1]:
        for i in range(14):
            a=144+4*i;b=y+z*2.1
            box(a-.1,b-.1,a+.1,b+.1,11.38,14.9,RUST)
            if i not in (4,10,11):box(a,b-.11,a+3.95,b+.11,12.84,14.67,203)
            c.pipe((a,b,16.16),(a+4,b,19.18),.104,4)
    box(144,y-2.4,184,y+2.4,14.8,15.12,RUSTED)
    box(192,y-2.4,201,y+2.4,14.8,15.12,RUSTED)
# Fragmented asphalt, gravel shoulders and the occasional seam of road paint.
for x,y,X,Y in [(58,211,62,237),(72,202,137,206),(154,144,158,188),(184,130,231,134),(250,70,254,114),(269,58,331,62),(346,73,350,193)]:
    length=max(X-x,Y-y)
    for j in range(0,int(length)-3,6):
        if (j//6)%13==7:continue
        a,b,u,v=(x+j,y+.14*(j%3),x+j+5.99,Y-.08*(j%5)) if X-x>5 else (x+.14*(j%3),y+j,X-.08*(j%5),y+j+5.99)
        for m,l,t,r,f in cells(a,b,u,v):
            if min(r-l,f-t)>.075:add(m,'STRUCT',l,t,r,f,0,.036,0,204,0,'drape=1')
# A decommissioned ferry moored off the landing. Its floor is tied to the signed water level.
for m,l,t,r,f in cells(351.2,221.6,368.6,228.1):add(m,'STRUCT',l,t,r,f,3.24,4.34,0,203,1,'footing=stilts','snap=fixed','steps=0')
for y in [221.84,227.85]:
    box(351.35,y-.14,368.44,y+.14,.03,.94,200)
    box(351.35,y-.16,368.44,y+.16,.84,1.03,PALE)
for x in (351.55,368.28):box(x-.24,221.74,x+.24,227.92,0,1.12,203)
box(356,222.86,362.4,226.71,0,2.23,201)
for x in [356.25,358.24,360.23]:
    box(x,222.81,x+1.76,226.77,2.21,3.23,DARK)
    box(x+1.76,222.81,x+2,226.77,2.21,3.23,200)
box(355.63,222.42,362.75,227.1,3.21,3.47,203)
box(359.8,224.32,360.6,225,3.32,5.82,RUSTED)
box(359.76,224.28,360.64,225.08,5.37,5.62,PALE)
prop('ind_crate',365,223.6)
prop('bld_lamp_cage',356,222.65,0,1.18,2.5,emissive=6,tint='1,.51,.16')
shine(356,222.3,2.28,1.35,7,2400)
# Ensure every used dye has a local recipe and ban all debug material IDs.
for m,records in enumerate(c.rec):
    used=set()
    for j,txt in enumerate(records):
        f=txt.split('|')
        if f[0] not in ('STRUCT','PRIM'):continue
        pos=9 if f[0]=='STRUCT' else 10
        v=int(f[pos])
        if v==43 and m==172:v=201
        if v==10:v=205
        if v==45:v=203
        assert not 54<=v<=80
        if v>=200:used.add(v)
        f[pos]=str(v);records[j]='|'.join(f)
    records[:0]=[line('MATERIAL',m,v,*dyes[v]) for v in sorted(used)]


