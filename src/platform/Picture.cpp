#include "Picture.h"
#include <windows.h>
#include <wincodec.h>
#include <shlobj.h>
#include <algorithm>
#include <filesystem>
#include <vector>
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"shell32.lib")
#pragma comment(lib,"windowscodecs.lib")
namespace retro {
std::string savePicture(const std::uint32_t* pixels,int width,int height,const std::wstring& into){
 if(!pixels||width<=0||height<=0)return {};
 std::filesystem::path folder=into;
 if(folder.empty()){PWSTR known=nullptr;if(FAILED(SHGetKnownFolderPath(FOLDERID_Pictures,0,nullptr,&known))||!known)return {};folder=std::filesystem::path(known)/L"DepthWorks";CoTaskMemFree(known);}
 std::error_code gone;std::filesystem::create_directories(folder,gone);
 SYSTEMTIME t{};GetLocalTime(&t);wchar_t name[64];std::filesystem::path file;
 for(int n=0;n<100;++n){swprintf_s(name,n?L"DepthWorks %04d-%02d-%02d %02d.%02d.%02d (%d).png":L"DepthWorks %04d-%02d-%02d %02d.%02d.%02d.png",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,n+1);file=folder/name;if(!std::filesystem::exists(file,gone))break;}
 const HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
 IWICImagingFactory* factory=nullptr;IWICStream* stream=nullptr;IWICBitmapEncoder* encoder=nullptr;IWICBitmapFrameEncode* frame=nullptr;
 bool ok=SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)));
 ok=ok&&SUCCEEDED(factory->CreateStream(&stream))&&SUCCEEDED(stream->InitializeFromFilename(file.wstring().c_str(),GENERIC_WRITE));
 ok=ok&&SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder))&&SUCCEEDED(encoder->Initialize(stream,WICBitmapEncoderNoCache));
 ok=ok&&SUCCEEDED(encoder->CreateNewFrame(&frame,nullptr))&&SUCCEEDED(frame->Initialize(nullptr))&&SUCCEEDED(frame->SetSize(UINT(width),UINT(height)));
 WICPixelFormatGUID format=GUID_WICPixelFormat24bppBGR;ok=ok&&SUCCEEDED(frame->SetPixelFormat(&format))&&format==GUID_WICPixelFormat24bppBGR;
 if(ok){const UINT stride=UINT((width*3+3)&~3);std::vector<BYTE> rows(size_t(stride)*size_t(height));
  for(int y=0;y<height;++y)for(int x=0;x<width;++x){const auto p=pixels[size_t(y)*size_t(width)+size_t(x)];BYTE* o=&rows[size_t(y)*stride+size_t(x)*3];o[0]=BYTE(p);o[1]=BYTE(p>>8);o[2]=BYTE(p>>16);}
  ok=SUCCEEDED(frame->WritePixels(UINT(height),stride,UINT(rows.size()),rows.data()))&&SUCCEEDED(frame->Commit())&&SUCCEEDED(encoder->Commit());}
 if(frame)frame->Release();if(encoder)encoder->Release();if(stream)stream->Release();if(factory)factory->Release();if(SUCCEEDED(com))CoUninitialize();
 if(!ok){std::filesystem::remove(file,gone);return {};}
 std::string plain;for(wchar_t c:std::wstring(name))plain+=char(c);return plain;
}
bool photoCorners(const std::array<float,16>& m,const std::array<Point3,4>& frame,float w,float h,std::array<std::array<float,2>,4>& at){
 for(size_t i=0;i<4;++i){const auto& p=frame[i];const float x=m[0]*p.x+m[4]*p.y+m[8]*p.z+m[12],y=m[1]*p.x+m[5]*p.y+m[9]*p.z+m[13],d=m[3]*p.x+m[7]*p.y+m[11]*p.z+m[15];
  if(d<.02f)return false;at[i]={(x/d*.5f+.5f)*w,(y/d*.5f+.5f)*h};if(at[i][0]<0||at[i][1]<0||at[i][0]>w-1||at[i][1]>h-1)return false;}
 return true;
}
bool cutPicture(const std::vector<std::uint32_t>& pixels,int w,int h,const std::array<std::array<float,2>,4>& at,std::vector<std::uint32_t>& out,int width,int height){
 if(w<2||h<2||width<1||height<1||pixels.size()!=size_t(w)*size_t(h))return false;out.resize(size_t(width)*size_t(height));
 for(int y=0;y<height;++y)for(int x=0;x<width;++x){
  // A hair inside the frame, so the frame is not in the picture.
  const float u=.03f+.94f*(float(x)+.5f)/float(width),v=.04f+.92f*(float(y)+.5f)/float(height);float p[2];
  for(int k=0;k<2;++k)p[k]=(at[0][size_t(k)]*(1-u)+at[1][size_t(k)]*u)*(1-v)+(at[3][size_t(k)]*(1-u)+at[2][size_t(k)]*u)*v;
  const int x0=std::clamp(int(p[0]),0,w-2),y0=std::clamp(int(p[1]),0,h-2);const float fx=std::clamp(p[0]-float(x0),0.f,1.f),fy=std::clamp(p[1]-float(y0),0.f,1.f);std::uint32_t c=0;
  for(int s=0;s<24;s+=8){auto q=[&](int i,int j){return float(pixels[size_t(y0+j)*size_t(w)+size_t(x0+i)]>>s&255);};
   c|=std::uint32_t((q(0,0)*(1-fx)+q(1,0)*fx)*(1-fy)+(q(0,1)*(1-fx)+q(1,1)*fx)*fy+.5f)<<s;}
  out[size_t(y)*size_t(width)+size_t(x)]=c;}
 return true;
}
}
