#pragma once
#include <cstdlib>
#include <string>
#include <unordered_map>
namespace retro {
// Look tuning for captures and tests: RM_LOOK="name=value,name=value" (read once, at the first ask)
// overrides a look value's default, so one build can try several settings. Play never sets it; every
// default is the value chosen by eye. The shaders' share rides in the frame's lamp header
// (GpuRenderer::writeProbeHeader, the last reflection probe's record).
inline float lookTune(const char* name,float fallback){
 static const std::unordered_map<std::string,float> values=[]{std::unordered_map<std::string,float> out;
  if(const char* text=std::getenv("RM_LOOK")){std::string all(text);size_t at=0;
   while(at<all.size()){size_t end=all.find(',',at);if(end==std::string::npos)end=all.size();const std::string pair=all.substr(at,end-at);const size_t eq=pair.find('=');
    if(eq!=std::string::npos)out[pair.substr(0,eq)]=float(std::atof(pair.c_str()+eq+1));at=end+1;}}
  return out;}();
 const auto found=values.find(name);return found==values.end()?fallback:found->second;}
// The lab's A/B switch for reflections (screen march and probes): off, post.frag draws none, so a
// tube can measure what they add. Play never turns it off.
inline bool& lookReflections(){static bool on=true;return on;}
// The probes' fill: the gain from a probe's stored value to the light scene.frag adds, and the soft
// ceiling both renderers put on the bounce (LightProbes.h probeShoulder; scene.frag LookC.x, LookC.y).
// The flat room ambient under the lamps (World definition ambient, Scene3D): the share of it kept.
// Below 1 the light pools under the fittings and the dark between them stays dark.
inline float lookAmbient(){static const float v=lookTune("ambient",.6f);return v;}
// How hard auto exposure meters a scene toward its key (0 never, 1 fully): lower keeps a dark room dark.
inline float lookMeter(){static const float v=lookTune("meter",.55f);return v;}
// Every lamp's reach and core strength as drawn per pixel (the fixture records keep their authored values): a shorter
// reach with a stronger core pools the light under each fitting and leaves the dark between them, instead of the long
// overlapping tails that wash a room flat.
inline float lookLampReach(){static const float v=lookTune("lampReach",.72f);return v;}
inline float lookLampPunch(){static const float v=lookTune("lampPunch",1.7f);return v;}
// The display grade (composite.frag displayGrade): teal in the shadows and mids, contrast about display
// grey, saturation. 0, 1, 1 is no grade at all; the defaults are the board's (docs/Design/visual-direction.md),
// chosen by eye against six other settings on fifteen views. More contrast crushed the dark maps to black.
inline float lookGradeTeal(){static const float v=lookTune("teal",.6f);return v;}
inline float lookGradeContrast(){static const float v=lookTune("contrast",1.f);return v;}
inline float lookGradeSaturation(){static const float v=lookTune("saturation",1.2f);return v;}
inline float lookFillCeiling(){static const float v=lookTune("fillCeiling",.62f);return v;}
}
