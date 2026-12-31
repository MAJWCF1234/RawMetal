#version 450
#extension GL_GOOGLE_include_directive : enable
layout(set=0,binding=0) uniform sampler2D colorMap;
layout(set=0,binding=1) uniform sampler2D normalMap;
layout(set=0,binding=2) uniform sampler2D emissionMap;
layout(set=0,binding=3) uniform sampler2D reliefMap;
layout(push_constant) uniform ViewState { vec4 eyeYaw; vec4 basis; vec4 effects; vec4 fogLights[4]; vec4 atmosphere; } view;
layout(set=1,binding=0) uniform StereoProjection {mat4 clip;vec4 enabled;vec4 fogIntensity;vec4 darkness;vec4 fogTone[4];} stereo;
// Per-pixel lamps: a world-space grid lists up to 16 lamps per cell. Lamp i is
// lamps[2i] = position, range and lamps[2i+1] = intensity, shadow slot, tone.
// scatter.w is 1 when the shadow stage carries the lamp shafts this frame.
#include "glass.glsl"
layout(std430,set=1,binding=2) readonly buffer LampGrid {vec4 origin;ivec4 size;ivec4 flags;vec4 eye;vec4 basis;vec4 sun;vec4 sunColor;vec4 cascades[12];vec4 flashes[4];vec4 flashTones[4];vec4 scatter;vec4 skyAmbient;vec4 viewFade;vec4 water[164];vec4 probeInfo;vec4 probeVolumes[16];vec4 reflections[144];uvec4 probeCells[288];vec4 lamps[512];uint cells[262144];GLASS_TABLE} lampGrid;
layout(set=1,binding=5) uniform sampler3D probeAtlas;
layout(set=1,binding=6) uniform samplerCubeArray reflectionAtlas;
// Soft particles: the room's planar depth (the scene target's alpha) once the room is drawn.
layout(set=1,binding=7) uniform sampler2D sceneDepth;
// The split-sum environment BRDF (Materials.h envBrdfTable): scale and bias of F0, by NoV (u) and
// roughness (v), height-correlated Smith GGX.
layout(set=1,binding=8) uniform sampler2D envBrdfMap;
// Where each resident map is wet (renderer/Wetness.h): a layer per probe slot, r wet, g puddles,
// b wall streaks, a the wet floor's height in tenths of a metre over the slot's volume origin.
layout(set=1,binding=9) uniform sampler2DArray wetAtlas;
// Weather noise, tileable (tools/library/make_weather_masks.py). 0: big cracks, hairline web, breakup, blotches.
// 1: runs, rust, grain, small cracks. The cracks are dark on light; the rest spread evenly over 0-1.
layout(set=1,binding=10) uniform sampler2D weatherMap[2];
// The waves on the water near the eye (game/WaterField.h pack): height / 25 cm, lean / 2, froth.
layout(set=1,binding=11) uniform sampler2D waveMap;
// Three sun cascades (orthographic radial depth), compared in hardware.
layout(set=1,binding=4) uniform sampler2DArrayShadow sunShadows;
// Six radial-depth faces per lamp, compared in hardware with bilinear PCF.
layout(set=1,binding=3) uniform sampler2DArrayShadow lampShadows;
layout(location=0) in vec2 uv;
layout(location=1) in vec4 lighting;
layout(location=2) in vec4 light0;
layout(location=3) in vec4 light1;
layout(location=4) in vec4 surface;
// The open-air point that joins this face to its lamps' rooms: its height (scene.vert).
layout(location=5) in float bounceAir;
// The inside of something (FIXTURE hollow=1, Scene3D.cpp): the room's probes stand outside it and have no idea.
#define inHollow (bounceAir>2048.0)
layout(location=6) in vec3 inWorldPos;
// The shaded point: the interpolated position, moved onto the recorded
// surface for Painterly Horizon LOD impostors.
vec3 worldPos;
layout(location=7) in float parallaxScale;
layout(location=8) in vec4 impostor;
layout(location=0) out vec4 outColor;
// Material target for the post pass: roughness, wetness, direct-light share.
layout(location=1) out vec4 outMaterial;

// Pixel-art filtering: snap to the texel centre and blend only across a
// one-pixel seam, so magnified PSX texels stay square without stair-stepping.
// Fades back to the original coordinate once a texel spans under a pixel.
vec2 crispTexelUV(vec2 coordinate,vec2 dx,vec2 dy){
 vec2 size=vec2(textureSize(colorMap,0));
 vec2 t=coordinate*size,footprint=max((abs(dx)+abs(dy))*size,vec2(0.00001));
 vec2 seam=floor(t+0.5);
 vec2 crisp=seam+clamp((t-seam)/footprint,-0.5,0.5);
 return mix(crisp,t,smoothstep(0.5,1.0,max(footprint.x,footprint.y)))/size;
}

const vec3 ShadowFace[6]=vec3[6](vec3(1,0,0),vec3(-1,0,0),vec3(0,1,0),vec3(0,-1,0),vec3(0,0,1),vec3(0,0,-1));
const vec3 ShadowUp[6]=vec3[6](vec3(0,0,1),vec3(0,0,1),vec3(0,0,1),vec3(0,0,1),vec3(0,1,0),vec3(0,1,0));
// Three bilinear taps a texel apart weigh four texels (1-f, 1, 1, f). Two taps, put between the right
// pairs, weigh them the same, so the 3x3 grid is four look-ups and not nine. Same picture, half the bill.
// at.xy and at.zw are the two taps on each axis, w their weights (each axis sums to three).
void pcfTaps(vec2 st,vec2 size,out vec4 at,out vec4 w){
 vec2 t=st*size-0.5,base=floor(t),f=t-base;
 w=vec4(2.0-f,1.0+f);
 at=vec4(base-0.5+1.0/w.xy,base+1.5+f/w.zw)/size.xyxy;
}
// d runs from the lamp to the (normal-offset) receiver. A 3x3 grid of
// bilinear comparisons gives a smooth 4x4-texel penumbra without noise.
float lampShadow(int slot,vec3 d,float range,float bias){
 vec3 a=abs(d);
 int face=a.x>=a.y&&a.x>=a.z?(d.x>0.0?0:1):a.y>=a.z?(d.y>0.0?2:3):(d.z>0.0?4:5);
 vec3 forward=ShadowFace[face],up=ShadowUp[face],right=cross(forward,up);
 float w=dot(d,forward);
 vec2 st=vec2(dot(d,right),dot(d,up))/w*0.5+0.5;
 float reference=length(d)/range-bias,layer=float(slot*6+face);
 vec2 size=vec2(textureSize(lampShadows,0).xy);vec4 at,share;pcfTaps(st,size,at,share);
 vec2 lo=0.5/size,hi=1.0-lo;at=clamp(at,lo.xyxy,hi.xyxy);
 return (texture(lampShadows,vec4(at.xy,layer,reference))*share.x*share.y+texture(lampShadows,vec4(at.zy,layer,reference))*share.z*share.y+
  texture(lampShadows,vec4(at.xw,layer,reference))*share.x*share.w+texture(lampShadows,vec4(at.zw,layer,reference))*share.z*share.w)/9.0;
}

// One bilinear comparison: is a point in open air (no surface of its own) lit
// by this lamp? Bounce asks it of the room in front of a face.
float lampVisible(int slot,vec3 d,float range,float bias){
 vec3 a=abs(d);
 int face=a.x>=a.y&&a.x>=a.z?(d.x>0.0?0:1):a.y>=a.z?(d.y>0.0?2:3):(d.z>0.0?4:5);
 vec3 forward=ShadowFace[face],up=ShadowUp[face],right=cross(forward,up);
 vec2 st=vec2(dot(d,right),dot(d,up))/dot(d,forward)*0.5+0.5;
 vec2 texel=1.0/vec2(textureSize(lampShadows,0).xy);
 return texture(lampShadows,vec4(clamp(st,texel*0.5,1.0-texel*0.5),float(slot*6+face),min(length(d)/range-bias,0.995)));
}

// Close-up detail: a procedural grain layer in texture space, about four
// features per source texel. Like Source's detail textures it fades in once a
// texel spans several pixels, so magnified PSX art keeps micro-structure for
// the per-pixel lamps instead of collapsing into flat blocks.
// Integer lattice hash: a float-fraction hash at coordinates in the thousands
// evaluated shared corners through different rounding paths (FMA on one side)
// and tore seams into the noise at every cell edge.
float detailHash(ivec2 c){uvec2 q=uvec2(c+ivec2(65536));uint h=q.x*1664525u+q.y*1013904223u;h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;return float(h&0xffffffu)/16777216.0;}
float detailNoise(vec2 p){ivec2 i=ivec2(floor(p));vec2 f=fract(p);f=f*f*(3.0-2.0*f);
 return mix(mix(detailHash(i),detailHash(i+ivec2(1,0)),f.x),mix(detailHash(i+ivec2(0,1)),detailHash(i+ivec2(1,1)),f.x),f.y);}
// Continuous on horizontal and vertical surfaces. Interpolate between
// decorrelated slices so a wall does not shear the floor's pattern.
float growthNoise(vec3 p){
 const vec2 stride=vec2(23.0,41.0);
 vec2 uv=p.xy+floor(p.z)*stride;
 return mix(detailNoise(uv),detailNoise(uv+stride),smoothstep(0.0,1.0,fract(p.z)));
}
// cellPixels: screen pixels per detail cell. Octaves finer than ~2 px fade out
// so the grain never sparkles in motion.
float detailField(vec2 p,float cellPixels){
 float w1=smoothstep(1.5,3.0,cellPixels/2.17),w2=smoothstep(1.5,3.0,cellPixels/4.9);
 return (detailNoise(p)*0.6+detailNoise(p*2.17+vec2(7.1,3.3))*0.28*w1+detailNoise(p*4.9+vec2(1.7,9.2))*0.12*w2)/(0.6+0.28*w1+0.12*w2);
}
// Puddle field in world metres: two octaves of lattice noise.
float puddleField(vec2 p){return detailNoise(p*0.45)*0.65+detailNoise(p*1.3+vec2(7.3,2.9))*0.35;}
// Whiteout blend of a detail normal onto a base tangent-space normal.
vec3 blendDetail(vec3 base,vec3 detail){return normalize(vec3(base.xy+detail.xy,base.z*detail.z));}

// Sun visibility from cascade c at world point w, 3x3 bilinear PCF.
float sunShadow(int c,vec3 w,float biasWorld){
 vec4 o=lampGrid.cascades[c*4],r=lampGrid.cascades[c*4+1],u=lampGrid.cascades[c*4+2],f=lampGrid.cascades[c*4+3];
 vec3 d=w-o.xyz;vec2 st=vec2(dot(d,r.xyz)*r.w,dot(d,u.xyz)*u.w)*0.5+0.5;
 if(any(lessThan(st,vec2(0.0)))||any(greaterThan(st,vec2(1.0))))return 1.0;
 float z=dot(d,f.xyz)*f.w*0.5+0.5-biasWorld*f.w*0.5;
 vec4 at,share;pcfTaps(st,vec2(textureSize(sunShadows,0).xy),at,share);float layer=float(c);
 return (texture(sunShadows,vec4(at.xy,layer,z))*share.x*share.y+texture(sunShadows,vec4(at.zy,layer,z))*share.z*share.y+
  texture(sunShadows,vec4(at.xw,layer,z))*share.x*share.w+texture(sunShadows,vec4(at.zw,layer,z))*share.z*share.w)/9.0;
}

// Lamp colour from Planck's law: blackbody spectral radiance sampled at red,
// green and blue wavelengths (610, 550, 465 nm), normalised to unit luminance.
// tint pushes green (+) or magenta (-) for fluorescent and sodium tubes.
vec3 lampColour(float kelvin,float tint){
 const vec3 lambda=vec3(610e-9,550e-9,465e-9);const float c2=1.4388e-2; // hc/k in m*K
 vec3 radiance=1.0/(pow(lambda,vec3(5.0))*(exp(c2/(lambda*max(kelvin,800.0)))-1.0));
 radiance*=vec3(1.0,1.0+tint*0.35,1.0-tint*0.1);
 return radiance/max(dot(radiance,vec3(0.2126,0.7152,0.0722)),1e-30);
}

// A lamp record's final tone (blackbody x tint x gel, WorldLight::tone), packed
// on the CPU as half floats: z = red, green and w = blue, 1.
#include "glassthrough.glsl"
vec3 lampTone(vec4 params){vec2 rg=unpackHalf2x16(floatBitsToUint(params.z)),b=unpackHalf2x16(floatBitsToUint(params.w));return vec3(rg,b.x);}
// WorldLight::beam: the share of a lamp's light leaving toward `away` (unit,
// lamp to receiver), by the beam code packed beside its blue channel.
float lampBeam(vec4 params,vec3 away){
 // 16 and up: a switchable lamp (its power changes in play; SoftwareRenderer render).
 float code=unpackHalf2x16(floatBitsToUint(params.w)).y;if(code>=15.5)code-=16.0;
 if(code<1.5)return 1.0;
 if(code<3.0)return 0.2+0.8*smoothstep(0.0,1.0,(-away.z-0.42)/0.45);
 float yaw=code-4.0;return 0.12+0.88*smoothstep(0.0,1.0,(away.x*cos(yaw)+away.y*sin(yaw)+0.25)/0.75);
}


// Light probes (LightProbes.h, GpuRenderer probeInfo). The irradiance atlas holds each resident
// map's grid of ambient cubes: a 24-row band per map, six 24-wide face blocks (+x, -x, +y, -y,
// +z, -z) across, one layer per cell of height. rgb is irradiance over pi, a sky openness.
const float ProbeGain=3.1; // LightProbes.h ProbeGain
// The bounce's soft ceiling (LightProbes.h probeShoulder, LookTuning.h lookFillCeiling), in the look's values.
#define ProbeCeiling (LookC.x>0.0?LookC.x:0.62)
#define FillScale (lampGrid.probeInfo.w>0.0?lampGrid.probeInfo.w:1.0)
// The look's values (LookTuning.h; post.frag names them): LookB.z the fill's saturation, LookC.z a
// crystal's glow.
#define LookA lampGrid.reflections[141]
#define LookB lampGrid.reflections[142]
#define LookC lampGrid.reflections[143]
// The fill arriving at a surface at p facing n (unit), read half a cell out along n so a face never
// reads the probes behind it; a<0 where no map's grid covers p.
vec4 probeVolume(vec4 a,vec4 b,vec3 local,vec3 n){
  vec3 q=local+n*vec3(0.5,0.5,0.5*a.w);
  vec3 f=clamp(vec3(q.x-0.5,q.y-0.5,q.z/a.w-0.5),vec3(0.0),vec3(23.0,23.0,b.y-1.0))+0.5;
  vec3 base=vec3(f.x/144.0,(f.y+24.0*b.x)/192.0,f.z/48.0);
  vec3 w=n*n;
  vec4 sx=texture(probeAtlas,base+vec3(n.x>=0.0?0.0:24.0/144.0,0.0,0.0));
  vec4 sy=texture(probeAtlas,base+vec3(n.y>=0.0?48.0/144.0:72.0/144.0,0.0,0.0));
  vec4 sz=texture(probeAtlas,base+vec3(n.z>=0.0?96.0/144.0:120.0/144.0,0.0,0.0));
  return sx*w.x+sy*w.y+sz*w.z;
}
vec4 probeIrradiance(vec3 p,vec3 n){
 int count=int(lampGrid.probeInfo.x);
 for(int i=0;i<count;++i){
  vec4 a=lampGrid.probeVolumes[2*i],b=lampGrid.probeVolumes[2*i+1];
  vec3 local=p-a.xyz;
  if(local.x<0.0||local.y<0.0||local.x>=24.0||local.y>=24.0||local.z<-2.0||local.z>b.y*a.w+2.0)continue;
  vec4 fill=probeVolume(a,b,local,n);
  // In a doorway between two maps each has its own idea of the light, and the line showed on the floor. Half and half on
  // the sill, each its own again a metre in. Everywhere else is a wall away from the edge and never gets here.
  vec2 edge=min(local.xy,24.0-local.xy);
  if(min(edge.x,edge.y)<1.0)for(int j=0;j<count;++j){if(j==i)continue;
   vec4 c=lampGrid.probeVolumes[2*j],d=lampGrid.probeVolumes[2*j+1];vec3 other=p-c.xyz;
   vec2 past=max(-other.xy,other.xy-24.0);float out_=max(past.x,past.y);
   if(out_>=1.0||other.z<-2.0||other.z>d.y*c.w+2.0)continue;
   vec4 theirs=probeVolume(c,d,other,n);if(theirs.w>=0.0&&fill.w>=0.0)fill=mix(fill,theirs,0.5*(1.0-max(out_,0.0)));break;}
  return fill;
 }
 return vec4(-1.0);
}
// The wetness mask at p (map-local metres through the probe volume's origin): wet, puddle, streak and
// the wet floor's height; dry (and no floor) where no resident map's mask covers p.
// wear: the same squares' dust, polish, oil and overgrowth decay, in the second bank.
// One layer each for water and wear, then four RGBA layers of vertical
// growth samples per slot (Wetness.h). Only walls inside a painted area need them.
vec4 wetMask(vec3 p,out vec4 wear,bool wall,out float leaves){
 leaves=0.0;
 wear=vec4(0.0);
 int count=int(lampGrid.probeInfo.x);
 for(int i=0;i<count;++i){vec4 a=lampGrid.probeVolumes[2*i],b=lampGrid.probeVolumes[2*i+1];vec2 local=p.xy-a.xy;
  if(local.x<0.0||local.y<0.0||local.x>=24.0||local.y>=24.0)continue;
  float slots=float(textureSize(wetAtlas,0).z/72);
  wear=texture(wetAtlas,vec3(local/24.0,b.x+slots));
  if(wall&&wear.a>0.0){
   float z=(p.z-a.z)*15.0/max(0.01,b.y*a.w);
   if(z>=0.0&&z<=15.0){
    int k=int(floor(z)),j=min(k+1,15);
    float first=slots*2.0+4.0*b.x;
    vec4 lo=texture(wetAtlas,vec3(local/24.0,first+float(k/4)));
    vec4 hi=(j/4==k/4)?lo:texture(wetAtlas,vec3(local/24.0,first+float(j/4)));
    leaves=mix(lo[k%4],hi[j%4],fract(z));
   }
  }
  vec4 t=texture(wetAtlas,vec3(local/24.0,b.x));return vec4(t.rgb,a.z+t.a*25.5);}
 return vec4(0.0,0.0,0.0,-1e9);
}
// What somebody painted on here (Wetness.cpp bakeWeather): a cracks, dirt, rust, damp; b worn, oil, and dust and moss on a floor upstairs. False: nothing.
bool weatherMask(vec3 p,bool ground,out vec4 a,out vec4 b){
 a=vec4(0.0);b=vec4(0.0);int count=int(lampGrid.probeInfo.x);
 for(int i=0;i<count;++i){vec4 o=lampGrid.probeVolumes[2*i],v=lampGrid.probeVolumes[2*i+1];vec2 local=p.xy-o.xy;
  if(local.x<0.0||local.y<0.0||local.x>=24.0||local.y>=24.0)continue;
  int bits=int(v.z);if((bits&(ground?1:2))==0)return false;
  float slots=float(textureSize(wetAtlas,0).z/72);local/=24.0;
  if(ground)a=texture(wetAtlas,vec3(local,slots*7.0+v.x));
  else{float low=floor(v.w/4096.0)-2048.0,high=mod(v.w,4096.0)-2048.0,z=clamp((p.z-low)*31.0/max(0.01,high-low),0.0,31.0),lo=floor(z),hi=min(lo+1.0,31.0),first=slots*8.0+64.0*v.x;
   a=mix(texture(wetAtlas,vec3(local,first+lo)),texture(wetAtlas,vec3(local,first+hi)),z-lo);
   if((bits&4)!=0)b=mix(texture(wetAtlas,vec3(local,first+32.0+lo)),texture(wetAtlas,vec3(local,first+32.0+hi)),z-lo);}
  return dot(a,vec4(1.0))+dot(b,vec4(1.0))>0.004;}
 return false;
}
// The big cracks, without the tile. One star every metre and a half all down a hall is wallpaper, so the pattern jumps
// somewhere else every few steps and fades over between the two.
vec4 crackMap(vec2 q,vec2 dx,vec2 dy,float place){
 float at=floor(place),blend=smoothstep(0.35,0.65,place-at);
 vec4 one=textureGrad(weatherMap[0],q+fract(at*vec2(0.379,0.617)),dx,dy);if(blend<=0.0)return one;
 vec4 two=textureGrad(weatherMap[0],q+fract((at+1.0)*vec2(0.379,0.617)),dx,dy);return mix(one,two,blend);}
// How much of a mark shows here: all of it gone at 0, nearly all there at 1, and the noise decides the rest.
float weatherCover(float amount,float noise,float soft){return smoothstep(0.0,soft,amount*1.25-noise);}
// What the plants have done to this floor (Wetness.cpp bakeRoots): x cracked and lifted, y down to soil.
vec2 rootMask(vec3 p){
 int count=int(lampGrid.probeInfo.x);
 for(int i=0;i<count;++i){vec4 a=lampGrid.probeVolumes[2*i],b=lampGrid.probeVolumes[2*i+1];vec2 local=p.xy-a.xy;
  if(local.x<0.0||local.y<0.0||local.x>=24.0||local.y>=24.0)continue;
  return texture(wetAtlas,vec3(local/24.0,float(textureSize(wetAtlas,0).z/72)*6.0+b.x)).rg;}
 return vec2(0.0);
}
// A slab in pieces: x how far this point is from the nearest crack (in pieces), y a number of the piece's own, zw which
// way it has been levered up.
vec4 slabPieces(vec2 p){
 ivec2 home=ivec2(floor(p));float near=9.0,next=9.0;ivec2 mine=home;
 for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){ivec2 c=home+ivec2(i,j);
  vec2 at=vec2(c)+0.12+0.76*vec2(detailHash(c),detailHash(c+ivec2(311,97)));float d=length(at-p);
  if(d<near){next=near;near=d;mine=c;}else next=min(next,d);}
 return vec4(next-near,detailHash(mine+ivec2(53,711)),detailHash(mine+ivec2(17,5))-0.5,detailHash(mine+ivec2(5,171))-0.5);
}
// Reflection probes: six 90-degree faces per room probe, captured by the scene pass (face order and
// orientation as GpuRenderer captureReflections draws them), a mip chain for rough surfaces.
// The mip a GGX lobe of roughness r reads: the box mip whose width matches the reflected lobe's
// half-width (about 1.3 alpha radians, alpha = r^2) on a 96-texel, 90-degree face, so the lobe's bright
// core shows (a lamp in a floor) and its tail blurs; LookA.w shifts it for a capture's A/B.
// The same in post.frag, so the screen march replaces exactly what this pass took from the probe.
float probeLod(float r){float a=r*r;return clamp(log2(max(80.0*a,1e-4))+LookA.w,0.0,lampGrid.probeInfo.z-1.0);}
// The room's x,y,z as the cube map's own axes (GpuRenderer captureReflections).
vec3 cubeDirection(vec3 d){return vec3(d.x,d.z,-d.y);}
// What the room's probe sees along R from p: inside the room's box the ray is carried to the box
// wall it meets first and that point looked up from the probe (parallax), so a floor reflects the
// wall across from it, not the one behind the probe. a is the probe's weight (1 inside its box,
// fading over 6 m outside it); sky is the share of the texel that saw no surface (outdoors).
int probeBest(vec3 p){
 int count=int(lampGrid.probeInfo.y);int best=-1;float bestScore=1e30;
 for(int i=0;i<count;++i){vec4 c=lampGrid.reflections[3*i],lo=lampGrid.reflections[3*i+1],hi=lampGrid.reflections[3*i+2];
  vec3 outside=max(max(lo.xyz-p,p-hi.xyz),vec3(0.0)),d=p-c.xyz;float score=dot(d,d)*0.05+dot(outside,outside)*4.0;
  if(score<bestScore){bestScore=score;best=i;}}
 return best;
}
vec4 probeSample(int best,vec3 p,vec3 R,float lod,out float sky){
 sky=0.0;
 vec4 c=lampGrid.reflections[3*best],lo=lampGrid.reflections[3*best+1],hi=lampGrid.reflections[3*best+2];
 float away=length(max(max(lo.xyz-p,p-hi.xyz),vec3(0.0)));
 // As post.frag: a point on (or a hair outside) the box's face is carried just inside it.
 vec3 dir=R;
 if(away<0.5){vec3 q=clamp(p,lo.xyz+0.02,hi.xyz-0.02);vec3 r=R+vec3(1e-5);vec3 t=max((hi.xyz-q)/r,(lo.xyz-q)/r);dir=q+R*max(min(min(t.x,t.y),t.z),0.0)-c.xyz;}
 vec4 s=textureLod(reflectionAtlas,vec4(cubeDirection(dir),c.w),lod);
 sky=smoothstep(300.0,900.0,s.a);
 return vec4(s.rgb,clamp(1.0-away/6.0,0.0,1.0));
}
// The reflection probe a point reads: its probe volume's one-metre cell, resolved on the CPU
// (GpuRenderer writeProbeHeader); -1 none.
int probeAt(vec3 p){
 int count=int(lampGrid.probeInfo.x);
 for(int i=0;i<count;++i){vec2 local=p.xy-lampGrid.probeVolumes[2*i].xy;if(local.x<0.0||local.y<0.0||local.x>=24.0||local.y>=24.0)continue;
  uint u=uint(i*576+int(local.y)*24+int(local.x));uvec4 w=lampGrid.probeCells[u>>4];uint word=w[(u>>2)&3u];return int((word>>((u&3u)*8u))&255u)-1;}
 return -1;
}
vec4 probeSampleAt(int best,vec3 p,vec3 R,float lod,out float sky){sky=0.0;return best<0?vec4(0.0):probeSample(best,p,R,lod,sky);}
// One probe hands over to the next across two metres, not at the edge of a floor tile: on a polished floor the table's
// one-metre squares showed as a chessboard. The table is read a metre out from the face (a wall asks about the room it
// faces), and a probe whose room stops short of p counts for less the further short it stops, so next door does not
// shine through the wall.
vec4 probeBlend(vec3 p,vec3 N,vec3 R,float lod,out float sky){
 sky=0.0;vec3 ask=p+N;vec2 g=ask.xy*0.5-0.5,corner=floor(g),f=g-corner;f=f*f*(3.0-2.0*f);
 ivec4 id;vec4 w=vec4((1.0-f.x)*(1.0-f.y),f.x*(1.0-f.y),(1.0-f.x)*f.y,f.x*f.y);
 for(int k=0;k<4;++k)id[k]=probeAt(vec3((corner+vec2(float(k&1),float(k>>1))+0.5)*2.0,ask.z));
 if(id.x==id.y&&id.x==id.z&&id.x==id.w)return probeSampleAt(id.x,p,R,lod,sky);
 vec4 sum=vec4(0.0);float total=0.0,open=0.0;
 for(int k=0;k<4;++k){if(id[k]<0)continue;bool done=false;
  for(int j=0;j<k;++j)done=done||id[j]==id[k];
  if(done)continue;
  float share=0.0;for(int j=k;j<4;++j)if(id[j]==id[k])share+=w[j];
  vec3 lo=lampGrid.reflections[3*id[k]+1].xyz,hi=lampGrid.reflections[3*id[k]+2].xyz;
  share*=max(1.0-2.0*length(max(max(lo-p,p-hi),vec3(0.0))),0.002);
  if(share<0.0005)continue;
  float s;vec4 one=probeSample(id[k],p,R,lod,s);sum+=one*share;open+=s*share;total+=share;}
 if(total<=0.0)return probeSampleAt(probeAt(p),p,R,lod,sky);
 sky=open/total;return sum/total;
}
vec4 probeReflection(vec3 p,vec3 R,float roughness,out float sky){sky=0.0;int best=probeBest(p);return best<0?vec4(0.0):probeSample(best,p,R,probeLod(roughness),sky);}

// Water (GpuRenderer setWater): which basin has its surface here, or -1. Shared walls and all, they are only boxes.
// The shader is built three times (GpuRenderer, WaterPart): 0 for a room with no pool in sight, 1 for one with, 2 for the
// water. One build for all of them cost a millisecond a frame for looking at a dry wall.
layout(constant_id=0) const int WaterPart=0;
// And once more each for a map with coloured glass in it. Merely having that code in here, never run, was a fifth of the frame.
layout(constant_id=1) const int GlassPart=0;
#define WaterCount int(lampGrid.water[0].x)
#define PoolCount (WaterPart==1?WaterCount:0)
#define WaterRow(i,k) lampGrid.water[4+4*(i)+(k)]
// How far down water has any business lighting things. A pool runs on a little under its bed, where the bank slopes; a tank
// (WATER tank=) stops at its floor, because the next thing under that is somebody's ceiling.
float waterFoot(vec4 top){return top.w>16383.5?top.y-0.02:top.y-0.4;}
int waterAt(vec3 p,float slack){
 for(int i=0;i<WaterCount;++i){vec4 box=WaterRow(i,0);
  if(p.x>=box.x-0.05&&p.y>=box.y-0.05&&p.x<=box.z+0.05&&p.y<=box.w+0.05&&abs(WaterRow(i,1).x-p.z)<slack)return i;}
 // A moon pool, or a room half full: the sea's own water at a level of its own.
 if(lampGrid.water[2].y>0.5)for(int i=0;i<WaterCount;++i){vec4 box=WaterRow(i,0);if(p.x>=box.x&&p.y>=box.y&&p.x<=box.z&&p.y<=box.w&&p.z<WaterRow(i,1).x&&p.z>waterFoot(WaterRow(i,1))-(WaterRow(i,1).w>16383.5?0.0:1000.0))return i;}
 return -1;
}
// In one of the dry rooms down there (ZONE dry=): no ripples of light on the walls, no wet, whatever the sea is doing outside.
int dryRoom(vec3 p){
 int rooms=int(lampGrid.water[2].y);
 for(int i=0;i<rooms;++i){vec4 a=lampGrid.water[68+2*i],b=lampGrid.water[69+2*i];if(p.x>a.x&&p.y>a.y&&p.x<a.z&&p.y<a.w&&p.z>b.x&&p.z<b.y)return i;}
 return -1;}
bool dryAt(vec3 p){return dryRoom(p)>=0;}
// How the surface leans at p (dh/dx, dh/dy). Four scrolls of one normal map, no two going the same way at the same size, so
// the eye never finds the repeat. It calms down with distance or the far end of a pool turns to static.
vec4 waveAt(vec2 p){
 if(lampGrid.water[0].y<0.5)return vec4(0.0);
 vec2 at=(p-lampGrid.water[1].xy)/(lampGrid.water[1].z*lampGrid.water[1].w);if(any(lessThan(at,vec2(0.0)))||any(greaterThan(at,vec2(1.0))))return vec4(0.0);
 return textureLod(waveMap,at,0.0)*vec4(0.25,2.0,2.0,1.0);}
// The table is full, so the current rides in with the foam: foam plus four times a code, six bits each way, an eighth of a
// metre a second a step (SoftwareRenderer.cpp flowCode). Sorry.
vec2 waterRun(float packedFoam){float code=mod(floor(packedFoam*0.25),4096.0);return (vec2(mod(code,64.0),floor(code/64.0))-32.0)*0.125;}
vec2 waterSlope(vec2 p,float waves,float away){
 float t=lampGrid.eye.w;
 vec2 a=texture(normalMap,p*0.31+vec2(t*0.019,-t*0.013)).xy;
 vec2 b=texture(normalMap,p.yx*0.53+vec2(-t*0.023,t*0.017)).yx;
 vec2 c=texture(normalMap,p*1.27+vec2(-t*0.031,-t*0.039)).xy;
 vec2 d=texture(normalMap,vec2(p.x-p.y,p.x+p.y)*0.11+vec2(t*0.009,t*0.007)).xy;
 return -(a*0.35+b*0.3+c*0.2*(1.0-smoothstep(4.0,14.0,away))+d*0.4)*0.42*waves;
}
// Light that came through a rippled surface lands in a net. Two sets of contour lines drifting over each other look more like
// it than anything that tried to be right. The mean is about 1, so a pool gets no brighter for having it.
float causticNet(vec2 p){
 float t=lampGrid.eye.w*0.55;p*=2.4;
 vec2 w=vec2(detailNoise(p*0.9+vec2(t*0.31,-t*0.23)),detailNoise(p*0.9+vec2(7.3-t*0.27,3.1+t*0.19)))-0.5;
 float a=1.0-abs(2.0*detailNoise(p*1.5+w*1.7+t*vec2(0.17,0.11))-1.0),b=1.0-abs(2.0*detailNoise(p*2.1-w.yx*1.6+vec2(11.0,5.0)-t*vec2(0.13,0.21))-1.0);
 a*=a*a*sqrt(a);b*=b*b*sqrt(b);return (a*a+b*b)*2.4;}
// And the real waves (WaterField) do it properly: a crest is a lens, and `run` metres under it the light has closed up.
float waveFocus(vec2 p,float run){
 if(lampGrid.water[0].y<0.5)return 1.0;
 float e=lampGrid.water[1].z;float bend=(waveAt(p+vec2(e,0.0)).y-waveAt(p-vec2(e,0.0)).y+waveAt(p+vec2(0.0,e)).z-waveAt(p-vec2(0.0,e)).z)/(2.0*e);
 return clamp(1.0/max(1.0+0.6*min(run,1.2)*bend,0.25),0.4,3.0);}
float causticLight(vec2 p,float run,float waves){return mix(1.0,0.3+0.7*causticNet(p),min(waves,1.4)*0.62*smoothstep(0.02,0.3,run))*waveFocus(p,run);}
// The sea, looking in (SeaWindows.h). Each window throws a patch of moving light down across the floor the way the light comes
// in, a fainter one up off the sill onto the ceiling, and a wash of its own colour over whatever faces it. A pool in the
// floor does the ceiling. No shadow map in any of it: the room stops it, and nobody has yet asked the furniture to.
float within(float v,float lo,float hi,float soft){return smoothstep(lo-soft,lo+soft,v)*(1.0-smoothstep(hi-soft,hi+soft,v));}
vec3 seaLight(vec3 p,vec3 N,vec3 Ng,int room,vec3 take,vec3 give,float sea){
 float play=lampGrid.water[69+2*room].z;int count=int(lampGrid.water[2].z);vec3 sum=vec3(0.0);if(play<=0.0)return sum;
 vec3 hue=give/max(max(give.r,give.g),max(give.b,1e-4));hue=mix(hue,vec3(1.0),0.3);
 for(int i=0;i<count;++i){vec4 a=lampGrid.water[116+2*i],b=lampGrid.water[117+2*i];int code=int(b.z+0.5);if(code/8!=room)continue;int way=code-room*8;
  vec3 lo=vec3(a.xy,b.x),hi=vec3(a.zw,b.y),got=vec3(0.0);
  // How much of the day gets this far down. Never nothing, or there would be no point in a window.
  vec3 tone=hue*(0.16+exp(-take*max(b.w-3.0,0.0)*0.45))*sea;
  if(way<4){vec3 n=way==0?vec3(1,0,0):way==1?vec3(-1,0,0):way==2?vec3(0,1,0):vec3(0,-1,0),u=vec3(abs(n.y),abs(n.x),0.0);
   float h=dot(p-(lo+hi)*0.5,n);if(h<-0.05||h>15.0)continue;h=max(h,0.0);
   vec2 frame=way<2?a.yw:a.xz;float soft=0.05+0.08*h;
   vec3 down=normalize(n*0.6-vec3(0,0,0.8)+u*0.14);float face=dot(Ng,-down);
   if(face>0.0){vec3 q=p-down*(h/dot(down,n));float at=dot(q,u),m=within(at,frame.x,frame.y,soft)*within(q.z,lo.z,hi.z,soft);
    if(m>0.004)got+=m*max(dot(N,-down),0.0)*(0.25+1.05*causticNet(vec2(at,q.z*0.75)*0.62))*1.5/(1.0+0.05*h);}
   vec3 up=normalize(n*0.75+vec3(0,0,0.66));face=dot(Ng,-up);
   if(face>0.0){vec3 q=p-up*(h/dot(up,n));float at=dot(q,u),m=within(at,frame.x,frame.y,soft*2.0+0.1)*within(q.z,lo.z,hi.z,soft*2.0+0.1);
    if(m>0.004)got+=m*(0.15+0.85*causticNet(vec2(at,q.z)*0.45+3.7))*0.55*(0.4+0.6*max(dot(N,-up),0.0))/(1.0+0.12*h);}
   vec3 near=mix(clamp(p,lo,hi),(lo+hi)*0.5,0.35)-p;float d2=dot(near,near)+0.05;vec3 L=near*inversesqrt(d2);float area=(frame.y-frame.x)*(hi.z-lo.z);
   got+=0.85*area*max(dot(-L,n),0.0)*(0.12+0.88*max(dot(N,L),0.0))/(3.14*d2+area);}
  else if(way==4){float h=p.z-lo.z;if(h<-0.05||h>14.0)continue;h=max(h,0.0);
   vec2 off=max(max(a.xy-p.xy,p.xy-a.zw),vec2(0.0));float side=length(off),reach=exp(-side*0.38)/(1.0+0.13*h);
   if(Ng.z<-0.5)got+=reach*(0.2+0.95*causticNet(p.xy*0.6))*0.95;
   else if(Ng.z<0.5)got+=reach*(1.0-smoothstep(0.0,7.0,h))*(0.25+0.8*causticNet(p.xy+Ng.xy*h*0.8+vec2(0.0,h*0.2)))*0.6;}
  else{float h=lo.z-p.z;if(h<-0.05||h>16.0)continue;h=max(h,0.0);vec2 q=p.xy+vec2(0.12,0.16)*h;float soft=0.06+0.08*h,m=within(q.x,a.x,a.z,soft)*within(q.y,a.y,a.w,soft);
   if(m>0.004)got+=m*(0.2+0.8*max(Ng.z,0.0))*(0.25+1.05*causticNet(q*0.62))*1.6/(1.0+0.05*h);}
  sum+=got*tone;}
 return sum*play;}
vec3 toLinear(vec3 c){return pow(max(c,vec3(0.0)),vec3(2.2));}
vec3 toDisplay(vec3 c){return pow(max(c,vec3(0.0)),vec3(1.0/2.2));}

vec3 filmic(vec3 c){
 c=max(c,vec3(0.0));
 return clamp((c*(2.51*c+0.03))/(c*(2.43*c+0.59)+0.14),vec3(0.0),vec3(1.0));
}

// GGX dielectric BRDF: rough paint retains a neutral grazing reflection.
float dielectricSpecular(vec3 N,vec3 V,vec3 L,float roughness){
 float NoL=max(dot(N,L),0.0),NoV=max(dot(N,V),0.001);
 if(NoL<=0.0)return 0.0;
 vec3 halfVector=L+V;
 vec3 H=halfVector*inversesqrt(max(dot(halfVector,halfVector),0.000001));
 float NoH=max(dot(N,H),0.0),VoH=max(dot(V,H),0.0);
 float a=roughness*roughness,a2=a*a;
 float denominator=NoH*NoH*(a2-1.0)+1.0;
 float D=a2/(3.14159265*denominator*denominator);
 float gv=NoL*sqrt(NoV*NoV*(1.0-a2)+a2);
 float gl=NoV*sqrt(NoL*NoL*(1.0-a2)+a2);
 float visibility=0.5/max(gv+gl,0.00001);
 float F=0.04+0.96*pow(1.0-VoH,5.0);
 return F*D*visibility*NoL;
}

// The metallic/roughness model (Karis 2013, Lagarde & de Rousiers 2014): GGX with alpha = r^2 (a2 its
// square), height-correlated Smith visibility, Schlick Fresnel from F0 (.04 a dielectric, the albedo a
// metal). Returns the specular radiance per unit light: F D Vis NoL.
vec3 specularGGX(vec3 N,vec3 V,vec3 L,float a2,vec3 F0){
 float NoL=dot(N,L);if(NoL<=0.0)return vec3(0.0);float NoV=max(dot(N,V),0.001);
 vec3 H=normalize(L+V);float NoH=max(dot(N,H),0.0),VoH=max(dot(V,H),0.0);
 float d=NoH*NoH*(a2-1.0)+1.0,D=a2/(3.14159265*d*d);
 float gv=NoL*sqrt(NoV*NoV*(1.0-a2)+a2),gl=NoV*sqrt(NoL*NoL*(1.0-a2)+a2);
 vec3 F=F0+(1.0-F0)*pow(1.0-VoH,5.0);
 return F*(D*0.5/max(gv+gl,1e-5)*NoL);
}
// A lamp is a glowing panel, not a point (Karis 2013, sphere lights): the lobe takes the representative
// point of a sphere of `radius` round the lamp nearest the mirror ray, widened by the sphere's size
// and normalized so its energy holds. A satin floor shows a soft glowing streak under each lamp
// instead of a pinprick. (The reflection probes cannot: the lamp fittings are drawn each frame, not in
// the static scene a probe captures.)
vec3 specularSphere(vec3 N,vec3 V,vec3 toLamp,float radius,float a2,vec3 F0){
 vec3 R=reflect(-V,N);vec3 toRay=dot(toLamp,R)*R-toLamp;
 vec3 L=normalize(toLamp+toRay*clamp(radius/max(length(toRay),1e-4),0.0,1.0));
 float a=sqrt(a2),wide=clamp(a+radius/(2.0*max(length(toLamp),0.05)),0.0,1.0);
 return specularGGX(N,V,L,a2,F0)*(a*a)/(wide*wide);
}
// The split-sum table at (NoV, roughness): F0 * x + y is the lobe's directional albedo.
vec2 envBRDF(float NoV,float r){const float n=float(textureSize(envBrdfMap,0).x);return texture(envBrdfMap,(vec2(clamp(NoV,0.0,1.0),clamp(r,0.0,1.0))*(n-1.0)+0.5)/n).rg;}
// Specular antialiasing, in alpha^2: the filtered normal map's shortening is unresolved variance
// (Toksvig), and the normal's change across the pixel footprint widens the lobe (Tokuyoshi &
// Kaplanyan 2021: 2 sigma^2 (|dN/dx|^2 + |dN/dy|^2), sigma^2 = .25, clamped at .18), so a highlight on
// fine relief or a curved edge never sparkles or streaks.
float filteredAlpha2(float r,float normalLength,vec3 N){
 float a=r*r,a2=a*a;float c=clamp(normalLength,0.05,1.0);a2+=(1.0-c)/c*0.5;
 vec3 nx=dFdx(N),ny=dFdy(N);a2+=min(0.5*(dot(nx,nx)+dot(ny,ny)),0.18);
 return clamp(a2,1e-6,1.0);
}
// Specular occlusion from ambient occlusion and roughness (Lagarde & de Rousiers 2014).
float specularOcclusion(float NoV,float ao,float r){return clamp(pow(NoV+ao,exp2(-16.0*r-1.0))-1.0+ao,0.0,1.0);}

float shaftScattering(vec3 eye,vec3 direction,float rayLength,vec4 lamp,float intensity){
 float height=lamp.z-lamp.w;
 if(height<=0.0||intensity<=0.0)return 0.0;
 float start=0.0,finish=rayLength;
 // Intersect the ray with a conservative cylinder and the actual vertical
 // extent. The old rectangular interval included empty space outside the
 // shaft, and failed completely when looking straight along a ceiling light.
 vec2 toLamp=lamp.xy-eye.xy;
 float horizontal2=dot(direction.xy,direction.xy);
 if(horizontal2>0.000001){
  float along=dot(toLamp,direction.xy)/horizontal2;
  vec2 closest=toLamp-direction.xy*along;
  float remaining=1.21-dot(closest,closest);
  if(remaining<=0.0)return 0.0;
  float halfSpan=sqrt(remaining/horizontal2);
  start=max(start,along-halfSpan);finish=min(finish,along+halfSpan);
 }else if(dot(toLamp,toLamp)>=1.21)return 0.0;
 if(abs(direction.z)>0.000001){
  float lower=(lamp.w-eye.z)/direction.z,upper=(lamp.z-eye.z)/direction.z;
  start=max(start,min(lower,upper));finish=min(finish,max(lower,upper));
 }else if(eye.z<=lamp.w||eye.z>=lamp.z)return 0.0;
 if(finish<=start)return 0.0;

 float stepLength=(finish-start)/8.0;
 float jitter=fract(52.9829189*fract(dot(gl_FragCoord.xy,vec2(0.06711056,0.00583715))));
 float sum=0.0;

 for(int i=0;i<8;++i){
  vec3 p=eye+direction*(start+(float(i)+jitter)*stepLength);
  float h=(p.z-lamp.w)/height;
  if(h<=0.0||h>=1.0)continue;

  float r=mix(1.10,0.30,h);
  float d=length(p.xy-lamp.xy);
  if(d>r)continue;

  float core=1.0-smoothstep(r*0.25,r,d);
  float ends=smoothstep(0.0,0.12,h)*smoothstep(0.0,0.06,1.0-h);
  sum+=core*ends;
 }
 vec3 lightToEye=eye-vec3(lamp.xy,lamp.z);
 float towardEye=max(0.0,dot(-direction,lightToEye*inversesqrt(max(dot(lightToEye,lightToEye),0.000001))));
 // Medium density controls extinction; source power controls radiance.
 // Neither can create a bright opaque shaft in an empty or unlit volume.
 float opticalDepth=sum*stepLength*view.atmosphere.w;
 return (1.0-exp(-opticalDepth))*(0.55+1.30*towardEye*towardEye)*intensity;
}

// Painterly Horizon LOD: the four recorded views around the eye direction
// (two azimuth columns, two elevation rows), each reprojected along the
// current view ray by its recorded depth so overlapping branches shift
// against each other (parallax) instead of cross-fading flat pictures.
// light0.xyz is the eye direction in the model frame, light1.x the radius.
vec3 impostorNormal=vec3(0.0,0.0,1.0);float impostorDepth=0.0;
vec2 impostorCell(vec2 card,vec2 index,vec2 cell){return (index+clamp(vec2(card.x*0.5+0.5,0.5-card.y*0.5),vec2(0.004),vec2(0.996)))*cell;}
// Far away (coarse) only the nearest view is read, without the relief step:
// at that size parallax is invisible and four lookups would cost more than
// the meshes they replace.
vec4 impostorColor(vec2 local,vec2 dx,vec2 dy,bool coarse){
 float packed=impostor.z,rows=mod(packed,16.0),columns=floor(packed/16.0+0.001);
 vec2 cell=vec2(1.0/columns,1.0/rows),gx=dx*cell,gy=dy*cell;
 vec3 d=normalize(light0.xyz),right=vec3(-d.y,d.x,0.0);right=length(right)>1e-4?normalize(right):vec3(1.0,0.0,0.0);
 vec3 up=cross(right,-d),q=right*(local.x*2.0-1.0)+up*(1.0-local.y*2.0);
 float a0=floor(impostor.x),fa=impostor.x-a0,e0=floor(impostor.y),fe=impostor.y-e0;
 if(coarse){fa=fa<0.5?0.0:1.0;fe=fe<0.5?0.0:1.0;}
 vec4 sum=vec4(0.0);vec3 normalSum=vec3(0.0);float depthSum=0.0,weightSum=0.0;
 for(int k=0;k<4;++k){
  float w=((k&1)!=0?fa:1.0-fa)*((k>>1)!=0?fe:1.0-fe);if(w<0.001)continue;
  vec2 index=vec2(mod(a0+float(k&1),columns),min(e0+float(k>>1),rows-1.0));
  float azimuth=index.x/columns*6.2831853,elevation=0.0698+index.y*0.4887;
  vec3 di=vec3(cos(elevation)*cos(azimuth),cos(elevation)*sin(azimuth),sin(elevation));
  vec3 ri=normalize(vec3(-di.y,di.x,0.0)),ui=cross(ri,-di);
  // One relief step: depth where the ray crosses this view's card, then the
  // point on the current ray at that depth, seen from this view.
  float h=coarse?0.0:textureGrad(reliefMap,impostorCell(vec2(dot(q,ri),dot(q,ui)),index,cell),gx,gy).r*2.0-1.0;
  vec3 p=q+d*h;vec2 at=impostorCell(vec2(dot(p,ri),dot(p,ui)),index,cell);
  vec4 c=textureGrad(colorMap,at,gx,gy);
  sum+=c*w;weightSum+=w;
  if(c.a>0.5){normalSum+=textureGrad(normalMap,at,gx,gy).xyz*w;depthSum+=(textureGrad(reliefMap,at,gx,gy).r*2.0-1.0)*w;}
 }
 sum/=max(weightSum,1e-4);
 if(dot(normalSum,normalSum)>1e-6)impostorNormal=normalize(normalSum);
 impostorDepth=depthSum/max(weightSum,1e-4);
 return sum;
}
float lodDither(vec2 pixel){return fract(52.9829189*fract(dot(floor(pixel),vec2(0.06711056,0.00583715))));}

// Liquid in a vessel (game/Liquids.h). The rings are its inside, turned on a lathe, the same numbers as liquid::profiles:
// height up it and radius, both as shares of its own. Change one, change the other.
const int VesselRings[3]=int[3](5,4,4);
const vec2 VesselRing[15]=vec2[15](vec2(0.03,0.90),vec2(0.52,0.90),vec2(0.60,0.53),vec2(0.92,0.31),vec2(0.985,0.31),
 vec2(0.04,0.90),vec2(0.70,0.92),vec2(0.90,0.70),vec2(0.97,0.72),vec2(0.97,0.72),vec2(0.04,0.85),vec2(0.80,0.85),vec2(0.84,0.60),vec2(0.97,0.60),vec2(0.97,0.60));
// Per metre, what each kind takes out of the light that goes through it, and the colour of what it scatters back; w is
// how it bends light. Water in a bottle is a hint of blue, oil is amber where it is thin and nearly black where it is not.
const vec4 LiquidTake[3]=vec4[3](vec4(3.4,1.3,0.9,1.33),vec4(7.0,24.0,78.0,1.47),vec4(17.0,2.2,23.0,1.36));
const vec3 LiquidGive[3]=vec3[3](vec3(0.03,0.055,0.065),vec3(0.085,0.034,0.004),vec3(0.05,0.26,0.035));
struct Vessel {int shape;float height,radius;vec3 n;float plane;};
// The ray o+d*t through the vessel, or through what is under its surface: in, out, and how much of it was inside.
bool vesselSpan(Vessel k,vec3 o,vec3 d,bool under,out float t0,out float t1,out float run){
 t0=1e9;t1=-1e9;run=0.0;float lean=dot(k.n,d),over=k.plane-dot(k.n,o);
 for(int i=1;i<VesselRings[k.shape];++i){
  vec2 a=VesselRing[k.shape*5+i-1],b=VesselRing[k.shape*5+i];float z0=(a.x-0.5)*k.height,z1=(b.x-0.5)*k.height,r0=a.y*k.radius,s=(b.y*k.radius-r0)/(z1-z0);
  float dz=abs(d.z)<1e-6?1e-6:d.z,ta=(z0-o.z)/dz,tb=(z1-o.z)/dz;vec2 t=vec2(max(min(ta,tb),0.0),max(ta,tb));
  float w=r0+s*(o.z-z0),A=dot(d.xy,d.xy)-s*s*d.z*d.z,B=dot(o.xy,d.xy)-s*w*d.z,C=dot(o.xy,o.xy)-w*w;
  if(abs(A)<1e-7)A=A<0.0?-1e-7:1e-7;
  float disc=B*B-A*C;
  if(disc<0.0){if(A>0.0)continue;}
  else{float q=sqrt(disc),e=(-B-q)/A,f=(-B+q)/A;
   if(A>0.0)t=vec2(max(t.x,e),min(t.y,f));
   else{float first=min(e,f),last=max(e,f);if(t.x<first)t.y=min(t.y,first);else t.x=max(t.x,last);}}
  if(under){if(abs(lean)<1e-6){if(over<0.0)continue;}else if(lean>0.0)t.y=min(t.y,over/lean);else t.x=max(t.x,over/lean);}
  if(t.y<=t.x)continue;
  t0=min(t0,t.x);t1=max(t1,t.y);run+=t.y-t.x;}
 return run>1e-5;}
float vesselRadius(int shape,float h){int i=1;for(;i<VesselRings[shape]-1;++i)if(h<=VesselRing[shape*5+i].x)break;
 vec2 a=VesselRing[shape*5+i-1],b=VesselRing[shape*5+i];return mix(a.y,b.y,clamp((h-a.x)/(b.x-a.x),0.0,1.0));}
// The wall leans by what it does over a stretch, not at a point: glass has no creases, the rings do.
vec3 vesselWall(Vessel k,vec3 p){
 float h=p.z/k.height+0.5,s=(vesselRadius(k.shape,h+0.05)-vesselRadius(k.shape,h-0.05))*k.radius/(0.1*k.height);
 if(h<VesselRing[k.shape*5].x+0.004)return vec3(0.0,0.0,-1.0);
 return normalize(vec3(p.xy/max(length(p.xy),1e-5),-s));}
// The chop on it. Its slosh side to side is the plane's (Liquids.cpp); this is everything smaller, and the lip where it
// climbs the glass.
float vesselChop(Vessel k,vec3 p,float stir,float time){
 float r=min(length(p.xy)/(k.radius*0.9),1.0),a=atan(p.y,p.x);
 return k.radius*(stir*(0.17*r*r*cos(2.0*a+1.0)*sin(time*31.0)+0.10*r*r*r*cos(3.0*a)*sin(time*43.0+1.0)+0.05*cos(r*9.0-time*37.0))+0.05*smoothstep(0.70,1.0,r));}
// Where a point in the room lands on the screen (0-1), and whether it does.
vec2 onScreen(vec3 p,out bool ahead){
 vec3 to=p-view.eyeYaw.xyz;float depth=(to.x*view.eyeYaw.w+to.y*view.basis.x)*view.basis.y+to.z*view.basis.z;ahead=depth>0.05;
 return 0.5+vec2(dot(to.xy,vec2(-view.basis.x,view.eyeYaw.w)),-(dot(to.xy,vec2(-view.eyeYaw.w,-view.basis.x))*view.basis.z+to.z*view.basis.y)*view.basis.w)*(0.5*stereo.darkness.z/max(depth,0.05));}
// The room from p along d. What is on the screen comes off the screen; what is not comes from the room's probe.
vec3 roomAlong(vec3 p,vec3 d,float reach,float nearest){
 float sky;vec3 far=probeReflection(p,d,0.25,sky).rgb;bool ahead;vec2 at=onScreen(p+d*reach,ahead);
 if(!ahead)return far;
 vec4 seen=textureLod(sceneDepth,clamp(at,0.002,0.998),0.0);vec2 edge=min(at,1.0-at);
 return seen.a>0.0&&seen.a<nearest?far:mix(far,seen.rgb,smoothstep(0.0,0.06,min(edge.x,edge.y)));}
// What the lamps do to something this small: a glint off the front of it, and the light that comes through and gathers.
void liquidLamps(vec3 p,vec3 N,vec3 V,vec3 through,out vec3 glint,out vec3 gather){
 glint=gather=vec3(0.0);ivec3 cell=ivec3(floor((p-lampGrid.origin.xyz)/lampGrid.origin.w));
 if(lampGrid.size.w>0&&all(greaterThanEqual(cell,ivec3(0)))&&all(lessThan(cell,lampGrid.size.xyz))){
  int base=((cell.z*lampGrid.size.y+cell.y)*lampGrid.size.x+cell.x)*16;
  for(int k=0;k<6;++k){uint entry=lampGrid.cells[base+k];if(entry==0u)break;
   int index=int(entry)-1;vec4 lamp=lampGrid.lamps[index*2],params=lampGrid.lamps[index*2+1];vec3 to=lamp.xyz-p;float d2=dot(to,to),r2=lamp.w*lamp.w;if(d2>=r2||d2<1e-4)continue;
   float t=1.0-d2/r2,power=params.x*3.2*t*t/(1.0+d2*0.12);if(power<0.01)continue;vec3 L=to/sqrt(d2);
   if(params.y>=0.0)power*=lampVisible(int(params.y),-to,lamp.w,0.02/lamp.w);
   vec3 tone=lampTone(params)*power;glint+=tone*pow(max(dot(N,normalize(L+V)),0.0),900.0)*4.0;gather+=tone*pow(max(dot(through,L),0.0),6.0);}}
 if(view.effects.x>0.5){glint+=lampColour(5600.0,0.0)*pow(max(dot(N,V),0.0),420.0)*5.0/(1.0+dot(p-view.eyeYaw.xyz,p-view.eyeYaw.xyz)*0.1);}}
// The colour of the light where it stands, apart from how much of it there is.
vec3 lightTone(vec3 p){vec4 fill=probeIrradiance(p,vec3(0.0,0.0,1.0));if(fill.w<0.0)return vec3(1.0);float l=dot(fill.rgb,vec3(0.2126,0.7152,0.0722));return l>1e-4?mix(vec3(1.0),fill.rgb/l,0.6):vec3(1.0);}
vec4 vesselLiquid(){
 vec3 axis=normalize(light1.xyz),eye=view.eyeYaw.xyz,toPixel=worldPos-eye;float away=length(toPixel);vec3 rd=toPixel/away;
 vec3 side=normalize(abs(axis.z)<0.9?cross(axis,vec3(0.0,0.0,1.0)):cross(axis,vec3(1.0,0.0,0.0)));mat3 frame=mat3(side,cross(axis,side),axis);
 int code=int(lighting.w+0.5),kind=code/4;Vessel k=Vessel(code-kind*4,lighting.x,lighting.z,normalize(vec3(uv,surface.y))*frame,light0.w);
 float packed=floor(light1.w+0.5),coat=floor(packed/4096.0);packed-=coat*4096.0;float froth=floor(packed/64.0),stir=(packed-froth*64.0)/63.0;coat/=63.0;froth/=63.0;
 float time=lampGrid.eye.w,flatDepth=max((toPixel.x*view.eyeYaw.w+toPixel.y*view.basis.x)*view.basis.y+toPixel.z*view.basis.z,0.02),stretch=away/flatDepth;
 // From a hand's breadth in front of it, or the sums run out of digits across a room.
 float skip=max(away-k.height*2.0,0.0);vec3 o=(eye+rd*skip-light0.xyz)*frame,d=rd*frame;
 float e0,e1,all;if(!vesselSpan(k,o,d,false,e0,e1,all)||away-skip>(e0+e1)*0.5+k.radius*0.1)discard;
 vec4 straight=texelFetch(sceneDepth,ivec2(gl_FragCoord.xy),0);if(straight.a<=0.0)straight.a=30.0;
 float reach=clamp((straight.a-flatDepth)*stretch,0.03,4.0);
 vec4 take=LiquidTake[kind];vec3 tone=lightTone(light0.xyz)*lighting.y;
 float level=k.plane,lean=dot(k.n,d);
 // Where it meets the surface decides how high the surface is there. Twice round is plenty.
 if(abs(lean)>0.02)for(int i=0;i<2;++i){vec3 q=o+d*((k.plane-dot(k.n,o))/lean);k.plane=level+vesselChop(k,q,stir*(kind==1?0.3:1.0),time);}
 else k.plane=level+k.radius*0.05;
 float t0,t1,run;vec3 front=o+d*e0,N=vesselWall(k,front);if(dot(N,d)>0.0)N=-N;
 vec3 glassN=frame*N;float fresnel=0.04+0.96*pow(1.0-clamp(dot(glassN,-rd),0.0,1.0),5.0);
 float sky;vec3 glint,gather;
 if(!vesselSpan(k,o,d,true,t0,t1,run)){
  // Nothing in it here but the glass and what it left there.
  float up=dot(k.n,front)-level,band=k.radius*(0.6+3.0*coat),streak=detailNoise(vec2(atan(front.y,front.x)*4.0,up*6.0/k.radius*0.05+3.0));
  float film=up<0.0?0.0:coat*exp(-up/(band*(0.12+0.5*streak)))*(0.45+0.55*streak);
  liquidLamps(light0.xyz+frame*front,glassN,-rd,rd,glint,gather);
  float bend=(streak-0.5)*film;bool ahead;vec2 at=onScreen(worldPos+normalize(rd+glassN*bend*0.35)*reach,ahead);vec4 bent=textureLod(sceneDepth,clamp(at,0.002,0.998),0.0);if(!ahead||bent.a<flatDepth)bent=straight;
  return vec4(bent.rgb*exp(-take.rgb*film*(kind==1?0.014:0.006))+LiquidGive[kind]*tone*film*0.10+mix(glint*0.6,glint,film)+probeReflection(light0.xyz,reflect(rd,glassN),0.08,sky).rgb*fresnel*0.7,flatDepth);}
 vec3 p0=o+d*t0;bool top=t0>e0+1e-4&&abs(dot(k.n,p0)-k.plane)<k.radius*0.02;
 vec3 waved=k.n;{vec3 a=normalize(abs(k.n.x)<0.8?cross(k.n,vec3(1.0,0.0,0.0)):cross(k.n,vec3(0.0,1.0,0.0))),b=cross(k.n,a);float s=k.radius*0.06,at=vesselChop(k,p0,stir,time);
  waved=normalize(k.n-a*(vesselChop(k,p0+a*s,stir,time)-at)/s-b*(vesselChop(k,p0+b*s,stir,time)-at)/s);}
 vec3 N0=top?waved:N;if(dot(N0,d)>0.0)N0=-N0;
 vec3 d1=refract(d,N0,1.0/take.w);float s0,s1,in1;
 if(!vesselSpan(k,p0+d1*1e-5,d1,true,s0,s1,in1)){s1=run;in1=run;}
 vec3 p1=p0+d1*s1;bool under=abs(dot(k.n,p1)-k.plane)<k.radius*0.02;vec3 N1=under?waved:vesselWall(k,p1);if(dot(N1,d1)<0.0)N1=-N1;
 vec3 d2=refract(d1,-N1,take.w);bool mirror=dot(d2,d2)<0.25;if(mirror)d2=reflect(d1,N1);
 vec3 at=light0.xyz+frame*p1,on=frame*d2;
 vec3 keep=exp(-take.rgb*in1),bed=mirror?probeReflection(at,on,0.1,sky).rgb*0.8+straight.rgb*0.2:roomAlong(at,on,reach,flatDepth);
 liquidLamps(light0.xyz+frame*p0,top?frame*N0:glassN,-rd,on,glint,gather);
 vec3 result=bed*keep+LiquidGive[kind]*(tone+gather*0.5)*(1.0-exp(-take.rgb*in1*1.6-in1*1.5))+gather*keep*0.10;
 if(kind==2)result+=vec3(0.035,0.30,0.02)*(0.25+0.75*(1.0-keep.r))*0.6;
 // Bubbles, on their way up while it is lively.
 float low=k.plane-dot(k.n,p0),around=atan(p0.y,p0.x)*k.radius;
 float lively=max(stir*(kind==1?0.5:1.0),froth*0.5);
 if(!top&&lively>0.05)for(int layer=0;layer<2;++layer){float cell=k.radius*(layer==0?0.17:0.10);vec2 g=vec2(around,low*1.5+time*(layer==0?0.10:0.06)*(kind==1?0.3:1.0))/cell+float(layer)*7.3;ivec2 id=ivec2(floor(g));vec2 f=fract(g)-0.5;
  float h=detailHash(id);if(h>lively*0.45)continue;f-=(vec2(detailHash(id+31),detailHash(id+77))-0.5)*0.5;float size=0.12+0.22*detailHash(id+13),r=length(f)/size;
  if(r<1.0)result=result*mix(1.0,mix(1.25,0.72,smoothstep(0.35,0.9,r)),smoothstep(1.0,0.8,r))+tone*0.35*smoothstep(0.4,0.0,length(f/size-vec2(-0.3,-0.35)));}
 // Froth on top, and the bright line where it climbs the glass.
 vec3 foam=mix(vec3(0.62,0.65,0.64),LiquidGive[kind]*3.0,kind==0?0.05:0.45)*tone;
 float thick=froth*k.radius*0.55*(0.75+0.5*detailNoise(vec2(around/k.radius*2.5,time*0.3)));
 float cover=top?froth*smoothstep(0.75-froth*0.6,0.95-froth*0.5,detailNoise(p0.xy/k.radius*5.0+time*0.15)):smoothstep(thick,thick*0.55,low)*step(0.0001,thick);
 float bubbles=0.75+0.35*detailNoise(p0.xy/k.radius*18.0+vec2(low,-low)*40.0/k.radius*0.05);
 result=mix(result,foam*bubbles,clamp(cover,0.0,1.0)*0.85);
 if(!top)result+=tone*0.10*(1.0-smoothstep(0.0,k.radius*0.05,abs(low-k.radius*0.03)));
 vec3 mirrorN=top?frame*N0:glassN;float shine=top?0.03+0.97*pow(1.0-clamp(dot(mirrorN,-rd),0.0,1.0),5.0):fresnel;
 result=mix(result,probeReflection(light0.xyz,reflect(rd,mirrorN),0.08,sky).rgb,shine*0.9)+glint;
 return vec4(max(result,vec3(0.0)),flatDepth);}
// A run of liquid in the air, or one drop of it: a rod or a ball of it with the room behind, upside down and tinted.
vec4 liquidRun(){
 vec2 c=uv*2.0-1.0;bool drop=light0.z>0.5;float r2=drop?dot(c,c):c.x*c.x;if(r2>=1.0)discard;
 vec3 dx=dFdx(inWorldPos),dy=dFdy(inWorldPos);vec2 ux=dFdx(uv),uy=dFdy(uv);float det=ux.x*uy.y-ux.y*uy.x;if(abs(det)<1e-14)discard;
 vec3 T=normalize((dx*uy.y-dy*ux.y)*sign(det)),B=normalize((dy*ux.x-dx*uy.x)*sign(det)),V=normalize(view.eyeYaw.xyz-worldPos);B=normalize(B-T*dot(T,B));vec3 F=cross(T,B);if(dot(F,V)<0.0)F=-F;
 float deep=sqrt(1.0-r2);vec3 N=normalize(T*c.x+(drop?B*c.y:vec3(0.0))+F*deep);int kind=int(light0.y+0.5);
 vec3 toPixel=-V*length(view.eyeYaw.xyz-worldPos);float flatDepth=max((toPixel.x*view.eyeYaw.w+toPixel.y*view.basis.x)*view.basis.y+toPixel.z*view.basis.z,0.02);
 vec4 straight=texelFetch(sceneDepth,ivec2(gl_FragCoord.xy),0);if(straight.a<=0.0)straight.a=30.0;
 // In by the front and out by the back, which leans the other way: the same turn twice.
 vec3 once=refract(-V,N,1.0/LiquidTake[kind].w),back=normalize(N-F*2.0*dot(N,F)),on=refract(once,back,LiquidTake[kind].w);if(dot(on,on)<0.25)on=reflect(once,back);
 vec3 tone=lightTone(worldPos)*lighting.y,keep=exp(-LiquidTake[kind].rgb*deep*light0.x*2.0*(kind==0?1.0:2.5)),glint,gather;
 liquidLamps(worldPos,N,V,on,glint,gather);float sky,shine=0.04+0.96*pow(1.0-clamp(dot(N,V),0.0,1.0),5.0);
 vec3 result=roomAlong(worldPos,on,clamp(straight.a-flatDepth,0.03,2.0),flatDepth)*keep+LiquidGive[kind]*(tone+gather*0.4)*(1.0-keep)+gather*keep*0.12;
 if(kind==2)result+=vec3(0.06,0.34,0.03)*deep;
 return vec4(mix(result,probeReflection(worldPos,reflect(-V,N),0.1,sky).rgb,shine*0.8)+glint*0.6,flatDepth);}

void main(){
 worldPos=inWorldPos+view.eyeYaw.xyz;   // (which way things face comes from inWorldPos: scene.vert)
 // surface.y: emission scale; 100 and up a resonance crystal (its emission scale above 100);
 // below 0 a finish with no emission: tenths of polish (how sharply it mirrors the room) in the
 // whole part of -y, metalness in the fraction.
 bool crystal=surface.y>=99.5;float emissionScale=crystal?surface.y-100.0:max(surface.y,0.0);
 float metal=surface.y<0.0?fract(-surface.y):0.0,polish=surface.y<0.0?floor(-surface.y)*0.1:0.0;
 outMaterial=vec4(1.0,0.0,0.5,1.0);
 // Painterly Horizon LOD crossfade: the real mesh and its impostor take
 // complementary halves of one screen dither across the band, so the swap
 // neither ghosts nor doubles density.
 bool impostorQuad=parallaxScale<=-1000.0;
 float lodDistance=impostorQuad?-(parallaxScale+1000.0):parallaxScale<0.0?-parallaxScale:0.0;
 if(lodDistance>0.0){
  float eyeDistance=length(worldPos-view.eyeYaw.xyz),handover=smoothstep(lodDistance*0.85,lodDistance*1.15,eyeDistance),h=lodDither(gl_FragCoord.xy);
  if(impostorQuad){if(h>=handover||(impostor.w>0.0&&h<smoothstep(impostor.w*0.8,impostor.w,eyeDistance)))discard;}
  else if(h<handover)discard;
 }
 vec2 sampleUV=uv;
 vec2 uvDx=dFdx(uv),uvDy=dFdy(uv);
 vec3 dx=dFdx(inWorldPos),dy=dFdy(inWorldPos);

 float materialDistance=length(worldPos-view.eyeYaw.xyz);
 // Magnification: screen pixels per source texel. Past a few pixels the relief
 // map and texel snapping become flat blocks that jump at texel edges, so they
 // fade out and the detail layer fades in.
 vec2 atlasSize=vec2(textureSize(colorMap,0));
 vec2 texelFootprint=(abs(uvDx)+abs(uvDy))*atlasSize;
 float pixelsPerTexel=1.0/max(max(texelFootprint.x,texelFootprint.y),0.0001);
 float closeup=smoothstep(2.5,9.0,pixelsPerTexel);
 // Detail feeds the per-pixel lamps, so it follows the same switch.
 bool staticWorld=lampGrid.flags.x!=0&&lampGrid.flags.y!=0&&surface.z<0.5&&surface.w>0.5&&surface.w<1.5;
 float detailAmount=staticWorld?closeup:0.0;
 float parallaxFade=(1.0-smoothstep(8.0,18.0,materialDistance))*(1.0-smoothstep(4.0,9.0,pixelsPerTexel));
 bool parallaxMaterial=parallaxScale>0.0&&surface.z<0.5&&parallaxFade>0.001;
 // lighting.w: 1 a normal map, +2 a surface map (roughness, metalness, cavity in the relief slot),
 // the fraction a corpse's dissolve.
 float mapFlags=floor(lighting.w+0.25);bool normalMapped=mapFlags>0.5&&mod(mapFlags,2.0)>0.5,surfaceMapped=mapFlags>1.5&&!impostorQuad&&LookA.y>0.0;
 bool litMaterial=normalMapped||light0.w+light1.w>0.0||detailAmount>0.001;
 vec3 tangent=vec3(0.0),bitangent=vec3(0.0),geometricNormal=vec3(0.0);
 bool tangentFrameValid=false;
 if(parallaxMaterial||litMaterial){
  float uvScale=max(max(abs(uvDx.x),abs(uvDx.y)),max(abs(uvDy.x),abs(uvDy.y)));
  vec2 frameDx=uvScale>0.0?uvDx/uvScale:vec2(0.0),frameDy=uvScale>0.0?uvDy/uvScale:vec2(0.0);
  float determinant=frameDx.x*frameDy.y-frameDx.y*frameDy.x;
  // The UV Jacobian shrinks as a surface fills more pixels. An absolute
  // epsilon disabled valid GGX/parallax frames on close walls and at higher
  // resolutions. Reject collapsed UV axes by their relative angle instead.
  float uvAreaScale=dot(frameDx,frameDx)*dot(frameDy,frameDy);
  if(uvAreaScale>0.0&&determinant*determinant>uvAreaScale*0.00000001){
   tangent=normalize((dx*frameDy.y-dy*frameDx.y)*sign(determinant));
   vec3 rawBitangent=(dy*frameDx.x-dx*frameDy.x)*sign(determinant);
   bitangent=normalize(rawBitangent-tangent*dot(tangent,rawBitangent));
   geometricNormal=normalize(cross(tangent,bitangent));
   tangentFrameValid=true;
  }
 }

 if(parallaxMaterial&&tangentFrameValid){
   // Single-sample offset mapping with offset limiting. The old 4-layer march
   // divided by the viewing angle and stacked ghost copies of the texture at
   // grazing angles, which swam as the camera turned. Fade it out at grazing
   // angles, where the derivative tangent frame is least stable.
   vec3 toEye=normalize(view.eyeYaw.xyz-worldPos);
   float grazingFade=smoothstep(0.3,0.65,abs(dot(toEye,geometricNormal)));
   vec2 direction=vec2(dot(toEye,tangent),dot(toEye,bitangent));
   float height=textureGrad(reliefMap,uv,uvDx,uvDy).r;
   sampleUV=uv+direction*(0.5-height)*parallaxScale*parallaxFade*grazingFade;
 }

 if(stereo.enabled.y>0.5)sampleUV=mix(crispTexelUV(sampleUV,uvDx,uvDy),sampleUV,smoothstep(5.0,11.0,pixelsPerTexel));
 vec4 color=impostorQuad?impostorColor(uv,uvDx,uvDy,materialDistance>lodDistance*2.0):textureGrad(colorMap,sampleUV,uvDx,uvDy);
 // The impostor's visible surface lies in front of or behind its card.
 if(impostorQuad)worldPos+=normalize(view.eyeYaw.xyz-worldPos)*impostorDepth*light1.x;
 // A soft light card (surface code 6: a light shaft's, Scene3D.cpp drawLightShafts): its light added to
 // what lies behind it, its strength the texel's alpha times its opacity (light0.x) times its corners'
 // fade (lighting.y); faded where it nears what was drawn behind it (light0.y metres of the room's planar
 // depth, when the frame has it), so it melts into the floor it lands on and the walls it brushes, and
 // (light1.z) as it turns edge-on to the eye, so a card never shows as a flat plane.
 if(surface.z>=5.5&&surface.z<6.5){
  vec4 ray=textureGrad(colorMap,uv,uvDx,uvDy);
  vec3 toCard=worldPos-view.eyeYaw.xyz;float ahead=toCard.x*view.eyeYaw.w+toCard.y*view.basis.x;
  float cardDepth=max(ahead*view.basis.y+toCard.z*view.basis.z,0.0);
  float a=ray.a*light0.x*lighting.y;
  if(light0.z>0.5&&light0.y>0.0){float behind=texelFetch(sceneDepth,ivec2(gl_FragCoord.xy),0).a;if(behind>0.0)a*=smoothstep(0.0,1.0,clamp((behind-cardDepth)/light0.y,0.0,1.0));}
  if(light1.z>0.5){vec3 n=cross(dx,dy);float nl=length(n);float facing=nl>1e-12?abs(dot(n/nl,normalize(-toCard))):1.0;a*=smoothstep(0.08,0.5,facing);}
  if(a<0.002)discard;
  // In linear light the cards' shares add up as light does (the colour made linear, not each share).
  vec3 added=(view.effects.w>0.5?toLinear(ray.rgb):ray.rgb)*a*lighting.x;
  outColor=vec4(added,1);
  return;
 }
 // A particle card (Particles.cpp, surface code 5): its atlas read smooth (never snapped to texels),
 // on toward its flipbook's next frame (light1: blend, step), its own opacity (light0.x), faded where
 // it nears what was drawn behind it (over light0.y metres of the room's planar depth, when the frame
 // has it: light0.z), lit by its corners as the CPU found the room's light there, the probes' colour
 // in the share of it they carry.
 if(surface.z>=4.5&&surface.z<5.5){
  vec4 card=textureGrad(colorMap,uv,uvDx,uvDy);
  if(light1.x>0.0)card=mix(card,textureGrad(colorMap,uv+vec2(light1.y,0.0),uvDx,uvDy),light1.x);
  vec3 toCard=worldPos-view.eyeYaw.xyz;float ahead=toCard.x*view.eyeYaw.w+toCard.y*view.basis.x;
  float cardDepth=max(ahead*view.basis.y+toCard.z*view.basis.z,0.0);
  float a=card.a*light0.x;
  if(light0.z>0.5&&light0.y>0.0){float behind=texelFetch(sceneDepth,ivec2(gl_FragCoord.xy),0).a;if(behind>0.0)a*=clamp((behind-cardDepth)/light0.y,0.0,1.0);}
  if(a<0.003)discard;
  vec3 lit=card.rgb*lighting.x*lighting.y*0.96/(1.0+surface.x*0.018);
  if(lighting.x<1.5){
   vec4 fill=probeIrradiance(worldPos,normalize(-toCard));
   if(fill.w>=0.0){vec3 light=ProbeCeiling*(1.0-exp(-fill.rgb*ProbeGain*FillScale/ProbeCeiling));float luma=dot(light,vec3(0.2126,0.7152,0.0722));
    if(luma>1e-4)lit*=mix(vec3(1.0),light/luma,clamp(luma/max(lighting.y,0.02),0.0,1.0));}
  }
  outMaterial=vec4(1.0,0.0,0.5,1.0);
  outColor=view.effects.w>0.5?vec4(max(lit,vec3(0.0)),a):vec4(toDisplay(filmic(lit*0.95)),a);
  return;
 }
 // Liquid in a bottle, and liquid on its way out of one. Nothing for post.frag to do: they bring their own shine.
 if(WaterPart==2&&surface.z>=6.5){outColor=surface.z<7.5?vesselLiquid():liquidRun();outMaterial=vec4(1.0,0.0,0.5,1.0);return;}
 if(color.a<(surface.z>0.5?0.01:0.5))discard;
 // Water with the room behind it to look at (the split's copy, GpuRenderer splitScene). What you see is the bed, bent by
 // the surface and dimmed by however much water it came through, plus the light the water itself throws back. The mirror
 // on top is post.frag's job: it gets the lean of the surface instead of a finish.
 if(WaterPart==2&&surface.z>=3.0&&surface.z<4.0&&lampGrid.water[0].w>0.5&&view.effects.w>0.5){
  int basin=waterAt(worldPos,0.2);
  vec4 body=basin<0?vec4(worldPos.z,worldPos.z-0.5,1.0,8321.0):WaterRow(basin,1),take=basin<0?vec4(0.5,0.2,0.15,9.0):WaterRow(basin,2),give=basin<0?vec4(0.03,0.09,0.1,0.0):WaterRow(basin,3);
  vec3 toWater=worldPos-view.eyeYaw.xyz;float away=length(toWater),flatDepth=max((toWater.x*view.eyeYaw.w+toWater.y*view.basis.x)*view.basis.y+toWater.z*view.basis.z,0.02);
  float stretch=away/flatDepth,t0=lampGrid.eye.w;bool below=toWater.z>0.0;
  vec2 size=vec2(textureSize(sceneDepth,0)),here=gl_FragCoord.xy/size;
  // The waves are honest and so are nearly invisible: a real ring is a millimetre high a second later. Lean on them.
  vec4 wave=waveAt(worldPos.xy);vec2 run=waterRun(body.w);body.w=mod(body.w,4.0);vec2 lean=waterSlope(worldPos.xy-run*t0,body.z,away)+wave.yz*2.4;
  // Straight through first: how deep it is here says how far the bed may slide. A shift that lands on something in front
  // of the water (a rail, a leg) is no use, so it is halved, then dropped.
  float behind=texelFetch(sceneDepth,ivec2(gl_FragCoord.xy),0).a;behind=behind>0.0?behind:1000.0;
  float through=max(behind-flatDepth,0.0)*stretch;
  vec2 slide=vec2(dot(lean,vec2(-view.basis.x,view.eyeYaw.w)),-dot(lean,vec2(-view.eyeYaw.w,-view.basis.x)*view.basis.z)*view.basis.w)*(-0.25*min(through,1.6)*0.5*stereo.darkness.z/flatDepth);
  vec4 bed=vec4(texelFetch(sceneDepth,ivec2(gl_FragCoord.xy),0).rgb,behind);
  for(int k=0;k<2;++k){vec4 bent=textureLod(sceneDepth,clamp(here+slide,0.5/size,1.0-0.5/size),0.0);if(bent.a>flatDepth+0.01){bed=bent;break;}slide*=0.4;}
  through=max(bed.a-flatDepth,0.0)*stretch;
  if(below){
   // Looking up out of it. The whole room is squeezed into a round window overhead (Snell did this one); outside the
   // window the surface is a mirror and post.frag has it. Water on the way here is post.frag's too.
   vec3 dir=toWater/away,bentDir=refract(dir,normalize(vec3(lean,-1.0)),1.33);bed=vec4(0.0,0.0,0.0,1000.0);
   if(dot(bentDir,bentDir)>0.5){vec3 to=toWater+bentDir*clamp(through,0.8,8.0);
    float ahead=(to.x*view.eyeYaw.w+to.y*view.basis.x)*view.basis.y+to.z*view.basis.z;
    vec2 seen=here;if(ahead>0.05)seen=0.5+vec2(dot(to.xy,vec2(-view.basis.x,view.eyeYaw.w)),-(dot(to.xy,vec2(-view.eyeYaw.w,-view.basis.x))*view.basis.z+to.z*view.basis.y)*view.basis.w)*(0.5*stereo.darkness.z/ahead);
    vec4 open=textureLod(sceneDepth,clamp(seen,0.5/size,1.0-0.5/size),0.0);bed=open.a>flatDepth||open.a<=0.0?open:vec4(texelFetch(sceneDepth,ivec2(gl_FragCoord.xy),0).rgb,1000.0);}
  }
  // Light in the water: what the lamps lay on the surface here, in the room's own colour.
  float lit=lighting.x*lighting.y;vec3 tone=vec3(1.0);
  if(lighting.x<1.5){vec4 fill=probeIrradiance(worldPos,vec3(0.0,0.0,1.0));
   if(fill.w>=0.0){float luma=dot(fill.rgb,vec3(0.2126,0.7152,0.0722));if(luma>1e-4)tone=mix(vec3(1.0),fill.rgb/luma,0.6);}}
  // The light had to come down before it could come back up.
  vec3 keep=exp(-take.rgb*(through+0.5*min(through,max(body.x-body.y,0.0))));
  vec3 result=below?bed.rgb:bed.rgb*keep+give.rgb*tone*lit*(1.0-exp(-take.rgb*through));
  // Where there is no water there is no mirror: the last couple of centimetres fade out against whatever they touch.
  float edge=below?1.0:smoothstep(0.0,0.035,through);
  vec2 packedLean=clamp(sign(lean)*sqrt(min(abs(lean),1.0)),-1.0,1.0)*0.5+0.5;
  // Froth where the water was hit (it rides on the waves, WaterField) and a line of scum where it stands against
  // something: thick on foul water, a hint on clean. Both break up into patches or they read as chalk.
  float scum=below?0.0:body.w*(1.0-smoothstep(0.015,0.05+0.09*give.w,through))*(0.3+0.7*give.w)*smoothstep(0.35,0.75,detailNoise(worldPos.xy*1.3+2.0));
  float froth=min(wave.w*1.5*min(body.w,1.5),1.2),grain=0.0;
  if(froth+scum>0.01){vec2 at=worldPos.xy+lean*0.12;grain=0.12+0.88*(detailNoise(at*13.0+t0*0.21)*0.6+detailNoise(at*31.0-t0*0.33)*0.4);
   float foam=smoothstep(grain,grain+0.22,froth)*0.75+smoothstep(grain*0.8,grain*0.8+0.3,scum)*0.6;foam=min(foam,0.85)*step(flatDepth,30.0);
   result=mix(result,mix(vec3(0.55,0.60,0.58),vec3(0.24,0.23,0.17),give.w)*tone*lit,foam);edge*=1.0-foam*0.9;}
  // A little dither, or eight bits of lean draw steps across the reflections.
  packedLean+=(lodDither(gl_FragCoord.xy)-0.5)/255.0;
  // r 1-7: water, and how much of its mirror shows (no finish comes out this low: roughness starts at 8). g, b: the lean.
  outMaterial=vec4(floor(1.0+edge*6.0+0.5)/255.0,packedLean,1.0);
  outColor=vec4(max(result,vec3(0.0)),flatDepth);
  return;
 }
 // A corpse dissolving: the fraction rides above the normal-map flag in lighting.w.
 float dissolveFade=clamp((fract(lighting.w+0.25)-0.25)/0.45,0.0,1.0);
 if(dissolveFade>0.003&&lodDither(gl_FragCoord.xy)<dissolveFade)discard;
 // Wetness: a damp sheen everywhere plus puddles on level static ground.
 // Wet porous surfaces darken and their roughness collapses toward a mirror.
 // The material: per texel from the surface map (Materials.h), else the finish's single value.
 vec4 surfaceTexel=surfaceMapped?textureGrad(reliefMap,sampleUV,uvDx,uvDy):vec4(0.5,0.0,0.0,1.0);
 float materialRoughness=surfaceMapped?max(surfaceTexel.g,0.02):clamp(1.0-fract(surface.z),0.18,1.0),wetness=0.0;
 float metalness=surfaceMapped?surfaceTexel.b:metal,cavity=surfaceMapped?surfaceTexel.a:1.0,smudge=1.0;
 // Grunge: two octaves of noise in world space (on the face's dominant plane) move every finish's
 // roughness by up to a fifth either way, smudges and wear at room and hand scale, so even a flat
 // paint or a pack's tiny palette texture never draws one even highlight.
 if(surface.z<0.5&&surface.w<1.5&&!impostorQuad){vec3 an=abs(cross(dx,dy));vec2 gp=an.z>=max(an.x,an.y)?worldPos.xy:an.x>=an.y?worldPos.yz:worldPos.xz;
  float g=detailNoise(gp*1.7)*0.65+detailNoise(gp*6.1+vec2(3.7,1.3))*0.35;materialRoughness=clamp(materialRoughness*(1.0+0.4*(g-0.5)),0.02,1.0);
  // Smudges and dust dull the sheen in patches: the whole specular, lamps' and room's alike.
  // A texture with no surface map of its own (a flat paint, a palette) takes it the harder.
  smudge=mix(surfaceMapped?0.85:0.5,1.0,smoothstep(0.25,0.75,detailNoise(gp*3.3+vec2(9.1,4.7))));
  // And one at the size of a room: where a wall was scrubbed once and where nobody bothered.
  float broad=detailNoise(gp*0.43+vec2(5.3,8.9))*0.7+detailNoise(gp*1.1+vec2(1.9,6.1))*0.3;materialRoughness=clamp(materialRoughness*mix(0.72,1.22,smoothstep(0.25,0.75,broad)),0.02,1.0);}
 // Black you can see through is a shadow. Shadows do not shine: on a wet road under a white sky they came out paler than the road.
 if(color.a<0.99&&max(color.r,max(color.g,color.b))<=0.0)smudge=0.0;
 // Resonance crystal reads as mineral: the body's flat cyan pulled toward a deep cold grey-teal and
 // lit like polished stone; the glow is added below, concentrated in the cores.
 if(crystal){float l=dot(color.rgb,vec3(0.2126,0.7152,0.0722));color.rgb=mix(vec3(l),color.rgb,0.45)*vec3(0.5,0.7,0.8);}
 // A liquid: a blended surface with near-mirror gloss reflects like a puddle.
 bool liquid=surface.z>=3.0&&surface.z<4.0;
 if(liquid){materialRoughness=0.04;wetness=1.0;}
 // Wetness is local (renderer/Wetness.h): a floor is wet only where the map's mask says (round its
 // water, under its leaks, at its drains, its authored WET patches, a damp map's seeps), on the floor
 // the mask was made for (not a deck, a table or a crate over it), with puddles only in the low spots
 // inside a wet patch; outdoors the open sky takes the rain (sunColor.w) in patches. A wall is wet only
 // in streaks under a source. Wet porous surfaces darken; the film's mirror is post.frag's.
 float wetDebug=0.0;vec2 heave=vec2(0.0);vec3 dent=vec3(0.0);
 if(surface.z<0.5&&surface.w>0.5&&surface.w<1.5){
  vec3 Nw=normalize(cross(dx,dy));if(dot(Nw,view.eyeYaw.xyz-worldPos)<0.0)Nw=-Nw;
  vec4 wear;float leaves;vec4 wm=wetMask(worldPos,wear,abs(Nw.z)<0.35,leaves);float rain=lampGrid.sunColor.w;
  float bio=0.0;
  // The face's own flat, for the noise: along it and up it. The same coarse texels as everything else until they are too small to see.
  bool flatFace=abs(Nw.z)>0.7;vec3 faceU=flatFace?vec3(1.0,0.0,0.0):normalize(vec3(-Nw.y,Nw.x,0.0)),faceV=flatFace?vec3(0.0,1.0,0.0):vec3(0.0,0.0,1.0);
  vec2 face=vec2(dot(worldPos,faceU),dot(worldPos,faceV)),faceX=vec2(dot(dx,faceU),dot(dx,faceV)),faceY=vec2(dot(dy,faceU),dot(dy,faceV));
  float footprint=max(length(dx),length(dy));vec2 whole=face;face=mix((floor(face*64.0)+0.5)/64.0,face,smoothstep(0.2,0.7,footprint*64.0));
  vec4 painted=vec4(0.0);vec4 rubbed=vec4(0.0);bool leafy=lodDistance>0.0||impostorQuad;
  if(!leafy){float over=worldPos.z-wm.a;
   if(Nw.z>0.8&&abs(over)<0.16)weatherMask(worldPos,true,painted,rubbed);
   else{weatherMask(worldPos+Nw*0.14,false,painted,rubbed);
    // The floor's dirt and damp do not stop dead at the skirting.
    if(abs(Nw.z)<0.35){vec4 low;vec4 none;vec4 w0;float l0;
     if(weatherMask(worldPos+Nw*0.3,true,low,none)){float up=worldPos.z-wetMask(worldPos+Nw*0.3,w0,false,l0).a;
      float climb=1.0-smoothstep(0.0,0.12+0.55*detailNoise(vec2(face.x*2.1,3.7)),max(0.0,up));painted=max(painted,vec4(0.0,low.g,0.0,low.a)*climb*step(-0.12,up));}}}}
  bio=rubbed.w;
  if(Nw.z>0.8){
   // What the floor remembers (Wetness.cpp bakeWear), broken up so that no edge of it is the mask's.
   float here=1.0-smoothstep(0.35,0.6,abs(worldPos.z-wm.a));
   // Upstairs keeps its own dust and moss (WEAR with heights): the map of the floor only knows the floor.
   vec3 kept=max(wear.rgb*here,vec3(rubbed.z,0.0,0.0));
   if(dot(kept,vec3(1.0))>0.01){
    float coarse=detailNoise(worldPos.xy*1.3+vec2(2.7,9.4)),fine=detailNoise(worldPos.xy*7.0+vec2(4.4,0.8)),grit=detailNoise(worldPos.xy*31.0);
    vec3 cover=smoothstep(vec3(0.0),vec3(0.45),kept*1.45-vec3(coarse*0.55+fine*0.3,(1.0-coarse)*0.55+fine*0.2,coarse*0.6+fine*0.15))*max(here,step(0.004,rubbed.z));
    float dust=cover.r*(0.75+0.25*grit)*(1.0-cover.b);
    // Dust is paler than what it lies on, or it is not dust, it is a stain.
    float under=dot(color.rgb,vec3(0.2126,0.7152,0.0722));color.rgb=mix(color.rgb,vec3(1.06,1.0,0.9)*(under*0.88+0.022),dust*0.6);
    color.rgb*=mix(1.0,0.86,cover.g);color.rgb*=mix(vec3(1.0),vec3(0.26,0.24,0.22),cover.b*(0.8+0.2*fine));
    materialRoughness=mix(mix(mix(materialRoughness,max(materialRoughness*0.62,min(materialRoughness,0.3)),cover.g*(1.0-metalness)),0.97,dust),0.2,cover.b*0.85);
    smudge*=1.0-0.7*dust;}
   bio=max(wear.a*here,rubbed.w);
   // Nothing grows through a clean slab. Round a plant it cracks, the pieces lift, and at the stem it is soil.
   // The floor itself, to a hand's height: a fern's lowest leaves are also flat and also near the floor, and they went brown.
   float level=lodDistance>0.0||impostorQuad?0.0:1.0-smoothstep(0.08,0.16,abs(worldPos.z-wm.a));
   vec2 roots=wear.a>0.0&&level>0.0?rootMask(worldPos)*level:vec2(0.0);
   if(roots.x>0.02){
    float foot=max(length(dx),length(dy));
    // On the same coarse grid as everybody else's texels, until they are too small to see.
    vec2 gp=mix((floor(worldPos.xy*44.0)+0.5)/44.0,worldPos.xy,smoothstep(0.2,0.7,foot*44.0));
    vec4 ma=textureGrad(weatherMap[0],face*0.31,faceX*0.31,faceY*0.31),mb=textureGrad(weatherMap[1],face*0.53+vec2(0.37,0.11),faceX*0.53,faceY*0.53);
    float lump=detailNoise(gp*3.1+vec2(6.2,1.8)),crumb=0.5*ma.b+0.5*mb.g,grain=mb.b;
    vec2 bent=gp+0.10*vec2(lump-0.5,detailNoise(gp*3.1+vec2(1.4,9.6))-0.5)+0.055*vec2(ma.b-0.5,mb.g-0.5)+0.02*vec2(grain-0.5,ma.a-0.5);
    vec4 big=slabPieces(bent*2.3),small=slabPieces(bent*6.1+vec2(3.7,8.2));
    float far=smoothstep(0.03,0.14,foot),aa=foot*2.5;
    float reach=roots.x+0.35*(lump-0.5);
    float wide=0.17*smoothstep(0.10,0.95,reach),narrow=0.20*smoothstep(0.42,1.0,reach);
    float crack=wide>0.004?1.0-smoothstep(wide*0.55,wide+0.02+aa,big.x):0.0;
    float chip=narrow>0.004?1.0-smoothstep(narrow*0.55,narrow+0.03+aa*2.6,small.x):0.0;
    // Pieces go missing whole, the small ones first.
    float gone=smoothstep(0.50,0.58,roots.y*1.25+0.42*(small.y-0.5)+0.30*(big.y-0.5)+0.12*(crumb-0.5));
    // And the hairlines that run off out of the patch, from the noise.
    float hair=smoothstep(0.40,0.75,1.0-mb.a)*smoothstep(0.12,0.55,reach)*(1.0-far)*0.8;
    float hole=mix(max(max(crack,max(chip,hair)),gone),clamp(0.25*reach+roots.y,0.0,1.0),far);
    // What is left of the slab: trodden-in dirt, every piece its own shade, a pale chipped lip along the crack.
    float dirt=smoothstep(0.0,0.6,reach+0.15*(crumb-0.5));
    float lip=(1.0-far)*smoothstep(wide,wide+0.03,big.x)*(1.0-smoothstep(wide+0.04,wide+0.12,big.x))*smoothstep(0.15,0.5,reach);
    vec3 slab=color.rgb*mix(vec3(1.0),vec3(0.52,0.42,0.31),dirt*0.9)*mix(1.0,0.72+0.5*big.y,smoothstep(0.1,0.6,reach))*(1.0+0.30*lip*grain);
    // Soil: dark, damp, with crumbs of the slab in it. In a crack it is deep and nobody has seen the bottom.
    float open=max(gone,far);
    vec3 soil=mix(vec3(0.030,0.021,0.013),vec3(0.088,0.064,0.040),0.55*crumb+0.45*grain)*mix(0.42,1.0,open)*(0.75+0.5*lump);
    soil=mix(soil,color.rgb*vec3(0.62,0.55,0.45),smoothstep(0.72,0.92,ma.a*0.6+grain*0.4)*open*(1.0-far)*0.55);
    color.rgb=mix(slab,soil,hole);
    heave=(big.zw*0.55*smoothstep(0.2,0.8,reach)+small.zw*0.5*smoothstep(0.5,1.0,reach))*(1.0-hole)*(1.0-far)+vec2(crumb-0.5,grain-0.5)*0.5*hole*(1.0-far);
    materialRoughness=mix(materialRoughness,0.96,max(hole,dirt*0.7));smudge*=1.0-0.85*max(hole,dirt*0.6);
    bio*=1.0-0.75*hole; // Moss likes the slab. The soil has tenants already.
   }
   float wet=wm.r*(1.0-smoothstep(0.35,0.6,abs(worldPos.z-wm.a))),pool=wm.g;
   if(rain>0.0){vec4 sky=probeIrradiance(worldPos,vec3(0.0,0.0,1.0));float open=sky.w>=0.0?sky.a:1.0;
    float patches=smoothstep(0.35,0.6,puddleField(worldPos.xy*0.6+vec2(3.1,1.7)));
    wet=max(wet,rain*smoothstep(0.55,0.85,open)*mix(0.45,1.0,patches));pool=max(pool,rain*open*0.5);}
   float puddle=smoothstep(0.7,0.78,puddleField(worldPos.xy)*0.7+pool*0.5)*smoothstep(0.35,0.7,wet);
   wetness=max(wet*0.4,puddle);wetDebug=wet;
  }
  // The bottom of a wall is the colour of the mop water; overgrowth climbs and drapes across walls and door headers.
  if(abs(Nw.z)<0.35){vec4 footWear;float unused;vec4 foot=wetMask(worldPos+Nw*0.32,footWear,false,unused);float up=worldPos.z-foot.a;
   float wallU=dot(worldPos.xy,vec2(-Nw.y,Nw.x));
   if(up>-0.1&&up<1.2){float ragged=detailNoise(vec2(wallU*2.3,worldPos.z*1.1))*0.6+detailNoise(vec2(wallU*9.0,worldPos.z*5.0))*0.4;
    float grime=smoothstep(0.0,0.5,footWear.r*1.2)*(1.0-smoothstep(0.1,0.35+0.75*ragged,up));
    color.rgb*=mix(vec3(1.0),vec3(0.56,0.52,0.47),grime*0.8);materialRoughness=mix(materialRoughness,0.95,grime*0.7);smudge*=1.0-0.5*grime;}
   // The same sample meets the floor on both sides of the corner. A short
   // broken tide mark rises from it. Higher stains require an actual plant.
   if(wear.a>0.0&&up>-0.12){
    float rise=detailNoise(worldPos.xy*2.6+vec2(1.1,4.3));
    float root=wear.a*(1.0-smoothstep(0.0,0.18+wear.a*(0.25+0.6*rise),max(0.0,up)));
    bio=max(bio,max(root,leaves));
   }}
  // Weather, painted by hand. Under the moss: the moss came later.
  if(dot(painted,vec4(1.0))+rubbed.x+rubbed.y>0.004){
   vec4 ma=textureGrad(weatherMap[0],face*0.31,faceX*0.31,faceY*0.31),mb=textureGrad(weatherMap[1],face*0.53+vec2(0.37,0.11),faceX*0.53,faceY*0.53);
   // The room-sized version of the same noise, on its side, so that nobody finds the tile.
   vec4 broad=textureGrad(weatherMap[0],face.yx*0.071+vec2(0.23,0.61),faceX.yx*0.071,faceY.yx*0.071);
   // What runs, runs down: the same noise pulled long. A floor has no down.
   float run=flatFace?ma.b:0.62*textureGrad(weatherMap[1],face*vec2(1.25,0.16),faceX*vec2(1.25,0.16),faceY*vec2(1.25,0.16)).g+0.38*mb.r;
   float farther=smoothstep(0.02,0.10,footprint),grain=mb.b;
   // Nobody stains a wall in circles.
   float shape=0.55+0.80*(0.65*detailNoise(face*1.9+vec2(3.3,7.9))+0.35*detailNoise(face*5.3+vec2(8.1,2.6)));
   painted=clamp(painted*shape,0.0,1.0);rubbed=clamp(rubbed*shape,0.0,1.0);
   if(painted.r>0.004&&metalness<0.5){
    // Cracks. A few long ones first, then the small ones between them, then the face comes off.
    // On a finer grid than the rest and read a texel wide, or a hairline is a row of dots.
    vec2 split=mix((floor(whole*128.0)+0.5)/128.0,whole,smoothstep(0.2,0.7,footprint*128.0)),splitX=faceX*0.62,splitY=faceY*0.62;
    float least=0.62/128.0;splitX*=max(1.0,least/max(length(splitX),1e-6));splitY*=max(1.0,least/max(length(splitY),1e-6));
    float hair=textureGrad(weatherMap[1],split*0.53+vec2(0.37,0.11),splitX*0.85,splitY*0.85).a;
    float place=9.0*detailNoise(face*0.55+vec2(5.7,1.9));
    vec4 ca=crackMap(split*0.62,splitX,splitY,place);
    float c=clamp(painted.r*(0.80+0.5*broad.b),0.0,1.0),shy=smoothstep(0.0,0.12,c);
    // A faint crack is a thin one that gives up sooner. Only its fattest knot is a bird on the wall.
    float reach=weatherCover(c,0.6*detailNoise(face*3.1+vec2(2.2,6.4))+0.4*broad.a,0.35);
    float line=smoothstep(mix(0.26,0.05,c),mix(0.55,0.24,c),1.0-ca.r)*shy*mix(reach,1.0,smoothstep(0.5,0.9,c))*mix(0.7,1.0,c),fine=smoothstep(0.20,0.55,1.0-hair)*smoothstep(0.18,0.60,c),web=smoothstep(0.42,0.80,1.0-ca.g)*smoothstep(0.35,0.85,c);
    float lost=1.03-0.40*smoothstep(0.35,1.0,c),pit=ca.a*0.72+ca.b*0.28,gone=smoothstep(lost,lost+0.03,pit),lip=smoothstep(lost-0.06,lost,pit)*(1.0-gone);
    color.rgb*=mix(1.0,0.86,smoothstep(0.1,0.9,c)*(1.0-ma.b));
    color.rgb=mix(color.rgb*(1.0+0.28*lip),color.rgb*mix(vec3(0.44,0.41,0.37),vec3(0.80,0.76,0.70),grain),gone);
    color.rgb*=mix(1.0,0.14,max(line,0.62*fine))*mix(1.0,0.62,web*(1.0-gone));
    // Which way the broken edge faces: the noise a texel along and a texel up.
    vec2 e=vec2(0.012,0.0);vec4 au=crackMap((split+e.xy)*0.62,splitX,splitY,place),av=crackMap((split+e.yx)*0.62,splitX,splitY,place);
    float here=ca.r*smoothstep(0.1,0.5,c)-1.4*gone;
    vec2 slope=vec2(au.r*smoothstep(0.1,0.5,c)-1.4*smoothstep(lost,lost+0.03,au.a*0.72+au.b*0.28)-here,av.r*smoothstep(0.1,0.5,c)-1.4*smoothstep(lost,lost+0.03,av.a*0.72+av.b*0.28)-here);
    dent-=(faceU*slope.x+faceV*slope.y)*0.9*(1.0-farther);
    materialRoughness=mix(materialRoughness,0.96,max(gone,line));smudge*=1.0-0.8*max(gone,line);}
   if(painted.b>0.004){
    // Rust. On metal it is the metal; on anything else it is what came down off the metal.
    float r=painted.b,noise=mix(mix(mb.g,run,flatFace?0.2:0.62),ma.b,0.3),stain=weatherCover(r,noise,0.55),core=smoothstep(0.18,0.85,r*1.25-noise);
    // Brown long before it is orange. The orange is only the newest of it.
    vec3 rust=mix(vec3(0.036,0.016,0.010),vec3(0.112,0.044,0.018),clamp(0.5*ma.b+0.5*grain,0.0,1.0));rust=mix(rust,vec3(0.205,0.078,0.024),smoothstep(0.70,0.95,mb.g*0.6+ma.a*0.4)*0.75);
    vec3 stained=mix(color.rgb*mix(vec3(1.0),vec3(0.74,0.50,0.32),stain*0.90),rust,core*0.70);
    color.rgb=mix(stained,mix(color.rgb*mix(vec3(1.0),vec3(0.72,0.50,0.36),stain),rust*1.15,smoothstep(0.05,0.45,r*1.25-noise)),metalness);
    metalness*=1.0-stain;materialRoughness=mix(materialRoughness,0.93,stain*0.85);smudge*=1.0-0.75*stain;}
   if(painted.g>0.004){
    // Dirt: thick where it is thick, and always a little of what is under it.
    float noise=flatFace?ma.b*0.45+broad.a*0.25+mb.g*0.30:run*0.45+ma.b*0.30+broad.a*0.25,film=weatherCover(painted.g,noise,0.60),cake=smoothstep(0.30,0.85,painted.g*1.25-noise);
    color.rgb*=mix(vec3(1.0),vec3(0.50,0.44,0.36),film*0.85);
    color.rgb=mix(color.rgb,mix(vec3(0.030,0.022,0.014),vec3(0.105,0.080,0.054),grain*0.7+ma.b*0.3),cake*0.72);
    metalness*=1.0-0.8*film;materialRoughness=mix(materialRoughness,0.96,film*0.85);smudge*=1.0-0.7*film;}
   if(painted.a>0.004){
    // Damp: one dark shape with a tide line round it, and salts where it dried further out last summer.
    float f=painted.a*1.25-(broad.b*0.30+ma.b*0.30+run*0.40),in_=smoothstep(-0.02,0.16,f),deep=smoothstep(0.02,0.55,f+0.25*(mb.g-0.5)),tide=smoothstep(-0.10,0.0,f)*(1.0-smoothstep(0.0,0.14,f)),salt=smoothstep(-0.22,-0.12,f)*(1.0-smoothstep(-0.11,-0.04,f))*smoothstep(0.02,0.2,painted.a);
    color.rgb*=mix(vec3(1.0),vec3(0.76,0.73,0.68),in_)*mix(vec3(1.0),vec3(0.48,0.47,0.45),deep*(0.70+0.30*ma.b));color.rgb*=mix(vec3(1.0),vec3(0.74,0.63,0.48),tide*0.75);color.rgb+=vec3(0.040,0.039,0.036)*salt*smoothstep(0.45,0.85,grain);
    materialRoughness*=mix(1.0,0.50,0.35*in_+0.65*deep);}
   if(rubbed.x>0.004){
    // Worn: shoulders and trolleys, so sideways. Down to something paler and smoother.
    float scuff=textureGrad(weatherMap[1],face.yx*vec2(1.1,0.13),faceX.yx*vec2(1.1,0.13),faceY.yx*vec2(1.1,0.13)).g,worn=weatherCover(rubbed.x,scuff*0.65+ma.b*0.35,0.5);
    float under=dot(color.rgb,vec3(0.2126,0.7152,0.0722));color.rgb=mix(color.rgb,vec3(1.05,1.0,0.92)*(under*1.30+0.030),worn*0.72);materialRoughness=mix(materialRoughness,min(materialRoughness,0.42),worn*0.7);}
   if(rubbed.y>0.004){
    float seep=rubbed.y*1.25-(run*0.72+ma.b*0.28),oil=smoothstep(0.0,0.16,seep),thick=smoothstep(0.0,0.42,seep+0.2*(mb.g-0.5));color.rgb*=mix(vec3(1.0),mix(vec3(0.52,0.45,0.37),vec3(0.085,0.075,0.065),thick),oil);materialRoughness=mix(materialRoughness,0.17,oil*0.85);metalness*=1.0-0.6*oil;}
  }
  if(bio>0.001){
   // One continuous world-space pattern over the corner. The finish's own texture, joints and highlights stay
   // readable at full strength: everything here multiplies, nothing replaces.
   float clump=growthNoise(worldPos*1.65+vec3(5.3,2.9,0.0));
   float leaf=growthNoise(worldPos*5.8+vec3(1.7,8.4,0.0));
   vec3 tuft=worldPos*26.0+vec3(9.2,4.1,0.0);
   vec4 pile=textureGrad(weatherMap[1],face*0.83,faceX*0.83,faceY*0.83);float ragged=textureGrad(weatherMap[0],face*0.47,faceX*0.47,faceY*0.47).b;
   float grit=0.5*growthNoise(tuft)+0.5*pile.b,fuzz=pile.b;
   float body=0.45*clump+0.35*leaf+0.20*grit+0.16*(ragged-0.5)+0.08*(fuzz-0.5);
   // Damp goes on ahead of the moss, and on a wall it runs.
   float runs=abs(Nw.z)<0.35?growthNoise(vec3(worldPos.xy*4.6,worldPos.z*0.55)+vec3(3.1,7.7,0.0)):0.5;
   float damp=bio*smoothstep(0.62-0.46*bio,1.02-0.40*bio,body+0.34*(runs-0.5)+0.12);
   // A thin film first, a cushion where it has had the time.
   float film=bio*smoothstep(0.66-0.30*bio,0.86-0.26*bio,body);
   float cushion=bio*smoothstep(0.78-0.27*bio,0.98-0.27*bio,body);
   // Cushions catch the light from above: the same grain a little higher up, taken away.
   vec3 lift=abs(Nw.z)<0.35?vec3(0.0,0.0,0.34):vec3(0.24,0.24,0.0);
   float relief=clamp(1.0+cushion*1.5*(grit-0.5*growthNoise(tuft+lift)-0.5*textureGrad(weatherMap[1],(face+vec2(0.008,0.012))*0.83,faceX*0.83,faceY*0.83).b)+cushion*0.55*(fuzz-0.5),0.55,1.5);
   vec3 thin=mix(vec3(0.74,0.76,0.50),vec3(0.62,0.72,0.47),leaf);
   vec3 thick=mix(vec3(0.42,0.45,0.23),vec3(0.31,0.41,0.20),smoothstep(0.35,0.65,clump+0.3*(fuzz-0.5)));
   color.rgb*=mix(vec3(1.0),vec3(0.60,0.60,0.52),damp*0.85);
   color.rgb*=mix(vec3(1.0),thin,film);
   color.rgb*=mix(vec3(1.0),thick,cushion)*mix(1.0,relief,min(1.0,cushion*1.4));
   materialRoughness=mix(materialRoughness,0.94,max(damp*0.45,film*0.75));
   smudge*=1.0-max(damp*0.35,film*0.68);
  }
  if(abs(Nw.z)<0.3&&wm.b>0.0){
   // Streaks: thin vertical runs, densest low on the wall, under the source.
   float along=dot(worldPos.xy,normalize(vec2(-Nw.y,Nw.x)));
   float run=smoothstep(0.45,0.8,detailNoise(vec2(along*9.0,worldPos.z*0.6)));
   wetness=wm.b*run*(1.0-smoothstep(0.2,3.0,worldPos.z-max(wm.a,worldPos.z-3.0)))*0.6;wetDebug=wetness;
  }
  color.rgb*=mix(1.0,0.6,wetness*0.85*(1.0-metalness));
  // The bed of a pool is as wet as it gets and for that very reason does not shine: there is no air on it.
  if(WaterPart==1&&wetness>0.0&&!dryAt(worldPos+Nw*0.06))for(int i=0;i<PoolCount;++i){vec4 box=WaterRow(i,0),top=WaterRow(i,1);
   if(worldPos.z<top.x-0.01&&worldPos.z>waterFoot(top)&&all(greaterThan(worldPos.xy,box.xy))&&all(lessThan(worldPos.xy,box.zw))){wetness*=smoothstep(0.05,0.0,top.x-worldPos.z);break;}}
 }
 // Water on a surface is a film over it (post.frag mirrors the room in it by its own Fresnel): the
 // material under it keeps its roughness for the room's light; the lamps' highlights sharpen on the film.
 float dryRoughness=materialRoughness;
 materialRoughness=mix(materialRoughness,0.03,wetness);
 vec3 detailNormal=vec3(0.0,0.0,1.0);float detailValue=0.5;
 if(detailAmount>0.001){
  vec2 dp=uv*atlasSize*2.5;const float e=0.3;float cellPixels=pixelsPerTexel*0.4;
  float h=detailField(dp,cellPixels),hx=detailField(dp+vec2(e,0.0),cellPixels),hy=detailField(dp+vec2(0.0,e),cellPixels);
  detailValue=h;color.rgb*=1.0+(h-0.5)*0.22*detailAmount;
  // Rolled metal has no grain to it. With it, a duct at arm's length was a plastered corridor.
  float grain=0.7*(1.0-0.92*metalness);
  detailNormal=normalize(vec3(-(hx-h)/e*grain*detailAmount,-(hy-h)/e*grain*detailAmount,1.0));
 }

 float vertexLight=lighting.y;
 float specularLight=0.0;
 float waterFresnel=0.0;
 vec3 sunLight=vec3(0.0); // coloured direct sun on static geometry
 float directLight=-1.0,ambientLight=0.0; // for the post pass (AO on indirect only)
 float poolNet=1.0; // the net of light on the bed of a pool and up the wall beside it
 vec3 lampOut=vec3(0.0),lampSpecularOut=vec3(0.0); // coloured lamp light on static geometry
 vec3 bounceOut=vec3(0.0); // lamp light returned by the room (indirect, under AO)
 vec3 sunDebug=vec3(0.0);
 vec3 n=vec3(0.0,0.0,1.0);float normalLength=1.0;vec3 baseNormalDebug=vec3(0.0,0.0,1.0);
 // The shading normal (world), the lobe's alpha^2 after specular antialiasing, the lamps' and sun's
 // highlights, the room's light as the fallback environment, and F0: .04 a dielectric, the albedo
 // (brought to its measured reflectance when the texture loaded) a metal.
 vec3 shadeN=vec3(0.0,0.0,1.0);bool shadeReady=false;vec3 capturedLamps=vec3(0.0);float specAlpha2=1.0;vec3 specDirect=vec3(0.0),ambientEnv=vec3(0.0);
 vec3 F0=mix(vec3(0.04),color.rgb,metalness);

 if(normalMapped||light0.w+light1.w>0.0){
  vec4 filteredNormal=normalMapped?textureGrad(normalMap,sampleUV,uvDx,uvDy):vec4(0.0,0.0,1.0,1.0);
  normalLength=length(filteredNormal.xyz);
  n=normalLength>0.000001?filteredNormal.xyz/normalLength:vec3(0.0,0.0,1.0);baseNormalDebug=n;
  if(detailAmount>0.001)n=blendDetail(n,detailNormal);
  float response=0.22+light0.w*max(0,dot(n,light0.xyz))+light1.w*max(0,dot(n,light1.xyz));
  vertexLight*=clamp(response/lighting.z,0.35,1.8);

  float gloss=fract(surface.z);

  if(tangentFrameValid){
    vec3 normal=normalize(cross(tangent,bitangent));
    vec3 eyeDirection=normalize(view.eyeYaw.xyz-worldPos);
    vec3 viewTangent=normalize(vec3(dot(eyeDirection,tangent),dot(eyeDirection,bitangent),abs(dot(eyeDirection,normal))));
    float roughness=clamp(1.0-gloss,0.18,0.96);
    vec3 dnX=dFdx(n),dnY=dFdy(n);
    // RGB stores the unnormalized first moment at every mip. Hardware filters
    // those moments together, preserving both mean direction and unresolved
    // variance through bilinear, trilinear and anisotropic sampling.
    float concentration=clamp(normalLength,0.0,1.0);
    float normalVariance=(1.0-concentration)/max(concentration,0.05);
    roughness=sqrt(clamp(roughness*roughness+normalVariance+0.35*(dot(dnX,dnX)+dot(dnY,dnY)),0.0324,1.0));

    if(light0.w>0.0){
     specularLight+=light0.w*dielectricSpecular(n,viewTangent,light0.xyz,roughness);
    }

    if(light1.w>0.0){
     specularLight+=light1.w*dielectricSpecular(n,viewTangent,light1.xyz,roughness);
    }

    if(surface.z>1.5){
     float NdotV=clamp(viewTangent.z,0.0,1.0);
     waterFresnel=0.04+0.96*pow(1.0-NdotV,5.0);
    }
  }
 }

 // Static world surfaces: the CPU bakes ambient and contact occlusion per vertex;
 // lamps and the flashlight are lit here per pixel with shadow maps.
 if(lampGrid.flags.x!=0&&surface.w>0.5&&surface.w<1.5&&surface.z<0.5&&lighting.x<1.5){
  vec3 V=normalize(view.eyeYaw.xyz-worldPos);
  vec3 Ng=normalize(cross(dx,dy));if(dot(Ng,V)<0.0)Ng=-Ng;
  // A canopy is lit like a rounded mass, not like the flat card drawing it.
  if(impostorQuad){float c=cos(light1.y),s=sin(light1.y);Ng=normalize(vec3(impostorNormal.x*c+impostorNormal.y*s,-impostorNormal.x*s+impostorNormal.y*c,impostorNormal.z));}
  // Foliage meshes (the real side of an impostor pair): thin two-sided cards
  // light as a soft rounded mass, mostly up and a little toward the eye.
  else if(lodDistance>0.0)Ng=normalize(Ng*0.35+vec3(0.0,0.0,0.85)+V*0.3);
  vec3 N=Ng;
  if((normalMapped||detailAmount>0.001)&&tangentFrameValid){
   vec3 T=normalize(tangent-Ng*dot(Ng,tangent));
   vec3 B=bitangent-Ng*dot(Ng,bitangent);B=normalize(B-T*dot(T,B));
   N=normalize(T*n.x+B*n.y+Ng*max(n.z,0.05));
  }
  N=normalize(N+vec3(heave,0.0)+dent);
  specAlpha2=filteredAlpha2(materialRoughness,normalLength,N);
  vec3 lampLight=vec3(0.0),lampSpecularRGB=vec3(0.0),bounceLight=vec3(0.0),sunSpecular=vec3(0.0);capturedLamps=vec3(0.0);
  // The map's light probes carry the room's return when they cover this point (each lamp's flat
  // bounce below is the fallback while a streamed map's probes are still baking).
  vec4 probe=probeIrradiance(worldPos,N);bool probed=probe.w>=0.0;
  // Bounce (WorldLight::bounce): each lamp's room returns a share of its light
  // to every face in it, whichever way the face turns. The room is reached
  // through the open air in front of the face, lifted toward its ceiling on the
  // CPU (bounceAir); the lamp must see that point, so walls and decks stop it.
  // A pool near by (setWater): under it the lamps come through the surface, and a wall over it gets some of them back.
  int pool=-1;vec4 poolBox=vec4(0.0),poolTop=vec4(0.0);float sunk=0.0;
  if(WaterPart==1)for(int i=0;i<PoolCount&&pool<0;++i){poolBox=WaterRow(i,0);poolTop=WaterRow(i,1);
   if(all(greaterThan(worldPos.xy,poolBox.xy-0.8))&&all(lessThan(worldPos.xy,poolBox.zw+0.8))&&worldPos.z>waterFoot(poolTop)&&worldPos.z<poolTop.x+1.6)pool=i;}
  int dryIn=WaterPart==1&&(pool>=0||lampGrid.sun.w>0.0)?dryRoom(worldPos+Ng*0.06):-1;bool inDry=dryIn>=0;
  // The light of the sea itself: the day's, or if there is no day, whatever has got down there.
  if(inDry&&lampGrid.water[2].z>0.5){int sea=max(pool,0);
   lampLight+=seaLight(worldPos,N,Ng,dryIn,WaterRow(sea,2).rgb,WaterRow(sea,3).rgb,lampGrid.sun.w>0.0?0.5+0.5*min(dot(lampGrid.sunColor.rgb,vec3(0.2126,0.7152,0.0722))*lampGrid.sun.w,2.0):0.45);}
  if(inDry)pool=-1;
  if(WaterPart==1&&pool>=0){sunk=poolTop.x-worldPos.z;if(sunk>0.0&&(any(lessThan(worldPos.xy,poolBox.xy-0.05))||any(greaterThan(worldPos.xy,poolBox.zw+0.05))))pool=-1;}
  // One net for all the light there is. Doing it lamp by lamp is right, costs sixteen times as much, and sixteen nets over
  // each other are a grey smear. Taken on the slant, so it runs down a wall as well as over the floor.
  float wallNet=0.0;
  if(WaterPart==1&&pool>=0){if(sunk>0.0)poolNet=causticLight(worldPos.xy+vec2(0.45,0.6)*sunk,sunk,poolTop.z);
    // On an upright face the net is drawn out into long bright streaks, and at full strength it was wallpaper.
    if(sunk>0.0&&Ng.z<0.5)poolNet=mix(1.0,poolNet,0.55);
   if(sunk<=0.0&&Ng.z<0.5){vec2 off=worldPos.xy-Ng.xy*sunk-vec2(0.3,0.2)*sunk;wallNet=causticNet(off)*waveFocus(off,1.0);
    poolNet=1.0+0.2*min(poolTop.z,1.4)*(1.0-smoothstep(0.0,1.6,-sunk))*(wallNet-0.85);}}
  vec3 bouncePoint=worldPos+Ng*0.3;if(bounceAir>-1.0e8)bouncePoint.z=bounceAir-(inHollow?4096.0:0.0);
  ivec3 cell=ivec3(floor((worldPos-lampGrid.origin.xyz)/lampGrid.origin.w));
  if(lampGrid.size.w>0&&all(greaterThanEqual(cell,ivec3(0)))&&all(lessThan(cell,lampGrid.size.xyz))){
   int base=((cell.z*lampGrid.size.y+cell.y)*lampGrid.size.x+cell.x)*16;
   for(int k=0;k<16;++k){
    uint entry=lampGrid.cells[base+k];if(entry==0u)break;
    int index=int(entry)-1;vec4 lamp=lampGrid.lamps[index*2],params=lampGrid.lamps[index*2+1];
    vec3 toLamp=lamp.xyz-worldPos;float d2=dot(toLamp,toLamp),r2=lamp.w*lamp.w;
    if(d2>=r2||d2<0.0001)continue;
    // Same falloff as WorldLight::falloff and the CPU bake.
    float t=1.0-d2/r2,falloff=params.x*3.2*t*t/(1.0+d2*0.12);
    float bounce=params.x*0.2*t*t;
    // (Asked once, for the light and what the room gives back of it: they are thirty centimetres apart.)
    vec3 glass=vec3(1.0);
    // The probes hold the fixed lamps' return as it really falls (colour, corners, the far side of
    // a pillar), so they carry most of it; each lamp's flat share stays under them at a fifth, so a
    // big hall the bake sees little of still fills. A switchable lamp (code 16 and up) keeps its whole
    // share at this frame's power, so a breaker or a failing tube is never baked in.
    if(probed&&unpackHalf2x16(floatBitsToUint(params.w)).y<15.5)bounce*=0.2;
    if(bounce>0.002){
     vec3 q=bouncePoint-lamp.xyz;float texelQ=length(q)*2.0/float(textureSize(lampShadows,0).x);
     float seen=params.y>=0.0?lampVisible(int(params.y),q,lamp.w,texelQ*2.0/lamp.w):1.0;
     if(GlassPart==1&&(seen>0.0||dot(Ng,toLamp)>0.0))glass=throughGlass(index,worldPos,lamp.xyz,2,false);
     bounceLight+=lampTone(params)*bounce*seen*glass;
    }
    float distance=sqrt(d2);vec3 L=toLamp/distance;
    // In a probe capture the lamp itself glows on the surface it hangs from, at its real intensity: the
    // fittings of switchable lamps are drawn each frame, never in the static scene a probe captures,
    // so without this a floor would reflect a ceiling with no lamps in it.
    if(view.effects.z<=-1.0e5)capturedLamps+=lampTone(params)*params.x*LookB.w*(1.0-smoothstep(0.12,0.45,distance));
    float geometric=dot(Ng,L);if(geometric<=0.0)continue;
    falloff*=lampBeam(params,-L);
    float shadow=1.0;
    if(params.y>=0.0&&falloff>0.003){
     // Slope-scaled bias in shadow texels: a texel covers about 2d/256 m at
     // distance d, and a receiver at a grazing angle spans several texels of depth.
     float texelWorld=distance*2.0/float(textureSize(lampShadows,0).x);
     float slope=clamp(sqrt(max(1.0-geometric*geometric,0.0))/max(geometric,0.05),0.0,8.0);
     vec3 receiver=worldPos+Ng*texelWorld*(1.0+slope)+L*texelWorld*0.5;
     shadow=lampShadow(int(params.y),receiver-lamp.xyz,lamp.w,texelWorld*(1.0+0.5*slope)/lamp.w);
    }
    if(shadow<=0.0)continue;
    // Soft terminator: normal maps never cut a lit face to black.
    vec3 tone=lampTone(params)*glass;
    lampLight+=tone*falloff*shadow*(0.04+0.96*max(dot(N,L),0.0))*smoothstep(0.0,0.12,geometric);
    lampSpecularRGB+=tone*falloff*shadow*specularSphere(N,V,toLamp,0.3,specAlpha2,F0)*smoothstep(0.0,0.12,geometric);
   }
  }
  if(view.effects.x>0.5){
   vec3 forwardWorld=normalize(vec3(view.eyeYaw.w*view.basis.y,view.basis.x*view.basis.y,view.basis.z));
   vec3 toPoint=worldPos-view.eyeYaw.xyz;float d2=dot(toPoint,toPoint);
   if(d2>0.04&&d2<196.0){
    float d=sqrt(d2);vec3 L=-toPoint/d;float along=dot(toPoint,forwardWorld)/d;
    if(along>0.80){
     float cone=clamp((along-0.80)/0.16,0.0,1.0);cone=cone*cone*(3.0-2.0*cone);
     // Keep the near field intact. Reach zero at the 14 m light budget.
     float beam=cone*1.9/(1.0+d2*0.020)*(1.0-smoothstep(11.5,14.0,d));
     // Torch: a cool white LED.
     vec3 torch=lampColour(5600.0,0.0);
     lampLight+=torch*beam*(0.30+0.70*max(dot(N,L),0.0));
     lampSpecularRGB+=torch*beam*specularGGX(N,V,L,specAlpha2,F0);
    }
   }
  }
  // Transient lights (the player's muzzle flash, then NPC guns in darkness, sparks
  // and arcs, each in its own tone and reach), the vertex formula per pixel: a wall
  // or ceiling quad spanning the room still lights. Unshadowed, lifted 1.6x to
  // match the shoulder's low-end slope.
  // A reflection probe's capture (effects.z the capture's clock, GpuRenderer::CaptureClock) holds the
  // room, not this moment's flashes.
  for(int flash=0;flash<5&&view.effects.z>-1.0e5;++flash){
   float strength=flash==0?view.effects.y:lampGrid.flashes[flash-1].w;if(strength<=0.0)continue;
   vec3 forwardWorld=normalize(vec3(view.eyeYaw.w*view.basis.y,view.basis.x*view.basis.y,view.basis.z));
   vec3 muzzle=flash==0?view.eyeYaw.xyz+forwardWorld*0.42-vec3(0,0,0.10):lampGrid.flashes[flash-1].xyz;
   float reach=flash==0?12.0:lampGrid.flashTones[flash-1].w,r2=reach*reach;
   vec3 toPoint=worldPos-muzzle;float d2=dot(toPoint,toPoint);if(d2>=r2)continue;
   float d=max(sqrt(d2),0.001),edge=1.0-d2/r2;
   lampLight+=(flash==0?lampColour(3000.0,0.0):lampGrid.flashTones[flash-1].rgb)*strength*1.6*1.4*edge*edge*(0.35+0.65*abs(dot(Ng,toPoint))/d)/(1.0+d2*stereo.darkness.y);
  }
  float hemisphere=1.0;
  if(lampGrid.sun.w>0.0){
   vec3 L=lampGrid.sun.xyz;float geometric=dot(Ng,L);
   if(geometric>0.0){
    int cascade=surface.x<7.0?0:surface.x<22.0?1:2;float texelWorld=lampGrid.cascades[cascade*4].w;
    float slope=clamp(sqrt(max(1.0-geometric*geometric,0.0))/max(geometric,0.05),0.0,6.0);
    float visible=sunShadow(cascade,worldPos+Ng*texelWorld*(1.5+slope)+L*texelWorld,texelWorld*(1.0+0.5*slope));
    float terminator=smoothstep(0.0,0.1,geometric);
    // (A window on the sun. The one everybody thinks of.)
    vec3 stained=GlassPart==1&&lampGrid.glassHead.y!=0u&&visible>0.0?throughGlass(256,worldPos,worldPos+L*60.0,2,false):vec3(1.0);
    sunLight=lampGrid.sunColor.rgb*stained*lampGrid.sun.w*visible*(0.04+0.96*max(dot(N,L),0.0))*terminator;
    if(WaterPart==1)for(int i=0;i<PoolCount;++i){vec4 box=WaterRow(i,0),top=WaterRow(i,1);float under=top.x-worldPos.z;
     if(under>0.0&&worldPos.z>waterFoot(top)&&all(greaterThan(worldPos.xy,box.xy))&&all(lessThan(worldPos.xy,box.zw))){
      // (In a dry room it has come down through all that and then a window: the colour of the sea, and not much of it.)
      sunLight*=(inDry?0.55*mix(1.0,causticLight(worldPos.xy+L.xy*(under/max(L.z,0.3)),under,top.z),min(lampGrid.water[69+2*dryIn].z,1.0)):causticLight(worldPos.xy+L.xy*(under/max(L.z,0.3)),under,top.z))*exp(-WaterRow(i,2).rgb*max(under-3.0,0.0)*0.45);break;}}   // and a long way down there is not much of it left
    sunDebug=vec3(visible,max(dot(N,L),0.0),float(cascade)/3.0+0.2);
    sunSpecular+=lampGrid.sunColor.rgb*stained*lampGrid.sun.w*visible*specularGGX(N,V,L,specAlpha2,F0)*terminator;
   }
   // Sky ambient: the flat outdoor bake becomes a hemisphere term.
   hemisphere=0.62+0.38*max(N.z,0.0);
  }
  // Ambient keeps a little of the normal map's relief in unlit areas.
  float relief=mix(1.0,clamp(dot(N,Ng),0.0,1.0),0.6)*hemisphere;
  // Exposure-matched to the old bake (which clamped at 1.4): a soft shoulder
  // keeps hot spots under lamps without flattening the falloff into the room.
  // Soft shoulder at 2.4: maps authored for the old 1.4-clamped bake overlap
  // many lamps (Intake sums to ~10x ambient); unbounded, they flattened rooms
  // and drowned each lamp's shadows in its neighbours' light. Cores stay hot.
  lampOut=2.4*(1.0-exp(-lampLight*0.62/2.4));
  // Its own soft shoulder: a room of many lamps fills, it never floods.
  // A crystal stands in its own glow: the probes round it carry that glow, which must not light
  // the crystal itself flat; it takes only a little of it.
  if(probed){vec3 fill=probe.rgb*ProbeGain*FillScale*(crystal?0.12:inHollow?0.5:1.0);float fl=dot(fill,vec3(0.2126,0.7152,0.0722));bounceLight+=max(vec3(fl)+(fill-vec3(fl))*LookB.z,vec3(0.0));}
  bounceOut=ProbeCeiling*(1.0-exp(-bounceLight/ProbeCeiling))*relief;
  // Outdoors the sky's fill follows how much sky the probes saw (under a roof, in a ruin).
  vertexLight=lighting.y*relief*(probed&&lampGrid.sun.w>0.0?0.45+0.55*probe.a:1.0);
  // The lamps' highlights go through the same soft shoulder as their diffuse light (its slope here).
  float lampIn=dot(lampLight,vec3(0.2126,0.7152,0.0722)),shoulder=lampIn>1e-4?dot(lampOut,vec3(0.2126,0.7152,0.0722))/lampIn:0.62;
  specDirect=(lampSpecularRGB*shoulder+sunSpecular*0.96)*LookB.y;specularLight=0.0;
  shadeN=N;shadeReady=true;ambientEnv=vertexLight*vec3(0.78,0.88,1.12)+bounceOut;
  float lampLuma=dot(lampOut,vec3(0.2126,0.7152,0.0722));
  directLight=lampLuma+dot(sunLight,vec3(0.333));ambientLight=lighting.y*relief+dot(bounceOut,vec3(0.2126,0.7152,0.0722));
 }

 if(surface.z>0.5&&surface.z<1.5){
  vec3 additive=color.rgb*color.a*lighting.x*vec3(1,0.72,0.35);
  outColor=vec4(view.effects.w>0.5?toLinear(additive):additive,1);
  return;
 }

 // Image-based lighting (the split sum, Karis 2013): the room's reflection probe along R at the
 // lobe's mip, times the table's F0 * scale + bias; the multiple scattering a single lobe loses restored
 // (Turquin 2019) so a rough surface keeps its energy; occluded in pits and seams (Lagarde's specular
 // occlusion from the surface map's cavity) and below the surface's horizon. The diffuse takes what
 // the lobe does not reflect (1 - E); a metal has none.
 bool shadedOpaque=surface.z<0.5&&surface.w<1.5&&lighting.x<1.5&&!crystal;
 vec3 specIBL=vec3(0.0);float diffuseShare=1.0,iblRoughness=dryRoughness;
 // (A blended surface conserves what it lets through: white in the furnace.)
 float debugSpecular=0.0,debugFurnace=surface.z>1.5?1.0:0.0,debugReflectance=0.0;
 if(shadedOpaque){
  vec3 V=normalize(view.eyeYaw.xyz-worldPos);vec3 Ng=normalize(cross(dx,dy));if(dot(Ng,V)<0.0)Ng=-Ng;
  vec3 N=shadeN;
  if(!shadeReady){N=Ng;
   if(normalMapped&&tangentFrameValid){vec3 T=normalize(tangent-Ng*dot(Ng,tangent));vec3 B=bitangent-Ng*dot(Ng,bitangent);B=normalize(B-T*dot(T,B));N=normalize(T*n.x+B*n.y+Ng*max(n.z,0.05));}
   specAlpha2=filteredAlpha2(materialRoughness,normalLength,N);ambientEnv=vec3(vertexLight);}
  // The room's light takes the dry finish (the water film's mirror is post.frag's), with the same
  // antialiasing width added.
  float a2=clamp(specAlpha2-pow(materialRoughness,4.0)+pow(dryRoughness,4.0),1e-6,1.0);iblRoughness=sqrt(sqrt(a2));
  float NoV=max(dot(N,V),1e-3);vec2 AB=envBRDF(NoV,iblRoughness);
  float E1=max(AB.x+AB.y,0.01);vec3 comp=1.0+F0*(1.0/E1-1.0);
  vec3 R=reflect(-V,N);float horizon=clamp(1.0+dot(R,Ng),0.0,1.0);horizon*=horizon;
  vec3 weight=(F0*AB.x+AB.y)*comp*specularOcclusion(NoV,cavity,iblRoughness)*horizon*smudge;
  // What the lobe sees. A probe's capture never reads the atlas it is filling (no feedback, no order).
  vec3 env;
  // The room's reflection probe, parallax-corrected to its box, at the lobe's mip. Where no probe
  // covers a point the lobe sees the room's ambient times a room's mean albedo (LookA.z): the ambient
  // is light arriving, what a lobe sees is light leaving the room's surfaces.
  // (A probe's first capture reads none; its second, CaptureBounce, reads the first round.)
  {float sky=0.0;vec4 refl=(view.effects.z>-1.0e5||view.effects.z<-1.5e6)&&LookC.w>0.0?probeBlend(worldPos,Ng,R,probeLod(iblRoughness),sky):vec4(0.0);
   vec3 fill=ambientEnv*LookA.z;
   if(inHollow)refl=vec4(0.0);
   env=mix(fill,mix(refl.rgb,fill,sky),refl.a);}
  specIBL=env*weight*LookC.w;
  diffuseShare=(1.0-metalness)*(1.0-(0.04*AB.x+AB.y));
  // The lamps' lobes lose the same multiple scattering.
  specDirect*=comp*smudge;
  debugSpecular=dot(specDirect+specIBL,vec3(0.2126,0.7152,0.0722));
  // White furnace: a white material in a uniform white room, no lamps (metal F0 = 1).
  {vec3 Fw=mix(vec3(0.04),vec3(1.0),metalness);debugFurnace=dot((1.0-metalness)*(1.0-(0.04*AB.x+AB.y))+(Fw*AB.x+AB.y)*(1.0+Fw*(1.0/E1-1.0)),vec3(0.2126,0.7152,0.0722));}
  debugReflectance=metalness<0.1&&NoV>0.9?dot((F0*AB.x+AB.y)*comp,vec3(0.2126,0.7152,0.0722)):0.0;
 }

 // Dielectrics return approximately four percent through the specular lobe.
 // Diffuse atlases use sRGB images: hardware decodes each source texel before
 // bilinear/trilinear filtering. Decoding the already-filtered sample twice
 // would crush both midtones and minified material detail.
 // Per-pixel scenes: ambient is a cool dim fill, lamps carry their own colour.
 // Outdoors the fill takes the sky's colour (World::skyAmbientTone: moonlit blue, ember red, violet).
 vec3 ambientTone=lampGrid.flags.x!=0&&directLight>=0.0&&lampGrid.sun.w<=0.0?vec3(0.78,0.88,1.12):lampGrid.skyAmbient.w>0.0?lampGrid.skyAmbient.rgb:vec3(1.0);
 vec3 albedo=color.rgb*diffuseShare;
 vec3 result=albedo*lighting.x*(vertexLight*ambientTone+lampOut+bounceOut)*poolNet*0.96/(1+surface.x*0.018);
 result+=albedo*lighting.x*sunLight*0.96;

 if(surface.z<0.5&&surface.w<1.5&&directLight<0.0){
  float key=clamp((vertexLight-0.24)/0.75,0.0,1.0);
  result*=mix(vec3(0.82,0.88,0.97),vec3(1.04,0.98,0.90),key);
 }
 // Lit on the CPU (actors, the hands, a vertex-lit bake): its brightness already holds the probes'
 // fill; the share of it that came from them takes their colour (crystal cyan, an emergency red).
 if(directLight<0.0&&surface.z<0.5&&lighting.x<1.5&&!inHollow){
  vec3 facing=normalize(cross(dx,dy));if(dot(facing,view.eyeYaw.xyz-worldPos)<0.0)facing=-facing;
  vec4 fill=probeIrradiance(worldPos,facing);
  if(fill.w>=0.0){vec3 light=ProbeCeiling*(1.0-exp(-fill.rgb*ProbeGain*FillScale/ProbeCeiling));float luma=dot(light,vec3(0.2126,0.7152,0.0722));
   if(luma>1e-4)result*=mix(vec3(1.0),light/luma,clamp(luma/max(lighting.x*vertexLight,0.02),0.0,1.0));}
 }
 // Whoever walks through the coloured light wears it. Their brightness was settled on the CPU, one number a side, so all that
 // is worked out here is what share of the lamps reached this spot through glass, and what it did to them on the way.
 if(GlassPart==1&&directLight<0.0&&surface.z<0.5&&surface.w>1.5&&lampGrid.glassHead.x!=0u&&lampGrid.flags.x!=0&&!inHollow){
  ivec3 cell=ivec3(floor((worldPos-lampGrid.origin.xyz)/lampGrid.origin.w));vec3 worn=vec3(0.0),bare=vec3(0.02);
  if(lampGrid.size.w>0&&all(greaterThanEqual(cell,ivec3(0)))&&all(lessThan(cell,lampGrid.size.xyz))){
   int base=((cell.z*lampGrid.size.y+cell.y)*lampGrid.size.x+cell.x)*16;
   for(int k=0;k<8;++k){uint entry=lampGrid.cells[base+k];if(entry==0u)break;
    int index=int(entry)-1;vec4 lamp=lampGrid.lamps[index*2],params=lampGrid.lamps[index*2+1];vec3 d=lamp.xyz-worldPos;float d2=dot(d,d),r2=lamp.w*lamp.w;if(d2>=r2||d2<0.01)continue;
    float t=1.0-d2/r2,power=params.x*3.2*t*t/(1.0+d2*0.12)*lampBeam(params,-d*inversesqrt(d2));if(power<0.01)continue;
    // Its own body is in the map too: ask from a little way out.
    if(params.y>=0.0)power*=lampVisible(int(params.y),-d+normalize(d)*0.35,lamp.w,0.02);
    vec3 glass=power>0.0?throughGlass(index,worldPos,lamp.xyz,2,true):vec3(1.0);bare+=power;worn+=glass*power;}
  }
  if(lampGrid.glassHead.y!=0u&&lampGrid.sun.w>0.0){
   vec3 L=lampGrid.sun.xyz;float away=distance(worldPos,view.eyeYaw.xyz);int cascade=away<7.0?0:away<22.0?1:2;
   float power=lampGrid.sun.w*sunShadow(cascade,worldPos+L*0.35,lampGrid.cascades[cascade*4].w*2.0);
   if(power>0.01){bare+=power;worn+=throughGlass(256,worldPos,worldPos+L*60.0,2,false)*power;}}
  result*=(worn+vec3(0.02))/bare;
 }

 // The vertex-lit highlights (two baked lamp directions) carry a metal's F0 for the dielectric's .04.
 result+=vec3(specularLight*lighting.x)*mix(vec3(1.0),F0*25.0,metalness)+lampSpecularOut*lighting.x;
 result+=specDirect*lighting.x+specIBL*0.96/(1.0+surface.x*0.018)+capturedLamps;

 // A black translucent film is a shadow (a creature's or Claire's, cast on the floor from the faces
 // turned to the lamp) or soot: it only darkens what is under it. It is no pane, so it takes neither
 // the sky sheen nor the room's mirror. Since v1.4.2 it took both, and at the grazing angles a floor
 // is seen at the mirror's Fresnel made the film up to 85% an opaque reflection: the shadows went.
 bool film=surface.z>1.5&&!liquid&&max(color.r,max(color.g,color.b))<0.02;
 // The glass of a bottle somebody else is drawing the shine for (vesselLiquid): a mesh has flat sides, and a flat side
 // mirrors a whole ceiling lamp or none of it.
 bool tintOnly=light1.w<-1.5;
 if(surface.z>1.5&&!film&&!tintOnly){
  vec3 skySheen=toLinear(vec3(0.55,0.72,0.92));
  result+=skySheen*waterFresnel*0.22;
 }
 // Glass mirrors the room: its reflection probe, by Fresnel, makes a pane read even where nothing
 // lies behind it to see.
 float reflectAlpha=0.0;
 if(surface.z>1.5&&!liquid&&!film&&!tintOnly){vec3 Ng=normalize(cross(dx,dy)),V=normalize(view.eyeYaw.xyz-worldPos);if(dot(Ng,V)<0.0)Ng=-Ng;
  float sky;vec4 mirror=probeReflection(worldPos,reflect(-V,Ng),0.06,sky);
  if(mirror.a>0.0){float F=0.04+0.96*pow(1.0-max(dot(Ng,V),0.0),5.0);reflectAlpha=clamp(F*1.1+0.08,0.0,0.85)*mirror.a;result=mix(result,mirror.rgb,reflectAlpha);}
 }

 if(emissionScale>0.0){
  // Emission atlases and their mip chains already contain linear radiance.
  vec3 glow=textureGrad(emissionMap,sampleUV,uvDx,uvDy).rgb*1.6*emissionScale;
  if(crystal){
   // The light is inside the stone: strongest looking into a prism's core, falling off toward its
   // edges, where the cold rim and the room's reflection take over; the hottest cores go toward
   // white. A few facets catch the eye and glint as it moves.
   vec3 Ng=normalize(cross(dx,dy)),V=normalize(view.eyeYaw.xyz-worldPos);if(dot(Ng,V)<0.0)Ng=-Ng;
   float NoV=max(dot(Ng,V),0.0),l=dot(glow,vec3(0.2126,0.7152,0.0722));
   // And it is a stone, not a lamp with a cyan shade: look into it and there are clouds and old breaks at different depths,
   // each face passes on its own share, and the skin of it shows you the room.
   vec3 into=refract(-V,Ng,0.64);float cloud=0.0,flaw=0.0;
   for(int k=0;k<4;++k){vec3 q=worldPos+into*(0.03+0.07*float(k)+0.02*float(k*k));
    float a=detailNoise(q.xy*2.7+q.z*vec2(1.9,2.6))*0.6+detailNoise(q.yz*6.1+q.x*vec2(2.7,1.3))*0.4;cloud+=a*0.25;
    float crack=abs(detailNoise(q.xz*3.7+q.y*vec2(3.1,1.7)+float(k)*5.3)-0.5);flaw+=smoothstep(0.035,0.0,crack)*(1.0-0.2*float(k));}
   vec3 face=floor(Ng*9.0+0.5);float share=0.45+0.75*fract(sin(dot(face,vec3(12.9898,78.233,37.719)))*43758.5453);
   float core=NoV*NoV,inner=mix(0.08,1.15,smoothstep(0.34,0.66,cloud))*share;
   glow=(mix(vec3(l),glow,0.85)*mix(0.1,1.0,core)*inner+vec3(l*l*0.3)*core*core*inner+vec3(0.30,0.72,0.86)*l*flaw*0.22*NoV)*0.72*LookC.z;
   {float sky;vec4 room=probeReflection(worldPos,reflect(-V,Ng),0.10,sky);if(room.a>0.0)result+=room.rgb*room.a*(0.05+0.95*pow(1.0-NoV,5.0));}
   float rim=pow(1.0-NoV,3.0);result+=vec3(0.16,0.42,0.56)*rim*(0.12+0.5*l);
   vec2 cell=floor(sampleUV*vec2(textureSize(colorMap,0))/6.0);float glint=fract(sin(dot(cell,vec2(12.9898,78.233))+floor(dot(V,vec3(7.1,5.3,3.7))*3.0))*43758.5453);
   result+=vec3(0.75,0.95,1.0)*smoothstep(0.985,1.0,glint)*(0.4+l)*NoV;
  }
  // A probe sees a lamp's panel at its real intensity, many times the ceiling round it (the frame's
  // tone curve clips it to white anyway): its reflection in a satin floor stays a glowing streak after
  // the roughness mip (LookB.w; captures only).
  if(view.effects.z<=-1.0e5&&!crystal)glow*=LookB.w;
  // Straight at a lamp: its panel is painted barely brighter than a lit wall, so it never got hot enough to
  // bloom and every tube read as a white sticker. Nearly-white texels burn; a screen's green text does not.
  else if(!crystal)glow*=1.0+2.6*smoothstep(0.75,1.35,dot(glow,vec3(0.2126,0.7152,0.0722)));
  result+=glow;
 }

 // Fixture lighting is already visibility-tested in vertexLight and the two
 // tangent-space lights. A second unshadowed lamp loop leaked through walls
 // and incorrectly dotted tangent-space normals with world-space light vectors.

 if(surface.z<0.5&&surface.w<1.5&&view.atmosphere.w>0.0){
  float distance=length(worldPos-view.eyeYaw.xyz);
  float density=view.atmosphere.w;
  float heightDensity=exp(-max(worldPos.z*0.06,0.0));
  float nearWeight=smoothstep(0.75,7.0,distance);
  float extinction=(1.0-exp(-distance*density*mix(0.80,1.20,heightDensity)))*nearWeight;
  vec3 rayDir=(worldPos-view.eyeYaw.xyz)/max(distance,0.001);
  // Under a real sun the air scatters a little more toward and away from it;
  // indoors there is none, so the phase is even (the old curve's mean).
  float cosTheta=dot(rayDir,lampGrid.sun.xyz);
  float phase=lampGrid.sun.w>0.0?0.90+0.10*cosTheta*cosTheta:0.9333;
  result=mix(result,toLinear(view.atmosphere.rgb)*phase,min(extinction,0.35));
 }

 // Analytic shafts: only the fallback (VR, no post stage, or per-pixel lamps off).
 // Otherwise the shadow stage's shadow-mapped shafts carry them, never both.
 if(surface.z<0.5&&surface.w<1.5&&view.atmosphere.w>0.0&&materialDistance>=0.05&&(lampGrid.flags.x==0||lampGrid.scatter.w<0.5)){
  float scatter=0.0;vec3 tinted=vec3(0.0);
  vec3 direction=(worldPos-view.eyeYaw.xyz)/materialDistance;
  for(int light=0;light<4;++light){
   float s=shaftScattering(view.eyeYaw.xyz,direction,materialDistance,view.fogLights[light],stereo.fogIntensity[light]);
   scatter+=s;tinted+=stereo.fogTone[light].rgb*s;
  }
  // Keep shafts subordinate to surface lighting and architectural silhouettes.
  // A smooth shoulder preserves gradients instead of creating a flat plateau.
  // Each lamp hangs its own colour in the air, at the old warm glow's luminance (0.81).
  float shaped=0.025*(1.0-exp(-scatter/0.025));
  result+=tinted*(scatter>0.0?shaped/scatter:0.0)*0.81;
 }

 // Material views (post.frag shows them as they are): 13 roughness, metalness, cavity; 14 the specular
 // term alone; 15 the white furnace; 16 a dielectric's reflectance where it faces the eye.
 if(lampGrid.flags.y==13)result=shadedOpaque?vec3(iblRoughness,metalness,cavity):vec3(0.0);
 if(lampGrid.flags.y==14)result=vec3(debugSpecular*8.0); // (x8: the lab reads it in 8 bits)
 if(lampGrid.flags.y==15)result=vec3(debugFurnace*0.25); // (x.25: off the display curve's shoulder)
 if(lampGrid.flags.y==16)result=vec3(debugReflectance);
 // 17: the wetness as the floor and walls take it (red wet, blue puddle or streak).
 // 18: what the room's probe saw at this point (looking at it from the probe, sharp); 19 this pass's own
 // light here: their ratio says whether the captures hold the room as it is drawn.
 if(lampGrid.flags.y==18){int b=probeBest(worldPos);float sky;result=b>=0?probeSample(b,lampGrid.reflections[3*b].xyz,normalize(worldPos-lampGrid.reflections[3*b].xyz),0.0,sky).rgb:vec3(0.0);}
 if(lampGrid.flags.y==17)result=vec3(wetDebug,0.0,wetness>wetDebug*0.4+0.01?wetness:0.0)+color.rgb*0.15;
 if(lampGrid.flags.y==2&&detailAmount>0.001)result=vec3(detailValue*0.5);
 if(lampGrid.flags.y==3&&detailAmount>0.001)result=detailNormal*0.5+0.5;
 if(lampGrid.flags.y==8)result=sunDebug;
 if(lampGrid.flags.y==10)result=bounceOut*color.rgb*2.0;
 if(lampGrid.flags.y==11)result=crystal?vec3(1.0,0.0,0.0):metalness>0.0?vec3(0.0,0.0,metalness):vec3(1.0-materialRoughness);
 if(lampGrid.flags.y==9)result=vec3(ambientLight,max(directLight,0.0),directLight<0.0?0.5:0.0)*0.25;
 if(lampGrid.flags.y==7)result=vec3(clamp(pixelsPerTexel/64.0,0.0,1.0),fract(uv.y*atlasSize.y*2.5),fract(uv.x*atlasSize.x*2.5));
 if(lampGrid.flags.y==6)result=baseNormalDebug*0.5+0.5;
 if(lampGrid.flags.y==5)result=vec3(clamp(abs(uv.x)/64.0,0.0,1.0),clamp(abs(uv.y)/64.0,0.0,1.0),surface.w*0.25);
 if(lampGrid.flags.y==4)result=vec3(fract(uv.x*atlasSize.x),fract(uv.y*atlasSize.y*4.0),fract(worldPos.z*256.0));
 // The film is black: no lamp's highlight or probe light rides on a shadow either.
 if(film)result=vec3(0.0);
 float alpha=surface.z>1.5?mix(color.a,1.0,reflectAlpha):1;
 // HDR opaque surfaces store planar camera depth in alpha for the post pass;
 // blended pipelines keep the destination alpha, so water stays a blend factor.
 vec3 toPoint=worldPos-view.eyeYaw.xyz;float forward=toPoint.x*view.eyeYaw.w+toPoint.y*view.basis.x;
 float planarDepth=max(forward*view.basis.y+toPoint.z*view.basis.z,0.0);
 // The first-person viewmodel stores a large negative depth so post stages
 // skip it exactly. Large, so an MSAA edge pixel that resolves the hand with
 // the wall behind it stays negative; a small value averaged to a phantom
 // surface in mid-air that cast shadow and AO halos around the hands.
 if(surface.w>1.5&&surface.w<2.5)planarDepth=-1000.0;
 float directShare=directLight>=0.0?directLight/(directLight+ambientLight+1e-4):0.5;
 // Alpha 1 marks world pixels; the viewmodel writes 0 so MSAA edge pixels
 // (fractional after resolve) skip world-only post effects.
 bool viewModelPixel=surface.w>1.5&&surface.w<2.5;
 // g: a metal's metalness above .5 (0.5 + metal/2), else half the wetness (post.frag).
 // r: roughness in 32 steps (the high five bits) and, in the low three, the axis the face looks along
 // (1-6: +x -x +y -y +z -z; 0 sloped; 7 none): post.frag reflects off that exact normal instead of
 // one rebuilt from half-float depth, which steps at a distance and cut floors' reflections into bands.
 float roughOut=(surface.z<0.5||liquid)&&surface.w<1.5?(liquid?0.04:shadedOpaque?iblRoughness:materialRoughness):1.0;
 float axisCode=7.0;
 if(roughOut<0.99){vec3 Nf=normalize(cross(dx,dy));if(dot(Nf,view.eyeYaw.xyz-worldPos)<0.0)Nf=-Nf;vec3 a=abs(Nf);
  axisCode=a.z>0.985?(Nf.z>0.0?5.0:6.0):a.x>0.985?(Nf.x>0.0?1.0:2.0):a.y>0.985?(Nf.y>0.0?3.0:4.0):0.0;}
 outMaterial=vec4((floor(clamp(roughOut,0.0,1.0)*31.0+0.5)*8.0+axisCode)/255.0,metalness>0.02?0.5+0.5*metalness:wetness*0.5,viewModelPixel?1.0:directShare,viewModelPixel?0.0:1.0);
 outColor=view.effects.w>0.5?vec4(max(result,vec3(0)),surface.z>1.5&&!liquid?alpha:planarDepth):vec4(toDisplay(filmic(result*0.95)),alpha);
}
