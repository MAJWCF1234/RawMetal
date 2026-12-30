 // What Machinery.h describes, as you see it. Included in the middle of the scene pass, after the lifts and for the same
 // reason. What never moves is baked; what does is lit where it has got to, every frame, like the lifts.
 if(!w.placements().empty()||!w.tracks().empty()||!w.chutes().empty()){
  static const Texture rubber=[](){constexpr int n=32;Texture t{4,n,std::vector<std::uint32_t>(size_t(4*n))};for(int y=0;y<n;++y)for(int x=0;x<4;++x){const float p=float(y)/n,l=p<.12f?.3f:p<.2f?.07f:.15f+.02f*std::sin(p*40);const unsigned c=unsigned(l*255);t.pixels[size_t(y*4+x)]=0xff000000u|c<<16|c<<8|unsigned(float(c)*.95f);}t.glossStrength=.25f;return t;}();
  static const Texture onLamp=[](){Texture t{1,1,{0xffb8e8a0u}};t.emission={0xff78c060u};return t;}(),workLamp=[](){Texture t{1,1,{0xffffc060u}};t.emission={0xffe09028u};return t;}(),offLamp=[](){Texture t{1,1,{0xff3c3a36u}};return t;}(),stopLamp=[](){Texture t{1,1,{0xffe05030u}};t.emission={0xffb02810u};return t;}(),
   niche=[](){Texture t{1,1,{0xffd8d2bcu}};t.emission={0xff6a6450u};return t;}();
  static const Texture green=enamel(0xff4d6358u,.3f),cream=enamel(0xffb9b49cu,.3f),darkGreen=enamel(0xff2f3c36u,.25f),olive=enamel(0xff5a5c40u,.2f),dark=enamel(0xff2b2d2eu,.2f),orange=enamel(0xffa8622cu,.28f);
  const auto len3=[](Point3 v){return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);};
  const auto on=[&](StateId when){return !when||game.state(when)>0;};
  // A square bar between two points.
  const auto strut=[&](Point3 p,Point3 q,float half,float tall,const Texture& skin,float light=1.f){const Point3 d=q-p;const float l=len3(d);if(l<.004f)return;Point3 s=cross3(d,std::fabs(d.z)>l*.9f?Point3{0,1,0}:Point3{0,0,1});s=s*(half/std::max(1e-5f,len3(s)));Point3 t=cross3(s,d);t=t*(tall/std::max(1e-5f,len3(t)));
   const float ws=half*2,wt=tall*2;quad(p+s-t,p+s+t,q+s+t,q+s-t,skin,light,{wt,l});quad(p-s+t,p-s-t,q-s-t,q-s+t,skin,light,{wt,l});quad(p+t-s,q+t-s,q+t+s,p+t+s,skin,light,{l,ws});quad(p-t+s,q-t+s,q-t-s,p-t-s,skin,light,{l,ws});quad(q-s-t,q+s-t,q+s+t,q-s+t,skin,light,{ws,wt});quad(p+s-t,p-s-t,p-s+t,p+s+t,skin,light,{ws,wt});};
  // A pipe with an inside as well as an outside.
  const auto pipe=[&](Point3 p,Point3 q,float r,const Texture& skin,bool inside,float light=1.f){const Point3 d=q-p;const float l=len3(d);if(l<.004f)return;Point3 u=cross3(d,std::fabs(d.z)>l*.9f?Point3{0,1,0}:Point3{0,0,1});u=u*(1/std::max(1e-5f,len3(u)));Point3 v=cross3(d,u);v=v*(1/std::max(1e-5f,len3(v)));constexpr int N=14;
   for(int i=0;i<N;++i){const float a=i*kTwoPi/N,b=(i+1)*kTwoPi/N;const Point3 A=u*(std::cos(a)*r)+v*(std::sin(a)*r),B=u*(std::cos(b)*r)+v*(std::sin(b)*r);quad(p+A,p+B,q+B,q+A,skin,light,{.3f,l});if(inside)quad(p+B,p+A,q+A,q+B,skin,light,{.3f,l});}};
  const auto lampBox=[&](Point3 c,float h,const Texture& skin){box({c.x-h,c.y-h,c.z-h},{c.x+h,c.y+h,c.z+h},skin,1.6f);};
  const auto still=[&]{
   // ---- Rails. Iron on oak, and the odd one with something to say for itself.
   const Texture& oak=m_crateTexture;
   for(const auto& t:w.tracks()){const Point3 d=t.b-t.a;const float l=std::max(.01f,t.length);const Point3 way=d*(1/l);const Vec2 flat=normalized(Vec2{d.x,d.y});const Point3 side{-flat.y,flat.x,0};
    for(float s:{-.38f,.38f})strut(t.a+side*s+Point3{0,0,.085f},t.b+side*s+Point3{0,0,.085f},.026f,.026f,m_ironTexture,1.1f);
    const int n=std::max(1,int(std::lround(l/.62f)));
    for(int i=0;i<n;++i){const Point3 c=t.a+way*(l*(float(i)+.5f)/float(n));strut(c-side*.58f+Point3{0,0,.03f},c+side*.58f+Point3{0,0,.03f},.075f,.03f,oak,.9f);}
    const bool live=on(t.when);using K=TrackPiece::Kind;
    if(t.kind==K::Powered){strut(t.a+way*.05f+Point3{0,0,.07f},t.b-way*.05f+Point3{0,0,.07f},.05f,.02f,m_yellowSteel);
     for(int i=0;i<n;++i){const Point3 c=t.a+way*(l*(float(i)+.5f)/float(n))+Point3{0,0,.098f};const float to=t.speed<0?-1.f:1.f;for(float s:{-1.f,1.f})strut(c+way*(.05f*to),c-way*(.07f*to)+side*(.12f*s),.016f,.008f,live?onLamp:offLamp,1.5f);}}
    if(t.kind==K::Brake)for(float s:{-.24f,.24f}){strut(t.a+way*.08f+side*s+Point3{0,0,.09f},t.b-way*.08f+side*s+Point3{0,0,.09f},.06f,.03f,m_hazard);const Point3 c=(t.a+t.b)*.5f+side*(s*2.3f)+Point3{0,0,.1f};box({c.x-.05f,c.y-.05f,c.z-.1f},{c.x+.05f,c.y+.05f,c.z+.03f},dark,1.f);lampBox(c+Point3{0,0,.05f},.026f,live?stopLamp:offLamp);}
    // Off the ground it stands on trestles.
    const int legs=int(l/2.2f)+1;for(int i=0;i<legs;++i){const Point3 c=t.a+way*(l*(float(i)+.5f)/float(legs));const float ground=w.supportBelow(std::clamp(c.x,.01f,23.98f),std::clamp(c.y,.01f,23.98f),c.z-.02f);if(c.z-ground<.35f||ground<-90)continue;
     for(float s:{-.42f,.42f})strut(Point3{c.x,c.y,ground}+side*(s*1.35f),c+side*s,.05f,.05f,m_ironTexture);strut(c-side*.5f-Point3{0,0,.03f},c+side*.5f-Point3{0,0,.03f},.05f,.05f,m_ironTexture);if(c.z-ground>1.4f)strut(Point3{c.x,c.y,ground+.2f}+side*.55f,c-side*.44f-Point3{0,0,.2f},.03f,.03f,m_ironTexture);}
    for(int e=0;e<2;++e)if(t.next[e]<0){const Point3 c=e?t.b:t.a,back=way*(e?1.f:-1.f);strut(c-side*.55f+back*.06f+Point3{0,0,.42f},c+side*.55f+back*.06f+Point3{0,0,.42f},.07f,.09f,m_hazard);for(float s:{-.42f,.42f})strut(c+side*s+back*.08f,c+side*s+back*.08f+Point3{0,0,.5f},.05f,.05f,m_ironTexture);}}
   // ---- Pipes
   for(const auto& c:w.chutes()){const Texture& skin=c.glass?m_glassTexture:m_paleSteel;const float r=c.radius;
    for(size_t i=1;i<c.path.size();++i){const Point3 a=c.path[i-1],b=c.path[i],d=b-a;const float l=len3(d);const Point3 way=d*(1/l);pipe(a,b,r,skin,true);
     const int bands=std::max(1,int(l/1.6f));for(int k=0;k<=bands;++k){const float at=l*float(k)/float(bands);const bool lip=(i==1&&k==0)||(i+1==c.path.size()&&k==bands);const Point3 m=a+way*at;pipe(m-way*(lip?.09f:.045f),m+way*(lip?.09f:.045f),r+.035f,lip?m_hazard:c.glass?orange:m_pressureMetal,true);}
     if(c.glass&&l>.6f){Point3 u=cross3(way,std::fabs(way.z)>.9f?Point3{0,1,0}:Point3{0,0,1});u=u*(1/std::max(1e-5f,len3(u)));for(float s:{-1.f,1.f})strut(a+u*(s*(r+.02f)),b+u*(s*(r+.02f)),.014f,.014f,m_pressureMetal);}}}
   for(const auto& p:w.placements()){if(p.moves())continue;turnedBy=&p.now;
    if(p.belt>=0){const auto& b=w.conveyors()[size_t(p.belt)];const float W=b.width*.5f,L=b.length*.5f,z=b.z;const Texture& skin=b.sorts()?orange:green;
     // Rails a hand lower than the belt, or nothing would ever get off it sideways.
     for(float s:{-1.f,1.f}){box({s>0?W:-W-.06f,-L,z-.2f},{s>0?W+.06f:-W,L,z+.004f},skin,1.f);box({s>0?W+.06f:-W-.075f,-L,z-.07f},{s>0?W+.075f:-W-.06f,L,z-.05f},m_paleSteel,1.f);}
     box({-W,-L+.06f,z-.17f},{W,L-.06f,z-.03f},dark,.8f);for(float y:{-L+.055f,L-.055f})cylinder({-W+.01f,y,z-.058f},{W-.01f,y,z-.058f},.052f,m_metal);
     const float ground=w.floorHeight(b.x,b.y);if(b.legs&&z-ground>.3f){for(float y:{-L+.12f,L-.12f}){for(float x:{-W-.02f,W+.02f}){box({x-.035f,y-.035f,ground},{x+.035f,y+.035f,z-.2f},skin,.9f);box({x-.07f,y-.07f,ground},{x+.07f,y+.07f,ground+.02f},m_metal,.9f);}if(z-ground>.5f)box({-W,y-.02f,ground+.2f},{W,y+.02f,ground+.25f},skin,.85f);}}
     // Its motor, slung under the far end.
     box({-.14f,L-.46f,z-.42f},{.14f,L-.16f,z-.2f},dark,1.f);cylinder({.14f,L-.31f,z-.31f},{.24f,L-.31f,z-.31f},.07f,m_metal);
     if(b.sorts()){const float t=b.turn>0?-1.f:1.f;   // the arch with the eye in it, and a lip on the side they leave by
      for(float s:{-1.f,1.f})box({s*(W+.09f)-.03f,-.3f,z-.1f},{s*(W+.09f)+.03f,-.22f,z+.72f},orange,1.f);box({-W-.12f,-.34f,z+.72f},{W+.12f,-.18f,z+.86f},orange,1.f);box({t*(W+.03f)-.05f,-.28f,z-.02f},{t*(W+.03f)+.05f,.34f,z+.006f},m_hazard,1.f);
      if(b.takesModel>=0){turnedBy=nullptr;const auto* s=model::propSize[b.takesModel];const float k=.26f/std::max({s[0],s[1],s[2],.01f});const Point3 at=p.now.out(Point3{0,-.26f,z+.9f});facility(b.takesModel,at.x,at.y,at.z,s[0]*k,s[1]*k,s[2]*k,b.yaw);turnedBy=&p.now;}}}
    if(p.machine>=0){const auto& m=w.itemMachines()[size_t(p.machine)];
     if(m.kind==ItemMachine::Kind::Dispenser){
      box({-.5f,-.4f,0},{.5f,.38f,.12f},dark,.9f);box({-.48f,-.4f,.12f},{.48f,.36f,.7f},green,1.f);box({-.5f,-.4f,.12f},{-.36f,.38f,2.f},cream,1.f);box({.36f,-.4f,.12f},{.5f,.38f,2.f},cream,1.f);box({-.36f,-.4f,.7f},{.36f,-.1f,2.f},dark,.8f);
      box({-.36f,-.1f,.62f},{.36f,.42f,.7f},m_paleSteel,1.f);quad({-.34f,-.098f,.72f},{.34f,-.098f,.72f},{.34f,-.098f,1.22f},{-.34f,-.098f,1.22f},rubber,.8f,{1,.5f});box({-.36f,-.1f,1.24f},{.36f,.38f,1.32f},green,1.f);box({-.36f,-.1f,1.9f},{.36f,.38f,2.f},green,1.f);box({-.36f,.36f,1.2f},{.36f,.385f,1.25f},m_hazard,1.f);
      box({-.34f,-.1f,1.32f},{.34f,-.08f,1.9f},niche,1.f);box({-.1f,.36f,2.f},{.1f,.24f,2.04f},dark,1.f);for(float x:{-.43f,.43f})for(float z:{.2f,.62f,1.3f,1.92f})box({x-.018f,.38f,z-.018f},{x+.018f,.39f,z+.018f},m_metal,1.1f);
      for(int i=0;i<5;++i)box({-.3f,.36f,.2f+i*.08f},{.3f,.37f,.235f+i*.08f},darkGreen,.8f);}
     else{
      box({-.47f,-.57f,0},{.47f,.57f,.16f},dark,.9f);box({-.45f,-.55f,.16f},{.45f,.5f,1.9f},green,1.f);box({-.47f,-.57f,1.9f},{.47f,.57f,2.1f},cream,1.f);for(float x:{-.4f,.32f})box({x,.5f,.16f},{x+.08f,.55f,1.9f},cream,1.f);box({-.32f,.5f,.16f},{.32f,.53f,.74f},darkGreen,1.f);box({-.32f,.5f,1.62f},{.32f,.55f,1.9f},cream,1.f);box({-.32f,.44f,.74f},{.32f,.5f,1.62f},dark,.8f);
      // The hopper, with a throat you would not put your arm down.
      for(float y:{-.45f,.39f})box({-1.25f,y,.72f},{-.45f,y+.06f,1.02f},orange,1.f);box({-1.25f,-.45f,.72f},{-1.19f,.45f,1.02f},orange,1.f);box({-1.23f,-.43f,.4f},{-.45f,.43f,.72f},green,1.f);for(float y:{-.38f,.3f})box({-1.18f,y,0},{-1.1f,y+.08f,.4f},green,.9f);quad({-1.19f,-.39f,.724f},{-.45f,-.39f,.724f},{-.45f,.39f,.724f},{-1.19f,.39f,.724f},rubber,.8f,{1,1});box({-1.27f,-.47f,1.f},{-1.17f,.47f,1.03f},m_hazard,1.f);
      box({.45f,-.45f,.5f},{1.2f,.75f,.6f},m_paleSteel,1.f);for(float x:{.45f,1.17f})box({x,-.45f,.6f},{x+.03f,.75f,.66f},green,1.f);for(float x:{.5f,1.05f})for(float y:{-.4f,.6f})box({x,y,0},{x+.1f,y+.1f,.5f},green,.9f);for(int i=0;i<9;++i)cylinder({.49f,-.38f+i*.13f,.605f},{1.16f,-.38f+i*.13f,.605f},.022f,m_metal);
      box({.45f,-.3f,.64f},{.47f,.4f,1.3f},rubber,.9f);box({-.3f,-.3f,2.1f},{.3f,.3f,2.16f},dark,1.f);cylinder({.46f,-.36f,1.62f},{.56f,-.36f,1.62f},.2f,m_metal);}}
    if(p.store>=0){const auto& s=w.storages()[size_t(p.store)];const Point3 o=s.outer();const float hx=o.x*.5f,hy=o.y*.5f,H=o.z,k=s.size;using K=Storage::Kind;const float f=s.boards()[0];
     if(s.kind==K::Chest){const float t=.05f*k,L=H-.1f*k;box({-hx,-hy,.02f},{hx,hy,f},olive,1.f);box({-hx,-hy,f},{-hx+t,hy,L},olive,1.f);box({hx-t,-hy,f},{hx,hy,L},olive,1.f);box({-hx,-hy,f},{hx,-hy+t,L},olive,1.f);box({-hx,hy-t,f},{hx,hy,L},olive,1.f);
      for(float x:{-hx,hx-.05f*k})for(float y:{-hy,hy-.05f*k})box({x-.006f,y-.006f,0},{x+.05f*k+.006f,y+.05f*k+.006f,L},m_ironTexture,1.f);box({-hx-.004f,-hy-.004f,L-.03f},{hx+.004f,-hy+.02f,L},m_ironTexture,1.f);for(float x:{-hx-.03f,hx+.012f})box({x,-.1f*k,L*.62f},{x+.018f,.1f*k,L*.62f+.03f},m_ironTexture,1.f);}
     turnedBy=nullptr;const auto piece=[&](int model,Point3 at,float turn,Point3 size){const Point3 q=p.now.out(at);facility(model,q.x,q.y,q.z,size.x,size.y,size.z,s.yaw+turn);};
     if(s.kind==K::Crate){piece(model::gib_packing_crate_floor,{0,0,0},0,{1.401f*k,1.4f*k,.12f*k});for(float e:{-1.f,1.f}){piece(e<0?model::gib_packing_crate_end_a:model::gib_packing_crate_end_b,{e*.616f*k,0,.09f*k},0,{.168f*k,1.064f*k,.72f*k});piece(e<0?model::gib_packing_crate_side_a:model::gib_packing_crate_side_b,{0,e*.616f*k,.09f*k},0,{1.401f*k,.168f*k,.72f*k});}}
     if(s.kind==K::Locker)piece(model::psx_locker,{0,0,0},-kPi*.5f,{.64f*k,.9f*k,2.297f*k});
     if(s.kind==K::Shelf)piece(model::store_shelf_metal,{0,0,0},0,{1.6f*k,.55f*k,1.8f*k});
     turnedBy=&p.now;}}
   turnedBy=nullptr;};
  // The bake: again when a lamp on a rail changes its mind.
  {std::uint64_t key=geometryKey;const auto mix=[&](std::uint64_t v){key=(key^v)*1099511628211ull;};const auto mixAt=[&](Point3 v){for(float a:{v.x,v.y,v.z})mix(std::bit_cast<std::uint32_t>(a));};
   for(const auto& t:w.tracks()){mixAt(t.a);mixAt(t.b);mix(std::uint64_t(t.kind)<<1|std::uint64_t(on(t.when)));}for(const auto& c:w.chutes())for(const auto& q:c.path)mixAt(q);
   for(const auto& p:w.placements())if(!p.moves()&&p.first<0){for(const auto& b:p.boxes){mixAt({b.x1,b.y1,b.bottom});mixAt({b.x2,b.y2,b.top});}for(float a:{p.now.c,p.now.s,p.now.x,p.now.y,p.now.z})mix(std::bit_cast<std::uint32_t>(a));mix(std::uint64_t(p.belt+1)|std::uint64_t(p.machine+1)<<16|std::uint64_t(p.store+1)<<32);}
   const bool bake=m_gpuFrame&&m_pixelLighting;const int before=shadowBudget;const bool was=movingGeometry;
   if(!bake){movingGeometry=true;still();}
   else if(m_gpu->beginStaticCache(52*Game::MaxChunks+level,key)){m_staticGeometryBuild=true;movingGeometry=false;shadowBudget=400000;still();m_gpu->endStaticCache();m_staticGeometryBuild=false;shadowBudget=before;}
   movingGeometry=was;}
  // ---- And what is going somewhere.
  if(!m_farChunk){const bool was=movingGeometry;movingGeometry=true;
   for(const auto& p:w.placements()){const Point3 mid{(p.x1+p.x2)*.5f,(p.y1+p.y2)*.5f,(p.bottom+p.top)*.5f},half{(p.x2-p.x1)*.5f,(p.y2-p.y1)*.5f,(p.top-p.bottom)*.5f};if(!sphereVisible(mid,len3(half)+.3f))continue;
    if(p.moves()&&p.first>=0){turnedBy=&p.now;for(int i=p.first;i<p.first+p.count;++i)drawStructure(w.structures()[size_t(i)]);setTurn(0);turnedBy=nullptr;continue;}
    if(p.fixture>=0){const auto& f=w.fixtures()[size_t(p.fixture)];facilityLook=f.traits.get();facility(f.model,p.now.x,p.now.y,p.now.z,f.width,f.depth,f.height,-p.now.angle());facilityLook=nullptr;continue;}
    if(p.cart>=0){const auto& c=w.carts()[size_t(p.cart)];modelRoll=c.pitch;facility(model::mine_ore_cart,c.at.x,c.at.y,c.at.z,1.72f,1.24f,1.2f,c.yaw-kPi*.5f);modelRoll=0;continue;}
    if(p.belt>=0){const auto& b=w.conveyors()[size_t(p.belt)];turnedBy=&p.now;const float W=b.width*.5f,L=b.length*.5f,z=b.z+.002f,run=b.run/.25f;
     // The ribs lie across it, and slide along by however far it has run.
     quad({-W,-L,z},{W,-L,z},{W,L,z},{-W,L,z},rubber,1.f,{1,b.length/.25f},{0,run-std::floor(run)});
     if(b.sorts())lampBox({0,-.345f,b.z+.79f},.03f,b.now!=0?workLamp:offLamp);turnedBy=nullptr;continue;}
    if(p.machine>=0){const auto& m=w.itemMachines()[size_t(p.machine)];turnedBy=&p.now;const int busy=game.state(m.busy);
     const auto show=[&](int which,Point3 at,float size,float spin){if(which<0)return;turnedBy=nullptr;const auto* s=model::propSize[which];const float k=std::min(1.f,size/std::max({s[0],s[1],s[2],.01f}));const Point3 q=p.now.out(at);facility(which,q.x,q.y,q.z,s[0]*k,s[1]*k,s[2]*k,m.yaw+spin);turnedBy=&p.now;};
     if(m.kind==ItemMachine::Kind::Dispenser){const bool empty=!m.again&&game.state(m.made)>=m.stock;show(m.gives,{0,.12f,1.36f},.42f,float(game.elapsed())*.5f);quad({-.36f,.34f,1.32f},{.36f,.34f,1.32f},{.36f,.34f,1.9f},{-.36f,.34f,1.9f},m_glassTexture,1.f);lampBox({0,.3f,2.06f},.035f,empty?stopLamp:(m.when?game.state(m.when)>0:true)?onLamp:workLamp);}
     else{const bool run=busy>0,live=on(m.when);lampBox({0,.56f,2.0f},.04f,!live?offLamp:run?workLamp:onLamp);
      // In the window: what it is making, and the ram coming down on it.
      const float t=float(game.elapsed()),beat=run?.5f+.5f*std::cos(t*5.2f):1.f;box({-.32f,.445f,.74f},{.32f,.45f,1.62f},run?workLamp:niche,run?.5f+.5f*(1-beat):.6f);box({-.2f,.46f,1.2f+.28f*beat},{.2f,.5f,1.62f},m_paleSteel,1.f);show(m.gives,{0,.48f,.78f},.3f,0);
      quad({-.32f,.53f,.74f},{.32f,.53f,.74f},{.32f,.53f,1.62f},{-.32f,.53f,1.62f},m_glassTexture,1.f);
      const Point3 hub{.565f,-.36f,1.62f};const float a=run?t*7:0;for(int i=0;i<2;++i){const float r=a+i*kPi*.5f;strut(hub+Point3{0,std::cos(r)*.17f,std::sin(r)*.17f},hub-Point3{0,std::cos(r)*.17f,std::sin(r)*.17f},.012f,.012f,cream);}
      // What it wants, over the hopper, and a lamp for each one it has had.
      const float n=float(m.wants.size());box({-1.2f,-.45f,1.1f},{-.46f,-.4f,1.62f},dark,1.f);for(float x:{-1.2f,-.52f})box({x,-.45f,1.f},{x+.05f,-.41f,1.12f},dark,1.f);
      for(size_t i=0;i<m.wants.size();++i){const auto& want=m.wants[i];const float x=-.83f+(float(i)-(n-1)*.5f)*.19f;show(want.model,{x,-.33f,1.26f},.16f,t*.6f);const int have=game.state(want.have),c=std::min(want.count,6);for(int q=0;q<c;++q)lampBox({x+(float(q)-float(c-1)*.5f)*.026f,-.4f,1.18f},.009f,have*c>=want.count*(q+1)||run?onLamp:offLamp);}}
     turnedBy=nullptr;continue;}
    if(p.store>=0){const auto& s=w.storages()[size_t(p.store)];const Point3 o=s.outer();const float hx=o.x*.5f,hy=o.y*.5f,H=o.z,k=s.size,ease=s.swing*s.swing*(3-2*s.swing);using K=Storage::Kind;const bool shut=s.need&&!game.state(s.need);
     if(s.kind==K::Crate){const float a=ease*1.85f,l=H-.12f*k;const Point3 q=p.now.out(Point3{0,-hy+hy*std::cos(a),l+hy*std::sin(a)});modelPitch=a;facility(model::gib_packing_crate_lid,q.x,q.y,q.z,1.401f*k,1.4f*k,.12f*k,s.yaw);modelPitch=0;}
     else if(s.kind==K::Chest){turnedBy=&p.now;tippedBy=ease*1.8f;tipAbout={0,-hy,H-.1f*k};box({-hx-.012f,-hy-.004f,H-.1f*k},{hx+.012f,hy+.012f,H},olive,1.05f);for(float x:{-hx*.55f,hx*.55f})box({x-.03f,hy+.012f,H-.15f*k},{x+.03f,hy+.026f,H-.03f},m_paleSteel,1.f);box({-hx-.014f,-hy-.006f,H-.1f*k},{hx+.014f,hy+.014f,H-.085f*k},m_ironTexture,1.f);if(s.need)lampBox({0,hy+.02f,H-.06f*k},.016f,shut?stopLamp:onLamp);tippedBy=0;turnedBy=nullptr;}
     else if(s.kind==K::Locker)for(int leaf=0;leaf<2;++leaf){const float hand=leaf?-1.f:1.f,half=(leaf?.2216f:.215f)*k,angle=ease*kPi*(110.f/180.f),yaw=s.yaw-kPi*.5f;const Vec2 out{std::cos(yaw),-std::sin(yaw)},side{std::sin(yaw),std::cos(yaw)};
      const Vec2 hinge=Vec2{s.at.x,s.at.y}+out*(.32f*k)+side*((leaf?.4412f:.432f)*k*hand),centre=hinge+(side*(-hand*std::cos(angle))+out*std::sin(angle))*half;facility(leaf?model::psx_locker_door_r:model::psx_locker_door_l,centre.x,centre.y,s.at.z+.075f*k,.02f*k,half*2,2.2f*k,yaw-hand*angle);}}}
   movingGeometry=was;}
 }
