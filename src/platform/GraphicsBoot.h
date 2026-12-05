#pragma once
#include <windows.h>
#include <filesystem>
#include <fstream>
#include "core/BootHardware.h"

namespace retro {
// A closed process releases the exclusive handle, even on a driver crash.
// Only a graphics operation in progress leaves a nonzero byte on disk.
class GraphicsBoot {
 HANDLE state = INVALID_HANDLE_VALUE;
 bool interrupted = false;
public:
 std::ofstream log;
 explicit GraphicsBoot(const std::filesystem::path& directory) {
  if(directory.empty())return;
  std::error_code error;
  std::filesystem::create_directories(directory,error);
  if(error)return;
  state=CreateFileW((directory/L"graphics-boot.state").c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(state==INVALID_HANDLE_VALUE)return;
  char marker=0;
  DWORD count=0;
  interrupted=ReadFile(state,&marker,1,&count,nullptr)&&count==1&&marker=='G';
  log.open(directory/L"startup.txt");
  if(simulateWeakBoot.load(std::memory_order_relaxed))log<<"Simulated low-spec desktop profile"<<std::endl;
  const auto& hw=bootHardware();
  log<<"Logical processors "<<hw.processors<<", RAM MiB "<<hw.totalMiB<<", available MiB "<<hw.availableMiB<<", texture workers "<<hw.workers()<<std::endl;
 }
 GraphicsBoot(const GraphicsBoot&)=delete;
 ~GraphicsBoot(){if(state!=INVALID_HANDLE_VALUE)CloseHandle(state);}
 bool recovering()const{return interrupted;}
 void graphicsActive(bool active){
  if(state==INVALID_HANDLE_VALUE)return;
  char marker=active?'G':'0';
  DWORD count=0;
  SetFilePointer(state,0,nullptr,FILE_BEGIN);
  WriteFile(state,&marker,1,&count,nullptr);
  FlushFileBuffers(state);
 }
};
}
