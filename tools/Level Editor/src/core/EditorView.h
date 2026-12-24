#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
namespace retro {
// Editor-only draw controls. Geometry, materials and collision remain native.
struct EditorFloorView {
  float bottom=0,top=0,opacity=1;
  std::array<std::uint32_t,24> mask{};
};
// Where a point of the map lands on the picture, and which way the pointer looks: one lens for both. There used to be two
// copies of this sum, one of them thought every pane was 16 by 9, and the outlines slid off whatever they were round.
struct EditorLens {
  float x=0,y=0,z=0,yaw=0,pitch=0;             // the eye; radians
  float focal=1,width=1600,height=900;         // the canvas the marks are drawn on, stretched over the pane
  float shape=9.f/16.f;                        // the pane itself: height over width
  float focalY()const{return focal*(height/width)/(shape>.001f?shape:.001f);}
  float depth(float px,float py,float pz)const{
    return ((px-x)*std::cos(yaw)+(py-y)*std::sin(yaw))*std::cos(pitch)+(pz-z)*std::sin(pitch);
  }
  bool project(float px,float py,float pz,float& sx,float& sy)const{
    const float d=depth(px,py,pz);if(d<.035f)return false;
    const float ca=std::cos(yaw),sa=std::sin(yaw),along=(px-x)*ca+(py-y)*sa;
    sx=width*.5f+focal*(-(px-x)*sa+(py-y)*ca)/d;
    sy=height*.5f-focalY()*((pz-z)*std::cos(pitch)-along*std::sin(pitch))/d;
    return std::isfinite(sx)&&std::isfinite(sy);
  }
  void ray(float sx,float sy,float& dx,float& dy,float& dz)const{
    const float ca=std::cos(yaw),sa=std::sin(yaw),cp=std::cos(pitch),sp=std::sin(pitch);
    const float nx=(sx-width*.5f)/focal,ny=(height*.5f-sy)/focalY();
    dx=ca*cp-sa*nx-ca*sp*ny;dy=sa*cp+ca*nx-sa*sp*ny;dz=sp+cp*ny;
  }
};
struct EditorGuide {
  float ax=0,ay=0,az=0,bx=0,by=0,bz=0;
  int kind=0; // 0 outline, 1 upper edge, 2 lower edge, 3 footprint corner
};
}
