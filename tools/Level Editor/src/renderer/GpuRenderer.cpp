#include "Projection.h"
#include "CacheFrustum.h"
#include "core/BootHardware.h"
#include <mutex>
#include <atomic>
#include <thread>
#include <unordered_set>
#include "GpuRenderer.h"
#include "../core/FrameProfile.h"
#include "LookTuning.h"
#include "Materials.h"

#include <sstream>
#define VK_USE_PLATFORM_WIN32_KHR
#include <windows.h>
#include <vulkan/vulkan.h>
#include "../vr/VrRuntime.h"
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <sstream>
#include <limits>
#include <bit>
#include <fstream>
#include <cmath>
#include <algorithm>
#include <future>
#include <chrono>
namespace retro {
namespace {
void check(VkResult result,const char* operation){if(result!=VK_SUCCESS)throw std::runtime_error(std::string(operation)+" (Vulkan "+std::to_string(result)+")");}
const uint32_t vertexShader[]=
#include "scene.vert.inc"
;
const uint32_t actorVertexShader[]=
#include "actor.vert.inc"
;
const uint32_t fragmentShader[]=
#include "scene.frag.inc"
;
const uint32_t compositeVertexShader[]=
#include "composite.vert.inc"
;
const uint32_t compositeFragmentShader[]=
#include "composite.frag.inc"
;
const uint32_t postFragmentShader[]=
#include "post.frag.inc"
;
const uint32_t occlusionFragmentShader[]=
#include "occlusion.frag.inc"
;
const uint32_t shadowFragmentShader[]=
#include "shadow.frag.inc"
;
const uint32_t lampShadowVertexShader[]=
#include "lampshadow.vert.inc"
;
const uint32_t lampShadowFragmentShader[]=
#include "lampshadow.frag.inc"
;
const uint32_t taaFragmentShader[]=
#include "taa.frag.inc"
;
const uint32_t exposureFragmentShader[]=
#include "exposure.frag.inc"
;
const uint32_t darkVisionFragmentShader[]=
#include "darkvision.frag.inc"
;
const uint32_t bloomFragmentShader[]=
#include "bloom.frag.inc"
;
// Display transform, matching displayCurve in composite.frag (derived there
// from first principles). After the inset the curve is per channel, so it is
// tabulated by the top 18 bits of the float (sign, exponent, 9 mantissa bits):
// no log2 or pow per pixel on headless readback.
static float displayChannel(float v){
 const float Pivot=std::log(.5f)/std::log(10.f/16.5f),Grey=std::log(.46f)/std::log(.5f);
 float t=std::clamp((std::log2(std::max(v,1e-10f)/.18f)+10.f)/16.5f,0.f,1.f);
 t=std::pow(t,Pivot);float a=std::pow(t,1.7f),b=std::pow(1.f-t,1.7f);
 return std::pow(a/std::max(a+b,1e-20f),Grey);
}
static const std::vector<float>& displayTable(){
 static const std::vector<float> table=[]{std::vector<float> t(size_t(1)<<18);for(uint32_t i=0;i<t.size();++i){uint32_t bits=(i<<14)|(1u<<13);float v;std::memcpy(&v,&bits,4);t[i]=(i>>17)||!std::isfinite(v)?displayChannel(1e-10f):displayChannel(v);}return t;}();
 return table;
}
// Test harnesses compare against the original analytic display curve.
static bool g_referenceDisplay=false;
static std::uint32_t referencePixel(float r,float g,float b){
 auto display=[](float value){value=std::max(0.f,value)*1.05f;float mapped=std::clamp((value*(2.51f*value+.03f))/(value*(2.43f*value+.59f)+.14f),0.f,1.f);return uint32_t(std::clamp(int(std::lround(std::pow(mapped,1.f/2.2f)*255.f)),0,255));};
 return 0xff000000u|(display(r)<<16)|(display(g)<<8)|display(b);
}
// How much of the grade this frame gets (setGrade). A file static and not an Impl member because gradePixel
// below is a free function the capture paths call with no renderer in hand. There is one renderer. Mostly.
static float g_gradeStrength=1.f;
static float gradeTeal(){return lookGradeTeal()*g_gradeStrength;}
static float gradeContrast(){return 1.f+(lookGradeContrast()-1.f)*g_gradeStrength;}
static float gradeSaturation(){return 1.f+(lookGradeSaturation()-1.f)*g_gradeStrength;}
// composite.frag displayGrade, for the pixels that never reach the composite (captures, map shots).
static void gradePixel(float c[3]){
 const float teal=gradeTeal(),contrast=gradeContrast(),saturation=gradeSaturation();
 if(teal==0.f&&contrast==1.f&&saturation==1.f)return;
 auto luma=[&]{return .2126f*c[0]+.7152f*c[1]+.0722f*c[2];};
 float l=luma(),t=std::clamp((l-.25f)/.5f,0.f,1.f),w=teal*(1.f-t*t*(3.f-2.f*t))*(1.f-std::clamp((c[0]-c[2])/std::max(l,.02f)*1.5f,0.f,1.f));const float tint[3]={-.30f,.06f,.10f};
 for(int i=0;i<3;++i)c[i]*=1.f+w*tint[i];
 l=luma();const float k=std::clamp(.46f+(l-.46f)*contrast,0.f,1.f)/std::max(l,1e-4f);for(int i=0;i<3;++i)c[i]*=k;
 l=luma();for(int i=0;i<3;++i)c[i]=std::clamp(l+saturation*(c[i]-l),0.f,1.f);
}
static std::uint32_t displayPixel(float r,float g,float b){
 if(g_referenceDisplay)return referencePixel(r,g,b);
 const auto& table=displayTable();
 auto finite=[](float v){return std::isfinite(v)?std::max(v,0.f):0.f;};r=finite(r);g=finite(g);b=finite(b);
 float l=.2126f*r+.7152f*g+.0722f*b;
 auto curve=[&](float v){v=v+(l-v)*.18f;uint32_t bits;std::memcpy(&bits,&v,4);return table[bits>>14];};
 float c[3]={curve(r),curve(g),curve(b)};
 float dl=.2126f*c[0]+.7152f*c[1]+.0722f*c[2];
 for(auto& v:c)v=std::clamp(dl+1.22f*(v-dl),0.f,1.f);
 gradePixel(c);
 auto byte=[&](float v){return std::uint32_t(std::clamp(int(std::lround(v*255.f)),0,255));};
 return 0xff000000u|(byte(c[0])<<16)|(byte(c[1])<<8)|byte(c[2]);
}
// Binary16 has only 65536 encodings. Tabulate the original conversion,
// including signed zeros, subnormals, infinities and NaNs. No F16C or
// AVX requirement and no precision loss. Windowed presentation stays on
// the GPU. This is for the Builder preview and other CPU pixel consumers.
static float decodeHalf(uint16_t bits){
 float value;
 if((bits&0x7c00u)==0x7c00u)value=(bits&0x03ffu)?std::numeric_limits<float>::quiet_NaN():std::numeric_limits<float>::infinity();
 else if((bits&0x7c00u)==0)value=std::ldexp(float(bits&0x03ffu),-24);
 else value=std::ldexp(1.f+float(bits&0x03ffu)/1024.f,int((bits>>10)&31)-15);
 return (bits&0x8000u)?-value:value;
}
static void convertHdrPixels(const uint16_t* source,std::vector<std::uint32_t>& pixels){
 static const std::vector<float> table=[]{
  std::vector<float> values(65536);
  for(unsigned i=0;i<values.size();++i)values[i]=decodeHalf(uint16_t(i));
  return values;
 }();
 const float* lut=table.data();
 for(auto& pixel:pixels){
  pixel=displayPixel(lut[source[0]],lut[source[1]],lut[source[2]]);
  source+=4;
 }
}
const uint32_t sunShadowVertexShader[]=
#include "sunshadow.vert.inc"
;
const uint32_t sunShadowFragmentShader[]=
#include "sunshadow.frag.inc"
;
struct Vertex {float position[4],uv[2],lighting[4],light0[4],light1[4],surface[4],worldNormal[4];};
// Keep every position/UV/light at full precision. The vertex shader derives
// edges, UV differences and outward vectors instead of streaming duplicates.
using ActorTriangle=GpuRenderer::ActorTriangle;
static_assert(sizeof(ActorTriangle)==96&&sizeof(Vertex)*3==312);
struct ActorLighting {std::array<std::array<float,4>,6> normalBrightness,light0,light1,surfaceNormal;std::array<float,4> originEye;};
static_assert(sizeof(ActorLighting)==400);
constexpr size_t MaxGpuActors=1024;
struct Buffer {VkBuffer handle=VK_NULL_HANDLE;VkDeviceMemory memory=VK_NULL_HANDLE;void* mapped=nullptr;VkDeviceSize size=0,window=0;uint32_t block=0,firstPage=0,pageCount=0;};
struct Image {VkImage handle=VK_NULL_HANDLE;VkImageView view=VK_NULL_HANDLE;VkDeviceMemory memory=VK_NULL_HANDLE;};
struct EmissionLevel {int width,height;std::vector<std::array<float,4>> pixels;};
// Store-low / run-high: cart atlases stay small; Vulkan presents a bilinear-
// upsampled working set so trimming source resolution can be judged live.
std::vector<uint32_t> upsamplePixels(const std::vector<uint32_t>& source,int width,int height,int scale){
 if(scale<=1||width<1||height<1||source.size()!=size_t(width)*height)return source;
 int outW=width*scale,outH=height*scale;std::vector<uint32_t> out(size_t(outW)*outH);
 auto sample=[&](float x,float y){
  x=std::clamp(x,0.f,float(width-1));y=std::clamp(y,0.f,float(height-1));
  int x0=int(x),y0=int(y),x1=std::min(width-1,x0+1),y1=std::min(height-1,y0+1);float fx=x-x0,fy=y-y0;
  auto mix=[](uint32_t a,uint32_t b,float t){uint32_t o=0;for(int c=0;c<4;++c){int s=c*8;auto av=(a>>s)&255u,bv=(b>>s)&255u;o|=unsigned(av*(1-t)+bv*t)<<s;}return o;};
  auto a=mix(source[size_t(y0*width+x0)],source[size_t(y0*width+x1)],fx);auto b=mix(source[size_t(y1*width+x0)],source[size_t(y1*width+x1)],fx);return mix(a,b,fy);
 };
 for(int y=0;y<outH;++y)for(int x=0;x<outW;++x)out[size_t(y*outW+x)]=sample((x+.5f)/scale-.5f,(y+.5f)/scale-.5f);
 return out;
}
// A material's surface map for the GPU (SoftwareRenderer::Texture::surfaceMap with its relief): RGBA8,
// r relief, g roughness, b metalness, a cavity, with its mip chain. Roughness filters as its square
// (the lobe's width adds in alpha, not in r), the rest by their mean.
std::vector<std::vector<uint8_t>> surfaceBytes(int width,int height,const std::vector<uint32_t>& level0){
 std::vector<std::vector<uint8_t>> levels;std::vector<uint32_t> current=level0;int w=width,h=height;
 auto bytesOf=[](const std::vector<uint32_t>& v){std::vector<uint8_t> out(v.size()*4);std::memcpy(out.data(),v.data(),out.size());return out;};
 levels.push_back(bytesOf(current));
 while(w>1||h>1){const int nw=std::max(1,w/2),nh=std::max(1,h/2);std::vector<uint32_t> next(size_t(nw)*nh);
  for(int y=0;y<nh;++y)for(int x=0;x<nw;++x){float sum[4]{};
   for(int j=0;j<2;++j)for(int i=0;i<2;++i){const uint32_t p=current[size_t(std::min(h-1,y*2+j))*w+std::min(w-1,x*2+i)];
    for(int c=0;c<4;++c){const float v=float((p>>(c*8))&255u)/255.f;sum[c]+=c==1?v*v:v;}}
   uint32_t out=0;for(int c=0;c<4;++c){const float v=c==1?std::sqrt(sum[c]*.25f):sum[c]*.25f;out|=uint32_t(std::clamp(int(std::lround(v*255.f)),0,255))<<(c*8);}
   next[size_t(y)*nw+x]=out;}
  levels.push_back(bytesOf(next));current=std::move(next);w=nw;h=nh;}
 return levels;
}
std::vector<uint8_t> upsampleRelief(const std::vector<uint8_t>& source,int width,int height,int scale){
 if(scale<=1||width<1||height<1||source.size()!=size_t(width)*height)return source;
 int outW=width*scale,outH=height*scale;std::vector<uint8_t> out(size_t(outW)*outH);
 for(int y=0;y<outH;++y)for(int x=0;x<outW;++x){
  float sx=(x+.5f)/scale-.5f,sy=(y+.5f)/scale-.5f;sx=std::clamp(sx,0.f,float(width-1));sy=std::clamp(sy,0.f,float(height-1));
  int x0=int(sx),y0=int(sy),x1=std::min(width-1,x0+1),y1=std::min(height-1,y0+1);float fx=sx-x0,fy=sy-y0;
  float a=source[size_t(y0*width+x0)]*(1-fx)+source[size_t(y0*width+x1)]*fx;float b=source[size_t(y1*width+x0)]*(1-fx)+source[size_t(y1*width+x1)]*fx;
  out[size_t(y*outW+x)]=uint8_t(std::lround(a*(1-fy)+b*fy));
 }
 return out;
}
std::vector<Point3> upsampleNormals(const std::vector<Point3>& source,int width,int height,int scale){
 if(scale<=1||width<1||height<1||source.size()!=size_t(width)*height)return source;
 int outW=width*scale,outH=height*scale;std::vector<Point3> out(size_t(outW)*outH);
 auto at=[&](int x,int y)->Point3{return source[size_t(std::clamp(y,0,height-1)*width+std::clamp(x,0,width-1))];};
 for(int y=0;y<outH;++y)for(int x=0;x<outW;++x){
  float sx=(x+.5f)/scale-.5f,sy=(y+.5f)/scale-.5f;int x0=int(std::floor(sx)),y0=int(std::floor(sy));float fx=sx-x0,fy=sy-y0;
  auto a=at(x0,y0)*(1-fx)+at(x0+1,y0)*fx,b=at(x0,y0+1)*(1-fx)+at(x0+1,y0+1)*fx,n=a*(1-fy)+b*fy;
  float len=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);out[size_t(y*outW+x)]=len>.0001f?n*(1.f/len):Point3{0,0,1};
 }
 return out;
}
float srgbLinear(float encoded){return encoded<=.04045f?encoded/12.92f:std::pow((encoded+.055f)/1.055f,2.4f);}
uint8_t srgbByteSlow(float linear){float encoded=linear<=.0031308f?linear*12.92f:1.055f*std::pow(linear,1.f/2.4f)-.055f;return uint8_t(std::lround(std::clamp(encoded,0.f,1.f)*255.f));}
struct SrgbEncoding {std::array<uint8_t,4096> candidates;std::array<float,255> upper;};
const SrgbEncoding&srgbEncoding(){
 static const auto result=[] {SrgbEncoding table{};
  for(size_t i=0;i<table.candidates.size();++i)table.candidates[i]=srgbByteSlow(float(i)/float(table.candidates.size()-1));
  for(size_t code=0;code<table.upper.size();++code){
   // The mathematical half-byte boundary seeds the search. Find the first
   // float whose reference encoding rounds upward, retaining the old encoder's
   // exact behaviour even at floating-point ties around that boundary.
   double encoded=(double(code)+.5)/255.;double linear=encoded<=.04045?encoded/12.92:std::pow((encoded+.055)/1.055,2.4);
   uint32_t seed=std::bit_cast<uint32_t>(float(linear)),lower=0,upper=std::bit_cast<uint32_t>(1.f);
   if(srgbByteSlow(std::bit_cast<float>(seed))>code)upper=seed;else lower=seed;
   while(upper-lower>1){uint32_t middle=lower+(upper-lower)/2;if(srgbByteSlow(std::bit_cast<float>(middle))>code)upper=middle;else lower=middle;}
   table.upper[code]=std::bit_cast<float>(upper);
  }
  return table;
 }();return result;
}
uint8_t srgbByte(float linear){
 if(!(linear>0))return 0;if(linear>=1)return 255;const auto&table=srgbEncoding();
 unsigned code=table.candidates[size_t(linear*float(table.candidates.size()-1))];
 // Bins select a nearby code; exact monotonic cutpoints correct the candidate.
 // There are no per-texel powers and no approximate uploaded colour values.
 while(code<255&&linear>=table.upper[code])++code;
 while(code>0&&linear<table.upper[code-1])--code;
 return uint8_t(code);
}
void completeRadianceMips(std::vector<EmissionLevel>&result){
 while(result.back().width>1||result.back().height>1){
  const auto&previous=result.back();int w=previous.width,h=previous.height,nw=std::max(1,w/2),nh=std::max(1,h/2);EmissionLevel next{nw,nh,std::vector<std::array<float,4>>(size_t(nw)*nh)};
  // Equal-area footprints include odd last rows/columns. Integer overlap
  // weights avoid boundary rounding and preserve the mean at every level.
  for(int y=0;y<nh;++y)for(int x=0;x<nw;++x){std::array<double,4> sum{};int left=x*w,right=(x+1)*w,top=y*h,bottom=(y+1)*h;
   for(int sy=top/nh;sy<(bottom+nh-1)/nh;++sy)for(int sx=left/nw;sx<(right+nw-1)/nw;++sx){
    int wx=std::min((sx+1)*nw,right)-std::max(sx*nw,left),wy=std::min((sy+1)*nh,bottom)-std::max(sy*nh,top);double weight=double(wx)*wy;
    const auto&sample=previous.pixels[size_t(sy*w+sx)];for(size_t c=0;c<sum.size();++c)sum[c]+=sample[c]*weight;
   }
   auto&sample=next.pixels[size_t(y*nw+x)];for(size_t c=0;c<sum.size();++c)sample[c]=float(sum[c]/(double(w)*h));
  }
  result.push_back(std::move(next));
 }
}
std::vector<EmissionLevel> diffuseMips(int width,int height,const std::vector<uint32_t>&pixels){
 if(width<1||height<1||pixels.size()!=size_t(width)*height)throw std::runtime_error("Invalid diffuse atlas dimensions");
 static const auto linear=[] {std::array<float,256> values{};for(size_t i=0;i<values.size();++i)values[i]=srgbLinear(float(i)/255.f);return values;}();
 std::vector<EmissionLevel> result;result.push_back({width,height,{}});auto&base=result.back().pixels;base.reserve(pixels.size());
 for(auto p:pixels)base.push_back({linear[(p>>16)&255],linear[(p>>8)&255],linear[p&255],float(p>>24)/255.f});
 completeRadianceMips(result);return result;
}
std::vector<std::vector<uint8_t>> diffuseBytes(int width,int height,const std::vector<uint32_t>&pixels){
 const auto radiance=diffuseMips(width,height,pixels);std::vector<std::vector<uint8_t>> result;result.reserve(radiance.size());
 // Level zero remains the exact source atlas, including alpha and atlas seams.
 result.emplace_back(pixels.size()*4);std::memcpy(result.back().data(),pixels.data(),result.back().size());
 for(size_t level=1;level<radiance.size();++level){const auto&source=radiance[level].pixels;std::vector<uint8_t> bytes(source.size()*4);
  for(size_t i=0;i<source.size();++i){bytes[i*4]=srgbByte(source[i][2]);bytes[i*4+1]=srgbByte(source[i][1]);bytes[i*4+2]=srgbByte(source[i][0]);bytes[i*4+3]=uint8_t(std::lround(std::clamp(source[i][3],0.f,1.f)*255.f));}
  result.push_back(std::move(bytes));
 }
 return result;
}
// Decode before filtering: averaging encoded phosphor values darkens small CRT
// text, and decoding after bilinear interpolation does not conserve radiance.
std::vector<EmissionLevel> emissionMips(int width,int height,const std::vector<uint32_t>& pixels){
 if(width<1||height<1||pixels.size()!=size_t(width)*height)throw std::runtime_error("Invalid emission atlas dimensions");
 static const auto linear=[] {std::array<float,256> values{};for(size_t i=0;i<values.size();++i)values[i]=std::pow(float(i)/255.f,2.2f);return values;}();
 std::vector<EmissionLevel> result;result.push_back({width,height,{}});auto&base=result.back().pixels;base.reserve(pixels.size());
 for(auto p:pixels)base.push_back({linear[(p>>16)&255],linear[(p>>8)&255],linear[p&255],float(p>>24)/255.f});
 completeRadianceMips(result);return result;
}
std::vector<EmissionLevel> normalMips(int width,int height,const std::vector<Point3>&normals){
 if(width<1||height<1||normals.size()!=size_t(width)*height)throw std::runtime_error("Invalid normal atlas dimensions");
 std::vector<EmissionLevel> result;result.push_back({width,height,{}});auto&base=result.back().pixels;base.reserve(normals.size());
 // Keep unnormalized first moments through all mip reductions. Renormalizing
 // intermediate levels biases later directions toward incoherent texel groups.
 for(auto n:normals)base.push_back({n.x,n.y,n.z,1.f});completeRadianceMips(result);return result;
}
std::vector<std::vector<uint8_t>> normalBytes(int width,int height,const std::vector<Point3>&normals){
 const auto moments=normalMips(width,height,normals);std::vector<std::vector<uint8_t>> result;result.reserve(moments.size());
 for(const auto&level:moments){std::vector<uint8_t> bytes(level.pixels.size()*8);
  for(size_t i=0;i<level.pixels.size();++i){auto sample=level.pixels[i];float length=std::sqrt(sample[0]*sample[0]+sample[1]*sample[1]+sample[2]*sample[2]);std::array<int16_t,4> encoded{};
   // Filtering interpolates the true first moment directly, so cancellation
   // and unequal coherence between neighbouring mip texels remain correct.
   for(size_t c=0;c<3;++c)encoded[c]=int16_t(std::clamp(sample[c],-1.f,1.f)*32767.f);
   encoded[3]=int16_t(std::clamp(length,0.f,1.f)*32767.f);std::memcpy(bytes.data()+i*8,encoded.data(),8);
  }
  result.push_back(std::move(bytes));
 }
 return result;
}
uint16_t emissionHalf(float value){
 uint32_t bits=std::bit_cast<uint32_t>(value),sign=(bits>>16)&0x8000u,mantissa=bits&0x7fffffu;int exponent=int((bits>>23)&255)-127+15;
 if(exponent<=0){if(exponent<-10)return uint16_t(sign);mantissa|=0x800000u;int shift=14-exponent;uint32_t rounded=mantissa>>shift,remainder=mantissa&((1u<<shift)-1),tie=1u<<(shift-1);if(remainder>tie||(remainder==tie&&(rounded&1)))++rounded;return uint16_t(sign|rounded);}
 if(exponent>=31)return uint16_t(sign|0x7c00u|(mantissa?0x200u:0u));
 uint32_t rounded=mantissa>>13,remainder=mantissa&0x1fffu;if(remainder>0x1000u||(remainder==0x1000u&&(rounded&1)))++rounded;
 if(rounded==0x400u){rounded=0;++exponent;}return uint16_t(sign|(uint32_t(exponent)<<10)|rounded);
}
float emissionFloat(uint16_t bits){
 float value=(bits&0x7c00u)==0?std::ldexp(float(bits&0x3ffu),-24):std::ldexp(1.f+float(bits&0x3ffu)/1024.f,int((bits>>10)&31)-15);return (bits&0x8000u)?-value:value;
}
// A lamp record's colour slots (lamps[2i+1].zw) carry its linear tone as half
// floats: z = red | green<<16, w = blue | beam<<16 (WorldLight::beamCode), unpacked with unpackHalf2x16.
// Channels stay at or above 2^-10, so neither slot's bits form a denormal or NaN.
std::array<float,2> lampToneSlots(Point3 tone,float beam=1.f){auto h=[](float v){return uint32_t(emissionHalf(std::clamp(v,1.f/1024.f,60000.f)));};return {std::bit_cast<float>(h(tone.x)|h(tone.y)<<16),std::bit_cast<float>(h(tone.z)|h(std::max(beam,1.f))<<16)};}
std::vector<std::vector<uint8_t>> emissionBytes(const std::vector<EmissionLevel>& levels){
 std::vector<std::vector<uint8_t>> result;result.reserve(levels.size());
 for(const auto&level:levels){std::vector<uint8_t> bytes(level.pixels.size()*8);for(size_t i=0;i<level.pixels.size();++i)for(size_t c=0;c<4;++c){auto half=emissionHalf(level.pixels[i][c]);std::memcpy(bytes.data()+i*8+c*2,&half,2);}result.push_back(std::move(bytes));}
 return result;
}
}
bool GpuRenderer::testDiffuseMips(){
 // Dense samples, bin edges and adjacent floats at every byte transition must
 // match the retained slow encoding, including its float tie behaviour.
 for(uint32_t i=0;i<=1048576;++i){float value=float(i)/1048576.f;if(srgbByte(value)!=srgbByteSlow(value))return false;}
 const auto&encoding=srgbEncoding();
 for(size_t code=0;code<encoding.upper.size();++code){float boundary=encoding.upper[code];for(float value:{std::nextafter(boundary,0.f),boundary,std::nextafter(boundary,1.f)})if(srgbByte(value)!=srgbByteSlow(value))return false;
  if(srgbByte(std::nextafter(boundary,0.f))!=code||srgbByte(boundary)!=code+1)return false;
 }
 for(size_t i=0;i<encoding.candidates.size();++i){float boundary=float(i)/float(encoding.candidates.size()-1);for(float value:{std::nextafter(boundary,0.f),boundary,std::nextafter(boundary,1.f)})if(srgbByte(value)!=srgbByteSlow(value))return false;}
 // Validate the linear intermediate and the quantized sRGB upload separately.
 for(auto size:{std::array<int,2>{1,1},{3,5},{5,3},{1,7},{7,1},{9,7},{32,32},{348,307}}){
  int w=size[0],h=size[1];std::vector<uint32_t> source(size_t(w)*h);std::array<double,4> expected{};
  for(size_t i=0;i<source.size();++i){uint32_t r=uint32_t((i*73+17)%256),g=uint32_t((i*19+63)%256),b=uint32_t((i*131+241)%256),a=uint32_t((i*7+29)%256);source[i]=(a<<24)|(r<<16)|(g<<8)|b;
   expected[0]+=srgbLinear(float(r)/255.f);expected[1]+=srgbLinear(float(g)/255.f);expected[2]+=srgbLinear(float(b)/255.f);expected[3]+=double(a)/255.;
  }
  for(auto&channel:expected)channel/=source.size();auto levels=diffuseMips(w,h,source);auto bytes=diffuseBytes(w,h,source);
  if(bytes[0].size()!=source.size()*4||std::memcmp(bytes[0].data(),source.data(),bytes[0].size())!=0)return false;
  for(size_t mip=0;mip<levels.size();++mip){const auto&level=levels[mip];if(level.width!=std::max(1,w>>mip)||level.height!=std::max(1,h>>mip)||bytes[mip].size()!=level.pixels.size()*4)return false;
   std::array<double,4> average{},uploaded{};
   for(size_t i=0;i<level.pixels.size();++i)for(size_t c=0;c<4;++c){float value=level.pixels[i][c];uint8_t encoded=bytes[mip][i*4+(c==3?3:2-c)];float decoded=c==3?float(encoded)/255.f:srgbLinear(float(encoded)/255.f);
    if(!std::isfinite(value)||value<0||value>1||std::fabs(value-decoded)>(c==3?.00197f:.0045f))return false;average[c]+=value;uploaded[c]+=decoded;
   }
   for(size_t c=0;c<4;++c)if(std::fabs(average[c]/level.pixels.size()-expected[c])>.000002||std::fabs(uploaded[c]/level.pixels.size()-expected[c])>(c==3?.00197:.0045))return false;
  }
  if(levels.back().width!=1||levels.back().height!=1)return false;
 }
 std::vector<uint32_t> checker(32*32);for(int y=0;y<32;++y)for(int x=0;x<32;++x)checker[size_t(y*32+x)]=((x+y)&1)?0xffffffffu:0xff000000u;
 auto checkerLevels=diffuseMips(32,32,checker);auto checkerBytes=diffuseBytes(32,32,checker);
 for(size_t level=1;level<checkerLevels.size();++level)for(size_t i=0;i<checkerLevels[level].pixels.size();++i){auto sample=checkerLevels[level].pixels[i];if(sample[0]!=.5f||sample[1]!=.5f||sample[2]!=.5f||sample[3]!=1)return false;auto offset=i*4;if(checkerBytes[level][offset]!=188||checkerBytes[level][offset+1]!=188||checkerBytes[level][offset+2]!=188||checkerBytes[level][offset+3]!=255)return false;}
 auto neutral=diffuseBytes(7,5,std::vector<uint32_t>(35,0x49757575u));for(const auto&level:neutral)for(size_t i=0;i<level.size();i+=4)if(level[i]!=117||level[i+1]!=117||level[i+2]!=117||level[i+3]!=73)return false;
 std::vector<uint32_t> edge(15,0xff000000u);edge.back()=0xffffffffu;for(const auto&level:diffuseMips(3,5,edge)){double mean=0;for(const auto&sample:level.pixels)mean+=sample[0];if(std::fabs(mean/level.pixels.size()-1./15.)>.000001)return false;}
 return true;
}
bool GpuRenderer::testGameDiffuseEncoding(const std::vector<const SoftwareRenderer::Texture*>&textures,std::array<uint64_t,4>&statistics,std::array<double,2>&milliseconds){
 statistics={0,0,14695981039346656037ull,14695981039346656037ull};milliseconds={};srgbByte(.5f);bool equal=true;
 for(const auto*texture:textures){if(!texture||texture->additive||texture->width<1||texture->height<1||texture->pixels.empty())continue;
  auto levels=diffuseMips(texture->width,texture->height,texture->pixels);size_t count=0;for(size_t mip=1;mip<levels.size();++mip)count+=levels[mip].pixels.size()*3;std::array<std::vector<uint8_t>,2> encoded;
  for(int reference=0;reference<2;++reference){auto&bytes=encoded[reference];bytes.resize(count);size_t cursor=0;auto start=std::chrono::steady_clock::now();
   if(reference){for(size_t mip=1;mip<levels.size();++mip)for(const auto&pixel:levels[mip].pixels)for(size_t channel=0;channel<3;++channel)bytes[cursor++]=srgbByteSlow(pixel[channel]);}
   else{for(size_t mip=1;mip<levels.size();++mip)for(const auto&pixel:levels[mip].pixels)for(size_t channel=0;channel<3;++channel)bytes[cursor++]=srgbByte(pixel[channel]);}
   milliseconds[reference]+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
   for(auto byte:bytes){statistics[reference+2]^=byte;statistics[reference+2]*=1099511628211ull;}
  }
  equal&=encoded[0]==encoded[1];++statistics[0];statistics[1]+=count;
 }
 return equal;
}
bool GpuRenderer::testNormalMips(){
 for(auto size:{std::array<int,2>{1,1},{3,5},{5,3},{1,7},{7,1},{9,7},{32,32}}){
  int w=size[0],h=size[1];std::vector<Point3> source(size_t(w)*h);std::array<double,3> expected{};
  for(size_t i=0;i<source.size();++i){float x=float(int((i*73+17)%201)-100)/125.f,y=float(int((i*19+63)%201)-100)/125.f,z=.4f;float inv=1.f/std::sqrt(x*x+y*y+z*z);source[i]={x*inv,y*inv,z*inv};expected[0]+=source[i].x;expected[1]+=source[i].y;expected[2]+=source[i].z;}
  for(auto&channel:expected)channel/=source.size();auto levels=normalMips(w,h,source);auto bytes=normalBytes(w,h,source);
  for(size_t mip=0;mip<levels.size();++mip){const auto&level=levels[mip];if(level.width!=std::max(1,w>>mip)||level.height!=std::max(1,h>>mip)||bytes[mip].size()!=level.pixels.size()*8)return false;std::array<double,3> average{};
   for(size_t i=0;i<level.pixels.size();++i){const auto&moment=level.pixels[i];std::array<int16_t,4> encoded{};std::memcpy(encoded.data(),bytes[mip].data()+i*8,8);float alpha=float(encoded[3])/32767.f;
    if(alpha<0||alpha>1)return false;
    for(size_t c=0;c<3;++c){average[c]+=moment[c];float recovered=float(encoded[c])/32767.f;if(!std::isfinite(recovered)||std::fabs(recovered-moment[c])>.000065f)return false;}
   }
   for(size_t c=0;c<3;++c)if(std::fabs(average[c]/level.pixels.size()-expected[c])>.000002)return false;
  }
 }
 // An incoherent group has a short mean vector, and must not have the same
 // influence on the next direction as three coherent groups of equal area.
 std::vector<Point3> pathological(16,{.6f,0,.8f});float x=std::sqrt(.96f);
 pathological[0]={x,0,.2f};pathological[1]={-x,0,.2f};pathological[4]={x,0,.2f};pathological[5]={-x,0,.2f};
 auto moments=normalMips(4,4,pathological);auto bytes=normalBytes(4,4,pathological);auto mean=moments.back().pixels[0];
 if(std::fabs(mean[0]-.45f)>.000001f||std::fabs(mean[1])>.000001f||std::fabs(mean[2]-.65f)>.000001f)return false;
 std::array<int16_t,4> encoded{};std::memcpy(encoded.data(),bytes.back().data(),8);float length=std::sqrt(.45f*.45f+.65f*.65f);
 if(std::fabs(float(encoded[0])/32767.f-.45f)>.00004f||std::fabs(float(encoded[2])/32767.f-.65f)>.00004f||std::fabs(float(encoded[3])/32767.f-length)>.00004f)return false;
 // Bilinear samples of groups with different coherence retain their weighted
 // direction; unit RGB plus a separate interpolated length cannot do this.
 std::array<int16_t,4> left{},right{};std::memcpy(left.data(),bytes[1].data(),8);std::memcpy(right.data(),bytes[1].data()+8,8);
 float xMoment=float(left[0]+right[0])/(2.f*32767.f),zMoment=float(left[2]+right[2])/(2.f*32767.f);float bilinearLength=std::sqrt(xMoment*xMoment+zMoment*zMoment);
 if(std::fabs(xMoment-.3f)>.00004f||std::fabs(zMoment-.5f)>.00004f||std::fabs(xMoment/bilinearLength-.51449575f)>.0001f||std::fabs(zMoment/bilinearLength-.85749293f)>.0001f)return false;
 // Cancellation stays finite and fully rough, and an odd border survives.
 auto cancelled=normalBytes(2,1,{{1,0,0},{-1,0,0}});std::memcpy(encoded.data(),cancelled.back().data(),8);if(encoded[0]!=0||encoded[1]!=0||encoded[2]!=0||encoded[3]!=0)return false;
 std::vector<Point3> edge(15,{0,0,1});edge.back()={1,0,0};auto last=normalMips(3,5,edge).back().pixels[0];if(std::fabs(last[0]-1.f/15)>.000001f||std::fabs(last[2]-14.f/15)>.000001f)return false;
 return true;
}
bool GpuRenderer::testLampTones(){
 auto luma=[](Point3 c){return c.x*.2126f+c.y*.7152f+c.z*.0722f;};
 auto unpack=[](std::array<float,2> slots){uint32_t z=std::bit_cast<uint32_t>(slots[0]),w=std::bit_cast<uint32_t>(slots[1]);return std::array<float,4>{emissionFloat(uint16_t(z&0xffffu)),emissionFloat(uint16_t(z>>16)),emissionFloat(uint16_t(w&0xffffu)),emissionFloat(uint16_t(w>>16))};};
 auto packs=[&](Point3 c){auto slots=lampToneSlots(c);auto u=unpack(slots);float in[3]={c.x,c.y,c.z};
  for(float s:slots)if(std::fpclassify(s)!=FP_NORMAL)return false;if(u[3]!=1.f)return false;
  for(int i=0;i<3;++i)if(std::fabs(u[size_t(i)]-std::max(in[i],1.f/1024.f))>std::max(in[i],1.f/1024.f)*.0006f)return false;return true;};
 for(float kelvin:{1000.f,1300.f,1900.f,3400.f,5600.f,12000.f})for(float tint:{-1.f,0.f,.3f,1.f}){
  // White gel: exactly the shader's old Planck lampColour (fp32, as scene.frag computed it).
  const float lambda[3]={610e-9f,550e-9f,465e-9f};float c[3];for(int i=0;i<3;++i)c[i]=1.f/(std::pow(lambda[i],5.f)*(std::exp(1.4388e-2f/(lambda[i]*std::max(kelvin,800.f)))-1.f));
  c[1]*=1.f+tint*.35f;c[2]*=1.f-tint*.1f;float y=c[0]*.2126f+c[1]*.7152f+c[2]*.0722f;Point3 planck{c[0]/y,c[1]/y,c[2]/y};
  auto white=WorldLight::tone(kelvin,tint,{1,1,1}),grey=WorldLight::tone(kelvin,tint,{.4f,.4f,.4f});
  if(std::fabs(white.x-planck.x)>planck.x*2e-4f||std::fabs(white.y-planck.y)>planck.y*2e-4f||std::fabs(white.z-planck.z)>planck.z*2e-4f+1e-6f)return false;
  if(std::fabs(grey.x-white.x)>1e-5f*white.x||std::fabs(grey.y-white.y)>1e-5f*white.y||std::fabs(luma(white)-1.f)>1e-4f||!packs(white))return false;
  // Saturated gels keep the authored brightness unless a channel would pass the cap.
  float bare=std::max({white.x,white.y,white.z});
  for(Point3 gel:{Point3{1,.1f,.06f},Point3{.1f,1,.15f},Point3{.15f,.35f,1},Point3{1,0,0},Point3{0,0,1}}){
   auto t=WorldLight::tone(kelvin,tint,gel);float peak=std::max({t.x,t.y,t.z});
   if(!std::isfinite(peak)||t.x<0||t.y<0||t.z<0||peak>std::max(2.f,bare)*1.0001f||luma(t)>1.0001f||!packs(t))return false;
   if(peak<std::max(2.f,bare)*.9999f&&std::fabs(luma(t)-1.f)>1e-4f)return false;
  }
 }
 // A red emergency gel reads red, a resonance gel green and a monitor gel blue.
 auto red=WorldLight::tone(3400,0,{1,.1f,.06f}),green=WorldLight::tone(5600,.3f,{.1f,1,.15f}),blue=WorldLight::tone(6500,0,{.15f,.35f,1});
 return red.x>8*red.y&&red.x>8*red.z&&green.y>4*green.x&&green.y>4*green.z&&blue.z>1.5f*blue.y&&blue.z>4*blue.x;
}
bool GpuRenderer::testEmissionMips(){
 for(auto size:{std::array<int,2>{1,1},{3,5},{5,3},{1,7},{7,1},{9,7},{32,32},{348,307}}){
  int w=size[0],h=size[1];std::vector<uint32_t> source(size_t(w)*h);std::array<double,4> expected{};
  for(size_t i=0;i<source.size();++i){uint32_t r=uint32_t((i*73+17)%256),g=uint32_t((i*19+63)%256),b=uint32_t((i*131+241)%256),a=uint32_t((i*7+29)%256);source[i]=(a<<24)|(r<<16)|(g<<8)|b;
   expected[0]+=std::pow(double(r)/255.,2.2);expected[1]+=std::pow(double(g)/255.,2.2);expected[2]+=std::pow(double(b)/255.,2.2);expected[3]+=double(a)/255.;
  }
  for(auto&channel:expected)channel/=source.size();auto levels=emissionMips(w,h,source);auto bytes=emissionBytes(levels);
  for(size_t mip=0;mip<levels.size();++mip){const auto&level=levels[mip];if(level.width!=std::max(1,w>>mip)||level.height!=std::max(1,h>>mip)||level.pixels.size()!=size_t(level.width)*level.height||bytes[mip].size()!=level.pixels.size()*8)return false;
   std::array<double,4> average{},uploaded{};
   for(size_t i=0;i<level.pixels.size();++i)for(size_t c=0;c<4;++c){float value=level.pixels[i][c];uint16_t half=0;std::memcpy(&half,bytes[mip].data()+i*8+c*2,2);float decoded=emissionFloat(half);
    if(!std::isfinite(value)||value<0||value>1||!std::isfinite(decoded)||std::fabs(value-decoded)>.00025f)return false;average[c]+=value;uploaded[c]+=decoded;
   }
   for(size_t c=0;c<4;++c)if(std::fabs(average[c]/level.pixels.size()-expected[c])>.000002||std::fabs(uploaded[c]/level.pixels.size()-expected[c])>.00025)return false;
  }
  if(levels.back().width!=1||levels.back().height!=1)return false;
 }
 // An odd edge texel must survive all the way to 1x1 instead of being dropped.
 std::vector<uint32_t> edge(15,0xff000000u);edge.back()=0xffffffffu;auto odd=emissionMips(3,5,edge);
 for(const auto&level:odd){double mean=0;for(const auto&p:level.pixels)mean+=p[0];if(std::fabs(mean/level.pixels.size()-1./15.)>.000001)return false;}
 auto black=emissionMips(7,5,std::vector<uint32_t>(35,0xff000000u));for(const auto&level:black)for(const auto&p:level.pixels)if(p[0]!=0||p[1]!=0||p[2]!=0||p[3]!=1)return false;
 // Include IEEE half subnormals and round-to-nearest-even ties used by dim logs.
 if(emissionHalf(0)!=0||emissionHalf(1)!=0x3c00||emissionHalf(std::ldexp(1.f,-24))!=1||emissionHalf(std::ldexp(1.f,-25))!=0||emissionHalf(1.f+std::ldexp(1.f,-11))!=0x3c00||emissionHalf(1.f+3*std::ldexp(1.f,-11))!=0x3c02)return false;
 return true;
}
struct GpuRenderer::Impl {
 VkInstance instance=VK_NULL_HANDLE;VkPhysicalDevice physical=VK_NULL_HANDLE;VkDevice device=VK_NULL_HANDLE;VkQueue queue=VK_NULL_HANDLE;uint32_t family=0;
 bool yieldOnAcquire=false;
 HWND hwnd=nullptr;VkSurfaceKHR surface=VK_NULL_HANDLE;VkSwapchainKHR swapchain=VK_NULL_HANDLE;VkFormat swapFormat=VK_FORMAT_UNDEFINED;VkExtent2D swapExtent{};std::vector<VkImage> swapImages;std::vector<VkImageView> swapViews;std::vector<VkFramebuffer> swapFrames;std::vector<VkSemaphore> readySemaphores;VkRenderPass compositePass=VK_NULL_HANDLE;VkDescriptorSetLayout compositeSetLayout=VK_NULL_HANDLE;VkPipelineLayout compositeLayout=VK_NULL_HANDLE;VkPipeline compositePipeline=VK_NULL_HANDLE;VkDescriptorPool compositeDescriptors=VK_NULL_HANDLE;Image overlay;bool overlayInitialized=false;int overlayWidth=0,overlayHeight=0;
 int surfaceClientWidth=0,surfaceClientHeight=0;
 VkExtent2D mirrorExtent{};VkRenderPass mirrorPass=VK_NULL_HANDLE;VkPipeline mirrorPipeline=VK_NULL_HANDLE;std::vector<VkImageView> mirrorViews;std::vector<VkFramebuffer> mirrorFrames;std::uint64_t mirrorPresented=0;
 // Stereo block: clip, enabled, fog powers, then darkness (ambient scale, muzzle
 // falloff), then the four fog lamps' linear tones (vec4 each). Transient lights
 // (gun flashes, sparks, arcs) live in the per-frame lamp storage buffer.
 bool vrMode=false;int vrEye=0;float vrScale=1;
 // VR sun shadows: the near cascade every frame, the two far ones on alternate frames. A cascade skipped keeps
 // the matrix it was last drawn with (sunDrawn), so its map and its lookup agree.
 std::array<float,56> sunDrawn{};std::array<bool,3> sunSkip{},sunDrawnOnce{};std::uint64_t vrShadowFrame=0;
 uint32_t sceneWidth()const{return vrMode?std::max(1u,uint32_t(float(width)*vrScale+.5f)):uint32_t(width);}
 uint32_t sceneHeight()const{return vrMode?std::max(1u,uint32_t(float(height)*vrScale+.5f)):uint32_t(height);}std::array<Image,2> vrOutputs{};std::array<float,944> vrProjection=[]{std::array<float,944> v{};v[24]=1.f;v[25]=.045f;for(int i=0;i<4;++i){auto t=WorldLight{}.tone();v[size_t(28+i*4)]=t.x;v[size_t(29+i*4)]=t.y;v[size_t(30+i*4)]=t.z;}return v;}();VkDescriptorSetLayout projectionLayout=VK_NULL_HANDLE;VkDescriptorPool projectionPool=VK_NULL_HANDLE;std::array<VkDescriptorSet,2> projectionSets{};std::array<Buffer,2> projectionBuffers{};
 VkCommandPool pool=VK_NULL_HANDLE;
 // Two frames in flight: CPU prepares frame N while GPU renders frame N-1.
 // Each slot owns its command buffer, fence, dynamic vertex buffer, overlay
 // staging buffer and swapchain-acquire semaphore so neither frame races
 // the other for write access to these mutable resources.
 static constexpr int FrameCount=2;
 int frameIndex=0;
 size_t frameVertexCapacity=0,frameActorCapacity=0;
 std::array<VkCommandBuffer,FrameCount> commands{};
 // Pass timestamps for the frame profiler: Stamps per frame slot (start, after
 // shadows, after the scene, after each post stage, after the composite).
 // Written only while the profiler runs (perf::enabled); play pays nothing.
 // A stage that does not run this frame leaves its pair equal (zero cost).
 static constexpr uint32_t Stamps=9;VkQueryPool timestamps=VK_NULL_HANDLE;double timestampPeriod=0;std::array<bool,FrameCount> stamped{};
 void stamp(VkCommandBuffer cmd,uint32_t index){if(!timestamps||!perf::enabled)return;vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,timestamps,uint32_t(frameIndex)*Stamps+index);if(index==Stamps-1)stamped[size_t(frameIndex)]=true;}
 void readStamps(int slot){
  if(!stamped[size_t(slot)])return;stamped[size_t(slot)]=false;if(!perf::enabled)return;
  std::array<uint64_t,Stamps> t{};if(vkGetQueryPoolResults(device,timestamps,uint32_t(slot)*Stamps,Stamps,sizeof(t),t.data(),sizeof(uint64_t),VK_QUERY_RESULT_64_BIT)!=VK_SUCCESS)return;
  const perf::Cost passes[Stamps-1]={perf::GpuShadows,perf::GpuScene,perf::GpuOcclusion,perf::GpuShafts,perf::GpuExposure,perf::GpuCompose,perf::GpuTaa,perf::GpuComposite};
  for(uint32_t i=0;i+1<Stamps;++i)if(t[i+1]>=t[i])perf::costs[passes[i]]+=double(t[i+1]-t[i])*timestampPeriod*1e-6;
 }
 std::array<VkFence,FrameCount> fences{};
 std::array<bool,FrameCount> frameInFlight{};
 std::array<Buffer,FrameCount> vertexBuffers{};
 std::array<Buffer,FrameCount> actorVertexBuffers{};
 std::array<std::vector<Buffer>,FrameCount> retiredBuffers{};
 // The CPU-visible VRAM heap ran out once; later geometry goes to system memory.
 bool deviceMappedFull=false;
 // Without Resizable BAR the CPU sees only a 256 MB window of the card. Asking for the byte that does not fit costs a
 // hundred and sixty milliseconds just to be told no, so we count what we put there and stop at three quarters.
 // Zero is a card we can see all of.
 VkDeviceSize windowRoom=0,windowUsed=0;uint32_t windowHeap=~0u;
 // Geometry built ahead lives in blocks set aside once, before play. Windows takes about two thirds of a millisecond
 // a megabyte to make a new allocation resident, and it does it on the card's queue: a 120 MB map walked into was an
 // 85 ms frame with the CPU asleep and the GPU's own clocks reading 5 ms. Nobody allocates during play any more.
 // A slot cannot be recycled until the same fence that retires the VkBuffer.
 static constexpr VkDeviceSize StreamPage=16384;
 static constexpr uint32_t BlockPages=16384;   // 256 MiB: the biggest map there is, with room beside it
 struct StreamBlock {VkDeviceMemory memory=VK_NULL_HANDLE;void* base=nullptr;std::vector<unsigned char> used;uint32_t type=0;};
 std::vector<StreamBlock> streamBlocks;
 // Cards that only show the CPU a 256 MB window (no Resizable BAR) get their blocks in plain video memory and the bytes
 // come through these: a worker fills a slot, the next frame copies it. One slot a frame is under a millisecond of GPU.
 static constexpr VkDeviceSize StageSlot=8u<<20;
 static constexpr int StageSlots=4;
 struct Finishing;struct Stage {enum State{Free,Filling,Flying} state=Free;std::future<void> fill;Finishing* job=nullptr;bool index=false;VkDeviceSize at=0,size=0;int frame=0;};
 std::array<Stage,StageSlots> stages;Buffer staging{};
 bool stagedStreams()const{return !streamBlocks.empty()&&!streamBlocks[0].base;}
 void reserveStreamMemory(bool testing=false){
  const auto& hw=retro::bootHardware();
  if(!testing&&((!surface&&!playPace)||vrMode||hw.totalMiB<8192||hw.availableMiB<3072||std::getenv("RM_NO_STREAM_POOL")))return;
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
  if(!testing&&QueryInformationJobObject(nullptr,JobObjectExtendedLimitInformation,&limit,sizeof(limit),nullptr)&&
     (limit.BasicLimitInformation.LimitFlags&(JOB_OBJECT_LIMIT_PROCESS_MEMORY|JOB_OBJECT_LIMIT_JOB_MEMORY)))return;
  VkPhysicalDeviceMemoryProperties props{};vkGetPhysicalDeviceMemoryProperties(physical,&props);
  constexpr VkMemoryPropertyFlags seen=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT|VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
  static const bool noWindow=std::getenv("RM_STREAM_STAGED")!=nullptr;   // a Resizable BAR card can be asked to behave like one without
  for(const bool direct:{true,false}){
   if(direct&&(testing||noWindow))continue;
   for(uint32_t i=0;i<props.memoryTypeCount;++i){
    const auto& type=props.memoryTypes[i];const VkDeviceSize heap=props.memoryHeaps[type.heapIndex].size;
    const VkMemoryPropertyFlags want=direct?seen:VkMemoryPropertyFlags(VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    // The 3.5 GB floor leaves a small card its textures. Without the window the type must not be the window itself.
    if((type.propertyFlags&want)!=want||heap<(7ull<<29)||(!direct&&(type.propertyFlags&VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)))continue;
    if(!direct){
     VkBufferCreateInfo probe{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};probe.size=StreamPage;probe.usage=VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_INDEX_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT;
     VkBuffer tried=VK_NULL_HANDLE;if(vkCreateBuffer(device,&probe,nullptr,&tried)!=VK_SUCCESS)return;
     VkMemoryRequirements req;vkGetBufferMemoryRequirements(device,tried,&req);vkDestroyBuffer(device,tried,nullptr);if(!(req.memoryTypeBits&(1u<<i)))continue;}
    const int blocks=testing?1:heap>=(11ull<<30)?5:heap>=(15ull<<29)?4:heap>=(11ull<<29)?2:1;   // an eighth of the card or so; the whole game is under three gigabytes
    for(int n=0;n<blocks;++n){
     VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};allocation.allocationSize=StreamPage*BlockPages;allocation.memoryTypeIndex=i;
     StreamBlock block;if(vkAllocateMemory(device,&allocation,nullptr,&block.memory)!=VK_SUCCESS)break;
     if(direct&&vkMapMemory(device,block.memory,0,VK_WHOLE_SIZE,0,&block.base)!=VK_SUCCESS){vkFreeMemory(device,block.memory,nullptr);break;}
     block.used.assign(BlockPages,0);block.type=i;streamBlocks.push_back(std::move(block));}
    if(streamBlocks.empty())continue;
    if(!direct)try{makeBuffer(staging,StageSlot*StageSlots,VK_BUFFER_USAGE_TRANSFER_SRC_BIT);}
     catch(...){for(auto&block:streamBlocks)vkFreeMemory(device,block.memory,nullptr);streamBlocks.clear();return;}
    // And half the window, for the small things that are written straight in: a shelf of bottles going to sleep.
    if(!direct&&!testing)for(uint32_t k=0;k<props.memoryTypeCount;++k)if((props.memoryTypes[k].propertyFlags&seen)==seen&&props.memoryHeaps[props.memoryTypes[k].heapIndex].size>=(200ull<<20)){
     VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};allocation.allocationSize=StreamPage*BlockPages/2;allocation.memoryTypeIndex=k;
     StreamBlock block;if(vkAllocateMemory(device,&allocation,nullptr,&block.memory)!=VK_SUCCESS)break;
     if(vkMapMemory(device,block.memory,0,VK_WHOLE_SIZE,0,&block.base)!=VK_SUCCESS){vkFreeMemory(device,block.memory,nullptr);break;}
     block.used.assign(BlockPages/2,0);block.type=k;streamBlocks.push_back(std::move(block));windowUsed+=allocation.allocationSize;break;}
    return;
   }
  }
 }
 // Windows moves a block of memory onto the card the first time work that uses it is sent, the whole block, at two thirds of
 // a millisecond a megabyte. Saved up for the first prop to land in it that was a hundred and sixty milliseconds in
 // somebody's face, and once more for every block after. So each is touched here, behind the loading screen, and nobody
 // waits for it: the card moves its furniture in while the CPU is busy reading models anyway.
 VkCommandBuffer settleCommand=VK_NULL_HANDLE;VkFence settleFence=VK_NULL_HANDLE;std::vector<VkBuffer> touched;
 void settleStreams(){
  if(streamBlocks.empty())return;
  VkCommandBufferAllocateInfo one{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};one.commandPool=pool;one.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;one.commandBufferCount=1;
  VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  check(vkAllocateCommandBuffers(device,&one,&settleCommand),"Allocate settling commands");check(vkCreateFence(device,&fence,nullptr,&settleFence),"Create settling fence");
  VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;check(vkBeginCommandBuffer(settleCommand,&begin),"Begin settling");
  for(auto&block:streamBlocks){VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};info.size=StreamPage;info.usage=VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_INDEX_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT;
   VkBuffer b=VK_NULL_HANDLE;if(vkCreateBuffer(device,&info,nullptr,&b)!=VK_SUCCESS)break;touched.push_back(b);
   VkMemoryRequirements need;vkGetBufferMemoryRequirements(device,b,&need);if(!(need.memoryTypeBits&(1u<<block.type))||vkBindBufferMemory(device,b,block.memory,0)!=VK_SUCCESS)break;
   vkCmdFillBuffer(settleCommand,b,0,StreamPage,0);}
  // Whatever is put at the head of a block next is put there after this, on the one queue there is.
  VkMemoryBarrier after{VK_STRUCTURE_TYPE_MEMORY_BARRIER};after.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;after.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT|VK_ACCESS_INDEX_READ_BIT;
  vkCmdPipelineBarrier(settleCommand,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,0,1,&after,0,nullptr,0,nullptr);
  check(vkEndCommandBuffer(settleCommand),"End settling");
  VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO};info.commandBufferCount=1;info.pCommandBuffers=&settleCommand;check(vkQueueSubmit(queue,1,&info,settleFence),"Submit settling");
 }
 // The first geometry written straight into a block must not be written under the fill.
 void streamsSettled(){
  if(!settleFence)return;
  check(vkWaitForFences(device,1,&settleFence,VK_TRUE,5000000000ull),"Wait for geometry memory");
  for(auto b:touched)vkDestroyBuffer(device,b,nullptr);touched.clear();
  vkDestroyFence(device,settleFence,nullptr);settleFence=VK_NULL_HANDLE;vkFreeCommandBuffers(device,pool,1,&settleCommand);settleCommand=VK_NULL_HANDLE;
 }
 // written: the caller fills it through its mapping, so it must lie where the CPU can see it.
 bool bindStreamBuffer(Buffer& b,const VkMemoryRequirements& req,VkDeviceSize size,bool written){
  if(streamBlocks.empty()||StreamPage%req.alignment)return false;
  streamsSettled();
  const uint32_t pages=uint32_t((req.size+StreamPage-1)/StreamPage);
  const bool staged=stagedStreams();
  for(size_t n=0;n<streamBlocks.size();++n){auto&block=streamBlocks[n];if(!(req.memoryTypeBits&(1u<<block.type))||(staged&&written!=(block.base!=nullptr)))continue;
   for(uint32_t at=0;at+pages<=block.used.size();){
    uint32_t free=0;
    while(free<pages&&!block.used[at+free])++free;
    if(free<pages){at+=free+1;continue;}
    check(vkBindBufferMemory(device,b.handle,block.memory,StreamPage*at),"Bind streaming geometry");
    std::fill_n(block.used.begin()+at,pages,(unsigned char)1);
    b.mapped=block.base?static_cast<char*>(block.base)+StreamPage*at:nullptr;b.size=size;b.block=uint32_t(n);b.firstPage=at;b.pageCount=pages;
    return true;
   }}
  return false;
 }
 // A frame slot's fence has passed: the copies it carried are over.
 void landStages(){for(auto&s:stages)if(s.state==Stage::Flying&&s.frame==frameIndex)s.state=Stage::Free;}
 void fillStages();
 void pumpStages(VkCommandBuffer cmd);
 void abandonStages(Finishing* job){for(auto&s:stages)if(s.job==job){if(s.fill.valid())s.fill.wait();s.job=nullptr;if(s.state!=Stage::Flying)s.state=Stage::Free;}}
 std::array<Buffer,FrameCount> overlayBuffers{};std::vector<std::uint8_t> overlayRows;std::vector<VkBufferImageCopy> overlayStrips;
 std::array<VkSemaphore,FrameCount> acquiredSems{};
 // Per-frame composite descriptor sets (each frame references the same shared
 // render target images, but we need separate sets so we can update them while
 // the other frame's set is still in use by the GPU).
 std::array<VkDescriptorSet,FrameCount> compositeSets{};
 // Dedicated fence + command buffer for bounded batches of cold atlases.
 // Flushes wait before staging reuse; warmed frames submit no upload work.
 VkCommandBuffer uploadCommand=VK_NULL_HANDLE;VkFence uploadFence=VK_NULL_HANDLE;
 static constexpr size_t UploadBatchLimit=16*1024*1024;
 struct PendingUpload {Image* image;std::vector<std::vector<uint8_t>> levels;std::vector<VkBufferImageCopy> copies;};
 std::vector<PendingUpload> pendingUploads;size_t pendingUploadBytes=0;Buffer atlasStaging;std::array<std::uint64_t,4> uploadStats{};
 VkDescriptorSetLayout setLayout=VK_NULL_HANDLE;VkDescriptorPool descriptors=VK_NULL_HANDLE;
 VkPipelineLayout pipelineLayout=VK_NULL_HANDLE;VkRenderPass renderPass=VK_NULL_HANDLE;VkPipeline opaque=VK_NULL_HANDLE,additive=VK_NULL_HANDLE,transparent=VK_NULL_HANDLE,liquid=VK_NULL_HANDLE,water=VK_NULL_HANDLE,depthOnly=VK_NULL_HANDLE,opaqueLaid=VK_NULL_HANDLE,opaquePool=VK_NULL_HANDLE,opaqueLaidPool=VK_NULL_HANDLE;
 std::array<VkPipeline,5> glassed{};   // opaque, laid, both with a pool, actors: the same five for a map with coloured glass in it
 bool glassOn()const{return glassTable&&glassTable->head[0];}
 VkPipeline forGlass(VkPipeline p)const{if(!glassOn())return p;const VkPipeline plain[]={opaque,opaqueLaid,opaquePool,opaqueLaidPool,actorOpaque};for(size_t i=0;i<glassed.size();++i)if(p==plain[i]&&glassed[i])return glassed[i];return p;}
 VkPipeline actorOpaque=VK_NULL_HANDLE,actorAdditive=VK_NULL_HANDLE,actorTransparent=VK_NULL_HANDLE;
 VkSampler wrap=VK_NULL_HANDLE,clamp=VK_NULL_HANDLE,sceneSampler=VK_NULL_HANDLE,pointSampler=VK_NULL_HANDLE;VkFramebuffer framebuffer=VK_NULL_HANDLE;
 Image target,sceneColor,depth,blackEmission;Buffer readback,dynamicUpload;
 // Soft particles: a frame that draws particle cards ends the scene pass once the room is drawn
 // (passOpaque, which keeps its attachments), copies the resolved target, whose alpha is the room's
 // planar depth, into softDepth, and draws the rest in passBlended (which loads them). The cards
 // fade where they meet what lies behind them (scene.frag).
 Image softDepth;VkRenderPass passOpaque=VK_NULL_HANDLE,passBlended=VK_NULL_HANDLE;
 bool softDepthLive()const{return hdrScene&&!vrMode;}
 // Material target (roughness, wetness, direct-light share) for the post pass.
 Image materialTarget,materialColor;
 // Auto exposure: 1x1 ping-pong targets written by the exposure stage.
 std::array<Image,2> exposureImages{};std::array<VkFramebuffer,2> exposureFrames{};std::array<VkImageLayout,2> exposureLayouts{VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_UNDEFINED};int exposureWrite=0;
 // Post pass (HDR, non-VR): reads scene RGB + planar depth in alpha, writes the
 // final linear image that both readback and the window composite consume.
 struct FullscreenStage{bool lampAccess=false;Image image;VkRenderPass pass=VK_NULL_HANDLE;VkFramebuffer framebuffer=VK_NULL_HANDLE;VkPipeline pipeline=VK_NULL_HANDLE,glassed=VK_NULL_HANDLE;VkPipelineLayout layout=VK_NULL_HANDLE;
  VkDescriptorSetLayout setLayout=VK_NULL_HANDLE;VkDescriptorPool pool=VK_NULL_HANDLE;std::array<VkDescriptorSet,FrameCount> sets{};uint32_t samplers=1;};
 // Occlusion stage: AO + one-bounce light. Compose stage: denoise, haze,
 // volumetric lamps, bloom, grade. Both read scene RGB + planar depth (alpha).
 FullscreenStage occlusionStage,shadowStage,composeStage,darkStage;VkExtent2D screenLightExtent{}; // occlusion and shadow stages' size
 // Bloom: six halvings of the scene, then five climbs back to half size.
 // One stage per pass, since a stage's descriptor set is rewritten per run.
 static constexpr int BloomLevels=6;
 std::array<FullscreenStage,BloomLevels> bloomDown;std::array<FullscreenStage,BloomLevels-1> bloomUp;
 std::array<VkExtent2D,BloomLevels> bloomExtents{};
 bool postAvailable=false,postEnabled=true,postDebugOcclusion=false;bool postRan=false;
 std::vector<std::uint32_t>* grab=nullptr;
 // Temporal AA: the stage renders into alternating history images; the one
 // written this frame is the final image. Layouts are tracked because present
 // moves the final image to shader-read for the composite.
 FullscreenStage taaStage,exposureStage;std::array<Image,2> taaImages{};std::array<VkFramebuffer,2> taaFrames{};std::array<VkImageLayout,2> taaLayouts{VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_UNDEFINED};
 bool tiltShift=true; // composite cinematic lens: DOF, vignette, CA, grain (window only)
 float lensDepthOfField=1,lensEffects=1; // player settings, 1 = the tuned look
 // Dark vision (DarkVision.h): what the composite, or a capture's own stage, is told; and the meter the exposure stage
 // left behind, copied out per frame slot and read once its fence is done.
 std::array<float,4> darkVision{};bool darkRan=false;std::array<Buffer,FrameCount> meterBuffers;std::array<bool,FrameCount> meterSent{};DarkMeter meter;
 void readMeter(int slot){if(!meterSent[size_t(slot)])return;meterSent[size_t(slot)]=false;const void* from=meterBuffers[size_t(slot)].mapped;float c[4]{};
  if(sceneFormat==VK_FORMAT_R16G16B16A16_SFLOAT){const auto* h=static_cast<const uint16_t*>(from);for(int i=0;i<4;++i){const int e=h[i]>>10&31;c[i]=e?std::ldexp(float(1024+(h[i]&1023)),e-25):std::ldexp(float(h[i]&1023),-24);}}
  else std::memcpy(c,from,sizeof c);
  if(std::isfinite(c[1])&&std::isfinite(c[3]))meter={c[1],c[3],true};}
 // The view as an eye has it: tangents off the way you face. A headset's two views are off-centre, each its own way, and
 // this undoes that, so the same grain falls on the same spot in both eyes and sits at infinity.
 std::array<float,16> darkParams()const{const auto& c=vrProjection;float ox=0,oy=0,sx=1.f/Projection::horizontal,sy=1.f/(Projection::horizontal*std::max(.01f,viewState[7]));
  if(vrMode){const float f[3]={c[3],c[7],c[11]};auto axis=[&](int row,float& offset,float& scale){const float r[3]={c[size_t(row)],c[size_t(row+4)],c[size_t(row+8)]};
    const float along=r[0]*f[0]+r[1]*f[1]+r[2]*f[2];float across=0;for(int i=0;i<3;++i)across+=(r[i]-along*f[i])*(r[i]-along*f[i]);across=std::sqrt(across);if(across>1e-3f){offset=-along/across;scale=1.f/across;}};
   axis(0,ox,sx);axis(1,oy,sy);}
  return {darkVision[0],darkVision[1],darkVision[2],darkVision[3],ox,oy,sx,sy,lookTune("darkBlur",.0034f),lookTune("darkHalf",.002f),lookTune("darkFloor",.004f),lookTune("darkGain",.021f),
   darkGateLow(),darkGateHigh(),darkPixelLow(),darkPixelHigh()};}
 int taaWrite=0;bool taaEnabled=true,taaRan=false,taaHistoryValid=false;uint32_t taaFrame=0;std::array<float,13> taaPrevCamera{};std::array<float,2> taaJitter{};
 void destroyTaaTargets(){for(int i=0;i<2;++i){if(taaFrames[size_t(i)])vkDestroyFramebuffer(device,taaFrames[size_t(i)],nullptr);taaFrames[size_t(i)]=VK_NULL_HANDLE;destroy(taaImages[size_t(i)]);taaLayouts[size_t(i)]=VK_IMAGE_LAYOUT_UNDEFINED;}taaHistoryValid=false;}
 Image& finalImage(){return darkRan?darkStage.image:taaRan?taaImages[size_t(taaWrite)]:postRan?composeStage.image:target;}
 // The history lives at the size of the SCREEN, not of the shrunken scene. Detail gathered over many frames needs
 // somewhere to be kept; at render size it was thrown away the moment it arrived.
 VkExtent2D taaSize{};
 VkExtent2D taaWanted(int w,int h)const{if(surface&&!vrMode&&swapExtent.width>uint32_t(w))return swapExtent;return {uint32_t(w),uint32_t(h)};}
 void makeTaaTargets(int w,int h){
  taaSize=taaWanted(w,h);
  if(postAvailable&&taaStage.pass)for(int i=0;i<2;++i){
   makeImage(taaImages[size_t(i)],int(taaSize.width),int(taaSize.height),1,sceneFormat,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
   VkFramebufferCreateInfo tfb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};tfb.renderPass=taaStage.pass;tfb.attachmentCount=1;tfb.pAttachments=&taaImages[size_t(i)].view;tfb.width=taaSize.width;tfb.height=taaSize.height;tfb.layers=1;check(vkCreateFramebuffer(device,&tfb,nullptr,&taaFrames[size_t(i)]),"Create temporal AA target");
  }
 }
 void destroyStageTarget(FullscreenStage& stage){if(stage.framebuffer)vkDestroyFramebuffer(device,stage.framebuffer,nullptr);stage.framebuffer=VK_NULL_HANDLE;destroy(stage.image);}
 void destroyStage(FullscreenStage& stage){destroyStageTarget(stage);if(stage.pipeline)vkDestroyPipeline(device,stage.pipeline,nullptr);if(stage.glassed)vkDestroyPipeline(device,stage.glassed,nullptr);if(stage.layout)vkDestroyPipelineLayout(device,stage.layout,nullptr);if(stage.setLayout)vkDestroyDescriptorSetLayout(device,stage.setLayout,nullptr);if(stage.pool)vkDestroyDescriptorPool(device,stage.pool,nullptr);if(stage.pass)vkDestroyRenderPass(device,stage.pass,nullptr);}
 struct Material {Image color,normal,emission,relief;VkDescriptorSet set=VK_NULL_HANDLE;bool additive=false,transparent=false,liquid=false,soft=false;bool solid=false;/* no hole in it anywhere: the depth pass may lay it */uint32_t sortKey=0,colorLevels=1;};
 std::unordered_map<uint64_t,Material> materials;
 std::unordered_set<uint64_t> missingMaterials;
 Material* findMaterial(uint64_t key){auto found=materials.find(key);if(found!=materials.end())return &found->second;
  if(missingMaterials.insert(key).second){std::ostringstream message;message<<"RawMetal: skipping missing Vulkan material "<<key<<'\n';OutputDebugStringA(message.str().c_str());std::ofstream("renderer-missing-materials.txt",std::ios::app)<<message.str();}return nullptr;
 }

 int presentScaleCached=0;
 const void* lastPixels=nullptr;uint64_t lastGeneration=0,lastMaterial=0;uint32_t lastSort=0;
 // Materials made so far plus places kept (prepare with reserveSlot); kept places hold until a clear.
 uint32_t sortCount=0;bool keptSlots=true;
 void clearMaterials(){
  finishing.clear();pendingCaches.clear();
  vkDeviceWaitIdle(device);
  for(auto&entry:materials){destroy(entry.second.color);destroy(entry.second.normal);destroy(entry.second.emission);destroy(entry.second.relief);}
  materials.clear();lastPixels=nullptr;lastGeneration=0;lastMaterial=0;lastSort=0;sortCount=0;keptSlots=false;
  for(auto&entry:staticCaches){destroy(entry.second.buffer);destroy(entry.second.shadowIndices);}staticCaches.clear();std::fill(lampDirty.begin(),lampDirty.end(),uint8_t(2));lampFace.clear();
  // Replayed actor batches carry material keys; stale keys would throw at draw.
  actorEmitCaches.clear();actorEmitHits=0;
  if(descriptors)vkResetDescriptorPool(device,descriptors,0);
 }
 struct Batch {uint64_t material;uint32_t start,count;bool clear=false,cache=false;int cacheSlot=-1;uint32_t sortKey=0;bool actor=false;uint32_t firstRange=0,endRange=0;bool loose=false;/* something in it dithers away (a crossfade, a corpse): the depth pass leaves it */bool front=false;/* a model, not the building (Models) */};
 // Opaque static triangles grouped by 4 m cell and material for lamp shadow maps.
 struct ShadowRun {uint64_t cell,material;uint32_t first,count;float lo[3],hi[3];};
 // Runs are sorted by cell key; a lamp visits only the cells its range touches.
 static uint64_t shadowCellKey(int x,int y,int z){auto c=[](int v){return uint64_t(std::clamp(v+32768,0,65535));};return (c(x)<<32)|(c(y)<<16)|c(z);}
 struct ShadowDraw {uint64_t material;uint32_t first,count;};
 // Issue runs as draws, merging neighbours that are contiguous in the index
 // buffer and share a material.
 // Shadow-map draws and indices issued (lamp faces and sun cascades), for drawStatistics().
 inline static std::uint64_t shadowDrawCount=0,shadowIndexCount=0;
 struct DrawMerger {VkCommandBuffer cmd;VkPipelineLayout layout;const std::unordered_map<uint64_t,Material>& materials;uint64_t bound=~0ull;uint64_t material=~0ull;uint32_t first=0,count=0;
  void add(const ShadowRun& run){if(count&&run.material==material&&run.first==first+count){count+=run.count;return;}flush();material=run.material;first=run.first;count=run.count;}
  void flush(){if(!count)return;if(material!=bound){auto found=materials.find(material);if(found==materials.end()){count=0;return;}vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&found->second.set,0,nullptr);bound=material;}vkCmdDrawIndexed(cmd,count,1,first,0,0);++shadowDrawCount;shadowIndexCount+=count;count=0;}
 };
 // Keep the full vertex stream for shadow maps and probe captures. Only the
 // eye pass needs ranges for visibility and instancing.
 CacheFrustum rangeFrustum;
 struct Range {
  uint32_t start=0,count=0,copies=1,step=0;
  std::array<float,6> bounds{1e30f,1e30f,1e30f,-1e30f,-1e30f,-1e30f};
 };
 bool moduleBoundary=false,modelFaces=false;
 std::vector<std::array<float,6>> solidWalls;
 bool behindWall(const std::array<float,6>& box,std::uint64_t candidates=~0ull)const{
  // A rectangle must cover the projection of the entire box. No point
  // sampling, no depth history and no rejection at portals or in stereo.
  if(vrProjection[44]!=0.f)return false; // Floor cutaways may hide an occluder.
  if(vrMode)return false;
  auto covers=[&](const auto& wall){
   const int a=wall[0]==wall[3]?0:wall[1]==wall[4]?1:2;
   const float d=wall[a]-viewState[a];
   if(d>0?box[a]<=wall[a]+.03f:box[a+3]>=wall[a]-.03f)return false;
   for(int side:{0,3}){
    const float t=d/(box[a+side]-viewState[a]);
    for(int b:{(a+1)%3,(a+2)%3}){
     const float e=viewState[b];
     if(e+(box[b]-e)*t<wall[b]+.02f||e+(box[b+3]-e)*t>wall[b+3]-.02f)return false;
    }
   }
   return true;
  };
  if(candidates==~0ull){
   for(const auto& wall:solidWalls)if(covers(wall))return true;
  }else for(;candidates;candidates&=candidates-1){
   const size_t index=std::countr_zero(candidates);
   if(index>=solidWalls.size())break;
   if(covers(solidWalls[index]))return true;
  }
  return false;
 }
 // Allocate captured geometry in fixed pages. Appending one triangle
 // must never copy an entire multi-megabyte chunk on a streaming frame.
 static constexpr size_t PageVertices=3*4096;
 struct StaticCache {std::vector<std::vector<Vertex>> pages;bool rigid=true;std::vector<Range> ranges;uint64_t key=0;Buffer buffer;std::vector<Vertex> vertices;std::vector<Batch> batches;Buffer shadowIndices;std::vector<ShadowRun> shadowRuns;std::array<float,6> bounds{};};
 // Is a static cache's bounding sphere wholly outside the view (the camera in viewState: eye, yaw and pitch cos/sin)? Not in
 // VR (the second eye replays the first eye's batches) and never when the bounds are unset. A margin keeps TAA's jitter and
 // the depth of field from ever clipping an edge.
 bool cacheOutsideView(const std::array<float,6>& b)const{
  if(vrMode||b[0]>b[3]||height<=0)return false;
  const float cx=(b[0]+b[3])*.5f-viewState[0],cy=(b[1]+b[4])*.5f-viewState[1],cz=(b[2]+b[5])*.5f-viewState[2];
  const float r=std::sqrt((b[3]-b[0])*(b[3]-b[0])+(b[4]-b[1])*(b[4]-b[1])+(b[5]-b[2])*(b[5]-b[2]))*.5f*1.05f+1.f;
  const float forward=cx*viewState[3]+cy*viewState[4],side=-cx*viewState[4]+cy*viewState[3];
  const float depth=forward*viewState[5]+cz*viewState[6],up=cz*viewState[5]-forward*viewState[6];
  const float hx=Projection::horizontal,hy=Projection::horizontal*float(width)/float(height);
  return depth+r<0||depth+side*hx+r*std::sqrt(1+hx*hx)<0||depth-side*hx+r*std::sqrt(1+hx*hx)<0||depth+up*hy+r*std::sqrt(1+hy*hy)<0||depth-up*hy+r*std::sqrt(1+hy*hy)<0;
 }
 // ── Per-pixel lamps ──────────────────────────────────────────────────────
 // Static lamps light the static world per pixel. Each lamp owns six faces of
 // a radial-depth shadow atlas, drawn from the static caches and reused until
 // geometry near it is rebuilt or the resident lamp set changes.
 static constexpr int MaxLamps=256,LampsPerCell=16,MaxLampCells=16384;static constexpr uint32_t ShadowSize=256;
 // eye/basis: the scene camera, rewritten every frame for the post stages.
 // scatter: the torch's tone when lit (rgb, it scatters in the shadow stage's
 // march) and w=1 when that stage carries the lamp shafts this frame.
 // ── Light probes (LightProbes.h) ─────────────────────────────────────────
 // Irradiance: up to eight maps' probe grids in one 3D atlas, each a 24-row band of six 24-wide
 // face blocks (+x, -x, +y, -y, +z, -z) by up to 48 layers. Reflection: up to 48 room probes, six
 // 96 px faces each with a mip chain for rough surfaces, captured by the scene pipeline itself.
 static constexpr int ProbeSlots=8,ProbeAtlasWidth=IrradianceVolume::Width*6,ProbeAtlasHeight=IrradianceVolume::Width*ProbeSlots,ProbeAtlasDepth=IrradianceVolume::Depth;
 static constexpr int MaxReflections=48;static constexpr uint32_t ReflectionSize=96,ReflectionLevels=7;
 // probeInfo: x volumes in use this frame, y reflection probes, z reflection mip levels. Each volume:
 // its world origin and height cell, then its atlas band and layer count. Each reflection probe: its
 // world position and atlas probe index, then its room box (lo, hi).
 static constexpr int ProbeCellsPerVolume=IrradianceVolume::Width*IrradianceVolume::Width;
 // The water near the eye (setWater; scene.frag waterAt): four rows of the frame's own, then four a basin, then two a dry room,
 // then two for each place the sea looks into one (SeaWindows.h).
 static constexpr int WaterRows=4+4*GpuRenderer::MaxBasins+2*GpuRenderer::MaxDry+2*GpuRenderer::MaxSeaWindows;std::array<float,WaterRows*4> waterRows{};
 // The patch of waves on it, copied in at the head of the frame that has a new one.
 Image waveImage;std::array<Buffer,FrameCount> waveUploads{};std::vector<std::int16_t> waveTexels;std::uint64_t waveSerial=0;bool wavesReady=false,wavesDue=false;
 struct LampHeader {float origin[4];int32_t size[4];int32_t flags[4];float eye[4];float basis[4];float sun[4];float sunColor[4];float cascades[48];float flashes[16];float flashTones[16];float scatter[4];float skyAmbient[4];float viewFade[4];float water[WaterRows*4];
  float probeInfo[4];float probeVolumes[ProbeSlots*8];float reflections[MaxReflections*12];
  // Each probe volume's 24 x 24 one-metre cells: the reflection probe (record + 1, 0 none) a point in the
  // cell reads, resolved here once per probe set so a pixel does one lookup (scene.frag probeAt).
  uint32_t probeCells[ProbeSlots*ProbeCellsPerVolume/4];};
 Image irradianceAtlas,reflectionAtlas,envBrdfImage,wetAtlas;std::array<Image,2> weatherMasks{};VkSampler probeSampler=VK_NULL_HANDLE,reflectionSampler=VK_NULL_HANDLE;bool reflectionsReady=false;
 struct ProbeSlot {int level=-1;uint64_t key=0,used=0,ground=0;float origin[3]{};float cellZ=1,away=1e9f;int layers=0,weather=0;float weatherSpan=0;};
 std::array<ProbeSlot,ProbeSlots> probeSlots{};std::vector<int> activeProbes;
 // bounces: 0 not captured, 1 captured with no reflections of its own (its metals black), 2 captured
 // again reading the first round (the room's metals and glazes reflect it).
 struct ReflectionSlot {uint64_t key=0,used=0;int level=-1;float probe[9]{},away=1e9f;bool captured=false;int bounces=0,face=0;};
 std::array<ReflectionSlot,MaxReflections> reflectionSlots{};std::vector<int> activeReflections;uint64_t probeFrame=1;
 // Probe grids and floor masks on their way to the card: they go in the frame that first draws with them. They used to be sent
 // on their own, one at a time, and each stood there until the card had finished everything else it was doing.
 struct ProbeCopy {VkImage image;VkDeviceSize at;uint32_t layer,layers;VkOffset3D offset;VkExtent3D extent;};
 std::vector<ProbeCopy> probeCopies;std::vector<std::uint8_t> probeBytes;std::array<Buffer,FrameCount> probeUploads{};
 std::uint8_t* probeRoom(size_t bytes,VkDeviceSize& at){at=(probeBytes.size()+15)&~size_t(15);probeBytes.resize(size_t(at)+bytes);return probeBytes.data()+at;}
 void sendProbeCopies(VkCommandBuffer cmd){
  if(probeCopies.empty())return;
  auto& from=probeUploads[frameIndex];if(from.size<probeBytes.size()){destroy(from);makeBuffer(from,probeBytes.size(),VK_BUFFER_USAGE_TRANSFER_SRC_BIT);}
  std::memcpy(from.mapped,probeBytes.data(),probeBytes.size());
  for(const auto& c:probeCopies){
   VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};b.oldLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=c.image;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,c.layer,c.layers};b.srcAccessMask=VK_ACCESS_SHADER_READ_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
   VkBufferImageCopy copy{};copy.bufferOffset=c.at;copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,c.layer,c.layers};copy.imageOffset=c.offset;copy.imageExtent=c.extent;
   vkCmdCopyBufferToImage(cmd,from.handle,c.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
   std::swap(b.oldLayout,b.newLayout);std::swap(b.srcAccessMask,b.dstAccessMask);
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,0,nullptr,0,nullptr,1,&b);
  }
  probeCopies.clear();probeBytes.clear();
 }
 // Capture targets: the scene pass at 96 x 96 (same formats and samples), its own view block.
 Image captureColor,captureTarget,captureDepth,captureMaterialColor,captureMaterial;VkFramebuffer captureFrame=VK_NULL_HANDLE;
 std::array<Buffer,FrameCount> captureBuffers{};std::array<VkDescriptorSet,FrameCount> captureSets{};uint64_t reflectionCaptures=0;
 // Sun cascades: three 2048x2048 D16 layers redrawn every frame from the
 // static caches (they follow the camera), sampled with hardware comparison.
 static constexpr uint32_t SunSize=2048;static constexpr int SunCascades=3;
 int skyStyle=0,storm=0;const GpuRenderer::LodTag* lodTag=nullptr;std::array<float,56> sunData{};float skyAmbient[4]{1,1,1,0};float viewFade[4]{};float skyExposure=1;Image sunAtlas;std::array<VkImageView,3> sunViews{};std::array<VkFramebuffer,3> sunFrames{};VkPipeline sunPipeline=VK_NULL_HANDLE;VkPipelineLayout sunLayout=VK_NULL_HANDLE;bool sunLayoutReady=false;
 void renderSunShadows(VkCommandBuffer cmd){
  if(!sunPipeline||!sunAtlas.handle)return;
  if(!sunLayoutReady){
   VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};b.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;b.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=sunAtlas.handle;b.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,uint32_t(SunCascades)};b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,0,nullptr,0,nullptr,1,&b);sunLayoutReady=true;
  }
  if(sunData[3]<=0||!pixelLighting)return;
  VkViewport viewport{0,0,float(SunSize),float(SunSize),0,1};VkRect2D scissor{{0,0},{SunSize,SunSize}};VkClearValue clear{};clear.depthStencil={1,0};
  for(int c=0;c<SunCascades;++c){
   if(c<3&&sunSkip[size_t(c)])continue;
   if(c<3){std::copy_n(sunData.begin()+8+c*16,16,sunDrawn.begin()+8+c*16);sunDrawnOnce[size_t(c)]=true;}
   const float* k=sunData.data()+8+c*16;float extentR=1.f/k[7],extentF=1.f/k[15];
   VkRenderPassBeginInfo begin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};begin.renderPass=shadowPass;begin.framebuffer=sunFrames[size_t(c)];begin.renderArea.extent={SunSize,SunSize};begin.clearValueCount=1;begin.pClearValues=&clear;
   vkCmdBeginRenderPass(cmd,&begin,VK_SUBPASS_CONTENTS_INLINE);vkCmdSetViewport(cmd,0,1,&viewport);vkCmdSetScissor(cmd,0,1,&scissor);
   vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,sunPipeline);vkCmdPushConstants(cmd,sunLayout,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,64,k);
   for(auto&entry:staticCaches){auto&cache=entry.second;if(!cache.buffer.handle||!cache.shadowIndices.handle)continue;
    VkDeviceSize offset=0;vkCmdBindVertexBuffers(cmd,0,1,&cache.buffer.handle,&offset);vkCmdBindIndexBuffer(cmd,cache.shadowIndices.handle,0,VK_INDEX_TYPE_UINT32);
    DrawMerger merger{cmd,sunLayout,materials};
    for(const auto&run:cache.shadowRuns){
     // Project the run's box onto the cascade axes; skip runs outside it.
     float lo[3]={1e30f,1e30f,1e30f},hi[3]={-1e30f,-1e30f,-1e30f};
     for(int corner=0;corner<8;++corner){float x=(corner&1?run.hi[0]:run.lo[0])-k[0],y=(corner&2?run.hi[1]:run.lo[1])-k[1],z=(corner&4?run.hi[2]:run.lo[2])-k[2];
      for(int axis=0;axis<3;++axis){const float* a=k+4+axis*4;float v=x*a[0]+y*a[1]+z*a[2];lo[axis]=std::min(lo[axis],v);hi[axis]=std::max(hi[axis],v);}}
     if(hi[0]<-extentR||lo[0]>extentR||hi[1]<-extentR||lo[1]>extentR||hi[2]<-extentF||lo[2]>extentF)continue;
     merger.add(run);
    }
    merger.flush();
   }
   vkCmdEndRenderPass(cmd);
  }
 }
 static constexpr size_t LampBufferBytes=sizeof(LampHeader)+size_t(MaxLamps)*2*16+size_t(MaxLampCells)*LampsPerCell*4;
 // Plant physbones after the lamp grid (scene.vert: lampGrid.plants): wind, then two vec4 a plant.
 static constexpr size_t PlantBytes=size_t(8+8*16384)*4,GlassAt=LampBufferBytes+PlantBytes,LampTotalBytes=GlassAt+sizeof(glasslight::Table);
 std::unique_ptr<glasslight::Table> glassTable;uint64_t glassKey=0,glassGeneration=0;std::array<uint64_t,FrameCount> glassUploaded{};
 int plantSlot=-1;std::vector<float> plantData;
 std::array<Buffer,FrameCount> lampBuffers{};std::array<uint64_t,FrameCount> lampUploaded{};
 std::vector<uint8_t> lampData;uint64_t lampGeneration=1,lampKey=0;bool pixelLighting=false;
 // Per-frame lamp power rewrites only the records' intensity; the key, grid and
 // shadow maps stay, and the upload is the 8 KB record block, not the grid.
 std::vector<float> lampPowers;uint64_t lampPowerGeneration=1;std::array<uint64_t,FrameCount> lampPowerUploaded{};
 // True darkness (0..1): exposure ceiling and grade lift follow it.
 // Transient lights (Game::weaponFlashes): four world xyz + strength, then their four linear tones + reach.
 float darkness=0;std::array<float,32> weaponFlashes{};
 // lampDirty: 0 current, 1 stale (geometry nearby rebuilt), 2 never drawn.
 // lampFace: how many of its six sides are done, when a frame ran out of room half way round one.
 std::vector<std::array<float,16>> lamps;std::vector<uint8_t> lampDirty,lampFace;std::vector<std::array<float,6>> shadowDirtyBounds;
 Image shadowAtlas;std::vector<VkImageView> shadowLayerViews;std::vector<VkFramebuffer> shadowFrames;int shadowCapacity=0;bool shadowLayoutReady=false,firstLampShadowFrame=true;
 // Lamps whose shadows move (LIGHT casts=1). Every frame, everything that moves and is near one goes into a buffer of its
 // own and those lamps' faces are drawn again, walls and all. A lamp nothing is standing near keeps the map it has.
 struct Caster {float p[4];};
 std::vector<uint8_t> lampCasts,castLast;std::vector<size_t> castList;std::vector<Caster> casters;std::array<Buffer,FrameCount> casterBuffers{};VkPipeline casterPipeline=VK_NULL_HANDLE;
 bool castingLamp(size_t i)const{return i<lampCasts.size()&&lampCasts[i]&&i<lamps.size()&&lamps[i][7]>0&&(i>=lampPowers.size()||lampPowers[i]>.01f);}
 // Before the batches are sorted, while a batch still says which triangles are its own. The gun in your hands comes after a
 // clear and stays out of it; so does anything see-through, which is mostly the old painted-on shadows.
 void collectCasters(){
  if(castList.empty()){casters.clear();return;}
  const auto reached=[&](const float* p){for(size_t i:castList){float d2=0;for(int k=0;k<3;++k)d2+=(p[k]-lamps[i][size_t(k)])*(p[k]-lamps[i][size_t(k)]);if(d2<lamps[i][3]*lamps[i][3])return true;}return false;};
  for(const auto& b:batches){if(b.clear)break;if(!b.actor)continue;const auto found=materials.find(b.material);if(found==materials.end()||found->second.transparent||found->second.additive)continue;
   for(uint32_t t=b.start;t<b.start+b.count&&t<actorVertices.size();++t){const auto& a=actorVertices[t];const size_t who=size_t(std::max(0.f,a.actor));if(who>=actorLights.size())continue;const auto& o=actorLights[who].originEye;
    Caster c[3];for(int k=0;k<3;++k)c[k]={{a.position[k][0]+o[0],a.position[k][1]+o[1],a.position[k][2],1.f}};if(reached(c[0].p))casters.insert(casters.end(),c,c+3);}}
  if(casters.empty())return;auto& buffer=casterBuffers[size_t(frameIndex)];const size_t bytes=casters.size()*sizeof(Caster);
  if(buffer.size<bytes){destroy(buffer);makeBuffer(buffer,bytes+bytes/2,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);}std::memcpy(buffer.mapped,casters.data(),bytes);}
 VkRenderPass shadowPass=VK_NULL_HANDLE;VkPipeline shadowPipeline=VK_NULL_HANDLE;VkPipelineLayout shadowLayout=VK_NULL_HANDLE;VkSampler shadowSampler=VK_NULL_HANDLE;
 std::uint64_t shadowFacesDrawn=0;
 // Light probe images: the irradiance atlas and the reflection atlas, cleared and left
 // shader-readable, their samplers, the capture targets and the capture view blocks.
 void createProbeResources(){
  auto image=[&](Image& out,VkImageType type,VkImageViewType viewType,VkExtent3D extent,uint32_t levels,uint32_t layers,VkFormat format,VkImageUsageFlags usage){
   VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};info.imageType=type;info.format=format;info.extent=extent;info.mipLevels=levels;info.arrayLayers=layers;info.samples=VK_SAMPLE_COUNT_1_BIT;info.tiling=VK_IMAGE_TILING_OPTIMAL;info.usage=usage;info.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
   if(viewType==VK_IMAGE_VIEW_TYPE_CUBE_ARRAY)info.flags=VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
   check(vkCreateImage(device,&info,nullptr,&out.handle),"Create light probe atlas");
   VkMemoryRequirements req;vkGetImageMemoryRequirements(device,out.handle,&req);VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};alloc.allocationSize=req.size;alloc.memoryTypeIndex=memoryType(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
   check(vkAllocateMemory(device,&alloc,nullptr,&out.memory),"Allocate light probe atlas");check(vkBindImageMemory(device,out.handle,out.memory,0),"Bind light probe atlas");
   VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};view.image=out.handle;view.viewType=viewType;view.format=format;view.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,levels,0,layers};check(vkCreateImageView(device,&view,nullptr,&out.view),"Create light probe view");
  };
  image(irradianceAtlas,VK_IMAGE_TYPE_3D,VK_IMAGE_VIEW_TYPE_3D,{uint32_t(ProbeAtlasWidth),uint32_t(ProbeAtlasHeight),uint32_t(ProbeAtlasDepth)},1,1,VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
  // Each probe slot's wetness mask (Wetness.h), a layer per slot: dry until its map's bake lands. Then wear and the packed wall growth heights.
  image(wetAtlas,VK_IMAGE_TYPE_2D,VK_IMAGE_VIEW_TYPE_2D_ARRAY,{uint32_t(WetnessMask::Size),uint32_t(WetnessMask::Size),1},1,uint32_t(ProbeSlots*GroundLayers),VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
  // The waves on the water (setWaves). A card that cannot filter the format gets flat water with a scrolling normal map, as before.
  VkFormatProperties waveFormat{};vkGetPhysicalDeviceFormatProperties(physical,VK_FORMAT_R16G16B16A16_SNORM,&waveFormat);wavesReady=(waveFormat.optimalTilingFeatures&VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)!=0;
  image(waveImage,VK_IMAGE_TYPE_2D,VK_IMAGE_VIEW_TYPE_2D,{uint32_t(WaterField::N),uint32_t(WaterField::N),1},1,1,wavesReady?VK_FORMAT_R16G16B16A16_SNORM:VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
  // Reflections are blitted out of the HDR scene target and filtered down their mips.
  VkFormatProperties properties{};vkGetPhysicalDeviceFormatProperties(physical,sceneFormat,&properties);
  constexpr VkFormatFeatureFlags blit=VK_FORMAT_FEATURE_BLIT_SRC_BIT|VK_FORMAT_FEATURE_BLIT_DST_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
  reflectionsReady=hdrScene&&!vrMode&&(properties.optimalTilingFeatures&blit)==blit;
  image(reflectionAtlas,VK_IMAGE_TYPE_2D,VK_IMAGE_VIEW_TYPE_CUBE_ARRAY,{ReflectionSize,ReflectionSize,1},ReflectionLevels,uint32_t(MaxReflections*6),hdrScene?sceneFormat:VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
  startUploadCommands();
  for(auto* target:{&irradianceAtlas,&reflectionAtlas,&wetAtlas,&waveImage}){const uint32_t levels=target==&reflectionAtlas?ReflectionLevels:1,layers=target==&reflectionAtlas?uint32_t(MaxReflections*6):target==&wetAtlas?uint32_t(ProbeSlots*GroundLayers):1;
   VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};b.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=target->handle;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,levels,0,layers};b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
   vkCmdPipelineBarrier(uploadCommand,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
   VkClearColorValue zero{{0.f,0.f,0.f,0.f}};vkCmdClearColorImage(uploadCommand,target->handle,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&zero,1,&b.subresourceRange);
   b.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;b.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
   vkCmdPipelineBarrier(uploadCommand,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,0,nullptr,0,nullptr,1,&b);}
  submitUploadCommands();
  VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};sampler.magFilter=sampler.minFilter=VK_FILTER_LINEAR;sampler.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;sampler.addressModeU=sampler.addressModeV=sampler.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;sampler.maxLod=0.f;
  check(vkCreateSampler(device,&sampler,nullptr,&probeSampler),"Create irradiance probe sampler");
  sampler.mipmapMode=VK_SAMPLER_MIPMAP_MODE_LINEAR;sampler.maxLod=float(ReflectionLevels);check(vkCreateSampler(device,&sampler,nullptr,&reflectionSampler),"Create reflection probe sampler");
  if(reflectionsReady){
   const bool msaa=sceneSamples!=VK_SAMPLE_COUNT_1_BIT;const int size=int(ReflectionSize);
   makeImage(captureMaterial,size,size,1,VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
   if(msaa)makeImage(captureMaterialColor,size,size,1,VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,VK_IMAGE_ASPECT_COLOR_BIT,sceneSamples);
   makeImage(captureTarget,size,size,1,sceneFormat,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
   if(msaa)makeImage(captureColor,size,size,1,sceneFormat,VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,VK_IMAGE_ASPECT_COLOR_BIT,sceneSamples);
   makeImage(captureDepth,size,size,1,VK_FORMAT_D32_SFLOAT,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,VK_IMAGE_ASPECT_DEPTH_BIT,sceneSamples);
   VkImageView views[5]={msaa?captureColor.view:captureTarget.view,msaa?captureTarget.view:captureDepth.view,msaa?captureDepth.view:captureMaterial.view,msaa?captureMaterialColor.view:VK_NULL_HANDLE,msaa?captureMaterial.view:VK_NULL_HANDLE};
   VkFramebufferCreateInfo frame{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};frame.renderPass=renderPass;frame.attachmentCount=msaa?5u:3u;frame.pAttachments=views;frame.width=frame.height=ReflectionSize;frame.layers=1;check(vkCreateFramebuffer(device,&frame,nullptr,&captureFrame),"Create reflection capture target");
  }
  std::array<VkDescriptorSetLayout,FrameCount> layouts;layouts.fill(projectionLayout);VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};allocate.descriptorPool=projectionPool;allocate.descriptorSetCount=uint32_t(FrameCount);allocate.pSetLayouts=layouts.data();
  check(vkAllocateDescriptorSets(device,&allocate,captureSets.data()),"Allocate reflection capture descriptors");
  VkDescriptorImageInfo images[2]={{probeSampler,irradianceAtlas.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{reflectionSampler,reflectionAtlas.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
  for(int i=0;i<FrameCount;++i){
   makeBuffer(captureBuffers[size_t(i)],sizeof(vrProjection),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
   VkDescriptorBufferInfo buffers[2]={{captureBuffers[size_t(i)].handle,0,sizeof(vrProjection)},{actorBuffers[size_t(i)].handle,0,VK_WHOLE_SIZE}};
   VkWriteDescriptorSet writes[2]{};for(int binding=0;binding<2;++binding){auto&write=writes[binding];write.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;write.dstSet=captureSets[size_t(i)];write.dstBinding=uint32_t(binding);write.descriptorCount=1;write.descriptorType=binding?VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;write.pBufferInfo=&buffers[binding];}
   vkUpdateDescriptorSets(device,2,writes,0,nullptr);
  }
  for(int which=0;which<2;++which)for(auto set:which?captureSets:projectionSets)for(uint32_t binding=5;binding<=6;++binding){
   VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};write.dstSet=set;write.dstBinding=binding;write.descriptorCount=1;write.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;write.pImageInfo=&images[binding-5];vkUpdateDescriptorSets(device,1,&write,0,nullptr);}
  // The split-sum environment BRDF (Materials.h), computed once: scale and bias of F0 by NoV and roughness.
  {const auto& table=envBrdfTable();std::vector<uint8_t> bytes(table.size()*2);auto* half=reinterpret_cast<uint16_t*>(bytes.data());
   for(size_t i=0;i<table.size();++i)half[i]=emissionHalf(table[i]);
   upload(envBrdfImage,EnvBrdfSize,EnvBrdfSize,VK_FORMAT_R16G16_SFLOAT,{std::move(bytes)},4);flushUploads();
   VkDescriptorImageInfo lut{clamp,envBrdfImage.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
   VkDescriptorImageInfo wetInfo{probeSampler,wetAtlas.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
   for(int which=0;which<2;++which)for(auto set:which?captureSets:projectionSets)for(uint32_t binding=8;binding<=9;++binding){
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};write.dstSet=set;write.dstBinding=binding;write.descriptorCount=1;write.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;write.pImageInfo=binding==8?&lut:&wetInfo;vkUpdateDescriptorSets(device,1,&write,0,nullptr);}}
  {const VkDescriptorImageInfo waves{probeSampler,waveImage.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
   for(int which=0;which<2;++which)for(auto set:which?captureSets:projectionSets){VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};write.dstSet=set;write.dstBinding=11;write.descriptorCount=1;write.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;write.pImageInfo=&waves;vkUpdateDescriptorSets(device,1,&write,0,nullptr);}}
  for(int i=0;i<2;++i){const auto t=SoftwareRenderer::loadTexture(3613+i);std::vector<std::vector<uint8_t>> mips(1);int w=t.width,h=t.height;
   for(auto p:t.pixels)for(int shift:{16,8,0,24})mips[0].push_back(uint8_t(p>>shift));
   while(w>1||h>1){const int nw=std::max(1,w/2),nh=std::max(1,h/2);const auto& from=mips.back();std::vector<uint8_t> to(size_t(nw)*nh*4);
    for(int y=0;y<nh;++y)for(int x=0;x<nw;++x)for(int c=0;c<4;++c){auto at=[&](int a,int b){return int(from[(size_t(std::min(b,h-1))*w+size_t(std::min(a,w-1)))*4+size_t(c)]);};
     to[(size_t(y)*nw+size_t(x))*4+size_t(c)]=uint8_t((at(2*x,2*y)+at(2*x+1,2*y)+at(2*x,2*y+1)+at(2*x+1,2*y+1)+2)/4);}
    mips.push_back(std::move(to));w=nw;h=nh;}
   upload(weatherMasks[size_t(i)],t.width,t.height,VK_FORMAT_R8G8B8A8_UNORM,std::move(mips),4);}
  flushUploads();
  const VkDescriptorImageInfo noise[2]={{wrap,weatherMasks[0].view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{wrap,weatherMasks[1].view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
  for(int which=0;which<2;++which)for(auto set:which?captureSets:projectionSets){VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};write.dstSet=set;write.dstBinding=10;write.descriptorCount=2;write.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;write.pImageInfo=noise;vkUpdateDescriptorSets(device,1,&write,0,nullptr);}
 }
 void destroyProbeResources(){
  if(captureFrame)vkDestroyFramebuffer(device,captureFrame,nullptr);captureFrame=VK_NULL_HANDLE;
  for(auto* i:{&weatherMasks[0],&weatherMasks[1],&irradianceAtlas,&reflectionAtlas,&envBrdfImage,&wetAtlas,&waveImage,&captureColor,&captureTarget,&captureDepth,&captureMaterialColor,&captureMaterial})destroy(*i);
  for(auto&b:captureBuffers)destroy(b);for(auto&b:waveUploads)destroy(b);for(auto&b:probeUploads)destroy(b);probeCopies.clear();probeBytes.clear();
  if(probeSampler)vkDestroySampler(device,probeSampler,nullptr);if(reflectionSampler)vkDestroySampler(device,reflectionSampler,nullptr);probeSampler=reflectionSampler=VK_NULL_HANDLE;
 }
 // One map's probe grid into its band of the irradiance atlas (half floats, six face blocks).
 void uploadIrradiance(int slot,const IrradianceVolume& v){
  constexpr int W=IrradianceVolume::Width;VkDeviceSize at=0;const int layers=std::clamp(v.nz,1,ProbeAtlasDepth);
  auto* out=reinterpret_cast<uint16_t*>(probeRoom(size_t(ProbeAtlasWidth)*W*size_t(layers)*8,at));
  for(int z=0;z<layers;++z)for(int y=0;y<W;++y)for(int face=0;face<6;++face)for(int x=0;x<W;++x){
   const float* source=v.data.data()+v.index(std::min(x,v.nx-1),std::min(y,v.ny-1),std::min(z,v.nz-1))*IrradianceVolume::Stride+face*4;
   uint16_t* target=out+((size_t(z)*W+size_t(y))*ProbeAtlasWidth+size_t(face*W+x))*4;
   for(int c=0;c<4;++c)target[c]=emissionHalf(std::clamp(source[c],0.f,60000.f));}
  probeCopies.push_back({irradianceAtlas.handle,at,0,1,{0,slot*W,0},{uint32_t(ProbeAtlasWidth),uint32_t(W),uint32_t(layers)}});
 }
 // One map's wetness mask (or its wear) into a layer of the wetness atlas.
 void uploadWetness(int slot,const std::vector<std::uint32_t>& texels,uint32_t layers=1){
  constexpr int N=WetnessMask::Size;const size_t bytes=size_t(N)*N*4*layers,have=std::min(bytes,texels.size()*4);VkDeviceSize at=0;
  auto* to=probeRoom(bytes,at);if(have)std::memcpy(to,texels.data(),have);std::memset(to+have,0,bytes-have);
  probeCopies.push_back({wetAtlas.handle,at,uint32_t(slot),layers,{0,0,0},{uint32_t(N),uint32_t(N),1}});
 }
 // Everything a floor remembers but where it is wet, or the part of it that moved: 1 wear, 2 climbing plants, 4 roots,
 // 8 and 16 what was painted on the floor and up the walls.
 void uploadGround(int slot,const GroundMasks& g,int what){
  if(what&1)uploadWetness(ProbeSlots+slot,g.wear);
  if(what&2)uploadWetness(2*ProbeSlots+slot*GrowthSlices,g.wallGrowth,GrowthSlices);
  if(what&4)uploadWetness((2+GrowthSlices)*ProbeSlots+slot,g.roots);
  // Only what somebody painted: the flags keep the shader off the rest of it.
  if(what&8&&g.weather.flags&1)uploadWetness((3+GrowthSlices)*ProbeSlots+slot,g.weather.floor);
  if(what&16&&g.weather.flags&2)uploadWetness((4+GrowthSlices)*ProbeSlots+slot*2*WeatherLevels,g.weather.walls,uint32_t(g.weather.flags&4?2*WeatherLevels:WeatherLevels));
 }
 struct LivePaint {int level=-1;bool moving=false;double at=0;GroundMasks shown,target;};
 std::array<LivePaint,ProbeSlots> paint{};bool livePaint=false;
 // This frame's probes for the shaders: the volumes in use and the captured reflection probes.
 float roomAlbedo=-1.f;
 static void writeLook(float* tail){
  // LookA: the screen reflections' strength (0 for an A/B), surface maps on (1) or off (0, an A/B), the mean albedo that turns the room's
  // ambient into what a lobe sees where no probe covers it, a shift of the probes' mip by roughness;
  // LookB: the screen march's roughest finish (only mirrors: water, chrome, glass), the lamps' highlight gain,
  // (LookB.w: emissive gain in probe captures) the fill's saturation, spare; LookC: the bounce's
  // ceiling, a debug switch (1: probe parallax off, 2: no screen march), a crystal's glow, the
  // image-based specular's strength (1; 0 for an A/B).
  static const float look[12]={lookTune("reflect",1.f),lookTune("surfaceMaps",1.f),lookTune("roomAlbedo",.3f),lookTune("probeLodShift",0.f),
   lookTune("ssrRough",.16f),lookTune("lampSpec",1.6f),lookTune("fillSat",.85f),lookTune("probeEmissive",6.f),
   lookFillCeiling(),lookTune("probeDebug",0.f),lookTune("crystalGlow",2.f),lookTune("ibl",1.f)};
  std::memcpy(tail,look,sizeof(look));if(!lookReflections())tail[0]=0.f;}
 std::uint64_t probeCellKey=0;std::uint32_t probeCellCache[ProbeSlots*ProbeCellsPerVolume/4]{};
 void writeProbeHeader(void* mapped){
  LampHeader h{};int volumes=0,reflections=0;
  // The table has one row fewer than there are slots (the look lives in the last). It used to be the last probe drawn that
  // went without, which now and then was the one for the room you were in. Let it be the farthest.
  std::sort(activeReflections.begin(),activeReflections.end(),[&](int a,int b){const auto&p=reflectionSlots[size_t(a)];const auto&q=reflectionSlots[size_t(b)];return p.away!=q.away?p.away<q.away:p.key<q.key;});
  for(int slot:activeProbes){if(volumes>=ProbeSlots)break;const auto&s=probeSlots[size_t(slot)];float* v=h.probeVolumes+volumes*8;
   v[0]=s.origin[0];v[1]=s.origin[1];v[2]=s.origin[2];v[3]=s.cellZ;v[4]=float(slot);v[5]=float(s.layers);v[6]=float(s.weather);v[7]=s.weatherSpan;++volumes;}
  for(int index:activeReflections){const auto&r=reflectionSlots[size_t(index)];if(!r.captured||reflections>=MaxReflections-1)continue;float* v=h.reflections+reflections*12;
   v[0]=r.probe[0];v[1]=r.probe[1];v[2]=r.probe[2];v[3]=float(index);for(int k=0;k<3;++k){v[4+k]=r.probe[3+k];v[8+k]=r.probe[6+k];}++reflections;}
  h.probeInfo[0]=float(volumes);h.probeInfo[1]=float(reflections);h.probeInfo[2]=float(ReflectionLevels);
  // The look's values for the shaders (LookTuning.h; RM_LOOK overrides them for a capture), in the
  // last reflection probe's record: scene.frag and post.frag read them as LookA, LookB and LookC.
  h.probeInfo[3]=lookTune("fill",1.f);
  writeLook(h.reflections+(MaxReflections-1)*12);
  if(roomAlbedo>=0.f)h.reflections[(MaxReflections-1)*12+2]=roomAlbedo;
  // The nearest probe per cell, by scene.frag's old per-pixel score at eye height over the cell; only
  // when the volumes or probes change.
  {std::uint64_t key=1469598103934665603ull;auto mix=[&](const float* v,size_t n){for(size_t i=0;i<n;++i){key^=std::bit_cast<std::uint32_t>(v[i]);key*=1099511628211ull;}};
   mix(h.probeVolumes,size_t(volumes)*8);mix(h.reflections,size_t(reflections)*12);key^=std::uint64_t(volumes)<<32|std::uint64_t(reflections);
   if(key!=probeCellKey){probeCellKey=key;std::fill(std::begin(probeCellCache),std::end(probeCellCache),0u);
    for(int v=0;v<volumes;++v){const float* o=h.probeVolumes+v*8;
     for(int y=0;y<IrradianceVolume::Width;++y)for(int x=0;x<IrradianceVolume::Width;++x){const float p[3]={o[0]+x+.5f,o[1]+y+.5f,o[2]+1.6f};int best=-1;float bestScore=1e30f;
      for(int r=0;r<reflections;++r){const float* c=h.reflections+r*12;float d2=0,out2=0;
       for(int k=0;k<3;++k){const float d=p[k]-c[k];d2+=d*d;const float o2=std::max({c[4+k]-p[k],p[k]-c[8+k],0.f});out2+=o2*o2;}
       const float score=d2*.05f+out2*4.f;if(score<bestScore){bestScore=score;best=r;}}
      const size_t u=size_t(v*ProbeCellsPerVolume+y*IrradianceVolume::Width+x);probeCellCache[u>>2]|=std::uint32_t(best+1)<<((u&3u)*8u);}}}
   std::memcpy(h.probeCells,probeCellCache,sizeof(h.probeCells));}
  std::memcpy(static_cast<uint8_t*>(mapped)+offsetof(LampHeader,probeInfo),h.probeInfo,sizeof(h.probeInfo)+sizeof(h.probeVolumes)+sizeof(h.reflections)+sizeof(h.probeCells));
 }
 // Capture the reflection probes not yet captured: each face is the scene pass at 90 degrees from
 // the probe, drawing its map's static cache with its lamps, shadows and probes, blitted into the
 // atlas and filtered down its mips. In the window a few go each frame; headless all at once.
 // A capture holds the room, never the moment: its clock slot (effects.z in the shaders) carries
 // CaptureClock, and the torch, the muzzle and the transient flashes stay out of it, so what a
 // probe shows does not depend on the frame it happened to be taken in.
 // Each probe is captured twice: first with no reflections (it cannot read probes not yet there, so
 // its metals come out black), then once every active probe has its first round, again reading them
 // (CaptureBounce: scene.frag may read the atlas), so a metal in a probe reflects the room as a metal
 // in the frame does. The order is fixed (the active list), so the result is the same every time.
 static constexpr float CaptureClock=-1.e6f,CaptureBounce=-2.e6f;
 void captureReflections(VkCommandBuffer cmd){
  if(!reflectionsReady||!captureFrame)return;
  int budget=surface||playPace?6:MaxReflections*6;bool prepared=false;   // sides, not rooms: two whole rooms at once was a hitch in every doorway
  int round=1;for(int index:activeReflections)if(reflectionSlots[size_t(index)].bounces==0){round=0;break;}
  for(int index:activeReflections){auto&slot=reflectionSlots[size_t(index)];if(slot.bounces!=round)continue;if(budget<=0)break;
   auto cache=staticCaches.find(slot.level);if(cache==staticCaches.end()||!cache->second.buffer.handle)continue;
   if(!prepared){
    auto view=vrProjection;view[16]=0.f;view[18]=view[19]=0.f;view[26]=1.f;view[27]=Projection::nearPlane;std::memcpy(captureBuffers[size_t(frameIndex)].mapped,view.data(),sizeof(view));
    VkDescriptorBufferInfo lampInfo{lampBuffers[size_t(frameIndex)].handle,0,LampTotalBytes};VkDescriptorImageInfo images[2]={{shadowSampler,shadowAtlas.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{shadowSampler,sunAtlas.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
    VkWriteDescriptorSet writes[3]{};for(auto&w:writes){w.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;w.dstSet=captureSets[size_t(frameIndex)];w.descriptorCount=1;}
    writes[0].dstBinding=2;writes[0].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;writes[0].pBufferInfo=&lampInfo;
    writes[1].dstBinding=3;writes[1].descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;writes[1].pImageInfo=&images[0];
    writes[2].dstBinding=4;writes[2].descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;writes[2].pImageInfo=&images[1];
    vkUpdateDescriptorSets(device,3,writes,0,nullptr);prepared=true;}
   // Real cube maps, so the card filters across the edges. Six loose squares drew a ruled line across every floor and
   // ceiling wherever two of them met, and the rougher the floor the plainer the line. The room's x,y,z is the cube's
   // x,-z,y (cubeDirection in scene.frag and post.frag); `layers` and the last two yaws are that, and nothing else.
   const uint32_t layers[6]={0,1,5,4,2,3};
   const float yaws[6]={0.f,3.14159265f,1.5707963f,-1.5707963f,-1.5707963f,-1.5707963f},pitches[6]={0.f,0.f,0.f,0.f,1.5707963f,-1.5707963f};
   for(;slot.face<6&&budget>0;++slot.face,--budget){const int face=slot.face;
    auto view=viewState;view[0]=slot.probe[0];view[1]=slot.probe[1];view[2]=slot.probe[2];view[3]=std::cos(yaws[face]);view[4]=std::sin(yaws[face]);view[5]=std::cos(pitches[face]);view[6]=std::sin(pitches[face]);view[7]=1.f;view[8]=0.f;view[9]=0.f;view[10]=round==0?CaptureClock:CaptureBounce;
    const uint32_t depthIndex=sceneSamples==VK_SAMPLE_COUNT_1_BIT?1u:2u;VkClearValue clear[5]{};clear[0].color=VkClearColorValue{{std::pow(12/255.f,2.2f),std::pow(16/255.f,2.2f),std::pow(18/255.f,2.2f),1000}};clear[depthIndex].depthStencil={1,0};clear[depthIndex+1].color=VkClearColorValue{{1.f,0.f,.5f,1.f}};
    VkRenderPassBeginInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};pass.renderPass=renderPass;pass.framebuffer=captureFrame;pass.renderArea.extent={ReflectionSize,ReflectionSize};pass.clearValueCount=depthIndex+2;pass.pClearValues=clear;
    vkCmdBeginRenderPass(cmd,&pass,VK_SUBPASS_CONTENTS_INLINE);
    VkViewport viewport{0,0,float(ReflectionSize),float(ReflectionSize),0,1};VkRect2D scissor{{0,0},{ReflectionSize,ReflectionSize}};vkCmdSetViewport(cmd,0,1,&viewport);vkCmdSetScissor(cmd,0,1,&scissor);
    vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipelineLayout,1,1,&captureSets[size_t(frameIndex)],0,nullptr);
    vkCmdPushConstants(cmd,pipelineLayout,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(view),view.data());
    // The map's architecture and its companion caches (Scene3D): pipes, the fixed ceiling lamps' fittings
    // with their glowing faces (a probe must see the lamps a floor reflects), the props and fixture parts.
    VkPipeline bound=VK_NULL_HANDLE;
    for(int round=0;round<2;++round)for(int companion:{0,1,2,3,40,42}){auto part=staticCaches.find(companion*WorldChunkCapacity+slot.level);if(part==staticCaches.end()||!part->second.buffer.handle)continue;
     VkDeviceSize offset=0;vkCmdBindVertexBuffers(cmd,0,1,&part->second.buffer.handle,&offset);int ahead=-1;
     for(auto&cached:part->second.batches){auto*material=findMaterial(cached.material);if(!material||material->transparent!=(round==1))continue;
      if(const int now=companion||cached.front;now!=ahead){ahead=now;viewport.maxDepth=now?ModelsAhead:1.f;vkCmdSetViewport(cmd,0,1,&viewport);}
      auto pipeline=material->transparent?(material->liquid?liquid:transparent):material->additive?additive:forGlass(opaque);if(pipeline!=bound){vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);bound=pipeline;}
      vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipelineLayout,0,1,&material->set,0,nullptr);vkCmdDraw(cmd,cached.count,1,cached.start,0);}}
    vkCmdEndRenderPass(cmd);
    // Into the atlas: the face, then each mip from the one above it.
    const uint32_t layer=uint32_t(index*6)+layers[face];
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=reflectionAtlas.handle;
    b.oldLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;b.srcAccessMask=VK_ACCESS_SHADER_READ_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,ReflectionLevels,layer,1};
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
    VkImageBlit region{};region.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};region.srcOffsets[1]={int32_t(ReflectionSize),int32_t(ReflectionSize),1};region.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,layer,1};region.dstOffsets[1]=region.srcOffsets[1];
    vkCmdBlitImage(cmd,captureTarget.handle,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,reflectionAtlas.handle,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&region,VK_FILTER_NEAREST);
    for(uint32_t level=1;level<ReflectionLevels;++level){
     b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,level-1,1,layer,1};b.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
     vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
     const int32_t from=int32_t(std::max(1u,ReflectionSize>>(level-1))),to=int32_t(std::max(1u,ReflectionSize>>level));
     VkImageBlit down{};down.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,level-1,layer,1};down.srcOffsets[1]={from,from,1};down.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,level,layer,1};down.dstOffsets[1]={to,to,1};
     vkCmdBlitImage(cmd,reflectionAtlas.handle,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,reflectionAtlas.handle,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&down,VK_FILTER_LINEAR);
    }
    VkImageMemoryBarrier back[2]{b,b};
    back[0].subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,ReflectionLevels-1,layer,1};back[0].oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;back[0].srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
    back[1].subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,ReflectionLevels-1,1,layer,1};back[1].oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;back[1].srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    for(auto&x:back){x.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;x.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;}
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,0,nullptr,0,nullptr,2,back);
   }
   if(slot.face<6)break;
   slot.face=0;slot.captured=true;++slot.bounces;++reflectionCaptures;
  }
 }
 void destroyShadowAtlas(){
  for(auto frame:shadowFrames)vkDestroyFramebuffer(device,frame,nullptr);shadowFrames.clear();
  for(auto view:shadowLayerViews)vkDestroyImageView(device,view,nullptr);shadowLayerViews.clear();
  destroy(shadowAtlas);shadowCapacity=0;
 }
 void createShadowAtlas(int capacity){
  vkDeviceWaitIdle(device);destroyShadowAtlas();
  uint32_t layers=uint32_t(capacity)*6;
  VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};info.imageType=VK_IMAGE_TYPE_2D;info.format=VK_FORMAT_D16_UNORM;info.extent={ShadowSize,ShadowSize,1};info.mipLevels=1;info.arrayLayers=layers;info.samples=VK_SAMPLE_COUNT_1_BIT;info.tiling=VK_IMAGE_TILING_OPTIMAL;info.usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;info.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
  check(vkCreateImage(device,&info,nullptr,&shadowAtlas.handle),"Create lamp shadow atlas");
  VkMemoryRequirements req;vkGetImageMemoryRequirements(device,shadowAtlas.handle,&req);VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};alloc.allocationSize=req.size;alloc.memoryTypeIndex=memoryType(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  check(vkAllocateMemory(device,&alloc,nullptr,&shadowAtlas.memory),"Allocate lamp shadow atlas");check(vkBindImageMemory(device,shadowAtlas.handle,shadowAtlas.memory,0),"Bind lamp shadow atlas");
  VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};view.image=shadowAtlas.handle;view.viewType=VK_IMAGE_VIEW_TYPE_2D_ARRAY;view.format=VK_FORMAT_D16_UNORM;view.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,layers};
  check(vkCreateImageView(device,&view,nullptr,&shadowAtlas.view),"Create lamp shadow view");
  for(uint32_t layer=0;layer<layers;++layer){
   view.viewType=VK_IMAGE_VIEW_TYPE_2D;view.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,layer,1};VkImageView face=VK_NULL_HANDLE;check(vkCreateImageView(device,&view,nullptr,&face),"Create lamp shadow face");shadowLayerViews.push_back(face);
   VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};fb.renderPass=shadowPass;fb.attachmentCount=1;fb.pAttachments=&face;fb.width=fb.height=ShadowSize;fb.layers=1;VkFramebuffer frame=VK_NULL_HANDLE;check(vkCreateFramebuffer(device,&fb,nullptr,&frame),"Create lamp shadow framebuffer");shadowFrames.push_back(frame);
  }
  shadowCapacity=capacity;shadowLayoutReady=false;std::fill(lampDirty.begin(),lampDirty.end(),uint8_t(2));lampFace.clear();
  VkDescriptorImageInfo image{shadowSampler,shadowAtlas.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  for(auto set:projectionSets){VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};write.dstSet=set;write.dstBinding=3;write.descriptorCount=1;write.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;write.pImageInfo=&image;vkUpdateDescriptorSets(device,1,&write,0,nullptr);}
 }
 static constexpr float ModelsAhead=1.f-2e-6f;   // under a millimetre at five metres, and still thirty steps of the depth buffer
 static constexpr uint32_t ShadowIndicesAFrame=1500000;
 void renderLampShadows(VkCommandBuffer cmd){
  if(!pixelLighting||!shadowPipeline||!shadowCapacity)return;
  if(!shadowLayoutReady){
   VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};b.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;b.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=shadowAtlas.handle;b.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,uint32_t(shadowCapacity)*6};b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,0,nullptr,0,nullptr,1,&b);shadowLayoutReady=true;
   // Faces not drawn yet read as "nothing blocks the lamp": clear the atlas to far.
   VkImageMemoryBarrier toClear=b;toClear.oldLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;toClear.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;toClear.srcAccessMask=VK_ACCESS_SHADER_READ_BIT;toClear.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&toClear);
   VkClearDepthStencilValue farDepth{1.f,0};VkImageSubresourceRange all{VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,uint32_t(shadowCapacity)*6};vkCmdClearDepthStencilImage(cmd,shadowAtlas.handle,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&farDepth,1,&all);
   VkImageMemoryBarrier toRead=b;toRead.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;toRead.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;toRead.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;toRead.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,0,nullptr,0,nullptr,1,&toRead);
  }
  // A rebuilt cache stales only the lamps whose range reaches it.
  for(const auto&bounds:shadowDirtyBounds)for(size_t i=0;i<lamps.size();++i){
   const auto&lamp=lamps[i];float d2=0;for(int k=0;k<3;++k){float c=std::clamp(lamp[size_t(k)],bounds[size_t(k)],bounds[size_t(k)+3])-lamp[size_t(k)];d2+=c*c;}
   if(d2<lamp[3]*lamp[3]){if(!lampDirty[i])lampDirty[i]=1;if(i<lampFace.size())lampFace[i]=0;}
  }
  shadowDirtyBounds.clear();
  // A streamed chunk can bring dozens of lamps at once; six faces each in
  // one frame spiked the lift fall past 50 ms. Draw the nearest dirty lamps
  // first, a bounded number per frame; undrawn faces read as unblocked.
  std::vector<std::pair<float,size_t>> queue;
  for(size_t i=0;i<std::min(lamps.size(),size_t(shadowCapacity));++i)if(lampDirty[i]&&lamps[i][7]>0){float dx=lamps[i][0]-viewState[0],dy=lamps[i][1]-viewState[1],dz=lamps[i][2]-viewState[2];queue.push_back({dx*dx+dy*dy+dz*dz,i});}
  // The casting ones first, whatever else is waiting: two at most, the nearest. One more frame after the last thing leaves.
  size_t live=0;castLast.resize(lamps.size(),0);
  {std::vector<std::pair<float,size_t>> moving;
   for(size_t i=0;i<std::min(lamps.size(),size_t(shadowCapacity));++i){const bool now=castingLamp(i)&&!casters.empty();if(!now&&!castLast[i])continue;
    float d2=0;for(int k=0;k<3;++k)d2+=(lamps[i][size_t(k)]-viewState[size_t(k)])*(lamps[i][size_t(k)]-viewState[size_t(k)]);moving.push_back({d2,i});}
   std::sort(moving.begin(),moving.end());if(moving.size()>2)moving.resize(2);
   for(const auto& q:moving){castLast[q.second]=castingLamp(q.second)&&!casters.empty();std::erase_if(queue,[&](const auto& o){return o.second==q.second;});}
   live=moving.size();queue.insert(queue.begin(),moving.begin(),moving.end());}
  if(queue.empty())return;
  // A fresh renderer draws its first lamp set in full. Atlas growth and material
  // resets during play must keep the same budget as any other shadow update.
  // During play: up to 6 lamps never drawn yet, else 3 stale ones (six faces each).
  const bool fresh=std::any_of(queue.begin(),queue.end(),[&](const auto&q){return lampDirty[q.second]==2;});
  if(fresh&&!firstLampShadowFrame)for(auto&q:queue)if(lampDirty[q.second]!=2)q.first+=1e7f;
  const bool unlimited=firstLampShadowFrame;const int budget=unlimited?int(queue.size()):fresh?6:3;
  firstLampShadowFrame=false;
  // Six lamps was the budget, and a lamp in a bare corridor and a lamp over forty pallets were both one lamp: 124 ms on
  // walking into the wrong room. Triangles are counted now too, and a lamp can be left half way round.
  lampFace.resize(lamps.size(),0);for(size_t q=live;q<queue.size();++q)if(lampFace[queue[q].second])queue[q].first-=2e7f;
  const size_t kept=live+std::min(queue.size()-live,size_t(budget));std::partial_sort(queue.begin()+std::ptrdiff_t(live),queue.begin()+std::ptrdiff_t(kept),queue.end());queue.resize(kept);
  uint32_t room=unlimited?~0u:ShadowIndicesAFrame;bool any=false;
  VkViewport viewport{0,0,float(ShadowSize),float(ShadowSize),0,1};VkRect2D scissor{{0,0},{ShadowSize,ShadowSize}};
  VkClearValue clear{};clear.depthStencil={1,0};
  for(const auto&entry:queue){size_t i=entry.second;const bool moves=size_t(&entry-queue.data())<live;if(!moves&&!room)break;
   const auto&lamp=lamps[i];float range2=lamp[3]*lamp[3];
   // Candidate runs: the 4 m cells the lamp's range touches, in each cache.
   struct Candidate {const StaticCache* cache;const ShadowRun* run;};std::vector<Candidate> candidates;std::vector<const Candidate*> seen;
   {int c0[3],c1[3];for(int k=0;k<3;++k){c0[k]=int(std::floor((lamp[size_t(k)]-lamp[3])/4.f));c1[k]=int(std::floor((lamp[size_t(k)]+lamp[3])/4.f));}
    for(auto&entry:staticCaches){auto&cache=entry.second;if(!cache.buffer.handle||!cache.shadowIndices.handle)continue;
     for(int x=c0[0];x<=c1[0];++x)for(int y=c0[1];y<=c1[1];++y)for(int z=c0[2];z<=c1[2];++z){uint64_t key=shadowCellKey(x,y,z);
      auto range=std::equal_range(cache.shadowRuns.begin(),cache.shadowRuns.end(),key,[](const auto&a,const auto&b){if constexpr(std::is_same_v<std::decay_t<decltype(a)>,ShadowRun>)return a.cell<b;else return a<b.cell;});
      for(auto it=range.first;it!=range.second;++it){float d2=0;for(int k=0;k<3;++k){float c=std::clamp(lamp[size_t(k)],it->lo[k],it->hi[k])-lamp[size_t(k)];d2+=c*c;}if(d2<range2)candidates.push_back({&cache,&*it});}
     }
    }
   }
   for(int face=moves?0:lampFace[i];face<6;++face){
    // What this side can see, and not what is merely not behind it: a quarter of the way round, not half.
    const int axis=face/2;const float sign=face%2?-1.f:1.f;seen.clear();uint32_t work=0;
    for(const auto&candidate:candidates){const auto&run=*candidate.run;const float ahead=(sign>0?run.hi[axis]-lamp[size_t(axis)]:lamp[size_t(axis)]-run.lo[axis]);if(ahead<.02f)continue;
     bool out=false;for(int k=0;k<3&&!out;++k)if(k!=axis)out=run.lo[k]-lamp[size_t(k)]>ahead+.01f||lamp[size_t(k)]-run.hi[k]>ahead+.01f;
     if(!out){seen.push_back(&candidate);work+=run.count;}}
    if(!moves){if(any&&work>room){room=0;break;}room-=std::min(room,work);any=true;lampFace[i]=uint8_t(face+1);}
    VkRenderPassBeginInfo begin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};begin.renderPass=shadowPass;begin.framebuffer=shadowFrames[i*6+size_t(face)];begin.renderArea.extent={ShadowSize,ShadowSize};begin.clearValueCount=1;begin.pClearValues=&clear;
    vkCmdBeginRenderPass(cmd,&begin,VK_SUBPASS_CONTENTS_INLINE);vkCmdSetViewport(cmd,0,1,&viewport);vkCmdSetScissor(cmd,0,1,&scissor);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,shadowPipeline);
    static constexpr float faces[6][8]={{1,0,0,0,0,0,1,0},{-1,0,0,0,0,0,1,0},{0,1,0,0,0,0,1,0},{0,-1,0,0,0,0,1,0},{0,0,1,0,0,1,0,0},{0,0,-1,0,0,1,0,0}};
    float push[20]={lamp[0],lamp[1],lamp[2],lamp[3]};push[12]=lamp[8];push[13]=lamp[9];push[14]=lamp[10];push[15]=lamp[11];push[16]=std::cos(lamp[12]);push[17]=std::sin(lamp[12]);std::memcpy(push+4,faces[face],sizeof(faces[face]));vkCmdPushConstants(cmd,shadowLayout,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(push),push);
    const StaticCache* boundCache=nullptr;DrawMerger merger{cmd,shadowLayout,materials};
    for(const auto*one:seen){const auto&candidate=*one;const auto&run=*candidate.run;
     if(candidate.cache!=boundCache){merger.flush();boundCache=candidate.cache;VkDeviceSize offset=0;vkCmdBindVertexBuffers(cmd,0,1,&boundCache->buffer.handle,&offset);vkCmdBindIndexBuffer(cmd,boundCache->shadowIndices.handle,0,VK_INDEX_TYPE_UINT32);}
     merger.add(run);
    }
    merger.flush();
    if(!casters.empty()&&castingLamp(i)&&!materials.empty()){VkDeviceSize offset=0;push[18]=1;vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,casterPipeline);
     vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,shadowLayout,0,1,&materials.begin()->second.set,0,nullptr);
     vkCmdPushConstants(cmd,shadowLayout,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(push),push);
     vkCmdBindVertexBuffers(cmd,0,1,&casterBuffers[size_t(frameIndex)].handle,&offset);vkCmdDraw(cmd,uint32_t(casters.size()),1,0,0);}
    vkCmdEndRenderPass(cmd);if(size_t(&entry-queue.data())>=live)++shadowFacesDrawn;   // (the ones that move are never finished: anybody waiting for that waits for ever)
   }
   if(moves||lampFace[i]>=6){lampDirty[i]=0;lampFace[i]=0;}
  }
 }
 // The last finish()'s scene pass, for drawStatistics() (GpuRenderer.h DrawStat).
 std::array<std::uint64_t,12> drawStats{};
 // The last headless finish(): CPU recording, the wait for the GPU, the readback's conversion (ms).
 std::array<double,3> finishMs{};
 std::unordered_map<int,StaticCache> staticCaches;std::unordered_map<int,StaticCache> pendingCaches;
 // A pending upload owns private, unpublished mapped buffers. Only the
 // render thread creates/destroys them. The worker just writes their bytes.
 struct Finishing {
  Impl* owner=nullptr;
  std::unique_ptr<StaticCache> cache;
  std::vector<uint32_t> indices;
  std::future<void> work;
  bool copying=false;
  // Through the staging slots: how far the vertices, then the indices, have been handed out and copied.
  bool staged=false;VkDeviceSize given=0,copied=0;
  VkDeviceSize vertexBytes()const{return cache->vertices.size()*sizeof(Vertex);}VkDeviceSize allBytes()const{return vertexBytes()+indices.size()*sizeof(uint32_t);}
  ~Finishing(){
   if(work.valid())work.wait();if(owner)owner->abandonStages(this);
   // A copy into them may be on the queue: a staged pair waits out its fence like any other geometry.
   if(owner&&cache&&staged){owner->retire(cache->buffer);owner->retire(cache->shadowIndices);}
   if(owner&&cache){owner->destroy(cache->buffer);owner->destroy(cache->shadowIndices);}
  }
 };
 std::unordered_map<int,std::unique_ptr<Finishing>> finishing;
 std::unordered_map<std::uint64_t,bool> castingMaterials(const StaticCache&cache);
 void uploadStaticCache(StaticCache&cache,const std::vector<uint32_t>&indices);
 static void sortStaticCache(StaticCache&cache,int slot,const std::unordered_map<std::uint64_t,bool>&casting,std::vector<uint32_t>&indices);
 void installFinished(int slot);
 int captureSlot=-1;bool capturing=false,renderingViewmodel=false;std::array<float,32> viewState{};std::uint64_t cacheHits=0;
 std::vector<Vertex> vertices;std::vector<Batch> batches;
 // VR: the first eye's batches before sorting, replayed for the second eye.
 std::vector<Batch> vrBatches;
 std::vector<ActorTriangle> actorVertices;
 std::array<Buffer,FrameCount> actorBuffers{};
 std::vector<ActorLighting> actorLights;
 std::uint64_t actorTriangles=0;
 struct ActorEmitBatch {uint64_t material;uint32_t sortKey,start,count;};
 struct ActorEmitCache {uint64_t identity=0;std::vector<ActorTriangle> triangles;std::vector<ActorEmitBatch> batches;};
 std::unordered_map<uint64_t,ActorEmitCache> actorEmitCaches;bool actorEmitCaching=true;std::uint64_t actorEmitHits=0;
 std::vector<Vertex> sortedVertices;std::vector<Batch> sortedBatches;
 int width=0,height=0;VkFormat sceneFormat=VK_FORMAT_B8G8R8A8_UNORM;VkSampleCountFlagBits sceneSamples=VK_SAMPLE_COUNT_1_BIT;bool hdrScene=false;std::string name;
 ~Impl(){
  finishing.clear();
  if(device){vkDeviceWaitIdle(device);if(settleFence){for(auto b:touched)vkDestroyBuffer(device,b,nullptr);vkDestroyFence(device,settleFence,nullptr);}if(timestamps)vkDestroyQueryPool(device,timestamps,nullptr);if(vrMode&&VrRuntime::active())VrRuntime::active()->shutdownGraphics();if(framebuffer)vkDestroyFramebuffer(device,framebuffer,nullptr);
   for(auto f:swapFrames)vkDestroyFramebuffer(device,f,nullptr);for(auto v:swapViews)vkDestroyImageView(device,v,nullptr);for(auto&i:vrOutputs){i.view=VK_NULL_HANDLE;destroy(i);}if(swapchain)vkDestroySwapchainKHR(device,swapchain,nullptr);
   for(auto f:mirrorFrames)vkDestroyFramebuffer(device,f,nullptr);for(auto v:mirrorViews)vkDestroyImageView(device,v,nullptr);if(mirrorPipeline)vkDestroyPipeline(device,mirrorPipeline,nullptr);if(mirrorPass)vkDestroyRenderPass(device,mirrorPass,nullptr);
   for(auto&b:projectionBuffers)destroy(b);for(auto&b:actorBuffers)destroy(b);if(projectionPool)vkDestroyDescriptorPool(device,projectionPool,nullptr);if(projectionLayout)vkDestroyDescriptorSetLayout(device,projectionLayout,nullptr);
   destroyStage(occlusionStage);destroyStage(shadowStage);destroyStage(composeStage);destroyStage(darkStage);for(auto&b:meterBuffers)destroy(b);destroyTaaTargets();destroyStage(taaStage);
   for(auto&stage:bloomDown)destroyStage(stage);for(auto&stage:bloomUp)destroyStage(stage);
   for(int i=0;i<2;++i){if(exposureFrames[size_t(i)])vkDestroyFramebuffer(device,exposureFrames[size_t(i)],nullptr);destroy(exposureImages[size_t(i)]);}destroyStage(exposureStage);destroy(materialTarget);destroy(materialColor);
   destroy(target);destroy(softDepth);destroy(sceneColor);destroy(depth);destroy(blackEmission);destroy(overlay);destroy(readback);destroy(dynamicUpload);destroy(atlasStaging);destroy(staging);
   for(int i=0;i<FrameCount;++i){destroy(vertexBuffers[i]);destroy(actorVertexBuffers[i]);destroy(overlayBuffers[i]);}
   for(auto&entry:staticCaches){destroy(entry.second.buffer);destroy(entry.second.shadowIndices);}
   destroyShadowAtlas();destroyProbeResources();for(auto&b:lampBuffers)destroy(b);for(auto&b:casterBuffers)destroy(b);
   for(auto frame:sunFrames)if(frame)vkDestroyFramebuffer(device,frame,nullptr);for(auto view:sunViews)if(view)vkDestroyImageView(device,view,nullptr);destroy(sunAtlas);
   if(sunPipeline)vkDestroyPipeline(device,sunPipeline,nullptr);if(sunLayout)vkDestroyPipelineLayout(device,sunLayout,nullptr);
   if(casterPipeline)vkDestroyPipeline(device,casterPipeline,nullptr);if(shadowPipeline)vkDestroyPipeline(device,shadowPipeline,nullptr);if(shadowLayout)vkDestroyPipelineLayout(device,shadowLayout,nullptr);if(shadowPass)vkDestroyRenderPass(device,shadowPass,nullptr);if(shadowSampler)vkDestroySampler(device,shadowSampler,nullptr);
   for(auto&slot:retiredBuffers)for(auto&buffer:slot)destroy(buffer);
   for(auto&entry:materials){destroy(entry.second.color);destroy(entry.second.normal);destroy(entry.second.emission);destroy(entry.second.relief);}
   for(auto p:glassed)if(p)vkDestroyPipeline(device,p,nullptr);if(transparent)vkDestroyPipeline(device,transparent,nullptr);if(liquid)vkDestroyPipeline(device,liquid,nullptr);if(water)vkDestroyPipeline(device,water,nullptr);if(opaque)vkDestroyPipeline(device,opaque,nullptr);if(depthOnly)vkDestroyPipeline(device,depthOnly,nullptr);if(opaqueLaid)vkDestroyPipeline(device,opaqueLaid,nullptr);if(opaquePool)vkDestroyPipeline(device,opaquePool,nullptr);if(opaqueLaidPool)vkDestroyPipeline(device,opaqueLaidPool,nullptr);if(additive)vkDestroyPipeline(device,additive,nullptr);
   if(actorTransparent)vkDestroyPipeline(device,actorTransparent,nullptr);if(actorOpaque)vkDestroyPipeline(device,actorOpaque,nullptr);if(actorAdditive)vkDestroyPipeline(device,actorAdditive,nullptr);
   if(compositePipeline)vkDestroyPipeline(device,compositePipeline,nullptr);if(compositePass)vkDestroyRenderPass(device,compositePass,nullptr);if(compositeLayout)vkDestroyPipelineLayout(device,compositeLayout,nullptr);if(compositeSetLayout)vkDestroyDescriptorSetLayout(device,compositeSetLayout,nullptr);if(compositeDescriptors)vkDestroyDescriptorPool(device,compositeDescriptors,nullptr);if(renderPass)vkDestroyRenderPass(device,renderPass,nullptr);if(passOpaque)vkDestroyRenderPass(device,passOpaque,nullptr);if(passBlended)vkDestroyRenderPass(device,passBlended,nullptr);if(pipelineLayout)vkDestroyPipelineLayout(device,pipelineLayout,nullptr);
   if(descriptors)vkDestroyDescriptorPool(device,descriptors,nullptr);if(setLayout)vkDestroyDescriptorSetLayout(device,setLayout,nullptr);
   if(wrap)vkDestroySampler(device,wrap,nullptr);if(clamp)vkDestroySampler(device,clamp,nullptr);if(sceneSampler)vkDestroySampler(device,sceneSampler,nullptr);if(pointSampler)vkDestroySampler(device,pointSampler,nullptr);
   for(auto sem:readySemaphores)vkDestroySemaphore(device,sem,nullptr);
   for(int i=0;i<FrameCount;++i){if(acquiredSems[i])vkDestroySemaphore(device,acquiredSems[i],nullptr);if(fences[i])vkDestroyFence(device,fences[i],nullptr);}
   if(uploadFence)vkDestroyFence(device,uploadFence,nullptr);
   for(auto&block:streamBlocks){if(block.base)vkUnmapMemory(device,block.memory);vkFreeMemory(device,block.memory,nullptr);}
   if(pool)vkDestroyCommandPool(device,pool,nullptr);vkDestroyDevice(device,nullptr);
  }if(surface&&instance)vkDestroySurfaceKHR(instance,surface,nullptr);if(instance)vkDestroyInstance(instance,nullptr);
 }
 void destroy(Buffer& b){
  if(b.memory&&b.mapped)vkUnmapMemory(device,b.memory);
  if(b.handle)vkDestroyBuffer(device,b.handle,nullptr);
  if(b.pageCount)std::fill_n(streamBlocks[b.block].used.begin()+b.firstPage,b.pageCount,(unsigned char)0);
  if(b.memory)vkFreeMemory(device,b.memory,nullptr);
  windowUsed-=b.window;b={};
 }
 // Retire geometry with this frame slot, never while the previous frame reads it.
 void retire(Buffer&b){if(b.handle){retiredBuffers[frameIndex].push_back(b);b={};}}
 void destroy(Image&i){if(i.view)vkDestroyImageView(device,i.view,nullptr);if(i.handle)vkDestroyImage(device,i.handle,nullptr);if(i.memory)vkFreeMemory(device,i.memory,nullptr);i={};}
 uint32_t memoryType(uint32_t bits,VkMemoryPropertyFlags flags,VkMemoryPropertyFlags preferred=0){VkPhysicalDeviceMemoryProperties props;vkGetPhysicalDeviceMemoryProperties(physical,&props);if(preferred)for(uint32_t i=0;i<props.memoryTypeCount;++i)if((bits&(1u<<i))&&(props.memoryTypes[i].propertyFlags&(flags|preferred))==(flags|preferred))return i;for(uint32_t i=0;i<props.memoryTypeCount;++i)if((bits&(1u<<i))&&(props.memoryTypes[i].propertyFlags&flags)==flags)return i;throw std::runtime_error("No compatible Vulkan memory type");}
 // Whose memory: its own, or a place in the blocks kept for geometry. The driver, asked for thirty kilobytes while it was
 // busy after a load, took a hundred and eighty milliseconds over it. In play nobody asks the driver for anything.
 enum class Room{Own,Written,Streamed};
 void makeBuffer(Buffer&b,VkDeviceSize size,VkBufferUsageFlags usage,Room room=Room::Own){
  VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};info.size=size;info.usage=usage;info.sharingMode=VK_SHARING_MODE_EXCLUSIVE;check(vkCreateBuffer(device,&info,nullptr,&b.handle),"Create buffer");
  VkMemoryRequirements req;vkGetBufferMemoryRequirements(device,b.handle,&req);
  if(room!=Room::Own&&bindStreamBuffer(b,req,size,room==Room::Written))return;
  VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};alloc.allocationSize=req.size;
  const VkMemoryPropertyFlags mapped=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
  const bool vertices=usage&VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
  if(windowHeap==~0u){windowHeap=0;VkPhysicalDeviceMemoryProperties props;vkGetPhysicalDeviceMemoryProperties(physical,&props);
   constexpr VkMemoryPropertyFlags seen=VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT|VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
   for(uint32_t i=0;i<props.memoryTypeCount;++i)if((props.memoryTypes[i].propertyFlags&seen)==seen){windowHeap=props.memoryTypes[i].heapIndex;const VkDeviceSize all=props.memoryHeaps[windowHeap].size;if(all<(1ull<<30))windowRoom=all/4*3;break;}}
  const bool onCard=vertices&&!deviceMappedFull&&(!windowRoom||windowUsed+req.size<=windowRoom);
  alloc.memoryTypeIndex=memoryType(req.memoryTypeBits,mapped,onCard?VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT:(usage&VK_BUFFER_USAGE_TRANSFER_DST_BIT)?VK_MEMORY_PROPERTY_HOST_CACHED_BIT:0); // CPU-read buffers want cached memory
  VkResult result=vkAllocateMemory(device,&alloc,nullptr,&b.memory);
  // Without Resizable BAR the CPU-visible VRAM heap is only 256 MB, and the
  // chunk caches outgrow it on large campaigns. Geometry then lives in
  // system memory the GPU reads over the bus: slower, but still the GPU path,
  // never the software fallback.
  if(result==VK_SUCCESS&&onCard&&windowRoom)windowUsed+=b.window=req.size;
  if(result==VK_ERROR_OUT_OF_DEVICE_MEMORY&&onCard){deviceMappedFull=true;alloc.memoryTypeIndex=memoryType(req.memoryTypeBits,mapped);result=vkAllocateMemory(device,&alloc,nullptr,&b.memory);}
  check(result,"Allocate mapped buffer");check(vkBindBufferMemory(device,b.handle,b.memory,0),"Bind buffer");check(vkMapMemory(device,b.memory,0,VK_WHOLE_SIZE,0,&b.mapped),"Map buffer");b.size=size;
 }
 void makeImage(Image&i,int w,int h,int levels,VkFormat format,VkImageUsageFlags usage,VkImageAspectFlags aspect,VkSampleCountFlagBits samples=VK_SAMPLE_COUNT_1_BIT){
  VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};info.imageType=VK_IMAGE_TYPE_2D;info.format=format;info.extent={uint32_t(w),uint32_t(h),1};info.mipLevels=levels;info.arrayLayers=1;info.samples=samples;info.tiling=VK_IMAGE_TILING_OPTIMAL;info.usage=usage;info.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
  check(vkCreateImage(device,&info,nullptr,&i.handle),"Create image");VkMemoryRequirements req;vkGetImageMemoryRequirements(device,i.handle,&req);VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};alloc.allocationSize=req.size;alloc.memoryTypeIndex=memoryType(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  check(vkAllocateMemory(device,&alloc,nullptr,&i.memory),"Allocate image");check(vkBindImageMemory(device,i.handle,i.memory,0),"Bind image");
  VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};view.image=i.handle;view.viewType=VK_IMAGE_VIEW_TYPE_2D;view.format=format;view.subresourceRange={aspect,0,uint32_t(levels),0,1};check(vkCreateImageView(device,&view,nullptr,&i.view),"Create image view");
 }
 // ── Per-frame command recording ─────────────────────────────────────────────
 void startCommands(){
  auto cmd=commands[frameIndex];
  check(vkResetCommandBuffer(cmd,0),"Reset command buffer");
  VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  info.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  check(vkBeginCommandBuffer(cmd,&info),"Begin commands");
  if(timestamps&&perf::enabled)vkCmdResetQueryPool(cmd,timestamps,uint32_t(frameIndex)*Stamps,Stamps);
  stamped[size_t(frameIndex)]=false;
 }
 // Submit current frame async — no wait. GPU runs in parallel with next frame's CPU work.
 void submitCommandsAsync(VkSemaphore waitSem=VK_NULL_HANDLE,VkSemaphore signalSem=VK_NULL_HANDLE){
  auto cmd=commands[frameIndex];auto f=fences[frameIndex];
  check(vkEndCommandBuffer(cmd),"End commands");
  check(vkResetFences(device,1,&f),"Reset fence");
  VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO};info.commandBufferCount=1;info.pCommandBuffers=&cmd;
  VkPipelineStageFlags waitStage=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  if(waitSem!=VK_NULL_HANDLE){info.waitSemaphoreCount=1;info.pWaitSemaphores=&waitSem;info.pWaitDstStageMask=&waitStage;}
  if(signalSem!=VK_NULL_HANDLE){info.signalSemaphoreCount=1;info.pSignalSemaphores=&signalSem;}
  check(vkQueueSubmit(queue,1,&info,f),"Submit graphics work");
  frameInFlight[frameIndex]=true;
 }
 // ── One-shot blocking upload (texture streaming only) ────────────────────
 void startUploadCommands(){
  check(vkResetCommandBuffer(uploadCommand,0),"Reset upload command buffer");
  VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  info.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  check(vkBeginCommandBuffer(uploadCommand,&info),"Begin upload commands");
 }
 void submitUploadCommands(){
  check(vkEndCommandBuffer(uploadCommand),"End upload commands");
  check(vkResetFences(device,1,&uploadFence),"Reset upload fence");
  VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO};info.commandBufferCount=1;info.pCommandBuffers=&uploadCommand;
  check(vkQueueSubmit(queue,1,&info,uploadFence),"Submit upload work");
  check(vkWaitForFences(device,1,&uploadFence,VK_TRUE,5000000000ull),"Wait for upload");
 }
 // ── Barrier helper — works on whichever command buffer is active ──────────
 void barrier(Image&i,VkImageLayout from,VkImageLayout to,VkAccessFlags source,VkAccessFlags dest,VkPipelineStageFlags sourceStage,VkPipelineStageFlags destStage,uint32_t levels=1,VkCommandBuffer cmd=VK_NULL_HANDLE){
  if(cmd==VK_NULL_HANDLE)cmd=commands[frameIndex];
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};b.srcAccessMask=source;b.dstAccessMask=dest;b.oldLayout=from;b.newLayout=to;b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=i.handle;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,levels,0,1};
  vkCmdPipelineBarrier(cmd,sourceStage,destStage,0,0,nullptr,0,nullptr,1,&b);
 }
 // Atlas payloads are owned until this synchronous flush completes. Material
 // entries stay stable across unordered_map rehashes, so their image pointers
 // remain valid while subsequent materials join the same transfer batch.
 void flushUploads(){
  if(pendingUploads.empty())return;
  if(atlasStaging.size<pendingUploadBytes){destroy(atlasStaging);makeBuffer(atlasStaging,std::max(size_t(65536),std::bit_ceil(pendingUploadBytes)),VK_BUFFER_USAGE_TRANSFER_SRC_BIT);++uploadStats[2];}
  for(const auto&upload:pendingUploads)for(size_t level=0;level<upload.levels.size();++level)std::memcpy(static_cast<char*>(atlasStaging.mapped)+upload.copies[level].bufferOffset,upload.levels[level].data(),upload.levels[level].size());
  startUploadCommands();
  std::vector<VkImageMemoryBarrier> transitions;transitions.reserve(pendingUploads.size());
  for(const auto&upload:pendingUploads){VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=upload.image->handle;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,uint32_t(upload.levels.size()),0,1};transitions.push_back(b);}
  vkCmdPipelineBarrier(uploadCommand,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,uint32_t(transitions.size()),transitions.data());
  for(const auto&upload:pendingUploads)vkCmdCopyBufferToImage(uploadCommand,atlasStaging.handle,upload.image->handle,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,uint32_t(upload.copies.size()),upload.copies.data());
  for(auto&b:transitions){b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;b.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;b.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;}
  vkCmdPipelineBarrier(uploadCommand,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,0,nullptr,0,nullptr,uint32_t(transitions.size()),transitions.data());
  submitUploadCommands();++uploadStats[1];pendingUploads.clear();pendingUploadBytes=0;
 }
 void upload(Image&i,int w,int h,VkFormat format,std::vector<std::vector<uint8_t>> levels,int pixelSize){
  if(w<1||h<1||levels.empty()||levels.size()>std::bit_width(unsigned(std::max(w,h))))throw std::runtime_error("Invalid atlas upload dimensions");
  size_t alignment=size_t(std::max(4,pixelSize));auto padded=[&](size_t offset){return (offset+alignment-1)&~(alignment-1);};
  auto extent=[&](size_t level){return VkExtent3D{uint32_t(std::max(1,w>>int(level))),uint32_t(std::max(1,h>>int(level))),1};};
  size_t end=pendingUploadBytes;for(size_t level=0;level<levels.size();++level){auto size=extent(level);if(levels[level].size()!=size_t(size.width)*size.height*pixelSize)throw std::runtime_error("Invalid atlas mip payload");end=padded(end)+levels[level].size();}
  if(!pendingUploads.empty()&&end>UploadBatchLimit)flushUploads();
  makeImage(i,w,h,int(levels.size()),format,VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);PendingUpload pending{&i,std::move(levels),{}};
  for(size_t level=0;level<pending.levels.size();++level){pendingUploadBytes=padded(pendingUploadBytes);VkBufferImageCopy copy{};copy.bufferOffset=pendingUploadBytes;copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,uint32_t(level),0,1};copy.imageExtent=extent(level);pending.copies.push_back(copy);pendingUploadBytes+=pending.levels[level].size();uploadStats[3]+=pending.levels[level].size();}
  pendingUploads.push_back(std::move(pending));++uploadStats[0];if(pendingUploadBytes>=UploadBatchLimit)flushUploads();
 }
 // A material's pixels as the GPU takes them (colour mips, normal moments, emission,
 // relief/surface map): pure work on the texture, so many are made at once on all cores.
 struct MaterialPayload {int w=1,h=1;std::vector<std::vector<uint8_t>> color,normal,emission,relief;bool packedRelief=false;};
 static MaterialPayload materialPayload(const SoftwareRenderer::Texture&t,int scale){
  auto bytes=[](const auto&values){std::vector<uint8_t> result(values.size()*sizeof(values[0]));std::memcpy(result.data(),values.data(),result.size());return result;};
  MaterialPayload p;p.w=std::max(1,t.width*scale);p.h=std::max(1,t.height*scale);
  auto color=upsamplePixels(t.pixels,t.width,t.height,scale);
  // sRGB formats decode before hardware bilinear/trilinear filtering. The
  // software reference keeps its original atlases and mip representation.
  if(t.additive){p.color.push_back(bytes(color));if(scale==1)for(const auto&level:t.mips)p.color.push_back(bytes(level));}
  else p.color=diffuseBytes(p.w,p.h,color);
  // Store raw first moments so hardware interpolation also preserves variance.
  // Generate this GPU chain from the original normals, leaving CPU source
  // levels unchanged and including odd last rows/columns at every reduction.
  if(!t.normalLevels.empty()){auto normals=upsampleNormals(t.normalLevels.front(),t.width,t.height,scale);p.normal=normalBytes(p.w,p.h,normals);}
  if(!t.emission.empty()){auto emission=upsamplePixels(t.emission,t.width,t.height,scale);p.emission=emissionBytes(emissionMips(p.w,p.h,emission));}
  if(!t.surfaceMap.empty()&&t.surfaceMap.size()==t.pixels.size()){
   // The surface map rides in the relief slot (r keeps the relief the parallax step reads).
   std::vector<uint32_t> packed(t.surfaceMap.size());const bool relief=t.relief.size()==packed.size();
   for(size_t i=0;i<packed.size();++i){const uint32_t s=t.surfaceMap[i];packed[i]=(relief?uint32_t(t.relief[i]):128u)|((s&255u)<<8)|(((s>>8)&255u)<<16)|(((s>>16)&255u)<<24);}
   p.relief=surfaceBytes(p.w,p.h,upsamplePixels(packed,t.width,t.height,scale));p.packedRelief=true;}
  else if(!t.relief.empty()){auto relief=upsampleRelief(t.relief,t.width,t.height,scale);p.relief={bytes(relief)};}
  return p;
 }
 int materialScale(){
  int scale=SoftwareRenderer::texturePresentScale();if(scale!=1&&scale!=2&&scale!=4)scale=1;
  if(presentScaleCached&&presentScaleCached!=scale)clearMaterials();
  presentScaleCached=scale;return scale;
 }
  // Plain constant colours share one image. Atlas keys use a lifetime token,
  // never an allocator address that can later belong to different maps.
  // Constant keys are odd and generation keys even, so the domains cannot alias.
  // Present scale lives in high bits so store-low/run-high retunes invalidate cleanly.
 static uint64_t materialKey(const SoftwareRenderer::Texture&t,int scale){
  uint64_t base=t.pixels.size()==1&&t.normalLevels.empty()&&t.emission.empty()&&t.relief.empty()&&!t.additive&&!t.transparent?(uint64_t(t.pixels[0])<<32)|0xffffffffu:t.generation.value<<1;
  return base^(uint64_t(unsigned(scale))<<56);
 }
 uint64_t material(const SoftwareRenderer::Texture&t){
  const int scale=materialScale();const uint64_t key=materialKey(t,scale);if(materials.find(key)!=materials.end())return key;
  return createMaterial(t,key,materialPayload(t,scale),sortSlot(t));
 }
 uint32_t sortSlot(const SoftwareRenderer::Texture&t){return t.sortSlot&&keptSlots?t.sortSlot:++sortCount;}
 // Many at once: payloads on every core a batch at a time (bounded memory), each made in
 // the order given, so the materials, their sort keys and uploads are as one by one.
 void prepareMaterials(const std::vector<const SoftwareRenderer::Texture*>& textures){
  std::vector<GpuRenderer::PrepareItem> items;items.reserve(textures.size());for(const auto*t:textures)items.push_back({t,nullptr});prepareMaterials(items);
 }
 void prepareMaterials(const std::vector<GpuRenderer::PrepareItem>& items){
  const int scale=materialScale();std::vector<const SoftwareRenderer::Texture*> todo;std::vector<uint64_t> keys;std::vector<uint32_t> slots;std::unordered_set<uint64_t> seen;
  for(const auto&item:items){
   if(!item.texture){if(item.reserveSlot)*item.reserveSlot=++sortCount;continue;}
   const auto key=materialKey(*item.texture,scale);if(materials.count(key)||!seen.insert(key).second)continue;
   todo.push_back(item.texture);keys.push_back(key);slots.push_back(sortSlot(*item.texture));}
  const unsigned threads=retro::bootHardware().workers();const size_t batch=size_t(threads)*2;
  for(size_t from=0;from<todo.size();from+=batch){const size_t to=std::min(todo.size(),from+batch);
   std::vector<MaterialPayload> payloads(to-from);std::atomic<size_t> next{from};std::exception_ptr failure;std::mutex failureLock;std::vector<std::thread> workers;
   for(unsigned i=0;i<std::min<size_t>(threads,to-from);++i)workers.emplace_back([&]{for(size_t k;(k=next++)<to;)try{payloads[k-from]=materialPayload(*todo[k],scale);}catch(...){std::lock_guard hold(failureLock);if(!failure)failure=std::current_exception();}});
   for(auto&worker:workers)worker.join();if(failure)std::rethrow_exception(failure);
   for(size_t k=from;k<to;++k)createMaterial(*todo[k],keys[k],std::move(payloads[k-from]),slots[k]);}
 }
 uint64_t createMaterial(const SoftwareRenderer::Texture&t,uint64_t key,MaterialPayload p,uint32_t slot){
  auto&mat=materials[key];mat.additive=t.additive;mat.transparent=t.transparent;mat.liquid=t.transparent&&t.liquid;mat.soft=(t.transparent||t.additive)&&t.soft;
  mat.solid=!t.transparent&&!t.additive&&std::all_of(t.pixels.begin(),t.pixels.end(),[](uint32_t c){return (c>>24)>=192u;});
  mat.sortKey=(mat.transparent?2u:mat.additive?1u:0u)<<24|(slot&0xffffffu);
  mat.colorLevels=uint32_t(p.color.size());
  upload(mat.color,p.w,p.h,t.additive?VK_FORMAT_B8G8R8A8_UNORM:VK_FORMAT_B8G8R8A8_SRGB,std::move(p.color),4);
  if(!p.normal.empty())upload(mat.normal,p.w,p.h,VK_FORMAT_R16G16B16A16_SNORM,std::move(p.normal),8);
  if(!p.emission.empty())upload(mat.emission,p.w,p.h,VK_FORMAT_R16G16B16A16_SFLOAT,std::move(p.emission),8);
  else if(!blackEmission.view)upload(blackEmission,1,1,VK_FORMAT_R16G16B16A16_SFLOAT,emissionBytes(emissionMips(1,1,{0xff000000u})),8);
  if(!p.relief.empty())upload(mat.relief,p.w,p.h,p.packedRelief?VK_FORMAT_R8G8B8A8_UNORM:VK_FORMAT_R8_UNORM,std::move(p.relief),p.packedRelief?4:1);
  VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};alloc.descriptorPool=descriptors;alloc.descriptorSetCount=1;alloc.pSetLayouts=&setLayout;check(vkAllocateDescriptorSets(device,&alloc,&mat.set),"Allocate material descriptors");
  VkDescriptorImageInfo images[]={{t.clampEdges?clamp:wrap,mat.color.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{wrap,mat.normal.view?mat.normal.view:mat.color.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{t.clampEdges?clamp:wrap,mat.emission.view?mat.emission.view:blackEmission.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{wrap,mat.relief.view?mat.relief.view:mat.color.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
  VkWriteDescriptorSet writes[4]{};for(uint32_t n=0;n<4;++n){writes[n].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;writes[n].dstSet=mat.set;writes[n].dstBinding=n;writes[n].descriptorCount=1;writes[n].descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;writes[n].pImageInfo=&images[n];}vkUpdateDescriptorSets(device,4,writes,0,nullptr);return key;
 }
 // The desktop spectator uses the existing right-eye HDR target and HUD.
 // This is one fullscreen GPU composite, with no third scene render or readback.
 void initMirror(){
  check(vkDeviceWaitIdle(device),"Wait for spectator resize");
  for(auto f:mirrorFrames)vkDestroyFramebuffer(device,f,nullptr);mirrorFrames.clear();for(auto v:mirrorViews)vkDestroyImageView(device,v,nullptr);mirrorViews.clear();for(auto sem:readySemaphores)vkDestroySemaphore(device,sem,nullptr);readySemaphores.clear();swapImages.clear();if(swapchain){vkDestroySwapchainKHR(device,swapchain,nullptr);swapchain=VK_NULL_HANDLE;}
  VkSurfaceCapabilitiesKHR caps{};check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical,surface,&caps),"Query spectator surface");uint32_t n=0;check(vkGetPhysicalDeviceSurfaceFormatsKHR(physical,surface,&n,nullptr),"Query spectator formats");std::vector<VkSurfaceFormatKHR> formats(n);check(vkGetPhysicalDeviceSurfaceFormatsKHR(physical,surface,&n,formats.data()),"Query spectator formats");auto chosen=formats.front();for(auto f:formats)if(f.format==VK_FORMAT_B8G8R8A8_UNORM){chosen=f;break;}
  RECT rect{};GetClientRect(hwnd,&rect);surfaceClientWidth=rect.right;surfaceClientHeight=rect.bottom;mirrorExtent=caps.currentExtent.width!=UINT32_MAX?caps.currentExtent:VkExtent2D{uint32_t(std::max<LONG>(1,rect.right)),uint32_t(std::max<LONG>(1,rect.bottom))};mirrorExtent.width=std::clamp(mirrorExtent.width,caps.minImageExtent.width,caps.maxImageExtent.width);mirrorExtent.height=std::clamp(mirrorExtent.height,caps.minImageExtent.height,caps.maxImageExtent.height);
  uint32_t imageCount=std::max(caps.minImageCount+1,2u);if(caps.maxImageCount)imageCount=std::min(imageCount,caps.maxImageCount);
  uint32_t count=0;vkGetPhysicalDeviceSurfacePresentModesKHR(physical,surface,&count,nullptr);std::vector<VkPresentModeKHR> modes(count);vkGetPhysicalDeviceSurfacePresentModesKHR(physical,surface,&count,modes.data());VkPresentModeKHR mode=VK_PRESENT_MODE_FIFO_KHR;for(auto value:modes)if(value==VK_PRESENT_MODE_MAILBOX_KHR)mode=value;
  VkSwapchainCreateInfoKHR sc{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};sc.surface=surface;sc.minImageCount=imageCount;sc.imageFormat=chosen.format;sc.imageColorSpace=chosen.colorSpace;sc.imageExtent=mirrorExtent;sc.imageArrayLayers=1;sc.imageUsage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;sc.imageSharingMode=VK_SHARING_MODE_EXCLUSIVE;sc.preTransform=caps.currentTransform;sc.compositeAlpha=(caps.supportedCompositeAlpha&VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)?VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR:VkCompositeAlphaFlagBitsKHR(1u<<std::countr_zero(caps.supportedCompositeAlpha));sc.presentMode=mode;sc.clipped=VK_TRUE;check(vkCreateSwapchainKHR(device,&sc,nullptr,&swapchain),"Create spectator swapchain");
  if(!mirrorPass){VkAttachmentDescription color{};color.format=chosen.format;color.samples=VK_SAMPLE_COUNT_1_BIT;color.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;color.storeOp=VK_ATTACHMENT_STORE_OP_STORE;color.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;color.finalLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;VkAttachmentReference ref{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};VkSubpassDescription sub{};sub.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;sub.colorAttachmentCount=1;sub.pColorAttachments=&ref;VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};rp.attachmentCount=1;rp.pAttachments=&color;rp.subpassCount=1;rp.pSubpasses=&sub;check(vkCreateRenderPass(device,&rp,nullptr,&mirrorPass),"Create spectator render pass");}
  check(vkGetSwapchainImagesKHR(device,swapchain,&n,nullptr),"Get spectator images");swapImages.resize(n);check(vkGetSwapchainImagesKHR(device,swapchain,&n,swapImages.data()),"Get spectator images");
  for(auto image:swapImages){VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};v.image=image;v.viewType=VK_IMAGE_VIEW_TYPE_2D;v.format=chosen.format;v.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};VkImageView view;check(vkCreateImageView(device,&v,nullptr,&view),"Create spectator view");mirrorViews.push_back(view);VkFramebufferCreateInfo f{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};f.renderPass=mirrorPass;f.attachmentCount=1;f.pAttachments=&mirrorViews.back();f.width=mirrorExtent.width;f.height=mirrorExtent.height;f.layers=1;VkFramebuffer frame;check(vkCreateFramebuffer(device,&f,nullptr,&frame),"Create spectator framebuffer");mirrorFrames.push_back(frame);VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};VkSemaphore ready;check(vkCreateSemaphore(device,&sem,nullptr,&ready),"Create spectator semaphore");readySemaphores.push_back(ready);}
 }
 void initPresentation(){
  DWORD_PTR allowed=0,system=0;
  yieldOnAcquire=!vrMode&&GetProcessAffinityMask(GetCurrentProcess(),&allowed,&system)&&allowed&&std::popcount(allowed)<=2;
  if(vrMode&&surface)initMirror();
  VkExtent2D extent{};if(vrMode){auto size=VrRuntime::active()->extent();extent={uint32_t(size.first),uint32_t(size.second)};swapExtent=extent;swapFormat=VK_FORMAT_R8G8B8A8_UNORM;for(auto&i:vrOutputs){makeImage(i,extent.width,extent.height,1,swapFormat,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);swapViews.push_back(i.view);}}else{
  VkSurfaceCapabilitiesKHR caps{};check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical,surface,&caps),"Query surface capabilities");uint32_t n=0;check(vkGetPhysicalDeviceSurfaceFormatsKHR(physical,surface,&n,nullptr),"Query surface formats");std::vector<VkSurfaceFormatKHR> formats(n);check(vkGetPhysicalDeviceSurfaceFormatsKHR(physical,surface,&n,formats.data()),"Query surface formats");
  VkSurfaceFormatKHR chosen=formats.front();for(auto f:formats)if(f.format==VK_FORMAT_B8G8R8A8_UNORM){chosen=f;break;}if(chosen.format!=VK_FORMAT_B8G8R8A8_UNORM&&chosen.format!=VK_FORMAT_R8G8B8A8_UNORM)throw std::runtime_error("Display has no supported 8-bit Vulkan surface format");swapFormat=chosen.format;
  RECT rect{};GetClientRect(hwnd,&rect);surfaceClientWidth=rect.right;surfaceClientHeight=rect.bottom;extent=caps.currentExtent.width!=UINT32_MAX?caps.currentExtent:VkExtent2D{uint32_t(std::max<LONG>(1,rect.right)),uint32_t(std::max<LONG>(1,rect.bottom))};extent.width=std::clamp(extent.width,caps.minImageExtent.width,caps.maxImageExtent.width);extent.height=std::clamp(extent.height,caps.minImageExtent.height,caps.maxImageExtent.height);swapExtent=extent;
  uint32_t imageCount=std::max(caps.minImageCount+1,2u);if(caps.maxImageCount&&imageCount>caps.maxImageCount)imageCount=caps.maxImageCount;
  uint32_t modeCount=0;vkGetPhysicalDeviceSurfacePresentModesKHR(physical,surface,&modeCount,nullptr);std::vector<VkPresentModeKHR> modes(modeCount);vkGetPhysicalDeviceSurfacePresentModesKHR(physical,surface,&modeCount,modes.data());
  // Preference order: IMMEDIATE (uncapped) → MAILBOX (low-latency vsync) → FIFO (vsync fallback).
  VkPresentModeKHR mode=VK_PRESENT_MODE_FIFO_KHR;
  // Mailbox renders uncapped without tearing; immediate tore visibly while
  // turning. FIFO (vsync) is the fallback.
  for(auto x:modes)if(x==VK_PRESENT_MODE_MAILBOX_KHR){mode=x;break;}
  VkSwapchainCreateInfoKHR sc{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};sc.surface=surface;sc.minImageCount=imageCount;sc.imageFormat=swapFormat;sc.imageColorSpace=chosen.colorSpace;sc.imageExtent=extent;sc.imageArrayLayers=1;sc.imageUsage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|(caps.supportedUsageFlags&VK_IMAGE_USAGE_TRANSFER_SRC_BIT);sc.imageSharingMode=VK_SHARING_MODE_EXCLUSIVE;sc.preTransform=caps.currentTransform;sc.compositeAlpha=(caps.supportedCompositeAlpha&VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)?VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR:VkCompositeAlphaFlagBitsKHR(1u<<std::countr_zero(caps.supportedCompositeAlpha));sc.presentMode=mode;sc.clipped=VK_TRUE;check(vkCreateSwapchainKHR(device,&sc,nullptr,&swapchain),"Create Win32 swapchain");
  check(vkGetSwapchainImagesKHR(device,swapchain,&n,nullptr),"Get swapchain images");swapImages.resize(n);check(vkGetSwapchainImagesKHR(device,swapchain,&n,swapImages.data()),"Get swapchain images");
  for(auto image:swapImages){VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};v.image=image;v.viewType=VK_IMAGE_VIEW_TYPE_2D;v.format=swapFormat;v.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};VkImageView view;check(vkCreateImageView(device,&v,nullptr,&view),"Create swapchain view");swapViews.push_back(view);}
  }
  VkAttachmentDescription color{};color.format=swapFormat;color.samples=VK_SAMPLE_COUNT_1_BIT;color.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;color.storeOp=VK_ATTACHMENT_STORE_OP_STORE;color.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;color.finalLayout=vrMode?VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;VkAttachmentReference ref{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};VkSubpassDescription sub{};sub.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;sub.colorAttachmentCount=1;sub.pColorAttachments=&ref;VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};rp.attachmentCount=1;rp.pAttachments=&color;rp.subpassCount=1;rp.pSubpasses=&sub;check(vkCreateRenderPass(device,&rp,nullptr,&compositePass),"Create presentation render pass");
  for(auto view:swapViews){VkFramebufferCreateInfo f{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};f.renderPass=compositePass;f.attachmentCount=1;f.pAttachments=&view;f.width=extent.width;f.height=extent.height;f.layers=1;VkFramebuffer frame;check(vkCreateFramebuffer(device,&f,nullptr,&frame),"Create presentation framebuffer");swapFrames.push_back(frame);}
  VkDescriptorSetLayoutBinding bindings[3]{};for(uint32_t i=0;i<3;++i){bindings[i].binding=i;bindings[i].descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;bindings[i].descriptorCount=1;bindings[i].stageFlags=VK_SHADER_STAGE_FRAGMENT_BIT;}VkDescriptorSetLayoutCreateInfo sl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};sl.bindingCount=3;sl.pBindings=bindings;check(vkCreateDescriptorSetLayout(device,&sl,nullptr,&compositeSetLayout),"Create composite descriptor layout");VkPushConstantRange push{VK_SHADER_STAGE_FRAGMENT_BIT,0,32*sizeof(float)};VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};pl.setLayoutCount=1;pl.pSetLayouts=&compositeSetLayout;pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&push;check(vkCreatePipelineLayout(device,&pl,nullptr,&compositeLayout),"Create composite pipeline layout");
  VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,uint32_t(3*FrameCount)};VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};dp.maxSets=uint32_t(FrameCount);dp.poolSizeCount=1;dp.pPoolSizes=&ps;check(vkCreateDescriptorPool(device,&dp,nullptr,&compositeDescriptors),"Create composite pool");
  std::array<VkDescriptorSetLayout,FrameCount> layouts;layouts.fill(compositeSetLayout);
  VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};da.descriptorPool=compositeDescriptors;da.descriptorSetCount=uint32_t(FrameCount);da.pSetLayouts=layouts.data();check(vkAllocateDescriptorSets(device,&da,compositeSets.data()),"Allocate composite descriptors");
  VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  for(int i=0;i<FrameCount;++i)check(vkCreateSemaphore(device,&sem,nullptr,&acquiredSems[i]),"Create acquire semaphore");
  for(size_t i=0;!vrMode&&i<swapImages.size();++i){VkSemaphore ready;check(vkCreateSemaphore(device,&sem,nullptr,&ready),"Create presentation semaphore");readySemaphores.push_back(ready);}
  VkShaderModule vert=VK_NULL_HANDLE,frag=VK_NULL_HANDLE;try{VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};sm.codeSize=sizeof(compositeVertexShader);sm.pCode=compositeVertexShader;check(vkCreateShaderModule(device,&sm,nullptr,&vert),"Create composite vertex shader");sm.codeSize=sizeof(compositeFragmentShader);sm.pCode=compositeFragmentShader;check(vkCreateShaderModule(device,&sm,nullptr,&frag),"Create composite fragment shader");VkPipelineShaderStageCreateInfo stages[2]{};stages[0]={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,nullptr,0,VK_SHADER_STAGE_VERTEX_BIT,vert,"main",nullptr};stages[1]={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,nullptr,0,VK_SHADER_STAGE_FRAGMENT_BIT,frag,"main",nullptr};VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};assembly.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};viewport.viewportCount=viewport.scissorCount=1;VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};raster.polygonMode=VK_POLYGON_MODE_FILL;raster.cullMode=VK_CULL_MODE_NONE;raster.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;raster.lineWidth=1;VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;VkPipelineColorBlendAttachmentState ba{};ba.colorWriteMask=0xf;VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};blend.attachmentCount=1;blend.pAttachments=&ba;VkDynamicState dyns[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};dyn.dynamicStateCount=2;dyn.pDynamicStates=dyns;VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};pi.stageCount=2;pi.pStages=stages;pi.pVertexInputState=&input;pi.pInputAssemblyState=&assembly;pi.pViewportState=&viewport;pi.pRasterizationState=&raster;pi.pMultisampleState=&ms;pi.pColorBlendState=&blend;pi.pDynamicState=&dyn;pi.layout=compositeLayout;pi.renderPass=compositePass;check(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&pi,nullptr,&compositePipeline),"Create composite pipeline");if(mirrorPass){pi.renderPass=mirrorPass;check(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&pi,nullptr,&mirrorPipeline),"Create spectator pipeline");}}catch(...){if(vert)vkDestroyShaderModule(device,vert,nullptr);if(frag)vkDestroyShaderModule(device,frag,nullptr);throw;}vkDestroyShaderModule(device,vert,nullptr);vkDestroyShaderModule(device,frag,nullptr);
 }
 void recreatePresentation(){
  vkDeviceWaitIdle(device);
  for(auto f:swapFrames)vkDestroyFramebuffer(device,f,nullptr);for(auto v:swapViews)vkDestroyImageView(device,v,nullptr);for(auto&i:vrOutputs){i.view=VK_NULL_HANDLE;destroy(i);}if(swapchain)vkDestroySwapchainKHR(device,swapchain,nullptr);
  for(auto sem:readySemaphores)vkDestroySemaphore(device,sem,nullptr);
  for(int i=0;i<FrameCount;++i){if(acquiredSems[i]){vkDestroySemaphore(device,acquiredSems[i],nullptr);acquiredSems[i]=VK_NULL_HANDLE;}}
  if(compositePipeline)vkDestroyPipeline(device,compositePipeline,nullptr);if(compositePass)vkDestroyRenderPass(device,compositePass,nullptr);if(compositeLayout)vkDestroyPipelineLayout(device,compositeLayout,nullptr);if(compositeSetLayout)vkDestroyDescriptorSetLayout(device,compositeSetLayout,nullptr);if(compositeDescriptors)vkDestroyDescriptorPool(device,compositeDescriptors,nullptr);
  swapFrames.clear();swapViews.clear();swapImages.clear();readySemaphores.clear();swapchain=VK_NULL_HANDLE;
  compositeSets={};compositePipeline=VK_NULL_HANDLE;compositePass=VK_NULL_HANDLE;compositeLayout=VK_NULL_HANDLE;compositeSetLayout=VK_NULL_HANDLE;compositeDescriptors=VK_NULL_HANDLE;
  initPresentation();
 }
};
GpuRenderer::GpuRenderer(void* nativeWindow):m(std::make_unique<Impl>()){
 HWND window=static_cast<HWND>(nativeWindow);m->hwnd=window;
 VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};app.pApplicationName="RawMetal";app.apiVersion=VK_API_VERSION_1_0;
 m->vrMode=VrRuntime::active()!=nullptr;std::vector<std::string> extensionNames;if(window){extensionNames={VK_KHR_SURFACE_EXTENSION_NAME,VK_KHR_WIN32_SURFACE_EXTENSION_NAME};}if(m->vrMode){std::istringstream stream(VrRuntime::active()->instanceExtensions().c_str());for(std::string name;stream>>name;)if(std::find(extensionNames.begin(),extensionNames.end(),name)==extensionNames.end())extensionNames.push_back(name);}std::vector<const char*> extensions;for(auto&name:extensionNames)extensions.push_back(name.c_str());VkInstanceCreateInfo instance{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};instance.pApplicationInfo=&app;instance.enabledExtensionCount=uint32_t(extensions.size());instance.ppEnabledExtensionNames=extensions.data();check(vkCreateInstance(&instance,nullptr,&m->instance),"Create Vulkan instance");
 if(window){VkWin32SurfaceCreateInfoKHR info{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};info.hwnd=window;info.hinstance=GetModuleHandleW(nullptr);check(vkCreateWin32SurfaceKHR(m->instance,&info,nullptr,&m->surface),"Create Win32 Vulkan surface");}
 uint32_t count=0;check(vkEnumeratePhysicalDevices(m->instance,&count,nullptr),"Enumerate Vulkan adapters");std::vector<VkPhysicalDevice> adapters(count);check(vkEnumeratePhysicalDevices(m->instance,&count,adapters.data()),"Enumerate Vulkan adapters");int score=-1;
 auto vrDevice=m->vrMode?VrRuntime::active()->outputDevice(m->instance):VK_NULL_HANDLE;
 if(m->vrMode&&!vrDevice)throw std::runtime_error("SteamVR did not select a Vulkan adapter");
 // RM_GPU=N keeps only the Nth hardware adapter (test lanes spread across the machine's cards); unset, the best one.
 const char* pick=std::getenv("RM_GPU");int wanted=pick&&*pick?std::atoi(pick):-1,seen=-1;
 for(auto adapter:adapters){if(m->vrMode&&adapter!=vrDevice)continue;VkPhysicalDeviceProperties props;vkGetPhysicalDeviceProperties(adapter,&props);if(props.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU)continue;
  if(wanted>=0&&!m->vrMode&&++seen!=wanted)continue;
  uint32_t families=0;vkGetPhysicalDeviceQueueFamilyProperties(adapter,&families,nullptr);std::vector<VkQueueFamilyProperties> queues(families);vkGetPhysicalDeviceQueueFamilyProperties(adapter,&families,queues.data());
  for(uint32_t i=0;i<families;++i)if(queues[i].queueFlags&VK_QUEUE_GRAPHICS_BIT){VkBool32 present=true;if(m->surface)check(vkGetPhysicalDeviceSurfaceSupportKHR(adapter,i,m->surface,&present),"Check Vulkan presentation support");if(!present)continue;int candidate=props.deviceType==VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU?2:1;if(candidate>score){score=candidate;m->physical=adapter;m->family=i;m->name=props.deviceName;}break;}
 }
 if(!m->physical)throw std::runtime_error("No Vulkan hardware graphics adapter available");
 // Keep scene radiance linear and high range until the display composite.
 for(VkFormat format:{VK_FORMAT_R16G16B16A16_SFLOAT,VK_FORMAT_R32G32B32A32_SFLOAT}){
  VkFormatProperties properties{};vkGetPhysicalDeviceFormatProperties(m->physical,format,&properties);
  constexpr VkFormatFeatureFlags required=VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT|VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
  if((properties.optimalTilingFeatures&required)==required){m->sceneFormat=format;m->hdrScene=true;break;}
 }
  VkPhysicalDeviceProperties properties{};vkGetPhysicalDeviceProperties(m->physical,&properties);VkFormatProperties colorProperties{},depthProperties{};vkGetPhysicalDeviceFormatProperties(m->physical,m->sceneFormat,&colorProperties);vkGetPhysicalDeviceFormatProperties(m->physical,VK_FORMAT_D32_SFLOAT,&depthProperties);VkSampleCountFlags sampleCounts=properties.limits.framebufferColorSampleCounts&properties.limits.framebufferDepthSampleCounts;colorProperties.optimalTilingFeatures&=VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT;depthProperties.optimalTilingFeatures&=VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT;if(colorProperties.optimalTilingFeatures&&depthProperties.optimalTilingFeatures){VkImageFormatProperties cp{},dp{};if(vkGetPhysicalDeviceImageFormatProperties(m->physical,m->sceneFormat,VK_IMAGE_TYPE_2D,VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT,0,&cp)==VK_SUCCESS&&vkGetPhysicalDeviceImageFormatProperties(m->physical,VK_FORMAT_D32_SFLOAT,VK_IMAGE_TYPE_2D,VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT,0,&dp)==VK_SUCCESS)sampleCounts&=cp.sampleCounts&dp.sampleCounts;else sampleCounts=VK_SAMPLE_COUNT_1_BIT;}else sampleCounts=VK_SAMPLE_COUNT_1_BIT;
  const char* most=std::getenv("RM_MSAA");const int mostSamples=most?std::atoi(most):4;   // for timing it against itself
  for(auto candidate:{VK_SAMPLE_COUNT_4_BIT,VK_SAMPLE_COUNT_2_BIT})if(sampleCounts&candidate&&int(candidate)<=mostSamples&&!(m->vrMode&&candidate==VK_SAMPLE_COUNT_4_BIT)){m->sceneSamples=candidate;break;} // VR renders two large eyes: 2x
  m->name+=m->hdrScene?" / linear HDR":" / LDR";
  if(m->sceneSamples!=VK_SAMPLE_COUNT_1_BIT)m->name+=" / "+std::to_string(int(m->sceneSamples))+"x MSAA";
  VkPhysicalDeviceFeatures supported{};vkGetPhysicalDeviceFeatures(m->physical,&supported);VkPhysicalDeviceFeatures enabled{};enabled.samplerAnisotropy=supported.samplerAnisotropy;
  // The reflection probes are an array of cubes. Every desktop card since 2008 has them.
  if(!supported.imageCubeArray)throw std::runtime_error("This graphics card has no cube map arrays");enabled.imageCubeArray=VK_TRUE;
 VkPhysicalDeviceProperties deviceProperties{};vkGetPhysicalDeviceProperties(m->physical,&deviceProperties);
 float priority=1;VkDeviceQueueCreateInfo queue{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};queue.queueFamilyIndex=m->family;queue.queueCount=1;queue.pQueuePriorities=&priority;std::vector<std::string> deviceNames;if(m->surface)deviceNames.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);if(m->vrMode){std::istringstream stream(VrRuntime::active()->deviceExtensions(m->physical).c_str());for(std::string name;stream>>name;)deviceNames.push_back(name);}std::vector<const char*> deviceExtensions;for(auto&name:deviceNames)deviceExtensions.push_back(name.c_str());VkDeviceCreateInfo device{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};device.queueCreateInfoCount=1;device.pQueueCreateInfos=&queue;device.pEnabledFeatures=&enabled;device.enabledExtensionCount=uint32_t(deviceExtensions.size());device.ppEnabledExtensionNames=deviceExtensions.data();check(vkCreateDevice(m->physical,&device,nullptr,&m->device),"Create Vulkan device");vkGetDeviceQueue(m->device,m->family,0,&m->queue);
 if(deviceProperties.deviceType==VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)m->reserveStreamMemory();
 VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};pool.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;pool.queueFamilyIndex=m->family;check(vkCreateCommandPool(m->device,&pool,nullptr,&m->pool),"Create graphics command pool");
 // Allocate all per-frame command buffers plus the dedicated upload buffer in one call.
 VkCommandBufferAllocateInfo cmdAlloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};cmdAlloc.commandPool=m->pool;cmdAlloc.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
 cmdAlloc.commandBufferCount=uint32_t(Impl::FrameCount);check(vkAllocateCommandBuffers(m->device,&cmdAlloc,m->commands.data()),"Allocate frame command buffers");
 cmdAlloc.commandBufferCount=1;check(vkAllocateCommandBuffers(m->device,&cmdAlloc,&m->uploadCommand),"Allocate upload command buffer");
 if(deviceProperties.limits.timestampComputeAndGraphics){VkQueryPoolCreateInfo query{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};query.queryType=VK_QUERY_TYPE_TIMESTAMP;query.queryCount=uint32_t(Impl::FrameCount)*Impl::Stamps;
  if(vkCreateQueryPool(m->device,&query,nullptr,&m->timestamps)==VK_SUCCESS)m->timestampPeriod=deviceProperties.limits.timestampPeriod;}
 VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
 for(int i=0;i<Impl::FrameCount;++i)check(vkCreateFence(m->device,&fenceInfo,nullptr,&m->fences[i]),"Create frame fence");
 check(vkCreateFence(m->device,&fenceInfo,nullptr,&m->uploadFence),"Create upload fence");
 m->settleStreams();
 VkDescriptorSetLayoutBinding bindings[4]{};for(uint32_t i=0;i<4;++i){bindings[i].binding=i;bindings[i].descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;bindings[i].descriptorCount=1;bindings[i].stageFlags=VK_SHADER_STAGE_FRAGMENT_BIT;}
 VkDescriptorSetLayoutCreateInfo set{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};set.bindingCount=4;set.pBindings=bindings;check(vkCreateDescriptorSetLayout(m->device,&set,nullptr,&m->setLayout),"Create material layout");VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,8192};VkDescriptorPoolCreateInfo descriptors{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};descriptors.maxSets=2048;descriptors.poolSizeCount=1;descriptors.pPoolSizes=&poolSize;check(vkCreateDescriptorPool(m->device,&descriptors,nullptr,&m->descriptors),"Create descriptor pool");
 VkPushConstantRange viewPush{VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,32*sizeof(float)};
 VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
 VkDescriptorSetLayoutBinding projectionBindings[]={
  {0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
  {1,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT,nullptr},
  {2,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
  {3,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
  {4,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
  // Light probes: the irradiance atlas (3D) and the reflection atlas (array).
  {5,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
  {6,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
  // Soft particles: the room's planar depth (Impl::softDepth).
  {7,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
  // The split-sum environment BRDF table (Materials.h envBrdfTable).
  {8,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
  // Where each resident map is wet (Wetness.h), a layer per probe slot.
  {9,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
  // The patch of waves on the water near the eye (setWaves).
  {11,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
  // The noise that weather and growth are cut out with (tools/library/make_weather_masks.py).
  {10,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,2,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}};
 VkDescriptorSetLayoutCreateInfo projectionInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};projectionInfo.bindingCount=12;projectionInfo.pBindings=projectionBindings;
 check(vkCreateDescriptorSetLayout(m->device,&projectionInfo,nullptr,&m->projectionLayout),"Create view and actor layout");
 // Two frame sets and two reflection capture sets (createProbeResources).
 VkDescriptorPoolSize projectionSizes[]={{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,4},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,8},{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,44}};
 VkDescriptorPoolCreateInfo projectionPool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};projectionPool.maxSets=4;projectionPool.poolSizeCount=3;projectionPool.pPoolSizes=projectionSizes;
 check(vkCreateDescriptorPool(m->device,&projectionPool,nullptr,&m->projectionPool),"Create view and actor pool");
 VkDescriptorSetLayout projectionLayouts[]={m->projectionLayout,m->projectionLayout};VkDescriptorSetAllocateInfo projectionAllocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};projectionAllocate.descriptorPool=m->projectionPool;projectionAllocate.descriptorSetCount=2;projectionAllocate.pSetLayouts=projectionLayouts;
 check(vkAllocateDescriptorSets(m->device,&projectionAllocate,m->projectionSets.data()),"Allocate view and actor descriptors");
 for(int i=0;i<Impl::FrameCount;++i){
  m->makeBuffer(m->projectionBuffers[i],sizeof(m->vrProjection),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
  m->makeBuffer(m->actorBuffers[i],MaxGpuActors*sizeof(ActorLighting),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
  VkDescriptorBufferInfo buffers[]={{m->projectionBuffers[i].handle,0,sizeof(m->vrProjection)},{m->actorBuffers[i].handle,0,MaxGpuActors*sizeof(ActorLighting)}};
  VkWriteDescriptorSet writes[2]{};for(int binding=0;binding<2;++binding){auto&write=writes[binding];write.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;write.dstSet=m->projectionSets[i];write.dstBinding=binding;write.descriptorCount=1;write.descriptorType=binding?VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;write.pBufferInfo=&buffers[binding];}
  vkUpdateDescriptorSets(m->device,2,writes,0,nullptr);
  m->makeBuffer(m->lampBuffers[i],Impl::LampTotalBytes,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);std::memset(m->lampBuffers[i].mapped,0,Impl::LampTotalBytes);
  // (The look's values are there from the first frame: a probe captured before any header is written reads them.)
  Impl::writeLook(reinterpret_cast<float*>(static_cast<uint8_t*>(m->lampBuffers[i].mapped)+offsetof(Impl::LampHeader,reflections))+(Impl::MaxReflections-1)*12);
  VkDescriptorBufferInfo lampInfo{m->lampBuffers[i].handle,0,Impl::LampTotalBytes};VkWriteDescriptorSet lampWrite{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};lampWrite.dstSet=m->projectionSets[i];lampWrite.dstBinding=2;lampWrite.descriptorCount=1;lampWrite.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;lampWrite.pBufferInfo=&lampInfo;vkUpdateDescriptorSets(m->device,1,&lampWrite,0,nullptr);
 }
 {
  // Lamp shadow atlas: depth-only faces sampled with hardware comparison.
  VkFormatProperties depthFormat{};vkGetPhysicalDeviceFormatProperties(m->physical,VK_FORMAT_D16_UNORM,&depthFormat);
  VkFilter shadowFilter=(depthFormat.optimalTilingFeatures&VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)?VK_FILTER_LINEAR:VK_FILTER_NEAREST;
  VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};sampler.magFilter=sampler.minFilter=shadowFilter;sampler.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;sampler.addressModeU=sampler.addressModeV=sampler.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;sampler.compareEnable=VK_TRUE;sampler.compareOp=VK_COMPARE_OP_LESS_OR_EQUAL;sampler.maxLod=0.f;
  check(vkCreateSampler(m->device,&sampler,nullptr,&m->shadowSampler),"Create lamp shadow sampler");
  VkAttachmentDescription attachment{};attachment.format=VK_FORMAT_D16_UNORM;attachment.samples=VK_SAMPLE_COUNT_1_BIT;attachment.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;attachment.storeOp=VK_ATTACHMENT_STORE_OP_STORE;attachment.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;attachment.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;attachment.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;attachment.finalLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  VkAttachmentReference reference{0,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};VkSubpassDescription subpass{};subpass.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;subpass.pDepthStencilAttachment=&reference;
  VkSubpassDependency dependencies[2]{};
  dependencies[0].srcSubpass=VK_SUBPASS_EXTERNAL;dependencies[0].dstSubpass=0;dependencies[0].srcStageMask=VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;dependencies[0].srcAccessMask=VK_ACCESS_SHADER_READ_BIT;dependencies[0].dstStageMask=VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;dependencies[0].dstAccessMask=VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
  dependencies[1].srcSubpass=0;dependencies[1].dstSubpass=VK_SUBPASS_EXTERNAL;dependencies[1].srcStageMask=VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;dependencies[1].srcAccessMask=VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;dependencies[1].dstStageMask=VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;dependencies[1].dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
  VkRenderPassCreateInfo passInfo{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};passInfo.attachmentCount=1;passInfo.pAttachments=&attachment;passInfo.subpassCount=1;passInfo.pSubpasses=&subpass;passInfo.dependencyCount=2;passInfo.pDependencies=dependencies;
  check(vkCreateRenderPass(m->device,&passInfo,nullptr,&m->shadowPass),"Create lamp shadow pass");
  VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,20*sizeof(float)};VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};layoutInfo.setLayoutCount=1;layoutInfo.pSetLayouts=&m->setLayout;layoutInfo.pushConstantRangeCount=1;layoutInfo.pPushConstantRanges=&push;
  check(vkCreatePipelineLayout(m->device,&layoutInfo,nullptr,&m->shadowLayout),"Create lamp shadow layout");
  VkShaderModule shadowVert=VK_NULL_HANDLE,shadowFrag=VK_NULL_HANDLE;
  try{
   VkShaderModuleCreateInfo module{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};module.codeSize=sizeof(lampShadowVertexShader);module.pCode=lampShadowVertexShader;check(vkCreateShaderModule(m->device,&module,nullptr,&shadowVert),"Create lamp shadow vertex shader");
   module.codeSize=sizeof(lampShadowFragmentShader);module.pCode=lampShadowFragmentShader;check(vkCreateShaderModule(m->device,&module,nullptr,&shadowFrag),"Create lamp shadow fragment shader");
   VkPipelineShaderStageCreateInfo stages[2]{};for(auto&stage:stages){stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;stage.pName="main";}stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=shadowVert;stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=shadowFrag;
   VkVertexInputBindingDescription binding{0,sizeof(Vertex),VK_VERTEX_INPUT_RATE_VERTEX};VkVertexInputAttributeDescription attributes[]={{0,0,VK_FORMAT_R32G32B32A32_SFLOAT,0},{1,0,VK_FORMAT_R32G32_SFLOAT,16}};
   VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};input.vertexBindingDescriptionCount=1;input.pVertexBindingDescriptions=&binding;input.vertexAttributeDescriptionCount=2;input.pVertexAttributeDescriptions=attributes;
   VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};assembly.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
   VkPipelineViewportStateCreateInfo viewportState{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};viewportState.viewportCount=viewportState.scissorCount=1;
   VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};raster.polygonMode=VK_POLYGON_MODE_FILL;raster.cullMode=VK_CULL_MODE_NONE;raster.lineWidth=1;
   VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};multisample.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
   VkPipelineDepthStencilStateCreateInfo depthState{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};depthState.depthTestEnable=depthState.depthWriteEnable=VK_TRUE;depthState.depthCompareOp=VK_COMPARE_OP_LESS;
   VkPipelineColorBlendStateCreateInfo blending{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
   VkDynamicState states[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};dynamic.dynamicStateCount=2;dynamic.pDynamicStates=states;
   VkGraphicsPipelineCreateInfo pipeline{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};pipeline.stageCount=2;pipeline.pStages=stages;pipeline.pVertexInputState=&input;pipeline.pInputAssemblyState=&assembly;pipeline.pViewportState=&viewportState;pipeline.pRasterizationState=&raster;pipeline.pMultisampleState=&multisample;pipeline.pDepthStencilState=&depthState;pipeline.pColorBlendState=&blending;pipeline.pDynamicState=&dynamic;pipeline.layout=m->shadowLayout;pipeline.renderPass=m->shadowPass;
   check(vkCreateGraphicsPipelines(m->device,VK_NULL_HANDLE,1,&pipeline,nullptr,&m->shadowPipeline),"Create lamp shadow pipeline");
   // The same thing for what moves: places only, nothing to read a hole out of.
   binding.stride=sizeof(Impl::Caster);attributes[1].offset=0;check(vkCreateGraphicsPipelines(m->device,VK_NULL_HANDLE,1,&pipeline,nullptr,&m->casterPipeline),"Create moving shadow pipeline");
  }catch(...){if(shadowVert)vkDestroyShaderModule(m->device,shadowVert,nullptr);if(shadowFrag)vkDestroyShaderModule(m->device,shadowFrag,nullptr);throw;}
  vkDestroyShaderModule(m->device,shadowVert,nullptr);vkDestroyShaderModule(m->device,shadowFrag,nullptr);
  m->createShadowAtlas(64);
  // Sun cascades share the depth pass and sampler; orthographic shaders.
  {
   VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};info.imageType=VK_IMAGE_TYPE_2D;info.format=VK_FORMAT_D16_UNORM;info.extent={Impl::SunSize,Impl::SunSize,1};info.mipLevels=1;info.arrayLayers=Impl::SunCascades;info.samples=VK_SAMPLE_COUNT_1_BIT;info.tiling=VK_IMAGE_TILING_OPTIMAL;info.usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;info.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
   check(vkCreateImage(m->device,&info,nullptr,&m->sunAtlas.handle),"Create sun shadow atlas");
   VkMemoryRequirements req;vkGetImageMemoryRequirements(m->device,m->sunAtlas.handle,&req);VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};alloc.allocationSize=req.size;alloc.memoryTypeIndex=m->memoryType(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
   check(vkAllocateMemory(m->device,&alloc,nullptr,&m->sunAtlas.memory),"Allocate sun shadow atlas");check(vkBindImageMemory(m->device,m->sunAtlas.handle,m->sunAtlas.memory,0),"Bind sun shadow atlas");
   VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};view.image=m->sunAtlas.handle;view.viewType=VK_IMAGE_VIEW_TYPE_2D_ARRAY;view.format=VK_FORMAT_D16_UNORM;view.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,uint32_t(Impl::SunCascades)};
   check(vkCreateImageView(m->device,&view,nullptr,&m->sunAtlas.view),"Create sun shadow view");
   for(int c=0;c<Impl::SunCascades;++c){view.viewType=VK_IMAGE_VIEW_TYPE_2D;view.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,uint32_t(c),1};check(vkCreateImageView(m->device,&view,nullptr,&m->sunViews[size_t(c)]),"Create sun cascade view");
    VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};fb.renderPass=m->shadowPass;fb.attachmentCount=1;fb.pAttachments=&m->sunViews[size_t(c)];fb.width=fb.height=Impl::SunSize;fb.layers=1;check(vkCreateFramebuffer(m->device,&fb,nullptr,&m->sunFrames[size_t(c)]),"Create sun cascade framebuffer");}
   VkDescriptorImageInfo image{m->shadowSampler,m->sunAtlas.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
   for(auto set:m->projectionSets){VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};write.dstSet=set;write.dstBinding=4;write.descriptorCount=1;write.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;write.pImageInfo=&image;vkUpdateDescriptorSets(m->device,1,&write,0,nullptr);}
   VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,16*sizeof(float)};VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};layoutInfo.setLayoutCount=1;layoutInfo.pSetLayouts=&m->setLayout;layoutInfo.pushConstantRangeCount=1;layoutInfo.pPushConstantRanges=&push;
   check(vkCreatePipelineLayout(m->device,&layoutInfo,nullptr,&m->sunLayout),"Create sun shadow layout");
   VkShaderModule sunVert=VK_NULL_HANDLE,sunFrag=VK_NULL_HANDLE;
   try{
    VkShaderModuleCreateInfo module{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};module.codeSize=sizeof(sunShadowVertexShader);module.pCode=sunShadowVertexShader;check(vkCreateShaderModule(m->device,&module,nullptr,&sunVert),"Create sun shadow vertex shader");
    module.codeSize=sizeof(sunShadowFragmentShader);module.pCode=sunShadowFragmentShader;check(vkCreateShaderModule(m->device,&module,nullptr,&sunFrag),"Create sun shadow fragment shader");
    VkPipelineShaderStageCreateInfo stages[2]{};for(auto&stage:stages){stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;stage.pName="main";}stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=sunVert;stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=sunFrag;
    VkVertexInputBindingDescription binding{0,sizeof(Vertex),VK_VERTEX_INPUT_RATE_VERTEX};VkVertexInputAttributeDescription attributes[]={{0,0,VK_FORMAT_R32G32B32A32_SFLOAT,0},{1,0,VK_FORMAT_R32G32_SFLOAT,16},{2,0,VK_FORMAT_R32G32B32A32_SFLOAT,88}};
    VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};input.vertexBindingDescriptionCount=1;input.pVertexBindingDescriptions=&binding;input.vertexAttributeDescriptionCount=3;input.pVertexAttributeDescriptions=attributes;
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};assembly.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewportState{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};viewportState.viewportCount=viewportState.scissorCount=1;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};raster.polygonMode=VK_POLYGON_MODE_FILL;raster.cullMode=VK_CULL_MODE_NONE;raster.lineWidth=1;
    VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};multisample.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depthState{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};depthState.depthTestEnable=depthState.depthWriteEnable=VK_TRUE;depthState.depthCompareOp=VK_COMPARE_OP_LESS;
    VkPipelineColorBlendStateCreateInfo blending{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    VkDynamicState states[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};dynamic.dynamicStateCount=2;dynamic.pDynamicStates=states;
    VkGraphicsPipelineCreateInfo pipeline{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};pipeline.stageCount=2;pipeline.pStages=stages;pipeline.pVertexInputState=&input;pipeline.pInputAssemblyState=&assembly;pipeline.pViewportState=&viewportState;pipeline.pRasterizationState=&raster;pipeline.pMultisampleState=&multisample;pipeline.pDepthStencilState=&depthState;pipeline.pColorBlendState=&blending;pipeline.pDynamicState=&dynamic;pipeline.layout=m->sunLayout;pipeline.renderPass=m->shadowPass;
    check(vkCreateGraphicsPipelines(m->device,VK_NULL_HANDLE,1,&pipeline,nullptr,&m->sunPipeline),"Create sun shadow pipeline");
   }catch(...){if(sunVert)vkDestroyShaderModule(m->device,sunVert,nullptr);if(sunFrag)vkDestroyShaderModule(m->device,sunFrag,nullptr);throw;}
   vkDestroyShaderModule(m->device,sunVert,nullptr);vkDestroyShaderModule(m->device,sunFrag,nullptr);
  }
 }
 VkDescriptorSetLayout pipelineSets[]={m->setLayout,m->projectionLayout};layout.setLayoutCount=2;layout.pSetLayouts=pipelineSets;layout.pushConstantRangeCount=1;layout.pPushConstantRanges=&viewPush;check(vkCreatePipelineLayout(m->device,&layout,nullptr,&m->pipelineLayout),"Create graphics pipeline layout");
  const bool multisampled=m->sceneSamples!=VK_SAMPLE_COUNT_1_BIT;uint32_t depthIndex=multisampled?2u:1u;VkAttachmentDescription attachments[5]{};attachments[0].format=m->sceneFormat;attachments[0].samples=m->sceneSamples;attachments[0].loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;attachments[0].storeOp=multisampled?VK_ATTACHMENT_STORE_OP_DONT_CARE:VK_ATTACHMENT_STORE_OP_STORE;attachments[0].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;attachments[0].stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;attachments[0].initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;attachments[0].finalLayout=multisampled?VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  if(multisampled){attachments[1]=attachments[0];attachments[1].samples=VK_SAMPLE_COUNT_1_BIT;attachments[1].loadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;attachments[1].storeOp=VK_ATTACHMENT_STORE_OP_STORE;attachments[1].finalLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;}
 attachments[depthIndex]=attachments[0];attachments[depthIndex].format=VK_FORMAT_D32_SFLOAT;attachments[depthIndex].loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;attachments[depthIndex].storeOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;attachments[depthIndex].finalLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
 // Material target: multisampled like the scene, resolved for the post pass.
 const uint32_t materialIndex=depthIndex+1;attachments[materialIndex]=attachments[0];attachments[materialIndex].format=VK_FORMAT_R8G8B8A8_UNORM;attachments[materialIndex].finalLayout=multisampled?VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
 if(multisampled){attachments[materialIndex+1]=attachments[1];attachments[materialIndex+1].format=VK_FORMAT_R8G8B8A8_UNORM;attachments[materialIndex+1].finalLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;}
 VkAttachmentReference colors[2]={{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},{materialIndex,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}},resolves[2]={{1,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},{materialIndex+1,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}},depth{depthIndex,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};VkSubpassDescription subpass{};subpass.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;subpass.colorAttachmentCount=2;subpass.pColorAttachments=colors;subpass.pResolveAttachments=multisampled?resolves:nullptr;subpass.pDepthStencilAttachment=&depth;
 VkSubpassDependency deps[2]{};deps[0].srcSubpass=VK_SUBPASS_EXTERNAL;deps[0].dstSubpass=0;deps[0].srcStageMask=VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;deps[0].srcAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_TRANSFER_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;deps[0].dstStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;deps[0].dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;deps[1].srcSubpass=0;deps[1].dstSubpass=VK_SUBPASS_EXTERNAL;deps[1].srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;deps[1].srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;deps[1].dstStageMask=VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;deps[1].dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT|VK_ACCESS_SHADER_READ_BIT;
 VkRenderPassCreateInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};pass.attachmentCount=multisampled?5u:3u;pass.pAttachments=attachments;pass.subpassCount=1;pass.pSubpasses=&subpass;pass.dependencyCount=2;pass.pDependencies=deps;check(vkCreateRenderPass(m->device,&pass,nullptr,&m->renderPass),"Create render pass");
 // The soft-particle pair (Impl::softDepth): the same attachments (so the same framebuffer and
 // pipelines), the first storing what the second loads; resolve targets are written again at its end.
 {VkAttachmentDescription kept[5],loaded[5];
  for(uint32_t i=0;i<pass.attachmentCount;++i){const bool resolve=multisampled&&(i==1||i==materialIndex+1);kept[i]=attachments[i];
   if(!resolve)kept[i].storeOp=VK_ATTACHMENT_STORE_OP_STORE;
   loaded[i]=kept[i];if(resolve){loaded[i].loadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;loaded[i].initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;}else{loaded[i].loadOp=VK_ATTACHMENT_LOAD_OP_LOAD;loaded[i].initialLayout=kept[i].finalLayout;}}
  pass.pAttachments=kept;check(vkCreateRenderPass(m->device,&pass,nullptr,&m->passOpaque),"Create opaque scene pass");
  pass.pAttachments=loaded;check(vkCreateRenderPass(m->device,&pass,nullptr,&m->passBlended),"Create blended scene pass");pass.pAttachments=attachments;}
 VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};sampler.magFilter=sampler.minFilter=VK_FILTER_LINEAR;sampler.anisotropyEnable=enabled.samplerAnisotropy;sampler.maxAnisotropy=enabled.samplerAnisotropy?std::min(8.f,deviceProperties.limits.maxSamplerAnisotropy):1.f;sampler.mipmapMode=VK_SAMPLER_MIPMAP_MODE_LINEAR;sampler.addressModeU=sampler.addressModeV=sampler.addressModeW=VK_SAMPLER_ADDRESS_MODE_REPEAT;sampler.maxLod=VK_LOD_CLAMP_NONE;check(vkCreateSampler(m->device,&sampler,nullptr,&m->wrap),"Create texture sampler");sampler.addressModeU=sampler.addressModeV=sampler.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;check(vkCreateSampler(m->device,&sampler,nullptr,&m->clamp),"Create decal sampler");
 sampler.anisotropyEnable=VK_FALSE;sampler.maxAnisotropy=1.f;sampler.maxLod=0.f;check(vkCreateSampler(m->device,&sampler,nullptr,&m->sceneSampler),"Create scene presentation sampler");
 sampler.magFilter=sampler.minFilter=VK_FILTER_NEAREST;sampler.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;check(vkCreateSampler(m->device,&sampler,nullptr,&m->pointSampler),"Create HUD and depth sampler");
 VkShaderModule vert=VK_NULL_HANDLE,frag=VK_NULL_HANDLE,actorVert=VK_NULL_HANDLE;
 try{
  VkShaderModuleCreateInfo shader{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};shader.codeSize=sizeof(vertexShader);shader.pCode=vertexShader;check(vkCreateShaderModule(m->device,&shader,nullptr,&vert),"Create vertex shader");shader.codeSize=sizeof(fragmentShader);shader.pCode=fragmentShader;check(vkCreateShaderModule(m->device,&shader,nullptr,&frag),"Create fragment shader");
  VkPipelineShaderStageCreateInfo stages[2]{};for(auto&s:stages){s.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;s.pName="main";}stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=vert;stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=frag;
  // scene.frag's WaterPart: 0 dry, 1 a pool in sight, 2 the water itself.
  std::int32_t parts[2]{};std::int32_t& waterPart=parts[0];const VkSpecializationMapEntry partEntry[2]{{0,0,4},{1,4,4}};const VkSpecializationInfo partInfo{2,partEntry,sizeof parts,parts};
  VkVertexInputBindingDescription binding{0,sizeof(Vertex),VK_VERTEX_INPUT_RATE_VERTEX};VkVertexInputAttributeDescription attrs[]={{0,0,VK_FORMAT_R32G32B32A32_SFLOAT,0},{1,0,VK_FORMAT_R32G32_SFLOAT,16},{2,0,VK_FORMAT_R32G32B32A32_SFLOAT,24},{3,0,VK_FORMAT_R32G32B32A32_SFLOAT,40},{4,0,VK_FORMAT_R32G32B32A32_SFLOAT,56},{5,0,VK_FORMAT_R32G32B32A32_SFLOAT,72},{6,0,VK_FORMAT_R32G32B32A32_SFLOAT,88}};
  VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};input.vertexBindingDescriptionCount=1;input.pVertexBindingDescriptions=&binding;input.vertexAttributeDescriptionCount=7;input.pVertexAttributeDescriptions=attrs;VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};assembly.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};viewport.viewportCount=viewport.scissorCount=1;VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};raster.polygonMode=VK_POLYGON_MODE_FILL;raster.cullMode=VK_CULL_MODE_NONE;raster.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;raster.lineWidth=1;
  VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};samples.rasterizationSamples=m->sceneSamples;VkPipelineDepthStencilStateCreateInfo depthState{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};depthState.depthTestEnable=depthState.depthWriteEnable=VK_TRUE;depthState.depthCompareOp=VK_COMPARE_OP_LESS;
  VkPipelineColorBlendAttachmentState blend{};blend.colorWriteMask=0xf;blend.srcColorBlendFactor=blend.dstColorBlendFactor=VK_BLEND_FACTOR_ONE;blend.srcAlphaBlendFactor=blend.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE;blend.colorBlendOp=blend.alphaBlendOp=VK_BLEND_OP_ADD;VkPipelineColorBlendStateCreateInfo blending{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  // The material target is written only by opaque draws; blended effects leave it.
  VkPipelineColorBlendAttachmentState blends[2]{};auto syncBlend=[&]{blends[0]=blend;blends[1]=VkPipelineColorBlendAttachmentState{};blends[1].colorWriteMask=blend.blendEnable?0u:0xfu;};blending.attachmentCount=2;blending.pAttachments=blends;
  VkDynamicState states[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};dynamic.dynamicStateCount=2;dynamic.pDynamicStates=states;
  VkGraphicsPipelineCreateInfo pipeline{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};pipeline.stageCount=2;pipeline.pStages=stages;pipeline.pVertexInputState=&input;pipeline.pInputAssemblyState=&assembly;pipeline.pViewportState=&viewport;pipeline.pRasterizationState=&raster;pipeline.pMultisampleState=&samples;pipeline.pDepthStencilState=&depthState;pipeline.pColorBlendState=&blending;pipeline.pDynamicState=&dynamic;pipeline.layout=m->pipelineLayout;pipeline.renderPass=m->renderPass;
  const auto glassToo=[&](size_t which){parts[1]=1;check(vkCreateGraphicsPipelines(m->device,VK_NULL_HANDLE,1,&pipeline,nullptr,&m->glassed[which]),"Create coloured glass pipeline");parts[1]=0;};stages[1].pSpecializationInfo=&partInfo;
  // The depth pass: the same vertex shader (its position is invariant) and no fragment shader at all. Then the solid
  // surfaces are lit against it with depth writes off, or the discard in scene.frag makes the card light first and ask later.
  syncBlend();blends[0].colorWriteMask=blends[1].colorWriteMask=0;pipeline.stageCount=1;check(vkCreateGraphicsPipelines(m->device,VK_NULL_HANDLE,1,&pipeline,nullptr,&m->depthOnly),"Create depth pipeline");pipeline.stageCount=2;
  syncBlend();depthState.depthWriteEnable=VK_FALSE;depthState.depthCompareOp=VK_COMPARE_OP_LESS_OR_EQUAL;check(vkCreateGraphicsPipelines(m->device,VK_NULL_HANDLE,1,&pipeline,nullptr,&m->opaqueLaid),"Create laid opaque pipeline");glassToo(1);waterPart=1;check(vkCreateGraphicsPipelines(m->device,VK_NULL_HANDLE,1,&pipeline,nullptr,&m->opaqueLaidPool),"Create laid pool pipeline");glassToo(3);waterPart=0;depthState.depthWriteEnable=VK_TRUE;depthState.depthCompareOp=VK_COMPARE_OP_LESS;
  syncBlend();check(vkCreateGraphicsPipelines(m->device,VK_NULL_HANDLE,1,&pipeline,nullptr,&m->opaque),"Create opaque Vulkan pipeline");glassToo(0);waterPart=1;check(vkCreateGraphicsPipelines(m->device,VK_NULL_HANDLE,1,&pipeline,nullptr,&m->opaquePool),"Create pool pipeline");glassToo(2);waterPart=0;blend.blendEnable=VK_TRUE;blend.srcAlphaBlendFactor=VK_BLEND_FACTOR_ZERO;blend.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE;depthState.depthWriteEnable=VK_FALSE;syncBlend();check(vkCreateGraphicsPipelines(m->device,VK_NULL_HANDLE,1,&pipeline,nullptr,&m->additive),"Create additive Vulkan pipeline");blend.srcColorBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;blend.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;syncBlend();check(vkCreateGraphicsPipelines(m->device,VK_NULL_HANDLE,1,&pipeline,nullptr,&m->transparent),"Create transparent blend pipeline");
  // Liquids blend like glass but write depth and the material target, so the
  // post pass reflects off the surface the way it does off a wet floor.
  // Colour blends by a constant; the alpha channel carries the liquid's own
  // planar depth, as opaque surfaces do, so reflections start at the surface.
  depthState.depthWriteEnable=VK_TRUE;blend.srcColorBlendFactor=VK_BLEND_FACTOR_CONSTANT_ALPHA;blend.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA;blend.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;blend.dstAlphaBlendFactor=VK_BLEND_FACTOR_ZERO;blending.blendConstants[3]=.84f;
  syncBlend();blends[1].colorWriteMask=0xf;check(vkCreateGraphicsPipelines(m->device,VK_NULL_HANDLE,1,&pipeline,nullptr,&m->liquid),"Create liquid blend pipeline");
  // Water with the room behind it to read mixes its own drink: nothing left to blend.
  blends[0].blendEnable=VK_FALSE;waterPart=2;check(vkCreateGraphicsPipelines(m->device,VK_NULL_HANDLE,1,&pipeline,nullptr,&m->water),"Create water pipeline");waterPart=0;depthState.depthWriteEnable=VK_FALSE;blending.blendConstants[3]=0.f;
  shader.codeSize=sizeof(actorVertexShader);shader.pCode=actorVertexShader;check(vkCreateShaderModule(m->device,&shader,nullptr,&actorVert),"Create instanced actor shader");stages[0].module=actorVert;
  binding={0,sizeof(ActorTriangle),VK_VERTEX_INPUT_RATE_INSTANCE};
  VkVertexInputAttributeDescription actorAttrs[]={
   {0,0,VK_FORMAT_R32G32B32A32_SFLOAT,0},{1,0,VK_FORMAT_R32G32B32A32_SFLOAT,16},{2,0,VK_FORMAT_R32G32B32A32_SFLOAT,32},
   {3,0,VK_FORMAT_R32G32_SFLOAT,48},{4,0,VK_FORMAT_R32G32_SFLOAT,56},{5,0,VK_FORMAT_R32G32_SFLOAT,64},
   {6,0,VK_FORMAT_R32G32B32A32_SFLOAT,72},{7,0,VK_FORMAT_R32_SFLOAT,88},{8,0,VK_FORMAT_R32_SFLOAT,92}};
  input.vertexAttributeDescriptionCount=9;input.pVertexAttributeDescriptions=actorAttrs;
  blend.blendEnable=VK_FALSE;blend.srcColorBlendFactor=blend.dstColorBlendFactor=VK_BLEND_FACTOR_ONE;depthState.depthWriteEnable=VK_TRUE;
  syncBlend();check(vkCreateGraphicsPipelines(m->device,VK_NULL_HANDLE,1,&pipeline,nullptr,&m->actorOpaque),"Create opaque actor pipeline");glassToo(4);
  // Alpha is how far away the pixel is, not how solid. The water above left it set to overwrite, so everybody's shadow at 24% told
  // the reflections it was 24 cm from the eye, and a wet floor lost its shine wherever anybody stood.
  blend.srcAlphaBlendFactor=VK_BLEND_FACTOR_ZERO;blend.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE;
  blend.blendEnable=VK_TRUE;depthState.depthWriteEnable=VK_FALSE;syncBlend();check(vkCreateGraphicsPipelines(m->device,VK_NULL_HANDLE,1,&pipeline,nullptr,&m->actorAdditive),"Create additive actor pipeline");
  blend.srcColorBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;blend.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;syncBlend();check(vkCreateGraphicsPipelines(m->device,VK_NULL_HANDLE,1,&pipeline,nullptr,&m->actorTransparent),"Create transparent actor pipeline");
 }catch(...){if(vert)vkDestroyShaderModule(m->device,vert,nullptr);if(frag)vkDestroyShaderModule(m->device,frag,nullptr);if(actorVert)vkDestroyShaderModule(m->device,actorVert,nullptr);throw;}vkDestroyShaderModule(m->device,vert,nullptr);vkDestroyShaderModule(m->device,frag,nullptr);vkDestroyShaderModule(m->device,actorVert,nullptr);
 // Post stages: fullscreen draws reading the resolved scene (and earlier stages).
 if(m->hdrScene&&!m->vrMode){
  auto buildStage=[&](Impl::FullscreenStage& stage,const uint32_t* code,size_t codeSize,uint32_t samplers,const char* name,bool lampAccess=false){
   stage.samplers=samplers;stage.lampAccess=lampAccess;
   VkAttachmentDescription a{};a.format=m->sceneFormat;a.samples=VK_SAMPLE_COUNT_1_BIT;a.loadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;a.storeOp=VK_ATTACHMENT_STORE_OP_STORE;a.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;a.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;a.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;a.finalLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
   VkAttachmentReference ref{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};VkSubpassDescription sp{};sp.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;sp.colorAttachmentCount=1;sp.pColorAttachments=&ref;
   VkSubpassDependency pd[2]{};pd[0].srcSubpass=VK_SUBPASS_EXTERNAL;pd[0].dstSubpass=0;pd[0].srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;pd[0].srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_TRANSFER_READ_BIT|VK_ACCESS_SHADER_READ_BIT;pd[0].dstStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;pd[0].dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT;
   pd[1].srcSubpass=0;pd[1].dstSubpass=VK_SUBPASS_EXTERNAL;pd[1].srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;pd[1].srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;pd[1].dstStageMask=VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;pd[1].dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT|VK_ACCESS_SHADER_READ_BIT;
   VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};rp.attachmentCount=1;rp.pAttachments=&a;rp.subpassCount=1;rp.pSubpasses=&sp;rp.dependencyCount=2;rp.pDependencies=pd;check(vkCreateRenderPass(m->device,&rp,nullptr,&stage.pass),name);
   VkDescriptorSetLayoutBinding pb[12]{};for(uint32_t i=0;i<samplers;++i){pb[i].binding=i;pb[i].descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;pb[i].descriptorCount=1;pb[i].stageFlags=VK_SHADER_STAGE_FRAGMENT_BIT;}
   // Lamp access: the lamp grid and the cube shadow atlas follow the images.
   if(lampAccess){pb[samplers]={samplers,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};pb[samplers+1]={samplers+1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};}
   VkDescriptorSetLayoutCreateInfo psl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};psl.bindingCount=samplers+(lampAccess?2u:0u);psl.pBindings=pb;check(vkCreateDescriptorSetLayout(m->device,&psl,nullptr,&stage.setLayout),name);
   VkDescriptorPoolSize ps[2]{{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,uint32_t(Impl::FrameCount)*(samplers+(lampAccess?1u:0u))},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,uint32_t(Impl::FrameCount)}};VkDescriptorPoolCreateInfo pp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};pp.maxSets=uint32_t(Impl::FrameCount);pp.poolSizeCount=lampAccess?2u:1u;pp.pPoolSizes=ps;check(vkCreateDescriptorPool(m->device,&pp,nullptr,&stage.pool),name);
   std::array<VkDescriptorSetLayout,Impl::FrameCount> setLayouts;setLayouts.fill(stage.setLayout);VkDescriptorSetAllocateInfo pa{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};pa.descriptorPool=stage.pool;pa.descriptorSetCount=uint32_t(Impl::FrameCount);pa.pSetLayouts=setLayouts.data();check(vkAllocateDescriptorSets(m->device,&pa,stage.sets.data()),name);
   VkPushConstantRange postPush{VK_SHADER_STAGE_FRAGMENT_BIT,0,32*sizeof(float)};VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};pl.setLayoutCount=1;pl.pSetLayouts=&stage.setLayout;pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&postPush;check(vkCreatePipelineLayout(m->device,&pl,nullptr,&stage.layout),name);
   VkShaderModule pv=VK_NULL_HANDLE,pf=VK_NULL_HANDLE;
   try{
    VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};sm.codeSize=sizeof(compositeVertexShader);sm.pCode=compositeVertexShader;check(vkCreateShaderModule(m->device,&sm,nullptr,&pv),name);sm.codeSize=codeSize;sm.pCode=code;check(vkCreateShaderModule(m->device,&sm,nullptr,&pf),name);
    VkPipelineShaderStageCreateInfo st[2]{};for(auto&s:st){s.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;s.pName="main";}st[0].stage=VK_SHADER_STAGE_VERTEX_BIT;st[0].module=pv;st[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;st[1].module=pf;
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};vp.viewportCount=vp.scissorCount=1;VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};rs.polygonMode=VK_POLYGON_MODE_FILL;rs.cullMode=VK_CULL_MODE_NONE;rs.lineWidth=1;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState cb{};cb.colorWriteMask=0xf;VkPipelineColorBlendStateCreateInfo cbs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};cbs.attachmentCount=1;cbs.pAttachments=&cb;
    VkDynamicState ds[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};dyn.dynamicStateCount=2;dyn.pDynamicStates=ds;
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};gp.stageCount=2;gp.pStages=st;gp.pVertexInputState=&vi;gp.pInputAssemblyState=&ia;gp.pViewportState=&vp;gp.pRasterizationState=&rs;gp.pMultisampleState=&ms;gp.pColorBlendState=&cbs;gp.pDynamicState=&dyn;gp.layout=stage.layout;gp.renderPass=stage.pass;
    check(vkCreateGraphicsPipelines(m->device,VK_NULL_HANDLE,1,&gp,nullptr,&stage.pipeline),name);
    // The lamp shafts take on the colour of the glass, where there is any (GlassPart, as in scene.frag).
    if(&stage==&m->shadowStage){const std::int32_t on=1;const VkSpecializationMapEntry entry{1,0,4};const VkSpecializationInfo info{1,&entry,4,&on};st[1].pSpecializationInfo=&info;check(vkCreateGraphicsPipelines(m->device,VK_NULL_HANDLE,1,&gp,nullptr,&stage.glassed),name);}
   }catch(...){if(pv)vkDestroyShaderModule(m->device,pv,nullptr);if(pf)vkDestroyShaderModule(m->device,pf,nullptr);throw;}
   vkDestroyShaderModule(m->device,pv,nullptr);vkDestroyShaderModule(m->device,pf,nullptr);
  };
  buildStage(m->occlusionStage,occlusionFragmentShader,sizeof(occlusionFragmentShader),1,"Create occlusion post stage");
  buildStage(m->shadowStage,shadowFragmentShader,sizeof(shadowFragmentShader),1,"Create shadow post stage",true);
  buildStage(m->composeStage,postFragmentShader,sizeof(postFragmentShader),7,"Create compose post stage",true);
  if(!m->surface)buildStage(m->darkStage,darkVisionFragmentShader,sizeof(darkVisionFragmentShader),2,"Create dark vision stage"); // (a window's composite does it)
  for(auto&b:m->meterBuffers)m->makeBuffer(b,16,VK_BUFFER_USAGE_TRANSFER_DST_BIT);
  for(auto&stage:m->bloomDown)buildStage(stage,bloomFragmentShader,sizeof(bloomFragmentShader),2,"Create bloom halving stage");
  for(auto&stage:m->bloomUp)buildStage(stage,bloomFragmentShader,sizeof(bloomFragmentShader),2,"Create bloom climb stage");
  buildStage(m->exposureStage,exposureFragmentShader,sizeof(exposureFragmentShader),2,"Create auto exposure stage");
  for(int i=0;i<2;++i){
   m->makeImage(m->exposureImages[size_t(i)],1,1,1,m->sceneFormat,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
   VkFramebufferCreateInfo efb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};efb.renderPass=m->exposureStage.pass;efb.attachmentCount=1;efb.pAttachments=&m->exposureImages[size_t(i)].view;efb.width=efb.height=1;efb.layers=1;check(vkCreateFramebuffer(m->device,&efb,nullptr,&m->exposureFrames[size_t(i)]),"Create auto exposure target");
  }
  buildStage(m->taaStage,taaFragmentShader,sizeof(taaFragmentShader),3,"Create temporal AA stage");
  m->postAvailable=true;
 }
 m->createProbeResources();
 if(m->surface||m->vrMode)m->initPresentation();
 m->vertices.reserve(150000);m->actorVertices.reserve(40000);m->batches.reserve(4096);
}
GpuRenderer::~GpuRenderer()=default;
const std::string& GpuRenderer::adapter()const{return m->name;}
bool GpuRenderer::hasSurface()const{return m->surface!=VK_NULL_HANDLE;}
std::pair<int,int> GpuRenderer::surfaceExtent()const{
 if(m->vrMode)return VrRuntime::active()->extent();
 if(!m->surface||!m->swapExtent.width||!m->swapExtent.height)return {m->width,m->height};
 RECT client{};GetClientRect(m->hwnd,&client);
 if(client.right<=0||client.bottom<=0)return {int(m->swapExtent.width),int(m->swapExtent.height)};
 if(client.right==m->surfaceClientWidth&&client.bottom==m->surfaceClientHeight)return {int(m->swapExtent.width),int(m->swapExtent.height)};
 VkSurfaceCapabilitiesKHR caps{};check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m->physical,m->surface,&caps),"Query render surface");
 VkExtent2D extent=caps.currentExtent.width!=UINT32_MAX?caps.currentExtent:VkExtent2D{uint32_t(client.right),uint32_t(client.bottom)};
 extent.width=std::clamp(extent.width,caps.minImageExtent.width,caps.maxImageExtent.width);
 extent.height=std::clamp(extent.height,caps.minImageExtent.height,caps.maxImageExtent.height);
 return {int(extent.width),int(extent.height)};
}
void GpuRenderer::captureVrEye(std::vector<std::uint32_t>&pixels){if(!m->vrMode)throw std::runtime_error("Eye capture requires VR");Buffer capture;try{m->flushUploads();m->makeBuffer(capture,VkDeviceSize(m->swapExtent.width)*m->swapExtent.height*4,VK_BUFFER_USAGE_TRANSFER_DST_BIT);m->startUploadCommands();VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={m->swapExtent.width,m->swapExtent.height,1};vkCmdCopyImageToBuffer(m->uploadCommand,m->vrOutputs[m->vrEye].handle,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,capture.handle,1,&copy);VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;vkCmdPipelineBarrier(m->uploadCommand,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&host,0,nullptr,0,nullptr);m->submitUploadCommands();pixels.resize(size_t(m->swapExtent.width)*m->swapExtent.height);auto source=static_cast<const uint8_t*>(capture.mapped);for(size_t i=0;i<pixels.size();++i)pixels[i]=0xff000000u|(uint32_t(source[i*4])<<16)|(uint32_t(source[i*4+1])<<8)|source[i*4+2];m->destroy(capture);}catch(...){m->destroy(capture);throw;}}
void GpuRenderer::captureScene(std::vector<std::uint32_t>&pixels,int&width,int&height,std::vector<float>*depth){
 if(!m->surface)throw std::runtime_error("Scene capture requires a window");
 vkDeviceWaitIdle(m->device);for(int i=0;i<Impl::FrameCount;++i)m->frameInFlight[i]=false;
 width=m->taaRan?int(m->taaSize.width):m->width;height=m->taaRan?int(m->taaSize.height):m->height;auto&image=m->finalImage();
 size_t bytes=size_t(width)*height*(m->sceneFormat==VK_FORMAT_R16G16B16A16_SFLOAT?8:m->sceneFormat==VK_FORMAT_R32G32B32A32_SFLOAT?16:4);
 if(m->readback.size<bytes){m->destroy(m->readback);m->makeBuffer(m->readback,bytes,VK_BUFFER_USAGE_TRANSFER_DST_BIT);}
 m->startUploadCommands();
 // present() left the image in shader-read layout for the composite.
 m->barrier(image,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,1,m->uploadCommand);
 VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={uint32_t(width),uint32_t(height),1};
 vkCmdCopyImageToBuffer(m->uploadCommand,image.handle,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,m->readback.handle,1,&copy);
 VkBufferMemoryBarrier host{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;host.srcQueueFamilyIndex=host.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;host.buffer=m->readback.handle;host.size=VK_WHOLE_SIZE;
 vkCmdPipelineBarrier(m->uploadCommand,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&host,0,nullptr);
 m->barrier(image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,1,m->uploadCommand);
 m->submitUploadCommands();
 pixels.resize(size_t(width)*height);

 if(m->sceneFormat==VK_FORMAT_R16G16B16A16_SFLOAT){
  convertHdrPixels(static_cast<const uint16_t*>(m->readback.mapped),pixels);
  if(depth){
   auto* source=static_cast<const uint16_t*>(m->readback.mapped);
   depth->resize(pixels.size());
   for(size_t i=0;i<pixels.size();++i)(*depth)[i]=decodeHalf(source[i*4+3]);
  }}
 else if(m->sceneFormat==VK_FORMAT_R32G32B32A32_SFLOAT){auto*source=static_cast<const float*>(m->readback.mapped);for(size_t i=0;i<pixels.size();++i)pixels[i]=displayPixel(source[i*4],source[i*4+1],source[i*4+2]);
  if(depth){depth->resize(pixels.size());for(size_t i=0;i<pixels.size();++i)(*depth)[i]=source[i*4+3];}}
 else std::memcpy(pixels.data(),m->readback.mapped,pixels.size()*4);
}
void GpuRenderer::updateDynamic(const SoftwareRenderer::Texture&texture){
 auto key=m->material(texture);m->flushUploads();auto&material=m->materials.at(key);auto&image=material.color;
 material.solid=false; // a picture that is drawn over can grow a hole
 int scale=SoftwareRenderer::texturePresentScale();if(scale!=1&&scale!=2&&scale!=4)scale=1;
 int presentW=std::max(1,texture.width*scale),presentH=std::max(1,texture.height*scale);
 auto color=upsamplePixels(texture.pixels,texture.width,texture.height,scale);
 std::vector<std::vector<uint8_t>> levels;
 if(texture.additive){auto bytes=[](const auto&pixels){std::vector<uint8_t> result(pixels.size()*4);std::memcpy(result.data(),pixels.data(),result.size());return result;};levels.push_back(bytes(color));if(scale==1)for(const auto&level:texture.mips)levels.push_back(bytes(level));}
 else levels=diffuseBytes(presentW,presentH,color);
 if(levels.size()!=material.colorLevels)throw std::runtime_error("Dynamic atlas topology changed after upload");
 VkDeviceSize size=0;std::vector<VkBufferImageCopy> copies;copies.reserve(levels.size());
 for(size_t level=0;level<levels.size();++level){VkBufferImageCopy copy{};copy.bufferOffset=size;copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,uint32_t(level),0,1};copy.imageExtent={uint32_t(std::max(1,presentW>>int(level))),uint32_t(std::max(1,presentH>>int(level))),1};copies.push_back(copy);size+=levels[level].size();}
 if(m->dynamicUpload.size<size){m->destroy(m->dynamicUpload);m->makeBuffer(m->dynamicUpload,size,VK_BUFFER_USAGE_TRANSFER_SRC_BIT);}
 for(size_t level=0;level<levels.size();++level)std::memcpy(static_cast<char*>(m->dynamicUpload.mapped)+copies[level].bufferOffset,levels[level].data(),levels[level].size());
 m->startUploadCommands();auto cmd=m->uploadCommand;
 m->barrier(image,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,material.colorLevels,cmd);
 vkCmdCopyBufferToImage(cmd,m->dynamicUpload.handle,image.handle,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,uint32_t(copies.size()),copies.data());
 m->barrier(image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,material.colorLevels,cmd);m->submitUploadCommands();
}
void GpuRenderer::prepare(const SoftwareRenderer::Texture&texture){m->material(texture);}
void GpuRenderer::prepare(const std::vector<const SoftwareRenderer::Texture*>& textures){m->prepareMaterials(textures);}
void GpuRenderer::prepare(const std::vector<PrepareItem>& items){m->prepareMaterials(items);}
void GpuRenderer::flushUploads(){m->flushUploads();}
std::array<std::uint64_t,4> GpuRenderer::uploadStatistics()const{return m->uploadStats;}
// The second VR eye draws the first eye's geometry again: every triangle is
// built from the head-centre camera, so only the eye projection differs.
void GpuRenderer::beginReuse(){
 m->frameIndex=(m->frameIndex+1)%Impl::FrameCount;
 if(m->frameInFlight[m->frameIndex]){
  auto waitStart=std::chrono::steady_clock::now();
  check(vkWaitForFences(m->device,1,&m->fences[m->frameIndex],VK_TRUE,5000000000ull),"Wait for frame fence");
  perf::costs[perf::FenceWait]+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-waitStart).count();
  m->frameInFlight[m->frameIndex]=false;m->readStamps(m->frameIndex);m->readMeter(m->frameIndex);
 }
 m->landStages();
 for(auto&buffer:m->retiredBuffers[m->frameIndex])m->destroy(buffer);m->retiredBuffers[m->frameIndex].clear();
 m->batches=m->vrBatches;m->capturing=false;m->captureSlot=-1;
}
void GpuRenderer::begin(int width,int height){
 // Advance to the next frame slot.
 m->frameIndex=(m->frameIndex+1)%Impl::FrameCount;
 // If this slot was in flight (submitted two frames ago), wait for it to finish
 // before we overwrite its command buffer and vertex buffer.
 if(m->frameInFlight[m->frameIndex]){
  auto waitStart=std::chrono::steady_clock::now();
  check(vkWaitForFences(m->device,1,&m->fences[m->frameIndex],VK_TRUE,5000000000ull),"Wait for frame fence");
  perf::costs[perf::FenceWait]+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-waitStart).count();
  m->frameInFlight[m->frameIndex]=false;m->readStamps(m->frameIndex);m->readMeter(m->frameIndex);
 }
 m->landStages();
 for(auto&buffer:m->retiredBuffers[m->frameIndex])m->destroy(buffer);m->retiredBuffers[m->frameIndex].clear();
 m->vertices.clear();m->actorVertices.clear();m->batches.clear();m->actorLights.clear();m->actorTriangles=0;m->capturing=false;m->captureSlot=-1;m->renderingViewmodel=false;
 m->activeProbes.clear();m->activeReflections.clear();++m->probeFrame;
 m->frameVertexCapacity=m->vertices.capacity();m->frameActorCapacity=m->actorVertices.capacity();
 if(width==m->width&&height==m->height){
  // Same scene size on a different screen size still needs a new history.
  const auto want=m->taaWanted(width,height);
  if(m->framebuffer&&(want.width!=m->taaSize.width||want.height!=m->taaSize.height)){vkDeviceWaitIdle(m->device);for(int i=0;i<Impl::FrameCount;++i)m->frameInFlight[i]=false;m->destroyTaaTargets();m->makeTaaTargets(width,height);}
  return;
 }
 // Render target size changed — must drain GPU fully before resize.
 vkDeviceWaitIdle(m->device);for(int i=0;i<Impl::FrameCount;++i)m->frameInFlight[i]=false;
 m->destroyStageTarget(m->occlusionStage);m->destroyStageTarget(m->shadowStage);m->destroyStageTarget(m->composeStage);m->destroyStageTarget(m->darkStage);m->destroyTaaTargets();
 for(auto&stage:m->bloomDown)m->destroyStageTarget(stage);for(auto&stage:m->bloomUp)m->destroyStageTarget(stage);
 if(m->framebuffer){vkDestroyFramebuffer(m->device,m->framebuffer,nullptr);m->framebuffer=VK_NULL_HANDLE;}m->destroy(m->target);m->destroy(m->softDepth);m->destroy(m->sceneColor);m->destroy(m->depth);m->destroy(m->readback);m->destroy(m->materialTarget);m->destroy(m->materialColor);
 m->makeImage(m->materialTarget,width,height,1,VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
 if(m->sceneSamples!=VK_SAMPLE_COUNT_1_BIT)m->makeImage(m->materialColor,width,height,1,VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,VK_IMAGE_ASPECT_COLOR_BIT,m->sceneSamples);
 m->makeImage(m->target,width,height,1,m->sceneFormat,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);if(m->sceneSamples!=VK_SAMPLE_COUNT_1_BIT)m->makeImage(m->sceneColor,width,height,1,m->sceneFormat,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,VK_IMAGE_ASPECT_COLOR_BIT,m->sceneSamples);m->makeImage(m->depth,width,height,1,VK_FORMAT_D32_SFLOAT,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,VK_IMAGE_ASPECT_DEPTH_BIT,m->sceneSamples);m->makeBuffer(m->readback,VkDeviceSize(width)*height*(m->sceneFormat==VK_FORMAT_R16G16B16A16_SFLOAT?8:m->sceneFormat==VK_FORMAT_R32G32B32A32_SFLOAT?16:4),VK_BUFFER_USAGE_TRANSFER_DST_BIT);
 const bool msaa=m->sceneSamples!=VK_SAMPLE_COUNT_1_BIT;
 VkImageView views[5]={msaa?m->sceneColor.view:m->target.view,msaa?m->target.view:m->depth.view,msaa?m->depth.view:m->materialTarget.view,msaa?m->materialColor.view:VK_NULL_HANDLE,msaa?m->materialTarget.view:VK_NULL_HANDLE};VkFramebufferCreateInfo frame{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};frame.renderPass=m->renderPass;frame.attachmentCount=msaa?5u:3u;frame.pAttachments=views;frame.width=width;frame.height=height;frame.layers=1;check(vkCreateFramebuffer(m->device,&frame,nullptr,&m->framebuffer),"Create frame target");m->width=width;m->height=height;
 // Soft particles read the room's depth from the HDR target's alpha (not in VR, nor without HDR,
 // where the alpha is not depth): its copy, left shader-readable (a texel of it otherwise, never read).
 {const bool live=m->softDepthLive();m->makeImage(m->softDepth,live?width:1,live?height:1,1,m->sceneFormat,VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
  m->startUploadCommands();m->barrier(m->softDepth,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,0,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,1,m->uploadCommand);m->submitUploadCommands();}
 {VkDescriptorImageInfo image{m->sceneSampler,m->softDepth.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  for(int which=0;which<2;++which)for(auto set:which?m->captureSets:m->projectionSets){if(!set)continue;VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};write.dstSet=set;write.dstBinding=7;write.descriptorCount=1;write.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;write.pImageInfo=&image;vkUpdateDescriptorSets(m->device,1,&write,0,nullptr);}}
 if(m->postAvailable)for(auto* stage:{&m->occlusionStage,&m->shadowStage,&m->composeStage,&m->darkStage}){if(!stage->pass)continue;
  // What a lamp's shadow or a corner's shade looks like is settled in a few pixels' width anyway (compose blurs them both),
  // so a big picture asks for a quarter of them. A small one needs all it has.
  const bool halved=width>=1200&&(stage==&m->occlusionStage||stage==&m->shadowStage);const int stageWidth=halved?(width+1)/2:width,stageHeight=halved?(height+1)/2:height;
  if(stage==&m->occlusionStage||stage==&m->shadowStage)m->screenLightExtent={uint32_t(stageWidth),uint32_t(stageHeight)};
  m->makeImage(stage->image,stageWidth,stageHeight,1,m->sceneFormat,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
  VkFramebufferCreateInfo pfb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};pfb.renderPass=stage->pass;pfb.attachmentCount=1;pfb.pAttachments=&stage->image.view;pfb.width=uint32_t(stageWidth);pfb.height=uint32_t(stageHeight);pfb.layers=1;check(vkCreateFramebuffer(m->device,&pfb,nullptr,&stage->framebuffer),"Create post stage target");
 }
 if(m->postAvailable)for(int i=0;i<Impl::BloomLevels;++i){
  VkExtent2D size{uint32_t(std::max(1,width>>(i+1))),uint32_t(std::max(1,height>>(i+1)))};m->bloomExtents[size_t(i)]=size;
  for(auto* stage:{&m->bloomDown[size_t(i)],i<Impl::BloomLevels-1?&m->bloomUp[size_t(i)]:nullptr}){if(!stage)continue;
   m->makeImage(stage->image,int(size.width),int(size.height),1,m->sceneFormat,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
   VkFramebufferCreateInfo bfb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};bfb.renderPass=stage->pass;bfb.attachmentCount=1;bfb.pAttachments=&stage->image.view;bfb.width=size.width;bfb.height=size.height;bfb.layers=1;check(vkCreateFramebuffer(m->device,&bfb,nullptr,&stage->framebuffer),"Create bloom target");
  }
 }
 m->makeTaaTargets(width,height);
}
bool GpuRenderer::models(bool on){return std::exchange(m->modelFaces,on);}
void GpuRenderer::nextModule(){if(m->capturing)m->moduleBoundary=true;}
std::uint64_t GpuRenderer::opaqueWallCandidates(const std::array<float,6>& box)const{
 // Clip depth to the far side of the wall. Between the clipped near and
 // far depths the perspective factor is monotone. Projecting both ends
 // bounds every point of the box, even if it straddles the eye plane.
 const auto& eye=m->viewState;
 std::uint64_t mask=0;
 for(size_t i=0;i<m->solidWalls.size();++i){
  const auto& wall=m->solidWalls[i];
  const int a=wall[0]==wall[3]?0:wall[1]==wall[4]?1:2;
  const float d=wall[a]-eye[a];
  const float farZ=box[a+(d>0?3:0)]-eye[a];
  if(d>0?farZ<=d:farZ>=d)continue;
  const float nearZ=box[a+(d>0?0:3)]-eye[a];
  const float t0=d/farZ,t1=(d>0?nearZ>d:nearZ<d)?d/nearZ:1.f;
  bool overlap=true;
  for(int b:{(a+1)%3,(a+2)%3}){
   const float e=eye[b],lo=box[b]-e,hi=box[b+3]-e;
   // Leave the narrow test's inset untouched. An uncertain edge
   // merely sends more triangles through the original coverage test.
   if(e+std::min(lo*t0,lo*t1)>wall[b+3]||e+std::max(hi*t0,hi*t1)<wall[b]){overlap=false;break;}
  }
  if(overlap)mask|=1ull<<i;
 }
 return mask;
}
bool GpuRenderer::behindOpaqueWall(const std::array<float,6>& bounds,std::uint64_t candidates)const{
 const bool hidden=m->behindWall(bounds,candidates);
 static const bool verify=std::getenv("RM_VERIFY_WALL_MASKS")!=nullptr;
 if(verify&&candidates!=~0ull&&hidden!=m->behindWall(bounds))
  throw std::runtime_error("Filtered and full opaque-wall tests disagree");
 return hidden;
}
void GpuRenderer::addOpaqueWall(std::array<float,6> bounds){
 // Adjacent floor slabs often meet at a map boundary. Join only exact
 // rectangles with no gaps so a stairwell can never be filled in.
 if(bounds[2]==bounds[5]){
  for(size_t i=0;i<m->solidWalls.size();){
   const auto& other=m->solidWalls[i];
   if(other[2]==bounds[2]&&other[5]==bounds[5]){
    int join=-1;
    for(int a:{0,1}){
     int b=1-a;
     if(other[b]==bounds[b]&&other[b+3]==bounds[b+3]&&
        other[a]<=bounds[a+3]&&other[a+3]>=bounds[a])join=a;
    }
    if(join>=0){
     bounds[join]=std::min(bounds[join],other[join]);
     bounds[join+3]=std::max(bounds[join+3],other[join+3]);
     m->solidWalls.erase(m->solidWalls.begin()+i);i=0;continue;
    }
   }
   ++i;
  }
 }
 if(m->solidWalls.size()<48)m->solidWalls.push_back(bounds);
}
void GpuRenderer::setView(float x,float y,float z,float yaw,float pitch,float aspect,bool flashlight,float muzzleFlash,float elapsed){
 m->solidWalls.clear();
 float cy=std::cos(yaw),sy=std::sin(yaw),cp=std::cos(pitch),sp=std::sin(pitch);
 m->viewState={x,y,z,cy,sy,cp,sp,aspect,flashlight?1.f:0.f,muzzleFlash,elapsed,m->hdrScene?1.f:0.f};
}
void GpuRenderer::setPostProcessing(bool enabled,bool occlusionView){m->postEnabled=enabled;m->postDebugOcclusion=occlusionView;}
bool GpuRenderer::postProcessing()const{return m->postAvailable&&m->postEnabled;}
void GpuRenderer::setEditorFloors(const std::vector<EditorFloorView>& floors,Vec2 origin){
 std::fill(m->vrProjection.begin()+44,m->vrProjection.end(),0.f);
 if(floors.empty())return;
 m->vrProjection[44]=1;m->vrProjection[45]=origin.x;m->vrProjection[46]=origin.y;m->vrProjection[47]=float(std::min<size_t>(32,floors.size()));
 for(size_t i=0;i<std::min<size_t>(32,floors.size());++i){const auto& f=floors[i];size_t at=48+i*4;
  m->vrProjection[at]=f.bottom;m->vrProjection[at+1]=f.top;m->vrProjection[at+2]=f.opacity;
  for(size_t row=0;row<24;++row)m->vrProjection[176+i*24+row]=float(f.mask[row]&0xffffffu);}
}
void GpuRenderer::setCrispTexels(bool crisp){m->vrProjection[17]=crisp?1.f:0.f;}
void GpuRenderer::setRoomAlbedo(float reflectance){m->roomAlbedo=std::clamp(reflectance,-1.f,1.f);}
void GpuRenderer::setReferenceDisplay(bool enabled){g_referenceDisplay=enabled;}
void GpuRenderer::setTiltShift(bool enabled){m->tiltShift=enabled;}
void GpuRenderer::grabPresented(std::vector<std::uint32_t>* into){m->grab=into;}
void GpuRenderer::setLens(float depthOfField,float lensEffects){m->lensDepthOfField=std::clamp(depthOfField,0.f,2.f);m->lensEffects=std::clamp(lensEffects,0.f,2.f);}
void GpuRenderer::setTemporalAA(bool enabled){m->taaEnabled=enabled;if(!enabled)m->taaHistoryValid=false;}
void GpuRenderer::setFogLights(const std::array<float,16>& lights,const std::array<float,4>&powers,const std::array<Point3,4>& tones){std::copy(lights.begin(),lights.end(),m->viewState.begin()+12);std::copy(powers.begin(),powers.end(),m->vrProjection.begin()+20);for(size_t i=0;i<4;++i){m->vrProjection[28+i*4]=tones[i].x;m->vrProjection[29+i*4]=tones[i].y;m->vrProjection[30+i*4]=tones[i].z;}}
void GpuRenderer::setAtmosphere(const std::array<float,4>& atmosphere){std::copy(atmosphere.begin(),atmosphere.end(),m->viewState.begin()+28);}
bool GpuRenderer::staticCacheCurrent(int slot,std::uint64_t key)const{auto found=m->staticCaches.find(slot);return found!=m->staticCaches.end()&&found->second.key==key;}
bool GpuRenderer::hasStaticMesh(int slot)const{
 auto found=m->staticCaches.find(slot);return found!=m->staticCaches.end()&&found->second.buffer.handle;
}
bool GpuRenderer::drawCached(int slot){auto found=m->staticCaches.find(slot);if(found==m->staticCaches.end()||!found->second.buffer.handle||(m->capturing&&m->captureSlot==slot))return false;Impl::Batch marker{};marker.cache=true;marker.cacheSlot=slot;m->batches.push_back(marker);return true;}
bool GpuRenderer::beginStaticCache(int slot,std::uint64_t key){
 if(auto job=m->finishing.find(slot);job!=m->finishing.end()){if(job->second->cache->key==key){if(job->second->work.valid())job->second->work.wait();m->installFinished(slot);}else m->finishing.erase(job);}
 auto found=m->staticCaches.find(slot);
 if(found!=m->staticCaches.end()&&found->second.key==key){++m->cacheHits;Impl::Batch marker{};marker.cache=true;marker.cacheSlot=slot;m->batches.push_back(marker);return false;}
 auto&cache=m->staticCaches[slot];if(cache.shadowIndices.handle)m->shadowDirtyBounds.push_back(cache.bounds);m->retire(cache.buffer);m->retire(cache.shadowIndices);cache={};cache.key=key;
 if(auto kept=m->pendingCaches.find(slot);kept!=m->pendingCaches.end()){if(kept->second.key==key)cache=std::move(kept->second);m->pendingCaches.erase(kept);}
 m->captureSlot=slot;m->capturing=true;return true;
}
void GpuRenderer::pauseStaticCache(){
 if(!m->capturing||m->captureSlot<0)return;
 auto found=m->staticCaches.find(m->captureSlot);m->pendingCaches[m->captureSlot]=std::move(found->second);m->staticCaches.erase(found);
 m->capturing=false;m->captureSlot=-1;
}
bool GpuRenderer::cachePending(int slot,std::uint64_t key)const{auto found=m->pendingCaches.find(slot);return found!=m->pendingCaches.end()&&found->second.key==key;}
// The CPU half of finishing a capture: it reads only the cache and the casting table, so a worker may run it.
void GpuRenderer::Impl::sortStaticCache(StaticCache&cache,int slot,const std::unordered_map<std::uint64_t,bool>&casting,std::vector<uint32_t>&indices){
 std::vector<Vertex> sorted;std::vector<Impl::Batch> batches;
 if(onStillFaces){std::vector<StillFace> faces;const auto at=[&](uint32_t i)->const Vertex&{const size_t page=i/PageVertices;return page<cache.pages.size()?cache.pages[page][i%PageVertices]:cache.vertices[i-cache.pages.size()*PageVertices];};
  for(const auto& b:cache.batches){const auto solid=casting.find(b.material);if(b.actor||solid==casting.end()||!solid->second)continue;
   for(uint32_t i=b.start;i+2<b.start+b.count;i+=3){StillFace f;f.material=b.material;f.model=b.front||slot>=WorldChunkCapacity;for(int k=0;k<3;++k){const auto& v=at(i+uint32_t(k));f.p[k]={v.position[0],v.position[1],v.position[2]};f.uv[k]={v.uv[0],v.uv[1]};f.normal={v.worldNormal[0],v.worldNormal[1],v.worldNormal[2]};}faces.push_back(f);}}
  onStillFaces(slot,faces);}
 sorted.reserve(cache.pages.size()*PageVertices+cache.vertices.size());
 std::stable_sort(cache.batches.begin(),cache.batches.end(),[](const Impl::Batch&a,const Impl::Batch&b){return a.sortKey!=b.sortKey?a.sortKey<b.sortKey:a.front<b.front;});
 // Repeated modules on a regular axis share a vertex range. Compare *all*
 // vertex attributes so differing paint, ambient lighting, cut faces or UVs
 // keep their own draw. firstInstance encodes an axis and signed 1/4096 m
 // stride, with the bottom byte left for the instance number (scene.vert).
 auto matches=[&](const Range& r,uint32_t start,uint32_t& step){
  const auto* first=sorted.data()+r.start;const auto* next=sorted.data()+start;
  if(r.copies>=256||r.count<6)return false;
  if(!step){
   int axis=0;float delta=0;
   for(int k=0;k<3;++k){
    const float d=next->position[k]-first->position[k];
    if(std::abs(d)>std::abs(delta)){axis=k;delta=d;}
   }
   if(!std::isfinite(delta)||std::abs(delta)<.01f||std::abs(delta)>64)return false;
   step=(uint32_t(axis)<<29)|(uint32_t(std::lround(delta*4096)+1048576)<<8);
  }
  const int axis=int(step>>29);
  const float distance=float(int((step>>8)&0x1fffff)-1048576)*float(r.copies)/4096.f;
  for(uint32_t j=0;j<r.count;++j){
   if(first[j].position[3]!=1||first[j].worldNormal[3]<0)return false;
   for(int k=0;k<3;++k)if(std::abs(first[j].position[k]+(axis==k?distance:0.f)-next[j].position[k])>.00002f)return false;
   if(std::memcmp(reinterpret_cast<const char*>(first+j)+3*sizeof(float),
                  reinterpret_cast<const char*>(next+j)+3*sizeof(float),sizeof(Vertex)-3*sizeof(float)))return false;
  }
  return true;
 };
 for(auto batch:cache.batches){
  const auto oldStart=batch.start;batch.start=uint32_t(sorted.size());
  // Material batches can span pages. Their original offsets, order and
  // full vertex stream are retained for reflections and shadow casting.
  size_t cursor=oldStart,remaining=batch.count;
  while(remaining){
   const size_t page=cursor/PageVertices,offset=cursor%PageVertices;
   const auto& src=page<cache.pages.size()?cache.pages[page]:cache.vertices;
   const size_t count=std::min(remaining,PageVertices-offset);
   sorted.insert(sorted.end(),src.begin()+offset,src.begin()+offset+count);
   remaining-=count;cursor+=count;
  }
  if(!batches.empty()&&batches.back().material==batch.material&&batches.back().front==batch.front)batches.back().count+=batch.count;
  else {batch.firstRange=batch.endRange=uint32_t(cache.ranges.size());batches.push_back(batch);}
  auto& merged=batches.back();
  auto material=casting.find(batch.material);
  if(material==casting.end()||!material->second){cache.rigid=false;continue;}
  Range* r=nullptr;
  if(merged.endRange>merged.firstRange){
   auto& last=cache.ranges.back();uint32_t step=last.step;
   if(last.count==batch.count&&matches(last,batch.start,step)){
    last.step=step;++last.copies;r=&last;
   }
  }
  if(!r){
   cache.ranges.push_back({batch.start,batch.count});r=&cache.ranges.back();
   ++merged.endRange;
  }
  for(uint32_t j=batch.start;j<batch.start+batch.count;++j)if(sorted[j].worldNormal[3]<0){merged.loose=true;break;}
  for(uint32_t j=batch.start;j<batch.start+batch.count;++j){
   const auto& v=sorted[j];
   // Wind and billboard expansion can move a vertex outside its baked box.
   if(v.position[3]!=1||v.worldNormal[3]<0){r->bounds={-1e10f,-1e10f,-1e10f,1e10f,1e10f,1e10f};break;}
   for(int k=0;k<3;++k){r->bounds[k]=std::min(r->bounds[k],v.position[k]);r->bounds[k+3]=std::max(r->bounds[k+3],v.position[k]);}
  }
 }
 // Coalesce small consecutive ranges into spatial groups. The render loop
 // rejoins adjacent visible groups before issuing a draw.
 size_t write=0;
 for(auto& b:batches){
  const auto begin=b.firstRange;b.firstRange=uint32_t(write);
  for(auto i=begin;i<b.endRange;++i){
   auto& r=cache.ranges[i];
   // A pair of tiny panels costs more to split out than it saves.
   if(r.copies>1&&r.count*r.copies<192){r.count*=r.copies;r.copies=1;r.step=0;}
   if(write>b.firstRange&&r.copies==1){
    auto& prev=cache.ranges[write-1];
    if(prev.copies==1&&prev.count+r.count<=1536){
     prev.count+=r.count;
     for(int k=0;k<3;++k){prev.bounds[k]=std::min(prev.bounds[k],r.bounds[k]);prev.bounds[k+3]=std::max(prev.bounds[k+3],r.bounds[k+3]);}
     continue;
    }
   }
   cache.ranges[write++]=r;
  }
  b.endRange=uint32_t(write);
 }
 cache.ranges.resize(write);
 // A diagnostic for comparing real authored maps and the module test.
 static const bool trace=std::getenv("RM_TRACE_MODULES")!=nullptr;
 if(trace){
  size_t modules=0;for(const auto& r:cache.ranges)if(r.copies>1)modules+=r.copies;
  if(modules)std::ofstream("module-draws.txt",std::ios::app)<<slot<<" "<<modules<<" instanced modules\n";
 }
 cache.pages.clear();cache.vertices.swap(sorted);cache.batches.swap(batches);
 // The unsorted copy can be large. Release it before allocating shadow indices.
 std::vector<Vertex>().swap(sorted);
 std::vector<Batch>().swap(batches);
 if(cache.vertices.empty())return;
  // Shadow casters: opaque triangles sorted by 4 m cell, then material, so a
  // lamp face draws only the runs inside its range.
  struct Caster {uint64_t cell,material;uint32_t first;};std::vector<Caster> casters;casters.reserve(cache.vertices.size()/3);
  std::array<float,6> bounds{1e30f,1e30f,1e30f,-1e30f,-1e30f,-1e30f};
  for(const auto&batch:cache.batches){const auto found=casting.find(batch.material);if(found==casting.end())continue;const bool casts=found->second&&slot/WorldChunkCapacity!=46&&slot/WorldChunkCapacity!=48&&slot/WorldChunkCapacity!=50&&slot/WorldChunkCapacity<80; // 50: a far chunk (SoftwareRenderer::FarChunkCaches) casts no shadow
   for(uint32_t v=batch.start;v+2<batch.start+batch.count;v+=3){const Vertex*t=&cache.vertices[v];float center[3]{};
    if(cache.rigid)for(int c=0;c<3;++c)if(t[c].position[3]!=1||t[c].worldNormal[3]<0){cache.rigid=false;break;}
    for(int c=0;c<3;++c)for(int k=0;k<3;++k){float value=t[c].position[k];bounds[size_t(k)]=std::min(bounds[size_t(k)],value);bounds[size_t(k)+3]=std::max(bounds[size_t(k)+3],value);center[k]+=value/3.f;}
    if(!casts)continue;
    casters.push_back({Impl::shadowCellKey(int(std::floor(center[0]/4.f)),int(std::floor(center[1]/4.f)),int(std::floor(center[2]/4.f))),batch.material,v});
   }
  }
  std::sort(casters.begin(),casters.end(),[](const Caster&a,const Caster&b){return a.cell!=b.cell?a.cell<b.cell:a.material!=b.material?a.material<b.material:a.first<b.first;});
  indices.reserve(casters.size()*3);uint64_t runCell=~0ull;
  for(const auto&caster:casters){
   if(cache.shadowRuns.empty()||runCell!=caster.cell||cache.shadowRuns.back().material!=caster.material){cache.shadowRuns.push_back({caster.cell,caster.material,uint32_t(indices.size()),0,{1e30f,1e30f,1e30f},{-1e30f,-1e30f,-1e30f}});runCell=caster.cell;}
   auto&run=cache.shadowRuns.back();
   for(uint32_t c=0;c<3;++c){indices.push_back(caster.first+c);for(int k=0;k<3;++k){float value=cache.vertices[caster.first+c].position[k];run.lo[k]=std::min(run.lo[k],value);run.hi[k]=std::max(run.hi[k],value);}}
   run.count+=3;
  }
 cache.bounds=bounds;
}
// Which of a capture's materials cast shadows (the material table is the render thread's).
std::unordered_map<std::uint64_t,bool> GpuRenderer::Impl::castingMaterials(const StaticCache&cache){
 std::unordered_map<std::uint64_t,bool> casting;for(const auto&batch:cache.batches)if(const auto*material=findMaterial(batch.material))casting[batch.material]=!material->transparent&&!material->additive;return casting;
}
void GpuRenderer::Impl::uploadStaticCache(StaticCache&cache,const std::vector<uint32_t>&indices){
 if(cache.vertices.empty())return;
 size_t bytes=cache.vertices.size()*sizeof(Vertex);makeBuffer(cache.buffer,bytes,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,Room::Written);std::memcpy(cache.buffer.mapped,cache.vertices.data(),bytes);
 // The eye, reflection and shadow draws all use the uploaded buffer.
 // Never keep a second copy in system RAM for every resident room.
 std::vector<Vertex>().swap(cache.vertices);
 if(!indices.empty()){makeBuffer(cache.shadowIndices,indices.size()*4,VK_BUFFER_USAGE_INDEX_BUFFER_BIT,Room::Written);std::memcpy(cache.shadowIndices.mapped,indices.data(),indices.size()*4);}
 if(!indices.empty())shadowDirtyBounds.push_back(cache.bounds);   // what casts nothing spoils no shadow
}
void GpuRenderer::endStaticCache(bool draw){
 if(!m->capturing||m->captureSlot<0)return;
 int slot=m->captureSlot;auto&cache=m->staticCaches.at(slot);std::vector<uint32_t> indices;
 Impl::sortStaticCache(cache,slot,m->castingMaterials(cache),indices);
 m->capturing=false;m->captureSlot=-1;
 m->uploadStaticCache(cache,indices);
 if(!draw)return;
 Impl::Batch marker{};marker.cache=true;marker.cacheSlot=slot;m->batches.push_back(marker);
}
void GpuRenderer::endStaticCacheLater(){
 if(!m->capturing||m->captureSlot<0)return;
 const int slot=m->captureSlot;auto found=m->staticCaches.find(slot);
 auto job=std::make_unique<Impl::Finishing>();job->owner=m.get();job->cache=std::make_unique<Impl::StaticCache>(std::move(found->second));m->staticCaches.erase(found);
 m->capturing=false;m->captureSlot=-1;
 auto*cache=job->cache.get();auto*indices=&job->indices;
 job->work=std::async(std::launch::async,[cache,indices,slot,casting=m->castingMaterials(*cache)]{Impl::sortStaticCache(*cache,slot,casting,*indices);});
 m->finishing[slot]=std::move(job);
}
bool GpuRenderer::cacheFinishing(int slot,std::uint64_t key)const{auto found=m->finishing.find(slot);return found!=m->finishing.end()&&found->second->cache->key==key;}
bool GpuRenderer::pollStaticCache(int slot){
 auto found=m->finishing.find(slot);if(found==m->finishing.end())return false;
 auto&job=*found->second;if(!job.staged&&job.work.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
 if(job.staged){
  // Every byte is in a command buffer already recorded, ahead of any draw that could use it.
  if(job.copied<job.allBytes()){m->fillStages();return false;}
  std::vector<Vertex>().swap(job.cache->vertices);std::vector<uint32_t>().swap(job.indices);
  m->installFinished(slot);return true;
 }
 if(!job.copying){
  // Sorting has published an immutable stream. Never expose a partial
  // stream to a draw, including a draw made on a sudden camera turn.
  job.work.get();
  auto&cache=*job.cache;
  if(!cache.vertices.empty()){
   const VkBufferUsageFlags through=m->stagedStreams()?VkBufferUsageFlags(VK_BUFFER_USAGE_TRANSFER_DST_BIT):0;
   m->makeBuffer(cache.buffer,cache.vertices.size()*sizeof(Vertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|through,Impl::Room::Streamed);
   if(!job.indices.empty())m->makeBuffer(cache.shadowIndices,job.indices.size()*sizeof(uint32_t),VK_BUFFER_USAGE_INDEX_BUFFER_BIT|through,Impl::Room::Streamed);
   static const bool traceAllocation=std::getenv("RM_TRACE_CHUNKS")!=nullptr;
   if(traceAllocation)std::ofstream("stream-buffers.csv",std::ios::app)<<slot<<','<<cache.buffer.size<<','<<cache.buffer.pageCount<<','<<cache.shadowIndices.size<<','<<cache.shadowIndices.pageCount<<','<<streamPagesUsed()<<'\n';
   job.copying=true;
   if(!cache.buffer.mapped||(cache.shadowIndices.handle&&!cache.shadowIndices.mapped)){
    job.staged=true;m->fillStages();return false;}
   job.work=std::async(std::launch::async,[dst=&cache,indices=&job.indices]{
    std::memcpy(dst->buffer.mapped,dst->vertices.data(),dst->vertices.size()*sizeof(Vertex));
    if(!indices->empty())std::memcpy(dst->shadowIndices.mapped,indices->data(),indices->size()*sizeof(uint32_t));
    std::vector<Vertex>().swap(dst->vertices);
    std::vector<uint32_t>().swap(*indices);
   });
   return false;
  }
 }
 m->installFinished(slot);return true;
}
// Hand the next pieces to workers. They read the job's own vectors, which nothing touches until every piece has landed.
void GpuRenderer::Impl::fillStages(){
 for(auto&entry:finishing){auto*job=entry.second.get();if(!job->staged)continue;
  const VkDeviceSize split=job->vertexBytes(),all=job->allBytes();
  for(auto&s:stages){if(job->given>=all)break;if(s.state!=Stage::Free)continue;
   s.index=job->given>=split;const VkDeviceSize from=s.index?job->given-split:job->given;s.at=from;s.size=std::min(StageSlot,(s.index?all:split)-job->given);
   const char* source=(s.index?reinterpret_cast<const char*>(job->indices.data()):reinterpret_cast<const char*>(job->cache->vertices.data()))+from;
   char* into=static_cast<char*>(staging.mapped)+StageSlot*VkDeviceSize(&s-stages.data());
   s.job=job;s.state=Stage::Filling;job->given+=s.size;
   s.fill=std::async(std::launch::async,[into,source,size=size_t(s.size)]{std::memcpy(into,source,size);});}}
}
// One filled slot goes out with each frame, before anything is drawn.
void GpuRenderer::Impl::pumpStages(VkCommandBuffer cmd){
 if(!staging.handle)return;
 for(auto&s:stages){
  if(s.state!=Stage::Filling||!s.job||s.fill.wait_for(std::chrono::seconds(0))!=std::future_status::ready)continue;
  s.fill.get();auto&cache=*s.job->cache;const VkBuffer into=s.index?cache.shadowIndices.handle:cache.buffer.handle;
  VkBufferCopy copy{StageSlot*VkDeviceSize(&s-stages.data()),s.at,s.size};vkCmdCopyBuffer(cmd,staging.handle,into,1,&copy);
  VkBufferMemoryBarrier done{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};done.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;done.dstAccessMask=VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT|VK_ACCESS_INDEX_READ_BIT;
  done.srcQueueFamilyIndex=done.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;done.buffer=into;done.offset=s.at;done.size=s.size;
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,0,0,nullptr,1,&done,0,nullptr);
  s.job->copied+=s.size;s.job=nullptr;s.state=Stage::Flying;s.frame=frameIndex;break;}
 fillStages();
}
void GpuRenderer::Impl::installFinished(int slot){
 auto found=finishing.find(slot);auto job=std::move(found->second);finishing.erase(found);if(job->work.valid())job->work.get();
 // Wanted this instant with half of it still on the way (she turned round at the door): the CPU copy is whole, so it
 // goes up in one piece like anything baked on the spot, and the half-filled blocks wait out their fence.
 if(job->staged&&!job->cache->vertices.empty()){abandonStages(job.get());retire(job->cache->buffer);retire(job->cache->shadowIndices);job->copying=job->staged=false;}
 auto&cache=staticCaches[slot];if(cache.shadowIndices.handle)shadowDirtyBounds.push_back(cache.bounds);retire(cache.buffer);retire(cache.shadowIndices);
 cache=std::move(*job->cache);
 job->cache.reset(); // the live cache now owns both Vulkan allocations
 if(job->copying)shadowDirtyBounds.push_back(cache.bounds);
 else uploadStaticCache(cache,job->indices);
}
void GpuRenderer::setLamps(const std::vector<std::array<float,16>>&given,bool enabled,int detail){
 size_t count=std::min(given.size(),size_t(Impl::MaxLamps));
 // A lamp that has not got a centimetre from where it was last put is still there: a hung lamp's prop trembling a
 // fraction of a millimetre would otherwise rebuild the whole light grid, and redraw its shadows, every frame.
 // Held against the place last put, never the last frame's, so a slow swing still moves it, a centimetre at a time.
 std::vector<std::array<float,16>> input(given.begin(),given.begin()+std::ptrdiff_t(count));
 for(size_t i=0;i<count&&i<m->lamps.size();++i){const auto&old=m->lamps[i];bool same=true;
  for(size_t k=3;k<16&&same;++k)same=k==4||input[i][k]==old[k];
  if(same&&std::fabs(input[i][0]-old[0])<.01f&&std::fabs(input[i][1]-old[1])<.01f&&std::fabs(input[i][2]-old[2])<.01f)std::copy_n(old.begin(),3,input[i].begin());}
 uint64_t key=1469598103934665603ull;auto mix=[&](uint32_t value){key^=value;key*=1099511628211ull;};mix(enabled?1u:0u);mix(uint32_t(detail));mix(uint32_t(count));
 // Intensity is a record update, never shadow/grid identity. The lamp set
 // depends only on its pose, range and colour (plus renderer configuration).
 for(size_t i=0;i<count;++i)for(size_t k=0;k<16;++k)if(k!=4)mix(std::bit_cast<uint32_t>(input[i][k]));
 if(key==m->lampKey){
  bool changed=false;for(size_t i=0;i<count;++i)if(input[i][4]!=m->lamps[i][4]){
   m->lamps[i][4]=input[i][4];float intensity=input[i][4]*m->lampPowers[i];
   std::memcpy(m->lampData.data()+sizeof(Impl::LampHeader)+i*32+16,&intensity,4);changed=true;
  }
  if(changed)++m->lampPowerGeneration;return;
 }
  // A moving cab lamp or a streamed neighbour must not invalidate every
  // unchanged shadow slot. Reusing its exact source at the same atlas index
  // keeps nearby lighting steady while changed sources are redrawn.
  std::vector<uint8_t> dirty(count,uint8_t(2)),face(count,uint8_t(0));
  if(enabled==m->pixelLighting)for(size_t i=0;i<count&&i<m->lamps.size()&&i<m->lampDirty.size();++i){
   bool same=true;for(size_t k=0;k<16;++k)if(k!=4&&input[i][k]!=m->lamps[i][k]){same=false;break;}
   if(same){dirty[i]=m->lampDirty[i];if(i<m->lampFace.size())face[i]=m->lampFace[i];}
  }
  m->lampKey=key;m->pixelLighting=enabled;m->lamps.assign(input.begin(),input.begin()+std::ptrdiff_t(count));m->lampDirty=std::move(dirty);m->lampFace=std::move(face);m->lampPowers.assign(count,1.f);
 if(enabled&&int(count)>m->shadowCapacity)m->createShadowAtlas(int((count+15)/16*16));
 // World-space grid; each cell keeps the 16 lamps that can light it most.
 Impl::LampHeader header{};header.flags[0]=enabled?1:0;header.flags[1]=detail;header.size[3]=int(count);
 std::vector<uint32_t> cells;
 if(count){
  float lo[3]={1e30f,1e30f,1e30f},hi[3]={-1e30f,-1e30f,-1e30f};
  for(size_t i=0;i<count;++i)for(int k=0;k<3;++k){lo[k]=std::min(lo[k],input[i][size_t(k)]-input[i][3]);hi[k]=std::max(hi[k],input[i][size_t(k)]+input[i][3]);}
  float cell=4.f;int dims[3];
  for(;;){for(int k=0;k<3;++k)dims[k]=std::max(1,int(std::ceil((hi[k]-lo[k])/cell)));if(int64_t(dims[0])*dims[1]*dims[2]<=Impl::MaxLampCells)break;cell*=1.25f;}
  for(int k=0;k<3;++k){header.origin[k]=lo[k];header.size[k]=dims[k];}header.origin[3]=cell;
  std::vector<std::vector<std::pair<float,uint32_t>>> candidates(size_t(dims[0])*dims[1]*dims[2]);
  for(size_t i=0;i<count;++i){const auto&lamp=input[i];float range=lamp[3];int first[3],last[3];
   for(int k=0;k<3;++k){first[k]=std::clamp(int(std::floor((lamp[size_t(k)]-range-lo[k])/cell)),0,dims[k]-1);last[k]=std::clamp(int(std::floor((lamp[size_t(k)]+range-lo[k])/cell)),0,dims[k]-1);}
   for(int z=first[2];z<=last[2];++z)for(int y=first[1];y<=last[1];++y)for(int x=first[0];x<=last[0];++x){
    int c[3]={x,y,z};float d2=0;for(int k=0;k<3;++k){float a=lo[k]+c[k]*cell,b=a+cell,v=std::clamp(lamp[size_t(k)],a,b)-lamp[size_t(k)];d2+=v*v;}
    if(d2>=range*range)continue;float t=1.f-d2/(range*range);
    candidates[size_t((z*dims[1]+y)*dims[0]+x)].push_back({lamp[4]*3.2f*t*t/(1.f+d2*.12f),uint32_t(i+1)});
   }
  }
  cells.assign(candidates.size()*Impl::LampsPerCell,0);
  for(size_t c=0;c<candidates.size();++c){auto&list=candidates[c];
   std::sort(list.begin(),list.end(),[](const auto&a,const auto&b){return a.first>b.first;});
   for(size_t k=0;k<list.size()&&k<size_t(Impl::LampsPerCell);++k)cells[c*Impl::LampsPerCell+k]=list[k].second;
  }
 }
 m->lampData.assign(sizeof(header)+size_t(Impl::MaxLamps)*32+cells.size()*4,0);
 std::memcpy(m->lampData.data(),&header,sizeof(header));
 // The colour slots carry the final tone (blackbody x tint x gel), not kelvin and tint.
 for(size_t i=0;i<count;++i){auto tone=lampToneSlots(WorldLight::tone(input[i][5],input[i][6],{input[i][13],input[i][14],input[i][15]}),std::fabs(input[i][7]));float record[8]={input[i][0],input[i][1],input[i][2],input[i][3],input[i][4],enabled&&input[i][7]>0&&int(i)<m->shadowCapacity?float(i):-1.f,tone[0],tone[1]};std::memcpy(m->lampData.data()+sizeof(header)+i*32,record,32);}
 if(!cells.empty())std::memcpy(m->lampData.data()+sizeof(header)+size_t(Impl::MaxLamps)*32,cells.data(),cells.size()*4);
 ++m->lampGeneration;
}
void GpuRenderer::setLampCasts(const std::vector<std::uint8_t>& casts){m->lampCasts=casts;m->casters.clear();m->castList.clear();for(size_t i=0;i<casts.size();++i)if(m->castingLamp(i))m->castList.push_back(i);}
bool GpuRenderer::shadowsNear(Point3 at,float radius)const{
 for(size_t i:m->castList){const auto& l=m->lamps[i];const float dx=l[0]-at.x,dy=l[1]-at.y,dz=l[2]-at.z,reach=l[3]+radius;if(dx*dx+dy*dy+dz*dz<reach*reach)return true;}
 return false;}
void GpuRenderer::castShadow(const MeshTriangle& face,Vec2 origin){for(const auto& v:face.v)m->casters.push_back({{v.p.x+origin.x,v.p.y+origin.y,v.p.z,1.f}});}
void GpuRenderer::setLampPowers(const std::vector<float>& powers){
 size_t count=std::min({powers.size(),m->lamps.size(),m->lampPowers.size()});bool changed=false;
 for(size_t i=0;i<count;++i){float power=std::clamp(powers[i],0.f,1.f);if(power==m->lampPowers[i])continue;
  m->lampPowers[i]=power;float intensity=m->lamps[i][4]*power;std::memcpy(m->lampData.data()+sizeof(Impl::LampHeader)+i*32+16,&intensity,4);changed=true;}
 if(changed)++m->lampPowerGeneration;
}
void GpuRenderer::setGrade(float strength){g_gradeStrength=std::isfinite(strength)?std::clamp(strength,0.f,1.f):1.f;}
void GpuRenderer::setDarkVision(float amount,float adapted,float shimmer,float seconds){m->darkVision={amount,adapted,shimmer,seconds};}
DarkMeter GpuRenderer::darkMeter()const{return m->meter;}
void GpuRenderer::setDarkness(float darkness,float muzzleFalloff,const std::array<electric::Flash,4>& flashes,float residue){
 m->darkness=std::clamp(darkness,0.f,1.f);m->vrProjection[24]=std::max(1.f-m->darkness,std::clamp(residue,0.f,1.f));m->vrProjection[25]=muzzleFalloff;
 for(size_t i=0;i<flashes.size();++i){const auto&f=flashes[i];float*at=m->weaponFlashes.data()+i*4,*tone=at+16;at[0]=f.at.x;at[1]=f.at.y;at[2]=f.at.z;at[3]=f.strength;tone[0]=f.tone.x;tone[1]=f.tone.y;tone[2]=f.tone.z;tone[3]=f.reach;}
}
std::uint64_t GpuRenderer::shadowFacesDrawn()const{return m->shadowFacesDrawn;}
void GpuRenderer::setSun(const std::array<float,56>&sun){m->sunData=sun;}
void GpuRenderer::setViewFade(float start,float end,bool voidTone,float skyBall){m->viewFade[3]=skyBall;m->viewFade[0]=start;m->viewFade[1]=end;m->viewFade[2]=voidTone?1.f:0.f;}
void GpuRenderer::setSkyAmbient(float r,float g,float b,bool on,float exposure){m->skyAmbient[0]=r;m->skyAmbient[1]=g;m->skyAmbient[2]=b;m->skyAmbient[3]=on?1.f:0.f;m->skyExposure=std::clamp(exposure,.1f,1.f);}
void GpuRenderer::setSkyStyle(int style){m->skyStyle=style;}
void GpuRenderer::setStorm(float storm){m->storm=int(std::clamp(storm,0.f,1.f)*1000.f);}
void GpuRenderer::setLodTag(const LodTag* tag){m->lodTag=tag;}
void GpuRenderer::setPlantTag(int slot){m->plantSlot=slot;}
void GpuRenderer::setWater(const std::vector<std::array<float,16>>& basins,float over,int in,const std::vector<std::array<float,8>>& dry,const std::vector<std::array<float,8>>& windows){
 auto&w=m->waterRows;for(size_t i=0;i<w.size();++i)if(i!=1&&(i<4||i>7))w[i]=0;const size_t n=std::min(basins.size(),size_t(MaxBasins));w[0]=float(n);w[2]=over;w[8]=float(in);for(size_t i=0;i<n;++i)if(basins[i][7]>16383.5f)w[11]=1;
 for(size_t i=0;i<n;++i)std::copy(basins[i].begin(),basins[i].end(),w.begin()+16+i*16);
 const size_t rooms=std::min(dry.size(),size_t(MaxDry));w[9]=float(rooms);for(size_t i=0;i<rooms;++i)std::copy(dry[i].begin(),dry[i].end(),w.begin()+16+MaxBasins*16+i*8);
 const size_t panes=std::min(windows.size(),size_t(MaxSeaWindows));w[10]=float(panes);for(size_t i=0;i<panes;++i)std::copy(windows[i].begin(),windows[i].end(),w.begin()+16+MaxBasins*16+MaxDry*8+i*8);}
void GpuRenderer::setWaves(const std::int16_t* rgba,std::uint64_t serial,int n,float cell,float x,float y){
 auto&w=m->waterRows;w[1]=rgba&&m->wavesReady?1.f:0.f;w[4]=x;w[5]=y;w[6]=cell;w[7]=float(n);
 if(w[1]>0&&serial!=m->waveSerial){m->waveSerial=serial;m->waveTexels.assign(rgba,rgba+size_t(n)*n*4);m->wavesDue=true;}}
void GpuRenderer::setColouredGlass(const std::vector<glasslight::Pane>& panes){
 if(panes.empty()&&!m->glassTable)return; // most maps, for their whole lives
 uint64_t key=1469598103934665603ull^m->lampKey;auto mix=[&](float v){key^=std::bit_cast<uint32_t>(v);key*=1099511628211ull;};
 for(const auto& p:panes){for(float v:{p.at.x,p.at.y,p.at.z,p.half.x,p.half.y,p.half.z,p.c,p.s,p.left})mix(v);mix(float(int(p.glaze)));mix(float(p.colour));}
 if(m->glassTable&&key==m->glassKey)return;m->glassKey=key;if(!m->glassTable)m->glassTable=std::make_unique<glasslight::Table>();
 glasslight::fill(*m->glassTable,panes,m->lamps);++m->glassGeneration;}
void GpuRenderer::setPlants(const float* data,size_t floats){m->plantData.assign(data,data+std::min(floats,Impl::PlantBytes/4));}
namespace {
// Who gives up a slot when there are more maps about than slots. They used to go to whoever was drawn first, which is map
// order, so with nine maps loaded the one that got no light at all could be the one you were standing in. A slot nobody used
// last frame goes first, oldest first; after that the farthest goes, and only to something nearer, or the two would swap
// (and upload) every frame until the heat death of the graphics card.
template<class Slots> int nearestWins(const Slots& slots,std::uint64_t frame,float away){
 int best=-1;std::uint64_t oldest=~0ull;
 for(size_t i=0;i<slots.size();++i)if(slots[i].used+1<frame&&slots[i].used<oldest){oldest=slots[i].used;best=int(i);}
 if(best>=0)return best;
 float farthest=away+1.f;for(size_t i=0;i<slots.size();++i)if(slots[i].away>farthest){farthest=slots[i].away;best=int(i);}
 return best;}
}
void GpuRenderer::setLivePaint(bool on){if(m->livePaint==on)return;m->livePaint=on;
 // Play while something is still creeping up a wall: it is done now.
 for(auto& s:m->probeSlots)if(!on&&m->paint[size_t(&s-m->probeSlots.data())].moving)s.ground=0;
 if(!on)forgetLivePaint();}
void GpuRenderer::forgetLivePaint(){for(auto& p:m->paint)p=Impl::LivePaint{};}
bool GpuRenderer::livePaintMoving()const{for(const auto& p:m->paint)if(p.moving)return true;return false;}
void GpuRenderer::useProbes(int level,const ProbeBake* bake,std::uint64_t key,Vec2 offset){
 if(!bake||bake->volume.empty()||!m->irradianceAtlas.handle)return;const auto&v=bake->volume;
 int slot=-1;for(int i=0;i<Impl::ProbeSlots;++i)if(m->probeSlots[size_t(i)].level==level){slot=i;break;}
 const float ex=m->viewState[0],ey=m->viewState[1];
 const float bx=v.origin.x+offset.x,by=v.origin.y+offset.y,away=std::hypot(std::max({bx-ex,0.f,ex-bx-24.f}),std::max({by-ey,0.f,ey-by-24.f}));
 if(slot<0)slot=nearestWins(m->probeSlots,m->probeFrame,away);
 if(slot<0)return;
 auto&s=m->probeSlots[size_t(slot)];s.away=away;
 if(s.level!=level||s.key!=key){m->uploadIrradiance(slot,v);s.level=level;s.key=key;s.ground=0;}
 auto& paint=m->paint[size_t(slot)];
 if(s.ground!=bake->ground.stamp){const auto& g=bake->ground;m->uploadWetness(slot,g.wet.texels);s.ground=g.stamp;
  // Somebody is painting this map and we have seen it before: start from what is on the screen.
  if(m->livePaint&&paint.level==level){paint.target=g;paint.moving=true;paint.at=std::max(paint.at,livePaintClock()-.1);}
  else{m->uploadGround(slot,g,31);s.weather=g.weather.flags;s.weatherSpan=g.weather.packed();paint=Impl::LivePaint{};if(m->livePaint){paint.level=level;paint.shown=g;}}}
 if(paint.moving&&paint.level==level){const double now=livePaintClock();const float dt=float(std::clamp(now-paint.at,0.,.1));
  if(dt>0){paint.at=now;auto& a=paint.shown;const auto& b=paint.target;const int flags=a.weather.flags|b.weather.flags;int what=0;if(b.weather.flags&2&&(a.weather.low!=b.weather.low||a.weather.high!=b.weather.high)){a.weather.refit(b.weather.low,b.weather.high);what=16;}
   what|=growToward(a.wear,b.wear,dt)?1:0;what|=growToward(a.wallGrowth,b.wallGrowth,dt)?2:0;what|=growToward(a.roots,b.roots,dt)?4:0;
   what|=growToward(a.weather.floor,b.weather.floor,dt)?8:0;what|=growToward(a.weather.walls,b.weather.walls,dt)?16:0;
   a.weather.flags=what?flags:b.weather.flags;s.weather=a.weather.flags;s.weatherSpan=a.weather.packed();if(what)m->uploadGround(slot,a,what);else{a=b;paint.moving=false;}}}
 s.origin[0]=v.origin.x+offset.x;s.origin[1]=v.origin.y+offset.y;s.origin[2]=v.origin.z;s.cellZ=v.cellZ;s.layers=std::clamp(v.nz,1,Impl::ProbeAtlasDepth);
 if(s.used!=m->probeFrame){s.used=m->probeFrame;m->activeProbes.push_back(slot);}
 for(size_t i=0;i<bake->reflections.size();++i){
  const std::uint64_t probeKey=key^(0x9e3779b97f4a7c15ull*(i+1));int r=-1;
  for(int j=0;j<Impl::MaxReflections;++j)if(m->reflectionSlots[size_t(j)].key==probeKey&&m->reflectionSlots[size_t(j)].level==level){r=j;break;}
  const auto& at=bake->reflections[i].position;const float distant=std::hypot(at.x+offset.x-ex,at.y+offset.y-ey);
  // A metre of grace stops two probes trading a slot as you walk; a still picture takes the nearest, or it depends on the last one.
  if(r<0)r=nearestWins(m->reflectionSlots,m->probeFrame,m->surface?distant:distant-1.f);
  if(r<0)continue;
  auto&q=m->reflectionSlots[size_t(r)];if(q.key!=probeKey||q.level!=level){q=Impl::ReflectionSlot{};q.key=probeKey;q.level=level;}
  q.away=distant;const auto&p=bake->reflections[i];const float values[9]={p.position.x+offset.x,p.position.y+offset.y,p.position.z,p.lo.x+offset.x,p.lo.y+offset.y,p.lo.z,p.hi.x+offset.x,p.hi.y+offset.y,p.hi.z};
  std::copy(values,values+9,q.probe);
  q.used=m->probeFrame;if(std::find(m->activeReflections.begin(),m->activeReflections.end(),r)==m->activeReflections.end())m->activeReflections.push_back(r);
 }
}
bool GpuRenderer::reflectionsPending()const{if(!m->reflectionsReady)return false;for(int r:m->activeReflections)if(m->reflectionSlots[size_t(r)].bounces<2)return true;return false;}
std::uint64_t GpuRenderer::reflectionCaptures()const{return m->reflectionCaptures;}

// Diagnostics: the three cascade depth maps as 8-bit PGMs plus their fit.
void GpuRenderer::saveSunCascades(const char* prefix){
 if(!m->sunAtlas.handle)return;vkDeviceWaitIdle(m->device);for(int i=0;i<Impl::FrameCount;++i)m->frameInFlight[i]=false;
 size_t bytes=size_t(Impl::SunSize)*Impl::SunSize*2;if(m->readback.size<bytes){m->destroy(m->readback);m->makeBuffer(m->readback,bytes,VK_BUFFER_USAGE_TRANSFER_DST_BIT);}
 std::ofstream info(std::string(prefix)+"-fit.txt");for(int c=0;c<Impl::SunCascades;++c){const float*k=m->sunData.data()+8+c*16;info<<"cascade "<<c<<" origin "<<k[0]<<','<<k[1]<<','<<k[2]<<" texel "<<k[3]<<" right "<<k[4]<<','<<k[5]<<','<<k[6]<<" 1/r "<<k[7]<<" up "<<k[8]<<','<<k[9]<<','<<k[10]<<" forward "<<k[12]<<','<<k[13]<<','<<k[14]<<" 1/f "<<k[15]<<'\n';}
 info<<"sun "<<m->sunData[0]<<','<<m->sunData[1]<<','<<m->sunData[2]<<" intensity "<<m->sunData[3]<<'\n';
 for(int c=0;c<Impl::SunCascades;++c){
  m->startUploadCommands();
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};b.oldLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=m->sunAtlas.handle;b.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,uint32_t(c),1};b.srcAccessMask=VK_ACCESS_SHADER_READ_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
  vkCmdPipelineBarrier(m->uploadCommand,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
  VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_DEPTH_BIT,0,uint32_t(c),1};copy.imageExtent={Impl::SunSize,Impl::SunSize,1};
  vkCmdCopyImageToBuffer(m->uploadCommand,m->sunAtlas.handle,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,m->readback.handle,1,&copy);
  VkBufferMemoryBarrier host{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;host.srcQueueFamilyIndex=host.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;host.buffer=m->readback.handle;host.size=VK_WHOLE_SIZE;
  vkCmdPipelineBarrier(m->uploadCommand,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&host,0,nullptr);
  std::swap(b.oldLayout,b.newLayout);std::swap(b.srcAccessMask,b.dstAccessMask);vkCmdPipelineBarrier(m->uploadCommand,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,0,nullptr,0,nullptr,1,&b);
  m->submitUploadCommands();
  std::ofstream file(std::string(prefix)+"-"+std::to_string(c)+".pgm",std::ios::binary);file<<"P5\n"<<Impl::SunSize<<' '<<Impl::SunSize<<"\n255\n";
  auto* depth=static_cast<const uint16_t*>(m->readback.mapped);for(size_t i=0;i<size_t(Impl::SunSize)*Impl::SunSize;++i)file.put(char(depth[i]>>8));
 }
}
void GpuRenderer::drawAllShadowsNext(){m->firstLampShadowFrame=true;}
bool GpuRenderer::shadowsPending()const{
 if(!m->pixelLighting)return false;
 for(size_t i=0;i<std::min(m->lampDirty.size(),size_t(m->shadowCapacity));++i)if(m->lampDirty[i]&&m->lamps[i][7]>0)return true;
 return false;
}
bool GpuRenderer::streamsUnderway()const{for(const auto&entry:m->finishing)if(entry.second->staged&&entry.second->copied>0)return true;return false;}
std::size_t GpuRenderer::streamPagesUsed()const{std::size_t used=0;for(const auto&block:m->streamBlocks)used+=size_t(std::count(block.used.begin(),block.used.end(),(unsigned char)1));return used;}
bool GpuRenderer::useStagedStreams(){if(m->streamBlocks.empty())m->reserveStreamMemory(true);return m->stagedStreams();}
void GpuRenderer::clearStaticCaches(){for(auto&entry:m->staticCaches){if(entry.second.shadowIndices.handle)m->shadowDirtyBounds.push_back(entry.second.bounds);m->retire(entry.second.buffer);m->retire(entry.second.shadowIndices);}m->staticCaches.clear();m->pendingCaches.clear();m->finishing.clear();m->capturing=false;m->captureSlot=-1;}
// One slot's cache goes (its owner drew nothing there this frame): the shadow passes walk every cache, so a
// cache left behind kept casting the shadow of what had gone.
// RM_STRAY: what is in every baked mesh, one line a slot, so a picture with a stranger in it can be laid beside one without.
void GpuRenderer::dumpStaticCaches(const std::string&path)const{
 std::ofstream out(path);std::vector<int> slots;for(const auto&entry:m->staticCaches)slots.push_back(entry.first);std::sort(slots.begin(),slots.end());
 for(int slot:slots){const auto&c=m->staticCaches.at(slot);if(!c.buffer.handle)continue;size_t vertices=0,instanced=0;std::uint64_t places=0;
  for(const auto&b:c.batches)vertices+=b.count;for(const auto&r:c.ranges)if(r.copies>1)instanced+=r.copies;
  const auto*v=static_cast<const Vertex*>(c.buffer.mapped);
  if(v)for(size_t i=0;i<vertices;++i){std::uint64_t h=1469598103934665603ull;for(int k=0;k<3;++k){h^=std::bit_cast<std::uint32_t>(v[i].position[k]);h*=1099511628211ull;}places+=h;}
  out<<slot/WorldChunkCapacity<<' '<<slot%WorldChunkCapacity<<' '<<vertices<<' '<<c.batches.size()<<' '<<instanced<<' '<<std::hex<<places<<std::dec;for(float b:c.bounds)out<<' '<<b;out<<'\n';}
 size_t loose=0;for(const auto&b:m->batches)if(!b.cache&&!b.clear)loose+=b.count;out<<"loose "<<loose<<'\n';
}
void GpuRenderer::dropStaticCache(int slot){if(m->capturing&&m->captureSlot==slot)return;auto found=m->staticCaches.find(slot);if(found==m->staticCaches.end())return;
 auto&cache=found->second;if(cache.shadowIndices.handle)m->shadowDirtyBounds.push_back(cache.bounds);m->retire(cache.buffer);m->retire(cache.shadowIndices);m->staticCaches.erase(found);}
std::uint64_t GpuRenderer::staticCacheHits()const{return m->cacheHits;}
std::array<std::uint64_t,12> GpuRenderer::drawStatistics()const{return m->drawStats;}
std::array<double,3> GpuRenderer::finishTimes()const{return m->finishMs;}
void GpuRenderer::clearDepth(){m->batches.push_back({0,0,0,true});m->renderingViewmodel=true;}
int GpuRenderer::beginActor(const std::array<Point3,6>& normals,const std::array<float,6>& brightness,const std::array<SoftwareRenderer::NormalLighting,6>& lights,Vec2 origin,Vec2 eye,Point3 center,bool blended,bool filmPortrait){
 if(m->capturing||m->actorLights.size()>=MaxGpuActors)return -1;
 ActorLighting record{};record.originEye={origin.x,origin.y,eye.x,eye.y};
 for(size_t side=0;side<6;++side){auto n=normals[side];record.normalBrightness[side]={n.x,n.y,n.z,brightness[side]};
  const auto&source=lights[side];auto a=source.directions[0],b=source.directions[1],normal=source.surfaceNormal;
  record.light0[side]={a.x,a.y,a.z,source.weights[0]};record.light1[side]={b.x,b.y,b.z,source.weights[1]};record.surfaceNormal[side]={normal.x,normal.y,normal.z,0};
 }
 // Lighting reads only the XYZ surface normal. Its spare W lanes retain the
 // full-float body center without changing the ordinary scene shader's ABI.
 record.surfaceNormal[0][3]=center.x;record.surfaceNormal[1][3]=center.y;record.surfaceNormal[2][3]=center.z;
 // A model's rounded faces take a share of every side they turn to (ExteriorLighting.h); a body's take the nearest one.
 record.surfaceNormal[3][3]=blended?1.f:0.f;
 // Only Filmmaker can opt a character into camera-facing lighting.
 record.surfaceNormal[4][3]=filmPortrait?1.f:0.f;
 int index=int(m->actorLights.size());m->actorLights.push_back(record);return index;
}
std::array<std::uint64_t,3> GpuRenderer::actorStatistics()const{return {m->actorLights.size(),m->actorTriangles,m->actorEmitHits};}
void GpuRenderer::setActorEmitCaching(bool enabled){m->actorEmitCaching=enabled;if(!enabled){m->actorEmitCaches.clear();m->actorEmitHits=0;}}
void GpuRenderer::clearActorEmitCache(){m->actorEmitCaches.clear();m->actorEmitHits=0;}
bool GpuRenderer::replayActorEmit(std::uint64_t slot,std::uint64_t identity,int actor){
 if(!m->actorEmitCaching||actor<0)return false;
 auto found=m->actorEmitCaches.find(slot);if(found==m->actorEmitCaches.end()||found->second.identity!=identity||found->second.triangles.empty())return false;
 uint32_t base=uint32_t(m->actorVertices.size());
 m->actorVertices.resize(base+found->second.triangles.size());
 std::memcpy(m->actorVertices.data()+base,found->second.triangles.data(),found->second.triangles.size()*sizeof(ActorTriangle));
 for(size_t i=0;i<found->second.triangles.size();++i)m->actorVertices[base+i].actor=float(actor);
 for(const auto&batch:found->second.batches){
  uint32_t start=base+batch.start;
  if(!m->batches.empty()&&!m->batches.back().clear&&!m->batches.back().cache&&m->batches.back().actor&&m->batches.back().material==batch.material)m->batches.back().count+=batch.count;
  else m->batches.push_back({batch.material,start,batch.count,false,false,-1,batch.sortKey,true});
 }
 m->actorTriangles+=found->second.triangles.size();++m->actorEmitHits;return true;
}
std::uint32_t GpuRenderer::actorEmitPosition()const{return std::uint32_t(m->actorVertices.size());}
void GpuRenderer::commitActorEmit(std::uint64_t slot,std::uint64_t identity,std::uint32_t startTriangle){
 if(!m->actorEmitCaching||startTriangle>m->actorVertices.size())return;
 if(startTriangle==m->actorVertices.size()){m->actorEmitCaches.erase(slot);return;}
 if(m->actorEmitCaches.size()>=512&&!m->actorEmitCaches.count(slot))m->actorEmitCaches.clear();
 auto&entry=m->actorEmitCaches[slot];
 // Moving poses cannot replay their predecessor. Admit only after the same
 // identity repeats; preserve vector capacity instead of allocating/copying
 // a full body on every frame of an animation that never hits this cache.
 if(entry.identity!=identity){entry.identity=identity;entry.triangles.clear();entry.batches.clear();return;}
 entry.batches.clear();
 entry.triangles.assign(m->actorVertices.begin()+startTriangle,m->actorVertices.end());
 for(auto&tri:entry.triangles)tri.actor=0;
 for(const auto&batch:m->batches){
  if(!batch.actor||batch.clear||batch.cache||batch.start+batch.count<=startTriangle)continue;
  uint32_t begin=batch.start<startTriangle?startTriangle:batch.start;
  uint32_t end=batch.start+batch.count;if(end<=begin)continue;
  entry.batches.push_back({batch.material,batch.sortKey,begin-startTriangle,end-begin});
 }
}
GpuRenderer::ActorMaterial GpuRenderer::prepareActorMaterial(const SoftwareRenderer::Texture&texture,float emissionScale){
 uint64_t key;uint32_t sortKey;
 if(texture.pixels.size()>1&&m->lastPixels==texture.pixels.data()&&m->lastGeneration==texture.generation.value){key=m->lastMaterial;sortKey=m->lastSort;}
 else{key=m->material(texture);sortKey=m->materials.at(key).sortKey;m->lastPixels=texture.pixels.data();m->lastGeneration=texture.generation.value;m->lastMaterial=key;m->lastSort=sortKey;}
 return {key,sortKey,texture.emission.empty()?0.f:emissionScale,(!texture.normalLevels.empty()?1.f:texture.glossStrength>0?0.f:-1.f)+(texture.surfaceMap.empty()||(texture.normalLevels.empty()&&texture.glossStrength<=0)?0.f:2.f),texture.parallaxScale,(texture.liquid?3.f:texture.transparent?2.f:texture.additive?1.f:0.f)+texture.glossStrength};
}
void GpuRenderer::submitActor(const MeshVertex&a,const MeshVertex&b,const MeshVertex&c,int actor,const ActorMaterial&material){
 uint32_t start=uint32_t(m->actorVertices.size());
 auto&common=m->actorVertices.emplace_back();
 common.settings[0]=material.emission;common.settings[1]=material.normal;common.settings[2]=material.parallax;common.settings[3]=material.surface;common.actor=float(actor);common.light=1.f;
 const MeshVertex* points[]={&a,&b,&c};
 for(size_t i=0;i<3;++i){const auto&v=*points[i];auto&out=common.position[i];out[0]=v.p.x;out[1]=v.p.y;out[2]=v.p.z;out[3]=v.light;common.uv[i][0]=v.u;common.uv[i][1]=v.v;}
 if(!m->batches.empty()&&!m->batches.back().clear&&!m->batches.back().cache&&m->batches.back().actor&&m->batches.back().material==material.key)++m->batches.back().count;
 else m->batches.push_back({material.key,start,1,false,false,-1,material.sortKey,true});
 ++m->actorTriangles;
}
GpuRenderer::ActorStream GpuRenderer::beginActorStream(size_t maximum){
 uint32_t start=uint32_t(m->actorVertices.size());m->actorVertices.resize(size_t(start)+maximum);
 return {std::span<ActorTriangle>(m->actorVertices.data()+start,maximum),start};
}
void GpuRenderer::actorStreamRun(uint32_t start,uint32_t count,const ActorMaterial&material){
 if(!count)return;
 if(!m->batches.empty()&&!m->batches.back().clear&&!m->batches.back().cache&&m->batches.back().actor&&m->batches.back().material==material.key)m->batches.back().count+=count;
 else m->batches.push_back({material.key,start,count,false,false,-1,material.sortKey,true});
}
void GpuRenderer::endActorStream(const ActorStream&stream,uint32_t count){
 m->actorVertices.resize(size_t(stream.start)+count);m->actorTriangles+=count;
}
bool GpuRenderer::seesThrough()const{static const bool allowed=!std::getenv("RM_NO_SOFT_DEPTH");return allowed&&m->softDepthLive()&&m->softDepth.handle&&m->passOpaque;}
void GpuRenderer::submit(MeshVertex a,MeshVertex b,MeshVertex c,const SoftwareRenderer::Texture&texture,float light,const std::array<Point3,2>&directions,const std::array<float,2>&weights,float flatResponse,bool normals,float emissionScale,float dissolve,const std::array<float,3>* bounceAir,const SoftwareRenderer::CardLook* card){
 uint64_t key;uint32_t sortKey;
 if(texture.pixels.size()>1&&m->lastPixels==texture.pixels.data()&&m->lastGeneration==texture.generation.value){key=m->lastMaterial;sortKey=m->lastSort;}
 else{key=m->material(texture);sortKey=m->materials.at(key).sortKey;m->lastPixels=texture.pixels.data();m->lastGeneration=texture.generation.value;m->lastMaterial=key;m->lastSort=sortKey;}
 auto* capture=m->capturing?&m->staticCaches.at(m->captureSlot):nullptr;
 auto&target=capture?capture->vertices:m->vertices;
 if(capture&&target.size()==Impl::PageVertices){
  capture->pages.emplace_back();target.swap(capture->pages.back());
  target.reserve(Impl::PageVertices);
 }
 const uint32_t start=uint32_t(target.size()+(capture?capture->pages.size()*Impl::PageVertices:0));
 if(perf::enabled&&!m->capturing)++perf::streamTriangles[size_t(perf::current+1)];
 auto worldPoint=[&](Point3 p){float cy=m->viewState[3],sy=m->viewState[4],cp=m->viewState[5],sp=m->viewState[6];float forward=p.z*cp-p.y*sp;return Point3{m->viewState[0]-p.x*sy+forward*cy,m->viewState[1]+p.x*cy+forward*sy,m->viewState[2]+p.y*cp+p.z*sp};};
 Point3 worldNormal{};if(m->capturing){auto e1=b.p-a.p,e2=c.p-a.p;Point3 n{e1.y*e2.z-e1.z*e2.y,e1.z*e2.x-e1.x*e2.z,e1.x*e2.y-e1.y*e2.x};float nl=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);if(nl>.00001f)n=n*(1.f/nl);worldNormal={-n.x*m->viewState[4]-n.y*m->viewState[6]*m->viewState[3]+n.z*m->viewState[5]*m->viewState[3],n.x*m->viewState[3]-n.y*m->viewState[6]*m->viewState[4]+n.z*m->viewState[5]*m->viewState[4],n.y*m->viewState[5]+n.z*m->viewState[6]};}
 Point3 impostorCentre{};
 if(m->capturing&&m->lodTag&&m->lodTag->impostor){const MeshVertex* v[3]={&a,&b,&c};
  for(int i=0;i<3;++i)for(int j=i+1;j<3;++j)if(std::fabs(v[i]->u+v[j]->u)<.01f&&std::fabs(v[i]->v+v[j]->v)<.01f)impostorCentre=(worldPoint(v[i]->p)+worldPoint(v[j]->p))*.5f;}
 // The three corners share the material, tangent lights and surface state.
 // Populate those fields once. Only position, UV, vertex light and air vary.
 Vertex out{};
 out.lighting[0]=light;out.lighting[2]=flatResponse;out.lighting[3]=(normals?1.f:0.f)+(texture.surfaceMap.empty()?0.f:2.f)+dissolve*.45f;
  for(int i=0;i<2;++i){auto*dest=i?out.light1:out.light0;dest[0]=directions[i].x;dest[1]=directions[i].y;dest[2]=directions[i].z;dest[3]=weights[i];}
 out.surface[1]=texture.emission.empty()?-(std::floor(std::clamp(texture.polish,0.f,.99f)*10.f)+std::clamp(texture.metalness,0.f,.99f)):texture.crystal?100.f+emissionScale:emissionScale;
 out.surface[2]=(texture.liquid?3.f:texture.transparent?2.f:texture.additive?1.f:0.f)+texture.glossStrength;out.surface[3]=m->capturing?1.f:m->renderingViewmodel?2.f:0.f;
 out.worldNormal[0]=worldNormal.x;out.worldNormal[1]=worldNormal.y;out.worldNormal[2]=worldNormal.z;out.worldNormal[3]=texture.parallaxScale;
  // A particle card (surface code 5; 0-4 are opaque, additive, blended, liquid and their gloss): its opacity, the depth over which it fades into what lies
  // behind it (when this frame has the room's depth to read), its flipbook blend and the step to
  // the next frame in the atlas, in the lamp slots it has no use for. A soft light card (soft and additive,
  // a light shaft's: surface code 6) takes the same, and whether it fades edge-on (light1.z).
  if(card&&texture.soft&&!m->capturing){out.light0[0]=card->opacity;out.light0[1]=card->soft;out.light0[2]=m->softDepthLive()?1.f:0.f;out.light0[3]=0.f;
   out.light1[0]=card->blend;out.light1[1]=card->step;out.light1[2]=card->grazing;out.light1[3]=0.f;out.surface[2]=texture.additive?6.f:5.f;}
  if(card&&card->tint&&!m->capturing)out.light1[3]=-2.f;   // no weight is under nothing: scene.frag leaves the shine off
  // What a bottle holds (surface code 7): where the vessel is, which way up, where its surface lies, in the world. The
  // same at all three corners; the shader works out the rest per pixel. The uv has no picture to point at, so it carries too.
  const bool traced=card&&!m->capturing&&texture.liquid&&(card->vessel||card->radius>0);Point3 up{};
  if(traced&&card->vessel){const auto& k=*card->vessel;const Point3 eye{m->viewState[0],m->viewState[1],m->viewState[2]},at=worldPoint(k.centre),axis=worldPoint(k.axis)-eye;up=worldPoint(k.normal)-eye;
   out.light0[0]=at.x;out.light0[1]=at.y;out.light0[2]=at.z;out.light0[3]=k.plane;out.light1[0]=axis.x;out.light1[1]=axis.y;out.light1[2]=axis.z;
   auto six=[](float v){return std::floor(std::clamp(v,0.f,1.f)*63.f+.5f);};out.light1[3]=six(k.stir)+64.f*six(k.froth)+4096.f*six(k.coat);
   out.lighting[0]=k.height;out.lighting[2]=k.radius;out.lighting[3]=float(k.shape+4*k.liquid);out.surface[1]=up.z;out.surface[2]=7.f;}
  else if(traced){out.light0[0]=card->radius;out.light0[1]=float(card->liquid);out.light0[2]=card->bead?1.f:0.f;out.light0[3]=0.f;for(float& v:out.light1)v=0.f;out.surface[2]=8.f;}
 const float vertical=capture?0.f:Projection{float(m->width)/m->height}.vertical();
 int corner=0;
 for(const MeshVertex* vertex:{&a,&b,&c}){
  const auto& v=*vertex;
  if(capture){
   auto p=worldPoint(v.p);
   out.position[0]=p.x;out.position[1]=p.y;out.position[2]=p.z;out.position[3]=1.f;
   out.surface[0]=bounceAir?(*bounceAir)[size_t(corner)]:SoftwareRenderer::NoBounceAir;
  }else{
   out.position[0]=v.p.x*Projection::horizontal;out.position[1]=-v.p.y*vertical;
   out.position[2]=v.p.z-Projection::nearPlane;out.position[3]=v.p.z;
   // (Already on the screen, so this slot is its depth. In your hands inside something hollow: the depth and four kilometres.)
   out.surface[0]=v.p.z+(bounceAir&&(*bounceAir)[size_t(corner)]>2048.f?4096.f:0.f);
  }
  out.uv[0]=v.u;out.uv[1]=v.v;out.lighting[1]=v.light;
  if(traced){out.lighting[1]=light*v.light;if(card->vessel){out.uv[0]=up.x;out.uv[1]=up.y;}}
  ++corner;
  // Painterly Horizon LOD markers ride in the parallax slot (negative values).
  if(const auto*tag=m->capturing?m->lodTag:nullptr){
   if(tag->impostor){out.position[0]=impostorCentre.x;out.position[1]=impostorCentre.y;out.position[2]=impostorCentre.z;out.position[3]=1.f;
    out.light0[0]=tag->half;out.light0[1]=tag->yaw;out.light0[2]=float(tag->columns);out.light0[3]=float(tag->rows);
    out.light1[0]=tag->farFade;out.light1[1]=out.light1[2]=out.light1[3]=0.f;out.lighting[3]=0.f;
    out.worldNormal[0]=0.f;out.worldNormal[1]=0.f;out.worldNormal[2]=1.f;out.worldNormal[3]=-(1000.f+tag->lod);}
   else if(out.worldNormal[3]<=0.f)out.worldNormal[3]=-tag->lod;
  }
  // A plant's (static, world space): w carries its slot past 1, for scene.vert to bend it.
  if(m->capturing&&m->plantSlot>=0)out.position[3]=2.f+float(m->plantSlot);
  target.push_back(out);
 }
 if(m->capturing){auto&batches=m->staticCaches.at(m->captureSlot).batches;const bool split=m->moduleBoundary;m->moduleBoundary=false;if(!split&&!batches.empty()&&!batches.back().clear&&batches.back().material==key&&batches.back().front==m->modelFaces)batches.back().count+=3;else {batches.push_back({key,start,3,false,false,-1,sortKey});batches.back().front=m->modelFaces;}}
 else if(!m->batches.empty()&&!m->batches.back().clear&&!m->batches.back().cache&&!m->batches.back().actor&&m->batches.back().material==key)m->batches.back().count+=3;else m->batches.push_back({key,start,3,false,false,-1,sortKey});
 if(dissolve>0&&!m->capturing)m->batches.back().loose=true;
}
void GpuRenderer::finish(std::vector<std::uint32_t>&pixels){
 const auto finishStart=std::chrono::steady_clock::now();m->finishMs.fill(0);
 const bool taaThisFrame=m->taaEnabled&&m->postAvailable&&m->postEnabled&&m->surface&&!m->vrMode&&m->taaStage.pass&&m->taaFrames[0];
 if(taaThisFrame){
  // Halton (2,3) over eight frames, in NDC units of a pixel.
  auto halton=[](uint32_t index,uint32_t base){float f=1,r=0;while(index){f/=float(base);r+=f*float(index%base);index/=base;}return r;};
  // Eight positions cover a pixel at full size. A quarter-size scene has to visit sixteen times as much of each of its
  // pixels, so the pattern gets longer as the picture shrinks (capped, or it never gets round).
  const float shrink=float(m->width)/float(std::max(1u,m->taaSize.width));
  const uint32_t phases=uint32_t(std::clamp(std::ceil(8.f/(shrink*shrink)),8.f,64.f));
  uint32_t k=(m->taaFrame%phases)+1;m->taaJitter={(halton(k,2)-.5f)*2.f/float(m->width),(halton(k,3)-.5f)*2.f/float(m->height)};
 }else m->taaJitter={0.f,0.f};
 m->vrProjection[18]=m->taaJitter[0];m->vrProjection[19]=m->taaJitter[1];
 if(m->lampUploaded[m->frameIndex]!=m->lampGeneration&&!m->lampData.empty()){std::memcpy(m->lampBuffers[m->frameIndex].mapped,m->lampData.data(),std::min(m->lampData.size(),Impl::LampBufferBytes));m->lampUploaded[m->frameIndex]=m->lampGeneration;m->lampPowerUploaded[m->frameIndex]=m->lampPowerGeneration;}
 else if(m->lampPowerUploaded[m->frameIndex]!=m->lampPowerGeneration&&m->lampData.size()>=sizeof(Impl::LampHeader)+size_t(Impl::MaxLamps)*32){std::memcpy(static_cast<uint8_t*>(m->lampBuffers[m->frameIndex].mapped)+sizeof(Impl::LampHeader),m->lampData.data()+sizeof(Impl::LampHeader),size_t(Impl::MaxLamps)*32);m->lampPowerUploaded[m->frameIndex]=m->lampPowerGeneration;}
 {const auto&v=m->viewState;float camera[8]={v[0],v[1],v[2],v[10],v[3],v[4],v[5],v[6]};std::memcpy(static_cast<uint8_t*>(m->lampBuffers[m->frameIndex].mapped)+offsetof(Impl::LampHeader,eye),camera,sizeof(camera));
  // VR: decide (once a frame, at the first eye) which far sun cascades keep last frame's map, and look those up
  // with the matrices they were drawn with.
  if(m->vrMode&&m->vrEye==0){++m->vrShadowFrame;for(int c=1;c<3&&c<Impl::SunCascades;++c)m->sunSkip[size_t(c)]=m->sunDrawnOnce[size_t(c)]&&((m->vrShadowFrame+uint64_t(c))&1);}
  if(!m->vrMode)m->sunSkip={};
  {std::array<float,56> sun=m->sunData;for(int c=0;c<3&&c<Impl::SunCascades;++c)if(m->sunSkip[size_t(c)])std::copy_n(m->sunDrawn.begin()+8+c*16,16,sun.begin()+8+c*16);
   std::memcpy(static_cast<uint8_t*>(m->lampBuffers[m->frameIndex].mapped)+offsetof(Impl::LampHeader,sun),sun.data(),sizeof(sun));}
   static_assert(offsetof(Impl::LampHeader,flashTones)==offsetof(Impl::LampHeader,flashes)+64);std::memcpy(static_cast<uint8_t*>(m->lampBuffers[m->frameIndex].mapped)+offsetof(Impl::LampHeader,flashes),m->weaponFlashes.data(),sizeof(m->weaponFlashes));
  // The shadow stage runs (and carries the shafts) exactly when compose does below.
  {auto torch=v[8]>.5f?WorldLight::tone(5600,0,{1,1,1}):Point3{};float scatter[4]={torch.x,torch.y,torch.z,m->postAvailable&&m->postEnabled&&m->composeStage.framebuffer?1.f:0.f};std::memcpy(static_cast<uint8_t*>(m->lampBuffers[m->frameIndex].mapped)+offsetof(Impl::LampHeader,scatter),scatter,sizeof(scatter));}
  std::memcpy(static_cast<uint8_t*>(m->lampBuffers[m->frameIndex].mapped)+offsetof(Impl::LampHeader,skyAmbient),m->skyAmbient,sizeof(m->skyAmbient));
  std::memcpy(static_cast<uint8_t*>(m->lampBuffers[m->frameIndex].mapped)+offsetof(Impl::LampHeader,viewFade),m->viewFade,sizeof(m->viewFade));
  std::memcpy(static_cast<uint8_t*>(m->lampBuffers[m->frameIndex].mapped)+offsetof(Impl::LampHeader,flags)+2*sizeof(int32_t),&m->skyStyle,sizeof(int32_t));
  std::memcpy(static_cast<uint8_t*>(m->lampBuffers[m->frameIndex].mapped)+offsetof(Impl::LampHeader,flags)+3*sizeof(int32_t),&m->storm,sizeof(int32_t));}
 static_assert(sizeof(Impl::LampHeader)==16*(7+12+4+4+1+1+1+Impl::WaterRows+1+16+144+288),"scene.vert reads lampGrid.plants at this offset");
 if(m->glassTable&&m->glassUploaded[m->frameIndex]!=m->glassGeneration){std::memcpy(static_cast<uint8_t*>(m->lampBuffers[m->frameIndex].mapped)+Impl::GlassAt,m->glassTable.get(),sizeof(glasslight::Table));m->glassUploaded[m->frameIndex]=m->glassGeneration;}
 if(!m->plantData.empty())std::memcpy(static_cast<uint8_t*>(m->lampBuffers[m->frameIndex].mapped)+Impl::LampBufferBytes,m->plantData.data(),m->plantData.size()*4);
 if(!m->actorLights.empty())std::memcpy(m->actorBuffers[m->frameIndex].mapped,m->actorLights.data(),m->actorLights.size()*sizeof(ActorLighting));
 // Complete atlas initialization before any descriptor is used by a draw.
 m->flushUploads();
 // Batch opaque geometry by material, then additive effects, independently for
 // world and view-model depth ranges. Thousands of small modules become tens
 // of hardware draw calls without clipping the visible world.
 auto& vb=m->vertexBuffers[m->frameIndex];
 size_t bytes=m->vertices.size()*sizeof(Vertex);
 auto&st=m->drawStats;st.fill(0);st[10]=bytes;st[11]=m->actorVertices.size()*sizeof(ActorTriangle);const auto shadowDraws0=Impl::shadowDrawCount,shadowIndices0=Impl::shadowIndexCount;
 if(bytes>vb.size){auto allocationStart=std::chrono::steady_clock::now();m->destroy(vb);m->makeBuffer(vb,std::max(bytes*2,size_t(1048576)),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);++perf::gpuBufferGrowths;perf::costs[perf::GpuAllocation]+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-allocationStart).count();}
 Vertex* dest=static_cast<Vertex*>(vb.mapped);uint32_t vertexOffset=0;
 auto& ab=m->actorVertexBuffers[m->frameIndex];size_t actorBytes=m->actorVertices.size()*sizeof(ActorTriangle);
 if(actorBytes>ab.size){auto allocationStart=std::chrono::steady_clock::now();m->destroy(ab);m->makeBuffer(ab,std::max(actorBytes*2,size_t(1048576)),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);++perf::gpuBufferGrowths;perf::costs[perf::GpuAllocation]+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-allocationStart).count();}
 if(m->frameVertexCapacity!=m->vertices.capacity()||m->frameActorCapacity!=m->actorVertices.capacity())++perf::cpuGrowthFrames;
 auto* actorDest=static_cast<ActorTriangle*>(ab.mapped);uint32_t actorOffset=0;
 if(m->vrMode&&m->vrEye==0)m->vrBatches=m->batches;
 if(!(m->vrMode&&m->vrEye==1))m->collectCasters();
 m->sortedBatches.clear();
 for(size_t begin=0;begin<m->batches.size();){
  if(m->batches[begin].clear||m->batches[begin].cache){m->sortedBatches.push_back(m->batches[begin++]);continue;}
  size_t end=begin;while(end<m->batches.size()&&!m->batches[end].clear&&!m->batches[end].cache)++end;
  std::stable_sort(m->batches.begin()+begin,m->batches.begin()+end,[](const auto&a,const auto&b){return a.sortKey<b.sortKey;});
  for(size_t i=begin;i<end;++i){auto batch=m->batches[i];uint32_t start=vertexOffset;
   if(batch.actor){start=actorOffset;if(actorDest)std::memcpy(actorDest+actorOffset,m->actorVertices.data()+batch.start,batch.count*sizeof(ActorTriangle));actorOffset+=batch.count;}
   else{if(dest)std::memcpy(dest+vertexOffset,m->vertices.data()+batch.start,batch.count*sizeof(Vertex));vertexOffset+=batch.count;}
   if(!m->sortedBatches.empty()&&!m->sortedBatches.back().clear&&!m->sortedBatches.back().cache&&m->sortedBatches.back().actor==batch.actor&&m->sortedBatches.back().material==batch.material){m->sortedBatches.back().count+=batch.count;m->sortedBatches.back().loose|=batch.loose;}
   else m->sortedBatches.push_back({batch.material,start,batch.count,false,false,-1,batch.sortKey,batch.actor,0,0,batch.loose});
  }begin=end;
 }
 m->batches.swap(m->sortedBatches);
 m->startCommands();m->pumpStages(m->commands[m->frameIndex]);m->sendProbeCopies(m->commands[m->frameIndex]);m->stamp(m->commands[m->frameIndex],0);
 if(!(m->vrMode&&m->vrEye==1)){m->renderLampShadows(m->commands[m->frameIndex]);m->renderSunShadows(m->commands[m->frameIndex]);
  // Reflection probes are captured once their lamps' shadows are drawn.
  if(!shadowsPending())m->captureReflections(m->commands[m->frameIndex]);}
 m->writeProbeHeader(m->lampBuffers[m->frameIndex].mapped);
 m->stamp(m->commands[m->frameIndex],1); // the second eye reuses the first eye's shadow maps
  VkClearValue clear[5]{};clear[0].color=m->hdrScene?VkClearColorValue{{std::pow(12/255.f,2.2f),std::pow(16/255.f,2.2f),std::pow(18/255.f,2.2f),1000}}:VkClearColorValue{{12/255.f,16/255.f,18/255.f,1}};if(nothingIsPink){clear[0].color.float32[0]=clear[0].color.float32[2]=1;clear[0].color.float32[1]=0;}uint32_t depthIndex=m->sceneSamples==VK_SAMPLE_COUNT_1_BIT?1u:2u;clear[depthIndex].depthStencil={1,0};clear[depthIndex+1].color=VkClearColorValue{{1.f,0.f,.5f,1.f}};
 // Particle cards in the frame: the room is drawn first in a pass of its own (see Impl::softDepth).
 static const bool splitAllowed=!std::getenv("RM_NO_SOFT_DEPTH");
 bool split=false,wet=false;if(splitAllowed&&m->softDepthLive()&&m->softDepth.handle&&m->passOpaque)for(const auto&batch:m->batches)if(!batch.clear&&!batch.cache&&!batch.actor){auto*material=m->findMaterial(batch.material);if(material&&(material->soft||material->liquid)){split=true;wet|=material->liquid;if(wet)break;}}
 // Water sees the room through the copy the split makes. No split, no window: it falls back to paint.
 m->waterRows[3]=split&&wet?1.f:0.f;
 // Only the pools whose light could land on something in the picture: a hand's width round the box, and as high up the
 // walls as scene.frag throws the net. None of them, and the room is drawn as if nobody had ever thought of water.
 auto rows=m->waterRows;bool pools=false;{CacheFrustum sight;sight.set(m->viewState.data(),Projection::horizontal,m->taaJitter[0],m->taaJitter[1],m->vrMode);
  size_t kept=0;const int in=int(rows[8]);rows[8]=-1;for(size_t i=0;i<size_t(m->waterRows[0]);++i){const float* r=m->waterRows.data()+16+i*16;
   if(int(i)!=in&&sight.outside({r[0]-.8f,r[1]-.8f,r[5]-.4f,r[2]+.8f,r[3]+.8f,r[4]+1.6f}))continue;
   if(int(i)==in)rows[8]=float(kept);std::copy(r,r+16,rows.begin()+16+kept++*16);}
  rows[0]=float(kept);pools=kept>0;}
 std::memcpy(static_cast<uint8_t*>(m->lampBuffers[m->frameIndex].mapped)+offsetof(Impl::LampHeader,water),rows.data(),sizeof(rows));
 // VR draws the eye into the top-left share of the image at the render scale (setVrRenderScale).
 VkRenderPassBeginInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};pass.renderPass=split?m->passOpaque:m->renderPass;pass.framebuffer=m->framebuffer;pass.renderArea.extent={m->sceneWidth(),m->sceneHeight()};pass.clearValueCount=depthIndex+2;pass.pClearValues=clear;
 auto cmd=m->commands[m->frameIndex];
 if(m->wavesDue&&m->waterRows[1]>0){m->wavesDue=false;auto&from=m->waveUploads[m->frameIndex];const VkDeviceSize bytes=m->waveTexels.size()*sizeof(std::int16_t);
  if(from.size<bytes){m->destroy(from);m->makeBuffer(from,bytes,VK_BUFFER_USAGE_TRANSFER_SRC_BIT);}std::memcpy(from.mapped,m->waveTexels.data(),size_t(bytes));
  m->barrier(m->waveImage,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,1,cmd);
  VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={uint32_t(WaterField::N),uint32_t(WaterField::N),1};vkCmdCopyBufferToImage(cmd,from.handle,m->waveImage.handle,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
  m->barrier(m->waveImage,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,1,cmd);}
 vkCmdBeginRenderPass(cmd,&pass,VK_SUBPASS_CONTENTS_INLINE);
 VkViewport viewport{0,0,float(m->sceneWidth()),float(m->sceneHeight()),0,1};VkRect2D scissor{{0,0},{m->sceneWidth(),m->sceneHeight()}};
 vkCmdSetViewport(cmd,0,1,&viewport);vkCmdSetScissor(cmd,0,1,&scissor);
 VkViewport ahead=viewport;ahead.maxDepth=Impl::ModelsAhead;bool front=false;const auto stand=[&](bool f){if(f!=front){front=f;vkCmdSetViewport(cmd,0,1,f?&ahead:&viewport);}};
 VkDeviceSize offset=0;VkBuffer currentBuffer=VK_NULL_HANDLE;
 if(bytes){currentBuffer=vb.handle;vkCmdBindVertexBuffers(cmd,0,1,&currentBuffer,&offset);}
 m->rangeFrustum.set(m->viewState.data(),Projection::horizontal,m->taaJitter[0],m->taaJitter[1],m->vrMode);
 m->vrProjection[26]=Projection::horizontal;m->vrProjection[27]=Projection::nearPlane;
 std::memcpy(m->projectionBuffers[m->frameIndex].mapped,m->vrProjection.data(),sizeof(m->vrProjection));vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,m->pipelineLayout,1,1,&m->projectionSets[m->frameIndex],0,nullptr);
 vkCmdPushConstants(cmd,m->pipelineLayout,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(m->viewState),m->viewState.data());
 VkPipeline previous=VK_NULL_HANDLE;
 struct TransparentDraw{VkBuffer buffer;VkDescriptorSet material;uint32_t count,start;bool actor=false,liquid=false,cached=false,additive=false;};std::vector<TransparentDraw> transparentDraws;
 // Before the first blended draws of a split frame: the room's depth (the resolved target's alpha)
 // into softDepth, then the same attachments loaded again for the rest of the frame.
 auto splitScene=[&]{split=false;vkCmdEndRenderPass(cmd);
  VkImageMemoryBarrier b[2]{};for(auto&x:b){x.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;x.srcQueueFamilyIndex=x.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;x.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};}
  b[0].image=m->target.handle;b[0].oldLayout=b[0].newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;b[0].srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;b[0].dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
  b[1].image=m->softDepth.handle;b[1].oldLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;b[1].newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;b[1].srcAccessMask=VK_ACCESS_SHADER_READ_BIT;b[1].dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,2,b);
  VkImageCopy region{};region.srcSubresource=region.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};region.extent={uint32_t(m->width),uint32_t(m->height),1};
  vkCmdCopyImage(cmd,m->target.handle,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,m->softDepth.handle,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&region);
  b[0].srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;b[0].dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  b[1].oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;b[1].newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;b[1].srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b[1].dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,0,nullptr,0,nullptr,2,b);
  pass.renderPass=m->passBlended;vkCmdBeginRenderPass(cmd,&pass,VK_SUBPASS_CONTENTS_INLINE);
  vkCmdSetViewport(cmd,0,1,&ahead);vkCmdSetScissor(cmd,0,1,&scissor);previous=VK_NULL_HANDLE;front=true;};
 // Water goes first: it does not blend, so it would paint over any spark already in front of it.
 auto flushTransparent=[&]{if(split&&!transparentDraws.empty())splitScene();if(wet)std::stable_partition(transparentDraws.begin(),transparentDraws.end(),[](const auto&d){return d.liquid;});for(const auto& draw:transparentDraws){if(currentBuffer!=draw.buffer){vkCmdBindVertexBuffers(cmd,0,1,&draw.buffer,&offset);currentBuffer=draw.buffer;++st[3];}auto pipeline=draw.additive?m->additive:draw.actor?m->actorTransparent:draw.liquid?(wet?m->water:m->liquid):m->transparent;if(previous!=pipeline){vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);previous=pipeline;++st[2];}vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,m->pipelineLayout,0,1,&draw.material,0,nullptr);++st[0];++st[1];if(draw.actor){vkCmdDraw(cmd,3,draw.count,0,draw.start);st[6]+=draw.count;}else{vkCmdDraw(cmd,draw.count,1,draw.start,0);st[draw.cached?4:5]+=draw.count/3;}}transparentDraws.clear();};
 // The frame's opaque draws, worked out once and then played twice: depth alone, so that nothing behind a wall
 // is ever lit, then colour. Up to the first clear, that is: the hands come after it and have a depth range of their own.
 struct Call{VkBuffer buffer;VkDescriptorSet material;VkPipeline pipeline;uint32_t first,count,copies,step;std::uint8_t kind;bool laid,front;};
 // A tray on a floor, a duct in its boxing, a mat, a skirting: a model and the building on exactly the same plane took turns, and
 // there were hundreds of them. The building stands back by a hair, so the model wins. Every time, from everywhere.
 static thread_local std::vector<Call> calls;calls.clear();
 static const bool layDepth=!std::getenv("RM_NO_DEPTH_PASS");bool world=true;
 auto play=[&]{
  if(world&&layDepth){
   // Neighbours in a buffer join up whatever they are made of: depth has no materials.
   VkBuffer buffer=VK_NULL_HANDLE;uint32_t first=0,count=0;auto flush=[&]{if(count){vkCmdDraw(cmd,count,1,first,0);++st[0];}count=0;};
   bool any=false;
   for(const auto& c:calls){if(!c.laid)continue;if(c.front!=front){flush();stand(c.front);}
    if(!any){vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,m->depthOnly);previous=m->depthOnly;++st[2];any=true;}
    if(c.buffer!=buffer){flush();buffer=c.buffer;if(currentBuffer!=buffer){vkCmdBindVertexBuffers(cmd,0,1,&buffer,&offset);currentBuffer=buffer;++st[3];}}
    if(c.copies>1||c.step){flush();vkCmdDraw(cmd,c.count,c.copies,c.first,c.step);++st[0];continue;}
    if(count&&first+count==c.first){count+=c.count;continue;}
    flush();first=c.first;count=c.count;}
   flush();}
  VkDescriptorSet material=VK_NULL_HANDLE;
  for(const auto& c:calls){stand(c.front);
   if(currentBuffer!=c.buffer){vkCmdBindVertexBuffers(cmd,0,1,&c.buffer,&offset);currentBuffer=c.buffer;++st[3];}
   auto pipeline=c.laid&&world&&layDepth?(pools?m->opaqueLaidPool:m->opaqueLaid):pools&&c.pipeline==m->opaque?m->opaquePool:c.pipeline;if(m->glassOn())pipeline=m->forGlass(pipeline);
   if(pipeline!=previous){vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);previous=pipeline;++st[2];}
   if(material!=c.material){vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,m->pipelineLayout,0,1,&c.material,0,nullptr);material=c.material;++st[1];}
   vkCmdDraw(cmd,c.count,c.copies,c.first,c.step);++st[0];
   if(c.kind==6)st[6]+=c.copies;else st[c.kind]+=c.copies*(c.count/3);}
  calls.clear();world=false;};
 for(auto&batch:m->batches){
  if(batch.clear){play();stand(true);flushTransparent();stand(false);VkClearAttachment attachment{};attachment.aspectMask=VK_IMAGE_ASPECT_DEPTH_BIT;attachment.clearValue.depthStencil={1,0};VkClearRect rect{scissor,0,1};vkCmdClearAttachments(cmd,1,&attachment,1,&rect);continue;}
  if(batch.cache){auto found=m->staticCaches.find(batch.cacheSlot);if(found==m->staticCaches.end()||!found->second.buffer.handle||m->cacheOutsideView(found->second.bounds))continue;
   // Cull a wholly covered rigid cache in the eye pass only. Its shadow
   // ranges, probe data and animated geometry keep their existing paths.
   if(found->second.rigid&&(m->rangeFrustum.outside(found->second.bounds)||m->behindWall(found->second.bounds)))continue;
   auto buffer=found->second.buffer.handle;++st[7];for(auto&cached:found->second.batches){auto*material=m->findMaterial(cached.material);if(!material)continue;auto&mat=*material;if(mat.transparent){transparentDraws.push_back({buffer,mat.set,cached.count,cached.start,false,mat.liquid,true});continue;}
   const auto pipeline=mat.additive?m->additive:m->opaque;const bool laid=mat.solid&&!cached.loose;
   auto draw=[&](uint32_t first,uint32_t count,uint32_t copies,uint32_t step){calls.push_back({buffer,mat.set,pipeline,first,count,copies,step,4,laid,cached.front||batch.cacheSlot>=WorldChunkCapacity});};
   if(cached.firstRange==cached.endRange){draw(cached.start,cached.count,1,0);continue;}
   uint32_t first=0,count=0;
   auto flush=[&]{if(count)draw(first,count,1,0);count=0;};
   for(auto i=cached.firstRange;i<cached.endRange;++i){
    const auto& r=found->second.ranges[i];
    if(m->rangeFrustum.outside(r.bounds)||m->behindWall(r.bounds)){flush();continue;}
    if(r.copies>1){
     flush();
     // Trim wholly out-of-view ends of a long row. Keep a single draw.
     // The low byte of firstInstance selects the first surviving copy.
     unsigned firstCopy=0,endCopy=r.copies;
     if(r.copies>=4&&!m->vrMode){
      const unsigned axis=r.step>>29;
      const float stride=float(int((r.step>>8)&0x1fffff)-1048576)/4096.f;
      auto outsideCopy=[&](unsigned i){
       auto b=r.bounds;
       float left=stride*float(i),right=stride*float(r.copies-1-i);
       b[axis]+=std::max(left,-right)-.001f;
       b[axis+3]+=std::min(left,-right)+.001f;
       return m->rangeFrustum.outside(b);
      };
      while(firstCopy<endCopy&&outsideCopy(firstCopy))++firstCopy;
      while(firstCopy<endCopy&&outsideCopy(endCopy-1))--endCopy;
     }
     if(firstCopy<endCopy)draw(r.start,r.count,endCopy-firstCopy,r.step+firstCopy);
     continue;
    }
    if(!count)first=r.start;
    count+=r.count;
   }
   flush();
  }continue;}
  auto buffer=batch.actor?ab.handle:vb.handle;
  auto*material=m->findMaterial(batch.material);if(!material)continue;auto&mat=*material;if(mat.transparent){transparentDraws.push_back({buffer,mat.set,batch.count,batch.start,batch.actor,mat.liquid});continue;}
  // A soft light card (a light shaft's) reads the room's depth: drawn with the blended cards, after the split.
  if(mat.additive&&mat.soft&&!batch.actor){transparentDraws.push_back({buffer,mat.set,batch.count,batch.start,false,false,false,true});continue;}
  if(batch.actor)calls.push_back({buffer,mat.set,mat.additive?m->actorAdditive:m->actorOpaque,0,3,batch.count,batch.start,6,false,world});
  else calls.push_back({buffer,mat.set,mat.additive?m->additive:m->opaque,batch.start,batch.count,1,0,5,mat.solid&&!batch.loose,world});
 }
 play();stand(true);
 flushTransparent();vkCmdEndRenderPass(cmd);st[8]=Impl::shadowDrawCount-shadowDraws0;st[9]=(Impl::shadowIndexCount-shadowIndices0)/3;m->stamp(cmd,2);
 // Both of them, every frame. Forget taaRan and turning effects off shows you the last smoothed frame
 // for the rest of your life while the game carries on underneath, which is a hell of a way to die.
 m->postRan=false;m->taaRan=false;m->darkRan=false;if(!m->postEnabled)m->taaHistoryValid=false;
 if(m->postAvailable&&m->postEnabled&&m->composeStage.framebuffer){
  // Scene RGB is linear radiance and alpha is planar camera depth.
  m->barrier(m->target,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,1,cmd);
  const auto& v=m->viewState;auto linear=[](float c){return std::pow(std::max(0.f,c),2.2f);};
  float params[32]={m->postDebugOcclusion?-1.f:1.f,v[7],Projection::horizontal,.7f, linear(v[28]),linear(v[29]),linear(v[30]),v[31]*.9f, 1.f/float(m->width),1.f/float(m->height),1.f,1.08f, .004f,lookTune("warmHigh",0.f),.004f*(1.f-m->darkness),900.f};
  // HACK: a black point below zero says the player's own eyes are looking (post.frag). There is no slot left to say it in.
  if(m->darkVision[0]!=0)params[12]=-params[12];
  // The four nearest ceiling lamps (world) become view-space scatter sources.
  for(int i=0;i<4;++i){float dx=v[12+i*4]-v[0],dy=v[13+i*4]-v[1],dz=v[14+i*4]-.1f-v[2];
   float right=-dx*v[4]+dy*v[3],forward=dx*v[3]+dy*v[4];
   params[16+i*4]=right;params[17+i*4]=dz*v[5]-forward*v[6];params[18+i*4]=forward*v[5]+dz*v[6];params[19+i*4]=m->vrProjection[20+size_t(i)];}
  auto runStage=[&](Impl::FullscreenStage& stage,std::initializer_list<VkImageView> sources,const float* push=nullptr,VkFramebuffer framebuffer=VK_NULL_HANDLE,VkExtent2D extent={0,0}){
   VkDescriptorImageInfo images[12]{};VkWriteDescriptorSet writes[12]{};uint32_t count=0;
   for(auto view:sources){images[count]={view==m->reflectionAtlas.view?m->reflectionSampler:m->sceneSampler,view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};auto&w=writes[count];w.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;w.dstSet=stage.sets[m->frameIndex];w.dstBinding=count;w.descriptorCount=1;w.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;w.pImageInfo=&images[count];++count;}
   VkDescriptorBufferInfo lampInfo{m->lampBuffers[m->frameIndex].handle,0,Impl::LampTotalBytes};
   if(stage.lampAccess){
    auto&grid=writes[count];grid.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;grid.dstSet=stage.sets[m->frameIndex];grid.dstBinding=count;grid.descriptorCount=1;grid.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;grid.pBufferInfo=&lampInfo;
    images[count]={m->shadowSampler,m->shadowAtlas.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};auto&atlas=writes[count+1];atlas.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;atlas.dstSet=stage.sets[m->frameIndex];atlas.dstBinding=count+1;atlas.descriptorCount=1;atlas.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;atlas.pImageInfo=&images[count];count+=2;
   }
   vkUpdateDescriptorSets(m->device,count,writes,0,nullptr);
   if(!extent.width)extent={uint32_t(m->width),uint32_t(m->height)};
   VkRenderPassBeginInfo begin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};begin.renderPass=stage.pass;begin.framebuffer=framebuffer?framebuffer:stage.framebuffer;begin.renderArea.extent=extent;
   VkViewport stageViewport{0,0,float(extent.width),float(extent.height),0,1};VkRect2D stageScissor{{0,0},extent};
   vkCmdBeginRenderPass(cmd,&begin,VK_SUBPASS_CONTENTS_INLINE);vkCmdSetViewport(cmd,0,1,&stageViewport);vkCmdSetScissor(cmd,0,1,&stageScissor);
   vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,stage.glassed&&m->glassOn()?stage.glassed:stage.pipeline);vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,stage.layout,0,1,&stage.sets[m->frameIndex],0,nullptr);
   vkCmdPushConstants(cmd,stage.layout,VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(params),push?push:params);vkCmdDraw(cmd,6,1,0,0);vkCmdEndRenderPass(cmd);
  };
  float screenLight[32];std::copy(std::begin(params),std::end(params),screenLight);screenLight[10]=m->screenLightExtent.width<uint32_t(m->width)?2.f:1.f;
  runStage(m->occlusionStage,{m->target.view},screenLight,VK_NULL_HANDLE,m->screenLightExtent);m->stamp(cmd,3);
  m->barrier(m->occlusionStage.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,1,cmd);
  runStage(m->shadowStage,{m->target.view},screenLight,VK_NULL_HANDLE,m->screenLightExtent);m->stamp(cmd,4);
  m->barrier(m->shadowStage.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,1,cmd);
  {
   // Bloom: threshold 1.1 with a 0.7 knee, so lit walls stay out and lamp cores glow.
   auto bloomPass=[&](Impl::FullscreenStage& stage,VkImageView source,VkImageView level,VkExtent2D from,VkExtent2D to,float mode){
    float bloomParams[32]={1.f/float(from.width),1.f/float(from.height),mode,1.1f, .7f,1.f};
    runStage(stage,{source,level},bloomParams,VK_NULL_HANDLE,to);
    m->barrier(stage.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,1,cmd);
   };
   VkExtent2D full{uint32_t(m->width),uint32_t(m->height)};
   for(int i=0;i<Impl::BloomLevels;++i){auto source=i?m->bloomDown[size_t(i-1)].image.view:m->target.view;bloomPass(m->bloomDown[size_t(i)],source,source,i?m->bloomExtents[size_t(i-1)]:full,m->bloomExtents[size_t(i)],i?1.f:0.f);}
   for(int i=Impl::BloomLevels-2;i>=0;--i){auto&below=i==Impl::BloomLevels-2?m->bloomDown[size_t(i+1)]:m->bloomUp[size_t(i+1)];bloomPass(m->bloomUp[size_t(i)],below.image.view,m->bloomDown[size_t(i)].image.view,m->bloomExtents[size_t(i+1)],m->bloomExtents[size_t(i)],2.f);}
  }
  {
   // Meter this frame; the window eases toward the target, headless frames adapt at once.
   int write=m->exposureWrite^1,read=m->exposureWrite;auto& previousLayout=m->exposureLayouts[size_t(read)];
   if(previousLayout!=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL){m->barrier(m->exposureImages[size_t(read)],previousLayout,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,0,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,1,cmd);previousLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;}
   // Partial adaptation (power .55, 0.3-1.9x): dark rooms brighten a little but
   // stay dark; over-lit rooms come down instead of washing out.
   // Low key (.08) and a 1.3x ceiling: darkness stays dark instead of being metered up.
   // True darkness caps it at 1x: a black room is never metered up.
   float exposureParams[32]={m->surface?.045f:1.f,.08f,.3f*m->skyExposure,(1.3f-.3f*m->darkness)*m->skyExposure, lookMeter(),m->surface?.12f:1.f};
   runStage(m->exposureStage,{m->target.view,m->exposureImages[size_t(read)].view},exposureParams,m->exposureFrames[size_t(write)],VkExtent2D{1,1});
   {VkBufferImageCopy one{};one.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};one.imageExtent={1,1,1};const auto& out=m->meterBuffers[size_t(m->frameIndex)];
    vkCmdCopyImageToBuffer(cmd,m->exposureImages[size_t(write)].handle,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,out.handle,1,&one);
    VkBufferMemoryBarrier seen{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};seen.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;seen.dstAccessMask=VK_ACCESS_HOST_READ_BIT;seen.srcQueueFamilyIndex=seen.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;seen.buffer=out.handle;seen.size=VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&seen,0,nullptr);m->meterSent[size_t(m->frameIndex)]=true;}
   m->barrier(m->exposureImages[size_t(write)],VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,1,cmd);
   m->exposureLayouts[size_t(write)]=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;m->exposureWrite=write;
  }
  m->stamp(cmd,5);
  runStage(m->composeStage,{m->target.view,m->occlusionStage.image.view,m->shadowStage.image.view,m->exposureImages[size_t(m->exposureWrite)].view,m->materialTarget.view,m->bloomUp[0].image.view,m->reflectionAtlas.view});m->stamp(cmd,6);
  m->postRan=true;
  m->taaRan=false;
  if(taaThisFrame){
   int write=m->taaWrite^1,read=m->taaWrite;
   m->barrier(m->composeStage.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,1,cmd);
   // The history image was presented last frame (shader-read) or is fresh.
   auto& historyLayout=m->taaLayouts[size_t(read)];
   if(historyLayout!=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL){m->barrier(m->taaImages[size_t(read)],historyLayout,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,historyLayout==VK_IMAGE_LAYOUT_UNDEFINED?0:VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_SHADER_READ_BIT,historyLayout==VK_IMAGE_LAYOUT_UNDEFINED?VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT:VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,1,cmd);historyLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;}
   float taa[32]={v[7],Projection::horizontal,900.f,m->taaHistoryValid?1.f:0.f, m->taaJitter[0],m->taaJitter[1],float(m->width)/float(std::max(1u,m->taaSize.width)),0, v[0],v[1],v[2],.9f, v[3],v[4],v[5],v[6],
    m->taaPrevCamera[0],m->taaPrevCamera[1],m->taaPrevCamera[2],0, m->taaPrevCamera[3],m->taaPrevCamera[4],m->taaPrevCamera[5],m->taaPrevCamera[6], 1.f/float(m->width),1.f/float(m->height),float(m->taaSize.width),float(m->taaSize.height), 0,0,0,0};
   runStage(m->taaStage,{m->composeStage.image.view,m->taaImages[size_t(read)].view,m->target.view},taa,m->taaFrames[size_t(write)],m->taaSize);
   m->taaLayouts[size_t(write)]=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;m->taaWrite=write;m->taaRan=true;m->taaHistoryValid=true;++m->taaFrame;
   for(int i=0;i<7;++i)m->taaPrevCamera[size_t(i)]=v[size_t(i)];
  }
  if(!m->surface&&m->darkVision[0]!=0&&m->darkStage.framebuffer){
   auto& lit=m->finalImage();float push[32]{};const auto dark=m->darkParams();std::copy(dark.begin(),dark.end(),push);
   m->barrier(lit,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,1,cmd);
   if(m->taaRan)m->taaLayouts[size_t(m->taaWrite)]=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   runStage(m->darkStage,{lit.view,m->exposureImages[size_t(m->exposureWrite)].view},push);m->darkRan=true;
  }
 }
 if(!m->postRan)for(uint32_t i=3;i<=6;++i)m->stamp(cmd,i);
 m->stamp(cmd,7);
 if(m->surface||m->vrMode){
  // Windowed path: leave command buffer open — present() will append the
  // composite pass and submit everything together in one async submit.
  return;
 }
 // Headless screenshot path: copy to readback buffer then wait (blocking is fine here).
 VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={uint32_t(m->width),uint32_t(m->height),1};
 vkCmdCopyImageToBuffer(cmd,m->finalImage().handle,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,m->readback.handle,1,&copy);
 VkBufferMemoryBarrier host{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;host.srcQueueFamilyIndex=host.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;host.buffer=m->readback.handle;host.size=VK_WHOLE_SIZE;
 vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&host,0,nullptr);
 // Blocking submit for headless — we need pixels immediately.
 m->stamp(cmd,8);const auto recorded=std::chrono::steady_clock::now();m->submitCommandsAsync();
 check(vkWaitForFences(m->device,1,&m->fences[m->frameIndex],VK_TRUE,5000000000ull),"Wait for headless frame");
 const auto waited=std::chrono::steady_clock::now();
 m->frameInFlight[m->frameIndex]=false;m->readStamps(m->frameIndex);m->readMeter(m->frameIndex);
 pixels.resize(size_t(m->width*m->height));

 if(m->sceneFormat==VK_FORMAT_R16G16B16A16_SFLOAT){
  convertHdrPixels(static_cast<const uint16_t*>(m->readback.mapped),pixels);}
 else if(m->sceneFormat==VK_FORMAT_R32G32B32A32_SFLOAT){auto*source=static_cast<const float*>(m->readback.mapped);for(size_t i=0;i<pixels.size();++i)pixels[i]=displayPixel(source[i*4],source[i*4+1],source[i*4+2]);}
 else std::memcpy(pixels.data(),m->readback.mapped,pixels.size()*4);
 {auto ms=[](auto a,auto b){return std::chrono::duration<double,std::milli>(b-a).count();};m->finishMs={ms(finishStart,recorded),ms(recorded,waited),ms(waited,std::chrono::steady_clock::now())};
  perf::costs[perf::GpuRecord]+=m->finishMs[0];perf::costs[perf::GpuWait]+=m->finishMs[1];perf::costs[perf::GpuReadback]+=m->finishMs[2];}
 static const bool traceReadback=std::getenv("RM_READBACK_TRACE")!=nullptr;
 if(traceReadback){
  static std::ofstream csv("readback-times.csv");
  if(csv.tellp()==0)csv<<"width,height,record_ms,wait_ms,convert_ms,draws,static_tri,dynamic_tri,shadow_tri\n";
  csv<<m->width<<','<<m->height<<','<<m->finishMs[0]<<','<<m->finishMs[1]<<','<<m->finishMs[2]<<','
     <<st[0]<<','<<st[4]<<','<<st[5]<<','<<st[9]<<'\n';
 }
}
void GpuRenderer::present(const std::uint32_t* overlayPixels,int overlayWidth,int overlayHeight,bool underwater,float sceneDim,float damageFlash,float shotKick,float alarm,const std::uint8_t* rowsWithInk){
 if(!m->surface&&!m->vrMode)return;
 RECT client{};if(m->vrMode){client.right=m->swapExtent.width;client.bottom=m->swapExtent.height;}else GetClientRect(m->hwnd,&client);if(client.right<=0||client.bottom<=0){m->submitCommandsAsync();return;}
 if(!m->vrMode&&(client.right!=m->surfaceClientWidth||client.bottom!=m->surfaceClientHeight))m->recreatePresentation();
 // Resize overlay staging buffer for this frame slot if needed.
 auto& ob=m->overlayBuffers[m->frameIndex];
 if(m->overlayWidth!=overlayWidth||m->overlayHeight!=overlayHeight){
  // Must drain before destroying shared overlay image.
  vkDeviceWaitIdle(m->device);for(int i=0;i<Impl::FrameCount;++i)m->frameInFlight[i]=false;
  m->destroy(m->overlay);for(int i=0;i<Impl::FrameCount;++i)m->destroy(m->overlayBuffers[i]);
  m->makeImage(m->overlay,overlayWidth,overlayHeight,1,VK_FORMAT_B8G8R8A8_UNORM,VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
  for(int i=0;i<Impl::FrameCount;++i)m->makeBuffer(m->overlayBuffers[i],VkDeviceSize(overlayWidth)*overlayHeight*4,VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
  m->overlayWidth=overlayWidth;m->overlayHeight=overlayHeight;m->overlayInitialized=false;m->overlayRows.clear();
 }
 // Write HUD pixels into this slot's staging buffer (safe — GPU is reading previous slot's).
 // Only the rows with something on them, and the ones that had something last time and must be wiped.
 std::vector<VkBufferImageCopy>& strips=m->overlayStrips;strips.clear();const size_t rowPixels=size_t(overlayWidth);
 const bool partial=rowsWithInk&&m->overlayInitialized&&m->overlayRows.size()==size_t(overlayHeight);
 for(int y=0;y<overlayHeight;){auto wanted=[&](int row){return !partial||rowsWithInk[row]||m->overlayRows[size_t(row)];};
  if(!wanted(y)){++y;continue;}int end=y+1;while(end<overlayHeight&&wanted(end))++end;
  std::memcpy(static_cast<std::uint32_t*>(ob.mapped)+size_t(y)*rowPixels,overlayPixels+size_t(y)*rowPixels,size_t(end-y)*rowPixels*4);
  VkBufferImageCopy strip{};strip.bufferOffset=VkDeviceSize(y)*rowPixels*4;strip.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};strip.imageOffset={0,y,0};strip.imageExtent={uint32_t(overlayWidth),uint32_t(end-y),1};strips.push_back(strip);y=end;}
 if(rowsWithInk)m->overlayRows.assign(rowsWithInk,rowsWithInk+overlayHeight);else m->overlayRows.clear();
 // Append overlay upload + composite pass to the still-open command buffer from finish().
 auto cmd=m->commands[m->frameIndex];
 VkImageLayout oldOverlay=m->overlayInitialized?(m->vrMode?VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL):VK_IMAGE_LAYOUT_UNDEFINED;
 VkAccessFlags srcAccess=m->overlayInitialized?(m->vrMode?VK_ACCESS_TRANSFER_READ_BIT:VK_ACCESS_SHADER_READ_BIT):0;
 VkPipelineStageFlags srcStage=m->overlayInitialized?(m->vrMode?VK_PIPELINE_STAGE_TRANSFER_BIT:VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT):VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
 m->barrier(m->overlay,oldOverlay,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,srcAccess,VK_ACCESS_TRANSFER_WRITE_BIT,srcStage,VK_PIPELINE_STAGE_TRANSFER_BIT,1,cmd);
 if(!strips.empty())vkCmdCopyBufferToImage(cmd,ob.handle,m->overlay.handle,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,uint32_t(strips.size()),strips.data());
 m->barrier(m->overlay,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,1,cmd);
 m->overlayInitialized=true;
 m->barrier(m->finalImage(),VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,0,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,1,cmd);
 if(m->taaRan)m->taaLayouts[size_t(m->taaWrite)]=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
 // Update this frame slot's composite descriptor set.
 // The lens reads the eased focus from the exposure stage when post ran.
 const bool lensReady=m->postRan&&m->exposureImages[size_t(m->exposureWrite)].view;
 // Rendering below full size? Blow it up with hard square pixels. Smearing them is not retro, it's a dirty window.
 const VkSampler enlarge=!m->vrMode&&!m->taaRan&&uint32_t(m->width)<m->swapExtent.width?m->pointSampler:m->sceneSampler;
 VkDescriptorImageInfo images[3]={{enlarge,m->finalImage().view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{m->overlayWidth<=640||uint32_t(m->overlayWidth)==m->swapExtent.width?m->pointSampler:m->sceneSampler,m->overlay.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{m->pointSampler,lensReady?m->exposureImages[size_t(m->exposureWrite)].view:m->finalImage().view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
 VkWriteDescriptorSet writes[3]{};for(uint32_t i=0;i<3;++i){writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;writes[i].dstSet=m->compositeSets[m->frameIndex];writes[i].dstBinding=i;writes[i].descriptorCount=1;writes[i].descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;writes[i].pImageInfo=&images[i];}
 vkUpdateDescriptorSets(m->device,3,writes,0,nullptr);
 // Acquire swapchain image — use this slot's semaphore.
 uint32_t imageIndex=m->vrMode?uint32_t(m->vrEye):0;
 VkResult acquire=VK_SUCCESS;
 if(!m->vrMode){
  // With only one or two logical CPUs, a blocking acquire can monopolize
  // a thread for >100 ms. Try the ready image first. VK_NOT_READY leaves
  // the semaphore untouched. Yield briefly, then use the normal wait.
  for(unsigned retry=0;;++retry){
   const bool poll=m->yieldOnAcquire&&retry<3;
   acquire=vkAcquireNextImageKHR(m->device,m->swapchain,poll?0:UINT64_MAX,m->acquiredSems[m->frameIndex],VK_NULL_HANDLE,&imageIndex);
   if(!poll||acquire!=VK_NOT_READY)break;
   Sleep(retry==0?0:1);
  }
 }
 if(acquire==VK_ERROR_OUT_OF_DATE_KHR){m->submitCommandsAsync();m->recreatePresentation();return;}
 // A suboptimal image is still valid and its acquire semaphore must be
 // consumed. Present it, then rebuild if presentation also requests it.
 if(acquire!=VK_SUBOPTIMAL_KHR)check(acquire,"Acquire swapchain image");
 VkClearValue clear{};clear.color={{0,0,0,1}};
 VkRenderPassBeginInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};pass.renderPass=m->compositePass;pass.framebuffer=m->swapFrames[imageIndex];pass.renderArea.extent=m->swapExtent;pass.clearValueCount=1;pass.pClearValues=&clear;
 vkCmdBeginRenderPass(cmd,&pass,VK_SUBPASS_CONTENTS_INLINE);
 // VR: the composite fills only the drawn share of the eye (render scale); SteamVR stretches it.
 const VkExtent2D drawn=m->vrMode?VkExtent2D{std::min(m->swapExtent.width,m->sceneWidth()),std::min(m->swapExtent.height,m->sceneHeight())}:m->swapExtent;
 VkViewport viewport{0,0,float(drawn.width),float(drawn.height),0,1};VkRect2D scissor{{0,0},drawn};
 vkCmdSetViewport(cmd,0,1,&viewport);vkCmdSetScissor(cmd,0,1,&scissor);
 vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,m->compositePipeline);
 vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,m->compositeLayout,0,1,&m->compositeSets[m->frameIndex],0,nullptr);
 float params[32]={underwater?1.f:0.f,sceneDim,damageFlash,shotKick,m->hdrScene?1.f:0.f,m->vrMode?1.f:0.f,alarm,m->postRan?1.f:0.f,
  m->tiltShift&&!m->vrMode&&lensReady?m->lensDepthOfField:0.f,m->viewState[10],m->tiltShift&&!m->vrMode&&lensReady?m->lensEffects:0.f,float(m->width)/float(std::max(1,m->height)),
  m->vrMode?float(m->sceneWidth())/float(std::max(1,m->width)):1.f,gradeTeal(),gradeContrast(),gradeSaturation()};
 {const auto dark=m->darkParams();std::copy(dark.begin(),dark.end(),params+16);}
 vkCmdPushConstants(cmd,m->compositeLayout,VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(params),params);
 vkCmdDraw(cmd,6,1,0,0);
 vkCmdEndRenderPass(cmd);
 uint32_t mirrorIndex=0;bool mirrorAcquired=false;
 if(m->vrMode&&m->surface&&m->vrEye==1){
  RECT rect{};GetClientRect(m->hwnd,&rect);
  if(rect.right>0&&rect.bottom>0){
   if(rect.right!=m->surfaceClientWidth||rect.bottom!=m->surfaceClientHeight)m->initMirror();
   // Do not stall headset rendering waiting for a desktop refresh.
   VkResult result=vkAcquireNextImageKHR(m->device,m->swapchain,0,m->acquiredSems[m->frameIndex],VK_NULL_HANDLE,&mirrorIndex);
   if(result==VK_SUCCESS||result==VK_SUBOPTIMAL_KHR){mirrorAcquired=true;pass.renderPass=m->mirrorPass;pass.framebuffer=m->mirrorFrames[mirrorIndex];pass.renderArea.extent=m->mirrorExtent;vkCmdBeginRenderPass(cmd,&pass,VK_SUBPASS_CONTENTS_INLINE);
    float scale=std::min(float(m->mirrorExtent.width)/overlayWidth,float(m->mirrorExtent.height)/overlayHeight);if(scale>=1)scale=std::floor(scale);float w=overlayWidth*scale,h=overlayHeight*scale;viewport={float(m->mirrorExtent.width-w)*.5f,float(m->mirrorExtent.height-h)*.5f,w,h,0,1};scissor={{0,0},m->mirrorExtent};vkCmdSetViewport(cmd,0,1,&viewport);vkCmdSetScissor(cmd,0,1,&scissor);vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,m->mirrorPipeline);vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,m->compositeLayout,0,1,&m->compositeSets[m->frameIndex],0,nullptr);params[5]=VrRuntime::active()->titlePanel()?0.f:1.f;vkCmdPushConstants(cmd,m->compositeLayout,VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(params),params);vkCmdDraw(cmd,6,1,0,0);vkCmdEndRenderPass(cmd);
   }else if(result==VK_ERROR_OUT_OF_DATE_KHR)m->initMirror();else if(result!=VK_NOT_READY&&result!=VK_TIMEOUT)check(result,"Acquire spectator image");
  }
 }
 if(m->vrMode){m->barrier(m->overlay,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);m->barrier(m->vrOutputs[m->vrEye],VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);m->submitCommandsAsync(mirrorAcquired?m->acquiredSems[m->frameIndex]:VK_NULL_HANDLE,mirrorAcquired?m->readySemaphores[mirrorIndex]:VK_NULL_HANDLE);/* No CPU wait: SteamVR's Vulkan submit only needs the eye's commands queued ahead of it on this queue; begin() waits on the slot's fence before reusing it. */if(m->vrEye==1)VrRuntime::active()->submitPanel(m->instance,m->physical,m->device,m->queue,m->family,m->overlay.handle,overlayWidth,overlayHeight);VrRuntime::active()->submit(m->vrEye,m->instance,m->physical,m->device,m->queue,m->family,m->vrOutputs[m->vrEye].handle,m->swapExtent.width,m->swapExtent.height,float(m->sceneWidth())/float(std::max(1,m->width)));if(mirrorAcquired){VkPresentInfoKHR spectator{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};spectator.waitSemaphoreCount=1;spectator.pWaitSemaphores=&m->readySemaphores[mirrorIndex];spectator.swapchainCount=1;spectator.pSwapchains=&m->swapchain;spectator.pImageIndices=&mirrorIndex;auto result=vkQueuePresentKHR(m->queue,&spectator);if(result==VK_SUCCESS||result==VK_SUBOPTIMAL_KHR)++m->mirrorPresented;else if(result!=VK_ERROR_OUT_OF_DATE_KHR)check(result,"Present spectator");if(result==VK_SUBOPTIMAL_KHR||result==VK_ERROR_OUT_OF_DATE_KHR)m->initMirror();}return;}
 Buffer grabbed;
 if(m->grab&&!m->vrMode){
  m->makeBuffer(grabbed,VkDeviceSize(m->swapExtent.width)*m->swapExtent.height*4,VK_BUFFER_USAGE_TRANSFER_DST_BIT);
  auto turn=[&](VkImageLayout from,VkImageLayout to){VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};b.oldLayout=from;b.newLayout=to;b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   b.image=m->swapImages[imageIndex];b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};b.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT;b.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&b);};
  turn(VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={m->swapExtent.width,m->swapExtent.height,1};
  vkCmdCopyImageToBuffer(cmd,m->swapImages[imageIndex],VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,grabbed.handle,1,&copy);
  turn(VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
 }
 // Submit: wait on image-acquired semaphore, signal ready semaphore, NO CPU wait.
 m->stamp(cmd,8);m->submitCommandsAsync(m->acquiredSems[m->frameIndex],m->readySemaphores[imageIndex]);
 // Present immediately.
 VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};present.waitSemaphoreCount=1;present.pWaitSemaphores=&m->readySemaphores[imageIndex];present.swapchainCount=1;present.pSwapchains=&m->swapchain;present.pImageIndices=&imageIndex;
 VkResult result=vkQueuePresentKHR(m->queue,&present);
 if(grabbed.handle){vkQueueWaitIdle(m->queue);const auto* from=static_cast<const std::uint32_t*>(grabbed.mapped);
  m->grab->assign(from,from+size_t(m->swapExtent.width)*m->swapExtent.height);
  if(m->swapFormat==VK_FORMAT_R8G8B8A8_UNORM)
   for(auto& p:*m->grab)p=(p&0xff00ff00u)|((p&255u)<<16)|((p>>16)&255u);
  m->grab=nullptr;m->destroy(grabbed);}
 if(result==VK_ERROR_OUT_OF_DATE_KHR||result==VK_SUBOPTIMAL_KHR||acquire==VK_SUBOPTIMAL_KHR){
  // Need to drain before recreating swapchain.
  check(vkWaitForFences(m->device,1,&m->fences[m->frameIndex],VK_TRUE,5000000000ull),"Wait for present fence");
  m->frameInFlight[m->frameIndex]=false;
  m->recreatePresentation();return;
 }
 if(result!=VK_SUCCESS)check(result,"Present swapchain");
 // Do NOT wait here — that's the whole point. The fence for this slot will
 // be waited on at the top of begin() when this slot comes around again.
}
}

namespace retro {std::uint64_t GpuRenderer::mirrorFrames()const{return m->mirrorPresented;}bool GpuRenderer::vrActive()const{return m->vrMode;}void GpuRenderer::setVrRenderScale(float scale){m->vrScale=std::clamp(std::isfinite(scale)?scale:1.f,.6f,1.f);}void GpuRenderer::setVrEye(int eye,const std::array<float,16>& clip){m->vrEye=eye;std::copy(clip.begin(),clip.end(),m->vrProjection.begin());m->vrProjection[16]=1;}}
