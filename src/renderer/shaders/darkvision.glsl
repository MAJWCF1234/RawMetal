// What an eye makes of the dark, as opposed to what a camera makes of it. Shared by the composite (window, headset)
// and darkvision.frag (captures), or every screenshot lies.
//
// Works on the scene's own light, before the display curve. Anything lit comes back untouched, to the bit. The rest:
//  - rods, not cones: no colour, a touch of blue, low contrast, soft edges, never quite black (eigengrau)
//  - adapted, faint shapes come up everywhere but where you look. Not adapted, the view closes in and there is nothing
//  - the noise is the eye's own. It belongs to the retina, so it is laid by angle and by time, not by pixel or frame
// The detail is thrown away here, not hidden. Turn your monitor up; you get brighter mush.
//
// dark: x how much of this applies (scene dark enough x strength; 0 skips the lot, below 0 the shader meters for itself),
//       y adaptation 0..1, z shimmer, w seconds. eye: view angle = eye.xy + ndc*eye.zw (tangents), the same in both eyes.
// Needs `exposureImage` declared before it is included.
const vec3 DV_Y=vec3(0.2126,0.7152,0.0722);
// How dark the picture is as a whole, from its log average. DarkVision.h sceneDark() is the same sum.
float dvSceneDark(float average,vec2 gate){return 1.0-smoothstep(log(gate.x),log(gate.y),log(max(average,1e-5)));}
float dvHash(ivec2 v,int slot){uvec2 q=uvec2(v+65536);uint h=q.x*1664525u+q.y*1013904223u+uint(slot)*2654435761u;h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x2c1b3c6du;h^=h>>13;return float(h&0xffffffu)/8388608.0-1.0;}
float dvValue(vec2 p,int slot){
 // Each slot gets its own offset, or the lattice sits there like a screen door.
 p+=vec2(dvHash(ivec2(slot,7),3),dvHash(ivec2(slot,13),5))*41.0;
 vec2 c=floor(p),f=p-c;f=f*f*(3.0-2.0*f);ivec2 i=ivec2(c);
 return mix(mix(dvHash(i,slot),dvHash(i+ivec2(1,0),slot),f.x),mix(dvHash(i+ivec2(0,1),slot),dvHash(i+ivec2(1,1),slot),f.x),f.y);}
float dvNoise(vec2 angle,float seconds){
 // Fine grain that churns, over slower blotches that wander: snow alone is a television.
 const float Cell=0.0017;
 float t=seconds*17.0,k=floor(t),b=t-k,t2=seconds*5.0+0.37,k2=floor(t2),b2=t2-k2;
 vec2 p=angle/Cell;int s=int(mod(k,8192.0)),s2=int(mod(k2,8192.0))+9001;
 float fine=mix(dvValue(p,s),dvValue(p,s+1),b)/sqrt(b*b+(1.0-b)*(1.0-b));
 float slow=mix(dvValue(p*0.21,s2),dvValue(p*0.21,s2+1),b2)/sqrt(b2*b2+(1.0-b2)*(1.0-b2));
 return fine*1.35+slow*0.8;}
vec3 darkVision(sampler2D sceneTex,vec2 st,vec2 limit,vec2 ndc,vec3 scene,vec4 dark,vec4 eye,vec4 shape,vec4 gate,float ev,float average,bool headset){
 float amount=dark.x<0.0?-dark.x*dvSceneDark(average,gate.xy):dark.x;
 if(amount<=0.0)return scene;
 vec2 texel=1.0/vec2(textureSize(sceneTex,0));
 vec2 angle=eye.xy+ndc*eye.zw;float off=length(angle);
 // The fovea has no rods. In a headset the eye is free to look round, so the hole in the middle is only a hint.
 float fovea=exp(-off*off/(0.20*0.20))*(headset?0.35:1.0),adapted=dark.y;
 // Blur: a ring and a half of taps, weighed by how dark each is, so a lamp's edge does not smear into the black.
 float aspect=eye.w/max(eye.z,1e-4),radius=shape.x*(1.0+0.9*fovea);
 // Coloured light counts for more than its luminance: a red lamp is a lamp.
 #define DV_LIT(c) (max(dot(c,DV_Y),0.6*max(c.r,max(c.g,c.b)))/ev)
 float l=dot(scene,DV_Y)/ev,lit=DV_LIT(scene);
 float lo=log(gate.z),hi=log(gate.w);
 #define DV_DARK(v) (1.0-smoothstep(lo,hi,log(max(v,1e-5))))
 if(lit>=gate.w*4.0)return scene;
 float sum=min(l,gate.w),weight=1.0,about=log(max(lit,1e-5));
 for(int i=0;i<10;++i){float a=float(i)*2.3999632+0.7,r=radius*sqrt((float(i)+0.7)/10.0);
  vec3 c=textureLod(sceneTex,clamp(st+vec2(cos(a)*aspect,sin(a))*r,texel*0.5,limit-texel*0.5),0.0).rgb;float v=dot(c,DV_Y)/ev,m=DV_LIT(c),w=DV_DARK(m)+0.02;
  sum+=min(v,gate.w)*w;weight+=w;about+=log(max(m,1e-5));}
 // One bright grain in a black wall is not a lamp: a pixel goes by its neighbours unless it is truly lit.
 float mask=max(DV_DARK(lit),DV_DARK(exp(about/11.0))*(1.0-smoothstep(1.2,4.0,lit/gate.w)));if(mask<=0.0)return scene;
 float faint=sum/weight;
 // Rods squeeze everything they get into a narrow band, and saturate.
 float response=pow(faint,0.8)/(pow(faint,0.8)+pow(shape.y,0.8));
 // Adapted: dimmer where you look. Not adapted: dimmer everywhere, and worst at the edges.
 float reach=mix(0.10*exp(-off*off/(0.30*0.30)),1.0,adapted*adapted)*(1.0-0.48*fovea*adapted);
 float glow=shape.z+shape.w*response*reach;
 // Worst where there is least to see.
 float grain=dvNoise(angle,dark.w)*dark.z*mix(0.30,0.10,response*reach);
 glow*=exp(clamp(grain,-0.9,0.9));
 return mix(scene,glow*vec3(0.90,0.99,1.20),mask*amount);
}
