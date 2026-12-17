#include "SoftwareRenderer.h"
#include "core/BootHardware.h"
#include "Materials.h"
#include <atomic>
#include <thread>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace retro {
static Point3 unitNormal(Point3 n){float length=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);return length>.00001f?n*(1/length):Point3{0,0,1};}
void SoftwareRenderer::attachNormal(Texture& texture,int resource,bool greenUp,float reliefScale){
 auto source=loadTexture(resource);
 if(source.width!=texture.width||source.height!=texture.height)throw std::runtime_error("Normal map dimensions do not match the color map");
 prepareDecal(texture,false);texture.normalLevels.clear();std::vector<Point3> normals;normals.reserve(source.pixels.size());
 for(auto pixel:source.pixels){float x=std::clamp((int((pixel>>16)&255)-128)/127.f,-1.f,1.f),y=std::clamp((int((pixel>>8)&255)-128)/127.f,-1.f,1.f),z=(pixel&255)/127.5f-1.f;
  // Authored green-up normals use -V because image sampling runs downwards.
  normals.push_back(unitNormal({x,greenUp?-y:y,z}));
 }
 texture.normalLevels.push_back(std::move(normals));int width=texture.width,height=texture.height;
 while(width>1||height>1){int nw=std::max(1,width/2),nh=std::max(1,height/2);std::vector<Point3> next(size_t(nw*nh));auto&previous=texture.normalLevels.back();
  for(int y=0;y<nh;++y)for(int x=0;x<nw;++x){Point3 sum{};for(int j=0;j<2;++j)for(int i=0;i<2;++i)sum=sum+previous[std::min(height-1,y*2+j)*width+std::min(width-1,x*2+i)];next[y*nw+x]=unitNormal(sum);}
  texture.normalLevels.push_back(std::move(next));width=nw;height=nh;
 }
 texture.parallaxScale=reliefScale;
 if(reliefScale<=0)return;
 // Normal Z describes slope, not height. Derive shallow relief once from
 // local color contrast, keeping the authored normal map for lighting.
 texture.relief.resize(texture.pixels.size());
 auto luminance=[&](int x,int y){auto p=texture.pixels[size_t((y+texture.height)%texture.height*texture.width+(x+texture.width)%texture.width)];return (.2126f*float((p>>16)&255)+.7152f*float((p>>8)&255)+.0722f*float(p&255))/255.f;};
 for(int y=0;y<texture.height;++y)for(int x=0;x<texture.width;++x){float mean=0;for(int j=-2;j<=2;++j)for(int i=-2;i<=2;++i)mean+=luminance(x+i,y+j);mean/=25.f;float reliefValue=std::clamp(.5f+(luminance(x,y)-mean)*1.35f,0.f,1.f);texture.relief[size_t(y*texture.width+x)]=std::uint8_t(std::round(reliefValue*255.f));}
}
void SoftwareRenderer::deriveSurfaceNormal(Texture& texture,float strength){
 if(texture.width<2||texture.height<2)return;
 prepareDecal(texture,false);
 // Every neighborhood reads the same gamma-decoded source pixels. Decode
 // once per texel rather than repeating three pow calls for all 25 samples.
 // Keep the original float expression and neighborhood summation order.
 std::vector<float> linearLuminance(texture.pixels.size());
 // The same pow per channel value, looked up (256 values, not three pows a texel).
 static const auto decode=[]{std::array<float,256> t{};for(int i=0;i<256;++i)t[size_t(i)]=std::pow(float(i)/255.f,2.2f);return t;}();
 for(size_t i=0;i<texture.pixels.size();++i){auto p=texture.pixels[i];float r=decode[(p>>16)&255],g=decode[(p>>8)&255],b=decode[p&255];linearLuminance[i]=.2126f*r+.7152f*g+.0722f*b;}
 auto luminance=[&](int x,int y){x=(x%texture.width+texture.width)%texture.width;y=(y%texture.height+texture.height)%texture.height;return linearLuminance[size_t(y*texture.width+x)];};
 std::vector<float> height(texture.pixels.size());
 // Away from the edges no tap wraps: index directly, adding in the same order.
 for(int y=0;y<texture.height;++y)for(int x=0;x<texture.width;++x){float neighborhood=0;
  if(x>=2&&y>=2&&x+2<texture.width&&y+2<texture.height){const float* row=linearLuminance.data()+size_t(y-2)*texture.width+x;
   for(int oy=0;oy<5;++oy,row+=texture.width)for(int ox=-2;ox<=2;++ox)neighborhood+=row[ox];}
  else for(int oy=-2;oy<=2;++oy)for(int ox=-2;ox<=2;++ox)neighborhood+=luminance(x+ox,y+oy);
  height[size_t(y*texture.width+x)]=luminance(x,y)-neighborhood/25.f;}
 auto sampleHeight=[&](int x,int y){x=(x%texture.width+texture.width)%texture.width;y=(y%texture.height+texture.height)%texture.height;return height[size_t(y*texture.width+x)];};
 texture.normalLevels.clear();std::vector<Point3> normals;normals.reserve(height.size());
 for(int y=0;y<texture.height;++y)for(int x=0;x<texture.width;++x){float dx=(sampleHeight(x+1,y)-sampleHeight(x-1,y))*.5f,dy=(sampleHeight(x,y+1)-sampleHeight(x,y-1))*.5f;Point3 n{-dx*strength,dy*strength,1.f};float length=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);normals.push_back(n*(1.f/length));}
 texture.normalLevels.push_back(std::move(normals));int width=texture.width,heightPixels=texture.height;
 while(width>1||heightPixels>1){int nw=std::max(1,width/2),nh=std::max(1,heightPixels/2);std::vector<Point3> next(size_t(nw*nh));auto&previous=texture.normalLevels.back();for(int y=0;y<nh;++y)for(int x=0;x<nw;++x){Point3 sum{};for(int j=0;j<2;++j)for(int i=0;i<2;++i)sum=sum+previous[std::min(heightPixels-1,y*2+j)*width+std::min(width-1,x*2+i)];float length=std::sqrt(sum.x*sum.x+sum.y*sum.y+sum.z*sum.z);next[size_t(y*nw+x)]=length>.00001f?sum*(1.f/length):Point3{0,0,1};}texture.normalLevels.push_back(std::move(next));width=nw;heightPixels=nh;}
}
void SoftwareRenderer::applyMaterial(Texture& texture,int material,const char* name){
 if(texture.width<2||texture.height<2||texture.pixels.size()!=size_t(texture.width)*size_t(texture.height))return;
 const auto m=Material(std::clamp(material,0,int(Material::Count)-1));const auto& range=materialRange(m);const bool clamp=texture.clampEdges;
 // The micro-normal comes from the albedo as shipped, before a metal's texels are brought to their F0.
 if(texture.normalLevels.empty()&&range.normal>0)deriveSurfaceNormal(texture,range.normal);
 texture.material=std::uint8_t(m);
 texture.surfaceMap=deriveSurfaceMap(texture.pixels,texture.width,texture.height,m,name?name:"");
 prepareDecal(texture,clamp);
 // The finish values the paths without a surface map read: the class's mean.
 texture.metalness=range.metal?.99f:0.f;texture.polish=0;
 // (Under .5: surface.z carries the blend code in its whole part, so an opaque gloss over .5 would draw additive.)
 texture.glossStrength=std::clamp(1.f-(range.lo+range.hi)*.5f,.02f,texture.liquid||texture.transparent?.95f:.48f);
}
SoftwareRenderer::Texture SoftwareRenderer::wallRows(const Texture& from,int first,int last,bool mirror){
 Texture t=from;t.band=0;t.above=nullptr;const int w=from.width,h=from.height;
 // Mirrored, the rows run down and then back up, so both ends are row `first` and no seam shows.
 auto row=[&](int y){const float at=(y+.5f)/float(h);return first+std::min(last-first-1,int((mirror?1.f-std::fabs(at*2-1):at)*float(last-first)));};
 auto rows=[&](auto& to,const auto& of){if(of.size()==size_t(w)*size_t(h))for(int y=0;y<h;++y)std::copy_n(of.begin()+size_t(row(y))*w,w,to.begin()+size_t(y)*w);};
 rows(t.pixels,from.pixels);rows(t.surfaceMap,from.surfaceMap);rows(t.relief,from.relief);prepareDecal(t,from.clampEdges);
 if(!from.normalLevels.empty()){rows(t.normalLevels[0],from.normalLevels[0]);
  if(mirror)for(size_t i=size_t(h/2)*w;i<t.normalLevels[0].size();++i)t.normalLevels[0][i].y*=-1; // upside down, so its bumps are too
  for(size_t level=1;level<t.normalLevels.size();++level){const auto& big=t.normalLevels[level-1];const int bw=std::max(1,w>>(level-1)),bh=std::max(1,h>>(level-1)),nw=std::max(1,bw/2),nh=std::max(1,bh/2);
   for(int y=0;y<nh;++y)for(int x=0;x<nw;++x){Point3 sum{};for(int j=0;j<2;++j)for(int i=0;i<2;++i)sum=sum+big[size_t(std::min(bh-1,y*2+j)*bw+std::min(bw-1,x*2+i))];t.normalLevels[level][size_t(y*nw+x)]=unitNormal(sum);}}}
 return t;
}
void SoftwareRenderer::applyMaterials(std::vector<MaterialJob>& jobs){
 // Largest first, so no core is left with one big atlas at the end.
 std::sort(jobs.begin(),jobs.end(),[](const MaterialJob& a,const MaterialJob& b){return a.texture->pixels.size()>b.texture->pixels.size();});
 std::atomic<size_t> next{0};const unsigned count=retro::bootHardware().workers();std::vector<std::thread> workers;
 for(unsigned i=0;i<count;++i)workers.emplace_back([&]{for(size_t k;(k=next++)<jobs.size();)applyMaterial(*jobs[k].texture,jobs[k].material,jobs[k].name.c_str());});
 for(auto& worker:workers)worker.join();
 // The lab reads the records in a fixed order whatever finished first.
 std::sort(materialRecords().begin(),materialRecords().end(),[](const MaterialRecord& a,const MaterialRecord& b){return a.name!=b.name?a.name<b.name:a.texels<b.texels;});
}
Point3 SoftwareRenderer::sampleNormal(const Texture& texture,float u,float v,float lod){
 if(texture.normalLevels.empty())return {0,0,1};u-=std::floor(u);v-=std::floor(v);
 lod=std::clamp(lod,0.f,float(texture.normalLevels.size()-1));int level=int(lod);
 auto fetch=[&](int at){int width=std::max(1,texture.width>>at),height=std::max(1,texture.height>>at);return texture.normalLevels[at][std::min(height-1,int(v*height))*width+std::min(width-1,int(u*width))];};
 auto a=fetch(level);if(size_t(level+1)==texture.normalLevels.size())return a;float blend=lod-level;
 // Interpolated directions must stay unit length or relief darkens at mip transitions.
 return unitNormal(a*(1-blend)+fetch(level+1)*blend);
}
bool SoftwareRenderer::testNormalMapping(){
 std::ofstream report("normal-mapping-test.txt");
 Texture blendTest{2,2,{}};blendTest.normalLevels={std::vector<Point3>(4,Point3{.6f,0,.8f}),{{0,0,1}}};
 auto blended=sampleNormal(blendTest,.2f,.3f,.5f);
 if(std::fabs(blended.x*blended.x+blended.y*blended.y+blended.z*blended.z-1)>.001f)return false;
 std::vector<const Texture*> mapped{&m_wall,&m_pressureWall,&m_bulkhead,&m_floor,&m_pressureFloor};for(const auto&texture:m_surfaceTextures)mapped.push_back(&texture);
 for(auto* texture:mapped){
  if(texture->normalLevels.size()!=texture->mips.size()+1)return false;
  if((texture->parallaxScale>0&&texture->relief.size()!=texture->pixels.size())||(texture->parallaxScale==0&&!texture->relief.empty()))return false;
  for(auto n:texture->normalLevels[0])if(!std::isfinite(n.x+n.y+n.z)||std::fabs(n.x*n.x+n.y*n.y+n.z*n.z-1)>.001f)return false;
 }
 Texture material{16,16,std::vector<std::uint32_t>(256,0xff888888)};material.normalLevels={{}};
 for(int y=0;y<16;++y)for(int x=0;x<16;++x)material.normalLevels[0].push_back({x<8?.6f:-.6f,0,.8f});
 auto render=[&](Point3 direction){clear(0);std::fill(m_zbuffer.begin(),m_zbuffer.end(),9999.f);NormalLighting lighting;lighting.directions[0]=direction;lighting.weights[0]=1;
  triangle3D({{-1,-1,2},0,1},{{1,-1,2},1,1},{{1,1,2},1,0},material,1,&lighting);
  triangle3D({{-1,-1,2},0,1},{{1,1,2},1,0},{{-1,1,2},0,0},material,1,&lighting);return m_pixels;
 };
 auto left=render({-.8f,0,-.6f}),right=render({.8f,0,-.6f});size_t a=size_t((m_height/2)*m_width+m_width/2-60),b=a+120;
 int dl=int(left[a]&255)-int(right[a]&255),dr=int(left[b]&255)-int(right[b]&255);
 if(std::abs(dl)<10||std::abs(dr)<10||dl*dr>=0)return false;
 for(auto&n:material.normalLevels[0])n={0,0,1};left=render({-.8f,0,-.6f});right=render({.8f,0,-.6f});
 if(left!=right)return false;
 report<<"Authored matching maps, unit normal decoding, mip chains, opposed light directions producing opposed relief, neutral maps preserving base shading: PASS\n";return true;
}
}
