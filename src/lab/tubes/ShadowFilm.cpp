// shadow-film: the painted shadow is one shape (renderer/ShadowFilm.h). A body of forty overlapping pieces laid on the floor
// has to come out covering every spot once, solid in the middle, soft at the edge, gone at the end of its reach, and in the
// same place wherever he stands.
#include "lab/Lab.h"
#include "renderer/ShadowFilm.h"
#include <chrono>
#include <cmath>
#include <fstream>
#include <string>
namespace retro::lab {
namespace {
// How dark one spot of the floor ends up, and from how many layers.
struct Spot {int layers=0;float dark=0,z=0;};
Spot look(const std::vector<MeshTriangle>& film,float x,float y){Spot s;for(const auto& f:film){const auto* v=f.v;const auto side=[&](int a,int b){return (v[b].p.x-v[a].p.x)*(y-v[a].p.y)-(v[b].p.y-v[a].p.y)*(x-v[a].p.x);};
  const float area=(v[1].p.x-v[0].p.x)*(v[2].p.y-v[0].p.y)-(v[1].p.y-v[0].p.y)*(v[2].p.x-v[0].p.x),a=side(1,2)/area,b=side(2,0)/area,c=side(0,1)/area;if(a<=0||b<=0||c<=0)continue;
  ++s.layers;const float u=v[0].u*a+v[1].u*b+v[2].u*c;s.dark+=(u*float(shadowfilm::Ramp)-.5f)/63.f;s.z=v[0].p.z*a+v[1].p.z*b+v[2].p.z*c;}return s;}
void block(std::vector<MeshTriangle>& out,float x0,float y0,float x1,float y1,bool back=false){MeshTriangle t{};t.v[0].p={x0,y0,0};t.v[1].p={x1,y0,0};t.v[2].p={x1,y1,0};auto u=t;u.v[1].p={x1,y1,0};u.v[2].p={x0,y1,0};if(back){std::swap(t.v[1],t.v[2]);std::swap(u.v[1],u.v[2]);}out.push_back(t);out.push_back(u);}
bool play(){
 std::ofstream o("shadow-film.txt");bool ok=true;const auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();};
 const auto floor=[](float x,float){return x>5.5f?.3f:.025f;};std::vector<MeshTriangle> in,out;
 const auto body=[&](float dx){in.clear();block(in,4+dx,4,6+dx,4.6f);for(int i=0;i<20;++i)block(in,4.1f+.08f*float(i)+dx,4.05f,4.5f+.08f*float(i)+dx,4.55f,i%2);block(in,4.9f+dx,4.6f,5.1f+dx,5.4f);};
 body(0);shadowfilm::merge(in,{4,4.3f},0,floor,out);
 int doubled=0,thin=0,outside=0;for(float x=3.5f;x<6.6f;x+=.0173f)for(float y=3.5f;y<6;y+=.0191f){const auto s=look(out,x,y);doubled+=s.layers>1;const bool in1=x>4.12f&&x<5.88f&&y>4.12f&&y<4.48f,off=x<3.85f||x>6.15f||y<3.85f||y>5.55f;thin+=in1&&s.dark<.98f;outside+=off&&s.dark>.01f;}
 check(!out.empty()&&doubled==0,"forty pieces one over another, and no spot of the floor has two layers ("+std::to_string(doubled)+", "+std::to_string(out.size())+" faces)");
 check(thin==0,"solid all through the middle ("+std::to_string(thin)+")");check(outside==0,"and nothing where he is not ("+std::to_string(outside)+")");
 const float edge=look(out,4.713f,4.002f).dark;check(edge>.2f&&edge<.8f,"half dark on the outline itself: soft ("+std::to_string(edge)+")");
 check(look(out,5.013f,5.2f).dark>.9f,"an arm sticks out as an arm");check(std::fabs(look(out,5.813f,4.31f).z-.3f)<.001f&&std::fabs(look(out,4.413f,4.31f).z-.025f)<.001f,"it lies on the step as well as the floor");
 shadowfilm::merge(in,{4,4.3f},2,floor,out);const float a=look(out,4.2f,4.31f).dark,b=look(out,5.01f,4.31f).dark,c=look(out,5.9f,4.31f).dark;check(a>.95f&&b>.6f&&b<.95f&&c<.05f,"it fades the further it falls ("+std::to_string(a)+", "+std::to_string(b)+", "+std::to_string(c)+")");
 // Half of him over the edge of a deck.
 shadowfilm::merge(in,{4,4.3f},0,[](float x,float){return x>5.51f?-1e9f:2.025f;},out);check(look(out,5.313f,4.31f).dark>.95f&&look(out,5.713f,4.31f).layers==0,"at the edge of a deck it stops, and does not hang down");
 // A step sideways moves the shape and not its edge: the grid is the floor's.
 float worst=0;body(.05f);shadowfilm::merge(in,{4,4.3f},0,floor,out);std::vector<MeshTriangle> still;body(0);shadowfilm::merge(in,{4,4.3f},0,floor,still);for(float x=4.3f;x<5.7f;x+=.037f)worst=std::max(worst,std::fabs(look(out,x,4.013f).dark-look(still,x,4.013f).dark));
 check(worst<.01f,"the edge along his side does not crawl as he moves ("+std::to_string(worst)+")");
 shadowfilm::merge(in,{4,4.3f},0,floor,out,.5f);check(std::fabs(look(out,5.013f,4.31f).dark-.5f)<.02f,"half as dark where a second lamp fills it in");
 in.clear();shadowfilm::merge(in,{0,0},4,floor,out);check(out.empty(),"nothing in, nothing out");
 // What it costs: a man of three thousand faces, bent over.
 in.clear();for(int i=0;i<1500;++i){const float t=float(i)*.0193f,x=5+.9f*std::sin(t),y=5+.3f*std::cos(t*1.7f);block(in,x,y,x+.04f,y+.05f,i&1);}
 const auto from=std::chrono::steady_clock::now();for(int i=0;i<200;++i)shadowfilm::merge(in,{4,5},4,floor,out);const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-from).count()/200;
 check(ms<.5,"a man's shadow takes "+std::to_string(ms)+" ms, "+std::to_string(out.size())+" faces for his "+std::to_string(in.size()));
 return ok;
}
const bool a=add({.name="shadow-film",.summary="the painted shadow is one shape: one layer, solid, soft, fading, still (shadow-film.txt)",.needsGpu=false,.standalone=+[]{return play();}});
}
}
