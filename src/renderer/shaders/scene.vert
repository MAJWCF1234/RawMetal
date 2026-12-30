#version 450
#ifdef RAWMETAL_ACTOR_INSTANCES
layout(location=0) in vec4 corner0;
layout(location=1) in vec4 corner1;
layout(location=2) in vec4 corner2;
layout(location=3) in vec2 uv0;
layout(location=4) in vec2 uv1;
layout(location=5) in vec2 uv2;
layout(location=6) in vec4 settings;
layout(location=7) in float actorIndex;
// The face's own scalar on its side's brightness (GpuRenderer::ActorTriangle::light).
layout(location=8) in float faceLight;
#else
layout(location=0) in vec4 position;
layout(location=1) in vec2 uv;
layout(location=2) in vec4 lighting;
layout(location=3) in vec4 light0;
layout(location=4) in vec4 light1;
layout(location=5) in vec4 surface;
layout(location=6) in vec4 worldNormal;
#endif
// darkness: x ambient scale (0 in true darkness), y muzzle falloff,
// z horizontal projection scale, w near plane (from Projection).
// Transient lights (world xyz, strength; tone, reach) use the lamp storage buffer.
layout(set=1,binding=0) uniform StereoProjection {mat4 clip;vec4 enabled;vec4 fogIntensity;vec4 darkness;vec4 fogTone[4];} stereo;
struct ActorLighting {vec4 normalBrightness[6];vec4 light0[6];vec4 light1[6];vec4 surfaceNormal[6];vec4 originEye;};
layout(std430,set=1,binding=1) readonly buffer ActorLights {ActorLighting actor[];} actors;
// The whole lamp grid as scene.frag reads it, then the plant physbones after it (Foliage.h).
layout(std430,set=1,binding=2) readonly buffer LampGrid {vec4 origin;ivec4 size;ivec4 flags;vec4 eye;vec4 basis;vec4 sun;vec4 sunColor;vec4 cascades[12];vec4 flashes[4];vec4 flashTones[4];vec4 scatter;vec4 skyAmbient;vec4 viewFade;vec4 water[164];vec4 probeInfo;vec4 probeVolumes[16];vec4 reflections[144];uvec4 probeCells[288];vec4 lamps[512];uint cells[262144];vec4 plants[];} lampGrid;

layout(push_constant) uniform ViewState {
 vec4 eyeYaw;
 vec4 basis;
 vec4 effects;
 vec4 fogLights[4];
 vec4 atmosphere;
} view;

layout(location=0) out vec2 outUV;
layout(location=1) out vec4 outLighting;
layout(location=2) out vec4 outLight0;
layout(location=3) out vec4 outLight1;
layout(location=4) out vec4 outSurface;
// Static per-pixel geometry: the height of the open-air point that joins the
// face to its lamps' rooms (bounce, scene.frag); -1e9 where none was baked.
layout(location=5) out float outAir;
layout(location=6) out vec3 outWorldPos;
layout(location=7) out float outParallax;
// Painterly Horizon LOD impostors: fractional atlas column and row, packed
// grid size (columns*16+rows) and the far fade; zero for everything else.
layout(location=8) out vec4 outImpostor;
// Drawn twice from the same numbers (the depth pass, then the light): the second must land on the first to the last bit.
invariant gl_Position;


vec3 cameraVector(vec3 v){
 precise float forward=v.x*view.eyeYaw.w+v.y*view.basis.x;
 return vec3(-v.x*view.basis.x+v.y*view.eyeYaw.w,v.z*view.basis.y-forward*view.basis.z,forward*view.basis.y+v.z*view.basis.z);
}
vec3 stableUnit(vec3 v){
 float squared=dot(v,v);
 if(squared>1.e-30&&squared<1.e30)return v*(1.0/sqrt(squared));
 float scale=max(max(abs(v.x),abs(v.y)),abs(v.z));
 if(!(scale>0.0)||isinf(scale)||isnan(scale))return vec3(0);
 v/=scale;return v*(1.0/sqrt(dot(v,v)));
}

// A plant's vertex bent as its two-bone chain is (Foliage.h): weighted by its height over the root (or, on
// an impostor quad, by how high up the quad it is), the wind's lean and swing for every plant, the
// chain's own state for those near the eye, a flutter of the leaves, and dropped as it bends so the
// stem keeps its length.
vec3 bendPlant(vec3 p,int slot,float fixedWeight){
 vec4 wind=lampGrid.plants[0];vec4 bone=lampGrid.plants[2+2*slot];vec4 info=lampGrid.plants[3+2*slot];
 float h=max(info.y,0.05);bool hanging=info.w>0.5;
 // Coming up (the Builder's live painting): it unfolds out of its root, taller before it is wide, and does not sway yet.
 if(info.w<-0.5||info.w>1.5){float g=hanging?3.0-info.w:info.w+2.0;
  p.xy=bone.xy+(p.xy-bone.xy)*g*mix(0.35,1.0,clamp(g,0.0,1.0));p.z=info.x+(p.z-info.x)*g;return p;}
 // A hanging plant is rooted at its top: the weight grows down it.
 float w=fixedWeight>=0.0?fixedWeight:clamp((hanging?info.x-p.z:p.z-info.x)/h,0.0,1.0);float w2=w*w;
 float t=wind.z,ph=float(slot)*2.39996;
 float f=clamp(1.6/sqrt(h),0.35,2.8)*6.2831853;
 float strength=length(wind.xy);vec2 along=strength>1.0e-6?wind.xy/strength:vec2(1.0,0.0);
 // A gust runs across a field as a wave along the wind.
 float wave=dot(p.xy,along)*0.35;
 float swing=0.6+0.3*sin(t*f*0.5+ph-wave)+0.25*sin(t*f*1.13+ph*1.7-wave*1.3)*(0.5+wind.w);
 vec2 sway=wind.xy*(info.z*h)*swing;
 float flutter=sin(t*11.0+dot(p,vec3(7.1,5.3,3.7)))*0.24*strength*info.z*w;
 vec2 d=(sway+bone.xy)*w2+bone.zw*w2*w2+vec2(flutter,flutter*0.7);
 // Indoors there is no wind, but a creeper still drifts in the draft: a slow swing, a few centimetres at its tip.
 if(hanging)d+=vec2(sin(t*0.83+ph),sin(t*0.61+ph*1.7))*(0.025*h*w2*lampGrid.plants[1].x);
 // Bent out, a standing stem drops and a hanging one lifts, so each keeps its length.
 p.xy+=d;p.z+=(hanging?0.5:-0.5)*dot(d,d)/max(h*w,0.05);
 return p;
}

void main(){
#ifdef RAWMETAL_ACTOR_INSTANCES
 vec4 position=gl_VertexIndex==0?corner0:gl_VertexIndex==1?corner1:corner2;
 vec2 uv=gl_VertexIndex==0?uv0:gl_VertexIndex==1?uv1:uv2;
 // Preserve the CPU operation order and float precision. No packed positions,
 // reduced UVs or changed normals; only redundant derivatives move to Vulkan.
 precise vec3 center=(corner0.xyz+corner1.xyz+corner2.xyz)*(1.0/3.0);
 int actorSlot=int(actorIndex);
 vec3 bodyCenter=vec3(actors.actor[actorSlot].surfaceNormal[0].w,actors.actor[actorSlot].surfaceNormal[1].w,actors.actor[actorSlot].surfaceNormal[2].w);
 precise vec3 outward=center-bodyCenter;
 vec4 lighting=vec4(outward,settings.x);
 precise vec4 light0=vec4(corner1.xyz-corner0.xyz,uv1.x-uv0.x);
 precise vec4 light1=vec4(corner2.xyz-corner0.xyz,uv1.y-uv0.y);
 precise vec4 worldNormal=vec4(uv2-uv0,settings.yz);
 vec4 surface=vec4(0.0,0.0,settings.w,3.0+actorIndex);
#endif
 vec4 adjustedLighting=lighting;
 vec4 adjustedSurface=surface;
 vec3 worldPos=position.xyz;
 vec4 adjustedLight0=light0,adjustedLight1=light1;
 vec2 vertexUV=uv;vec4 impostorFrame=vec4(0.0);bool collapse=false;
 float air=-1.0e9;

 if(surface.w>=3.0){
  int index=int(surface.w)-3;
  precise vec3 n=cross(light0.xyz,light1.xyz);
  vec3 facing=lighting.xyz;
#ifdef RAWMETAL_ACTOR_INSTANCES
  // Filmmaker portrait preset. Gameplay keeps the original outward normals.
  if(actors.actor[index].surfaceNormal[4].w>0.5)
   facing=vec3(actors.actor[index].originEye.zw,view.eyeYaw.z)-center;
#endif
  if(dot(n,facing)<0.0)n=-n;
  int side=0;float alignment=-1.e30;
  for(int i=0;i<6;++i){float match=dot(n,actors.actor[index].normalBrightness[i].xyz);if(match>alignment){alignment=match;side=i;}}
  vec4 source0=actors.actor[index].light0[side],source1=actors.actor[index].light1[side];
  float sideBrightness=actors.actor[index].normalBrightness[side].w;
  // A model (not a body) blends the sides its face turns to, as ExteriorLighting.h does for the CPU.
  bool blended=actors.actor[index].surfaceNormal[3].w>0.5;
  if(blended){
   float total=0.0;float shares[6];
   for(int i=0;i<6;++i){float match=max(0.0,dot(n,actors.actor[index].normalBrightness[i].xyz));shares[i]=match*match;total+=shares[i];}
   bool flatFace=!(total>1.e-20)||isinf(total);
   sideBrightness=0.0;vec3 sum0=vec3(0),sum1=vec3(0);
   for(int i=0;i<6;++i){float share=flatFace?1.0/6.0:shares[i]/total;
    sideBrightness+=actors.actor[index].normalBrightness[i].w*share;
    vec4 a=actors.actor[index].light0[i],b=actors.actor[index].light1[i];sum0+=a.xyz*(a.w*share);sum1+=b.xyz*(b.w*share);}
   float l0=length(sum0),l1=length(sum1);
   source0=l0>1.e-8?vec4(sum0/l0,l0):vec4(0);source1=l1>1.e-8?vec4(sum1/l1,l1):vec4(0);
  }
#ifdef RAWMETAL_ACTOR_INSTANCES
  adjustedLighting=vec4(sideBrightness*faceLight,position.w,0.22,0.0);
#else
  adjustedLighting=vec4(sideBrightness,position.w,0.22,0.0);
#endif
  adjustedLight0=vec4(0);adjustedLight1=vec4(0);
  bool tangentActive=worldNormal.z>=0.0&&(source0.w!=0.0||source1.w!=0.0);
  if(tangentActive){
   vec4 span=vec4(light0.w,light1.w,worldNormal.xy);
   float uvScale=max(max(abs(span.x),abs(span.y)),max(abs(span.z),abs(span.w)));
   if(uvScale>0.0&&!isinf(uvScale)&&!isnan(uvScale)){
    span/=uvScale;
    float det=span.x*span.w-span.z*span.y;
    float areaScale=dot(span.xy,span.xy)*dot(span.zw,span.zw);
    if(areaScale>0.0&&det*det>areaScale*0.00000001){
     vec3 e1=cameraVector(light0.xyz),e2=cameraVector(light1.xyz);
     float handedness=det<0.0?-1.0:1.0;
     vec3 tangent=stableUnit((e1*span.w-e2*span.y)*handedness);
     vec3 rawBitangent=(e2*span.x-e1*span.z)*handedness;
     vec3 bitangent=stableUnit(rawBitangent-tangent*dot(tangent,rawBitangent));
     vec3 geometricNormal=cross(tangent,bitangent);
     float geometricSquared=dot(geometricNormal,geometricNormal);
     if(geometricSquared>1.e-30&&geometricSquared<1.e30){
      vec3 normal=blended?stableUnit(cameraVector(n)):stableUnit(actors.actor[index].surfaceNormal[side].xyz);
      adjustedLight0=vec4(dot(tangent,source0.xyz),dot(bitangent,source0.xyz),dot(normal,source0.xyz),source0.w);
      adjustedLight1=vec4(dot(tangent,source1.xyz),dot(bitangent,source1.xyz),dot(normal,source1.xyz),source1.w);
      adjustedLighting.z+=source0.w*max(0.0,adjustedLight0.z)+source1.w*max(0.0,adjustedLight1.z);
      adjustedLighting.w=worldNormal.z;
     }
    }
   }
  }
  vec4 originEye=actors.actor[index].originEye;
  precise vec3 p=cameraVector(position.xyz-vec3(originEye.zw,view.eyeYaw.z));
  worldPos=position.xyz+vec3(originEye.xy,0);
  gl_Position=vec4(p.x*stereo.darkness.z,-p.y*stereo.darkness.z*view.basis.w,p.z-stereo.darkness.w,p.z);
  adjustedSurface=vec4(p.z,lighting.w,surface.z,0.0);
 }else if(surface.w>0.5&&surface.w<1.5){
  vec3 vertexPos=position.xyz;
#ifndef RAWMETAL_ACTOR_INSTANCES
  // Vulkan 1.0 includes firstInstance in gl_InstanceIndex. Non-instanced
  // draws, shadow maps and reflection captures keep the original vertices.
  if(gl_InstanceIndex!=0){
   int axis=gl_InstanceIndex>>29;
   int stride=((gl_InstanceIndex>>8)&2097151)-1048576;
   vertexPos[axis]+=float(stride)*float(gl_InstanceIndex&255)/4096.0;
  }
#endif
  if(worldNormal.w<=-1000.0){
   // Impostor: one quad per instance, turned to face the eye; the atlas view
   // follows the eye direction in the model's own frame (yaw undone).
   float lod=-(worldNormal.w+1000.0);
   vec3 toEye=view.eyeYaw.xyz-position.xyz;float dist=length(toEye);vec3 d=toEye/max(dist,0.0001);
   vec3 right=vec3(-d.y,d.x,0.0);float rl=length(right);right=rl>0.0001?right/rl:vec3(1.0,0.0,0.0);
   vec3 up=cross(right,-d);
   vertexPos=position.xyz+(right*uv.x+up*uv.y)*light0.x;
   float c=cos(light0.y),s=sin(light0.y);vec3 m=vec3(c*d.x-s*d.y,s*d.x+c*d.y,d.z);
   float columns=light0.z,rows=light0.w;
   float azimuth=fract(atan(m.y,m.x)/6.2831853+1.0)*columns;
   float elevation=clamp((asin(clamp(m.z,-1.0,1.0))-0.0698)/0.4887,0.0,rows-1.0);
   impostorFrame=vec4(azimuth,elevation,columns*16.0+rows,light1.x);
   vertexUV=vec2(uv.x*0.5+0.5,0.5-uv.y*0.5);
   // The fragment stage reprojects the recorded views along this eye vector
   // (model frame, light weights zero so no lamp path reads them).
   adjustedLight0=vec4(m,0.0);adjustedLight1=vec4(light0.x,light0.y,0.0,0.0);adjustedLighting.w=0.0;
   collapse=dist<lod*0.8||(light1.x>0.0&&dist>light1.x*1.05);
  }else if(worldNormal.w<0.0){
   // The real mesh of an impostor model: gone well past its crossfade band.
   collapse=length(position.xyz-view.eyeYaw.xyz)>-worldNormal.w*1.6;
  }
  if(position.w>1.5)vertexPos=bendPlant(vertexPos,int(position.w-2.0+0.5),worldNormal.w<=-1000.0?uv.y*0.5+0.5:-1.0);
  worldPos=vertexPos;air=surface.x;
  vec3 delta=vertexPos-view.eyeYaw.xyz;
  float right=-delta.x*view.basis.x+delta.y*view.eyeYaw.w;
  float forward=delta.x*view.eyeYaw.w+delta.y*view.basis.x;
  float cameraY=delta.z*view.basis.y-forward*view.basis.z;
  float cameraZ=forward*view.basis.y+delta.z*view.basis.z;

  gl_Position=vec4(right*stereo.darkness.z,-cameraY*stereo.darkness.z*view.basis.w,cameraZ-stereo.darkness.w,cameraZ);
  adjustedSurface.x=cameraZ;

  vec3 n=normalize(worldNormal.xyz);
  vec3 eye=view.eyeYaw.xyz;
  // True darkness takes the baked ambient and its light floor away (with
  // per-pixel lamps that is all this term holds); torch and flashes add after.
  // Self-lit surfaces (light 1.5 and up: lamp lenses, screens) keep their glow.
  if(lampGrid.flags.x!=0&&lighting.x<1.5)adjustedLighting.y*=stereo.darkness.x;
  vec3 forwardWorld=normalize(vec3(view.eyeYaw.w*view.basis.y,view.basis.x*view.basis.y,view.basis.z));

  // With per-pixel lamps the fragment shader lights the flashlight cone.
  if(view.effects.x>0.5&&lampGrid.flags.x==0){
   vec3 toPoint=vertexPos-eye;
   float d2=dot(toPoint,toPoint);

   if(d2>0.04&&d2<196.0){
    float d=sqrt(d2);
    float along=dot(toPoint,forwardWorld)/d;

    if(along>0.80){
     float cone=clamp((along-0.80)/0.16,0.0,1.0);
     cone=cone*cone*(3.0-2.0*cone);

     float facing=0.30+0.70*abs(dot(n,toPoint)/(max(length(n),0.00001)*d));
     adjustedLighting.y+=cone*facing*1.9/(1.0+d2*0.020);
    }
   }
  }

  // The player's muzzle flash, then the transient lights (NPC guns, sparks, arcs); in darkness the falloff
  // eases so a shot lights the whole room for an instant. Opaque surfaces
  // with per-pixel lamps are lit in the fragment shader (a vertex misses big quads).
  if(lampGrid.flags.x==0||surface.z>=0.5||lighting.x>=1.5)for(int flash=0;flash<5&&view.effects.z>-1.0e5;++flash){
   float strength=flash==0?view.effects.y:lampGrid.flashes[flash-1].w;
   if(strength<=0.0)continue;
   vec3 muzzle=flash==0?eye+forwardWorld*0.42-vec3(0,0,0.10):lampGrid.flashes[flash-1].xyz;
   float reach=flash==0?12.0:lampGrid.flashTones[flash-1].w,r2=reach*reach;
   vec3 toPoint=vertexPos-muzzle;
   float d2=dot(toPoint,toPoint);

   if(d2<r2){
    float d=max(sqrt(d2),0.001);
    float facing=0.35+0.65*abs(dot(n,toPoint))/d;
    float edge=1.0-d2/r2;

    adjustedLighting.y+=strength*1.4*edge*edge*facing/(1.0+d2*stereo.darkness.y);
   }
  }
 }else{
  gl_Position=position;
  if(surface.x>2048.0){adjustedSurface.x=surface.x-4096.0;air=4096.0;}

  float right=position.x/stereo.darkness.z;
  float cameraY=-position.y/(stereo.darkness.z*view.basis.w);
  float forward=position.w*view.basis.y-cameraY*view.basis.z;

  worldPos=view.eyeYaw.xyz+vec3(
   -right*view.basis.x+forward*view.eyeYaw.w,
   right*view.eyeYaw.w+forward*view.basis.x,
   cameraY*view.basis.y+position.w*view.basis.z
  );
 }

 if(stereo.enabled.x>0.5)gl_Position=stereo.clip*vec4(worldPos,1.0);
 // Temporal AA: sub-pixel jitter of the whole frame; the TAA stage removes it.
 gl_Position.xy+=stereo.enabled.zw*gl_Position.w;
 if(collapse)gl_Position=vec4(0.0,0.0,-2.0,1.0);
 outImpostor=impostorFrame;
 outUV=vertexUV;
 outLighting=adjustedLighting;
 outLight0=adjustedLight0;
 outLight1=adjustedLight1;
 outSurface=adjustedSurface;
 outAir=air;
 // From the eye, not from the middle of the world. Three hundred metres out a float has nothing left for the difference
 // between two pixels, and a wall that cannot tell which way it faces goes to corduroy under any light that skims it.
 outWorldPos=worldPos-view.eyeYaw.xyz;
 outParallax=worldNormal.w;
}
