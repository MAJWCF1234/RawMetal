"""One page with every line as the game plays it, plus three reels for a phone."""
import json,base64,os,re,subprocess,html,sys
H=os.path.dirname(os.path.abspath(__file__));sys.path.insert(0,H);os.chdir(os.path.join(H,'..','..'))
import wire
P='.build/npc-voice-masters/processed/';cat=json.load(open('source-assets/cleanup-voices/catalog.json',encoding='utf8'))['clips'];by={e['line']:e for e in cat if e.get('line') and not e['line'].startswith('held_')}
subprocess.run([sys.executable,'.build/voicedump.py'],stdout=open('.build/voicedump.txt','w',encoding='utf8'),env={**os.environ,'PYTHONUTF8':'1'})
groups=[];cur=None;used=set()
def clean(t):return wire.caption(t)
def direct(t):return ', '.join(re.findall(r'\[([^\]]*)\]',t))
def add(g,e,who):
    if e['id'] in used:return
    used.add(e['id']);g[1].append([e['id'],who,clean(e['text']),direct(e['text'])])
title={}
for l in open('.build/voicedump.txt',encoding='utf8'):
    l=l.rstrip('\n')
    if l.startswith('### '):
        n=l[4:].replace('.rmc','').replace('.txt','');cur=[n.replace('RawMetal-Ashfall-Exclusion-Zone','THE OLD EXCLUSION ZONE'),[]];groups.append(cur);continue
    m=re.match(r"  \S+ \d+ms \[(\w+)\] (?:([^:]{2,34}): )?",l)
    if m and m[1] in by:add(cur,by[m[1]],(m[2] or ('Survivor' if m[1].startswith('aid') else 'Public address')).title())
    m=re.match(r"D (\S+) <([^>]*)>",l)
    if m:
        k='dr_lab_okafor' if m[1]=='.bed' else m[1]
        if k in by:add(cur,by[k],m[2].title())
d4=['D4, the rest',[]]
for k,e in by.items():
    if e['id'] not in used:add(d4,e,'D4' if k.startswith('d4') else k)
groups=[g for g in groups if g[1]];
if d4[1]:groups.append(d4)
held={1:'Assault',2:'Engineer',3:'Sharpshooter',4:'Heavy',5:'Medic',6:'Rusher'}
for r,n in held.items():
    g=['Caught in a locker: '+n,[]];groups.append(g)
    for e in cat:
        if e['role']==r and e.get('line','').startswith('held_'):add(g,e,n)
names={'assault':'Combat: Assault','sharpshooter':'Combat: Sharpshooter','rusher':'Combat: Rusher','heavy':'Combat: Heavy','engineer':'Combat: Engineer','medic':'Combat: Medic','witness':'Combat: the survivor you escort','zone-military':'Zone: soldiers','zone-bandit':'Zone: bandits','zone-guide':'Zone: the guide','zone-r':'Zone: truces and betrayals','staff':'Staff: pain and death'}
for p,n in names.items():
    g=[n,[]];groups.append(g)
    for e in cat:
        if e['id'].startswith(p) and not e.get('line'):add(g,e,e['cue'])
groups=[g for g in groups if g[1]]
print(len(used),'of',len(cat),'in',len(groups),'groups')
D=[{'t':g[0],'l':[dict(i=a,w=b,s=c,d=d,a=base64.b64encode(open(P+a+'.mp3','rb').read()).decode()) for a,b,c,d in g[1]]} for g in groups]
page='''<!doctype html><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1"><title>DepthWorks voice review</title><style>
body{background:#0c1213;color:#dfe7e2;font:16px/1.45 system-ui;margin:0}header{position:sticky;top:0;background:#0c1213f2;border-bottom:1px solid #2b3a38;padding:12px 16px;z-index:2}main{max-width:900px;margin:auto;padding:0 16px 80px}
h1{font-size:18px;margin:0 0 6px}h2{font-size:16px;margin:28px 0 8px;color:#ffad39}button{background:#1b2726;color:#dfe7e2;border:1px solid #37504c;border-radius:6px;padding:7px 11px;font:inherit;cursor:pointer}button:hover{background:#263634}
.r{display:grid;grid-template-columns:44px 1fr auto;gap:10px;align-items:center;padding:8px 0;border-top:1px solid #1d2928}.r.on{background:#14211f}.w{color:#8fb3a8;font-size:13px}.d{color:#768a85;font-size:12px}.v button{padding:5px 8px;font-size:13px}.v .sel{background:#ffad39;color:#111}select{background:#1b2726;color:inherit;border:1px solid #37504c;padding:7px;border-radius:6px;max-width:100%;font:inherit}
@media(max-width:560px){.r{grid-template-columns:44px 1fr}.v{grid-column:2}}</style>
<header><h1>DepthWorks voices: <span id=n></span></h1><select id=go aria-label="Jump to scene"></select> <button id=stop>Stop</button> <button id=copy>Copy my notes</button> <span id=c class=d></span></header><main id=m></main><script>
const D=__D__;let au=new Audio(),q=[],V={};try{V=JSON.parse(localStorage.v||'{}')}catch(e){}
const m=document.getElementById('m'),go=document.getElementById('go');let n=0;const row={};
function play(l){document.querySelectorAll('.on').forEach(x=>x.classList.remove('on'));row[l.i].classList.add('on');au.src='data:audio/mpeg;base64,'+l.a;au.play()}
au.onended=()=>setTimeout(()=>{if(q.length){const l=q.shift();play(l);row[l.i].scrollIntoView({block:'center',behavior:'smooth'})}},350);
function count(){const k=Object.values(V);document.getElementById('c').textContent=k.length+' marked: '+['yay','eh','bleh'].map(x=>k.filter(y=>y==x).length+' '+x).join(', ')}
D.forEach((g,i)=>{const h=document.createElement('h2');h.id='g'+i;h.textContent=g.t+' ';const b=document.createElement('button');b.textContent='Play all';b.onclick=()=>{q=g.l.slice(1);play(g.l[0])};h.append(b);m.append(h);go.add(new Option(g.t,i));
g.l.forEach(l=>{n++;const r=document.createElement('div');r.className='r';row[l.i]=r;const p=document.createElement('button');p.textContent='\\u25b6';p.setAttribute('aria-label','Play');p.onclick=()=>{q=[];play(l)};
const t=document.createElement('div');for(const[c,x]of[['w',l.w],['',l.s],['d',l.d]]){const e=document.createElement('div');e.className=c;e.textContent=x;t.append(e)}const v=document.createElement('div');v.className='v';
['yay','eh','bleh'].forEach(k=>{const b=document.createElement('button');b.textContent=k;if(V[l.i]==k)b.className='sel';b.onclick=()=>{const off=V[l.i]==k;[...v.children].forEach(x=>x.className='');if(off)delete V[l.i];else{V[l.i]=k;b.className='sel'}try{localStorage.v=JSON.stringify(V)}catch(e){}count()};v.append(b)});r.append(p,t,v);m.append(r)})});
document.getElementById('n').textContent=n+' lines';go.onchange=()=>document.getElementById('g'+go.value).scrollIntoView();document.getElementById('stop').onclick=()=>{q=[];au.pause()};
document.getElementById('copy').onclick=()=>{const t=['yay','eh','bleh'].map(k=>k+': '+Object.keys(V).filter(i=>V[i]==k).join(', ')).join('\\n');navigator.clipboard.writeText(t).then(()=>document.getElementById('c').textContent='Copied. Paste it in the chat.',()=>prompt('Copy this:',t))};count()</script>'''
os.makedirs('.build/voice26/review',exist_ok=True)
open('.build/voice26/review/DepthWorks voices.html','w',encoding='utf8').write(page.replace('__D__',json.dumps(D).replace('</','<\\/')))
def reel(name,gs):
    gap=b'\0'*22050;out=[]
    for g in gs:
        for a in g[1]:out+=[subprocess.run(['ffmpeg','-v','error','-i',P+a[0]+'.mp3','-f','s16le','-ac','1','-ar','22050','-'],capture_output=True,check=True).stdout,gap]
        out.append(gap*2)
    subprocess.run(['ffmpeg','-v','error','-y','-f','s16le','-ar','22050','-ac','1','-i','-','-c:a','libmp3lame','-q:a','5','.build/voice26/review/'+name],input=b''.join(out),check=True)
S=[g for g in groups if not re.match('Combat|Zone|Staff|Caught|D4|1[89]\\d ENG',g[0])]
reel('1 Story scenes.mp3',S);reel('2 D4.mp3',[g for g in groups if re.match('D4|1[89]\\d ENG',g[0])]);reel('3 Combat and lockers.mp3',[g for g in groups if re.match('Combat|Caught',g[0])])
