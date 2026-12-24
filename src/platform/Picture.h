#pragma once
#include <cstdint>
#include <string>
namespace retro {
// Writes 0xRRGGBB pixels as a PNG in the user's Pictures/DepthWorks (made if it is not there) and gives back the file's
// name, empty if it could not. A path in `folder` goes there instead.
std::string savePicture(const std::uint32_t* pixels,int width,int height,const std::wstring& folder=L"");
}
