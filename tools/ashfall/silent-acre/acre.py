"""Ashfall / The Silent Acre. Rebuild locally with python -B acre.py.
World metres. North is -Y. All map geometry and story authored here; no original map records imported.
"""
import json, math, random, collections
from pathlib import Path
import grid
from grid import City, g, STEEL, RUST, CONCRETE, GRATE, DARK, BRICK, TIMBER, HAZARD, COPPER, PALE, GLOW, TILE, FORM, BOARD, CAST, WEATHER, STAIN, RIBBED, RUSTED, ASPHALT, FLOORTILE, MESH, YELLOW
from math import pi, sin, cos
CARMINE=200
W,H=17,12
grid.N=W
c=City()
cat=json.load(open('cat.json'))
rng=random.Random(55408)
choice=rng.choice
U=rng.uniform
box=c.box
caps=[]
pads=[]
ground=[]
lakes=[]
kept=[]
solid=[]
towns={}
actors=collections.Counter()
plots=[]
nav={}
def line(*args):
    return '|'.join(g(x) if type(x)==float else str(x) for x in args)
def add(m,k,*a):
    c.rec[m].append(line(k,m,*a))
def at(x,y):return c.at(x,y)
def loc(x,y,k,*arg):
    m,a,b=at(x,y);add(m,k,a,b,*arg)
def cells(x,y,X,Y):
    for j in range(max(0,int(y//24)),min(H,math.ceil(Y/24))):
        for i in range(max(0,int(x//24)),min(W,math.ceil(X/24))):
            yield j*W+i,max(0,x-24*i),max(0,y-24*j),min(24,X-24*i),min(24,Y-24*j)
def paint(x,y,X,Y,k,e=1):ground.append(line('GROUND',x,y,X,Y,k,e))
def flat(x,y,X,Y,z=4,b=6):pads.append(line('TERRAIN_FLAT',x,y,X,Y,z,b))
def reserve(x,y,w,h):kept.append((x-w,y-h,x+w,y+h))
def tile(x,y,w,h,k=4,z=4):
    flat(x-w,y-h,x+w,y+h,z,6)
    paint(x-w+.7,y-h+.7,x+w-.7,y+h-.7,k,2)
    reserve(x,y,w-.6,h-.6)
def prop(k,x,y,ang=0,s=1,z=0,hard=False,core=.87,**kw):
    v=cat[k]
    w,d,h=[v[id]*s for id in ('width','depth','height')]
    m,l,t=at(x,y)
    add(m,'FIXTURE',v['slot'],l,t,z,w,d,h,ang,int(hard),core,1,*[f'{a}={b}' for a,b in kw.items()])
    if hard:
        a=(abs(cos(ang))*w+abs(sin(ang))*d)*core/2
        b=(abs(sin(ang))*w+abs(cos(ang))*d)*core/2
        solid.append((x-a,y-b,x+a,y+b))
        for i,*rest in cells(x-a,y-b,x+a,y+b):
            if i!=m:add(i,'FIXTURE',v['slot'],x-i%W*24,y-i//W*24,z,w,d,h,ang,1,core,0)
def bulk(k,x,y,a=0,s=1):
    prop(k,x,y,a,s,hard=True,core=.92)
def shelter(x,y,a,b,h=3.7):
    for m,l,t,r,u in cells(x-a,y-b,x+a,y+b):
        add(m,'SHELTER',l,t,r,u,-1,h)
def shine(x,y,z=2.5,p=1.6,r=9,temp=2800,lure=False):
    loc(x,y,'LIGHT',z,2,0,p,r,temp,.07,*(['lure=1'] if lure else []))
def post(x,y,hot=True,h=4):
    box(x-.065,y-.065,x+.065,y+.065,0,h,DARK)
    box(x-.15,y-.15,x+.15,y+.15,0,.48,CONCRETE)
    box(x-.31,y-.31,x+.31,y+.31,h-.1,h+.04,RUST,0)
    prop('bld_lamp_cage',x,y,0,1,h-.54,emissive=4,tint='1,.52,.21' if hot else '.33,.82,1')
    shine(x,y,h-.55,1.55,10,2300 if hot else 6700)
def smoke(x,y,z=.22,count=8):
    loc(x,y,'EMITTER',z,.25,.1,2.1,.33,.17,.54,count)
def fire(x,y):
    prop('out_campfire',x,y)
    hazard(x,y,.47,4,5,1)
    smoke(x,y);shine(x,y,.86,2.7,9,1800)
def hazard(x,y,r,k=7,n=12,h=2):
    for m,l,t,b,d in cells(x-r,y-r,x+r,y+r):add(m,'HAZARD',k,l,t,b,d,-.2,h,n)
def supply(x,y,k=0):
    m,a,b=at(x,y);add(m,'PICKUP',k,a,b)
def tag(x,y,z,title,sub='',a=0,w=3,h=.8,col=15449706):
    loc(x,y,'SIGN',z,w,h,a,title,sub,col)
def station(x,y,title,sub='',a=0,w=3):
    for i in (-1,1):
        px=x+i*(w*.42)*cos(a);py=y+i*(w*.42)*sin(a)
        box(px-.06,py-.06,px+.06,py+.06,0,2.18,RUST)
    tag(x,y,1.8,title,sub,a,w)
def machine(x,y,title,a,b,state='',need='',prompt='',angle=.001,note=0):
    loc(x,y,'TERMINAL',0,0,title,a,b,state,0,need,angle,note,0,-1,*(['prompt='+prompt] if prompt else []))
    if state:nav[state]=(x,y)
def event(x,y,name,actions,req='',val=1,more=(),region=(0,0,24,24)):
    m=at(x,y)[0]
    add(m,'SCRIPT_EVENT',name,*region,-100,100,req,val,0)
    for k,op,v in more:add(m,'SCRIPT_REQUIRE',name,k,op,v)
    for item in actions:add(m,'SCRIPT_ACTION',name,*item)
def msg(text):return ('MESSAGE',text,6)
def obj(s,v=1):return ('OBJECTIVE','acre_'+s,v)
def setv(k,n=1):return ('STATE',k,n)
def person(x,y,skin=0,node='',mode=1,side=2,yaw=1.57,group='',path=(),stance=''):
    m,a,b=at(x,y);i=actors[m];actors[m]+=1
    clock='watch_'+str(m)
    if not i:add(m,'TIMED_SEQUENCE',clock,clock+'_end',0,0,24,24,-100,100,60000,60000,0,0,0,0,1,1)
    add(m,'ACTOR',clock,skin,1.6,0,0,i)
    add(m,'ACTOR_AI',i,mode,'',1.28,2,6)
    add(m,'ACTOR_FACTION',i,side,group)
    if mode==3:
        add(m,'ACTOR_GUARD',i,15,.35,700,5000,group+'_alert')
        for tx,ty in [(x,y),*path]:
            j,l,t=at(tx,ty);assert j==m;add(m,'ACTOR_PATROL',i,l,t,0,2400)
        add(m,'ACTOR_WEAPON',i,1,820,1300,12,5)
        add(m,'ACTOR_TACTICS',i,0,1);add(m,'ACTOR_ROLE',i,1)
        add(m,'ACTOR_HEALTH',i,80,group+'_hit'+str(i),group+'_lost'+str(i))
        if stance:add(m,'ACTOR_STANCE',i,stance)
    if node:add(m,'ACTOR_TALK',i,node)
    for k in (0,1):add(m,'ACTOR_KEY',i,k*60000,a,b,0,yaw,0,k)
    return m
def talk(m,node,name,text,*choices):
    add(m,'DIALOGUE',node,name,text,'')
    for tup in choices:
        a,b,d,e,f=(list(tup)+['']*5)[:5]
        add(m,'DIALOGUE_REPLY',node,a,b,e,1,f,d,'')
def beast(x,y,k=0,wake='',size=1,hp=55):
    m,a,b=at(x,y);add(m,'CREATURE',k,a,b,0,size,hp,wake)
def finish():
    head=['META_LEVEL_ID: 1','META_LEVEL_NAME: ASHFALL - THE SILENT ACRE','META_DEFAULT_TARGET: CUSTOM','META_CAMPAIGN_NAME: ASHFALL - THE SILENT ACRE','META_EDITOR_PROJECT: ASHFALL - THE SILENT ACRE','META_EDITOR_PLAN_AREA: Silent Acre','','--- CUSTOM_CAMPAIGN_DATA_START ---','FORMAT|2','CAMPAIGN|ASHFALL - THE SILENT ACRE|172','TERRAIN|96741|4|6.4|36|0.47','STORM|315000|35000|38000|3|0.18',*pads,*ground,'HORIZON|205|6|18|121,122,148,149,150,151,118,119']
    for m in range(W*H):
        i,j=m%W,m//W
        name=towns.get(m,'SALT COUNTRY')
        x,y,yaw=(12,19,-pi/2) if m==172 else (12,12,0)
        head.append(line('MAP',m,name+' '+chr(65+i)+str(j+1),i*24,j*24,x,y,0,1,2.8,.297,'storm_front',int(j>0),int(j<H-1),int(i>0),int(i<W-1),0,-1,0,0,yaw,0,0,.35,.385,.367,.0115,.39,135,'sun_turn=315','sun_height=16','sun_strength=.67','sun_colour=#F5DCBE','clouds=1','wildlife=1','music=.28'))
        head.append(line('LAYER',m,0,'Loam',0,0))
        head.extend(line('ROW',m,0,r,'.'*24) for r in range(24))
        if m in towns:add(m,'ZONE',0,0,24,24,name)
    body=sum(c.rec[:W*H],[])
    assert not any(c.rec[W*H:])
    txt='\n'.join(head+body+['--- CUSTOM_CAMPAIGN_DATA_END ---',''])
    Path('acre.rmc').write_text(txt,encoding='ascii')
    print(len(txt),collections.Counter(r.split('|')[0] for r in body),len(pads),len(ground))
    Path('stations.json').write_text(json.dumps(nav))
for part in ('land','places','life','story','wild','fabric'):
    if Path(part+'.py').exists():exec(compile(Path(part+'.py').read_text(),part+'.py','exec'))
finish()






