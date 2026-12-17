# Story and goals. Clues gate the next device, and only the first exchange choice is committed.
for key,title in [
 ('phone','01   Answer the Switchhouse phone in C11'),
 ('rail','02   Play the waybill at Chalk Siding, G9. Go north to Mile Zero, then east.'),
 ('carbon','03   Follow the west rail north to the Carbon Office in G6'),
 ('ward','04   Cross the tracks east to Mercy Ward in K6. Decode the register.'),
 ('line','05   North to Bell Crossing, then east to O3. Choose one circuit at the Exchange.'),
 ('boat','06   Follow the pipe frames south to the Night Ferry in O9. Board under the amber lights.'),
 ('song','Bring the orchard reel to the nurse beside the Mercy Ward entrance in K6'),
 ('tide','Show the float chart to Wick at the Night Ferry in O9')]:
    add(172,'OBJECTIVE_TEXT','acre_'+key,title)
event(60,252,'entry',[obj('phone'),setv('crew',3),setv('yardmen',2),setv('press',1),('ITEM','handgun',1),msg('Eleven seconds of ringing. The operators have all unplugged their phones.')])
for key,old,new,caption in [
 ('call','phone','rail','01   /   Leave by the east wall. At Mile Zero turn right for Chalk Siding.'),
 ('wax','rail','carbon','02   /   A girl counts train wheels under her breath. Follow the tracks north.'),
 ('copy','carbon','ward','03   /   The sheet is dry. Your hands are wet. Cross the rails and go east.'),
 ('pulse','ward','line','04   /   Eleven heartbeats on a dead line. North to the bells. East to the two masts.')]:
    x,y=nav[key]
    event(x,y,'read_'+key,[obj(old,2),obj(new),msg(caption),('CHECKPOINT',)],key)
# Charge each exchange terminal only when the register has been retrieved.
for key,sign,other,caption in [
    ('openline','free','hold','A   /   The line opens. Eleven names leave the district. Every warning bell stops.'),
    ('holdline','keep','open','B   /   The next warning sounds on time. The little girl begins counting again.')]:
    x,y=nav[key]
    event(x,y,'route_'+sign,[setv('ticket'),setv('result',1 if key=='openline' else 2),setv('enable_'+other,0),obj('line',2),obj('boat'),('SHAKE',.42),msg(caption),('CHECKPOINT',)],key,1,[('ticket','=',0)])
event(252,125,'arm_exchange',[setv('enable_open'),setv('enable_hold')],'pulse')
for i,caption in enumerate(['Eleven families wait on the bank. For the first time the girl finishes her song.','The ferry runs in warning time. Behind you a small voice starts over at one.']):
    event(348,210,'ending_'+str(i),[obj('boat',2),msg(caption),('LATER','depart',1,8)],'cross',1,[('result','=',i+1)])
event(348,210,'cast_off',[('COMPLETE',)],'depart')
event(60,124,'take_song',[obj('song'),msg('A pencilled name inside the lid. Ask Sera at Mercy Ward about Lio.')],'reel')
event(252,130,'song_home',[obj('song',2),setv('heard_song'),('ITEM','flashlight',1),msg('Sera pockets the reel. She hands you her inspection torch.')],'returned')
event(245,224,'take_chart',[obj('tide'),msg('Wick will want to see this. Look for him by the landing.')],'floatlog')
event(348,204,'chart_home',[obj('tide',2),setv('yardmen',3),msg('Wick radios a safe path back through the yard. The crew will stand down.')],'returned_chart')
for x,y,text in [(60,204,'MILE ZERO    /    East for freight. North for the orchard. West for the empty houses.'),
                 (252,60,'BELL CROSSING    /    The eleven callers share a single pair of wires. Look east.'),
                 (348,132,'RETURN LINE    /    The ferry lies south through the frames. Shelter under the red roof.')]:
    event(x,y,'arrive_'+str(at(x,y)[0]),[msg(text)])
# Camp and settlements
m=person(54.62,253.65,0,'mara',yaw=.82)
talk(m,'mara','MARA  /  LINE KEEPER','I took the receiver off the hook six winters ago. You heard it anyway. You had better answer.',
    ('Who is calling?','mara_why'),('Which way is the siding?','mara_road'),('How do I survive a front?','mara_ash'),('I have to go.',))
talk(m,'mara_why','MARA','The eleven on the tunnel shift. When they sealed it, a girl was counting the sleepers. She never gets past eleven.',
    ('Did you know her?','mara_lio'),('I will take the call.',))
talk(m,'mara_lio','MARA','Lio. The nurse took her in. A cylinder at the orchard has her singing before any of this happened.',
    ('Where is the orchard?','mara_fruit'),('Thank you.',))
talk(m,'mara_fruit','MARA','Straight north past Mile Zero. Look for the little brick press house. Sera works at Mercy Ward to the east.',('I will look.',))
talk(m,'mara_road','MARA','Go round the right of this building. Follow the telephone poles north to the petrol pumps. Turn east before the rails.',('Understood.',))
talk(m,'mara_ash','MARA','Red fascia, tin roof. Or get inside a proper room. A siren buys thirty-five seconds of walking. Nothing more.',('I will remember.',))
person(68,255,0,mode=1,side=5,yaw=pi)
person(52,258,4,mode=3,side=2,group='keepers',stance='crew',path=[(50,259),(52,263)])
m=person(161,211.25,5,'nel',yaw=pi)
talk(m,'nel','NEL  /  BRAKER','We checked the axles after the last run. All eight were cold. The whistle was still going.',('Where was it bound?','nel_run'),('How do I get north?','nel_path'),('Stay warm.',))
talk(m,'nel_run','NEL','Dry Pit. They pull the wire out of the gallery a foot at a time. Whatever you do, leave the lit lamps where they are.',('I hear you.',))
talk(m,'nel_path','NEL','Follow the left rail. Stay outside the freight sheds. The three stacks are just behind the office.',('Thanks.',))
m=person(254.3,130.9,0,'sera',yaw=1.9)
talk(m,'sera','SERA  /  WARD NURSE','The wires hum when she is frightened. I sit here so she can hear me turning pages.',
    ('I found Lio singing on a reel.','sera_song','returned=1','reel','returned'),('Tell me about the register.','sera_book'),('I will leave you to it.',))
talk(m,'sera_song','SERA','That was the last birthday we had a cake. Listen. There is a twelfth note. I had forgotten the twelfth.',('Keep it.',))
talk(m,'sera_book','SERA','The machine mistakes each heart for a clock. The exchange keeps winding them back to warn the rest of us. Cut A to end it. B keeps the warning.',('I understand.',))
m=person(350.6,206.9,6,'wick',yaw=-2.9)
talk(m,'wick','WICK  /  BOATMAN','A crossing costs a decision. Did you make one?',('I brought a chart from Low Water.','wick_chart','returned_chart=1','floatlog','returned_chart'),('What if I cut the public circuit?','wick_open'),('Where do I board?','wick_boat'),('Later.',))
talk(m,'wick_chart','WICK','A dry shelf under the pumping station. We could walk it at low tide. I will tell the yard to leave you be.',('Thank you.',))
talk(m,'wick_open','WICK','Someone will have to watch the sky again. I can live with that. Not everybody here agrees.',('Fair enough.',))
talk(m,'wick_boat','WICK','Under the amber lamps on the shore. Put your hand on the reader and do not take it off until you hear the horn.',('See you aboard.',))
m=person(244,55.8,4,'bellman',yaw=.4)
talk(m,'bellman','TAVI  /  BELL TENDER','A lets the callers finish. B keeps the warning. The old exchange used to give us a third option.',('What was it?','bell_old'),('I know enough.',))
talk(m,'bell_old','TAVI','Send somebody down there. My father wore out two pairs of boots walking the fence looking for a way in.',('I am sorry.',))



