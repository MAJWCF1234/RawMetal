#pragma once
#include <cstdint>
#include <string>
#include <array>
#include <vector>
#include "../world/World.h"
namespace retro {
// Writes 0xRRGGBB pixels as a PNG in the user's Pictures/DepthWorks (made if it is not there) and gives back the file's
// name, empty if it could not. A path in `folder` goes there instead.
std::string savePicture(const std::uint32_t* pixels,int width,int height,const std::wstring& folder=L"");
// The four corners (top left, top right, bottom right, bottom left) through a clip matrix, in pixels of a w x h picture.
// False if any of it is behind the eye or off the edge. Then the same patch of `pixels` as a picture of its own.
bool photoCorners(const std::array<float,16>& clip,const std::array<Point3,4>& frame,float w,float h,std::array<std::array<float,2>,4>& at);
bool cutPicture(const std::vector<std::uint32_t>& pixels,int w,int h,const std::array<std::array<float,2>,4>& at,std::vector<std::uint32_t>& out,int width,int height);
}
