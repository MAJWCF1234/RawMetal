#include "WaterRipples.h"
#include <algorithm>
#include <cmath>
namespace retro::ripples {
Cut cut(const Field& field,float left,float near,float right,float far,float coarse,int fine,int budget){
 Cut out;out.fine=fine;float x1,y1,x2,y2;
 if(right<=left||far<=near)return out;
 if(!field.bounds(x1,y1,x2,y2)||x2<=left||x1>=right||y2<=near||y1>=far){out.still.push_back({left,near,right,far});return out;}
 // Snapped to the coarse grid laid from the basin's corner, inside the basin.
 const float gx1=std::max(left,left+std::floor((x1-left)/coarse)*coarse),gy1=std::max(near,near+std::floor((y1-near)/coarse)*coarse);
 const float gx2=std::min(right,left+std::ceil((x2-left)/coarse)*coarse),gy2=std::min(far,near+std::ceil((y2-near)/coarse)*coarse);
 if(gy1>near)out.still.push_back({left,near,right,gy1});if(gy2<far)out.still.push_back({left,gy2,right,far});
 if(gx1>left)out.still.push_back({left,gy1,gx1,gy2});if(gx2<right)out.still.push_back({gx2,gy1,right,gy2});
 for(float y=gy1;y<gy2-1e-4f;y+=coarse)for(float x=gx1;x<gx2-1e-4f;x+=coarse){const Cut::Cell c{x,y,std::min(x+coarse,gx2),std::min(y+coarse,gy2)};
  (field.touches(c.x1,c.y1,c.x2,c.y2)?out.moving:out.still).push_back(c);}
 if(!out.moving.empty()&&int(out.moving.size())*fine*fine>budget)out.fine=std::max(3,int(std::sqrt(float(budget)/float(out.moving.size()))));
 return out;}
}
