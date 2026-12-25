// The graphics card goes away in the middle of a room, and comes back. The picture afterwards has to be the picture from before.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "game/Game.h"
#include "renderer/SoftwareRenderer.h"
#include <fstream>
#include <memory>
#include <thread>
namespace retro::lab {
namespace {
bool lost(){
 constexpr int W=640,H=360;std::ofstream o("card-lost.txt");auto r=std::make_unique<SoftwareRenderer>(W,H);if(!r->enableHardware()){o<<"FAIL no card\n";return false;}
 bool good=true;
 for(const int map:{0,204}){Game g;LabAccess::loadLevel(g,map);LabAccess::playerCamera(g);LabAccess::streaming(g);LabAccess::resetRenderer(*r);
  auto draw=[&](int n){for(int i=0;i<n;++i)r->render(g);return std::vector<std::uint32_t>(r->pixels(),r->pixels()+W*H);};
  const auto off=[&](const std::vector<std::uint32_t>& a,const std::vector<std::uint32_t>& b){double d=0;for(size_t i=0;i<a.size();++i)for(int s=0;s<24;s+=8)d+=std::abs(int((a[i]>>s)&255)-int((b[i]>>s)&255));return d/double(a.size()*3);};
  const auto before=draw(60),again=draw(20);const double still=off(before,again);
  SoftwareRenderer::dropHardware=true;draw(2);const bool gone=r->hardwareName().rfind("Software",0)==0;const double slow=off(before,draw(1));
  std::this_thread::sleep_for(std::chrono::milliseconds(map?4200:1200));draw(1);const bool back=r->hardwareName().rfind("Vulkan",0)==0;const double after=off(before,draw(80));
  const bool ok=gone&&back&&after<still+1.5;good&=ok;
  o<<(ok?"PASS ":"FAIL ")<<"map "<<map<<": lost "<<gone<<", back "<<back<<"; difference in the picture: two looks at the same room "<<still<<", without the card "<<slow<<", once it is back "<<after<<" of 255\n";}
 o<<(good?"PASS\n":"FAIL\n");return good;}
const bool a=add({.name="card-lost",.summary="The graphics card fails mid-game and is put back to work",.needsGpu=true,.standalone=[]{return lost();}});
}
}
