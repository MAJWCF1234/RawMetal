"""Printable map rendered from the exported positions. No external assets."""
import json,math
from pathlib import Path
from html import escape
rows=[r.split('|') for r in Path('acre.rmc').read_text().splitlines() if '|' in r]
svg=['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1620 1200" width="1620" height="1200" font-family="Arial" fill="#202921">','<title>Silent Acre / Night service district map</title>']
ink='#26332e';paper='#e7dfc4';red='#9c4326';amber='#f4bb56';lake='#769997'
def rect(x,y,w,h,color,more=''):
    svg.append(f'<rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{h:.1f}" fill="{color}" {more}/>')
def path(s,col,w,more=''):
    svg.append(f'<path d="{s}" stroke="{col}" stroke-width="{w}" fill="none" {more}/>')
def txt(x,y,s,size,col=ink,bold=0,anchor='start',more=''):
    svg.append(f'<text x="{x}" y="{y}" font-size="{size}" fill="{col}" font-weight="{700 if bold else 400}" text-anchor="{anchor}" {more}>{escape(s)}</text>')
def circ(x,y,r,c,more=''):
    svg.append(f'<circle cx="{x:.2f}" cy="{y:.2f}" r="{r}" fill="{c}" {more}/>')
rect(0,0,1620,1200,paper);rect(0,0,1620,143,ink)
txt(55,45,'ASHFALL    /    TELEPHONE DISTRICT  07',19,amber,1,more='letter-spacing="3"')
txt(52,112,'THE SILENT ACRE',62,paper,1)
txt(1562,57,'NIGHT SERVICE   /   FIELD SHEET',22,paper,1,'end')
txt(1562,101,'One grid square = 24 m     /     408 m x 288 m',21,paper,0,'end')
# Map origin and square grid
ox=72;oy=207;S=3
def xy(x,y):return ox+S*x,oy+S*y
def point(x,y):return '%g,%g'%xy(x,y)
def world(m,x,y):return int(m)%17*24+float(x),int(m)//17*24+float(y)
rect(ox,oy,1224,864,'#d8d0ad')
for a in rows:
    if a[0]=='GROUND' and a[5]=='5':
        x,y=xy(float(a[1]),float(a[2]));rect(x,y,72,72,'#b2ba98')
for a in rows:
    if a[0]=='FIXTURE' and int(a[2]) in (73,74,117,118,119,121,122,148,149,150,151):
        x,y=xy(*world(a[1],a[3],a[4]))
        circ(x,y,3.2,'#667453','opacity=".28"')
    if a[0]=='WATER':
        x,y=xy(*world(a[1],a[2],a[3]));rect(x,y,3*(float(a[4])-float(a[2]))+.5,3*(float(a[5])-float(a[3]))+.5,lake)
for i in range(18):
    x=ox+72*i;path(f'M{x},207v864','#8e9277',.75)
    if i<17:txt(x+36,191,chr(65+i),18,ink,1,'middle')
for i in range(13):
    y=oy+72*i;path(f'M72,{y}h1224','#8e9277',.75)
    if i<12:txt(45,y+42,str(i+1),18,ink,1,'middle')
for a in rows:
    if a[0]=='GROUND' and a[5] in ('4','6') and float(a[6])==.8:
        x,y,X,Y=map(float,a[1:5]);A,B=xy(x,y)
        rect(A,B,(X-x)*3,(Y-y)*3,'#b3a47d')
for x in (168.15,175.65):
    path('M'+point(x,24)+'v735',ink,4)
    path('M'+point(x,24)+'v735',ink,10,'stroke-dasharray="2 9"')
for a in rows:
    if a[0]=='HAZARD' and a[2]=='7':
        x,y=xy(*world(a[1],a[3],a[4]));circ(x,y,4,red)
    if a[0]=='SHELTER':
        x,y=xy(*world(a[1],(float(a[2])+float(a[4]))*.5,(float(a[3])+float(a[5]))*.5))
        rect(x-6,y-6,12,12,ink);path(f'M{x-4},{y+1}l4,-4 4,4',paper,1.8)
path('M'+' L'.join(point(x,y) for x,y in [(60,243),(66,252),(66,236),(60,232),(60,204),(156,204),(156,195),(156,204),(162,204),(162,186),(156,182),(156,132),(149.5,132),(149.5,123),(149.5,132),(252,132),(252,123),(252,132),(262,132),(262,113),(252,110),(252,60),(348,60),(348,52),(348,211)]),red,4,'stroke-dasharray="10 5"')
def label(x,y,s,side='middle'):
    u,v=xy(x,y)
    txt(u,v,s,16,paper,1,side,'stroke="#e7dfc4" stroke-width="4" stroke-linejoin="round"')
    txt(u,v,s,16,ink,1,side)
for x,y,k in [(60,51,'Salt Hill'),(146,42,'Dry Pit'),(204,21,'Wind Gap'),(246,40,'Bell Crossing'),(302,94,'Sink Lake'),(59,194,'Mile Zero'),(35,172,'Mile Houses'),(106,111,'Bee Farm'),(105,168,'Willow Cut'),(60,115,'Orchard'),(201,173,'Nursery'),(300,170,'The Bleach'),(349,145,'Return Line'),(147,275,'Bone Yard'),(245,240,'Low Water'),(224,266,'Outfall')]:label(x,y,k)
for i,(x,y,k) in enumerate([(60,243.35,'Switchhouse'),(156,195.35,'Chalk Siding'),(149.5,123.4,'Carbon Office'),(252,123.35,'Mercy Ward'),(348,52,'Exchange'),(348,210.8,'Night Ferry')]):
    u,v=xy(x,y)
    circ(u,v,17,red,'stroke="#f5ecd0" stroke-width="3"');txt(u,v+6,str(i+1),18,'#ffffff',1,'middle')
    label(x-8 if i in (1,2) else x+8,y+2,k,'end' if i in (1,2) else 'start')
for x,y in [(60,124),(245,224)]:
    u,v=xy(x,y);circ(u,v,10,amber,'stroke="#26332e" stroke-width="3"')
rect(ox,oy,1224,864,'none','stroke="#26332e" stroke-width="3"')
rect(1325,207,248,864,ink)
txt(1346,248,'CALL ROUTE',20,amber,1)
for i,(k,j) in enumerate([('C11','Switchhouse'),('G9','Chalk Siding'),('G6','Carbon Office'),('K6','Mercy Ward'),('O3','Exchange'),('O9','Night Ferry')]):
    txt(1346,291+i*40,k,17,amber,1);txt(1397,291+i*40,j,18,paper,1)
path('M1346,525h205','#7e8a78',1)
txt(1346,562,'FIELD KEY',20,amber,1)
for i,k in enumerate(['Storm cover','Side errand','Fold scar','Standing water','Call route']):
    y=603+i*43
    if i==0:path(f'M1348,{y}l9,-9 9,9',paper,3)
    if i==1:circ(1357,y-5,7,amber)
    if i==2:
        for j in [-1,0,1]:circ(1357+j*8,y-5+(j%2)*4,3.2,'#dc714e')
    if i==3:rect(1345,y-11,24,13,lake)
    if i==4:path(f'M1345,{y-5}h27','#dc714e',4,'stroke-dasharray="7 4"')
    txt(1387,y,k,18,paper)
path('M1346,817h205','#7e8a78',1)
for i,k in enumerate(['When the siren','sounds, get under','a marked roof.','You have 35 seconds.']):txt(1346,855+26*i,k,18,paper)
txt(1448,1006,'N',20,amber,1,'middle')
path('M1448,1051v-32m-12,14 12,-14 12,14',amber,3)
txt(73,1128,'STORM SHELTERS     /     Press houses, staffed rooms and red-roofed stops',19,ink,1)
txt(73,1161,'Keep west of the rails when travelling from Chalk Siding to the Carbon Office. Cross both tracks to reach Mercy Ward.',18)
path('M1148,1120h144m-144,-8v16m72,-16v16m72,-16v16',ink,3)
txt(1148,1156,'0',16);txt(1220,1156,'24',16,ink,0,'middle');txt(1292,1156,'48 m',16,ink,0,'end')
svg.append('</svg>')
Path('Field map.svg').write_text('\n'.join(svg),encoding='utf-8')


