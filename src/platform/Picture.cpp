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
}
