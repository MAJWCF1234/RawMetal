#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>
namespace retro {
// Who made this, in moving pictures, while the maps load behind it. Hold anything to get out of it.
// Held, and not pressed: somebody always leans on the space bar.
struct HoldToSkip {
 static constexpr float Takes=.7f;
 float held=0,shown=0;bool armed=false;
 // `down`: is anything at all pressed. True once it has been held long enough. Whatever was already down when the film
 // began (the Enter that started the game, as a rule) has to come up first.
 bool step(bool down,float dt){if(!armed){armed=!down;return false;}held=down?held+dt:0;shown=down?1.6f:shown-dt;return held>=Takes;}
 float part()const{return held<Takes?held/Takes:1.f;}
};
class TitleFilm {
public:
 static constexpr int Resource=7329;
 struct Frame {double at=0;std::vector<std::uint32_t> pixels;};
 // Starts at once. `over`: the window it covers (null: nothing on screen and no sound, for whoever is only counting frames).
 TitleFilm(HWND over,float volume);
 ~TitleFilm();
 TitleFilm(const TitleFilm&)=delete;TitleFilm& operator=(const TitleFilm&)=delete;
 // Once round the window loop. False: it is over, it was skipped, or this Windows cannot play it. None of those is an error.
 bool tick();
 // The next picture off the reel, waiting for it (the tests). False at the end.
 bool next(Frame& frame);
 static void paint(HDC to,int w,int h,const Frame& frame,int fw,int fh,const HoldToSkip& skip,float light);
 int width()const{return m_w;}
 int height()const{return m_h;}
 double seconds()const{return m_seconds;}   // of sound, once it is decoded
private:
 void decode();
 double clock();
 void silence();
 void hush();
 void play();
 static bool anythingDown();
 HWND m_over=nullptr,m_screen=nullptr;float m_volume=1;std::thread m_worker;std::mutex m_lock;std::condition_variable m_room;std::deque<Frame> m_reel;
 bool m_done=false,m_failed=false,m_stop=false,m_heard=false;std::atomic<int> m_w{0},m_h{0};std::atomic<double> m_seconds{0};
 std::vector<std::int16_t> m_sound;HWAVEOUT m_out=nullptr;WAVEHDR m_header{};bool m_rolling=false,m_leaving=false;
 Frame m_now;HoldToSkip m_skip;ULONGLONG m_began=0,m_last=0;float m_light=1,m_waited=0;
};
}
