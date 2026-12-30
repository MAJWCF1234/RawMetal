// Coloured light through coloured glass (renderer/GlassLight.h fills the table behind lampGrid). The shadow map has
// already said the light gets here. This says what colour it is by the time it does.
// The members it needs, after lampGrid.cells: GLASS_TABLE.
#define GLASS_TABLE vec4 plants[32770];uvec4 glassHead;uint glassOf[260];uint glassList[2044];vec4 glassBox[514];vec4 glassCone[2044];vec4 glassPane[512];uint glassSheets[16384];
bool glassSlab(vec3 a,vec3 d,vec3 lo,vec3 hi,out float mid){
 vec3 one=1.0/(d+mix(vec3(-1.0e-6),vec3(1.0e-6),greaterThanEqual(d,vec3(0.0)))),u=(lo-a)*one,v=(hi-a)*one,near=min(u,v),far=max(u,v);
 float enter=max(max(near.x,near.y),max(near.z,0.0)),leave=min(min(far.x,far.y),min(far.z,1.0));mid=(enter+leave)*0.5;return enter<leave;}
