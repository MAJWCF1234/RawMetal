#pragma once
#include "Sound.h"
#include <windows.h>
#include <mmsystem.h>
#include <algorithm>
#include <array>
#include <vector>
#include <mutex>
#include <thread>
#include <atomic>
#include <cstdint>
#include <iosfwd>
namespace retro {
class Game;
struct LabAccess;
class AudioEngine {
 friend struct LabAccess; // the feature lab (src/lab) mixes it headless and reads what plays
public:
 explicit AudioEngine(bool device=true);
 ~AudioEngine();
 AudioEngine(const AudioEngine&)=delete;
 AudioEngine& operator=(const AudioEngine&)=delete;
 void update(const Game& game, bool focused=true);
 bool available()const{return m_device!=nullptr;}
 // full=false is the ship smoke path (stratified area scores, short mix, reused orbit).
 // full=true walks every campaign map and the long gameplay mix (--audio-test=full).
 static bool test(bool full=false);
 static bool testDevice();
 static bool testLiftMix();
 static bool testAlertMusic();
 static bool testReverb();
 static bool previewAmbience(int chunk,std::ostream& report); // --ambience-preview=CHUNK
private:
 struct Sample {std::vector<int16_t> pcm; int channels=1; size_t frames()const{return pcm.size()/channels;}};
 // NPC speech is coloured live by what the speaker wears over the mouth,
 // read from the actor's model: nothing, a face plate, a respirator, or a
 // sealed hazmat hood. Biquads (RBJ) plus a short dull reflection off the visor.
 struct Biquad {float b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;float run(float x){float y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;return y;}};
 struct MaskFilter {int kind=-1;std::array<Biquad,4> stages{};Biquad echoTone{};std::array<float,64> echo{};int cursor=0,delay=40;float echoGain=0,makeup=1;
  float run(float x){for(auto&stage:stages)x=stage.run(x);float reflected=echoTone.run(echo[size_t((cursor+64-delay)%64)]);echo[size_t(cursor)]=x;cursor=(cursor+1)%64;return (x+reflected*echoGain)*makeup;}};
 static void configureMask(MaskFilter& mask,int kind);
 static Biquad biquad(int type,float freq,float q,float gainDb=0);
 struct Voice {Sound sound; double cursor=0; float gain=1,pitch=1,left=1,right=1; Vec2 position{}; bool spatial=false,loop=false; std::int64_t emitter=0;float smoothLeft=0,smoothRight=0,occlusion=1,radius=17,z=std::numeric_limits<float>::quiet_NaN();int speech=-1;size_t speaker=0;int speechPriority=0;float filter=1,filterTarget=1,filtered=0;MaskFilter mask{};float rayAge=1e9f,blocked=0;};
 static constexpr int Rate=44100, Block=512;
 // Voices mixed at once. Loops (beds, machines, water) only fill what one-shots leave free.
 static constexpr size_t VoiceLimit=48;
 std::array<Sample,size_t(Sound::Count)> m_samples;
 std::vector<Sample> m_speech;
 const Sample& sampleFor(const Voice& voice)const{return voice.speech>=0?m_speech.at(size_t(voice.speech)):m_samples[size_t(voice.sound)];}
 std::vector<Voice> m_voices;
 HWAVEOUT m_device=nullptr;
 HANDLE m_wake=nullptr;
 struct Buffer {WAVEHDR header{}; std::array<int16_t,Block*2> pcm{};};
 std::array<Buffer,4> m_buffers;
 std::thread m_thread;
 std::mutex m_mutex;
 std::atomic<bool> m_stop=false;
 float m_master=1,m_targetMaster=1,m_musicGain=.18f,m_lastTime=-1;
 float m_effectsGain=1;
 float m_mainBlend=1,m_reactorBlend=0,m_motorBlend=0;
 float m_mainTarget=1,m_reactorTarget=0,m_motorTarget=0;
 // Area score, one entry per MusicCue (0, the original track, is m_main*).
 static constexpr int AreaScores=11;
 std::array<float,AreaScores> m_areaBlend{},m_areaTarget{};
 // Alert / Evasion music: while a guard has the player (ALERT) or still hunts
 // him (EVASION) the area score gives way to the alert loop (Sound::MusicAlert).
 // The crossfade's place (m_alertIn) moves linearly, AlertRise s in and
 // AlertFall s back to the area score on Caution or when the squad stands down;
 // the two levels follow it on an equal-power curve. EVASION eases the loop
 // EvasionLevel down over EvasionEase s. A detection sting ducks every score
 // StingDuck for StingHold s, released over StingRelease s.
 static constexpr float AlertRise=.4f,AlertFall=3.f,EvasionLevel=.8f,EvasionEase=1.f,StingDuck=.5f,StingHold=.5f,StingRelease=.35f;
 static constexpr std::int64_t AlertEmitter=-30;
 // Area scores are AreaEmitter-cue (-101 on), clear of the fixed ids above:
 // at -20-cue the tenth cue (Clinic) was the alert loop's -30 and was cut every frame.
 static constexpr std::int64_t AreaEmitter=-100;
 float m_alertIn=0,m_alertTarget=0,m_alertLevel=1,m_alertLevelTarget=1;int m_stingFrames=0;
 void alertScore(int alarm);
 void duckForSting(){m_stingFrames=int((StingHold+StingRelease)*Rate);}
 float stingDuck()const{if(m_stingFrames<=0)return 1;const float left=m_stingFrames/float(Rate);return 1-StingDuck*std::min(1.f,left/StingRelease);}
 float m_submerged=0,m_submergedTarget=0,m_underwaterLeft=0,m_underwaterRight=0;
 // Room reverb. Every positional voice sends to it; listener beds and the score
 // stay dry. Four damped combs into two all-passes a side (the right side's
 // lines a little longer, so the tail is wide); the feedback sets how long it
 // rings, from Game::acoustics (the map's REVERB or a measure of the space).
 struct Reverb {
  static constexpr int Combs=4,Passes=2;
  std::array<std::vector<float>,Combs*2> comb;std::array<std::vector<float>,Passes*2> pass;
  std::array<size_t,Combs*2> combAt{};std::array<size_t,Passes*2> passAt{};std::array<float,Combs*2> damped{};
  Reverb();
  void run(float in,float feedback,float& left,float& right);
  void clear();
  // The comb feedback that takes `seconds` to fall 60 dB.
  static float feedbackFor(float seconds);
 };
 Reverb m_reverb;
 float m_reverbWet=.12f,m_reverbWetTarget=.12f,m_reverbFeedback=.8f,m_reverbFeedbackTarget=.8f;
 bool m_paused=false;
  int m_lastChunk=-1;
  int m_lastWorld=-1;
  unsigned m_lastRevision=0;
 void play(const SoundEvent& event,std::int64_t emitter=0,bool loop=false);
 void mix(int16_t* output,size_t frames);
 void run();
 void spatialize(Voice& voice,const Game& game,float dt=1.f/60.f);
};
}
