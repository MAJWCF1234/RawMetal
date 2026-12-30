#include "TitleFilm.h"
#include "../core/PackedResource.h"
#include <mmsystem.h>
#include <Xinput.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <objidl.h>
#include <algorithm>
#include <cmath>
#include <cstring>
namespace retro {
namespace {
// Windows ships a perfectly good H.264 decoder, except the European "N" editions, which ship an apology. So it is asked for
// by name at run time: without it there is no film and the game starts all the same.
struct Player {
 HRESULT (WINAPI* start)(ULONG,DWORD)=nullptr;HRESULT (WINAPI* stop)()=nullptr;HRESULT (WINAPI* type)(IMFMediaType**)=nullptr;HRESULT (WINAPI* attributes)(IMFAttributes**,UINT32)=nullptr;
 HRESULT (WINAPI* stream)(IStream*,IMFByteStream**)=nullptr;HRESULT (WINAPI* reader)(IMFByteStream*,IMFAttributes*,IMFSourceReader**)=nullptr;
 Player(){
  const HMODULE plat=LoadLibraryExW(L"mfplat.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32),read=LoadLibraryExW(L"mfreadwrite.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!plat||!read)return;
  auto get=[](HMODULE m,const char* name,auto& to){to=reinterpret_cast<std::remove_reference_t<decltype(to)>>(reinterpret_cast<void*>(GetProcAddress(m,name)));};
  get(plat,"MFStartup",start);get(plat,"MFShutdown",stop);get(plat,"MFCreateMediaType",type);get(plat,"MFCreateAttributes",attributes);get(plat,"MFCreateMFByteStreamOnStream",stream);get(read,"MFCreateSourceReaderFromByteStream",reader);}
 bool ready()const{return start&&stop&&type&&attributes&&stream&&reader;}
};
template<class T> struct Held {T* p=nullptr;~Held(){if(p)p->Release();}T** operator&(){return &p;}T* operator->()const{return p;}explicit operator bool()const{return p!=nullptr;}};
constexpr DWORD Picture=DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM),Sound=DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM),All=DWORD(MF_SOURCE_READER_ALL_STREAMS);
constexpr int Rate=48000;
constexpr size_t Ahead=10;   // pictures decoded and waiting; more is only memory
bool open(const Player& mf,const std::vector<unsigned char>& bytes,IMFSourceReader** out){
 const HGLOBAL block=GlobalAlloc(GMEM_MOVEABLE,bytes.size());if(!block)return false;
 if(void* to=GlobalLock(block)){std::memcpy(to,bytes.data(),bytes.size());GlobalUnlock(block);}
 Held<IStream> memory;if(FAILED(CreateStreamOnHGlobal(block,TRUE,&memory))){GlobalFree(block);return false;}
 Held<IMFByteStream> stream;Held<IMFAttributes> how;
 if(FAILED(mf.stream(memory.p,&stream))||FAILED(mf.attributes(&how,1))||FAILED(how->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE)))return false;
 return SUCCEEDED(mf.reader(stream.p,how.p,out));
}
bool ask(const Player& mf,IMFSourceReader* reader,DWORD which,const GUID& major,const GUID& kind){
 Held<IMFMediaType> type;if(FAILED(mf.type(&type)))return false;type->SetGUID(MF_MT_MAJOR_TYPE,major);type->SetGUID(MF_MT_SUBTYPE,kind);
 if(major==MFMediaType_Audio){type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,Rate);type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS,2);type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,16);}
 return SUCCEEDED(reader->SetStreamSelection(All,FALSE))&&SUCCEEDED(reader->SetStreamSelection(which,TRUE))&&SUCCEEDED(reader->SetCurrentMediaType(which,nullptr,type.p));
}
LRESULT CALLBACK screenProc(HWND window,UINT message,WPARAM w,LPARAM l){
 if(message==WM_MOUSEACTIVATE)return MA_NOACTIVATE;   // the game keeps the keyboard
 if(message==WM_ERASEBKGND)return 1;
 if(message==WM_SETCURSOR){SetCursor(nullptr);return TRUE;}
 return DefWindowProcW(window,message,w,l);
}
}
TitleFilm::TitleFilm(HWND over,float volume):m_over(over),m_volume(std::clamp(volume,0.f,1.f)){
 if(over){
  static const ATOM kind=[]{WNDCLASSW c{};c.lpfnWndProc=screenProc;c.hInstance=GetModuleHandleW(nullptr);c.lpszClassName=L"DepthworksFilm";return RegisterClassW(&c);}();
  // A window of its own, on top of the game's: the renderer is waking up in that one and draws its first frames there.
  if(kind)m_screen=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"DepthworksFilm",L"",WS_POPUP,0,0,16,16,over,nullptr,GetModuleHandleW(nullptr),nullptr);
 }
 m_began=m_last=GetTickCount64();m_worker=std::thread([this]{decode();});
}
TitleFilm::~TitleFilm(){{std::lock_guard hold(m_lock);m_stop=true;}m_room.notify_all();if(m_worker.joinable())m_worker.join();silence();if(m_screen)DestroyWindow(m_screen);}
void TitleFilm::silence(){if(!m_out)return;waveOutReset(m_out);waveOutUnprepareHeader(m_out,&m_header,sizeof m_header);waveOutClose(m_out);m_out=nullptr;}
// The last third of a second of it, going down. waveOutSetVolume would do this in one line, and leave the whole game at that
// volume in the Windows mixer, for good.
void TitleFilm::hush(){
 if(!m_out)return;const size_t from=size_t(std::max(0.,clock())*Rate);silence();constexpr size_t Tail=Rate*3/10;if((from+Tail)*2>m_sound.size())return;
 for(size_t i=0;i<Tail*2;++i)m_sound[i]=std::int16_t(float(m_sound[from*2+i])*(1-float(i/2)/float(Tail)));m_sound.resize(Tail*2);play();
}
void TitleFilm::play(){
 WAVEFORMATEX as{};as.wFormatTag=WAVE_FORMAT_PCM;as.nChannels=2;as.nSamplesPerSec=Rate;as.wBitsPerSample=16;as.nBlockAlign=4;as.nAvgBytesPerSec=Rate*4;m_out=nullptr;
 if(m_sound.empty()||m_volume<=0||waveOutOpen(&m_out,WAVE_MAPPER,&as,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR){m_out=nullptr;return;}
 m_header={};m_header.lpData=reinterpret_cast<LPSTR>(m_sound.data());m_header.dwBufferLength=DWORD(m_sound.size()*2);
 if(waveOutPrepareHeader(m_out,&m_header,sizeof m_header)!=MMSYSERR_NOERROR||waveOutWrite(m_out,&m_header,sizeof m_header)!=MMSYSERR_NOERROR){waveOutClose(m_out);m_out=nullptr;}
}
void TitleFilm::decode(){
 const bool com=SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED));bool good=false;
 {const Player mf;std::vector<unsigned char> bytes;try{bytes=loadResource(Resource);}catch(...){}
 if(mf.ready()&&!bytes.empty()&&SUCCEEDED(mf.start(MF_VERSION,MFSTARTUP_LITE))){
  // The sound first and all of it: it is the clock, and 26 seconds of it is nothing.
  {Held<IMFSourceReader> reader;std::vector<std::int16_t> sound;
   if(open(mf,bytes,&reader)&&ask(mf,reader.p,Sound,MFMediaType_Audio,MFAudioFormat_PCM))for(;;){{std::lock_guard hold(m_lock);if(m_stop)break;}
    DWORD flags=0;Held<IMFSample> sample;if(FAILED(reader->ReadSample(Sound,0,nullptr,&flags,nullptr,&sample))||(flags&MF_SOURCE_READERF_ENDOFSTREAM))break;if(!sample)continue;
    Held<IMFMediaBuffer> buffer;BYTE* data=nullptr;DWORD size=0;if(FAILED(sample->ConvertToContiguousBuffer(&buffer))||FAILED(buffer->Lock(&data,nullptr,&size)))break;
    const auto* from=reinterpret_cast<const std::int16_t*>(data);sound.insert(sound.end(),from,from+size/2);buffer->Unlock();}
   for(auto& s:sound)s=std::int16_t(std::lround(float(s)*m_volume));m_seconds=double(sound.size())/2/Rate;std::lock_guard hold(m_lock);m_sound=std::move(sound);m_heard=true;}
  Held<IMFSourceReader> reader;
  if(open(mf,bytes,&reader)&&ask(mf,reader.p,Picture,MFMediaType_Video,MFVideoFormat_RGB32)){
   Held<IMFMediaType> now;UINT32 w=0,h=0,stride=0;
   if(SUCCEEDED(reader->GetCurrentMediaType(Picture,&now))&&SUCCEEDED(MFGetAttributeSize(now.p,MF_MT_FRAME_SIZE,&w,&h))&&w>0&&h>0){
    if(FAILED(now->GetUINT32(MF_MT_DEFAULT_STRIDE,&stride)))stride=w*4;
    const int pitch=int(stride);const size_t line=size_t(std::abs(pitch));m_w=int(w);m_h=int(h);good=line>=size_t(w)*4;
    while(good){DWORD flags=0;LONGLONG at=0;Held<IMFSample> sample;if(FAILED(reader->ReadSample(Picture,0,nullptr,&flags,&at,&sample))||(flags&MF_SOURCE_READERF_ENDOFSTREAM))break;if(!sample)continue;
     Held<IMFMediaBuffer> buffer;BYTE* data=nullptr;DWORD size=0;if(FAILED(sample->ConvertToContiguousBuffer(&buffer))||FAILED(buffer->Lock(&data,nullptr,&size)))break;
     Frame f;f.at=double(at)*1e-7;const bool whole=size>=line*h;if(whole){f.pixels.resize(size_t(w)*h);for(UINT32 y=0;y<h;++y)std::memcpy(&f.pixels[size_t(y)*w],data+line*(pitch<0?h-1-y:y),size_t(w)*4);}
     buffer->Unlock();if(!whole)break;
     std::unique_lock hold(m_lock);m_room.wait(hold,[&]{return m_stop||m_reel.size()<Ahead;});if(m_stop)break;m_reel.push_back(std::move(f));m_room.notify_all();}
   }}
  }
 // The player is not shut down: the audio thread of a machine we have never met may still be inside it. The process ends soon enough.
 }
 {std::lock_guard hold(m_lock);m_done=true;m_failed=!good;}m_room.notify_all();if(com)CoUninitialize();
}
bool TitleFilm::next(Frame& frame){std::unique_lock hold(m_lock);m_room.wait(hold,[&]{return m_done||!m_reel.empty();});if(m_reel.empty())return false;frame=std::move(m_reel.front());m_reel.pop_front();hold.unlock();m_room.notify_all();return true;}
double TitleFilm::clock(){
 const double watch=double(GetTickCount64()-m_began)*.001;if(!m_out)return watch;
 MMTIME at{};at.wType=TIME_SAMPLES;if(waveOutGetPosition(m_out,&at,sizeof at)!=MMSYSERR_NOERROR||at.wType!=TIME_SAMPLES)return watch;
 const double heard=double(at.u.sample)/Rate;
 // Somebody pulled the headphones out. The picture carries on without them.
 if(watch-heard>1.5){m_began=GetTickCount64()-ULONGLONG(heard*1000);silence();}
 return heard;
}
bool TitleFilm::anythingDown(){
 for(int k=1;k<255;++k)if(GetAsyncKeyState(k)&0x8000)return true;
 using State=DWORD(WINAPI*)(DWORD,XINPUT_STATE*);
 static const State pads=[]{for(const wchar_t* name:{L"xinput1_4.dll",L"xinput1_3.dll",L"xinput9_1_0.dll"})if(HMODULE m=LoadLibraryW(name))if(FARPROC f=GetProcAddress(m,"XInputGetState"))return reinterpret_cast<State>(reinterpret_cast<void*>(f));return State(nullptr);}();
 // Asking after a pad that is not there takes milliseconds, so the empty chairs are only looked at now and then.
 static bool there[4]={};static int turn=0;++turn;
 if(pads)for(DWORD i=0;i<4;++i){if(!there[i]&&turn%60!=int(i)*15)continue;XINPUT_STATE s{};there[i]=pads(i,&s)==ERROR_SUCCESS;if(there[i]&&(s.Gamepad.wButtons||s.Gamepad.bLeftTrigger>100||s.Gamepad.bRightTrigger>100))return true;}
 return false;
}
void TitleFilm::paint(HDC to,int w,int h,const Frame& frame,int fw,int fh,const HoldToSkip& skip,float light){
 RECT all{0,0,w,h};FillRect(to,&all,HBRUSH(GetStockObject(BLACK_BRUSH)));
 if(!frame.pixels.empty()&&fw>0&&fh>0){
  const float scale=std::min(float(w)/float(fw),float(h)/float(fh));const int dw=int(float(fw)*scale+.5f),dh=int(float(fh)*scale+.5f);BITMAPINFO info{};info.bmiHeader={sizeof(BITMAPINFOHEADER),fw,-fh,1,32,BI_RGB};
  const std::uint32_t* pixels=frame.pixels.data();std::vector<std::uint32_t> dim;
  if(light<1){dim=frame.pixels;const unsigned k=unsigned(std::clamp(light,0.f,1.f)*256);for(auto& p:dim)p=(((p&0xff00ffu)*k>>8)&0xff00ffu)|(((p&0xff00u)*k>>8)&0xff00u);pixels=dim.data();}
  SetStretchBltMode(to,HALFTONE);SetBrushOrgEx(to,0,0,nullptr);StretchDIBits(to,(w-dw)/2,(h-dh)/2,dw,dh,0,0,fw,fh,pixels,&info,DIB_RGB_COLORS,SRCCOPY);}
 const float seen=std::clamp(skip.shown/.5f,0.f,1.f)*std::clamp(light,0.f,1.f);if(seen<=0)return;
 const int size=std::max(12,h/52),edge=h/22;const HFONT font=CreateFontW(-size,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Bahnschrift");const HGDIOBJ was=SelectObject(to,font);
 SetBkMode(to,TRANSPARENT);SetTextCharacterExtra(to,std::max(1,h/500));SetTextColor(to,RGB(int(190*seen),int(184*seen),int(174*seen)));
 static constexpr wchar_t text[]=L"HOLD ANY KEY TO SKIP";SIZE wide{};GetTextExtentPoint32W(to,text,lstrlenW(text),&wide);const int x=w-edge-wide.cx,y=h-edge-wide.cy;TextOutW(to,x,y,text,lstrlenW(text));
 const int bar=std::max(2,h/360),under=y+wide.cy+h/160;RECT track{x,under,x+wide.cx,under+bar},filled{x,under,x+int(float(wide.cx)*skip.part()),under+bar};
 const HBRUSH dark=CreateSolidBrush(RGB(int(38*seen),int(42*seen),int(39*seen))),lit=CreateSolidBrush(RGB(int(59*seen),int(178*seen),int(103*seen)));FillRect(to,&track,dark);FillRect(to,&filled,lit);
 DeleteObject(dark);DeleteObject(lit);SelectObject(to,was);DeleteObject(font);
}
bool TitleFilm::tick(){
 const ULONGLONG ticks=GetTickCount64();const float dt=std::min(.1f,float(ticks-m_last)*.001f);m_last=ticks;
 if(!m_over||!m_screen)return false;
 const bool ours=GetForegroundWindow()==m_over;const bool down=ours&&anythingDown();
 if(m_leaving){
  // Out, with the lights. Then wait for the hand to come off the key, or the menu underneath takes it for an answer.
  m_light=std::max(0.f,m_light-dt/.3f);
  if(m_light<=0){silence();m_waited+=dt;if(!down||m_waited>1.5f)return false;}
 }else if(ours){if(m_skip.step(down,dt)){m_leaving=true;hush();}}
 else m_skip.held=0;
 bool ended=false;const double watch=double(ticks-m_began)*.001;
 {std::unique_lock hold(m_lock);
  if(!m_rolling){
   if(m_done&&m_reel.empty())return false;                           // cannot play it here
   if(!m_heard||(m_reel.size()<4&&!m_done)){if(ticks-m_began>4000)return false;}   // four seconds is long enough to wait for a film about ourselves
   else{m_rolling=true;m_began=GetTickCount64();m_skip.shown=std::max(m_skip.shown,3.5f);
    play();}
  }
  else if(!m_leaving){const double at=clock();while(!m_reel.empty()&&m_reel.front().at<=at+.004){m_now=std::move(m_reel.front());m_reel.pop_front();}ended=m_done&&m_reel.empty()&&(at>=m_now.at+.04||watch>m_now.at+.4);}
 }
 m_room.notify_all();if(ended&&!m_leaving)return false;
 RECT client{};GetClientRect(m_over,&client);POINT corner{0,0};ClientToScreen(m_over,&corner);
 if(IsIconic(m_over)||client.right<=0||client.bottom<=0){ShowWindow(m_screen,SW_HIDE);return true;}
 SetWindowPos(m_screen,nullptr,corner.x,corner.y,client.right,client.bottom,SWP_NOACTIVATE|SWP_NOZORDER|SWP_SHOWWINDOW);
 const HDC dc=GetDC(m_screen),mem=CreateCompatibleDC(dc);const HBITMAP page=CreateCompatibleBitmap(dc,client.right,client.bottom);const HGDIOBJ old=SelectObject(mem,page);
 paint(mem,client.right,client.bottom,m_now,m_w,m_h,m_skip,m_light);BitBlt(dc,0,0,client.right,client.bottom,mem,0,0,SRCCOPY);SelectObject(mem,old);DeleteObject(page);DeleteDC(mem);ReleaseDC(m_screen,dc);
 return true;
}
}
