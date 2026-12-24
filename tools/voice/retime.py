"""The new words into every map, and each scene stretched to fit the takes. A scene with bodies in it keeps its clock."""
import glob,json,os,re
FILES=sorted(glob.glob('src/assets/campaigns/maps/*.rmc'))+['src/assets/campaigns/RawMetal-Ashfall-Exclusion-Zone.txt','src/assets/campaigns/ashfall-silent-acre.rmc']+sorted(glob.glob('custom maps/*.rmc'))
FIXED={'rf_admin_scene','md_imaging_exec','medd_porter','rg_trade','et_desert_scene','cona_qw_q2','dr_lab_exec','dr_inv_scene','dr_fin','md_screen_clock','receiving_worker_encounter_ms','ere_decon_ms','mnt_aid_last','medw_dark_clock'}
NEW={'013':[('WORKER: GET BACK!','rcv_worker_1','-23.8',None),('WORKER: NO! GET OFF ME!','rcv_worker_2','-23.8','1'),('WORKER: SOMEBODY...','rcv_worker_3','-23.8','1')],
 '056':[("YOU'RE NOT CLEANUP.",'aid_last_1',None,None),('THEY CAME AT FOUR.','aid_last_2',None,'.9'),('MARSH WENT FOR','aid_last_3',None,'.9'),('OPERATIONS IS THE WAY','aid_last_4',None,'.9')],
 '065':[('RADIO: DECON ONE','decon_radio_1',None,None),('RADIO: COPY. LET HIM','decon_radio_2',None,None),("RADIO: HE'S NOT ON",'decon_radio_3',None,None)]}
def run(S):
    pr={p['id']:p['seconds'] for p in json.load(open('source-assets/cleanup-voices/provenance.json'))['clips']}
    sec={e['line']:pr[e['id']] for e in json.load(open('source-assets/cleanup-voices/catalog.json',encoding='utf8'))['clips'] if e.get('line')}
    used=set()
    for f in FILES:
        raw=open(f,'rb').read();nl='\r\n' if b'\r\n' in raw else '\n';L=raw.decode('utf8').replace('\r\n','\n').split('\n');before=list(L);n=os.path.basename(f)[:3]
        R=[l.split('|') for l in L]
        def words(old,key):
            t=S[key];used.add(key);body=old.split(': ',1)[-1]
            t=t.upper() if body.upper()==body else t
            pre=old.split(': ',1)[0]+': ' if ': ' in old and re.fullmatch(r"[A-Z0-9 .()'/-]+",old.split(': ',1)[0]) and len(old.split(': ',1)[0])<34 else ''
            return pre+t
        for r in R:
            if n in NEW and r[0]=='SEQUENCE_CUE':
                for start,key,z,gain in NEW[n]:
                    if len(r)>9 and r[9].startswith(start) or len(r)>11 and r[11]==key:
                        while len(r)<12:r.append('')
                        if z and not r[10]:r[10]=z
                        if gain and r[4]!='26':r[4]='26'
                        if gain:r[7]=gain
                        r[11]=key;who='WORKER: ' if n=='013' else 'RADIO: ' if n=='065' else ''
                        r[9]=who+S[key].upper();used.add(key)
            elif r[0]=='SEQUENCE_CUE' and len(r)>11 and r[11] in S:r[9]=words(r[9],r[11])
            elif r[0]=='DIALOGUE':
                k=r[5] or r[2]
                if k in S:used.add(k);r[4]=S[k].upper() if r[4].upper()==r[4] else S[k]
            elif r[0]=='SCRIPT_ACTION' and 'MESSAGE' in r:
                k=[x[6:] for x in r if x.startswith('voice=')]
                if k and k[0] in S:i=r.index('MESSAGE')+1;r[i]=words(r[i],k[0])
            if n=='104':
                for i,x in enumerate(r):
                    if x=='Who was Hale?':r[i]='Who was Fenn?'
                    elif x.startswith('HALE: '):r[i]='FENN: '+x[6:]
        # Time: every spoken cue waits for the one before it.
        for t in [r for r in R if r[0]=='TIMED_SEQUENCE']:
            cues=sorted((r for r in R if r[0]=='SEQUENCE_CUE' and r[2]==t[2]),key=lambda r:int(r[3]));v=[c for c in cues if len(c)>11 and c[11] in sec]
            if not v:continue
            end=0
            for i,c in enumerate(cues):
                at=int(c[3]);talks=c in v
                if talks and at<end+280 and end:
                    if t[2] in FIXED:print('  tight',n,t[2],c[11],'needs',end+280-at,'ms')
                    else:
                        d=(end+280-at+49)//50*50;who=[x for x in cues[i:]]
                        # a click that belongs to the line comes with it
                        for x in cues[:i][::-1]:
                            if x in v or at-int(x[3])>450:break
                            who.append(x)
                        for x in who:x[3]=str(int(x[3])+d)
                        if int(t[11])>=at:t[11]=str(int(t[11])+d)
                        t[10]=str(int(t[10])+d);at+=d
                if talks:end=at+int(sec[c[11]]*1000)
                elif len(c)>9 and c[9] and not talks:end=max(end,at)
            if end+500>int(t[10]):
                if t[2] in FIXED:print('  runs over',n,t[2],end,'of',t[10])
                else:
                    if t[11]==t[10] or int(t[11])>=int(t[10])-1200:t[11]=str(end+400)
                    t[10]=str(end+700)
        out=['|'.join(r) for r in R]
        if out!=before:
            open(f,'wb').write(nl.join(out).encode('utf8'));print(os.path.basename(f),sum(a!=b for a,b in zip(out,before)),'records')
    print('never said in a map:',[k for k in S if k not in used and not k.startswith('held_')])
