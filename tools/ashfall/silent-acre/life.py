# The Press: company guards at two yards. The crew at the ferry can be won over.
for group,x,y,side,stance in [('salt',206,180,4,'press'),('heap',158,253,4,'press'),('pit',157,58,4,'press'),('ferry',355,132,4,'yardmen')]:
    for i in range(2):
        xx=x+(-1 if i else 1)*2
        person(xx,y+2*i,[5,9][i],mode=3,side=side,yaw=pi*(.25+i),group=group,stance=stance,path=[(xx,y-3),(xx,y+3)])
        loc(xx,y+1,'NAV_HINT',0,1)
for x,y,n in [(144,210,7),(237,133,4),(344,203,0),(69.25,253.8,5),(244,144,0),(242,54,6)]:
    person(x,y,n,side=5,yaw=U(0,6))
# Fold scars are marked by slowly rising ash and cold glass.
for cx,cy,r,n in [(300,180,6,6),(108,92,4,4),(217,113,5,5),(132,175,5,4),(81,63,6,5),(272,243,5,3),(327,158,6,4),(92,234,4,5),(118,43,5,5),(279,170,4,3)]:
    reserve(cx,cy,r+1,r+1)
    for i in range(n):
        a=i*2*pi/(n+1)+.6
        x=cx+r*cos(a);y=cy+r*sin(a)
        hazard(x,y,U(.74,1.12),7,9)
        if i%2==0:
            smoke(x,y,.1,5)
            prop('cave_crystal_bed_blue',x,y,a,.51,emissive=1.3)
    prop('lab_anomaly_relic',cx,cy,0,.76,.64,emissive=2.8)
    shine(cx,cy,1.45,1.55,6,8500)
    supply(cx+.62,cy+.67,0)
# Pointers attend a pool of decoy light. Leave the torch off to skirt the lamps.
for x,y in [(183,218),(70,109),(147,86),(288,146),(210,68)]:
    reserve(x,y,4,3)
    beast(x,y,10,hp=45)
    prop('mine_portable_generator',x-2.2,y,0,.8)
    prop('mine_cage_lamp',x-2.2,y,0,.8,1.14,emissive=5)
    shine(x-2.2,y,1.37,2.12,8,2200,True)
for i,(x,y) in enumerate([(62,94),(110,72),(28,169),(136,157),(140,180),(141,222),(188,120),(181,116),(218,111),(229,108),(266,96),(243,72),(269,43),(331,49),(340,88),(338,120),(354,150),(355,175),(262,212),(235,242),(374,185),(389,106)]):
    m,a,b=at(x,y)
    body=['distilled','hollowed','receiver'][i%3]
    wake='front' if i in (5,10,14,18) else ''
    add(m,'CREATURE',7,a,b,0,1,58,wake,'body='+body)
    reserve(x,y,1.7,1.7)
for x,y,k in [(99,198,0),(134,219,4),(149,179,0),(144,164,4),(186,113,0),(194,124,1),(219,122,0),(237,88,0),(264,73,4),(290,74,0),(309,45,1),(325,89,2),(341,108,4),(360,162,0),(65,152,0),(42,142,4),(86,130,1),(35,61,2),(130,55,4),(126,242,0),(113,227,1),(272,191,0),(202,242,4),(326,244,1),(386,172,0),(377,81,4),(301,39,1),(217,44,0),(120,74,0),(192,191,1),(129,108,0),(236,206,4)]:
    reserve(x,y,1.8,1.8)
    beast(x,y,k,hp={0:45,1:26,2:120,4:62}[k])
for i in range(W*H):
    if i in towns or i in (at(x,y)[0] for x,y in [(141,222),(266,96),(340,88),(262,212)]):
        event(i%W*24+12,i//W*24+12,'front_'+str(i),[setv('front')],'storm_phase',2)
# Utility lean-tos are genuine weather cover. Waymarks keep each stretch legible in a whiteout.
for i,(x,y) in enumerate([(94,197),(131,210),(150,171),(181,138),(215,139),(259,92),(300,53),(342,92),(342,170),(88,138),(66,161),(210,210),(260,172),(123,125),(191,54),(131,65),(115,48),(87,245),(335,253),(385,108),(301,139),(294,210),(375,177)]):
    tile(x,y,3.7,3.1,4)
    roof(x,y,5.7,4)
    prop('scrap_bedroll',x-1.33,y,.12,.86)
    prop('store_barrel_rusty',x+1.85,y-.72,.11,.98,hard=True)
    tag(x,y+2.46,2.69,'SHELTER   /   '+str(10+i),'',0,3.7,.52)
    supply(x+.64,y+.4,[1,0,2,1][i%4])
    if i%3==1:smoke(x+2.2,y+2.2)
    if i%2:prop('scrap_chair',x+.2,y-1,U(-.4,.4))
for x,y,txt,sub in [(63.8,241,'NORTH / MILE ZERO','FOLLOW THE POLES'),(116,200,'02   /   CHALK SIDING','EAST'),(151.7,157,'03   /   CARBON OFFICE','NORTH'),(193,128.1,'04   /   MERCY WARD','EAST'),(248,90,'05   /   BELL CROSSING','NORTH'),(311,56,'05   /   TRUNK EXCHANGE','EAST'),(344,178,'06   /   FERRY','SOUTH'),(69,135,'MERCY WARD  /  EAST','SOUTH FOR MILE ZERO'),(255.3,201,'LOW WATER  /  SOUTH','WEST FOR CHALK SIDING')]:
    station(x,y,txt,sub)
# Endpoint silhouettes and handmade line equipment in the relay rooms.
for x,y in [(60,243.35),(156,195.35),(149.5,123.4),(252,123.35),(344.6,52),(351.4,52),(60,124),(245,224)]:
    for dx in [-1.08,1.08]:
        box(x+dx-.07,y-1.44,x+dx+.07,y-1.26,.08,3.4,RUST)
        prop('pwr_ammeter_box',x+dx,y-1.12,0,.78,1.15)
    box(x-1.27,y-1.47,x+1.27,y-1.24,2.53,2.68,STEEL)
    prop('lamp_bulkhead',x,y-1.04,0,.68,2.21,emissive=4,tint='1,.59,.24')
    shine(x,y-.88,2.22,1.14,4,2550)
for i in (-1,1):
    for j in [0,1,2]:
        prop('pwr_cable_bundle',60+i*(1+j),242.4,1.57,.73,2.16)
    box(60+i*2.6-.19,249.08,60+i*2.6+.19,249.24,.47,2.69,STAIN)
    prop('lab_pa_horn',60+i*3.9,249.45,pi,.92,2.63)
    prop('ind_barrel',60+i*4.3,251,.2,1.05)
    prop('out_wood_fence_broken',60+i*6.9,252.8,.12,1.38)
tag(60,242.12,1.79,'TRUNK LINE   /   11','IF IT RINGS   /   LIFT ONCE',0,2.02,.64)
prop('lab_notice_board',63.93,241.55,0,.94,1.2)
prop('office_file_cabinet_open',58.2,241.99,-.13,1.22,.1,True)
for x,y in [(42,211),(84,134),(216,120),(321,70),(279,54),(263,99),(154,149),(318,202),(382,105)]:
    prop('dead_tree_a',x,y,.12,1.3)
    rubble(x,y)




