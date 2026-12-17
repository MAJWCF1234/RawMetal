# Crossroads. An abandoned filling forecourt turned into the first clean-air stop.
station(56.2,209,'MILE ZERO','EAST   >   CHALK SIDING')
station(55,205.3,'WEST   /   MILE HOUSES','AID AND SHELTER',pi/2)
post(64.3,209);bulk('gas_sign',69,210,.13,.72)
bulk('gas_store',43.8,202,.02,.74)
bulk('car_c',48,213,1.29,.94)
bulk('car_a',73.3,208.5,1.77,.85)
roof(70,195,13,8)
for x in [66,70,74]:
    bulk('fuel_pump',x,195,0,.91)
    hazard(x+.85,195,.17,4,3,.56) if x==74 else None
smoke(74.7,195);prop('ind_barrel',72,192);supply(67.4,196,1)
machine(75,193,'LAST RECEIPT','Kerosene, eleven cans. Paid with a wedding ring.','If I forget his face again, check the photo under the till.',note=1)
for i in range(4):bulk('barrier',51.2+1.7*i,199,.09)
rubble(45,193)
for x in (82,101,121,136):
    prop('scrap_cable_pole',x,199.3,pi/2,1.21)
bulk('bus_wreck',106,210,.095,.97)
supply(102,207.8,0)
# Siding. The west side is a freight office, the east side is a train graveyard.
room(156,197,10,8,BRICK,2)
board(156,201.27,'02','CHALK SIDING','WAYBILLS   /   RAIL TELEPHONY',5)
for x in (152.23,159.77):
    prop('lab_instrument_terminal',x,194.4,pi/2 if x<155 else -pi/2,1.05,.1,True)
    prop('ind_pallets',x,199.3,0,.62,.08,True)
machine(156,195.35,'02 / WAX CYLINDER','Car 9 ran empty. Eleven fares were paid in full. The ticket roll is still warm.','A voice underneath the whistle asks for the carbon copy at the office due north.','wax','call','PLAY THE WAYBILL')
station(160,205.7,'NORTH  /  CARBON OFFICE','KEEP WEST OF THE RAILS')
post(151.5,202);post(163.25,191,False)
bulk('ind_hall',141,195,0,.78)
bulk('ind_cargo_full',145,209,-.085,1.04)
bulk('ind_cargo_full',142,211.6,.04,1.13)
bulk('ind_generator',151,213)
bulk('ind_crate',153,208)
roof(161,214,7,4)
fire(161.6,213);supply(159.25,214,1)
machine(164,215,'CARRIAGE NINE','Freight tags are blue. Passenger tags used to be white.','Now both come off the press blue. I keep the last white one in my boot.',note=2)
for y in [213.5,194.5,139,123,53,68]:
    bulk('ind_pipe_arch',172,y,pi/2,1.6)
    post(180,y,False)
for x in [149,163]:
    for y in [156,173,184]:
        prop('scrap_cable_pole',x,y,0,1.15)
bulk('car_b',150.5,165,-.33,.82)
rubble(149,162)
# The old carbon works. Parallel stacks, boiler feed yard and a records room with a breached roof next door.
room(149.5,125,9,8,STAIN,2)
board(149.5,129.26,'03','CARBON OFFICE','PAYROLL  /  RECORDS',4.9)
for x in (146.2,152.8):
    for y in [122.1,124.2]:
        prop('office_file_cabinet_open',x,y,pi/2 if x<149 else -pi/2,1,.08,True)
prop('prop_cardboard_box_open',147.2,127.5,.34,1.33,.09)
machine(149.5,123.4,'03 / SECOND SHEET','Eleven names on the top sheet. Eleven signatures on the back. The carbon between them is blank.','Someone signed after the flood. The infirmary kept the originals east of the tracks.','copy','wax','LIFT THE CARBON')
station(158.5,136.2,'EAST   /   MERCY WARD','CROSS BOTH TRACKS')
post(146.3,130.1);post(158,128,False)
bulk('ind_block',139,120,.0,.82)
bulk('ind_works',145,144,0,.98)
for i in range(3):
    x=135+5*i;y=144
    prop('ind_cooling',x,y,0,1.5+.17*i,2)
    smoke(x,y,18+i*2,10)
for x in (159.2,163):
    prop('ind_silo',x,117,0,1.85,hard=True)
    for y in [120,125]:bulk('ind_barrel',x,y)
bulk('transformer',161,145,0,1.08)
rubble(137,133);supply(153,135,0)
bulk('ind_reservoir',187,122,0,.93)
for i in range(7):bulk('fence_wood',186+i*2.03,139,.025)
post(197,136,False);bulk('car_c',208,126.9,1.83,.82)
station(222,135.9,'MERCY WARD','EAST  /  VISITORS APPROACH IN SILENCE')
# Long ward. The neighbours have taken the windows for cold frames.
room(252,125,16,8,PALE,1,3.85)
board(252,129.28,'04','MERCY WARD','RECORDS  /  PATIENT CALLS',5.1)
for x in [246.6,257.35]:
    for i in [0,1]:
        prop('med_ward_bed' if i==0 else 'med_ward_bed_tossed',x,123+i*4,pi/2,.94,.09,True)
prop('med_records_cabinet',249.1,121.9,.0,.91,.09,True)
prop('med_wheelchair',255.4,126.6,-.87,.97,.09)
machine(252,123.35,'04 / NIGHT REGISTER','The signatures are pulse traces. Eleven people are still down there, knocking against a telephone cable.','The exchange is holding their final eleven seconds open. You can change who hears them.','pulse','copy','DECODE THE PULSES')
machine(257.8,124.9,'BED SIX','I used to hate the bells at the crossing. Now I count them to fall asleep.','One for every bed. They have rung twelve times tonight.',note=1)
for x in [245,259]:
    box(x-.77,129.04,x+.77,129.12,1.51,1.89,CARMINE,0)
    box(x-.18,129.05,x+.18,129.15,.98,2.45,CARMINE,0)
post(247,130.2,False);post(257,130.2,False)
bulk('ind_annex',235,120,pi/2,.76)
bulk('ind_hut',269,120)
bulk('bus_wreck',266,140,-.29,.92)
bulk('car_a',238,137,1.32,.84)
roof(242,145,7,4)
prop('med_nurse_desk',242.8,144.5)
prop('med_first_aid_box',241,144.45)
supply(243,146,0);supply(248,126,0)
station(262.3,132.9,'NORTH   /   BELL CROSSING','TAKE THE EAST PATH AROUND THE WARD',0,4.6)
for y in (99,81,74):prop('scrap_cable_pole',257,y,0,1.18)
# Bell crossing. Memorial for a drowned district assembled out of factory bells.
roof(242,55,7,5);fire(243,55);prop('scrap_bedroll',240,54.6)
supply(241.5,55.8,1)
for x,y in [(247.7,64),(256.3,64),(247.7,56),(256.3,56)]:
    box(x-.44,y-.44,x+.44,y+.44,0,8,WEATHER)
    box(x-.55,y-.55,x+.55,y+.55,1.2,1.83,CARMINE)
    prop('pwr_gate_valve',x,y,0,1.6,6.5)
for y in (56,64):
    box(247,y-.43,257,y+.43,7.5,8.7,STAIN)
    for i in range(5):
        x=248.7+i*1.62
        box(x-.04,y-.04,x+.04,y+.04,5.5-i*.23,7.7,RUST,0)
        prop('scrap_shade_lamp',x,y,0,1.7,5.36-i*.23)
tag(252,64.46,8,'BELL CROSSING','EAST   /   TRUNK EXCHANGE',0,6,1.04)
post(256.4,66.1);bulk('ind_shed',264,52)
machine(241,52.9,'A TIN PLATE','Yesterday the bells gave the first warning anyone remembers.','People came out of the fields with bowls. They thought there would be soup.',note=2)
for x in [269,288,305,323]:
    prop('scrap_cable_pole',x,55,pi/2,1.5)
bulk('ind_cargo_full',291,66.3,-.22)

# Trunk exchange. Two wire cages face the same chair. An operator has to choose which channel to cut.
room(348,54.5,18,10,CAST,3,4.7)
board(348,59.77,'05','THE EXCHANGE','CIVIL CIRCUIT  /  LINE 11',5.6)
for i in (-1,1):
    for j in range(3):
        x=348+i*7.6;y=51.6+2.4*j
        prop('lab_mainframe',x,y,-pi/2*i,1.15,.1,True)
        prop('pwr_cable_bundle',x-i*1.5,y,pi/2,1,.1)
    for j in range(3):
        x=348+i*(2+j*1.25)
        box(x-.09,50.1,x+.09,50.32,0,4.52,COPPER)
        box(x-.22,50.09,x+.22,50.39,3.23,3.55,DARK)
    mast(348+i*13.2,52.4,27)
    bulk('ind_tower',348+i*21,47.5,0,.82)
    post(348+i*4,61.8,i<0,4.6)
    for j in range(3):bulk('barrier',348+i*(6.5+1.8*j),66.5)
box(347.82,49.9,348.18,53.05,0,4.52,STEEL)
for x,k,text,caption,temp in [(344.6,'openline','A   /   RELEASE','SEND THE NAMES',2350),(351.4,'holdline','B   /   KEEP','KEEP THE WARNING',7200)]:
    shine(x,51.5,2.5,2.25,6,temp)
    tag(x,50.62,2.62,text,caption,0,4.1,1.06)
    machine(x,52,text,'Every handset will carry the names. The warning loop will die.' if k=='openline' else 'Every siren will keep its warning. The drowned will keep making the call.','There is no second switch. The night ferry is due south.',k,'enable_open' if k=='openline' else 'enable_hold',caption)
prop('scrap_chair',348,55.8,-.18)
machine(354.1,57.7,'EMPLOYEE INSTRUCTIONS','The circuit holds the last eleven seconds before each incoming ash front.','Either release the callers on A or leave their voices in the circuit on B. One cut only.',note=2)
bulk('ind_long',330,73,0,.83)
bulk('ind_cargo_full',358,73,.6)
rubble(368,75)
# The return run. Conveyor frames and three broken cooling cells mark the crossing in the fog.
for i,y in enumerate([82,101,122,142,163,182]):
    prop('ind_pipe_arch',348,y,pi/2,1.26)
    post(352.8,y,False)
    if i in [1,2,3]:
        bulk('ind_cooling',361,y,0,1.78)
        smoke(361,y,19)
bulk('ind_warehouse',333,131,pi/2,.79)
roof(356,136,6,6)
prop('ind_generator',356,134)
supply(357,137,1);supply(354.8,136,0)
station(343.7,138.2,'SOUTH   /   NIGHT FERRY','THE LAST BOAT WAITS')
machine(357.8,137.35,'GATE LOG','The first crossing cost a penny. The second cost our house.','We paid for both before I worked out that the river was moving.',note=1)
# The landing. The slip reaches over the basin. Palings and mooring cleats bracket the last call.
room(339,201,9,8,BOARD,0)
board(339,205.27,'06','NIGHT FERRY','BOARD AT THE AMBER LIGHT',4.8)
bulk('ind_shed',360,199)
post(345,213);post(351,213)
roof(348,210,6,5)
machine(348,210.8,'06 / LAST CROSSING','The boatman counts your hands twice before he lets you on.','You have brought the weight of an entire shift aboard.','cross','ticket','BOARD THE FERRY',pi)
for x in (345.8,350.2):
    for j in range(4):
        y=215+j*2.5
        box(x-.125,y-.12,x+.125,y+.12,0,1.2,TIMBER)
        prop('tire',x,y,0,.48,.04)
for m,a,b,u,v in cells(345.8,214,350.2,225):add(m,'STRUCT',a,b,u,v,4.42,4.84,0,TIMBER,1,'footing=stilts','snap=fixed')
prop('scrap_cable_pole',336,209)
prop('ind_pallets',336.2,207)
prop('out_water_barrel',342,205.8)
supply(340,199,0)
fire(359.2,206.5)
# Western detours. A street of abandoned cottages, charred fruit stands, a weather hill and apiary.
for i,(x,y) in enumerate([(25,171),(44,172),(25,188),(46,187)]):
    if i!=1:bulk('cottage',x,y,.05*i,.78)
    else:room(x,y,9,8,BRICK)
    for j in range(4):prop('out_wood_fence_broken',x-3.8+2.4*j,y+6.38,0,1.21)
machine(44,170,'UNPOSTED LETTER','If you are coming back, bring a new piece of chalk.','The marks on the lintel have caught up to me. She would be thirteen now.',note=1)
prop('fur_bed',41.4,170.5)
prop('home_stove',47,169.3)
prop('fur_dining_table',46,174)
supply(42,174,0);bulk('car_c',36,174,.36,.7)
fire(36,182.4);post(40,178,True,3)
room(60,125.6,9,7,BRICK,0)
board(60,129.36,'W','APPLE STORE','PRESS HOUSE   /   PRIVATE')
machine(60,124,'W / THE ORCHARD REEL','A girl sings eleven notes, a breath, then twelve. She is learning how to count.','A label in hand lettering reads LIO, AGE SIX. Take it to the ward.','reel','','POCKET THE REEL')
for i in range(4):
    for j in range(3):
        for x in (45+3*i,66+3*i):
            y=122+j*4
            prop(choice(['dead_tree_b','dead_tree_a','oak_b']),x,y,U(0,6),U(.7,1.05),hard=True,core=.13)
for x in [50,54,67,71]:
    prop('store_wooden_crate',x,137,.34,1.25)
    prop('out_wood_fence_broken',x,139)
rubble(70,141);post(56,131)
bulk('ind_hut',57,55,0,1.07)
mast(67,59,12);roof(54,64)
supply(53,64,0)
machine(54,63,'WEATHER BOOK','Wind out of the mine for six days. The mast is ringing in a dead calm.','The road into the pit is worse than the hill. Walk the rails instead.',note=2)
for j in range(3):
    for i in range(4):prop('ind_crate',100+2.1*i,103+3*j,.07,.95,hard=True)
roof(115,107,5,5)
machine(115,106,'BEE DIARY','Each hive faced the station the morning before the ash.','I turned the boxes at dusk. In the morning the bees had moved the doors.',note=1)
supply(116,108,1)
# North pit and salvage fields
bulk('mine_entrance',143,51,.15,1.51)
bulk('mine_headframe',157,49,0,1.98)
bulk('mine_lift',151,50,0,1.46)
roof(144,64,7,6);post(151,58,False)
machine(144,63,'DRY PIT / HAND SIGNALS','One knock for up. Two for down. Three for a live electric line.','They heard eleven and brought the cage up full of rain.',note=2)
supply(142,64,0);supply(146,65,1)
for x in (144,153,161):
    prop('mine_ore_cart',x,69,.37,1.05,hard=True);rubble(x,72)
bulk('ind_reservoir',204,35,0,1.25);mast(210,42,15)
for i in range(4):
    for j in range(3):
        prop(choice(['car_a','car_b','car_c']),144+7.3*i,243+8.7*j,U(-.57,.57),.85,hard=True)
roof(155,265,6,4);supply(154,265,1)
machine(155,264,'PARTS BOOK','Twenty running cars. Twenty missing horns.','A short horn blast means the ferry is leaving. Nobody here can bear to hear it.',note=2)
# South and middle. The reclaimed nursery, the waterworks and a salt bloom.
room(204,178,10,8,TIMBER,0)
for i in range(3):
    for j in range(3):prop('sapling',195+i*8,184+j*1.65,U(0,6),.64)
machine(204,176,'SEED BANK','Bean, runner. Pea, sugar. Apple, yellow. Names I write so they will stay put.','This spring I got a little red telephone out of the ground.',note=1)
prop('fur_bed',201,176);supply(206,180,0);fire(198,181)
room(245,225,10,9,RIBBED,3)
board(245,229.77,'S','LOW WATER','TIDE CLOCK   /   OUT OF ORDER')
machine(245,224,'LOW WATER / FLOAT CHART','The wet line on this wall sits a metre higher than the roof.','My watch loses eleven seconds every time I step inside.','floatlog','','COPY THE FLOAT CHART')
bulk('ind_reservoir',262,232)
bulk('ind_generator',254,220,.14,1.61)
prop('pwr_gate_valve',248,224,0,1.52)
post(251,232);supply(243,225.4,1)
bulk('ind_works',225,248,0,.66);roof(231,258)
supply(230,258,0);prop('pwr_duct_fan_unit',228,257)
for i in range(7):
    a=i*2*pi/7
    prop('cave_calcified_tree',300+8*cos(a),180+8*sin(a),a,1.18)
prop('cave_oldcity_pillar_broken',300,180,0,1.3)





