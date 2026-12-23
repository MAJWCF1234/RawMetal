#version 450
#extension GL_GOOGLE_include_directive : require
// Dark vision for frames that never see the composite: captures, map shots, the lab. The window does it in composite.frag.
layout(set=0,binding=0) uniform sampler2D sceneImage;
layout(set=0,binding=1) uniform sampler2D exposureImage;
#include "darkvision.glsl"
layout(push_constant) uniform Params {vec4 dark;vec4 eye;vec4 shape;vec4 gate;} p;
layout(location=0) in vec2 uv;
layout(location=0) out vec4 color;
void main(){
 vec4 scene=texture(sceneImage,uv);vec2 meter=texture(exposureImage,vec2(0.5)).rg;
 color=vec4(darkVision(sceneImage,uv,vec2(1.0),uv*2.0-1.0,scene.rgb,p.dark,p.eye,p.shape,p.gate,max(meter.r,1e-3),meter.g,false),scene.a);
}
