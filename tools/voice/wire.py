"""wire.py [catalog] [maps]: the chosen takes into the catalog; their words and times into the maps."""
import json,re,sys,glob,os
H=os.path.dirname(os.path.abspath(__file__));sys.path.insert(0,H);os.chdir(os.path.join(H,'..','..'))
from collections import defaultdict
import record
CAT='source-assets/cleanup-voices/catalog.json'
def caption(t):return record.say(t).replace('Lab Four','Lab 4').replace('Zone Three','Zone 3')
rows=defaultdict(list)
J={j['id']:j for j in record.jobs}
def rescore(r):
    if r['said']:
        import difflib;w,g=record.words(record.say(r['text'])),record.words(r['said']);r['miss']=sum(max(b-a,d-c) for o,a,b,c,d in difflib.SequenceMatcher(None,w,g,autojunk=False).get_opcodes() if o!='equal')
    return r
for r in map(json.loads,open(record.OUT,encoding='utf8')):rows[(r['id'],r['text'])].append(rescore(r))
def best(j):
    c=rows.get((j['id'],j['text']),[])
    def cost(r):
        slow=max(0,r['sec']-(1.6+r['n']*.52)) if not record.cry(j) else 0
        return r['miss']*10+(max(0,r['sec']-j['limit'])*8 if j['limit'] else 0)+slow*2-min(r['pitch'],16)*.12-min(r['level'],7)*.1
    return min(c,key=cost) if c else None
pick={j['id']:best(j) for j in record.jobs}
def bad():
    for j in record.jobs:
        r=pick[j['id']]
        if not r:yield j,'no take'
        elif r['miss']:yield j,'miss %d: %s'%(r['miss'],r['said'])
        elif j['limit'] and r['sec']>j['limit']:yield j,'%.1f s over %.1f'%(r['sec'],j['limit'])
        elif r['sec']>1.9+r['n']*.62 and not record.cry(j):yield j,'slow %.1f s for %d words'%(r['sec'],r['n'])
        elif r['sec']>5.5 and record.cry(j):yield j,'long cry %.1f'%r['sec']
def curses():
    """D4's second voice comes in on the first word after [sinister]: ask the transcriber when that is said."""
    import uuid
    P='.build/voice26/curse.json';K=json.load(open(P)) if os.path.exists(P) else {};out={}
    for j in record.jobs:
        if j['role']!=14 or '[sinister]' not in j['text']:continue
        r=pick[j['id']];k='%s|%s|%s|%s'%(j['id'],j['text'],r['seed'],r['stab'])
        if k not in K:
            record.K=record.K or record.key()
            ident={'voice_id':j['voice'],'text':j['text'],'model_id':'eleven_v4','voice_settings':{'stability':r['stab'],'similarity_boost':.75},'seed':r['seed']}
            a=(record.M/(record.hashlib.sha256(json.dumps(ident,sort_keys=True).encode()).hexdigest()+'.mp3')).read_bytes();b=uuid.uuid4().hex;body=b''
            for n,v in(('model_id','scribe_v1'),('language_code','eng'),('timestamps_granularity','word')):body+=('--%s\r\nContent-Disposition: form-data; name="%s"\r\n\r\n%s\r\n'%(b,n,v)).encode()
            body+=('--%s\r\nContent-Disposition: form-data; name="file"; filename="a.mp3"\r\nContent-Type: audio/mpeg\r\n\r\n'%b).encode()+a+('\r\n--%s--\r\n'%b).encode()
            d=json.loads(record.post('https://api.elevenlabs.io/v1/speech-to-text',body,'multipart/form-data; boundary='+b))
            w=[x for x in d['words'] if x.get('type','word')=='word'];at=len(record.say(j['text'].split('[sinister]')[0]).split());K[k]=round(max(0,w[min(at,len(w)-1)]['start']-.05),2)
            json.dump(K,open(P,'w'),indent=1)
        out[j['id']]=K[k]
    return out
def spoken():
    """What each line key says, for the maps."""
    return {j['line']:caption(j['text']) for j in record.jobs if j['line']}
if __name__=='__main__':
    if len(sys.argv)<2:
        for j,w in bad():print(j['id'],'|',j['text'],'|',w)
        sys.exit()
    if 'catalog' in sys.argv:
        CURSE=curses();c=json.load(open(CAT,encoding='utf8'));old={e['id']:e for e in c['clips']};new=[]
        for j in record.jobs:
            r=pick[j['id']];e=old.get(j['id'],{});n={'id':j['id'],'role':j['role'],'cue':j['cue'],'voice_id':j['voice'],'text':j['text']}
            for k in('stance','mood'):
                if k in e:n[k]=e[k]
            if j['line']:n['line']=j['line']
            if j['id'] in CURSE:n['curse']=CURSE[j['id']]
            n.update(model='eleven_v4',seed=r['seed'],settings={'stability':r['stab'],'similarity_boost':.75});new.append(n)
        order={e['id']:i for i,e in enumerate(c['clips'])};new.sort(key=lambda e:order.get(e['id'],9999))
        c['clips']=new;open(CAT,'w',encoding='utf8',newline='\n').write(json.dumps(c,indent=1)+'\n');print(len(new),'clips')
    if 'maps' in sys.argv:
        S=spoken();import retime;retime.run(S)
