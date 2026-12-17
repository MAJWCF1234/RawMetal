# Basin, tracks, ferry slip and the two marshes
for x,y,X,Y in [(0,0,408,3),(0,285,408,288),(0,0,3,288),(405,0,408,288)]:flat(x,y,X,Y,12,13)
for l,t,r,b,z in [(17,16,100,80,10),(195,14,221,37,12),(290,154,308,185,10),(100,228,113,260,9),(367,80,385,92,9),(112,80,128,101,10),(176,220,199,261,8),(193,79,223,100,2)]:
    flat(l,t,r,b,z,17);paint(l,t,r,b,5,6)
# Shallow swamps and the deeper flooded cuts. Boat and district roads sit above the shoreline.
from basins import build_basins
pools=[]
def pool(x,y,X,Y,low,hi):
    pools.append((x,y,X,Y,low,hi))
    paint(x-2,y-2,X+2,Y+2,7,4)
    reserve((x+X)/2,(y+Y)/2,(X-x)/2,(Y-y)/2)
    lakes.append((x,y,X,Y))
for p in [(85,149,126,181,1,3.7),(109,160,138,171,1,3.7),(181,73,218,103,1,3.65),(276,206,322,262,-1,3.7),(320,218,379,270,-1,3.7),(270,233,284,250,-1,3.7),(17,97,45,119,1,3.6),(276,80,315,106,0,3.74),(180,141,221,157,1,3.85)]:pool(*p)
build_basins(pools,flat,add,pads,line,W)
roads=[]
def road(x,y,X,Y,d=2.5,k=6):
    x,X=sorted((x,X));y,Y=sorted((y,Y))
    flat(x-d-1,y-d-1,X+d+1,Y+d+1,4,5)
    paint(x-d,y-d,X+d,Y+d,k,.8)
    if d>2:
        for n in [-1,1]:
            if x==X:paint(x+n-.31,y,x+n+.31,Y,7,.42)
            else:paint(x,y+n-.31,X,y+n+.31,7,.42)
    reserve((x+X)/2,(y+Y)/2,(X-x)/2+d+1.1,(Y-y)/2+d+1.1)
    roads.append((x,y,X,Y,d))
for p in [(60,261,60,132),(60,204,156,204),(156,204,156,60),(156,132,348,132),(252,132,252,60),(252,60,348,60),(348,60,348,212),(60,132,156,132,1.5,4),(156,60,252,60,1.65,4),(156,204,348,204,1.8,4),(252,132,252,248,1.6,4),(252,252,222,252,1.25,4),(390,60,348,60,1.25,4),(36,204,60,204,1.3,4),(36,204,36,167,1.3,4),(60,132,60,85,1.5,4),(60,85,110,85,1.4,4),(156,252,156,204,1.7,4),(204,204,204,170,1.25,4),(110,85,110,132,1.2,4),(30,252,60,252,1.2,4)]:road(*p)
for x,y,name in [(60,252,'THE SWITCHHOUSE'),(60,204,'MILE ZERO'),(60,132,'THE BURNT ORCHARD'),(60,60,'SALT HILL'),(156,204,'CHALK SIDING'),(156,132,'CARBON OFFICE'),(156,60,'THE DRY PIT'),(252,132,'MERCY WARD'),(252,60,'BELL CROSSING'),(348,60,'THE EXCHANGE'),(348,132,'RETURN LINE'),(348,204,'NIGHT FERRY'),(252,228,'LOW WATER'),(156,252,'BONE YARD'),(204,180,'THE NURSERY'),(36,180,'MILE HOUSES'),(204,36,'WIND GAP'),(300,180,'THE BLEACH'),(108,108,'BEE FARM'),(228,252,'OUTFALL'),(300,84,'SINK LAKE'),(108,156,'WILLOW CUT')]:
    plots.append((x,y,name));towns[at(x,y)[0]]=name
for x,y,a,b,k in [(60,252,21,16,4),(60,204,21,14,6),(156,204,23,18,6),(156,132,24,19,6),(252,132,24,18,4),(348,60,28,21,6),(348,204,20,11,6),(252,60,18,14,4),(348,132,18,17,6),(60,132,17,12,3),(156,60,20,20,7),(252,228,16,15,7),(36,180,17,16,4),(156,252,16,15,7),(204,180,13,9,3),(108,108,13,10,3),(228,252,11,12,7)]:tile(x,y,a,b,k)
tile(60,60,17,13,5,10)
tile(204,36,13,11,4,12)
tile(300,180,11,11,4,10)
# Two rows of wooden sleepers beyond the throat of the switchyard
flat(164,20,180,271,4,5);paint(165,23,179,268,6,1.5); reserve(172,145,8,124)
for x in [168.15,175.65]:
    for i in range(29):
        y=27.5+i*8.25
        prop('mine_rail_straight',x,y,0,1,.025)
    for i,y in enumerate(([39,66,104,160,184,235] if x<170 else [54,78,153,177,231,255])):
        bulk('scrap_train_car',x,y,pi*(i%2),.97)
for x in [161,182]:
    for y in range(29,270,24):
        if not (abs(y-132)<9 or abs(y-204)<9 or abs(y-60)<9):prop('scrap_cable_pole',x,y,pi/2,1.2)
# Shelter language. Angled broken eaves, tarred floors, boarded lights and two deep windows.
def room(x,y,w,d,mat=BRICK,style=0,h=3.55):
    a=x-w/2;b=x+w/2;t=y-d/2;u=y+d/2
    box(a,t,b,u,-.12,.085,[BOARD,FLOORTILE,CONCRETE,RIBBED][style])
    box(a,t,b,t+.28,-.12,h,mat)
    for s,X in [(-1,a),(1,b-.28)]:
        box(X,t,X+.28,u,-.11,1.14,mat)
        box(X,t,X+.28,u,2.55,h,mat)
        for j,k in [(t,y-1.5),(y+1.5,u)]:box(X,j,X+.28,k,1.14,2.55,mat)
        box(X-.08,y-1.7,X+.36,y+1.7,1.06,1.19,RUST)
        for f in (-.96,0,.96):box(X+.1,y+f-.04,X+.16,y+f+.04,1.14,2.55,DARK,0)
        for dx in [0,1]:
            Y=t if dx==0 else u
            box(X-.04,Y-.12,X+.32,Y+.1,-.2,h+.12,STAIN)
    for l,r in [(a,x-1.36),(x+1.36,b)]:
        box(l,u-.22,r,u,-.1,h,mat)
        box(l,u-.26,r,u+.06,.14,.47,STAIN)
        box(l,u-.26,r,u+.04,2.64,2.77,RUST)
    box(x-1.36,u-.22,x+1.36,u,2.48,h,mat)
    box(a-.45,t-.4,b+.45,u+.51,h,h+.21,WEATHER)
    box(a-.53,u+.47,b+.53,u+.62,h-.27,h+.27,RUSTED)
    for j in range(5):
        Y=t+.35+j*d/4
        box(a-.49,Y-.055,b+.49,Y+.055,h+.2,h+.32,DARK,0)
    for X in (x-1.36,x+1.36):box(X-.07,u-.28,X+.07,u+.16,0,2.68,RUST,0)
    box(x-2,u,x+2,u+1.12,2.75,2.87,RIBBED)
    prop('lamp_strip',x,y,pi/2,.95,h-.32,emissive=3)
    shine(x,y,h-.47,2.05,9,3400 if style==0 else 5400)
    shelter(x,y,w/2-.22,d/2-.24,h)
    for dx in [-1,1]:
        for Y in [t+.75,u-.72]:
            prop('brick_pile' if style==1 else 'ind_crate',x+dx*(w/2+.78),Y,dx*.23,.62)
    m,l,r=at(x,y)
    if 4<l<20 and 4<r<19:
        add(m,'WEAR',1,l,r,l,r+4,1.55,.88)
        add(m,'WEAR',0,l-3.2,r-2.5,l+3.3,r-2.5,1.35,.76)
        add(m,'WEAR',2,l-2.6,r-.5,l-2,r+.6,.92,.88)
def roof(x,y,w=6,d=4):
    for i in [-1,1]:
        for j in [-1,1]:
            a=x+i*(w/2-.25);b=y+j*(d/2-.25)
            box(a-.078,b-.078,a+.078,b+.078,0,3.1,RUST)
    box(x-w/2-.3,y-d/2-.24,x+w/2+.3,y+d/2+.25,3,3.21,RIBBED)
    box(x-w/2-.3,y+d/2+.25,x+w/2+.3,y+d/2+.39,2.78,3.22,CARMINE)
    prop('bld_lamp_cage',x,y,0,1,2.5,emissive=3,tint='1,.72,.26')
    shine(x,y,2.5,1.5,8);shelter(x,y,w/2,d/2)
def board(x,y,num,name,sub,w=4):
    box(x-w/2-.07,y+.43,x+w/2+.07,y+.54,2.86,3.83,DARK,0)
    tag(x,y+.56,2.935,num+'  /  '+name,sub,0,w,.8)
def rubble(x,y,n=6):
    for i in range(n):
        prop(choice(['ind_barrel','brick_pile','tire','ind_crate','stump']),x+U(-2,2),y+U(-1,1),U(-3,3),U(.4,.87))
def mast(x,y,h=21):
    for i in [-1,1]:
        for j in [-1,1]:
            u=x+i*1.43;v=y+j*1.43
            box(u-.5,v-.5,u+.5,v+.5,0,.8,STAIN)
            box(u-.12,v-.12,u+.12,v+.12,0,h,RUST)
            for k in range(0,h-2,3):
                c.pipe((u,v,k+(10.5 if y==59 else 4.5)+.65),(u,y-j*1.43,k+(10.5 if y==59 else 4.5)+3.58),.067,6)
                c.pipe((u,v,k+(10.5 if y==59 else 4.5)+.65),(x-i*1.43,v,k+(10.5 if y==59 else 4.5)+3.58),.065,STEEL)
                box(x-1.54,v-.09,x+1.54,v+.1,k+.6,k+.76,RUST,0)
    box(x-1.9,y-1.9,x+1.9,y+1.9,h-.4,h,GRATE)
    box(x-.2,y-.2,x+.2,y+.2,h,h+5,STEEL)
    for k in (1,2,3.5):box(x-1.7,y-.1,x+1.7,y+.1,h+k,h+k+.12,RUST)
    prop('bld_lamp_cage',x,y,0,1.6,h+4.85,emissive=8,tint='1,.08,.03')
# 01 The Switchhouse. A decommissioned counting room now sheltering telephone operators.
room(60,245,10,8,WEATHER,0)
board(60,249.28,'01','SWITCHHOUSE','WEST CIRCUIT    /    NIGHT DESK',5.4)
prop('pwr_control_cabinet',56.1,243,pi/2,1.2,hard=True)
prop('lab_control_board',63.9,243.1,-pi/2,1.3,hard=True)
prop('fur_desk_worn',56.7,246.6,pi/2,1.05,hard=True)
prop('dress_radio',56.7,246.6,pi/2,1,.87)
prop('scrap_chair',58,246.9,-pi/2)
machine(60,243.35,'01 / INCOMING CALL','You are eleven seconds late, says a girl. That is all the time we have.','A train whistle. A date stamp from tomorrow. Find the tape at Chalk Siding.','call','','ANSWER THE PHONE')
for k in range(3):prop('scrap_bedroll',62.85,245.45+k*1.16,pi/2,.88,.09)
for i in [-1,1]:
    post(60+i*3.63,250.1,True,3.8)
    bulk('ind_barrier_wall',60+i*19,254)
    prop('out_tent',60+i*8,262,pi+i*.32,1.7)
    for j in range(3):bulk('ind_wall',60+i*(6+j*4),265.7)
for x in (55.8,64.2):
    box(x-.28,259.6,x+.28,260.18,0,5,STAIN)
    box(x-.32,259.53,x+.33,260.24,1.14,1.68,CARMINE)
box(55.3,259.38,64.7,260.38,4.45,5.2,RUSTED)
prop('scrap_cable_pole',66,259,0,1.48)
bulk('bus_wreck',46,254.3,1.34,.84)
bulk('car_b',73.6,259.1,-.4,.86)
bulk('ind_hut',47,243,0,1.04)
bulk('ind_shed',73.6,243,0,1.15)
prop('ind_generator',70.7,246)
prop('ind_pallets',52,249)
fire(55.6,254.8);prop('scrap_chair',54.2,255,1.6)
prop('scrap_chair',56,256.5,3)
station(64.65,255.5,'ASHFALL','THE SILENT ACRE   /   DISTRICT 07',0,3.85)
supply(57.4,251.35,1);supply(57.55,252.25,0)
mast(70.5,251.4,18)
rubble(46,262.6);rubble(78,251)
# West roof and the telegraph trail past the community.
roof(50,260,5,3.7)
prop('scrap_bedroll',49.2,260);supply(51,260,2)
post(65,233,False);post(65,217)
for x,y in [(52,233),(46,227),(50,222),(70,225),(74,234)]:
    prop('pine_a',x,y,U(0,6),U(1,1.8),hard=True,core=.13)





