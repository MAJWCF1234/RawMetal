#version 450
// First post stage: screen-space ambient occlusion and one-bounce indirect
// light from the scene's linear radiance (RGB) and planar depth (alpha).
// Output: rgb indirect light, a open-sky fraction. The compose stage blurs it.
layout(set=0,binding=0) uniform sampler2D sceneImage;
layout(push_constant) uniform PostParams {
 vec4 camera;   // x AO strength (negative: debug view), y aspect, z focal, w radius (m)
 vec4 haze;     // rgb linear haze colour, w density per metre
 vec4 frame;    // xy texel size, z scene pixels to one of this stage's, w unused
 vec4 grade;    // x shadow lift, y warm highlights, z cool shadows, w far depth
 vec4 lights[4];// view-space lamp positions (xyz) and power (w)
} p;
layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;

// This stage may be drawn at half size (frame.z is 2): each of its pixels stands for one real pixel of the
// scene, never the average of four, or every silhouette grows a surface halfway between itself and the wall.
vec2 here=vec2(0.0);
void pickPixel(){
 ivec2 size=textureSize(sceneImage,0),pixel=min(ivec2(gl_FragCoord.xy)*int(p.frame.z+0.5),size-1);
 here=(vec2(pixel)+0.5)*p.frame.xy;
}

float depthAt(vec2 at){return texture(sceneImage,clamp(at,vec2(0.0),vec2(1.0))).a;}
vec3 viewPosition(vec2 at,float depth){
 vec2 ndc=at*2.0-1.0;
 return vec3(ndc.x*depth/p.camera.z,-ndc.y*depth/(p.camera.z*p.camera.y),depth);
}
// Neighbours on the viewmodel (negative depth) or sky stand in as this surface.
float normalDepth(vec2 at,float fallback){float d=depthAt(at);return d>0.02?d:fallback;}
vec3 viewNormal(vec2 at,vec3 center){
 // Depth is stored at half precision (~11 bits): a 3-pixel baseline keeps the
 // quantisation steps from tilting normals into contour rings and stripes.
 vec2 t=p.frame.xy*3.0;
 vec3 r=viewPosition(at+vec2(t.x,0),normalDepth(at+vec2(t.x,0),center.z)),l=viewPosition(at-vec2(t.x,0),normalDepth(at-vec2(t.x,0),center.z));
 vec3 d=viewPosition(at+vec2(0,t.y),normalDepth(at+vec2(0,t.y),center.z)),u=viewPosition(at-vec2(0,t.y),normalDepth(at-vec2(0,t.y),center.z));
 vec3 dx=abs(r.z-center.z)<abs(center.z-l.z)?r-center:center-l;
 vec3 dy=abs(d.z-center.z)<abs(center.z-u.z)?d-center:center-u;
 vec3 n=normalize(cross(dy,dx));
 return dot(n,center)>0.0?-n:n;
}
// 4x4 Bayer rotation: the compose stage's 4x4 blur cancels the pattern exactly.
float bayer4(vec2 pixel){
 ivec2 q=ivec2(mod(pixel,4.0));
 const float m[16]=float[16](0.,8.,2.,10.,12.,4.,14.,6.,3.,11.,1.,9.,15.,7.,13.,5.);
 return (m[q.y*4+q.x]+0.5)/16.0;
}

// The last hand's width. The wide kernel (and a lamp's shadow map) steps clean over an eight centimetre table leg, and then
// the table hovers. Eight taps in a small dome on the surface: what crowds it there shuts out the light, whichever it is.
// Written out twice (occlusion.frag, shadow.frag), for the fill and for the lamps; change both.
float contactOpen(vec3 center,vec3 normal,float turn){
 const float Reach=0.22;float fade=1.0-smoothstep(9.0,15.0,center.z);if(fade<=0.0)return 1.0;
 vec3 side=normalize(abs(normal.z)<0.8?cross(normal,vec3(0.0,0.0,1.0)):cross(normal,vec3(0.0,1.0,0.0))),other=cross(normal,side);
 float bias=0.008+center.z*0.0025,shut=0.0,total=0.0;
 for(int i=0;i<8;++i){
  float r=(float(i)+0.5)/8.0,angle=turn*6.2831853+float(i)*2.3999632,weight=(1.05-r)*(1.05-r);total+=weight;
  vec3 q=center+(side*cos(angle)+other*sin(angle))*Reach*r+normal*(bias*1.5+Reach*0.4*r);if(q.z<0.08)continue;
  vec2 at=vec2(q.x*p.camera.z/q.z,-q.y*p.camera.z*p.camera.y/q.z)*0.5+0.5;if(any(lessThan(at,vec2(0.0)))||any(greaterThan(at,vec2(1.0))))continue;
  float d=depthAt(at);
  // Something nearer than the tap, but not so much nearer that it is only passing in front.
  if(d>0.02&&d<q.z-bias)shut+=weight*(1.0-smoothstep(0.25,0.5,q.z-d));}
 // One tap in eight is a table leg, four are a wall: the first has to show and the second has to stop somewhere.
 // Near taps count most, so it fades off the thing instead of ending in a black halo round every fire cabinet.
 float left=1.0-shut/total;return mix(1.0,left*left,fade);
}

// The first-person viewmodel writes negative depth: it neither receives nor
// casts screen-space occlusion.
const float ViewModelDepth=0.02;
void main(){
 pickPixel();float depth=depthAt(here);
 if(depth<ViewModelDepth||depth>=min(p.grade.w,60.0)){outColor=vec4(0.0,0.0,0.0,1.0);return;}
 vec3 center=viewPosition(here,depth),normal=viewNormal(here,center);
 const int Samples=12;
 float radius=p.camera.w,occlusion=0.0;vec3 bounce=vec3(0.0);
 // Clamp the search to 4% of the screen: a 12% radius up close pasted
 // offset copies of the wall texture through the bounce term.
 vec2 screenRadius=min(vec2(radius*p.camera.z*0.5/depth,radius*p.camera.z*p.camera.y*0.5/depth),vec2(0.04));
 float rotation=bayer4(gl_FragCoord.xy)*6.2831853;
 for(int i=0;i<Samples;++i){
  float t=(float(i)+0.5)/float(Samples);
  float angle=rotation+float(i)*2.3999632;
  vec2 at=clamp(here+vec2(cos(angle),sin(angle))*screenRadius*sqrt(t),vec2(0.0),vec2(1.0));
  vec4 sampleScene=texture(sceneImage,at);
  if(sampleScene.a<0.0)continue;
  vec3 toSample=viewPosition(at,sampleScene.a)-center;
  float distance2=dot(toSample,toSample);
  float falloff=clamp(1.0-distance2/(radius*radius*4.0),0.0,1.0);
  float facing=dot(normal,toSample)*inversesqrt(distance2+1e-4);
  // Ignore samples within the depth quantisation of this surface.
  if(abs(toSample.z)<depth*0.004+0.01)facing=min(facing,0.0);
  occlusion+=max(facing-0.2,0.0)*1.25*falloff;
  // Surfaces in front of this one reflect their light onto it.
  bounce+=sampleScene.rgb*max(facing,0.0)*falloff;
 }
 // post.frag raises this to the fourth power. A straight clamp hit nought half way out and stayed there: every box on a wall
 // wore a black frame with a hard edge. The exponential is as dark at the joint and lets go gradually.
 float open=exp(-occlusion/float(Samples)*abs(p.camera.x)*2.0);
 open*=mix(0.55,1.0,contactOpen(center,normal,bayer4(gl_FragCoord.xy)));
 outColor=vec4(bounce/float(Samples),max(open*open,0.12));
}
