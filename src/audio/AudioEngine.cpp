#include "AudioEngine.h"
#include "SoundAssets.h"
#include "SoundBank.h"
#include "../world/CustomCampaign.h"
#include "../world/CampaignMaps.h"
#include "NpcVoiceCatalog.h"
#include "../core/PackedResource.h"
#include "../game/Game.h"
#include <algorithm>
#include <cstring>
#include <cmath>
#include <stdexcept>
#include <fstream>
#include <chrono>
namespace retro {
namespace {
enum class AmbientKind : std::uint64_t { Wings=1, Machine=2, Water=3, Fire=4, Anomaly=5, Authored=6, Scrape=7, Roll=8, Skinbot=9, Burning=10 };
// Loops that crossfade their tail into their head (no click on wrap).
// Area score: the loop for each MusicCue after Default (Freight keeps its
// original track and resource; the rest follow the zone sounds in order, and
// Chapter 2's Research and Clinic follow the sound bank).
// MusicCue::Silence comes after the scores: a map that sets it plays none (the update's loops never reach it).
static_assert(int(MusicCue::Silence)==11&&int(MusicCue::Count)==12,"AudioEngine::AreaScores (11) must match MusicCue's scores");
Sound areaSound(int cue){
 if(cue==int(MusicCue::Freight))return Sound::FreightMusic;
 if(cue>=int(MusicCue::Research))return Sound(int(Sound::MusicResearch)+cue-int(MusicCue::Research));
 return Sound(int(Sound::MusicUndercover)+cue-int(MusicCue::Undercover));
}
int areaCue(Sound sound){
 if(sound==Sound::FreightMusic)return int(MusicCue::Freight);
 if(sound>=Sound::MusicUndercover&&sound<=Sound::MusicDeathClose)return int(MusicCue::Undercover)+int(sound)-int(Sound::MusicUndercover);
 if(sound>=Sound::MusicResearch&&sound<=Sound::MusicClinic)return int(MusicCue::Research)+int(sound)-int(Sound::MusicResearch);
 return 0;
}
// The alert loop is the library's boss track, which no map plays as its area
// score (every packed score is heard somewhere in Chapter 1): hits of -12 to
// -16 dBFS on the half bar over a dense, bright beat at about -21,
// brighter than any area score. Trimmed to sit a little above the -20 to -22 of
// the scores under the lockers (Darkness, Freight, the original).
constexpr int AlertMusicResource=2183;
constexpr float AlertTrim=1.2f;
// It runs in four-bar phrases at 93 BPM (a bar 2.58 s), the first downbeat at
// 6.45 s after the hit and a pickup, and every phrase ends on a rest: ~0.16 s
// at -42 dB against -22 just before its downbeat, so a fresh ALERT dropped out
// 6 s in, and every 10 s after. The loop is three whole phrases, from just
// before the first downbeat to the fourth (the wrap's 50 ms crossfade is two
// stretches of the same place in the bar), each rest filled from the same
// 0.3 s of the bar before it, on the beat. The downbeats are found in the
// decoded audio (the quiet block, then the hit out of it), not assumed, so a
// decoder's start padding cannot put a splice across a hit.
constexpr float AlertPhrase=10.3227f,AlertFirstDownbeat=6.455f,AlertRestFill=.3f;
void shapeAlertLoop(std::vector<int16_t>& pcm){
 constexpr size_t Rate=44100,Block=220,Fade=2205,Edge=220;const size_t frames=pcm.size()/2;
 auto energy=[&](size_t at){double sum=1;for(size_t f=at;f<at+Block&&f<frames;++f){const double m=(pcm[f*2]+pcm[f*2+1])*.5;sum+=m*m/Block;}return sum;};
 std::array<size_t,4> downbeat{};
 for(size_t k=0;k<4;++k){const double nominal=AlertFirstDownbeat+AlertPhrase*k;const size_t lo=size_t((nominal-.3)*Rate),hi=size_t((nominal+.05)*Rate),end=size_t((nominal+.2)*Rate);if(end+Block>=frames)return;
  size_t quiet=lo;double low=energy(lo);for(size_t at=lo;at<hi;at+=Block)if(const double e=energy(at);e<low){low=e;quiet=at;}
  // A rest is some 20 dB under the bar before it; the hit out of it is 15 dB over the rest.
  double before=0;int blocks=0;for(size_t at=size_t((nominal-1.2)*Rate);at<lo;at+=Block,++blocks)before+=energy(at);
  if(!blocks||low*50>before/blocks)return;
  for(size_t at=quiet+Block;at<end&&!downbeat[k];at+=Block)if(energy(at)>low*30)downbeat[k]=at;
  if(!downbeat[k])return;}
 const size_t bar=(downbeat[1]-downbeat[0]+2)/4,fill=size_t(AlertRestFill*Rate),lead=Rate/100;
 for(const size_t at:downbeat){const size_t from=at-fill,to=at-lead;
  for(size_t f=from;f<to;++f){const float w=std::min({1.f,float(f-from)/Edge,float(to-f)/Edge});for(size_t c=0;c<2;++c)pcm[f*2+c]=int16_t(std::lround(pcm[f*2+c]*(1-w)+pcm[(f-bar)*2+c]*w));}}
 pcm=std::vector<int16_t>(pcm.begin()+std::ptrdiff_t((downbeat[0]-Fade)*2),pcm.begin()+std::ptrdiff_t(downbeat[3]*2));
}
// The bank's beds (SoundBank.h): loops a map places.
bool bankLoop(Sound sound){return (sound>=Sound::AmbVent&&sound<=Sound::AmbMetalTapping)||(sound>=Sound::CityBirds&&sound<=Sound::CarEngine);}
bool seamlessLoop(Sound sound){return sound==Sound::SkinbotMotor||sound==Sound::Machine||sound==Sound::LiftMotor||sound==Sound::ReactorMusic||areaCue(sound)>0||sound==Sound::MusicAlert||sound==Sound::WaterReturn||(sound>=Sound::ZoneWind&&sound<=Sound::AnomalyHum)||bankLoop(sound);}
// Open-zone sounds live in the library resources from 720, in enum order.
constexpr int ZoneSoundResource=720;
constexpr int AreaTitleResource=2125;
// The locker sounds, LockerLatch to LockerKnock in enum order.
constexpr int LockerSoundResource=2140;
// The detection sting, the '?' tick and the radio squelch, in enum order from 2180.
constexpr int DetectionSoundResource=2180;
// A torn lead's arc: ROT Horror Audio Bundle, electric_shock_mx_1, +5 dB, trimmed to 2.7 s.
constexpr int LeadArcResource=2347;
constexpr int WaterSplashResource=248;
constexpr int SkinbotSoundResource=3401;
constexpr int CitySoundResource=3500;   // import_city_sfx.py
constexpr int UiSoundResource=3600;     // import_ui_sfx.py
constexpr int MacSoundResource=3346;   // the MAC-11 and spent-case block (Sound::MacShot on)
// The sound bank (SoundBank.h): Horror SFX by YourPalRob, purchased; tools/audio/import_horror_sfx.py.
constexpr int BankSoundResource=2370;
// Deaths and pain (the Vox block): Horror SFX by YourPalRob, purchased; import_horror_sfx.py --vox.
constexpr int VoxSoundResource=2600;
std::int64_t ambientEmitter(AmbientKind kind,int level,std::size_t index){
 return std::int64_t((std::uint64_t(kind)<<48)|(std::uint64_t(level)<<32)|std::uint64_t(index));
}
bool emitterInChunk(std::int64_t emitter,int level){return emitter>0&&int((std::uint64_t(emitter)>>32)&0xffffu)==level;}
bool writeVoicePreview(const std::vector<int16_t>& pcm,const char* path="npc-voice-preview.wav"){
 std::ofstream file(path,std::ios::binary);auto write=[&](auto value){file.write(reinterpret_cast<const char*>(&value),sizeof(value));};
 file.write("RIFF",4);write(uint32_t(pcm.size()*2+36));file.write("WAVEfmt ",8);write(uint32_t(16));write(uint16_t(1));write(uint16_t(2));
 write(uint32_t(44100));write(uint32_t(176400));write(uint16_t(4));write(uint16_t(16));file.write("data",4);write(uint32_t(pcm.size()*2));file.write(reinterpret_cast<const char*>(pcm.data()),pcm.size()*2);return bool(file);
}
}
std::vector<int16_t> decodeMusic(const unsigned char* data,size_t bytes);
namespace {
// What covers each human model's mouth (from its head texture): 0 bare face,
// 1 face plate, 2 respirator, 3 sealed hood or helmet.
int maskForVisual(ActorVisual visual){
 switch(visual){
  case ActorVisual::Worker:return 3;          // yellow hazmat suit, sealed hood and visor
  case ActorVisual::Cleanup:return 2;         // Assault: gas mask with hose
  case ActorVisual::CleanupEngineer:return 0; // goggles only
  case ActorVisual::CleanupSharpshooter:return 2;
  case ActorVisual::CleanupHeavy:return 3;    // full helmet and visor
  case ActorVisual::CleanupMedic:return 2;
  case ActorVisual::CleanupRusher:return 1;   // hockey face plate
  case ActorVisual::CleanupRiot:return 3;
  case ActorVisual::CleanupIncinerator:return 3; // sealed fire hood, on its own air
  case ActorVisual::LabTech:return 2;         // light hazmat suit, full-face respirator
  case ActorVisual::Investigator:return 2;    // gas mask under the hat brim
  case ActorVisual::Scientist:case ActorVisual::SeniorScientist:
  case ActorVisual::FemaleScientist:case ActorVisual::FemaleDoctor:return 0; // lab coats, bare face
  default:return 0;
 }
}
}
AudioEngine::Biquad AudioEngine::biquad(int type,float freq,float q,float gainDb){
 constexpr float rate=44100;float w=6.2831853f*freq/rate,c=std::cos(w),alpha=std::sin(w)/(2*q),a=std::pow(10.f,gainDb/40);
 float b0,b1,b2,a0,a1,a2;
 if(type==0){b0=(1-c)/2;b1=1-c;b2=(1-c)/2;a0=1+alpha;a1=-2*c;a2=1-alpha;}        // low-pass
 else if(type==1){b0=(1+c)/2;b1=-(1+c);b2=(1+c)/2;a0=1+alpha;a1=-2*c;a2=1-alpha;} // high-pass
 else {b0=1+alpha*a;b1=-2*c;b2=1-alpha*a;a0=1+alpha/a;a1=-2*c;a2=1-alpha/a;}      // peaking
 return {b0/a0,b1/a0,b2/a0,a1/a0,a2/a0};
}
void AudioEngine::configureMask(MaskFilter& mask,int kind){
 mask=MaskFilter{};mask.kind=kind;if(kind<=0)return;
 // low cut, high cut, cavity peaks (Hz, dB), visor echo, level make-up
 struct Shape {float low,high,peakA,gainA,peakB,gainB,echo,makeup;};
 const Shape shapes[]={{0,0,0,0,0,0,0,1},{150,5200,1100,3,2600,2,.14f,1.1f},{280,3300,950,7,2300,4.5f,.32f,1.55f},{300,2600,850,8,2100,5,.42f,1.75f}};
 const auto& s=shapes[kind];
 mask.stages={biquad(1,s.low,.707f),biquad(0,s.high,.707f),biquad(2,s.peakA,2.2f,s.gainA),biquad(2,s.peakB,3.f,s.gainB)};
 mask.echoTone=biquad(0,1800,.707f);mask.echoGain=s.echo;mask.makeup=s.makeup;mask.delay=40; // 0.9 ms
}
int soundResourceId(Sound sound){
 const auto i=size_t(sound);
 if(sound==Sound::PistolQuiet)return 3616;
 if(i>=size_t(Sound::UiHum))return UiSoundResource+int(i-size_t(Sound::UiHum));
 if(i>=size_t(Sound::CityBirds))return CitySoundResource+int(i-size_t(Sound::CityBirds));
 if(i>=size_t(Sound::SkinbotBlade))return SkinbotSoundResource+int(i-size_t(Sound::SkinbotBlade));
 return i>=size_t(Sound::MacShot)?MacSoundResource+int(i-size_t(Sound::MacShot)):i==size_t(Sound::WaterSplash)?WaterSplashResource:i>=size_t(Sound::VoxTransformedDeath1)?VoxSoundResource+int(i-size_t(Sound::VoxTransformedDeath1)):i>=size_t(Sound::AmbVent)?BankSoundResource+int(i-size_t(Sound::AmbVent)):i==size_t(Sound::LeadArc)?LeadArcResource:i>=size_t(Sound::GlassShatter)?2255+int(i-size_t(Sound::GlassShatter)):i==size_t(Sound::MusicAlert)?AlertMusicResource:i>=size_t(Sound::DetectSting)?DetectionSoundResource+int(i-size_t(Sound::DetectSting)):i>=size_t(Sound::LockerLatch)?LockerSoundResource+int(i-size_t(Sound::LockerLatch)):i==size_t(Sound::AreaTitle)?AreaTitleResource:i>=size_t(Sound::ZoneWind)?ZoneSoundResource+int(i-size_t(Sound::ZoneWind)):i==size_t(Sound::FreightMusic)?271:i==size_t(Sound::WorkerDying)?283:i==size_t(Sound::Alarm)?396:i==size_t(Sound::AlarmDistant)?397:int(200+i);
}
AudioEngine::AudioEngine(bool device){
 for(size_t i=0;i<m_samples.size();++i){
  auto resource=loadResource(soundResourceId(Sound(i)));auto data=resource.data();size_t size=resource.size();
  auto u16=[](const unsigned char*p){return unsigned(p[0])|(unsigned(p[1])<<8);};
  auto u32=[](const unsigned char*p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);};
  auto&sample=m_samples[i];
  if(size>=12&&!std::memcmp(data,"RMS1",4)){
   // Effects ship as MP3 behind their exact PCM length and the decoder's
   // lead-in, so onsets and loop points land on the original samples.
   uint32_t frames=u32(data+4),lead=u32(data+8);auto decoded=decodeMusic(data+12,size-12);
   if(frames<2||decoded.size()/2<size_t(lead)+frames)throw std::runtime_error("Truncated effect resource");
   sample.pcm.assign(decoded.begin()+ptrdiff_t(lead)*2,decoded.begin()+ptrdiff_t(lead+frames)*2);sample.channels=2;
  }else{
  if(size<12||std::memcmp(data,"RIFF",4)||std::memcmp(data+8,"WAVE",4)){
   m_samples[i].pcm=decodeMusic(data,size);m_samples[i].channels=2;if(i==size_t(Sound::MusicAlert))shapeAlertLoop(m_samples[i].pcm);continue;
  }
  const unsigned char* pcm=nullptr;size_t bytes=0;bool format=false,compressed=false;
  for(size_t offset=12;offset+8<=size;){size_t count=u32(data+offset+4);auto chunk=data+offset+8;
   if(count>size-offset-8)throw std::runtime_error("Truncated audio resource");
   if(!std::memcmp(data+offset,"fmt ",4)&&count>=16){auto channels=u16(chunk+2);compressed=u16(chunk)!=1;format=u16(chunk)==1&&(channels==1||channels==2)&&u32(chunk+4)==Rate&&u16(chunk+14)==16;m_samples[i].channels=int(channels);}
   if(!std::memcmp(data+offset,"data",4)){pcm=chunk;bytes=count;}
   offset+=8+count+(count&1);
  }
  if(compressed){m_samples[i].pcm=decodeMusic(data,size);m_samples[i].channels=2;continue;}
  if(!format||!pcm||bytes<4||bytes%(2*m_samples[i].channels))throw std::runtime_error("Audio must be PCM16 at 44100 Hz");
  sample.pcm.resize(bytes/2);std::memcpy(sample.pcm.data(),pcm,bytes);
  }
  // A short boundary taper suppresses clicks when ambience wraps.
  if(i==size_t(Sound::Music)||i==size_t(Sound::Machine)||i==size_t(Sound::Wings)||i==size_t(Sound::WaterReturn)){
   size_t fade=std::min(size_t(220),sample.frames()/2);
   for(size_t f=0;f<fade;++f)for(int c=0;c<sample.channels;++c){sample.pcm[f*sample.channels+c]=int16_t(sample.pcm[f*sample.channels+c]*float(f)/float(fade));auto end=(sample.frames()-1-f)*sample.channels+c;sample.pcm[end]=int16_t(sample.pcm[end]*float(f)/float(fade));}
  }
 }
 auto bank=loadResource(347);auto word=[&](size_t offset){uint32_t v=0;if(offset+4>bank.size())throw std::runtime_error("Truncated NPC voice bank");std::memcpy(&v,bank.data()+offset,4);return v;};
 if(bank.size()<8||std::memcmp(bank.data(),"RVB1",4)||word(4)!=NpcVoiceClips.size())throw std::runtime_error("Invalid NPC voice bank");
 size_t offset=8;for(size_t i=0;i<NpcVoiceClips.size();++i){size_t count=word(offset);offset+=4;if(count>bank.size()-offset)throw std::runtime_error("Truncated NPC voice clip");
  Sample sample;sample.channels=2;sample.pcm=decodeMusic(bank.data()+offset,count);if(sample.frames()<Rate/5||sample.frames()>Rate*12)throw std::runtime_error("Invalid NPC voice duration");m_speech.push_back(std::move(sample));offset+=count;}
 if(offset!=bank.size())throw std::runtime_error("Trailing NPC voice data");
 play({Sound::Music,{},1,1,false},-1,true);
 if(!device)return;
 m_wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
 WAVEFORMATEX format{};format.wFormatTag=WAVE_FORMAT_PCM;format.nChannels=2;format.nSamplesPerSec=Rate;format.wBitsPerSample=16;format.nBlockAlign=4;format.nAvgBytesPerSec=Rate*4;
 if(!m_wake||waveOutOpen(&m_device,WAVE_MAPPER,&format,reinterpret_cast<DWORD_PTR>(m_wake),0,CALLBACK_EVENT)!=MMSYSERR_NOERROR){m_device=nullptr;return;}
 for(auto&buffer:m_buffers){buffer.header.lpData=reinterpret_cast<LPSTR>(buffer.pcm.data());buffer.header.dwBufferLength=DWORD(buffer.pcm.size()*2);
  if(waveOutPrepareHeader(m_device,&buffer.header,sizeof(WAVEHDR))!=MMSYSERR_NOERROR){waveOutReset(m_device);for(auto&b:m_buffers)if(b.header.dwFlags&WHDR_PREPARED)waveOutUnprepareHeader(m_device,&b.header,sizeof(WAVEHDR));waveOutClose(m_device);m_device=nullptr;return;}
 }
 m_thread=std::thread([this]{run();});
}
AudioEngine::~AudioEngine(){
 m_stop=true;if(m_wake)SetEvent(m_wake);if(m_thread.joinable())m_thread.join();
 if(m_device){waveOutReset(m_device);for(auto&buffer:m_buffers)waveOutUnprepareHeader(m_device,&buffer.header,sizeof(WAVEHDR));waveOutClose(m_device);}
 if(m_wake)CloseHandle(m_wake);
}
// ---- Room reverb -------------------------------------------------------------
namespace {
// Freeverb's comb and all-pass lengths at 44.1 kHz; the right side's are 23 samples longer.
constexpr int CombLength[4]={1116,1188,1277,1356},PassLength[2]={556,441},ReverbSpread=23;
}
AudioEngine::Reverb::Reverb(){
 for(int side=0;side<2;++side){
  for(int i=0;i<Combs;++i)comb[size_t(side*Combs+i)].assign(size_t(CombLength[i]+side*ReverbSpread),0.f);
  for(int i=0;i<Passes;++i)pass[size_t(side*Passes+i)].assign(size_t(PassLength[i]+side*ReverbSpread),0.f);}
}
void AudioEngine::Reverb::clear(){for(auto&line:comb)std::fill(line.begin(),line.end(),0.f);for(auto&line:pass)std::fill(line.begin(),line.end(),0.f);damped.fill(0);}
// The mean comb is 28 ms long: the feedback that takes `seconds` to fall 60 dB.
float AudioEngine::Reverb::feedbackFor(float seconds){return std::clamp(std::pow(10.f,-3.f*.028f/std::clamp(seconds,.1f,6.f)),0.f,.97f);}
void AudioEngine::Reverb::run(float in,float feedback,float& left,float& right){
 // The input is scaled so that noise comes back at the same level from a long
 // room as from a short one (the combs' power gain is 1/(1-g^2)): only for longer.
 const float fed=in*std::sqrt(1-feedback*feedback);float out[2]{};
 for(int side=0;side<2;++side){float sum=0;
  for(int i=0;i<Combs;++i){const size_t k=size_t(side*Combs+i);auto&line=comb[k];const float y=line[combAt[k]];
   // The walls take the top off each pass round (and the tiny bias keeps a dying tail off denormals).
   damped[k]=y*.72f+damped[k]*.28f;line[combAt[k]]=fed+damped[k]*feedback+1e-18f;if(++combAt[k]>=line.size())combAt[k]=0;sum+=y;}
  sum*=.45f;
  for(int i=0;i<Passes;++i){const size_t k=size_t(side*Passes+i);auto&line=pass[k];const float buffered=line[passAt[k]],y=buffered-sum*.5f;
   line[passAt[k]]=sum+buffered*.5f;if(++passAt[k]>=line.size())passAt[k]=0;sum=y;}
  out[side]=sum;}
 left=out[0];right=out[1];
}
// --ambience-preview=CHUNK: what a campaign map's own sound is like, standing a
// step from its first bed for 24 seconds with the score off: written as
// ambience-preview-CHUNK.wav beside the exe, with the levels it reaches.
bool AudioEngine::previewAmbience(int chunk,std::ostream& report){
 const auto map=campaignMap(chunk);Vec2 at=map->definition.playerStart;int beds=0,others=0;bool placed=false;
 for(const auto&a:map->ambients){if(a.mode==AmbientEmitter::Loop){++beds;if(!placed){at=a.position+Vec2{1.5f,0};placed=true;}}else ++others;}
 auto game=Game::mapInspection(at,0,0,chunk,true,-999,true);
 AudioEngine audio(false);std::vector<int16_t> out;const auto room=game.acoustics();
 for(int i=0;i<60*24;++i){game.update({},1.f/60);audio.update(game);audio.m_musicGain=0;std::array<int16_t,1470> block{};audio.mix(block.data(),735);out.insert(out.end(),block.begin(),block.end());}
 int peak=0;double square=0;for(auto s:out){peak=std::max(peak,std::abs(int(s)));square+=double(s)*s;}
 const double rms=std::sqrt(square/std::max<size_t>(1,out.size()));
 const std::string path="ambience-preview-"+std::to_string(chunk)+".wav";const bool wrote=writeVoicePreview(out,path.c_str());
 report<<"chunk "<<chunk<<" ("<<map->name<<"): "<<beds<<" beds, "<<others<<" now-and-then or state sounds; reverb "<<room.wet<<" for "<<room.seconds<<" s"<<(map->reverbWet>=0?" (authored)":" (measured)")
       <<"; peak "<<20*std::log10(std::max(1,peak)/32767.0)<<" dBFS, RMS "<<20*std::log10(std::max(1.0,rms)/32767.0)<<" dBFS; "<<(wrote?path:std::string("could not write the WAV"))<<'\n';
 // Heard, and nowhere near clipping: a room is quieter than a footstep.
 return wrote&&beds+others>0&&peak>60&&peak<20000;
}
bool AudioEngine::testReverb(){
 std::ofstream report("reverb-test.txt");bool ok=true;
 auto check=[&](bool pass,const std::string& what){report<<(pass?"PASS ":"FAIL ")<<what<<'\n';report.flush();ok&=pass;};
 // The energy of an impulse's tail between two moments, for a room of this decay.
 auto tail=[](float seconds,float from,float to){Reverb room;const float g=Reverb::feedbackFor(seconds);double energy=0;float l=0,r=0;
  for(int n=0;n<int(to*Rate);++n){room.run(n<64?1.f:0.f,g,l,r);if(n>=int(from*Rate))energy+=double(l)*l+double(r)*r;}return energy;};
 const double longEarly=tail(1.6f,.05f,.25f),longLate=tail(1.6f,1.f,1.2f),shortEarly=tail(.4f,.05f,.25f),shortLate=tail(.4f,1.f,1.2f);
 report<<"  1.6 s room: "<<longEarly<<" early, "<<longLate<<" at 1 s; 0.4 s room: "<<shortEarly<<" early, "<<shortLate<<" at 1 s\n";
 check(longEarly>longLate&&longLate>1e-9&&longLate>shortLate*200&&shortEarly>shortLate*1000,"An impulse decays, and a 1.6 s room still rings at a second where a 0.4 s room is silent");
 const double drop=10*std::log10(tail(1.f,.1f,.2f)/std::max(1e-30,tail(1.f,1.1f,1.2f)));
 report<<"  a 1 s room falls "<<drop<<" dB in one second\n";
 check(drop>40&&drop<85,"The decay asked for is the decay heard (about 60 dB in the time given)");
 {Reverb room;float l=0,r=0;double apart=0,all=0;for(int n=0;n<Rate;++n){room.run(n<64?1.f:0.f,.85f,l,r);apart+=double(l-r)*(l-r);all+=double(l)*l+double(r)*r;}
  check(apart>all*.2,"The tail is wide: left and right are different rooms' worth");}
 {Reverb room;float l=0,r=0,peak=0;for(int n=0;n<3*Rate;++n){room.run(std::sin(n*.05f),Reverb::feedbackFor(2.4f),l,r);peak=std::max({peak,std::fabs(l),std::fabs(r)});}
  room.clear();float sl=1,sr=1;room.run(0,.9f,sl,sr);
  report<<"  held tone in a 2.4 s room peaks at "<<peak<<"\n";
  check(std::isfinite(peak)&&peak>.2f&&peak<4.f&&sl==0&&sr==0&&Reverb::feedbackFor(.2f)<Reverb::feedbackFor(1.f)&&Reverb::feedbackFor(1.f)<Reverb::feedbackFor(3.f),"A held sound stays bounded, a cleared room is silent, and longer rooms feed back more");}
 // In the engine: a bang in a map with a long REVERB rings on after the sample ends; with none it stops.
 auto ring=[&](const char* reverb){
  std::string t="--- CUSTOM_CAMPAIGN_DATA_START ---\nCAMPAIGN|Reverb validation|0\nMAP|0|Hall|0|0|3.5|12|0|0|4.5|0.7|industrial_night|0|0|0|0|0\nLAYER|0|0|Floor|0|0\n";
  for(int y=0;y<24;++y)t+="ROW|0|0|"+std::to_string(y)+"|"+(y<8||y>16?std::string(24,'#'):"#"+std::string(22,'.')+"#")+'\n';
  Game game(loadCustomCampaignText(t+reverb+"--- CUSTOM_CAMPAIGN_DATA_END ---\n","reverb.rmc"));game.update({},1.f/60);
  AudioEngine audio(false);audio.update(game);
  {std::lock_guard lock(audio.m_mutex);audio.play({Sound::OneMetalFall,game.player().pos+Vec2{3,0},1,1,true,16,1.5f});}
  audio.update(game);audio.m_reverbWet=audio.m_reverbWetTarget;audio.m_reverbFeedback=audio.m_reverbFeedbackTarget;audio.m_musicGain=0;
  float last=0;std::array<int16_t,1470> block{};
  for(int n=0;n<60*8;++n){audio.mix(block.data(),735);int peak=0;for(auto s:block)peak=std::max(peak,std::abs(int(s)));if(peak>40)last=float(n+1)/60;}
  return last;};
 const float dry=ring("REVERB|0|0|0.1\n"),wet=ring("REVERB|0|0.34|2.4\n");
 report<<"  a 1.2 s clatter is heard for "<<dry<<" s dry and "<<wet<<" s in a 2.4 s room\n";
 check(dry>.5f&&dry<1.6f&&wet>dry+.3f&&wet<6,"In the engine a positional sound rings on in a reverberant map and stops dead in a dry one");
 report<<(ok?"PASSED\n":"FAILED\n");return ok;
}
void AudioEngine::play(const SoundEvent& event,std::int64_t emitter,bool loop){
 // Authored cues reach here unvalidated: a non-finite or non-positive pitch
 // would never finish (or read backwards), a wild gain would clip everything.
 if(!std::isfinite(event.gain)||!std::isfinite(event.pitch)||event.pitch<=0||event.gain<=0)return;
 // Speech from an actor (speaker = actor+1) replaces his last take; speaker 0 is a one-off
 // from a place (a scripted cue, a scripted person's cry) that nobody's later take cuts.
 if(event.speech>=0){if(size_t(event.speech)>=m_speech.size())return;
  if(event.speaker)std::erase_if(m_voices,[&](const auto&voice){return voice.speech>=0&&voice.speaker==event.speaker;});
  if(std::count_if(m_voices.begin(),m_voices.end(),[](const auto&v){return v.speech>=0;})>=2){
   auto victim=m_voices.end();for(auto it=m_voices.begin();it!=m_voices.end();++it)if(it->speech>=0&&(victim==m_voices.end()||it->speechPriority<victim->speechPriority))victim=it;
   if(victim!=m_voices.end()){if(victim->speechPriority>event.speechPriority)return;m_voices.erase(victim);}}
 }
 if(m_voices.size()>=VoiceLimit){
  // Full. A bed or a machine (a loop, re-offered every update) never takes the place of
  // something that happened: it waits for a free voice, or for a fainter loop to give way.
  // A one-shot (a step, a shot, a cry) takes the oldest ordinary one-shot's place, else the
  // faintest loop's; speech only yields to more important speech. Before v1.4.6 the beds of
  // a busy map (Sample Storage's plant and freezers, the next chunks' machines and water)
  // could hold every voice, and every footstep, shot and creature after them was dropped.
  auto heard=[](const Voice& v){return (v.left+v.right)*v.gain;};
  auto faintestLoop=[&]{auto it=m_voices.end();for(auto at=m_voices.begin();at!=m_voices.end();++at)if(at->loop&&at->emitter>0&&(it==m_voices.end()||heard(*at)<heard(*it)))it=at;return it;};
  auto voice=m_voices.end();
  if(loop){voice=faintestLoop();if(voice==m_voices.end()||heard(*voice)>0)return;}
  else{voice=std::find_if(m_voices.begin(),m_voices.end(),[](auto&v){return !v.loop&&v.speech<0;});
   if(voice==m_voices.end()&&event.speech>=0)voice=std::find_if(m_voices.begin(),m_voices.end(),[&](auto&v){return !v.loop&&v.speechPriority<event.speechPriority;});
   if(voice==m_voices.end())voice=faintestLoop();}
  if(voice==m_voices.end())return;m_voices.erase(voice);}
 m_voices.push_back({event.sound,0,std::min(event.gain,4.f),std::clamp(event.pitch,.05f,4.f),1,1,event.position,event.spatial,loop,emitter});
 m_voices.back().radius=std::max(.1f,event.radius);
 m_voices.back().z=event.z;
 m_voices.back().speech=event.speech;m_voices.back().speaker=event.speaker;m_voices.back().speechPriority=event.speechPriority;
 if(loop&&(event.sound==Sound::Machine||event.sound==Sound::WaterReturn||event.sound==Sound::FireCrackle||event.sound==Sound::AnomalyHum||event.sound==Sound::ZoneFrogs||bankLoop(event.sound)))m_voices.back().cursor=double((unsigned(-emitter)*7919u)%m_samples[size_t(event.sound)].frames());
}
void AudioEngine::spatialize(Voice& voice,const Game& game,float dt){
 if(!voice.spatial){voice.left=voice.right=1;voice.filterTarget=1;return;}
 auto delta=voice.position-game.player().pos;float planar=length(delta),listenerZ=game.player().z+game.player().eye;
 float sourceZ=std::isfinite(voice.z)?voice.z:listenerZ;
 float distance=std::sqrt(lengthSq(delta)+(sourceZ-listenerZ)*(sourceZ-listenerZ));
 float gain=std::pow(std::max(0.f,1-distance/voice.radius),2.f);
 // Inaudible voices need no geometry queries; keep their envelope for re-entry.
 if(gain<=0||voice.gain<=0){voice.left=voice.right=0;return;}
 float pan=planar>.01f?dot(delta*(1/planar),Vec2{-std::sin(game.player().angle),std::cos(game.player().angle)}):0;
 pan=std::clamp(pan,-1.f,1.f); // Roundoff at full pan must never reach sqrt of a negative number.
 // Three rays and a slower occlusion envelope prevent abrupt volume pumping at corners.
 Vec2 side=planar>.001f?Vec2{-delta.y/planar,delta.x/planar}:Vec2{};float blocked=0;
 // Generator origins sit inside their enclosures; retain the horizontal exemption.
 // (A map's bed sits in the thing that makes it: the sink, the fridge, the fitting.)
 float farTrim=voice.sound==Sound::Machine&&planar>.001f?std::max(.25f,1.7f*distance/planar):bankLoop(voice.sound)?.9f:.25f;
 // Twenty askings a second are plenty for something the line below takes a seventh of a second to act on.
 if((voice.rayAge+=dt)>=.05f){voice.rayAge=0;voice.blocked=0;
  if(distance>.5f)for(float offset:{-.18f,0.f,.18f})if(!game.soundRayClear(game.player().pos+side*offset,listenerZ,voice.position+side*offset,sourceZ,.25f,farTrim))voice.blocked+=1;}
 blocked=voice.blocked;
 float target=1-blocked*(.68f/3.f);voice.occlusion+=(target-voice.occlusion)*(1-std::exp(-dt*7.f));gain*=voice.occlusion;
 // Walls absorb treble as well as level. Compute the pole on the game
 // thread, never exponentials in the per-sample spatial filter.
 float openness=std::clamp((voice.occlusion-.32f)/.68f,0.f,1.f);
 // Air takes the top off a far sound as well: at the edge of its reach a third of the openness is gone.
 openness*=1-.32f*std::clamp(distance/voice.radius,0.f,1.f);
 // Shut in a locker the room comes through the steel quieter and dull; its
 // own latch and knock, at arm's length, stay as they are (music never passes here).
 if(distance>.9f&&game.hiddenLocker()>=0){gain*=.55f;openness=std::min(openness,.28f);}
 float cutoff=900.f+17100.f*openness*openness;
 voice.filterTarget=openness+(1-openness)*(1-std::exp(-kTwoPi*cutoff/Rate));
 voice.left=gain*std::sqrt((1-pan)*.5f);voice.right=gain*std::sqrt((1+pan)*.5f);
}
// The HUD's alarm drives the score: ALERT and EVASION want the alert loop,
// Caution and peace want none. A fresh alert starts the loop on a phrase's
// downbeat; one called back within the fall picks it up where it is.
void AudioEngine::alertScore(int alarm){
 const bool hunted=alarm==Game::AlarmAlert||alarm==Game::AlarmEvasion;m_alertTarget=hunted?1.f:0.f;
 // Out of the hunt the loop fades at the level it had, never swelling first.
 if(hunted){m_alertLevelTarget=alarm==Game::AlarmEvasion?EvasionLevel:1.f;if(m_alertIn<=0)m_alertLevel=m_alertLevelTarget;}
 auto it=std::find_if(m_voices.begin(),m_voices.end(),[](const auto&v){return v.emitter==AlertEmitter;});
 if(hunted&&it==m_voices.end())play({Sound::MusicAlert,{},AlertTrim,1,false},AlertEmitter,true);
 else if(!hunted&&it!=m_voices.end()&&m_alertIn<=0)m_voices.erase(it);
}
void AudioEngine::update(const Game& game,bool focused){
 std::lock_guard lock(m_mutex);
 float dt=std::clamp(game.elapsed()-m_lastTime,0.f,.1f);
 bool newSession=game.sessionRevision()!=m_lastRevision||int(game.worldId())!=m_lastWorld;
 m_lastWorld=int(game.worldId());
 if(game.elapsed()<m_lastTime||newSession){m_voices.clear();m_reverb.clear();m_lastChunk=-1;play({Sound::Music,{},1,1,false},-1,true);m_mainBlend=1;m_reactorBlend=m_motorBlend=0;m_areaBlend.fill(0);m_alertIn=0;m_stingFrames=0;}m_lastRevision=game.sessionRevision();
 if(m_lastChunk>=0&&m_lastChunk!=game.level()){auto shift=game.chunkOffset(m_lastChunk)-game.chunkOffset(game.level());for(auto&voice:m_voices)if(voice.spatial)voice.position+=shift;}m_lastChunk=game.level();
 m_lastTime=game.elapsed();m_targetMaster=focused&&!game.audioMuted()?game.settings().master:0.f;
 m_submergedTarget=game.world().waterSurface(game.player().pos.x,game.player().pos.y,game.player().z+game.player().eye)>game.player().z+game.player().eye+.03f?1.f:0.f;
 // The score sits under the world: steps, shots, cries and the room's own sounds are what the
 // player listens by (v1.4.6: .28 to .18, the one-shots' median now over twice the score's level).
 m_musicGain=game.musicEnabled()?(game.dead()||game.won()?.11f:.18f)*game.settings().music/.75f:0;
 m_effectsGain=game.settings().effects;m_paused=game.paused()||game.consoleOpen();
 auto phase=game.world().liftPhase();bool shaft=game.world().hasLift();
 // One score plays at a time: the map's area cue, or the original track. A
 // crashed reactor shaft silences both and its own music takes over.
 const int cue=int(game.world().definition().musicCue);const bool scored=!shaft||phase==World::LiftPhase::Ready;
 for(int c=1;c<AreaScores;++c)m_areaTarget[size_t(c)]=c==cue&&scored?1.f:0.f;
 m_mainTarget=cue!=0||!scored?0.f:1.f;
 // How far back the score sits (MAP music=, or the sky's own: the open zone is carried by its ambience).
 const float score=game.world().musicLevel();
 m_mainTarget*=score;for(auto& target:m_areaTarget)target*=score;
 m_reactorTarget=shaft&&phase==World::LiftPhase::Crashed&&game.world().liftPhaseTime()>2?1.f:0.f;
 m_motorTarget=shaft?game.world().liftMotorGain():0.f;
 // Being hunted takes the score over (alertScore), but not past a death or the end.
 alertScore(game.dead()||game.won()?0:game.guardAlarm());
 if(newSession){m_mainBlend=m_mainTarget;m_reactorBlend=m_reactorTarget;m_motorBlend=m_motorTarget;m_areaBlend=m_areaTarget;m_alertIn=m_alertTarget;m_alertLevel=m_alertLevelTarget;}
 auto sceneLoop=[&](Sound cue,int id){if(std::none_of(m_voices.begin(),m_voices.end(),[&](auto&v){return v.emitter==id;}))play({cue,{},1,1,false},id,true);};
 if(m_motorTarget>0)sceneLoop(Sound::LiftMotor,-2);
 for(auto&voice:m_voices)if(voice.emitter==-2)voice.pitch=m_motorTarget<.3f?.65f:game.world().liftPhaseTime()>24?.82f:1.f;
 for(int c=1;c<AreaScores;++c)if(m_areaTarget[size_t(c)]>0)sceneLoop(areaSound(c),AreaEmitter-c);
 if(m_reactorTarget>0)sceneLoop(Sound::ReactorMusic,-3);
 // The dead (and the downed) say nothing but their death take: a line, a call or a
 // conversation still in his mouth is cut the moment he falls, and nothing new starts.
 auto silenced=[&](size_t speaker,int speech){if(!speaker)return false;if(speaker>game.npcActors().size())return true;
  size_t actor=speaker-1;const auto&npc=game.npcActors()[actor];const auto cue=NpcVoiceClips[size_t(speech)].cue;
  return !game.chunkResident(npc.level)||(cue!=NpcVoiceCue::Down&&cue!=NpcVoiceCue::LastGasp&&(game.npcIncapacitated(actor)||game.state(npc.track().deadState)));};
 std::erase_if(m_voices,[&](const auto&voice){return voice.speech>=0&&silenced(voice.speaker,voice.speech);});
 for(const auto&event:game.sounds()){
  // The sting on a guard's '!' (or on the doors of your locker coming open) cuts the score.
  if(event.sound==Sound::DetectSting||event.sound==Sound::LockerSting)duckForSting();
  if(event.speech>=0&&(size_t(event.speech)>=NpcVoiceClips.size()||silenced(event.speaker,event.speech)))continue;
  play(event);
 }
 for(auto&voice:m_voices)if(voice.speech>=0&&voice.speaker&&voice.speaker<=game.npcActors().size()){
  const auto&npc=game.npcActors()[voice.speaker-1];if(voice.mask.kind<0)configureMask(voice.mask,maskForVisual(npc.track().visual));voice.position=npc.pose.position+game.chunkOffset(npc.level)-game.chunkOffset(game.level());voice.z=npc.pose.z+npc.track().scale*.85f;}
 auto loop=[&](std::int64_t emitter,Sound sound,Vec2 pos,float gain,float z=std::numeric_limits<float>::quiet_NaN(),float radius=17.f){auto it=std::find_if(m_voices.begin(),m_voices.end(),[&](auto&v){return v.emitter==emitter;});
  // Out of earshot a bed holds no voice (it would only crowd out what can be heard); it starts
  // again, at its own place in the loop, as the player comes within reach.
  if(lengthSq(pos-game.player().pos)>(radius+1.f)*(radius+1.f)){if(it!=m_voices.end())m_voices.erase(it);return;}
  if(it==m_voices.end()){play({sound,pos,gain,1,true,radius,z},emitter,true);}else{it->position=pos;it->gain=gain;it->z=z;it->radius=radius;}
 };
 // Skinbot's loaded motors rise with travel, turns, and moving blades and spin down at rest.
 const auto skinbotId=ambientEmitter(AmbientKind::Skinbot,game.level(),0);
 const auto* walker=game.skinbotWalker();
 std::erase_if(m_voices,[&](const auto& voice){return voice.sound==Sound::SkinbotMotor&&(!walker||voice.emitter!=skinbotId);});
 if(walker){
  const float pace=std::hypot(walker->velocityX,walker->velocityY);
  const bool burst=walker->charging();
  const float cap=burst?skinbot::Walker::ChargeSpeed:skinbot::Walker::RushSpeed;
  const float effort=std::clamp(pace/cap+.12f*walker->airborne()+.18f*std::fabs(walker->turning),0.f,1.f);
  const float target=!walker->going?0.f:(walker->curse.freeze>0||walker->catching())?.018f:effort*(burst?.48f:.26f);
  auto voice=std::find_if(m_voices.begin(),m_voices.end(),[&](const auto& v){return v.emitter==skinbotId;});
  const float previous=voice==m_voices.end()?0.f:voice->gain;
  const float gain=previous+(target-previous)*(1-std::exp(-dt*9.f));
  // A motor not yet running starts at the threshold: smoothed up from nothing, one short frame's share of the
  // target stays under it (above about 200 frames a second at a walk) and it would never start.
  if(gain>.012f||(voice==m_voices.end()&&target>.012f)){
   loop(skinbotId,Sound::SkinbotMotor,{walker->x,walker->y},std::max(gain,.0125f),walker->z+1.05f,18.f);
   for(auto& v:m_voices)if(v.emitter==skinbotId)v.pitch=(burst?1.08f:.96f)+.10f*effort;
  }else if(voice!=m_voices.end()&&target<.012f)m_voices.erase(voice);
 }
 // The hologram hums while the title's main menu is up, in the ears rather than in the room. Negative, so the
 // chunk sweep above never takes it for a bed of some unloaded level.
 {constexpr std::int64_t Hum=-0x4855;const auto it=std::find_if(m_voices.begin(),m_voices.end(),[&](auto&v){return v.emitter==Hum;});
  const bool want=game.titleScreen()&&game.titlePage()==Game::TitlePage::Main&&!game.customMapsOpen();
  if(want&&it==m_voices.end())play({Sound::UiHum,game.player().pos,.3f},Hum,true);else if(!want&&it!=m_voices.end())m_voices.erase(it);
  // Under it, much lower, the hiss of the light (the study's bus has it at a tenth of the hum).
  constexpr std::int64_t Hiss=-0x4856;const auto hiss=std::find_if(m_voices.begin(),m_voices.end(),[&](auto&v){return v.emitter==Hiss;});
  if(want&&hiss==m_voices.end())play({Sound::UiHiss,game.player().pos,.05f},Hiss,true);else if(!want&&hiss!=m_voices.end())m_voices.erase(hiss);}
 // The room answers: the reverb eases toward what the game measures or the map sets.
 {const auto room=game.acoustics();m_reverbWetTarget=std::clamp(room.wet,0.f,1.f);m_reverbFeedbackTarget=Reverb::feedbackFor(room.seconds);}
 std::erase_if(m_voices,[&](auto&v){int level=int((std::uint64_t(v.emitter)>>32)&0xffffu);return v.emitter>0&&!game.chunkResident(level);});
 // Wing loops are keyed by a wasp's place in its chunk's list; one that crosses a
 // seam leaves that list, so loops not refreshed this update are dropped below.
 std::vector<std::int64_t> wings,rubs;
 for(int level=0;level<game.chunkCount();++level){if(!game.chunkResident(level))continue;const auto&world=game.chunkWorld(level);const auto&enemies=game.chunkEnemies(level);auto shift=game.chunkOffset(level)-game.chunkOffset(game.level());
  for(size_t i=0;i<enemies.size();++i){auto&e=enemies[i];auto id=ambientEmitter(AmbientKind::Wings,level,i);
   if(e.alive&&e.kind==Enemy::Kind::Wasp){loop(id,Sound::Wings,e.pos+shift,.3f,e.z+.8f);wings.push_back(id);}else std::erase_if(m_voices,[&](auto&v){return v.emitter==id;});
  }
  float machineGain=.30f;if(world.hasLift()&&game.world().hasLift())machineGain/=1.f+(game.player().z+8)*(game.player().z+8)*.1f;
  size_t index=0;for(auto emitter:world.machines())loop(ambientEmitter(AmbientKind::Machine,level,index++),Sound::Machine,emitter+shift,machineGain);
  // The map's own beds (AMBIENT loops), each while its state allows.
  index=0;for(const auto& a:world.ambients()){const auto id=ambientEmitter(AmbientKind::Authored,level,index++);
   if(a.mode==AmbientEmitter::Loop&&bankLoop(a.sound)&&(!a.state||game.state(a.state)==a.value))loop(id,a.sound,a.position+shift,a.gain,a.z<=-900?world.floorHeight(a.position.x,a.position.y)+1.5f:a.z,a.radius);
   else std::erase_if(m_voices,[&](auto&v){return v.emitter==id;});}
  // Where there is wildlife (MAP wildlife=) ponds carry frogs; a creek is many thin slices, so only every sixth
  // one runs a flowing-water loop rather than flooding the mixer.
  const bool wild=world.wildlife();
  index=0;for(const auto& basin:world.waterVolumes()){size_t slot=index++;
   bool pond=(basin.x2-basin.x1)*(basin.y2-basin.y1)>=12.f;
   if(wild&&!pond&&slot%6)continue;
   loop(ambientEmitter(AmbientKind::Water,level,slot),wild&&pond?Sound::ZoneFrogs:Sound::WaterReturn,Vec2{(basin.x1+basin.x2)*.5f,(basin.y1+basin.y2)*.5f}+shift,wild?(pond?.5f:.22f):.18f,basin.surface);}
  // A room going under.
  for(size_t i=0;i<world.dryRooms().size();++i){const auto& r=world.dryRooms()[i];const auto id=ambientEmitter(AmbientKind::Water,level,4000+i);
   if(r.moving)loop(id,Sound::WaterReturn,Vec2{(r.x1+r.x2)*.5f,(r.y1+r.y2)*.5f}+shift,.75f,r.level());else std::erase_if(m_voices,[&](auto&v){return v.emitter==id;});}
  // And hazards are heard before they are seen: camp fires crackle, anomalies hum.
  if(wild){size_t fires=0,anomalies=0;
   for(const auto& hazard:world.hazards()){Vec2 centre=Vec2{(hazard.x1+hazard.x2)*.5f,(hazard.y1+hazard.y2)*.5f}+shift;
    if(hazard.kind==Hazard::Kind::Fire)loop(ambientEmitter(AmbientKind::Fire,level,fires++),Sound::FireCrackle,centre,.55f,hazard.bottom+.4f);
    else if(hazard.kind==Hazard::Kind::Anomaly)loop(ambientEmitter(AmbientKind::Anomaly,level,anomalies++),Sound::AnomalyHum,centre,.4f,hazard.bottom+1.f);}}
  // And what has been set alight since (game/Heat.cpp), louder the bigger it burns; the three that matter most here.
  {std::array<const heat::Fire*,3> loud{};auto weight=[&](const heat::Fire& f){return f.strength*(.3f+f.half)/(1+lengthSq(Vec2{f.at.x,f.at.y}+shift-game.player().pos)*.05f);};
   for(const auto& f:game.fires()){if(f.level!=level||f.kind!=heat::Kind::Flame)continue;const heat::Fire* in=&f;for(auto& at:loud)if(in&&(!at||weight(*in)>weight(*at)))std::swap(at,in);}
   for(const auto* f:loud)if(f){const auto id=ambientEmitter(AmbientKind::Burning,level,f->seed);loop(id,Sound::FireCrackle,Vec2{f->at.x,f->at.y}+shift,std::clamp((.15f+f->half)*f->strength,.08f,.6f),f->at.z+.2f,11.f);rubs.push_back(id);}}
  // Props sliding and rolling (RigidClutter.cpp: Clutter::scrapeLevel and rollLevel, from their contacts' slide and roll
  // speeds): the bank's dragged-metal sound, looped while it moves, pitched and weighted by what the prop is made of, and
  // lower and softer for a roll's rumble than for a scrape. Gone the moment the prop is still.
  {const auto& props=game.chunkClutter(level);
   for(size_t i=0;i<props.size();++i){const auto&c=props[i];
    for(int kind=0;kind<2;++kind){const auto id=ambientEmitter(kind?AmbientKind::Roll:AmbientKind::Scrape,level,i);const float level01=c.broken||c.model<0?0.f:kind?c.rollLevel:c.scrapeLevel;
     if(level01<.02f)continue;
     float gain=.5f,pitch=1;switch(c.material()){case PropMaterial::Metal:break;case PropMaterial::Wood:gain=.42f;pitch=.72f;break;
      case PropMaterial::Glass:case PropMaterial::Ceramic:gain=.3f;pitch=1.35f;break;case PropMaterial::Plastic:case PropMaterial::Electronic:gain=.35f;pitch=.95f;break;
      default:gain=.2f;pitch=.55f;break;}
     if(kind){gain*=.8f;pitch*=.5f;}
     loop(id,Sound::OneMetalDrag,c.pos+shift,gain*level01,c.z+.05f,10.f);rubs.push_back(id);
     for(auto&v:m_voices)if(v.emitter==id)v.pitch=std::clamp(pitch*(.8f+.4f*level01),.05f,4.f);}}}
 }
 std::erase_if(m_voices,[&](const auto&v){return v.loop&&v.sound==Sound::Wings&&v.emitter>0&&std::find(wings.begin(),wings.end(),v.emitter)==wings.end();});
 // A prop's scrape or roll that was not offered this update has stopped.
 std::sort(rubs.begin(),rubs.end());
 std::erase_if(m_voices,[&](const auto&v){const auto kind=std::uint64_t(v.emitter)>>48;return v.emitter>0&&(kind==std::uint64_t(AmbientKind::Scrape)||kind==std::uint64_t(AmbientKind::Roll)||kind==std::uint64_t(AmbientKind::Burning))&&!std::binary_search(rubs.begin(),rubs.end(),v.emitter);});
 // Zone beds follow the ground under the player: wind always, louder on the
 // high cordon; birds in woods and meadows; crickets in the open; all silent
 // outside the zone.
 {float wind=0,birds=0,crickets=0;
  if(game.world().wildlife()){const auto origin=game.world().definition().origin;int kind=game.world().groundKind(game.player().pos.x+origin.x,game.player().pos.y+origin.y);
   wind=.16f+std::clamp((game.player().z-6.f)*.04f,0.f,.2f);
   birds=kind==GroundLitter?.34f:kind==GroundMud?.08f:.2f;
   crickets=kind==GroundLitter||kind==GroundGravel?.05f:.13f;}
  const std::pair<Sound,float> beds[]={{Sound::ZoneWind,wind},{Sound::ZoneForest,birds},{Sound::ZoneCrickets,crickets}};
  for(int i=0;i<3;++i){std::int64_t id=-10-i;auto it=std::find_if(m_voices.begin(),m_voices.end(),[&](auto&v){return v.emitter==id;});
   if(beds[i].second>0&&it==m_voices.end()){play({beds[i].first,{},beds[i].second,1,false},id,true);}
   else if(it!=m_voices.end()){if(beds[i].second>0)it->gain+=(beds[i].second-it->gain)*std::min(1.f,dt*.8f);else m_voices.erase(it);}}
 }
 for(auto&voice:m_voices)spatialize(voice,game,dt);
}
void AudioEngine::mix(int16_t* output,size_t frames){
 std::fill(output,output+frames*2,int16_t(0));
 for(size_t frame=0;frame<frames;++frame){float left=0,right=0,send=0;
  // Per-sample envelopes: main track fades over roughly 2 seconds, motor
  // takes over quickly, and the reactor bed arrives slowly after the impact.
  m_mainBlend+=(m_mainTarget-m_mainBlend)/(.65f*Rate);
  for(int c=1;c<AreaScores;++c)m_areaBlend[size_t(c)]+=(m_areaTarget[size_t(c)]-m_areaBlend[size_t(c)])/(.65f*Rate);
  m_reactorBlend+=(m_reactorTarget-m_reactorBlend)/(1.2f*Rate);
  m_motorBlend+=(m_motorTarget-m_motorBlend)/(.18f*Rate);
  // Alert music: a linear place, quick in and slow out, levels on equal-power curves.
  {auto toward=[](float& value,float to,float step){value=to>value?std::min(to,value+step):std::max(to,value-step);};
   toward(m_alertIn,m_alertTarget,1/((m_alertTarget>m_alertIn?AlertRise:AlertFall)*Rate));
   toward(m_alertLevel,m_alertLevelTarget,(1-EvasionLevel)/(EvasionEase*Rate));}
  const float alertGain=std::sin(m_alertIn*kPi*.5f)*m_alertLevel,scoreGain=std::cos(m_alertIn*kPi*.5f),duck=stingDuck();if(m_stingFrames>0)--m_stingFrames;
  for(auto&v:m_voices){const int area=areaCue(v.sound);const bool alert=v.sound==Sound::MusicAlert,music=alert||v.sound==Sound::Music||area>0||v.sound==Sound::ReactorMusic;
   if(m_paused&&!music)continue;const auto&s=sampleFor(v);size_t n=s.frames();if(v.cursor>=n){if(v.loop)v.cursor=std::fmod(v.cursor,double(n));else continue;}
   size_t a=size_t(v.cursor),b=a+1<n?a+1:v.loop?0:a;float frac=float(v.cursor-double(a));
   auto sample=[&](int channel){float value=s.pcm[a*s.channels+channel]*(1-frac)+s.pcm[b*s.channels+channel]*frac;
    if(v.loop&&seamlessLoop(v.sound)){size_t fade=std::min(size_t(2205),n/4);if(a>=n-fade){float blend=float(v.cursor-double(n-fade))/float(fade);size_t head=a-(n-fade);float incoming=s.pcm[head*s.channels+channel]*(1-frac)+s.pcm[(head+1)*s.channels+channel]*frac;value=value*(1-blend)+incoming*blend;}}
    return value/32768.f;};
   float blend=alert?alertGain:area>0?m_areaBlend[size_t(area)]*scoreGain:v.sound==Sound::Music?m_mainBlend*scoreGain:v.sound==Sound::ReactorMusic?m_reactorBlend:v.sound==Sound::LiftMotor?m_motorBlend:1.f;
   float gain=v.gain*(music?m_musicGain*duck:m_effectsGain)*blend;
   v.smoothLeft+=(v.left*gain-v.smoothLeft)*.0015f;v.smoothRight+=(v.right*gain-v.smoothRight)*.0015f;
   if(v.spatial){
    // A positional source has one location; baked stereo must not pull it
    // into two ears independently. Preserve stereo only for listener beds.
    float mono=s.channels==1?sample(0):(sample(0)+sample(1))*.5f;
    if(v.mask.kind>0)mono=v.mask.run(mono);
    v.filter+=(v.filterTarget-v.filter)*.0015f;
    v.filtered+=(mono-v.filtered)*v.filter;
    left+=v.filtered*v.smoothLeft;right+=v.filtered*v.smoothRight;send+=v.filtered*(v.smoothLeft+v.smoothRight)*.5f;
   }else{left+=sample(0)*v.smoothLeft;right+=sample(s.channels-1)*v.smoothRight;}
   v.cursor+=v.pitch;
   if(v.loop&&seamlessLoop(v.sound)&&v.cursor>=n)v.cursor=std::min(size_t(2205),n/4)+v.cursor-n;
  }
  // The room: what the positional voices sent comes back as its tail.
  {m_reverbWet+=(m_reverbWetTarget-m_reverbWet)*.0003f;m_reverbFeedback+=(m_reverbFeedbackTarget-m_reverbFeedback)*.0003f;
   if(!std::isfinite(send)){send=0;m_reverb.clear();}
   float tailLeft=0,tailRight=0;m_reverb.run(m_paused?0.f:send,m_reverbFeedback,tailLeft,tailRight);left+=tailLeft*m_reverbWet;right+=tailRight*m_reverbWet;}
  // One non-finite sample would poison the underwater filter for good: drop it.
  if(!std::isfinite(left)||!std::isfinite(right)){left=right=0;m_underwaterLeft=m_underwaterRight=0;m_reverb.clear();}
  m_master+=(m_targetMaster-m_master)*.002f;
  m_submerged+=(m_submergedTarget-m_submerged)*.0006f;
  m_underwaterLeft+=(left-m_underwaterLeft)*.055f;
  m_underwaterRight+=(right-m_underwaterRight)*.055f;
  left+=m_submerged*(m_underwaterLeft-left);
  right+=m_submerged*(m_underwaterRight-right);
  // Smooth limiter leaves headroom when footsteps, music and several attacks overlap.
  output[frame*2]=int16_t(std::tanh(left*.8f)*m_master*30000);output[frame*2+1]=int16_t(std::tanh(right*.8f)*m_master*30000);
 }
 std::erase_if(m_voices,[&](auto&v){return !v.loop&&v.cursor>=sampleFor(v).frames();});
}
void AudioEngine::run(){
 while(!m_stop){for(auto&buffer:m_buffers)if(!(buffer.header.dwFlags&WHDR_INQUEUE)){
   {std::lock_guard lock(m_mutex);mix(buffer.pcm.data(),Block);}
   if(waveOutWrite(m_device,&buffer.header,sizeof(WAVEHDR))!=MMSYSERR_NOERROR){m_stop=true;break;}
  }WaitForSingleObject(m_wake,10);
 }
}
bool AudioEngine::testLiftMix(){
 AudioEngine audio(false);auto game=Game::mapInspection({12,11},kPi*.5f,0,3,false,0,true);
 std::ofstream report("lift-audio-test.txt");std::vector<int16_t> output;
 auto block=[&](){audio.update(game);std::array<int16_t,1470> samples{};audio.mix(samples.data(),735);output.insert(output.end(),samples.begin(),samples.end());};
 for(int i=0;i<120;++i){game.update({},1.f/60);block();}
 game=Game::liftInspection(0);bool creak=false,snap=false,crash=false;
 for(int i=0;i<3300;++i){game.update({},1.f/60);block();
  for(auto&e:game.sounds()){creak|=e.sound==Sound::LiftCreak;snap|=e.sound==Sound::LiftSnap;crash|=e.sound==Sound::LiftCrash;}
  if(i==240){if(audio.m_mainBlend>.01f||audio.m_motorBlend<.7f)return false;report<<"Main OST fades out; lift motor takes over: PASS\n";}
 }
 if(!creak||!snap||!crash||audio.m_reactorBlend<.95f||audio.m_motorBlend>.001f||audio.m_mainBlend>.001f)return false;
 report<<"Creak, snap, crash and sinister reactor music transition: PASS\n";
 size_t reactorVoices=0;for(auto&v:audio.m_voices)reactorVoices+=v.sound==Sound::ReactorMusic;
 if(reactorVoices!=1)return false;
 InputState muteMusic{};muteMusic.music=true;game.update(muteMusic,1.f/60);audio.update(game);
 if(audio.m_musicGain!=0||audio.m_effectsGain==0)return false;
 report<<"One reactor loop; music toggle preserves effects: PASS\n";
 // Restart restores the map's own score: the original track, or its area cue.
 game.restart();audio.update(game);{const int cue=int(game.world().definition().musicCue);
  if((cue==0?audio.m_mainTarget!=1:audio.m_areaTarget[size_t(cue)]!=1)||audio.m_reactorTarget!=0||audio.m_motorTarget!=0)return false;}
 report<<"Restart restores the map's score: PASS\n";
 std::ofstream file("lift-audio-preview.wav",std::ios::binary);uint32_t bytes=uint32_t(output.size()*2),riff=bytes+36,fmt=16,rate=Rate,byteRate=Rate*4;uint16_t pcm=1,channels=2,align=4,bits=16;
 auto write=[&](auto v){file.write(reinterpret_cast<const char*>(&v),sizeof(v));};
 file.write("RIFF",4);write(riff);file.write("WAVEfmt ",8);write(fmt);write(pcm);write(channels);write(rate);write(byteRate);write(align);write(bits);file.write("data",4);write(bytes);file.write(reinterpret_cast<const char*>(output.data()),bytes);
 return true;
}
bool AudioEngine::test(bool full){
 std::ofstream diagnostic("audio-validation.txt");auto failure=[&](const char* reason){diagnostic<<"FAIL: "<<reason<<'\n';return false;};
 diagnostic<<(full?"full":"smoke")<<" audio test\n";
 // The old -2000-map*100 water IDs collided with machine IDs ten maps later.
 auto waterKey=ambientEmitter(AmbientKind::Water,5,0),machineKey=ambientEmitter(AmbientKind::Machine,15,0);
 if(waterKey==machineKey||emitterInChunk(waterKey,15)||!emitterInChunk(waterKey,5))return failure("ambient emitter namespace collision");
 // Masks: a bare face passes speech unchanged; a respirator and a sealed hood
 // cut treble and rumble progressively. Measured on two pure tones.
 {auto energy=[](int kind,float freq){MaskFilter mask;configureMask(mask,kind);double sum=0;
   for(int i=0;i<44100;++i){float y=mask.kind>0?mask.run(std::sin(6.2831853f*freq*i/44100.f)):std::sin(6.2831853f*freq*i/44100.f);if(i>4410)sum+=y*y;}return sum;};
  double bare=energy(0,6000),respirator=energy(2,6000),sealed=energy(3,6000),lowRespirator=energy(2,120),lowBare=energy(0,120);
  diagnostic<<"Mask 6 kHz energy bare/respirator/sealed "<<bare<<'/'<<respirator<<'/'<<sealed<<"; 120 Hz bare/respirator "<<lowBare<<'/'<<lowRespirator<<'\n';
  if(!(respirator<bare*.25&&sealed<respirator&&lowRespirator<lowBare*.25))return failure("speech masks do not muffle by model");
  if(maskForVisual(ActorVisual::Worker)!=3||maskForVisual(ActorVisual::CleanupEngineer)!=0||maskForVisual(ActorVisual::Cleanup)!=2||maskForVisual(ActorVisual::LabTech)!=2||maskForVisual(ActorVisual::FemaleDoctor)!=0)return failure("mask choice does not follow the model");}
 AudioEngine audio(false);auto game=Game::validationScene(Enemy::Kind::Brute);
 if(audio.m_speech.size()!=NpcVoiceClips.size())return failure("NPC voice bank count");
 for(size_t i=0;i<audio.m_speech.size();++i){const auto&clip=audio.m_speech[i];
  if(std::fabs(double(clip.frames())/Rate-NpcVoiceClips[i].seconds)>.15||std::none_of(clip.pcm.begin(),clip.pcm.end(),[](int16_t p){return std::abs(int(p))>500;}))return failure("NPC voice silent or truncated");}
 {
  AudioEngine voices(false);voices.m_voices.clear();SoundEvent event{Sound::WorkerDying};event.speech=0;event.speaker=1;event.speechPriority=1;voices.play(event);voices.play(event);
  if(std::count_if(voices.m_voices.begin(),voices.m_voices.end(),[](const auto&v){return v.speech>=0;})!=1)return failure("same-speaker voice overlap");
  event.speaker=2;voices.play(event);event.speaker=3;event.speechPriority=2;voices.play(event);
  if(std::count_if(voices.m_voices.begin(),voices.m_voices.end(),[](const auto&v){return v.speech>=0;})!=2)return failure("NPC speech concurrency cap");
  std::vector<int16_t> mixed(Rate*2*3);voices.mix(mixed.data(),Rate*3);
  if(std::none_of(mixed.begin(),mixed.end(),[](int16_t p){return std::abs(int(p))>300;}))return failure("NPC speech mixer output");
  voices.m_voices.clear();std::vector<int16_t> audition;
  for(int role=1;role<=7;++role){size_t clip=0;while(clip<NpcVoiceClips.size()&&NpcVoiceClips[clip].role!=role)++clip;if(clip==NpcVoiceClips.size())return failure("missing voice role");
   event.speaker=size_t(role);event.speech=int(clip);event.speechPriority=1;voices.play(event);size_t frames=voices.m_speech[clip].frames()+Rate/3;
   std::vector<int16_t> rendered(frames*2);voices.mix(rendered.data(),frames);audition.insert(audition.end(),rendered.begin(),rendered.end());}
  if(!writeVoicePreview(audition))return failure("NPC voice audition export");
 }
 // Synthetic alternating stereo channels prove the real mixer collapses
 // positional stereo and that obstruction removes treble without muting bass.
 {
  AudioEngine probe(false);probe.m_voices.clear();probe.m_musicGain=0;
  auto& sample=probe.m_samples[size_t(Sound::JunkMetal)];sample.channels=2;
  sample.pcm.resize(Rate*2);
  auto render=[&](bool spatial,float pole,float frequency,bool opposing){
   for(int i=0;i<Rate;++i){auto value=int16_t(5000*std::sin(kTwoPi*frequency*i/Rate));sample.pcm[i*2]=value;sample.pcm[i*2+1]=opposing?-value:value;}
   probe.m_voices.clear();probe.play({Sound::JunkMetal,{},1,1,spatial});
   auto& v=probe.m_voices.back();v.filter=v.filterTarget=pole;
   std::vector<int16_t> output(Rate*2);probe.mix(output.data(),Rate);
   double energy=0;for(size_t i=Rate;i<output.size();++i)energy+=double(output[i])*output[i];return energy;
  };
  if(render(true,1,1000,true)!=0||render(false,1,1000,true)<1e8)return failure("positional stereo collapse or nonspatial stereo preservation");
  float blockedPole=1-std::exp(-kTwoPi*900.f/Rate);
  double low=render(true,blockedPole,120,false)/render(true,1,120,false);
  double high=render(true,blockedPole,8000,false)/render(true,1,8000,false);
  if(low<.9||high>.03)return failure("wall filter bass preservation or treble attenuation");
  diagnostic<<"Spatial stereo resolves to one emitter; nonspatial stereo preserved. Wall filter energy ratios bass "<<low<<" treble "<<high<<": PASS\n";
 }
 {
  AudioEngine demo(false);demo.m_voices.clear();demo.m_musicGain=0;
  std::vector<int16_t> audition;
  // Four two-second sections: clear left, blocked left, clear right,
  // blocked right. Same machine recording and level before wall attenuation.
  for(int section=0;section<4;++section){
   demo.m_voices.clear();demo.play({Sound::Machine,{},.4f,1,true},0,true);
   auto& v=demo.m_voices.back();bool blocked=section%2!=0;
   v.left=section<2?.9f:.1f;v.right=section<2?.1f:.9f;
   if(blocked){v.left*=.32f;v.right*=.32f;}
   v.filter=v.filterTarget=blocked?1-std::exp(-kTwoPi*900.f/Rate):1.f;
   std::vector<int16_t> part(Rate*4);demo.mix(part.data(),Rate*2);
   audition.insert(audition.end(),part.begin(),part.end());
  }
  if(!writeVoicePreview(audition,"spatial-wall-preview.wav"))return failure("spatial wall preview export");
  demo.m_voices.clear();for(int i=0;i<48;++i){demo.play({Sound::Machine,{},.01f,1,true},0,true);auto& v=demo.m_voices.back();v.filter=v.filterTarget=.15f;}
  std::array<int16_t,Block*2> block{};for(int i=0;i<16;++i)demo.mix(block.data(),Block);
  auto begin=std::chrono::steady_clock::now();for(int i=0;i<256;++i)demo.mix(block.data(),Block);
  double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count()/256;
  diagnostic<<"48 spatial loop mixer stress: "<<ms<<" ms per 512-frame block (11.61 ms output); wall demo exported.\n";
 }
 diagnostic<<"All "<<audio.m_speech.size()<<" NPC takes decode with expected duration and signal; mixer replacement and two-speaker cap: PASS\n";
 const auto& worker=audio.m_samples[size_t(Sound::WorkerDying)];
 if(worker.channels!=2||worker.frames()<Rate*9.3||worker.frames()>Rate*9.5||std::none_of(worker.pcm.begin(),worker.pcm.end(),[](int16_t p){return std::abs(int(p))>500;}))return failure("worker compressed WAV missing, silent or truncated");
 diagnostic<<"Original 22.05 kHz IMA ADPCM worker voice decodes to full 44.1 kHz mixer audio: PASS\n";
 // Small asset-free rooms isolate elevation from attenuation and chunk transforms.
 {
  auto scene=[](bool deck=false,bool joined=false,bool remoteWall=false,int gate=0){
   auto campaign=std::make_shared<CustomCampaign>();campaign->name="Audio height validation";campaign->key=781432;
   for(int level=0;level<(joined?2:1);++level){auto map=std::make_shared<AuthoredMapData>();map->name="Audio room";
    map->definition={{float(level*24),0},joined?Vec2{22.5f,6.5f}:Vec2{6.5f,6.5f},0,Environment::Interior,false,12,.3f,51};
    map->definition.spawnYaw=0;
    AuthoredLayerData layer;for(auto&row:layer.rows)row=std::string(24,'.');map->layers.push_back(layer);
    map->openEast=joined&&level==0;map->openWest=joined&&level==1;
    if(deck)map->structures.push_back({0,0,24,24,3,3.04f});
    if(remoteWall&&level==1)map->structures.push_back({1,4,1.1f,9,0,8});
    if(gate)map->doors.push_back({5,8,8,gate==2?1.f:0.f,gate==2});
    campaign->maps.push_back(map);
   }return Game(campaign);
  };
  AudioEngine spatial(false);auto room=scene();float eye=room.player().z+room.player().eye;
  Voice flat{Sound::JunkMetal};flat.spatial=true;flat.position=room.player().pos+Vec2{3,0};flat.z=eye;
  Voice legacy=flat;legacy.z=std::numeric_limits<float>::quiet_NaN();Voice elevated=flat;elevated.z=eye+6;
  spatial.spatialize(flat,room,1);spatial.spatialize(legacy,room,1);spatial.spatialize(elevated,room,1);
  float expected=std::pow(1-std::sqrt(45.f)/elevated.radius,2.f)*std::sqrt(.5f);
  diagnostic<<"Elevation fixture yaw "<<room.player().angle<<" eye "<<eye<<" flat "<<flat.left<<" legacy "<<legacy.left<<" elevated "<<elevated.left<<" expected "<<expected<<" occlusion "<<elevated.occlusion<<'\n';
  if(std::fabs(elevated.left-expected)>.0001f||elevated.left>=flat.left||std::fabs(legacy.left-flat.left)>.0001f)return failure("3D attenuation or legacy unspecified height");
  diagnostic<<"Elevated voices attenuate by true 3D distance; unspecified height retains planar attenuation: PASS\n";
  auto stacked=scene(true);Voice screened=elevated;screened.occlusion=1;spatial.spatialize(screened,stacked,1);
  diagnostic<<"Deck occlusion "<<screened.occlusion<<" screened gain "<<screened.left<<'\n';
  if(screened.occlusion>.33f||screened.left>=elevated.left*.34f)return failure("thin intervening floor does not occlude elevated sound");
  Voice overhead=elevated;overhead.position=room.player().pos;spatial.spatialize(overhead,room,1);
  if(!std::isfinite(overhead.left)||std::fabs(overhead.left-overhead.right)>.0001f)return failure("vertical-only sound pan");
  diagnostic<<"Four-centimetre floor occludes an elevated emitter; directly overhead stereo remains finite and centered: PASS\n";
  auto closed=scene(false,false,false,1),opened=scene(false,false,false,2);Voice door=flat;door.position={6.5f,10.5f};door.z=eye+.6f;
  spatial.spatialize(door,closed,1);Voice clearDoor=door;clearDoor.occlusion=1;spatial.spatialize(clearDoor,opened,1);
  diagnostic<<"Door occlusion closed "<<door.occlusion<<" opened "<<clearDoor.occlusion<<'\n';
  if(door.filterTarget>.14f||clearDoor.filterTarget<.99f)return failure("door spectral occlusion does not follow geometry");
  if(door.occlusion>.33f||clearDoor.occlusion<.99f)return failure("door state or interpolated height occlusion");
  diagnostic<<"Closed/open doors attenuate interpolated-height sound rays while preserving the smooth envelope: PASS\n";
  Voice inaudible=elevated;inaudible.z=eye+30;inaudible.occlusion=.7f;spatial.spatialize(inaudible,stacked,1);
  Voice silent=door;silent.gain=0;silent.occlusion=.7f;spatial.spatialize(silent,closed,1);
  if(inaudible.left!=0||inaudible.right!=0||inaudible.occlusion!=.7f||silent.left!=0||silent.right!=0||silent.occlusion!=.7f)return failure("inaudible spatial voices still trace occlusion geometry");
  diagnostic<<"Zero-gain and out-of-radius voices skip occlusion geometry without advancing the retained envelope: PASS\n";
  spatial.m_voices.clear();spatial.play({Sound::JunkMetal,flat.position,.8f,1,true,17,elevated.z});
  if(spatial.m_voices.back().z!=elevated.z)return failure("play drops captured sound height");
  Voice centered{Sound::JunkMetal};centered.z=elevated.z;spatial.spatialize(centered,room);
  if(centered.left!=1||centered.right!=1||centered.z!=elevated.z)return failure("nonspatial sound is no longer listener centered");
  auto joined=scene(false,true),blockedJoin=scene(false,true,true);Voice remote=flat;remote.position={27.5f,6.5f};remote.z=eye+3;
  spatial.spatialize(remote,joined,1);Voice occluded=remote;occluded.occlusion=1;spatial.spatialize(occluded,blockedJoin,1);
  diagnostic<<"Joined chunk occlusion open "<<remote.occlusion<<" blocked "<<occluded.occlusion<<'\n';
  if(remote.occlusion<.99f||occluded.occlusion>.33f)return failure("remote chunk geometry uses incorrect ray coordinates");
  spatial.update(joined);spatial.play({Sound::JunkMetal,remote.position,.8f,1,true,17,remote.z});
  auto next=joined.chunkView(1);spatial.update(next);auto emitted=std::find_if(spatial.m_voices.begin(),spatial.m_voices.end(),[](const auto&v){return v.sound==Sound::JunkMetal;});
  if(emitted==spatial.m_voices.end()||emitted->z!=remote.z||length(emitted->position-Vec2{3.5f,6.5f})>.001f)return failure("chunk handoff drops or offsets sound height");
  diagnostic<<"Playback keeps captured height, nonspatial cues remain centered, and chunk handoffs transform XY without changing Z: PASS\n";
  diagnostic<<"Remote chunk structures occlude interpolated-height rays in their own local coordinates: PASS\n";
  auto wasp=Game::validationScene(Enemy::Kind::Wasp);spatial.update(wasp);auto wings=std::find_if(spatial.m_voices.begin(),spatial.m_voices.end(),[](const auto&v){return v.sound==Sound::Wings;});
  if(wings==spatial.m_voices.end()||std::fabs(wings->z-(wasp.enemies()[0].z+.8f))>.001f)return failure("wasp loop loses body center elevation");
  for(const auto&v:spatial.m_voices)if(v.sound==Sound::Machine&&std::isfinite(v.z))return failure("legacy machine loop gains an invented elevation");
  diagnostic<<"Wasp loops use body-center elevation; static machine loops retain unspecified height: PASS\n";
 }
 // Area score: every campaign map plays its own cue's loop (the original
 // track for Default), one voice per score, and a loop keeps its place across
 // the seams within its area instead of restarting.
 // Smoke: one visit per cue plus a few seam pairs; full: every map with 1 s of mix.
 {
  AudioEngine district(false);std::array<int16_t,Rate*2> block{};
  for(int c=1;c<AreaScores;++c)if(district.m_samples[size_t(areaSound(c))].frames()<Rate*20)return failure("area score track missing or truncated");
  std::array<bool,AreaScores> used{};std::array<int,AreaScores> firstOfCue;firstOfCue.fill(-1);int scored=0,silent=0;
  std::vector<std::pair<int,int>> seams;
  for(int level=0;level<CampaignChunkCount;++level){
   const int cue=int(game.chunkView(level).world().definition().musicCue);
   if(cue>=0&&cue<AreaScores){used[size_t(cue)]=true;if(firstOfCue[size_t(cue)]<0)firstOfCue[size_t(cue)]=level;}
   if(level+1<CampaignChunkCount){const int next=int(game.chunkView(level+1).world().definition().musicCue);
    if(cue>0&&cue<AreaScores&&cue==next)seams.push_back({level,level+1});}
  }
  auto visit=[&](int level,double& cursor,int& heard,bool checkSeam)->bool{
   auto view=game.chunkView(level);district.update(view);district.mix(block.data(),Rate);
   const int cue=int(view.world().definition().musicCue);
   if(view.world().hasLift()&&view.world().liftPhase()!=World::LiftPhase::Ready)return true;
   if(cue==int(MusicCue::Silence)){++silent;if(district.m_mainTarget!=0||std::any_of(district.m_areaTarget.begin(),district.m_areaTarget.end(),[](float t){return t>0;}))return failure("a silent map plays a score");cursor=-1;return true;}
   if(cue==0?district.m_mainTarget!=1:(district.m_areaTarget[size_t(cue)]!=1||district.m_mainTarget!=0))return failure("area score coverage");
   if(cue==0)return true;++scored;
   int count=0;for(const auto&v:district.m_voices)if(v.sound==areaSound(cue)){++count;
    if(checkSeam&&cursor>=0){const bool wrapped=cursor+double(level-heard)*Rate>=double(district.m_samples[size_t(areaSound(cue))].frames());
     if(v.cursor<=cursor&&!wrapped){diagnostic<<"Chunk "<<level<<" cue "<<cue<<" cursor "<<v.cursor<<" after "<<cursor<<" at chunk "<<heard<<" of "<<district.m_samples[size_t(areaSound(cue))].frames()<<" frames\n";return failure("area score restarts at a seam");}}
    cursor=v.cursor;heard=level;}
   if(count!=1)return failure("duplicated area score voice");return true;
  };
  if(full){
   std::array<double,AreaScores> cursor;cursor.fill(-1);std::array<int,AreaScores> heard;heard.fill(0);
   for(int level=0;level<CampaignChunkCount;++level){const int cue=int(game.chunkView(level).world().definition().musicCue);
    if(!visit(level,cue>0&&cue<AreaScores?cursor[size_t(cue)]:cursor[0],cue>0&&cue<AreaScores?heard[size_t(cue)]:heard[0],true))return false;}
  }else{
   for(int c=0;c<AreaScores;++c)if(firstOfCue[size_t(c)]>=0){double cursor=-1;int heard=0;if(!visit(firstOfCue[size_t(c)],cursor,heard,false))return false;}
   const int seamLimit=std::min(int(seams.size()),3);
   for(int i=0;i<seamLimit;++i){double cursor=-1;int heard=0;
    if(!visit(seams[size_t(i)].first,cursor,heard,false)||!visit(seams[size_t(i)].second,cursor,heard,true))return false;}
   if(silent==0)for(int level=0;level<CampaignChunkCount;++level)if(int(game.chunkView(level).world().definition().musicCue)==int(MusicCue::Silence)){double cursor=-1;int heard=0;if(!visit(level,cursor,heard,false))return false;break;}
  }
  if(std::count(used.begin(),used.end(),true)<8)return failure("campaign soundtrack lacks variety");
  district.update(game);if(game.world().definition().musicCue==MusicCue::Default&&district.m_mainTarget!=1)return failure("original soundtrack return");
  diagnostic<<"Area score ("<<(full?"full":"smoke")<<"): "<<scored<<" scored visits, "<<std::count(used.begin(),used.end(),true)<<" distinct scores, loops carry on across seams: PASS\n";
 }
 const int mixFrames=full?720:240;
 std::vector<int16_t> output;output.reserve(size_t(Rate*2)*(full?12:4));size_t maxVoices=0;double energy=0;
 for(int frame=0;frame<mixFrames;++frame){InputState input{};input.forward=frame<95;input.back=frame>=95&&frame<185;input.jump=frame==125;input.fire=frame==220||frame==280||(full&&(frame==340||frame==400));game.update(input,1.f/60.f);audio.update(game);
  if(frame==(full?450:200))audio.play({Sound::WaspAttack,game.player().pos+Vec2{0,2},.8f,1,true});
  if(frame==(full?510:210))audio.play({Sound::SpiderDeath,game.player().pos+Vec2{0,-2},.8f,1,true});
  if(frame==(full?560:220))audio.play({Sound::JunkMetal,game.player().pos+Vec2{0,2},.8f,1,true});
  if(full&&frame==610)audio.play({Sound::JunkGlass,game.player().pos+Vec2{0,-2},.8f,1,true});
  if(full&&frame==660)audio.play({Sound::JunkSoft,game.player().pos+Vec2{1,0},.8f,1,true});
  for(auto&v:audio.m_voices)audio.spatialize(v,game);
  maxVoices=std::max(maxVoices,audio.m_voices.size());std::array<int16_t,1470> block;audio.mix(block.data(),735);for(auto v:block)energy+=double(v)*v;output.insert(output.end(),block.begin(),block.end());
 }
 // Positional cues must favor the correct speaker and decay with distance.
 Voice right{Sound::WaspCall};right.spatial=true;right.position=game.player().pos+Vec2{0,2};audio.spatialize(right,game);
 Voice distantVoice=right;distantVoice.position=game.player().pos+Vec2{0,15};audio.spatialize(distantVoice,game);
 diagnostic<<"Spatial gains "<<right.left<<' '<<right.right<<" distant "<<distantVoice.right<<" voices "<<maxVoices<<" energy "<<energy<<'\n';
 // Smoke mixes ~3 s; full mixes 12 s. Energy floor scales with length.
 if(right.right<=right.left||distantVoice.right>=right.right||maxVoices<4||energy<(full?1e8:3e7))return failure("spatial direction, attenuation, overlap or mix energy");
 Voice machine{Sound::Machine};machine.spatial=true;machine.position={4.f,10.5f};float previous=-1,maxChange=0;
 const int orbitSteps=full?720:72;
 auto orbit=Game::mapInspection({5.5f,10.5f},0);
 for(int i=0;i<orbitSteps;++i){float angle=i*kTwoPi/float(orbitSteps);orbit.inspectAt({4.f+std::cos(angle)*1.5f,10.5f+std::sin(angle)*1.5f},angle+kPi*.5f);
  audio.spatialize(machine,orbit);float total=machine.left+machine.right;
  if(!std::isfinite(total))return failure("nonfinite machine spatial gain");if(previous>=0)maxChange=std::max(maxChange,std::fabs(total-previous));previous=total;
 }if(maxChange>.08f)return failure("machine orbit gain discontinuity");
 auto machines=game.world().machines();for(size_t i=0;i<machines.size();++i)for(size_t j=i+1;j<machines.size();++j)if(length(machines[i]-machines[j])<1.01f)return failure("duplicate machine emitters");
 auto coolant=Game::mapInspection({12,9},0,0,5,false,-9,true);audio.update(coolant);
 auto channel=World(5).waterVolumes().front();Vec2 deep{(channel.x1+channel.x2)*.5f,(channel.y1+channel.y2)*.5f};
 auto submerged=Game::mapInspection(deep,0,0,5,false,channel.bed,true);InputState duck{};duck.crouch=true;
 for(int i=0;i<30;++i)submerged.update(duck,1.f/60.f);
 audio.update(submerged);if(audio.m_submergedTarget<.5f)return failure("underwater fixture camera is above water");
 audio.update(coolant);if(audio.m_submergedTarget>.5f)return failure("dry camera remains submerged");
 int waterVoices=0;for(const auto& voice:audio.m_voices)waterVoices+=voice.sound==Sound::WaterReturn;
 for(const auto& voice:audio.m_voices)if(voice.sound==Sound::WaterReturn&&!std::isfinite(voice.z))return failure("water loop has no surface elevation");
 int expectedWaterVoices=0;for(int level=0;level<coolant.chunkCount();++level)if(coolant.chunkResident(level))expectedWaterVoices+=int(coolant.chunkView(level).world().waterVolumes().size());
 if(waterVoices!=expectedWaterVoices)return failure("water voice count differs from resident authored volumes");
 game=Game::validationScene(Enemy::Kind::Brute);audio.update(game);
 for(const auto& voice:audio.m_voices)if(voice.sound==Sound::WaterReturn)return failure("water voices survive world change");
 std::ofstream("generator-audio-test.txt")<<"Generator orbit: finite stereo gains, no duplicate machine emitters, maximum gain change "<<maxChange<<"; 50 ms seamless loop crossfade enabled.\n";
 audio.m_targetMaster=0;std::vector<int16_t> mute(Rate*2);audio.mix(mute.data(),Rate);
 for(size_t i=mute.size()-200;i<mute.size();++i)if(mute[i]!=0)return false;
 std::ofstream file("audio-preview.wav",std::ios::binary);uint32_t bytes=uint32_t(output.size()*2),riff=bytes+36,fmtSize=16,rate=Rate,byteRate=Rate*4;uint16_t pcm=1,channels=2,align=4,bits=16;
 auto write=[&](auto value){file.write(reinterpret_cast<const char*>(&value),sizeof(value));};
 file.write("RIFF",4);write(riff);file.write("WAVEfmt ",8);write(fmtSize);write(pcm);write(channels);write(rate);write(byteRate);write(align);write(bits);file.write("data",4);write(bytes);file.write(reinterpret_cast<const char*>(output.data()),bytes);
 std::ofstream("audio-test.txt")<<"Loaded "<<audio.m_samples.size()<<" embedded samples.\n"<<(full?"full":"smoke")<<" gameplay mix ("<<mixFrames<<" frames); peak voices: "<<maxVoices<<"\nStereo direction, distance attenuation, overlap, mute and PCM output: PASS\n";
 return bool(file);
}
// Alert / Evasion music: a loop no map plays as its score, the fade curve
// through ALERT -> EVASION -> CAUTION -> none, a re-alert inside the fall, the
// sting's duck, a real guard's '!' taking the score over, and peace leaving it
// alone. Writes alert-music-preview.wav to listen to.
bool AudioEngine::testAlertMusic(){
 std::ofstream report("alert-music-test.txt");int checks=0,failed=0;
 auto check=[&](bool ok,const std::string&text){++checks;failed+=!ok;report<<(ok?"PASS ":"FAIL ")<<text<<'\n';report.flush();};
 auto ms=[](int blocks){return std::to_string(blocks*10)+" ms";};
 const int dark=int(MusicCue::Darkness);
 AudioEngine audio(false);
 // Told apart by their decoded audio, not their names: the same file packed twice would be caught.
 {const auto&loop=audio.m_samples[size_t(Sound::MusicAlert)].pcm;auto same=[&](Sound s){return audio.m_samples[size_t(s)].pcm==loop;};
  auto game=Game::validationScene(Enemy::Kind::Brute);std::string heard;std::array<bool,AreaScores> chapter{};
  for(int level=0;level<CampaignChunkCount;++level){const int cue=int(game.chunkView(level).world().definition().musicCue);if(cue>=AreaScores)continue;   // held in silence
   if(same(cue?areaSound(cue):Sound::Music))heard+=" "+std::to_string(level);if(level<=67||level==PrologueChunk)chapter[size_t(cue)]=true;}
  check(loop.size()>size_t(Rate*2*30)&&heard.empty()&&!same(Sound::ReactorMusic),"The alert loop ("+std::to_string(loop.size()/2/Rate)+" s) is no map's area score"+(heard.empty()?std::string():", but maps"+heard+" play it"));
  const int chapterOneScores=int(MusicCue::Research);
  check(std::count(chapter.begin(),chapter.begin()+chapterOneScores,true)==chapterOneScores,"Chapter 1 already plays every score up to Chapter 2's, so the alert loop is one of its own");}
 // Played twice round, through the wrap's crossfade as mix plays it: three whole
 // phrases a lap, and no rest left in them (the quietest 50 ms near the rest of it).
 {const auto&s=audio.m_samples[size_t(Sound::MusicAlert)];const size_t n=s.frames(),fade=std::min(size_t(2205),n/4),length=2*n-fade,window=Rate/20;
  auto mono=[&](size_t c){float v=(s.pcm[c*2]+s.pcm[c*2+1])*.5f;if(c>=n-fade){const float b=float(c-(n-fade))/fade;const size_t h=c-(n-fade);v=v*(1-b)+(s.pcm[h*2]+s.pcm[h*2+1])*.5f*b;}return v;};
  std::vector<float> level;for(size_t at=0;at+window<=length;at+=window/2){double sum=0;for(size_t p=at;p<at+window;++p){const double v=mono(p<n?p:p-n+fade);sum+=v*v;}level.push_back(float(10*std::log10(sum/window+1)));}
  auto sorted=level;std::sort(sorted.begin(),sorted.end());const float middle=sorted[sorted.size()/2],dip=middle-sorted.front(),lap=float(n-fade)/Rate;
  check(dip<12&&std::fabs(lap-3*AlertPhrase)<.05f,"The alert loop laps every "+std::to_string(lap).substr(0,5)+" s (three phrases) and its rests are filled: its quietest 50 ms is "+std::to_string(dip).substr(0,4)+" dB under its middle level (the bare track's is 18)");}
 // The bunk room by the lockers (map 59, Darkness): its score set up by a real update, then the alarm driven by hand.
 auto room=Game::mapInspection({17.4f,15.25f},kPi*.5f,0,59);audio.update(room);
 std::array<int16_t,882> block{};
 // Voices are looked up afresh each time: playing one can move the others.
 auto voice=[&](std::int64_t id)->Voice*{for(auto&v:audio.m_voices)if(v.emitter==id)return &v;return nullptr;};
 auto cursor=[&](std::int64_t id){auto v=voice(id);return v?v->cursor:-1.;};
 auto score=[&]{return std::cos(audio.m_alertIn*kPi*.5f);};
 auto loud=[&]{return std::sin(audio.m_alertIn*kPi*.5f)*audio.m_alertLevel;};
 // 10 ms blocks, the alarm re-read before each as update does every frame; returns the blocks until done().
 auto run=[&](int alarm,int most,auto done,const char* curve=nullptr){int n=0;audio.alertScore(alarm);
  while(n<most&&!done()){audio.mix(block.data(),441);audio.alertScore(alarm);++n;
   if(curve&&n%5==0)report<<"  "<<curve<<' '<<n*10<<" ms: alert "<<loud()<<" score "<<score()<<'\n';}
  return n;};
 check(voice(AreaEmitter-dark)&&audio.m_areaBlend[size_t(dark)]==1&&!voice(AlertEmitter),"Map 59 plays Darkness and no alert loop while nobody has the player");
 run(0,100,[]{return false;});audio.alertScore(Game::CautionMs);
 check(!voice(AlertEmitter)&&audio.m_alertTarget==0&&score()==1,"Caution with no hunt behind it, and peace, leave the area score alone");
 const double areaCursor=cursor(AreaEmitter-dark);int calls=0;float at100=0;
 int in=run(Game::AlarmAlert,200,[&]{if(calls++==10)at100=loud();return audio.m_alertIn>=1;},"ALERT");
 check(in>=39&&in<=41&&voice(AlertEmitter)&&voice(AlertEmitter)->sound==Sound::MusicAlert&&voice(AlertEmitter)->gain==AlertTrim&&cursor(AlertEmitter)<Rate*.5&&score()<.001f&&loud()>.999f&&at100>.35f,
  "ALERT: the loop in from a phrase's downbeat and Darkness out in "+ms(in)+", equal power, the loop at "+std::to_string(at100).substr(0,4)+" after 100 ms");
 check(cursor(AreaEmitter-dark)>areaCursor,"Darkness keeps its place under the alert loop");
 double alertCursor=cursor(AlertEmitter);
 int ease=run(Game::AlarmEvasion,300,[&]{return audio.m_alertLevel<=EvasionLevel;});
 check(ease>=99&&ease<=101&&audio.m_alertIn==1&&cursor(AlertEmitter)>alertCursor&&std::fabs(loud()-EvasionLevel)<.001f,"EVASION keeps the loop going, eased to "+std::to_string(EvasionLevel).substr(0,4)+" over "+ms(ease));
 run(Game::AlarmEvasion,200,[]{return false;});
 float last=loud();bool falling=true;
 int fall=run(Game::CautionMs,600,[&]{falling&=loud()<=last;last=loud();return audio.m_alertIn<=0;},"CAUTION");audio.alertScore(Game::CautionMs);
 check(fall>=299&&fall<=301&&falling&&!voice(AlertEmitter)&&score()==1,"CAUTION hands back to Darkness over "+ms(fall)+", the loop only ever falling, and lets it go");
 run(0,100,[]{return false;});
 check(!voice(AlertEmitter)&&score()==1,"Peace after Caution: the area score alone");
 // Seen again inside the fall: the same loop climbs back from where it is.
 run(Game::AlarmAlert,100,[&]{return audio.m_alertIn>=1;});run(Game::CautionMs,150,[]{return false;});
 alertCursor=cursor(AlertEmitter);const float half=audio.m_alertIn;
 int back=run(Game::AlarmAlert,100,[&]{return audio.m_alertIn>=1;});
 check(std::fabs(half-.5f)<.01f&&back>=19&&back<=21&&cursor(AlertEmitter)>alertCursor,"Seen again half way out, the loop climbs back in "+ms(back)+" without restarting");
 run(0,400,[&]{return audio.m_alertIn<=0;});audio.alertScore(0);
 // The sting: every score ducked 6 dB through its body, back by its tail.
 {audio.duckForSting();const float at=audio.stingDuck();int n=0;float held=0;while(audio.m_stingFrames>0&&n<200){if(n<int(StingHold*100))held=std::max(held,audio.stingDuck());audio.mix(block.data(),441);++n;}
  check(at==1-StingDuck&&held==1-StingDuck&&audio.stingDuck()==1&&n>=84&&n<=86,"A detection sting ducks the music "+std::to_string(StingDuck).substr(0,4)+" for "+ms(int(StingHold*100))+", back in "+ms(n));}
 // A real guard's '!': the sting ducks the score, ALERT brings the loop in; peace in a scene without guards.
 {auto map=std::make_shared<AuthoredMapData>();map->name="Alert music room";map->definition={{0,0},{8.5f,6.5f},0,Environment::Interior,false,8,.3f,42};map->definition.musicCue=MusicCue::Darkness;
  AuthoredLayerData layer;for(auto&row:layer.rows)row=std::string(24,'.');map->layers.push_back(layer);
  TimedSequence timer;timer.timerState=stateId("alert_music_clock");timer.finishState=stateId("alert_music_done");timer.soundIntervalMs=0;map->timedSequences.push_back(timer);
  ActorTrack t;t.timerState=timer.timerState;t.keys={{0,{6.5f,6.5f},0,kPi*.5f},{30000,{6.5f,6.5f},0,kPi*.5f}};t.scale=1.6f;t.health=70;
  t.damageState=stateId("alert_music_damage");t.deadState=stateId("alert_music_dead");t.ai.mode=ActorAiMode::Guard;t.ai.alertState=stateId("alert_music_flag");t.ai.patrol={{{6.5f,6.5f},0,1000}};map->actorTracks.push_back(t);
  auto campaign=std::make_shared<CustomCampaign>();campaign->name="Alert music validation";campaign->key=731913;campaign->maps.push_back(map);Game g(campaign);
  AudioEngine live(false);bool ducked=false;int frames=0;
  while(frames<600&&g.guardAlarm()!=Game::AlarmAlert){g.update({},1.f/60);live.update(g);++frames;
   for(const auto&e:g.sounds())ducked|=e.sound==Sound::DetectSting&&live.m_stingFrames>0;std::array<int16_t,1470> step{};live.mix(step.data(),735);}
  const bool loop=live.m_alertTarget==1&&std::any_of(live.m_voices.begin(),live.m_voices.end(),[](const auto&v){return v.emitter==AlertEmitter&&v.sound==Sound::MusicAlert;});
  for(int f=0;f<30;++f){g.update({},1.f/60);live.update(g);std::array<int16_t,1470> step{};live.mix(step.data(),735);}
  check(frames<600&&ducked&&loop&&live.m_alertIn>=1&&std::cos(live.m_alertIn*kPi*.5f)<.001f,"A guard's '!' after "+std::to_string(frames)+" frames: the sting ducks the score and the alert loop takes it over");
  auto quiet=Game::validationScene(Enemy::Kind::Brute);AudioEngine calm(false);bool none=true;
  for(int f=0;f<120;++f){quiet.update({},1.f/60);calm.update(quiet);none&=calm.m_alertTarget==0&&calm.m_alertIn==0&&std::none_of(calm.m_voices.begin(),calm.m_voices.end(),[](const auto&v){return v.sound==Sound::MusicAlert;});}
  check(none,"No hostile guards: nothing changes");}
 // Something to listen to: Darkness, the sting and ALERT, EVASION, CAUTION.
 {AudioEngine demo(false);demo.update(room);std::vector<int16_t> wav;std::array<int16_t,882> part{};
  auto section=[&](int alarm,int blocks){for(int i=0;i<blocks;++i){demo.alertScore(alarm);demo.mix(part.data(),441);wav.insert(wav.end(),part.begin(),part.end());}};
  section(0,300);demo.play({Sound::DetectSting,{},.9f,1,false});demo.duckForSting();section(Game::AlarmAlert,600);section(Game::AlarmEvasion,600);section(Game::CautionMs,500);
  check(writeVoicePreview(wav,"alert-music-preview.wav"),"alert-music-preview.wav: 3 s Darkness, sting and ALERT 6 s, EVASION 6 s, CAUTION 5 s");}
 report<<(failed?"FAILED ":"ALL PASSED ")<<checks-failed<<'/'<<checks<<'\n';return !failed;
}
bool AudioEngine::testDevice(){
 AudioEngine audio;std::ofstream report("audio-device-test.txt");
 if(!audio.available()){report<<"No Windows audio output device available.\n";return false;}
 auto game=Game::validationScene(Enemy::Kind::Huntsman,3);
 for(int frame=0;frame<120;++frame){InputState input{};input.forward=frame<70;input.fire=frame==75;game.update(input,1.f/60.f);audio.update(game);std::this_thread::sleep_for(std::chrono::milliseconds(17));}
 MMTIME position{};position.wType=TIME_SAMPLES;auto result=waveOutGetPosition(audio.m_device,&position,sizeof(position));
 bool passed=result==MMSYSERR_NOERROR&&position.wType==TIME_SAMPLES&&position.u.sample>44100&&!audio.m_stop;
 report<<"Windows waveOut stereo PCM playback: "<<(passed?"PASS":"FAIL")<<"\nDevice-reported samples played: "<<position.u.sample<<"\n";return passed;
}
}

