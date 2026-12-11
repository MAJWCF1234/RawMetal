#version 450
// Temporal anti-aliasing. The scene is rendered with a sub-pixel jitter each
// frame; this stage reprojects last frame's resolved image through the camera
// motion, clips it to the current 3x3 neighbourhood (variance clipping in
// YCoCg) and blends. Output alpha carries planar depth for next frame's
// disocclusion test. Runs only in the windowed path.
layout(set=0,binding=0) uniform sampler2D currentImage;
layout(set=0,binding=1) uniform sampler2D historyImage;
layout(set=0,binding=2) uniform sampler2D sceneImage;
layout(push_constant) uniform TaaParams {
 vec4 camera;    // x aspect, y focal, z far depth, w history valid
 vec4 jitter;    // xy current NDC jitter, z render width over output width (1 = full size)
 vec4 eye;       // xyz current eye, w history weight
 vec4 basis;     // current cy, sy, cp, sp
 vec4 prevEye;   // xyz previous eye
 vec4 prevBasis; // previous cy, sy, cp, sp
 vec4 frame;     // xy render texel size, zw output size in pixels
 vec4 pad;
} p;
layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;

vec3 toYCoCg(vec3 c){return vec3(0.25*c.r+0.5*c.g+0.25*c.b,0.5*c.r-0.5*c.b,-0.25*c.r+0.5*c.g-0.25*c.b);}
vec3 fromYCoCg(vec3 c){return vec3(c.x+c.y-c.z,c.x+c.z,c.x-c.y-c.z);}

vec3 worldFromView(vec3 v,vec3 eye,vec4 b){
 float forward=v.z*b.z-v.y*b.w;
 return eye+vec3(-v.x*b.y+forward*b.x,v.x*b.x+forward*b.y,v.y*b.z+v.z*b.w);
}
vec3 viewFromWorld(vec3 w,vec3 eye,vec4 b){
 vec3 d=w-eye;float forward=d.x*b.x+d.y*b.y;
 return vec3(-d.x*b.y+d.y*b.x,d.z*b.z-forward*b.w,forward*b.z+d.z*b.w);
}

// Sharper than bilinear for fetching history: bilinear softens the picture a little more every single frame.
vec3 historyBicubic(vec2 at){
 vec2 size=p.frame.zw,pos=at*size,centre=floor(pos-0.5)+0.5,f=pos-centre;
 vec2 w0=f*(-0.5+f*(1.0-0.5*f)),w1=1.0+f*f*(-2.5+1.5*f),w2=f*(0.5+f*(2.0-1.5*f)),w3=f*f*(-0.5+0.5*f);
 vec2 w12=w1+w2,t0=(centre-1.0)/size,t12=(centre+w2/w12)/size,t3=(centre+2.0)/size;
 vec4 sum=vec4(texture(historyImage,vec2(t12.x,t0.y)).rgb,1.0)*(w12.x*w0.y)
         +vec4(texture(historyImage,vec2(t0.x,t12.y)).rgb,1.0)*(w0.x*w12.y)
         +vec4(texture(historyImage,t12).rgb,1.0)*(w12.x*w12.y)
         +vec4(texture(historyImage,vec2(t3.x,t12.y)).rgb,1.0)*(w3.x*w12.y)
         +vec4(texture(historyImage,vec2(t12.x,t3.y)).rgb,1.0)*(w12.x*w3.y);
 return max(sum.rgb/max(sum.a,1e-4),vec3(0.0));
}

void main(){
 // Full size behaves as it always has. Everything marked "small" only happens when the scene is rendered shrunk.
 bool small=p.jitter.z<0.999;
 vec3 current;float depth,nearest,confidence=1.0;
 vec3 m1=vec3(0.0),m2=vec3(0.0);
 if(!small){
  current=texture(currentImage,uv).rgb;
  depth=texture(sceneImage,uv).a;nearest=depth;
  for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
   vec3 c=toYCoCg(texture(currentImage,uv+vec2(x,y)*p.frame.xy).rgb);m1+=c;m2+=c*c;
  }
 }else{
  // This frame's samples landed in slightly different places from last frame's (the jitter). Work out where each
  // really is, and let this screen pixel listen hardest to whichever fell closest to it.
  vec2 inSize=1.0/p.frame.xy,at=(uv+p.jitter.xy*0.5)*inSize-0.5,base=floor(at+0.5);
  ivec2 last=ivec2(inSize)-1;
  vec3 sum=vec3(0.0);float total=0.0;
  depth=texelFetch(sceneImage,clamp(ivec2(base),ivec2(0),last),0).a;nearest=depth;
  for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
   vec2 texel=base+vec2(x,y);ivec2 where=clamp(ivec2(texel),ivec2(0),last);
   vec3 c=texelFetch(currentImage,where,0).rgb;vec2 away=texel-at;
   float w=exp(-2.29*dot(away,away));sum+=c*w;total+=w;
   vec3 y3=toYCoCg(c);m1+=y3;m2+=y3*y3;
   // Edges follow the thing in front, or a thin rail gets reprojected with the wall behind it.
   float d=texelFetch(sceneImage,where,0).a;if(d>0.02&&nearest>0.02&&d<nearest)nearest=d;
  }
  current=sum/max(total,1e-4);
  vec2 miss=(base-at)/p.jitter.z;confidence=exp(-2.29*dot(miss,miss));
 }
 m1/=9.0;vec3 sigma=sqrt(max(m2/9.0-m1*m1,vec3(0.0)));

 // Reproject this pixel into the previous frame.
 vec2 prevUV=uv;float weight=p.eye.w;
 bool viewModel=depth<0.0;
 if(!viewModel){
  float d=nearest>0.02&&nearest<p.camera.z?nearest:p.camera.z;
  vec2 ndc=uv*2.0-1.0-p.jitter.xy;
  vec3 view=vec3(ndc.x*d/p.camera.y,-ndc.y*d/(p.camera.y*p.camera.x),d);
  vec3 world=worldFromView(view,p.eye.xyz,p.basis);
  vec3 prev=viewFromWorld(world,p.prevEye.xyz,p.prevBasis);
  if(prev.z<0.05)weight=0.0;
  else{
   vec2 prevNdc=vec2(prev.x*p.camera.y/prev.z,-prev.y*p.camera.y*p.camera.x/prev.z);
   // Move by how far the POINT moved. Using prevNdc as-is drags the jitter along and the whole
   // picture swims, even with the camera nailed down.
   prevUV=uv+(prevNdc-ndc)*0.5;
   if(any(lessThan(prevUV,vec2(0.0)))||any(greaterThan(prevUV,vec2(1.0))))weight=0.0;
   // Disocclusion: the history pixel must have been about as far away.
   float prevDepth=texture(historyImage,prevUV).a;
   // (small: a one-sample-wide edge flips between near and far with the jitter; the colour clip below handles those.)
   if(abs(prevDepth-prev.z)>0.08*prev.z+0.05&&!(small&&abs(nearest-depth)>0.08*depth))weight*=0.2;
  }
 }else weight*=0.75; // the viewmodel moves with the camera; a gentler history
 if(p.camera.w<0.5)weight=0.0;

 // How far this pixel moved, in screen pixels. A still pixel may trust its memory; a moving one must check it.
 float motion=clamp(length((prevUV-uv)*p.frame.zw)*0.5,0.0,1.0);
 float gamma=small?mix(1.75,1.0,motion):1.0;vec3 lo=m1-gamma*sigma,hi=m1+gamma*sigma;
 vec3 history=toYCoCg(small?historyBicubic(prevUV):texture(historyImage,prevUV).rgb);
 // Clip the history toward the current neighbourhood instead of clamping it.
 vec3 centre=0.5*(lo+hi),extent=0.5*(hi-lo)+1e-5;
 vec3 offset=history-centre;vec3 ratio=abs(offset)/extent;float t=max(ratio.x,max(ratio.y,ratio.z));
 if(t>1.0)history=centre+offset/t;
 vec3 resolved;
 if(!small)resolved=fromYCoCg(mix(toYCoCg(current),history,weight));
 else{
  // Take a lot from a sample that landed here, next to nothing from one that landed beside us.
  float take=mix(0.03,0.2,confidence);take=max(take,0.08*motion);
  if(weight<0.5)take=max(take,1.0-weight); // fresh history, behind us, or newly uncovered
  // Weigh by 1/(1+brightness) so one blazing sample cannot flash the whole pixel.
  vec3 old=fromYCoCg(history);float a=take/(1.0+dot(current,vec3(0.25,0.5,0.25))),b=(1.0-take)/(1.0+dot(old,vec3(0.25,0.5,0.25)));
  resolved=(current*a+old*b)/(a+b);
 }
 outColor=vec4(max(resolved,vec3(0.0)),depth);
}
