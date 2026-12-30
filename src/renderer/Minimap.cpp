#include "SoftwareRenderer.h"
#include "MinimapCache.h"
#include "Ink.h"
#include "FrameWorker.h"
#include "../game/Game.h"
#include <algorithm>
#include <cmath>
#include <fstream>
namespace retro {
namespace {
constexpr float StoreyUp=1.3f,StoreyDown=1.6f;   // how far a floor may be over or under your feet and still be yours
constexpr float HillUp=3.f,HillDown=12.f;        // and on open land, where a hill is not a storey
constexpr double SliceMs=.35;
std::uint32_t rgb(int r,int g,int b){return 0xff000000u|(std::uint32_t(r)<<16)|(std::uint32_t(g)<<8)|std::uint32_t(b);}
}
void MinimapCache::sample(const World& world,float z,int row,Plan& plan){
 const bool land=world.hasTerrain();const float up=land?HillUp:StoreyUp,down=land?HillDown:StoreyDown,y=(row+.5f)/4;
 for(int i=0;i<Side;++i){const float x=(i+.5f)/4;auto& cell=plan.cells[size_t(row)*Side+i];auto& rise=plan.rise[size_t(row)*Side+i];cell=Nothing;rise=0;
  const float floor=world.planFloor(x,y,z+up);if(floor<z-down)continue;
  // Head height first: a thing that stops your head is a wall, a thing that only stops your knees is a desk.
  if(!world.fits(x,y,floor+1.4f,.2f,false))continue;
  rise=std::int8_t(std::clamp(int(std::lround((floor-z)*10)),-127,127));
  cell=world.waterSurface(x,y,floor+.1f)>floor+.1f?Water:world.fits(x,y,floor+.3f,.6f,false)?Floor:Furniture;}
}
std::uint64_t MinimapCache::stateOf(const World& world){
 std::uint64_t h=1469598103934665603ull;auto word=[&](std::uint64_t v){h=(h^v)*1099511628211ull;};auto scalar=[&](float v){word(std::bit_cast<std::uint32_t>(v));};
 for(int y=0;y<World::Height;++y)for(int x=0;x<World::Width;x+=8){std::uint64_t row=0;for(int i=0;i<8;++i)row|=std::uint64_t(std::uint8_t(world.tile(x+i,y)))<<(i*8);word(row);}
 word(world.fixtures().size());for(const auto& f:world.fixtures())if(f.solid){word(std::uint64_t(f.model));for(float v:{f.position.x,f.position.y,f.base,f.yaw})scalar(v);}
 word(world.props().size());for(const auto& p:world.props()){scalar(p.position.x);scalar(p.position.y);}
 word(world.terminals().size());for(const auto& t:world.terminals())scalar(t.z);
 return h;
}
const MinimapCache::Plan* MinimapCache::plan(int level,const World& world,float z){
 ++s_statistics.queries;const bool whole=!sliced||!enabled;const void* map=world.mapData();
 auto found=std::find_if(m_entries.begin(),m_entries.end(),[&](const Entry& e){return e.shown.level==level;});
 if(found==m_entries.end()){
  if(m_entries.size()<12)found=m_entries.insert(m_entries.end(),Entry{});
  else found=std::min_element(m_entries.begin(),m_entries.end(),[](const Entry& a,const Entry& b){return a.shown.used<b.shown.used;});
  *found=Entry{};found->shown.level=level;}
 Entry& e=*found;e.shown.used=m_frame;
 const auto state=stateOf(world);const float reach=world.hasTerrain()?4.f:.8f;
 auto holds=[&](const Plan& p){return p.ready&&p.map==map&&p.state==state&&std::fabs(p.height-z)<reach;};
 if(!enabled||(whole&&(!holds(e.shown)||e.shown.height!=z))||(!whole&&!holds(e.shown)&&!(e.row>=0&&holds(e.next)))){
  e.row=0;e.next.level=level;e.next.map=map;e.next.state=state;e.next.height=z;e.next.ready=true;}
 if(e.row>=0){const auto start=std::chrono::steady_clock::now();auto ms=[&]{return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();};
  while(e.row<Side&&(whole||m_spent+ms()<SliceMs))sample(world,e.next.height,e.row++,e.next);
  m_spent+=ms();
  if(e.row>=Side){const auto used=e.shown.used;e.shown=e.next;e.shown.used=used;e.row=-1;++s_statistics.rebuilds;}}
 // A map swapped for another (a new campaign) has nothing to do with the plan on show.
 return e.shown.ready&&e.shown.map==map?&e.shown:nullptr;
}
// Its diameter in the study's 1600 x 900 (the instrument is 153 there; large is the study's grown by half).
// It is off on a map with a chase on it. It drew every bend before you had crawled round it and put a red dot on the thing behind you.
int SoftwareRenderer::minimapSize(const Game& game){if(!game.countsContacts())return 0;static constexpr int size[]={0,153,214};return size[std::clamp(game.settings().minimap,0,2)];}

// A round plan, you in the middle and (unless GAMEPLAY says north) facing up. It runs on into the maps next door.
void SoftwareRenderer::drawMinimap(const Game& game){
 const int size=minimapSize(game);if(!size)return;
 const auto study=beginStudy();struct Back{SoftwareRenderer&r;StudySaved s;~Back(){r.endStudy(s);}} back{*this,study};
 if(size==153)uiBake(Bake_h_disc);
 static thread_local MinimapCache cache;cache.begin();
 const auto bone=rgb(236,228,214),muted=rgb(146,138,128),amber=rgb(232,160,60),red=rgb(214,32,26),water=rgb(70,130,150),black=rgb(6,5,5);
 const auto& p=game.player();const World& here=game.world();
 const float r=size*.5f,cx=1520-r,cy=22+r,scale=here.outdoors()?5.f:10.f,z=p.z;   // study pixels a metre
 const Vec2 forward=game.settings().minimapTurns?Vec2{std::cos(p.angle),std::sin(p.angle)}:Vec2{0,-1},right{-forward.y,forward.x};
 const Vec2 origin=game.chunkOffset(game.level()),centre=p.pos+origin;
 struct Near {const MinimapCache::Plan* plan;Vec2 at;const World* world;int level;float away;int x=0,y=0;};std::vector<Near> near;
 for(int level=0;level<game.chunkCount();++level){const Vec2 at=game.chunkOffset(level);const float dx=std::max({at.x-centre.x,0.f,centre.x-at.x-World::Width}),dy=std::max({at.y-centre.y,0.f,centre.y-at.y-World::Height});
  if(std::hypot(dx,dy)<r/scale&&game.chunkResident(level))near.push_back({nullptr,at,&game.chunkWorld(level),level,level==game.level()?-1.f:std::hypot(dx,dy)});}
 std::sort(near.begin(),near.end(),[](const Near& a,const Near& b){return a.away<b.away;});if(near.size()>9)near.resize(9);
 for(auto& n:near){n.plan=cache.plan(n.level,*n.world,z);n.x=int(std::lround(n.at.x*4));n.y=int(std::lround(n.at.y*4));}
 struct Spot {int kind=0;float rise=0;};
 auto cell=[&](int gx,int gy,Spot& out){ // quarter metres of the whole world
  for(const auto& n:near){const int x=gx-n.x,y=gy-n.y;
   if(n.plan&&x>=0&&y>=0&&x<MinimapCache::Side&&y<MinimapCache::Side){const size_t i=size_t(y)*MinimapCache::Side+x;
    if(n.plan->cells[i]){out.kind=n.plan->cells[i];out.rise=n.plan->rise[i]*.1f+n.plan->height-z;return;}}}
  out={};};
 auto whole=[](float v){const int i=int(v);return i-(float(i)>v);}; // floor, without the library call: this runs twenty thousand times a frame
 const float step=4/scale; // plan cells under one HUD pixel
 // The disc does not change shape. It used to be measured again every frame, twenty thousand square roots of it.
 struct Glass {int size=0;std::vector<std::array<float,2>> rim;std::vector<Vec2> ring;};static thread_local Glass glass;
 if(glass.size!=size){glass.size=size;glass.rim.clear();glass.ring.clear();
  for(int py=0;py<size;++py)for(int px=0;px<size;++px){const float d=std::hypot(px+.5f-r,py+.5f-r),rim=std::clamp(r-d,0.f,1.f);glass.rim.push_back({rim,rim*std::clamp((r-d)/7.f,.25f,1.f)});}
  for(int i=0;i<size*4;++i){const float a=i*6.2831853f/(size*4);glass.ring.push_back({std::cos(a),std::sin(a)});}}
 // Every coat of a dot goes on at once, straight onto the canvas; blend() asks where the dot is every time.
 const int left=int(cx-r),top=int(cy-r),wide=canvasW(),high=canvasH();const bool straight=m_ui!=1.f&&!m_wearOn&&!m_scanOn;
 struct Span {int from,to;};static thread_local std::vector<Span> columns,lines;columns.resize(size_t(size));lines.resize(size_t(size));
 if(straight)for(int i=0;i<size;++i){columns[size_t(i)]={std::max(0,this->cx(left+i)),std::min(wide,std::max(this->cx(left+i+1),this->cx(left+i)+1))};lines[size_t(i)]={std::max(0,this->cy(top+i)),std::min(high,std::max(this->cy(top+i+1),this->cy(top+i)+1))};}
 // (Plain pointers for the helpers: a thread_local is somebody else's over there.)
 auto disc=[&,rims=glass.rim.data(),columns=columns.data(),lines=lines.data()](int first,int last){
 struct Coat {__m128 ink;std::uint32_t tone;float alpha;};std::array<Coat,4> coats;int coated=0;
 const __m128 blackInk=inkOf(black),boneInk=inkOf(bone),waterInk=inkOf(water);
 auto coat=[&](std::uint32_t tone,const __m128& ink,float alpha){if(alpha>0)coats[size_t(coated++)]={ink,tone,std::min(alpha,1.f)};};
 for(int py=first;py<last;++py)for(int px=0;px<size;++px){const auto [rim,fade]=rims[size_t(py)*size+px];if(rim<=0)continue;
  auto paint=[&]{
   if(!straight){for(int i=0;i<coated;++i)blend(left+px,top+py,coats[size_t(i)].tone,coats[size_t(i)].alpha);return;}
   std::uint32_t was=0,out=0;bool known=false;
   for(int y=lines[py].from;y<lines[py].to;++y)for(int x=columns[px].from;x<columns[px].to;++x){auto& d=m_pixels[size_t(y)*wide+x];if(known&&d==was){d=out;continue;}auto now=was=d;
    for(int i=0;i<coated;++i){const auto& k=coats[size_t(i)];now=k.alpha>=1.f||(now==0&&k.alpha>=1e-4f)?(std::uint32_t(k.alpha*255.f+.5f)<<24)|(k.tone&0xffffffu):inkOver(now,k.ink,k.alpha);}
    d=out=now;known=true;}};
  const float u=px+.5f-r,v=py+.5f-r;coated=0;
  const Vec2 w=centre+right*(u/scale)-forward*(v/scale);
  // Four samples round the pixel: how much of it is floor. Half and half is the foot of a wall, and that is the line.
  int open=0,low=0,wet=0;float rise=0;const float gx=w.x*4-.5f,gy=w.y*4-.5f;
  const int xs[2]={whole(gx-.5f*step+.5f),whole(gx+.5f*step+.5f)},ys[2]={whole(gy-.5f*step+.5f),whole(gy+.5f*step+.5f)};
  for(int k=0;k<4;++k){Spot s;cell(xs[k&1],ys[k>>1],s);if(s.kind){++open;rise+=s.rise;low+=s.kind==MinimapCache::Furniture;wet+=s.kind==MinimapCache::Water;}}
  coat(black,blackInk,(size==153?.42f:.62f)*rim);if(!open){paint();continue;}   // the instrument's iron shows through
  rise/=open;const float lift=here.outdoors()?rise*.02f:rise*.10f;
  const bool pool=wet*2>=open&&wet;coat(pool?water:bone,pool?waterInk:boneInk,std::clamp(.13f+lift+(wet?.12f:0.f),.05f,.30f)*fade);
  if(low)coat(bone,boneInk,.14f*low*fade/2);
  if(open<4)coat(bone,boneInk,(open==2?.80f:.55f)*fade);
  paint();}};
 // In thirds, two of them on helpers. Under one canvas pixel a dot the thirds would share a row, so then it is one job.
 if(straight&&m_ui>=1.f&&hardwarePresentsWindow()){
  for(auto& helper:m_discWorkers)if(!helper)helper=std::make_unique<FrameWorker>();
  const int a=size*3/8,b=size*5/8;m_discWorkers[0]->start([&]{disc(0,a);});m_discWorkers[1]->start([&]{disc(b,size);});disc(a,b);
  for(auto& helper:m_discWorkers)helper->wait();
 }else disc(0,size);
 // The rim, and north on it.
 for(const auto& a:glass.ring)blend(int(cx+a.x*(r-.6f)),int(cy+a.y*(r-.6f)),bone,.10f);
 auto screen=[&](Vec2 world){const Vec2 d=world-centre;return Vec2{cx+(d.x*right.x+d.y*right.y)*scale,cy-(d.x*forward.x+d.y*forward.y)*scale};};
 auto inside=[&](Vec2 s,float margin){return std::hypot(s.x-cx,s.y-cy)<r-margin;};
 auto line=[&](Vec2 a,Vec2 b,std::uint32_t tone,float alpha,float margin=2){const int steps=std::max(1,int(std::ceil(std::max(std::fabs(b.x-a.x),std::fabs(b.y-a.y)))));int lx=-1,ly=-1;
  for(int i=0;i<=steps;++i){const Vec2 s=a+(b-a)*(float(i)/steps);const int x=int(std::floor(s.x)),y=int(std::floor(s.y));if((x!=lx||y!=ly)&&inside(s,margin))blend(x,y,tone,alpha);lx=x;ly=y;}};
 auto dot=[&](Vec2 s,int half,std::uint32_t tone,float alpha){if(inside(s,float(half)+1))fill(int(std::floor(s.x))-half,int(std::floor(s.y))-half,half*2+1,half*2+1,tone,alpha);};
 {const Vec2 n{cx+right.y*-(r-5),cy+forward.y*(r-5)};uiText(int(std::lround(n.x))-uiTextWidth("N",6,14)/2,int(std::lround(n.y))-9,"N",rgb(226,223,202),6,14);}
 // Doors on this storey: amber to walk through, red while locked, faint when they stand open.
 for(const auto& n:near)for(const auto& door:n.world->doors()){if(std::fabs(door.z-z)>(here.outdoors()?4.f:1.6f))continue;
  const bool locked=n.level==game.level()&&!door.entry&&door.open<.5f&&game.doorLocked(door);
  line(screen(door.world(door.left,door.y)+n.at),screen(door.world(door.right,door.y)+n.at),locked?red:amber,door.open>.5f?.35f:.95f);}
 // The way on: on the map when it is on the map, on the rim when it is not.
 {Vec2 s=screen(here.exitPoint()+origin);const float d=std::hypot(s.x-cx,s.y-cy),edge=r-4;if(d>edge)s=Vec2{cx+(s.x-cx)*edge/d,cy+(s.y-cy)*edge/d};
  const auto tone=game.enemiesRemaining()==0?rgb(225,183,70):muted;fill(int(s.x)-3,int(s.y)-1,7,2,tone,1);fill(int(s.x)-1,int(s.y)-3,2,7,tone,1);}
 // What is near enough to hear, and on your floor. The map is a map, not a sixth sense.
 for(const auto& n:near)for(const auto& e:game.chunkEnemies(n.level)){const Vec2 at=e.pos+n.at;if(e.alive&&e.rise<HollowedRise&&lengthSq(at-centre)<36)dot(screen(at),2,red,1);}
 // Once the CCTV patch is made, the Cleanup detail in this map: a dot by what each man makes of you (the yellow of the
 // "?" over his head), and a faint wedge as far and wide as he sees. The headset draws no minimap yet.
 for(const auto& c:game.radarContacts()){const auto tone=c.state==GuardState::Alert?red:c.state==GuardState::Patrol?bone:rgb(255,208,64);const Vec2 at=c.position+origin;
  auto reach=[&](float yaw){return screen(at+Vec2{std::sin(yaw),std::cos(yaw)}*c.range);};
  line(screen(at),reach(c.yaw-c.cone),tone,.35f);line(screen(at),reach(c.yaw+c.cone),tone,.35f);
  for(int i=0;i<12;++i)line(reach(c.yaw-c.cone+c.cone*float(i)/6),reach(c.yaw-c.cone+c.cone*float(i+1)/6),tone,.35f);
  dot(screen(at),2,tone,1);}
 // You: an arrowhead, so the map says which way as well as where.
 {const Vec2 f=game.settings().minimapTurns?Vec2{0,-1}:Vec2{std::cos(p.angle),std::sin(p.angle)},side{-f.y,f.x};
  for(int y=-10;y<=10;++y)for(int x=-10;x<=10;++x){const float a=(x*f.x+y*f.y)*.5f,b=std::fabs(x*side.x+y*side.y)*.5f;const float k=std::clamp((4.2f-a)*.42f-b+.5f,0.f,1.f)*std::clamp(a+3.2f,0.f,1.f);if(k>0)blend(int(cx)+x,int(cy)+y,amber,k);}}
}

bool MinimapCache::test(){
 std::ofstream report("minimap-cache-test.txt");bool passed=true;int checks=0;MinimapCache cache;const bool wasSliced=sliced.exchange(false);
 auto check=[&](bool ok,const char* name){report<<(ok?"PASS ":"FAIL ")<<name<<'\n';report.flush();passed&=ok;++checks;};
 auto live=[&](const World& world,float z){Plan p;for(int row=0;row<Side;++row)sample(world,z,row,p);return p;};
 auto same=[&](const Plan* a,const Plan& b){return a&&a->cells==b.cells&&a->rise==b.rise;};
 auto map=std::make_shared<AuthoredMapData>();map->definition={{0,0},{2,2},0,Environment::Interior,true,8,.3f,42};AuthoredLayerData layer;for(auto& row:layer.rows)row=std::string(24,'.');layer.rows[8][8]='B';layer.rows[8][12]='#';map->layers.push_back(layer);
 map->fixtures.push_back({1,{4.5f,4.5f},0,1.2f,1.2f,1.f,.43f,true});
 Structure deck{};deck.x1=16;deck.x2=20;deck.y1=2;deck.y2=6;deck.bottom=2.8f;deck.top=3.f;map->structures.push_back(deck);
 World world(0,map);cache.begin();const Plan* p=cache.plan(0,world,0);
 check(same(p,live(world,0)),"A plan is what the collision says, cell for cell");
 check(p->at(12*4+2,8*4+2)==Nothing&&p->at(2*4,2*4)==Floor,"A wall is a wall and a floor is a floor");
 check(p->at(18,18)==Furniture,"A thing you can see over is furniture, not a wall");
 const auto builds=s_statistics.rebuilds;cache.plan(0,world,0);check(s_statistics.rebuilds==builds,"An unchanged map keeps its plan");
 {MinimapCache wide;wide.begin();const Plan* first=wide.plan(0,world,0);const Plan was=*first;for(int level=1;level<12;++level)wide.plan(level,world,0);
  check(wide.plan(0,world,0)==first&&same(first,was),"A plan stays where it is while its neighbours are asked for");}
 const bool cover=p->at(34,34)!=Floor;world.destroyTile(8,8);p=cache.plan(0,world,0);check(cover&&same(p,live(world,0))&&p->at(34,34)==Floor,"Cover blown away is gone from the next plan");
 check(p->at(18*4,4*4)==Floor,"Under a deck you are shown the ground");
 p=cache.plan(0,world,3);check(p->at(18*4,4*4)==Floor&&p->at(2*4,2*4)==Nothing,"On the deck you are shown the deck, and the ground is another storey");
 // In the window the plan arrives in slices and must come out the same.
 sliced=true;MinimapCache slow;int frames=0;const Plan* late=nullptr;while(!late&&frames<5000){slow.begin();late=slow.plan(0,world,0);++frames;}sliced=false;
 check(same(late,live(world,0)),"Built a slice a frame, the plan is the same plan");report<<"  sliced: "<<frames<<" frames\n";
 for(int level:{0,1,3,16,69,179}){World campaign(level);const auto start=std::chrono::steady_clock::now();const auto whole=live(campaign,campaign.definition().spawnHeight);
  const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();int open=0;for(auto c:whole.cells)open+=c!=Nothing;
  report<<"  map "<<level<<": "<<ms<<" ms, "<<open*100/(Side*Side)<<"% open\n";check(open>Side,"A campaign map has a floor to draw");}
 sliced=wasSliced;report<<"checks="<<checks<<" result="<<(passed?"PASS":"FAIL")<<'\n';return passed;
}
}
