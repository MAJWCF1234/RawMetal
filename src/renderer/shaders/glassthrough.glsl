// After lampGrid (see glass.glsl). `who`: a lamp's index, or 256 for the sun. A lamp with no coloured glass near it leaves
// at the first line, which is nearly all of them.
// `most`: stop after so many panes. Two is a window seen through a window; nobody has complained about the third.
// `rough`: for dust in the air, which has no business showing a picture.
vec3 throughGlass(int who,vec3 a,vec3 b,int most,bool rough){
 uint run=lampGrid.glassOf[who];if(run==0u)return vec3(1.0);
 float mid;vec3 d=b-a;if(!glassSlab(a,d,lampGrid.glassBox[who*2].xyz,lampGrid.glassBox[who*2+1].xyz,mid))return vec3(1.0);
 vec3 light=vec3(1.0);int first=int(run>>8),count=int(run&255u);
 float reach=length(d);
 for(int i=0;i<count;++i){
  vec4 cone=lampGrid.glassCone[first+i];if(dot(d,cone.xyz)<cone.w*reach)continue;
  int p=int(lampGrid.glassList[first+i])*4;vec4 at=lampGrid.glassPane[p],size=lampGrid.glassPane[p+1],turn=lampGrid.glassPane[p+2];
  vec3 from=a-at.xyz;from.xy=vec2(from.x*turn.x+from.y*turn.y,from.y*turn.x-from.x*turn.y);vec3 way=vec3(d.x*turn.x+d.y*turn.y,d.y*turn.x-d.x*turn.y,d.z);
  if(!glassSlab(from,way,-size.xyz,size.xyz,mid))continue;
  vec4 tone=lampGrid.glassPane[p+3];
  if(tone.w>=0.0){
   // Its picture, thrown on the floor: 32 spots each way, blended, which is about as sharp as a lamp that size could manage.
   vec3 q=from+way*mid+size.xyz;vec2 st=(size.w<0.5?q.xz:size.w<1.5?q.yz:q.xy)*turn.zw*32.0-0.5,f=fract(st);ivec2 s=ivec2(floor(st));int sheet=int(tone.w)*1024;
   if(rough){s+=ivec2(greaterThan(f,vec2(0.5)));tone.rgb=unpackUnorm4x8(lampGrid.glassSheets[sheet+(s.y&31)*32+(s.x&31)]).bgr;}
   else{vec3 c00=unpackUnorm4x8(lampGrid.glassSheets[sheet+(s.y&31)*32+(s.x&31)]).bgr,c10=unpackUnorm4x8(lampGrid.glassSheets[sheet+(s.y&31)*32+((s.x+1)&31)]).bgr,
    c01=unpackUnorm4x8(lampGrid.glassSheets[sheet+((s.y+1)&31)*32+(s.x&31)]).bgr,c11=unpackUnorm4x8(lampGrid.glassSheets[sheet+((s.y+1)&31)*32+((s.x+1)&31)]).bgr;
   tone.rgb=mix(mix(c00,c10,f.x),mix(c01,c11,f.x),f.y);}
  }
  light*=mix(vec3(1.0),tone.rgb,at.w);if(--most<=0)break;
 }
 return light;
}
