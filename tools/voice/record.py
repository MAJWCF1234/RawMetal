"""record.py [key ...]: every line of the script, two directed takes on eleven_v4, each one listened back to. Resumable."""
import os,sys,json,re,hashlib,subprocess,threading,time,urllib.request,urllib.error,uuid,difflib
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import numpy as np
HERE=Path(__file__).resolve().parent
def key():   # RM_VOICE_KEYS names a text file with the ElevenLabs key in it. It is never in here, and never printed.
    found=re.findall(r'sk_[A-Za-z0-9]{30,}',open(os.environ['RM_VOICE_KEYS'],encoding='utf8',errors='ignore').read());assert found,'no key in RM_VOICE_KEYS';return found[0]
K=None;R=HERE.parents[1];B=R/'.build/voice26';M=R/'.build/npc-voice-masters';OUT=B/'takes.jsonl'
cat=json.load(open(R/'source-assets/cleanup-voices/catalog.json',encoding='utf8'))['clips']
def rd(n,k=1):return [l.rstrip('\n').split('|',k) for l in open(HERE/n,encoding='utf8') if l.strip()]
LIMIT={'inv_admin_1':3.4,'rf_admin_door_1':3.2,'inv_admin_2':5.7,'inv_admin_3':5.4,'md_imaging_exec_200':2.0,'md_imaging_exec_1800':2.8,'md_imaging_exec_5300':3.4,
 'medd_porter_250':4.8,'rg_trade_8700':2.6,'rg_trade_10600':2.0,'rg_trade_12300':4.5,'et_desert_scene_11300':3.0,'cona_qw_q2_5300':4.3,'dr_lab_exec_600':3.0,'dr_lab_exec_2400':2.2,
 'dr_inv_scene_1':3.2,'dr_inv_scene_2':3.8,'dr_inv_scene_3':4.5,'dr_fin_1':3.2,'dr_fin_2':1.6,'held_v':2.6,'rcv_worker_1':2.9,'rcv_worker_2':2.4,'decon_radio_1':2.7,'decon_radio_2':2.6,
 'aid_last_1':4.7,'aid_last_2':5.8,'aid_last_3':6.3}
QUICK={'Alert':3.4,'Found':2.8,'Hurt':3.7,'Warn':3.6,'Betrayed':3.4,'AllyDown':4.2,'Witness':3.0,'CheckLockers':3.6,'Deploy':3.0,'Investigate':4.0,'Danger':3.4,'Retreat':4.0,'Greet':4.6,'Plead':3.8}
jobs=[]
barks,story=dict(rd('barks.txt')),dict(rd('story.txt'))
voice={};extra=[l[0] for l in rd('extra.txt',3)]
for e in cat:
    if e.get('curse') is not None:pass
    if e['id'].startswith(('assault-patrol-0','engineer-patrol-0','sharpshooter-patrol-0','heavy-patrol-0','medic-patrol-0','rusher-patrol-0')):voice[e['role']]=(e['voice_id'],e['id'].split('-')[0])
    ln=e.get('line')
    if ln and ln.startswith('held_') or e['id'].startswith(('rcv_','aid_','decon_')) or e['id'] in extra:continue
    t=story[ln] if ln else barks[e['id']]
    jobs.append(dict(id=e['id'],line=ln or '',role=e['role'],cue=e['cue'],voice=e['voice_id'],text=t,limit=LIMIT.get(ln) if ln else QUICK.get(e['cue'],6)))
for r,(v,n) in sorted(voice.items()):
    for k,t in rd('held.txt'):jobs.append(dict(id=n+'-'+k,line=k,role=r,cue='Talk',voice=v,text=t,limit=LIMIT.get(k)))
for k,r,v,t in rd('extra.txt',3):jobs.append(dict(id=k,line=k,role=int(r),cue='Talk',voice=v,text=t,limit=LIMIT.get(k)))
def say(t):return re.sub(r'\s+',' ',re.sub(r'\[[^\]]*\]','',t)).strip()
NUM={'1':'one','2':'two','3':'three','4':'four','5':'five','6':'six','9':'nine','11':'eleven','40':'forty','50':'fifty','600':'six hundred','20':'twenty','10':'ten','disc':'disk','cause':'because','deacon':'decon','okay':'ok','alright':'all right','gonna':'going to','until':'till','2:15':'two fifteen','215':'two fifteen'}
NOISE={'ugh','ah','agh','aah','gah','oh','ow','hmm','mm','uh','argh','ouch','ahh','unh','huh','mmm','hm'}
def words(t):
    t=re.sub(r'\([^)]*\)|\[[^\]]*\]|:00','',t.lower()).replace('’',"'").replace("'",'');t=re.sub(r'(\d):(\d)',r'\1\2',t);t=re.sub(r'[^a-z0-9 ]',' ',t)
    return [w for w in ' '.join(NUM.get(w,w) for w in t.replace('wanna','want to').split()).split() if w not in NOISE]
def cry(j):return not re.search(r'[a-z]{4}',say(j['text'])) or re.search(r'-(down|hurt)-\d$',j['id']) and len(words(say(j['text'])))<=3
def post(url,data,ct,acc='*/*'):
    for t in range(7):
        try:return urllib.request.urlopen(urllib.request.Request(url,data=data,headers={'xi-api-key':K,'Content-Type':ct}),timeout=180).read()
        except urllib.error.HTTPError as e:
            if e.code in(429,500,502,503) and t<6:time.sleep(2+3*t);continue
            raise RuntimeError('HTTP %d'%e.code) from None
        except (urllib.error.URLError,TimeoutError):
            if t==6:raise RuntimeError('network') from None
            time.sleep(4)
def heard(a):
    b=uuid.uuid4().hex;body=b''
    for n,v in(('model_id','scribe_v1'),('language_code','eng')):body+=('--%s\r\nContent-Disposition: form-data; name="%s"\r\n\r\n%s\r\n'%(b,n,v)).encode()
    body+=('--%s\r\nContent-Disposition: form-data; name="file"; filename="a.mp3"\r\nContent-Type: audio/mpeg\r\n\r\n'%b).encode()+a+('\r\n--%s--\r\n'%b).encode()
    return json.loads(post('https://api.elevenlabs.io/v1/speech-to-text',body,'multipart/form-data; boundary='+b))['text']
def measure(path):
    x=np.frombuffer(subprocess.run(['ffmpeg','-v','error','-i',str(path),'-f','f32le','-ac','1','-ar','16000','-'],capture_output=True,check=True).stdout,'<f4').astype(float)
    on=np.flatnonzero(np.abs(x)>.012);
    if not len(on):return 0,0,0
    x=x[on[0]:on[-1]+1];f0=[];lev=[]
    for i in range(0,len(x)-640,320):
        w=x[i:i+640]-x[i:i+640].mean();e=np.sqrt((w*w).mean())
        if e<.02:continue
        lev.append(20*np.log10(e));s=np.fft.irfft(np.abs(np.fft.rfft(w*np.hanning(640),1280))**2);q=s[40:228];k=int(q.argmax())
        if q[k]>.42*s[0]:f0.append(12*np.log2(16000/(k+40)/100))
    return len(x)/16000,float(np.subtract(*np.percentile(f0,[90,10]))) if len(f0)>8 else 0,float(np.std(lev)) if lev else 0
lock=threading.Lock()
done={(r['id'],r['text'],r['seed'],r['stab']) for r in map(json.loads,open(OUT,encoding='utf8'))} if OUT.exists() else set()
def take(j,seed,stab):
    if (j['id'],j['text'],seed,stab) in done:return
    S={'stability':stab,'similarity_boost':.75};ident={'voice_id':j['voice'],'text':j['text'],'model_id':'eleven_v4','voice_settings':S,'seed':seed}
    p=M/(hashlib.sha256(json.dumps(ident,sort_keys=True).encode()).hexdigest()+'.mp3')
    try:
        if not p.exists():
            a=post('https://api.elevenlabs.io/v1/text-to-speech/'+j['voice']+'?output_format=mp3_44100_128',json.dumps({k:v for k,v in ident.items() if k!='voice_id'}).encode(),'application/json')
            if len(a)<400:raise RuntimeError('short')
            p.write_bytes(a)
        said='' if cry(j) else heard(p.read_bytes());sec,pitch,level=measure(p)
        w,g=words(say(j['text'])),words(said);miss=0 if cry(j) else sum(max(b-a,d-c) for o,a,b,c,d in difflib.SequenceMatcher(None,w,g,autojunk=False).get_opcodes() if o!='equal')
        rec=dict(id=j['id'],line=j['line'],role=j['role'],cue=j['cue'],voice=j['voice'],text=j['text'],limit=j['limit'],seed=seed,stab=stab,miss=miss,sec=round(sec,2),pitch=round(pitch,1),level=round(level,1),n=len(w),said=said if miss else '')
    except Exception as e:
        print(j['id'],seed,stab,type(e).__name__,str(e)[:120],flush=True);return
    with lock:open(OUT,'a',encoding='utf8').write(json.dumps(rec)+'\n')
if __name__=='__main__':
    K=key()
    only=set(a for a in sys.argv[1:] if '=' not in a);opt=dict(a.split('=') for a in sys.argv[1:] if '=' in a)
    takes=[(int(s.split(':')[0]),float(s.split(':')[1])) for s in opt.get('takes','11:0.5,47:0').split(',')]
    J=[j for j in jobs if not only or j['id'] in only or j['line'] in only]
    if opt.get('list'):print(len(J),sum(len(j['text']) for j in J));sys.exit()
    with ThreadPoolExecutor(4) as ex:list(ex.map(lambda a:take(*a),[(j,s,t) for s,t in takes for j in J]))
    print('done',len(J))
