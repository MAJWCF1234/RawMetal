 // Six lifts that are not the same lift. Everything they share (stops, doors, who is aboard, the buttons) is Elevator.cpp's;
 // what is here is only how each one is built and how it gets up the building. Nothing below is allowed to be a square car
 // with a different paint job. We had five of those already.
 auto drawFineLift=[&](const Elevator& e){
  const float z=e.z,x1=e.x1,x2=e.x2,y1=e.y1,y2=e.y2,width=x2-x1,depth=y2-y1,mx=(x1+x2)*.5f,my=(y1+y2)*.5f,hx=width*.5f,hy=depth*.5f,H=e.tall;
  const float foot=e.stops.front(),last=e.stops.back(),ceiling=w.definition().ceiling,now=game.elapsed(),shut=1.f-std::clamp(e.doors,0.f,1.f);
  const bool live=!e.need||game.state(e.need),going=e.moving>.02f&&live;
  const auto used=e.usedSides();const int here=e.stopAt(z,.03f);const int front=used&1?0:used&2?1:used&4?2:3;
  const float reach=std::max({width,depth,last-foot+H})*1.2f+4.f;if(!sphereVisible({mx,my,(foot+last+H)*.5f},reach))return;
  // ---- Finishes nobody else in the building has ----
  static const Texture brass=enamel(0xffb59a5cu,.3f),verdigris=enamel(0xff4c7068u,.3f),wrought=enamel(0xff27282au,.3f),gunmetal=enamel(0xff3d3f3fu,.4f),bone=enamel(0xffb9a184u,.28f),caution=enamel(0xffd29a2au,.34f),oxide=enamel(0xff7e3322u,.26f);
  auto glowing=[](std::uint32_t body,std::uint32_t light){Texture t{1,1,{body}};t.emission={light};return t;};
  static const Texture paleGlow=glowing(0xffe6fbffu,0xffbdf0ffu),amberGlow=glowing(0xffffb040u,0xffe08a20u),warmGlow=glowing(0xffffe0a8u,0xffffc878u),greenGlow=glowing(0xff9dffb8u,0xff48d880u),deadGlow=glowing(0xff43423eu,0xff000000u),fleshGlow=glowing(0xffff9468u,0xffd0502cu);
  // A cut thread, wound once round the bar: light on the crest, black in the root.
  static const Texture thread=[](){constexpr int n=32;Texture t{n,n,std::vector<std::uint32_t>(size_t(n*n))};
   for(int y=0;y<n;++y)for(int x=0;x<n;++x){float p=float((x+y)%n)/n;const float ridge=p<.55f?std::sin(p/.55f*kPi):0.f,l=.12f+.62f*ridge*ridge+(p>.18f&&p<.26f?.18f:0.f);
    const auto c=[&](float k){return unsigned(std::clamp(l*k,0.f,1.f)*255);};t.pixels[size_t(y*n+x)]=0xff000000u|c(.98f)<<16|c(.95f)<<8|c(.88f);}
   t.glossStrength=.5f;return t;}();
  static const Texture slats=[](){constexpr int n=32;Texture t{4,n,std::vector<std::uint32_t>(size_t(4*n))};
   for(int y=0;y<n;++y)for(int x=0;x<4;++x){const float p=float(y)/n,l=p<.08f?.1f:.3f+.34f*std::sin((p-.08f)/.92f*kPi);const auto c=[&](float k){return unsigned(std::clamp(l*k,0.f,1.f)*255);};
    t.pixels[size_t(y*4+x)]=0xff000000u|c(.92f)<<16|c(.97f)<<8|c(1.f);}
   t.glossStrength=.35f;return t;}();
  // Skin you can nearly see through, with something dark branching in it.
  static const Texture membrane=[](){constexpr int n=64;Texture t{n,n,std::vector<std::uint32_t>(size_t(n*n))};
   for(int y=0;y<n;++y)for(int x=0;x<n;++x){const float u=float(x)/n*kTwoPi,v=float(y)/n*kTwoPi;
    const float vein=std::pow(1.f-std::fabs(std::sin(u*2+std::sin(v*2)*1.3f+std::sin(v*5+u)*.35f)),7.f),fine=std::pow(1.f-std::fabs(std::sin(v*5+std::cos(u*3)*1.1f)),9.f)*.5f;
    const float dark=std::clamp(vein+fine,0.f,1.f),blotch=.5f+.5f*std::sin(u+std::cos(v*2)*1.6f);const auto c=[](float k){return unsigned(std::clamp(k,0.f,1.f)*255);};
    t.pixels[size_t(y*n+x)]=c(.5f+.12f*blotch+.36f*dark)<<24|c(.30f+.1f*blotch-.24f*dark)<<16|c(.115f+.03f*blotch-.09f*dark)<<8|c(.085f+.02f*blotch-.06f*dark);}
   t.transparent=true;t.glossStrength=.7f;return t;}();
  // The same meat, with nothing showing through it.
  static const Texture flesh=[](){constexpr int n=32;Texture t{n,n,std::vector<std::uint32_t>(size_t(n*n))};
   for(int y=0;y<n;++y)for(int x=0;x<n;++x){const float u=float(x)/n*kTwoPi,v=float(y)/n*kTwoPi,l=.8f+.14f*std::sin(u+std::sin(v*2)*1.2f)+.1f*std::sin(v*3+std::cos(u*2));const auto c=[&](float k){return unsigned(std::clamp(l*k,0.f,1.f)*255);};
    t.pixels[size_t(y*n+x)]=0xff000000u|c(.34f)<<16|c(.13f)<<8|c(.1f);}
   t.glossStrength=.6f;return t;}();
  // ---- Building blocks ----
  auto len3=[](Point3 v){return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);};
  auto both=[&](Point3 a,Point3 b,Point3 c,Point3 d,const Texture& t,float light,Vec2 uv=Vec2{1,1}){quad(a,b,c,d,t,light,uv);quad(b,a,d,c,t,light,uv);};
  // A solid bar between two points, `s` and `t` its half thickness each way.
  auto beam=[&](Point3 p,Point3 q,Point3 s,Point3 t,const Texture& skin,float light=1.f){
   const Point3 d=q-p;const float l=len3(d);if(l<.004f)return;if(const Point3 n=cross3(d,s);n.x*t.x+n.y*t.y+n.z*t.z<0)t=t*-1.f;
   const float ws=len3(s)*2,wt=len3(t)*2;
   quad(p+s-t,p+s+t,q+s+t,q+s-t,skin,light,{wt,l});quad(p-s+t,p-s-t,q-s-t,q-s+t,skin,light,{wt,l});
   quad(p+t-s,q+t-s,q+t+s,p+t+s,skin,light,{l,ws});quad(p-t+s,q-t+s,q-t-s,p-t-s,skin,light,{l,ws});
   quad(q-s-t,q+s-t,q+s+t,q-s+t,skin,light,{ws,wt});quad(p+s-t,p-s-t,p-s+t,p+s+t,skin,light,{ws,wt});};
  auto bar=[&](Point3 p,Point3 q,float half,const Texture& skin,float light=1.f){const Point3 d=q-p;const float l=len3(d);if(l<.004f)return;
   Point3 s=cross3(d,std::fabs(d.z)>l*.9f?Point3{0,1,0}:Point3{0,0,1});s=s*(half/std::max(1e-5f,len3(s)));Point3 t=cross3(d,s);t=t*(half/std::max(1e-5f,len3(t)));beam(p,q,s,t,skin,light);};
  // Metres from the middle of a side, out from its line, up: every gate below is written once and used on all four.
  auto at=[&](int side,float along,float out,float h){const Vec2 o=e.outward(side),a{-o.y,o.x},m=e.landing(side,out);return Point3{m.x+a.x*along,m.y+a.y*along,h};};
  auto halfOf=[&](int side){return side&1?hy:hx;};
  auto slabOn=[&](int side,float a0,float a1,float o0,float o1,float b,float t,const Texture& skin,float light=1.f){const Point3 p=at(side,a0,o0,b),q=at(side,a1,o1,t);
   if(std::fabs(a1-a0)>.002f&&t>b+.002f)box({std::min(p.x,q.x),std::min(p.y,q.y),b},{std::max(p.x,q.x),std::max(p.y,q.y),t},skin,light);};
  // A wheel on a level axle, spokes and all, turned by what has gone over it.
  auto wheel=[&](Point3 c,Vec2 axle,float r,float turn,float thick,const Texture& skin){const Point3 ax{axle.x,axle.y,0},su{-axle.y,axle.x,0};constexpr int N=16;
   for(int i=0;i<N;++i){const float a=turn+i*kTwoPi/N,b=turn+(i+1)*kTwoPi/N;auto rim=[&](float k,float rr){return c+su*(std::cos(k)*rr)+Point3{0,0,std::sin(k)*rr};};
    for(float side:{-1.f,1.f}){const Point3 off=ax*(thick*.5f*side);if(side>0)quad(rim(a,r*.78f)+off,rim(a,r)+off,rim(b,r)+off,rim(b,r*.78f)+off,skin,1.f,{.2f,.2f});else quad(rim(a,r)+off,rim(a,r*.78f)+off,rim(b,r*.78f)+off,rim(b,r)+off,skin,1.f,{.2f,.2f});}
    both(rim(a,r)-ax*(thick*.5f),rim(b,r)-ax*(thick*.5f),rim(b,r)+ax*(thick*.5f),rim(a,r)+ax*(thick*.5f),skin,.9f,{.2f,thick});}
   for(int i=0;i<3;++i){const float a=turn+i*kPi/3;const Point3 d=su*(std::cos(a)*r*.8f)+Point3{0,0,std::sin(a)*r*.8f};bar(c-d,c+d,thick*.28f,skin);}
   cylinder(c-ax*(thick*1.1f),c+ax*(thick*1.1f),r*.16f,skin);};
  const int called=std::clamp(game.state(e.going),0,int(e.stops.size()))-1;
  // The stand beside each way in wears a light: here, coming, or not.
  for(size_t stop=0;stop<e.stops.size();++stop)for(int side=0;side<4;++side)if(e.open[stop]>>side&1){const Point3 p=at(side,-(halfOf(side)+.12f),.05f,e.stops[stop]+1.34f);
   const Texture& lampSkin=!live?deadGlow:here==int(stop)?greenGlow:called==int(stop)?amberGlow:deadGlow;box({p.x-.04f,p.y-.04f,p.z},{p.x+.04f,p.y+.04f,p.z+.05f},lampSkin,lampSkin.emission[0]?1.6f:1.f);}
  // One light a floor, in a column, at the right hand on the way out. No writing: it is a lift.
  auto controls=[&](float along,float out,const Texture& plate){const int n=int(e.stops.size());const float high=.1f+n*.075f;slabOn(front,along-.05f,along+.05f,out-.05f,out,z+1.05f,z+1.05f+high,plate);
   for(int i=0;i<n;++i){const Texture& skin=!live?deadGlow:here==i?greenGlow:called==i?amberGlow:deadGlow;slabOn(front,along-.018f,along+.018f,out-.062f,out-.05f,z+1.1f+i*.075f,z+1.14f+i*.075f,skin,skin.emission[0]?1.6f:1.f);}};
  auto standing=[&](size_t stop){return here==int(stop)?shut:1.f;};

  if(e.look==Elevator::Scissor){
   // ---- A deck on folding legs ----
   box({x1+.02f,y1+.02f,z-.14f},{x2-.02f,y2-.02f,z-.002f},gunmetal,.95f);
   quad({x1+.1f,y1+.1f,z+.006f},{x2-.1f,y1+.1f,z+.006f},{x2-.1f,y2-.1f,z+.006f},{x1+.1f,y2-.1f,z+.006f},m_pressureMetal,1.f,{width*.7f,depth*.7f});
   for(int side=0;side<4;++side){const float L=halfOf(side);slabOn(side,-L+.01f,L-.01f,-.1f,-.005f,z-.17f,z+.004f,caution);if(used>>side&1)slabOn(side,-L+.1f,L-.1f,-.1f,-.04f,z+.004f,z+.007f,m_hazard);}
   const bool longX=width>=depth;const float L=(longX?width:depth)*.5f-.14f,W=(longX?depth:width)*.5f-.2f,ground=foot-.17f,rise=z-.17f-ground;
   auto Q=[&](float along,float across,float h){return longX?Point3{mx+along,my+across,h}:Point3{mx+across,my+along,h};};
   if(rise>.05f){const float travel=std::max(.5f,last-foot);const int n=std::clamp(int(std::ceil(travel*1.1f/(L*2))),1,9);const float leg=L*2,step=rise/n,half=std::sqrt(std::max(.02f,leg*leg-step*step))*.5f;
    const Point3 thin=longX?Point3{0,.022f,0}:Point3{.022f,0,0};
    for(int i=0;i<n;++i){const float b=ground+step*i,t=b+step;
     for(float s:{-1.f,1.f}){const Point3 a0=Q(-half,s*W,b),a1=Q(half,s*W,t),b0=Q(half,s*(W-.055f),b),b1=Q(-half,s*(W-.055f),t);
      auto wide=[&](Point3 p,Point3 q){Point3 n3=cross3(q-p,thin);return n3*(.052f/std::max(1e-5f,len3(n3)));};
      beam(a0,a1,thin,wide(a0,a1),oxide);beam(b0,b1,thin,wide(b0,b1),oxide,.9f);
      const Point3 pin=(a0+a1)*.5f;cylinder(pin-thin*4.f,pin+thin*2.f,.045f,m_paleSteel);}
     for(float end:{-half,half}){cylinder(Q(end,-W,t),Q(end,W,t),.026f,gunmetal);if(!i)cylinder(Q(end,-W,b+.02f),Q(end,W,b+.02f),.03f,gunmetal);}
     // The rams stand in the first two folds, and push.
     if(i<2)for(float s:{-.3f,.3f}){const Point3 p=Q(-half*.82f,s*W,b+step*.1f),q=Q(half*.42f,s*W,b+step*.74f),mid=p+(q-p)*.55f;cylinder(p,mid,.05f,caution);cylinder(mid,q,.028f,m_paleSteel);}}
    box({x1+.05f,y1+.05f,ground-.02f},{x2-.05f,y2-.05f,ground+.03f},gunmetal,.8f);}
   for(int side=0;side<4;++side){const float S=halfOf(side)-.05f;
    for(float a:{-S,S})cylinder(at(side,a,-.05f,z),at(side,a,-.05f,z+1.06f),.026f,caution);
    if(!(used>>side&1)){for(float h:{.55f,1.05f})cylinder(at(side,-S,-.05f,z+h),at(side,S,-.05f,z+h),.024f,caution);slabOn(side,-S,S,-.06f,-.045f,z,z+.13f,caution);
     for(float a=-S+.5f;a<S-.2f;a+=.5f)cylinder(at(side,a,-.05f,z),at(side,a,-.05f,z+1.05f),.016f,caution);continue;}
    // The loading flap: a wall of plate on the way up, a ramp once it lands.
    const float open=here>=0&&(e.open[size_t(here)]>>side&1)?1.f-shut:0.f,angle=open*1.53f,len=.92f;const Point3 h0=at(side,0,-.02f,z+.02f),o{e.outward(side).x,e.outward(side).y,0};
    const Point3 dir=o*std::sin(angle)+Point3{0,0,std::cos(angle)},along=at(side,S-.05f,-.02f,z+.02f)-h0,thick=(o*std::cos(angle)-Point3{0,0,std::sin(angle)})*.014f;
    beam(h0,h0+dir*len,along,thick,m_pressureMetal);beam(h0+dir*(len-.09f),h0+dir*len,along,thick*1.5f,m_hazard);
    for(float s:{-.94f,0.f,.94f})beam(h0+along*s,h0+along*s+dir*len,along*.03f,thick*2.2f,caution);}
   {const Point3 p=at(front,-halfOf(front)+.05f,-.05f,z+1.06f);const bool lit=going&&std::fmod(now,.7f)<.35f;cylinder(p,p+Point3{0,0,.03f},.05f,gunmetal);box({p.x-.035f,p.y-.035f,p.z+.03f},{p.x+.035f,p.y+.035f,p.z+.12f},lit?amberGlow:deadGlow,lit?1.8f:1.f);}
   controls(halfOf(front)-.05f,-.08f,caution);
   // At each floor a barrier arm, which stands up when there is something to walk onto.
   if(e.gates)for(size_t stop=0;stop<e.stops.size();++stop)for(int side=0;side<4;++side)if(e.open[stop]>>side&1){const float S=halfOf(side),a=(1.f-standing(stop))*1.45f,b=e.stops[stop];
    const Point3 pivot=at(side,S+.1f,.1f,b+.96f),run=at(side,S+.1f-std::cos(a)*(S*2+.14f),.1f,b+.96f+std::sin(a)*(S*2+.14f));slabOn(side,S+.03f,S+.17f,.04f,.17f,b,b+1.05f,caution);
    for(int k=0;k<6;++k)bar(pivot+(run-pivot)*(k/6.f),pivot+(run-pivot)*((k+1)/6.f),.026f,k&1?m_paleSteel:m_redSteel);}
   return;
  }

  if(e.look==Elevator::Slab){
   // ---- Four tonnes of floor on four chains ----
   box({x1+.015f,y1+.015f,z-.3f},{x2-.015f,y2-.015f,z},m_concrete,1.f);
   for(int side=0;side<4;++side){const float S=halfOf(side);slabOn(side,-S+.015f,S-.015f,-.014f,-.004f,z-.16f,z-.02f,gunmetal,.9f);
    if(!(used>>side&1)){slabOn(side,-S+.015f,S-.015f,-.2f,-.015f,z,z+.92f,m_concrete);slabOn(side,-S+.015f,S-.015f,-.215f,-.005f,z+.92f,z+.965f,oxide);}
    else slabOn(side,-S+.03f,S-.03f,-.13f,-.02f,z,z+.012f,gunmetal);}
   const float top=std::min(ceiling-.04f,last+3.3f),lifted=z-foot;
   // The frame it all hangs from: two girders, a wheel over each corner, and the shaft that ties them together.
   for(float y:{y1+.17f,y2-.17f}){for(float s:{-.07f,.07f})box({x1-.25f,y+s-.012f,top-.26f},{x2+.25f,y+s+.012f,top},oxide,.95f);box({x1-.25f,y-.09f,top-.02f},{x2+.25f,y+.09f,top},oxide,.9f);
    for(float x:{x1-.2f,x2+.2f})if(top<ceiling-.06f)box({x-.05f,y-.05f,top},{x+.05f,y+.05f,ceiling},oxide,.8f);}
   for(float x:{x1+.17f,x2-.17f}){cylinder({x,y1+.05f,top-.3f},{x,y2-.05f,top-.3f},.035f,gunmetal);for(float y:{y1+.17f,y2-.17f})wheel({x,y,top-.3f},{0,1},.17f,lifted/.17f*(x<mx?1.f:-1.f),.07f,m_paleSteel);}
   // Links near the eye are links. Further off they are a rod, and nobody has ever counted.
   auto chain=[&](float x,float y,float from,float to){constexpr float Pitch=.115f;const float close=5.5f,lo=std::clamp(eye.z-close,from,to),hi=std::clamp(eye.z+close,from,to);const bool near2=std::hypot(eye.x-x,eye.y-y)<9.f;
    if(!near2){cylinder({x,y,from},{x,y,to},.024f,gunmetal);return;}
    if(lo>from)cylinder({x,y,from},{x,y,lo},.022f,gunmetal);if(hi<to)cylinder({x,y,hi},{x,y,to},.022f,gunmetal);
    for(int k=int(std::floor((lo-from)/Pitch));from+k*Pitch<hi;++k){const float b=from+k*Pitch,t=std::min(to,b+Pitch*1.28f);const float a=(k&1)?.034f:.011f,c=(k&1)?.011f:.034f;
     if(k&1){box({x-a,y-c,b},{x-a+.014f,y+c,t},gunmetal,1.f);box({x+a-.014f,y-c,b},{x+a,y+c,t},gunmetal,1.f);}else{box({x-a,y-c,b},{x+a,y-c+.014f,t},gunmetal,1.f);box({x-a,y+c-.014f,b},{x+a,y+c,t},gunmetal,1.f);}
     box({x-a,y-c,b},{x+a,y+c,b+.014f},gunmetal,1.f);}};
   for(float x:{x1+.17f,x2-.17f})for(float y:{y1+.17f,y2-.17f}){chain(x,y,z+.12f,top-.3f);box({x-.085f,y-.085f,z},{x+.085f,y+.085f,z+.025f},oxide,1.f);for(float s:{-.05f,.05f})box({x+s-.012f,y-.05f,z+.025f},{x+s+.012f,y+.05f,z+.15f},oxide,1.f);}
   // And the weight, coming down past you as you go up.
   if(e.weight>=0){const int side=e.weight;const float S=halfOf(side)*.8f,b=foot+.25f+std::max(0.f,(last-foot)-lifted),h=1.35f;slabOn(side,-S,S,.07f,.23f,b,b+h,m_concrete,.95f);
    for(float k:{.1f,.62f,1.2f})slabOn(side,-S-.012f,S+.012f,.058f,.242f,b+k,b+k+.05f,oxide);for(float a:{-S*.7f,S*.7f}){const Point3 p=at(side,a,.15f,0);chain(p.x,p.y,b+h,top-.12f);}
    for(float a:{-S-.05f,S+.05f}){const Point3 p=at(side,a,.15f,foot);cylinder(p,{p.x,p.y,top},.022f,gunmetal);}}
   // The driver's lever: it leans the way you are going.
   {const Point3 p=at(front,halfOf(front)-.32f,-.32f,z);box({p.x-.09f,p.y-.09f,z},{p.x+.09f,p.y+.09f,z+.86f},m_concrete,1.f);box({p.x-.1f,p.y-.1f,z+.86f},{p.x+.1f,p.y+.1f,z+.9f},oxide,1.f);
    const float lean=going?.55f*float(e.heading):0.f;const Vec2 o=e.outward(front);const Point3 tip=p+Point3{o.x*std::sin(lean)*.3f,o.y*std::sin(lean)*.3f,.9f+.3f*std::cos(lean)};cylinder({p.x,p.y,z+.88f},tip,.016f,m_paleSteel);box(tip-Point3{.035f,.035f,.03f},tip+Point3{.035f,.035f,.045f},m_redSteel,1.f);
    const Texture& skin=!live?deadGlow:going?amberGlow:greenGlow;box({p.x-.03f,p.y-.03f,z+.9f},{p.x+.03f,p.y+.03f,z+.915f},skin,skin.emission[0]?1.6f:1.f);}
   // Bollards: they come up out of the floor when there is no floor behind them.
   auto bollards=[&](int side,float out,float base,float up){const float S=halfOf(side);const int n=std::max(3,int(S*2/.5f)+1);if(up<.02f)return;
    for(int i=0;i<n;++i){const float a=-S+.16f+(S*2-.32f)*i/(n-1);const Point3 p=at(side,a,out,base-.02f);cylinder(p,p+Point3{0,0,1.02f*up},.052f,m_paleSteel);cylinder(p+Point3{0,0,1.02f*up-.16f},p+Point3{0,0,1.02f*up-.1f},.055f,live?amberGlow:deadGlow);}};
   if(e.gates){for(size_t stop=0;stop<e.stops.size();++stop)for(int side=0;side<4;++side)if(e.open[stop]>>side&1)bollards(side,.1f,e.stops[stop],standing(stop));
    for(int side=0;side<4;++side)if(used>>side&1)bollards(side,-.09f,z,here>=0&&(e.open[size_t(here)]>>side&1)?shut:1.f);}
   return;
  }

  if(e.look==Elevator::Birdcage){
   // ---- Wrought iron, brass, and a gate that folds up like a fan ----
   const float rx=hx-.05f,ry=hy-.05f,brow=e.gateHeight(),spring=std::max(brow+.02f,H-.42f),apex=H+.1f;constexpr int N=32;
   auto rim=[&](float a,float k,float h){return Point3{mx+std::cos(a)*rx*k,my+std::sin(a)*ry*k,z+h};};
   // A doorway is the arc of the circle in front of it: 45 degrees, the flat of the eight sides the walls really have.
   auto door=[&](float a){for(int side=0;side<4;++side)if(used>>side&1){const Vec2 o=e.outward(side);if(std::cos(a)*o.x+std::sin(a)*o.y>std::cos(kPi/8+.02f))return true;}return false;};
   for(int i=0;i<N;++i){const float a=i*kTwoPi/N,b=(i+1)*kTwoPi/N;const Point3 c{mx,my,z+.012f};
    tri({c,.5f,.5f},{rim(a,1,.012f),.5f+.5f*std::cos(a),.5f+.5f*std::sin(a)},{rim(b,1,.012f),.5f+.5f*std::cos(b),.5f+.5f*std::sin(b)},m_officeCarpet,1.f);
    quad(rim(a,1.02f,-.17f),rim(b,1.02f,-.17f),rim(b,1.02f,.03f),rim(a,1.02f,.03f),brass,1.f,{.3f,.2f});quad(rim(b,1.02f,-.17f),rim(a,1.02f,-.17f),{mx,my,z-.3f},{mx,my,z-.3f},wrought,.8f);
    quad(rim(a,.9f,.016f),rim(b,.9f,.016f),rim(b,1.f,.016f),rim(a,1.f,.016f),brass,1.f,{.3f,.1f});
    const bool gap=door(a+.001f)||door(b-.001f);
    for(float h:{.14f,1.f,brow,spring}){if(gap&&h<brow-.01f)continue;bar(rim(a,1,h),rim(b,1,h),h==1.f?.02f:.015f,h==1.f||h==spring?brass:wrought);}
    if(!gap||!door(a)){cylinder(rim(a,1,0),rim(a,1,spring),(i%4)?.0085f:.017f,(i%4)?wrought:brass);
     // Scrollwork between the two lower hoops: one S to a panel, which is about what a smith would have put up with.
     if(!gap&&(i&1)){Point3 was=rim(a,1,.16f);for(int k=1;k<=8;++k){const float t=k/8.f,s=std::sin(t*kTwoPi)*(b-a)*.8f;const Point3 p=rim(a+(b-a)*.5f*t*2+s-(b-a)*t,1,.16f+.82f*t);bar(was,p,.0065f,brass);was=p;}}}
    // The crown.
    if(i%2==0){Point3 was=rim(a,1,spring);for(int k=1;k<=5;++k){const float t=k/5.f*kPi*.5f;const Point3 p=rim(a,.06f+.94f*std::cos(t),spring+(apex-spring)*std::sin(t));bar(was,p,.0095f,(i%8)?wrought:brass);was=p;}}
    bar(rim(a,.72f,spring+(apex-spring)*.72f),rim(b,.72f,spring+(apex-spring)*.72f),.01f,wrought);
    bar(rim(a,1,brow),rim(b,1,spring),.0065f,wrought);bar(rim(b,1,brow),rim(a,1,spring),.0065f,wrought);}
   cylinder({mx,my,z+apex-.03f},{mx,my,z+apex+.16f},.055f,brass);cylinder({mx,my,z+apex-.34f},{mx,my,z+apex},.008f,brass);
   {const bool lit=live&&e.lamp;const float y=z+apex-.46f;cylinder({mx,my,y+.1f},{mx,my,y+.13f},.075f,brass);cylinder({mx,my,y-.01f},{mx,my,y+.1f},.045f,lit?warmGlow:deadGlow);for(int k=0;k<6;++k){const float a=k*kPi/3;bar({mx+std::cos(a)*.07f,my+std::sin(a)*.07f,y+.1f},{mx+std::cos(a)*.05f,my+std::sin(a)*.05f,y-.05f},.004f,brass);}}
   // What it hangs on, and the wheel that lets it down.
   const float top=std::min(ceiling-.02f,last+apex+.75f),axle=top-.34f;cylinder({mx+.02f,my,z+apex+.14f},{mx+.02f,my,axle},.013f,gunmetal);
   wheel({mx+.02f-.26f,my,axle},{0,1},.26f,-(z-foot)/.26f,.06f,brass);cylinder({mx-.5f,my,axle},{mx-.5f,my,std::max(foot+.2f,foot+1.f+(last-z))},.013f,gunmetal);
   for(float s:{-.1f,.1f})box({x1-.06f,my+s-.02f,axle-.05f},{x2+.06f,my+s+.02f,axle+.05f},wrought,1.f);
   // Four slender columns with rings on them, from the ground to the top, and an arch of iron over each landing.
   for(float x:{x1-.04f,x2+.04f})for(float y:{y1-.04f,y2+.04f}){cylinder({x,y,foot},{x,y,axle+.05f},.028f,wrought);for(float h=foot+.02f;h<axle;h+=1.4f){cylinder({x,y,h},{x,y,h+.06f},.045f,brass);}
    bar({x,y,axle-.02f},{x<mx?x1+.0f:x2-.0f,my,axle-.02f},.02f,wrought);}
   // The gate. Uprights share the opening evenly, shut or folded, and the lattice between them does the rest.
   auto fan=[&](int side,float out,float base,float closed){const float S=halfOf(side)-e.jamb(side),full=S*2-.03f,wide=full*(.16f+.84f*closed);constexpr int U=8;auto X=[&](int i){return -S+.015f+wide*float(i)/U;};
    for(int i=0;i<=U;++i)cylinder(at(side,X(i),out,base+.03f),at(side,X(i),out,base+brow-.05f),i==U?.016f:.0085f,i==U?brass:wrought);
    for(int i=0;i<U;++i)for(int k=0;k<4;++k){const float b=base+.06f+(brow-.14f)*k/4,t=base+.06f+(brow-.14f)*(k+1)/4;bar(at(side,X(i),out,b),at(side,X(i+1),out,t),.0065f,brass);bar(at(side,X(i+1),out,b),at(side,X(i),out,t),.0065f,brass);}
    slabOn(side,-S,S,out-.02f,out+.02f,base-.004f,base+.012f,brass);slabOn(side,-S,S,out-.02f,out+.02f,base+brow-.05f,base+brow-.02f,brass);
    const Point3 g=at(side,X(U)-.012f,out,base+1.f);cylinder(g,g+Point3{0,0,.16f},.02f,brass);};
   if(e.gates){for(size_t stop=0;stop<e.stops.size();++stop)for(int side=0;side<4;++side)if(e.open[stop]>>side&1){const float S=halfOf(side),J=S-e.jamb(side),b=e.stops[stop];fan(side,.07f,b,standing(stop));
      // Either side of the gate a fixed panel, and over it a sunburst.
      for(float s:{-1.f,1.f}){for(float a=J;a<S+.05f;a+=.11f)cylinder(at(side,a*s,.07f,b),at(side,a*s,.07f,b+brow+.02f),.0085f,wrought);for(float h:{.1f,1.f,brow})bar(at(side,J*s,.07f,b+h),at(side,(S+.05f)*s,.07f,b+h),.014f,h==1.f?brass:wrought);}
      Point3 was=at(side,-J,.07f,b+brow);for(int k=1;k<=10;++k){const float a=kPi*(1-k/10.f);const Point3 p=at(side,std::cos(a)*J,.07f,b+brow+std::sin(a)*.34f);bar(was,p,.014f,brass);bar(at(side,std::cos(a)*J*.16f,.07f,b+brow+std::sin(a)*.05f),p,.006f,wrought);was=p;}}
    for(int side=0;side<4;++side)if(used>>side&1)fan(side,-.05f,z,here>=0&&(e.open[size_t(here)]>>side&1)?shut:1.f);}
   controls(halfOf(front)-e.jamb(front)+.05f,-.1f,brass);
   return;
  }

  if(e.look==Elevator::Lantern){
   // ---- An eight-sided glass, lit from its floor ----
   const float rx=hx-.03f,ry=hy-.03f,kx=.4142f;const bool lit=live&&e.lamp;const Texture& ring=lit?paleGlow:deadGlow;const float shine=lit?1.7f:1.f;
   const std::array<Vec2,8> eight{{{1,-kx},{1,kx},{kx,1},{-kx,1},{-1,kx},{-1,-kx},{-kx,-1},{kx,-1}}};
   auto V=[&](int i,float k,float h){const Vec2 p=eight[size_t(i&7)];return Point3{mx+p.x*rx*k,my+p.y*ry*k,z+h};};
   // Which side each flat face is: the odd edges are the cut corners.
   auto sideOf=[](int i){return i==0?1:i==2?2:i==4?3:i==6?0:-1;};
   for(int i=0;i<8;++i){const Point3 up{mx,my,z+.012f},under{mx,my,z-.62f};
    tri({up,.5f,.5f},{V(i,1,.012f),.5f+.5f*eight[size_t(i)].x,.5f+.5f*eight[size_t(i)].y},{V(i+1,1,.012f),.5f+.5f*eight[size_t((i+1)&7)].x,.5f+.5f*eight[size_t((i+1)&7)].y},m_darkMetalTexture,1.f);
    quad(V(i,1,-.15f),V(i+1,1,-.15f),V(i+1,1,.02f),V(i,1,.02f),gunmetal,1.f,{.6f,.17f});
    quad(V(i,.82f,.02f),V(i+1,.82f,.02f),V(i+1,.9f,.02f),V(i,.9f,.02f),ring,shine);                    // light round the floor
    quad(V(i,.8f,H-.02f),V(i,.9f,H-.02f),V(i+1,.9f,H-.02f),V(i+1,.8f,H-.02f),ring,shine);             // and round the ceiling
    tri({{mx,my,z+H},.5f,.5f},{V(i+1,1,H),1,0},{V(i,1,H),0,0},m_paleSteel,1.f);tri({{mx,my,z+H+.2f},.5f,.5f},{V(i,1,H+.12f),0,0},{V(i+1,1,H+.12f),1,0},gunmetal,1.f);
    quad(V(i,1,H),V(i+1,1,H),V(i+1,1,H+.12f),V(i,1,H+.12f),gunmetal,1.f,{.6f,.12f});
    // Under the floor it tapers to a point, in three rings, the last of them lit.
    quad(V(i,.72f,-.34f),V(i+1,.72f,-.34f),V(i+1,1,-.15f),V(i,1,-.15f),m_paleSteel,.95f,{.5f,.3f});quad(V(i,.66f,-.38f),V(i+1,.66f,-.38f),V(i+1,.72f,-.34f),V(i,.72f,-.34f),ring,shine);
    quad(V(i,.3f,-.58f),V(i+1,.3f,-.58f),V(i+1,.66f,-.38f),V(i,.66f,-.38f),gunmetal,.9f,{.4f,.3f});tri({under,.5f,.5f},{V(i+1,.3f,-.58f),1,0},{V(i,.3f,-.58f),0,0},ring,shine);
    bar(V(i,.985f,0),V(i,.985f,H),.017f,m_paleSteel);
    const int side=sideOf(i);const bool doorway=side>=0&&(used>>side&1)&&e.gates;
    if(!doorway){both(V(i,.985f,.02f),V(i+1,.985f,.02f),V(i+1,.985f,H),V(i,.985f,H),m_glassTexture,1.f);if(side<0||!(used>>side&1))cylinder(V(i,.93f,.98f),V(i+1,.93f,.98f),.015f,m_paleSteel);}
    else{// Two panes, sliding away behind the glass either side.
     const float open=here>=0&&(e.open[size_t(here)]>>side&1)?1.f-shut:0.f;const Point3 a=V(i,.985f,.02f),b=V(i+1,.985f,.02f),mid=(a+b)*.5f,rise{0,0,H-.02f};const Point3 back=(Point3{mx,my,a.z}-mid)*.03f;
     for(int k=0;k<2;++k){const Point3 from=k?b:a,shift=(from-mid)*open+back*open,p=from+shift,q=mid+shift;if(k)both(q,p,p+rise,q+rise,m_glassTexture,1.f);else both(p,q,q+rise,p+rise,m_glassTexture,1.f);bar(q,q+rise,.011f,m_paleSteel);}}}
   // It runs on four rails, held by a collar at the knee and one at the shoulder. The rail wakes up as it goes by.
   for(float x:{x1+.05f,x2-.05f})for(float y:{y1+.05f,y2-.05f}){const float top=std::min(ceiling,last+H+.45f);cylinder({x,y,foot-.1f},{x,y,top},.03f,m_paleSteel);
    for(float h=foot+.3f;h<top;h+=.5f){const float d=std::fabs(h-(z+H*.5f));const bool awake=lit&&d<H*.75f+(going?1.4f:0.f);const float s=.034f;box({x-s,y-s,h},{x+s,y+s,h+.05f},awake?paleGlow:deadGlow,awake?1.7f:1.f);}
    for(float h:{.16f,H-.12f}){const Vec2 p{x<mx?-1.f:1.f,y<my?-1.f:1.f};const Point3 inner{mx+p.x*rx*.7071f,my+p.y*ry*.7071f,z+h};bar(inner,{x,y,z+h},.022f,gunmetal);cylinder({x,y,z+h-.07f},{x,y,z+h+.07f},.052f,gunmetal);}}
   if(e.gates)for(size_t stop=0;stop<e.stops.size();++stop)for(int side=0;side<4;++side)if(e.open[stop]>>side&1){const float S=halfOf(side),J=S-e.jamb(side),b=e.stops[stop],t=b+e.gateHeight(),open=1.f-standing(stop),o=.05f;
    for(float s:{-1.f,1.f}){both(at(side,J*s,o,b),at(side,S*s,o,b),at(side,S*s,o,t),at(side,J*s,o,t),m_glassTexture,1.f);bar(at(side,J*s,o,b),at(side,J*s,o,t+.06f),.02f,m_paleSteel);bar(at(side,S*s,o,b),at(side,S*s,o,t+.06f),.02f,m_paleSteel);
     const float a0=(J*open)*s,a1=(J+J*open*.98f)*s;const float edge=std::min(std::fabs(a1),S)*(s);both(at(side,a0,o+.025f,b+.01f),at(side,edge,o+.025f,b+.01f),at(side,edge,o+.025f,t),at(side,a0,o+.025f,t),m_glassTexture,1.f);bar(at(side,a0,o+.025f,b),at(side,a0,o+.025f,t),.011f,m_paleSteel);}
    slabOn(side,-S,S,.02f,.085f,t,t+.07f,m_paleSteel);slabOn(side,-J,J,.03f,.075f,t-.012f,t,here==int(stop)?ring:deadGlow,here==int(stop)?shine:1.f);}
   controls(halfOf(front)-e.jamb(front)+.02f,-.09f,gunmetal);
   return;
  }

  if(e.look==Elevator::Screw){
   // ---- Four threaded columns and a car that is the nut ----
   constexpr float Pitch=.16f,R=.058f;const float top=std::min(ceiling-.02f,last+H+.72f),turns=(z-foot)/Pitch;
   auto screw=[&](float x,float y){const float base=foot-.12f,length=top-base;for(int i=0;i<10;++i){const auto a=cylinderRing[size_t(i)],b=cylinderRing[size_t(i+1)];
     quad({x+a.x*R,y+a.y*R,base},{x+b.x*R,y+b.y*R,base},{x+b.x*R,y+b.y*R,top},{x+a.x*R,y+a.y*R,top},thread,1.f,{.1f,length/Pitch},{i*.1f+turns-std::floor(turns),0});}};
   for(float x:{x1+.1f,x2-.1f})for(float y:{y1+.1f,y2-.1f}){screw(x,y);
    // Bearing, foot and all.
    box({x-.13f,y-.13f,foot-.12f},{x+.13f,y+.13f,foot+.012f},gunmetal,1.f);box({x-.13f,y-.13f,top-.14f},{x+.13f,y+.13f,top},gunmetal,1.f);
    // The nut turns with nobody touching it: that is the car's side of the bargain.
    for(float h:{-.2f,H+.02f}){box({x-.12f,y-.12f,z+h},{x+.12f,y+.12f,z+h+.2f},caution,1.f);const float a=turns*kTwoPi;for(int k=0;k<6;++k){const float s=a+k*kPi/3,q=a+(k+1)*kPi/3;auto P=[&](float t,float up){return Point3{x+std::cos(t)*.088f,y+std::sin(t)*.088f,z+h+.2f+up};};
      quad(P(s,0),P(q,0),P(q,.06f),P(s,.06f),brass,1.f,{.1f,.06f});tri({{x,y,z+h+.26f},.5f,.5f},{P(s,.06f),0,0},{P(q,.06f),1,0},brass,1.f);}}}
   box({x1+.02f,y1+.02f,z-.16f},{x2-.02f,y2-.02f,z-.002f},gunmetal,.95f);quad({x1+.04f,y1+.04f,z+.01f},{x2-.04f,y1+.04f,z+.01f},{x2-.04f,y2-.04f,z+.01f},{x1+.04f,y2-.04f,z+.01f},m_floor,1.f,{width*.6f,depth*.6f});
   // Overhead: a motor in the middle, a chain to every column.
   box({x1+.02f,y1+.02f,z+H},{x2-.02f,y2-.02f,z+H+.05f},m_pressureMetal,.85f);const Point3 m{mx,my,z+H+.05f};box({mx-.3f,my-.2f,m.z},{mx+.3f,my+.2f,m.z+.26f},caution,1.f);
   for(int k=0;k<5;++k)box({mx-.24f+k*.11f,my-.215f,m.z+.03f},{mx-.21f+k*.11f,my+.215f,m.z+.23f},gunmetal,1.f);cylinder({mx,my,m.z+.26f},{mx,my,m.z+.33f},.15f,brass);
   for(float x:{x1+.1f,x2-.1f})for(float y:{y1+.1f,y2-.1f}){const Vec2 d=normalized(Vec2{x-mx,y-my}),s{-d.y*.1f,d.x*.1f};const Point3 a{mx+s.x*1.3f,my+s.y*1.3f,m.z+.295f},b{x+s.x*.8f,y+s.y*.8f,z+H+.25f},shift{-2*s.x,-2*s.y,0};
    const int links=std::max(2,int(length(Vec2{b.x-a.x,b.y-a.y})/.09f));const float slip=turns*2-std::floor(turns*2);for(int run=0;run<2;++run)for(int i=0;i<links;++i){const float f=(i+(run?slip:1-slip))/links;if(f>1)continue;const Point3 p=a+(b-a)*f+shift*(run?.9f:0.f);box(p-Point3{.02f,.02f,.012f},p+Point3{.02f,.02f,.012f},gunmetal,1.f);}}
   {const float lx=std::min(.4f,hx*.5f);for(float s:{-1.f,1.f}){const float y=my+s*hy*.5f;box({mx-lx,y-.04f,z+H-.05f},{mx+lx,y+.04f,z+H},live&&e.lamp?warmGlow:deadGlow,live&&e.lamp?1.6f:1.f);}}
   // Waist-high plate, then two bars: you are meant to see the floors go by.
   const float brow=e.gateHeight();
   for(int side=0;side<4;++side)if(!(used>>side&1)){const float S=halfOf(side)-.2f;slabOn(side,-S,S,-.07f,-.04f,z,z+.86f,m_panelSteel);slabOn(side,-S,S,-.085f,-.03f,z+.86f,z+.92f,caution);for(float h:{1.3f,1.7f})cylinder(at(side,-S,-.055f,z+h),at(side,S,-.055f,z+h),.018f,m_paleSteel);
     slabOn(side,-S,S,-.08f,-.03f,z+H-.2f,z+H,caution);}
   auto shutter=[&](int side,float out,float base,float closed,bool frame){const float S=halfOf(side)-(frame?0.f:.21f),roll=.1f+.035f*(1-closed),head=base+brow+.02f;
    cylinder(at(side,-S,out,head+roll*.6f),at(side,S,out,head+roll*.6f),roll,gunmetal);for(float s:{-1.f,1.f})slabOn(side,S*s-.03f,S*s+.03f,out-.035f,out+.035f,base,head+roll*1.5f,caution);
    if(closed>.01f){const float b=base+brow*(1-closed)+.02f;const Point3 p=at(side,-S+.02f,out,b),q=at(side,S-.02f,out,b),up{0,0,head-b};both(p,q,q+up,p+up,slats,1.f,{1,(head-b)/.09f});slabOn(side,-S+.02f,S-.02f,out-.02f,out+.02f,b-.02f,b+.045f,m_hazard);}};
   if(e.gates){for(size_t stop=0;stop<e.stops.size();++stop)for(int side=0;side<4;++side)if(e.open[stop]>>side&1)shutter(side,.08f,e.stops[stop],standing(stop),true);
    for(int side=0;side<4;++side)if(used>>side&1)shutter(side,-.06f,z,here>=0&&(e.open[size_t(here)]>>side&1)?shut:1.f,false);}
   controls(halfOf(front)-.27f,-.12f,caution);
   return;
  }

  // ---- What was a lift. It still answers the button, which is the part nobody likes. ----
  {const float breath=std::sin(now*1.15f)*.5f+.5f,strain=going?std::sin(now*5.2f)*.5f+.5f:0.f;const float brow=e.gateHeight();
   auto wob=[&](float seed,float t){return std::sin(now*.7f+seed*2.1f+t*3.f)*.5f+std::sin(now*1.3f+seed*4.7f-t*2.f)*.3f;};
   // The old deck, buckled into quarters, on something soft.
   for(int i=0;i<4;++i){const float a=i&1?mx:x1+.03f,b=i&1?x2-.03f:mx,c=i&2?my:y1+.03f,d=i&2?y2-.03f:my;const float t[4]{.0f+(i==1)*.03f,(i==0)*.04f,(i==3)*.035f,(i==2)*.03f};
    quad({a+.01f,c+.01f,z+.004f+t[0]},{b-.01f,c+.01f,z+.004f+t[1]},{b-.01f,d-.01f,z+.004f+t[2]},{a+.01f,d-.01f,z+.004f+t[3]},m_ironTexture,1.f,{width*.4f,depth*.4f});}
   box({x1+.02f,y1+.02f,z-.12f},{x2-.02f,y2-.02f,z-.012f},m_ironTexture,.7f);
   facility(model::grow_slime_blob,mx,my,z-.52f-.03f*breath,width*(1.05f+.02f*breath),depth*(1.05f+.02f*breath),.5f+.04f*breath,.4f);
   auto limb=[&](auto&& path,int n,float r0,float r1,const Texture& skin,float bulge){Point3 was=path(0.f);for(int k=1;k<=n;++k){const float t=float(k)/n;const Point3 p=path(t);const float r=(r0+(r1-r0)*(t-.5f/n))*(1+bulge*(strain+.25f)*std::max(0.f,std::sin(t*7.f-now*(going?6.f:1.6f))));cylinder(was,p+(p-was)*.06f,r,skin);was=p;}};
   // Ribs: out of the floor, up the sides, and closed overhead. Not on the side you came in by.
   const float peak=H-.02f;
   for(int side=0;side<4;++side){const bool way=used>>side&1;const float S=halfOf(side);const int n=way?2:4;
    for(int i=0;i<n;++i){const float a=way?(i?S-.1f:-S+.1f):-S+.12f+(S*2-.24f)*i/(n-1),seed=float(side*5+i);
     auto rib=[&](float t){const float k=t*kPi*.5f,in=.07f+.03f*wob(seed,t)*t+(1-std::cos(k))*(side&1?hx:hy)*.86f,h=std::sin(std::min(kPi*.5f,k*1.12f))*peak;Point3 p=at(side,a*(1-.55f*t*t),-in,z+h);return p;};
     limb(rib,9,.062f,.022f,bone,.12f);
     if(!way&&i+1<n){const float a2=-S+.12f+(S*2-.24f)*(i+1)/(n-1);// the skin between them
      auto next=[&](float t){const float k=t*kPi*.5f,in=.07f+.03f*wob(seed+1,t)*t+(1-std::cos(k))*(side&1?hx:hy)*.86f,h=std::sin(std::min(kPi*.5f,k*1.12f))*peak;return at(side,a2*(1-.55f*t*t),-in,z+h);};
      for(int k=0;k<7;++k){const float t0=k/7.f,t1=(k+1)/7.f;both(rib(t0),next(t0),next(t1),rib(t1),membrane,1.f,{.6f,.35f});}}}}
   facility(model::grow_polyp_spire,mx,my,z+H-.04f,.62f+.04f*breath,.56f+.04f*breath,.5f+.05f*breath,now*.02f);
   // What pulls: five of them, each with its own grip on the ceiling, and a swallow running up it.
   const float top=std::min(ceiling+.05f,last+H+1.6f);
   for(int i=0;i<5;++i){const float a=i*kTwoPi/5+.5f;const Point3 lo{mx+std::cos(a)*hx*.38f,my+std::sin(a)*hy*.38f,z+H+.02f},hi{mx+std::cos(a+.5f)*hx*.75f,my+std::sin(a+.5f)*hy*.75f,top};const int n=std::clamp(int((hi.z-lo.z)/.28f),4,22);
    limb([&](float t){Point3 p=lo+(hi-lo)*t;const float slack=std::sin(t*kPi)*(going?.05f:.13f);p.x+=slack*wob(float(i),t);p.y+=slack*wob(float(i)+7.f,t);return p;},n,.075f,.05f,i&1?flesh:bone,.55f);
    facility(model::grow_slime_blob,hi.x,hi.y,top-.14f,.42f,.42f,.2f,a);}
   for(int i=0;i<6;++i){const float a=i*kPi/3+.2f,L=.5f+.28f*std::fabs(std::sin(i*2.3f));const Point3 lo{mx+std::cos(a)*hx*.6f,my+std::sin(a)*hy*.6f,z-.4f};if(z-foot<.3f&&foot<=0)break;limb([&](float t){return Point3{lo.x+wob(float(i)*1.7f,t)*.14f*t,lo.y+wob(float(i)*2.9f,t)*.14f*t,lo.z-L*t};},6,.038f,.006f,flesh,.3f);}
   {const bool lit=live&&e.lamp;for(int i=0;i<3;++i){const float a=i*kTwoPi/3+.9f;const Point3 p{mx+std::cos(a)*hx*.42f,my+std::sin(a)*hy*.42f,z+H-.42f-.05f*wob(float(i),0)};limb([&](float t){return Point3{p.x,p.y,z+H-.05f+(p.z-z-H+.05f)*t};},3,.014f,.01f,flesh,0);const float r=.05f+.012f*breath;cylinder(p-Point3{0,0,r*1.2f},p+Point3{0,0,r*.6f},r,lit?fleshGlow:deadGlow);}}
   // The way in is a mouth, near enough. It opens from the middle, and it does not open all at once.
   auto mouth=[&](int side,float out,float base,float closed){const float S=halfOf(side)-.03f,h=brow;const Point3 c=at(side,0,out,base+h*.52f);constexpr int N=24;
    auto border=[&](int i){const float a=(i%N)*kTwoPi/N,cs=std::cos(a),sn=std::sin(a),k=1.f/std::max(std::fabs(cs),std::fabs(sn));return Point3{at(side,cs*k*S,out,0).x,at(side,cs*k*S,out,0).y,base+h*.52f+std::clamp(sn*k,-1.f,1.f)*h*(sn<0?.52f:.48f)};};
    auto inner=[&](int i){const Point3 b=border(i);const float jag=.5f+.5f*std::sin((i%N)*2.4f),k=std::clamp((1-closed)*1.15f-.15f*jag*closed,.0f,.93f)+(closed>.98f?0.f:.012f*wob(float(i%N),0));return c+(b-c)*std::max(0.f,k);};
const Vec2 o2=e.outward(side);const Point3 o{o2.x,o2.y,0};constexpr int Rings=4;
    auto fold=[&](int i,int r){const float k=float(r)/Rings;const Point3 b=border(i),p=inner(i);// Square at the wall, round by the first fold, and it twists as it closes.
     const float a=i*kTwoPi/N+k*.75f*closed,s=1-k;const Point3 flat=at(side,std::cos(a)*S*.96f*s,out,base+h*.52f+std::sin(a)*h*.47f*s),shut2=r?flat:b,wide=b+(p-b)*k;return wide+(shut2-wide)*(r?closed:0.f)+o*(std::sin(k*kPi)*(.07f+.012f*breath)+(((i%N)&1)?.034f:-.034f)*std::sin(k*kPi*.85f+.3f));};
    for(int i=0;i<N;++i){for(int r=0;r<Rings;++r)both(fold(i,r),fold(i+1,r),fold(i+1,r+1),fold(i,r+1),membrane,1.f,{.18f,.3f});if(!(i&1))for(int r=0;r<Rings;++r)bar(fold(i,r),fold(i,r+1),.013f-.002f*r,flesh);
     if(closed<.99f)bar(fold(i,Rings),fold(i+1,Rings),.016f+.01f*breath,flesh);const Point3 a=border(i),b=border(i+1);cylinder(a,a+(b-a)*1.06f,.05f+.016f*std::fabs(std::sin(i*1.9f))+.008f*breath,flesh);}};
   if(e.gates){for(size_t stop=0;stop<e.stops.size();++stop)for(int side=0;side<4;++side)if(e.open[stop]>>side&1){mouth(side,.06f,e.stops[stop],standing(stop));
      // It has started on the floor outside as well.
      const Point3 p=at(side,halfOf(side)+.16f,.02f,e.stops[stop]);facility(model::grow_fungal_tower,p.x,p.y,p.z-.05f,.34f,.3f,.8f,float(stop)*1.3f);}
    for(int side=0;side<4;++side)if(used>>side&1)mouth(side,-.07f,z,here>=0&&(e.open[size_t(here)]>>side&1)?shut:1.f);}
   controls(halfOf(front)-.14f,-.16f,m_ironTexture);
  }
 };
