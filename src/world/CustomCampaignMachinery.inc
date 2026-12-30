// How a map says any of what is in Machinery.h. Read inside CustomCampaign.cpp, with its own small readers.
bool machineryRecord(std::string_view tag){return tag=="MOVER"||tag=="CONVEYOR"||tag=="TRACK"||tag=="CART"||tag=="CHUTE"||tag=="MACHINE"||tag=="STORAGE";}
int glassColour(const NamedField& g){int v=-1;const auto t=decode(g.value);const auto r=std::from_chars(t.data(),t.data()+t.size(),v,16);if(t.size()!=6||r.ec!=std::errc{}||r.ptr!=t.data()+6)throw std::runtime_error("glass="+t+" is a colour as RRGGBB (c03020)");return v;}
// STRUCT and PRIM angle= mover= glass=: what was just read is one stiff thing from here on.
void placedParts(AuthoredMapData& map,size_t first,const NamedFields& named){
 if(const auto* g=findNamedField(named,"glass")){const int v=glassColour(*g);bool any=false;
  for(size_t i=first;i<map.structures.size();++i)if(map.structures[i].material==17){map.structures[i].glass=v;any=true;}
  if(!any)throw std::runtime_error("glass= colours glass, and there is none in this (material 17)");}
 if(const auto* g=findNamedField(named,"glaze")){Glaze v{};if(!parseGlazeWord(decode(g->value),v)||(v!=Glaze::Clear&&v<Glaze::Block))throw std::runtime_error("glaze="+g->value+" on a solid is block, diamond, roundel, honeycomb or stained; the other kinds are a BREAKABLE's");bool any=false;
  for(size_t i=first;i<map.structures.size();++i)if(map.structures[i].material==17){map.structures[i].glaze=v;any=true;}
  if(!any)throw std::runtime_error("glaze= is for glass, and there is none in this (material 17)");}
 const auto* a=findNamedField(named,"angle");const auto* m=findNamedField(named,"mover");if(!a&&!m)return;
 AngledPart p;p.first=first;p.count=map.structures.size()-first;
 if(a)p.angle=float(multiplayerValue(*a,-360,360,false))*kPi/180;
 if(m){p.mover=decode(m->value);if(!validEntityName(p.mover))throw std::runtime_error("mover="+p.mover+" is not the name of a MOVER");}
 if(p.angle==0&&p.mover.empty())return;
 for(size_t i=first;i<map.structures.size();++i){auto& s=map.structures[i];if(s.trim>=0||s.topFinish>=0||s.drape)throw std::runtime_error("trim= and drape= are for what lies square and still");s.placed=true;}
 if(!map.footings.empty()&&map.footings.back().structure>=first)throw std::runtime_error("footing= is for what lies square and still");
 map.angledParts.push_back(std::move(p));
}
void parseMachinery(AuthoredMapData& map,const std::string& tag,const std::vector<std::string>& f,const NamedFields& named){
 const auto count=[&](size_t least,size_t most,const char* shape){if(f.size()<least||f.size()>most)throw std::runtime_error("malformed "+tag+" record: "+shape);};
 const auto inside=[&](float x,float y){if(!(x>=0&&y>=0&&x<=World::Width&&y<=World::Height))throw std::runtime_error("a "+tag+" stands inside its map");};
 const auto real=[&](const NamedField& n,double lo,double hi){return float(multiplayerValue(n,lo,hi,false));};
 const auto word=[&](const NamedField& n){auto v=decode(n.value);if(v.empty())throw std::runtime_error(tag+" "+n.key+"= names nothing");return v;};
 const auto yes=[&](const NamedField& n){const auto v=decode(n.value);if(v=="yes"||v=="1")return true;if(v=="no"||v=="0")return false;throw std::runtime_error(tag+" "+n.key+"= is yes or no");};
 const auto full=[&](size_t have,int limit){if(have>=size_t(limit))throw std::runtime_error("a map holds "+std::to_string(limit)+" "+tag+" records");};
 const auto modelNumber=[&](const std::string& v){int n=-1;const auto r=std::from_chars(v.data(),v.data()+v.size(),n);if(r.ec!=std::errc{}||r.ptr!=v.data()+v.size())return -1;if(n<0||n>=FacilityModelCount)throw std::runtime_error("there is no model "+v);return n;};
 // What goes through: a model's number, or the group= written on the props.
 const auto kindOf=[&](const std::string& v,int& model,StateId& group){model=modelNumber(v);if(model<0){if(!validEntityName(v))throw std::runtime_error(tag+": "+v+" is neither a model's number nor a group");group=stateField(v);}};
 const auto split=[](const std::string& s,char by){std::vector<std::string> out;std::stringstream in(s);for(std::string p;std::getline(in,p,by);)if(!p.empty())out.push_back(p);return out;};
 if(tag=="MOVER"){
  count(4,4,"MOVER|map|x|y and then named fields");full(map.movers.size(),Mover::Limit);Mover m;m.x=number(f,2,"mover x");m.y=number(f,3,"mover y");bool moves=false;
  for(const auto& n:named){const auto& k=n.key;
   if(k=="name")m.name=decode(n.value);else if(k=="dx")m.dx=real(n,-24,24);else if(k=="dy")m.dy=real(n,-24,24);else if(k=="dz")m.dz=real(n,-30,30);else if(k=="turn")m.turn=real(n,-3600,3600);
   else if(k=="spin")m.spin=real(n,-240,240);else if(k=="seconds")m.seconds=real(n,.05,600);else if(k=="wait")m.wait=real(n,0,600);else if(k=="loop")m.loop=yes(n);else if(k=="ease")m.ease=yes(n);
   else if(k=="when")m.when=stateField(word(n));else if(k=="follows")m.follows=stateField(word(n));}
  moves=m.dx!=0||m.dy!=0||m.dz!=0||m.turn!=0||m.spin!=0;
  if(m.name.empty())throw std::runtime_error("a MOVER needs name=, so the parts it moves can say so (mover=)");if(!moves)throw std::runtime_error("a MOVER goes nowhere: give it dx, dy, dz, turn or spin");
  if(m.spin!=0&&(m.dx!=0||m.dy!=0||m.dz!=0||m.turn!=0))throw std::runtime_error("a MOVER spins, or it goes somewhere, not both");
  m.place=stateField(m.name+"_mm");m.going=stateField(m.name+"_go");m.arrived=stateField(m.name+"_at");map.movers.push_back(std::move(m));return;}
 if(tag=="CONVEYOR"){
  count(8,8,"CONVEYOR|map|x|y|z|length|width|yaw and then named fields");full(map.conveyors.size(),Conveyor::Limit);Conveyor b;b.x=number(f,2,"belt x");b.y=number(f,3,"belt y");inside(b.x,b.y);b.z=number(f,4,"belt height");
  b.length=number(f,5,"belt length");b.width=number(f,6,"belt width");b.yaw=number(f,7,"belt turn");if(!(b.length>=.3f&&b.length<=24&&b.width>=.3f&&b.width<=6))throw std::runtime_error("a belt is 0.3 to 24 metres long and 0.3 to 6 wide");
  for(const auto& n:named){const auto& k=n.key;if(k=="speed")b.speed=real(n,-6,6);else if(k=="when")b.when=stateField(word(n));else if(k=="follows")b.follows=stateField(word(n));else if(k=="legs")b.legs=yes(n);
   else if(k=="takes")kindOf(word(n),b.takesModel,b.takesGroup);else if(k=="sets")b.sets=stateField(word(n));
   else if(k=="side"){const auto v=word(n);if(v!="left"&&v!="right")throw std::runtime_error("side= is left or right");b.turn=v=="left"?-1:1;}}
  if((b.takesModel>=0||b.takesGroup)!=(b.turn!=0))throw std::runtime_error("a belt that sorts needs both takes= (what) and side= (where to)");map.conveyors.push_back(b);return;}
 if(tag=="TRACK"){
  count(8,9,"TRACK|map|x1|y1|z1|x2|y2|z2|kind and then named fields");full(map.tracks.size(),TrackPiece::Limit);TrackPiece t;t.a={number(f,2,"track x1"),number(f,3,"track y1"),number(f,4,"track z1")};t.b={number(f,5,"track x2"),number(f,6,"track y2"),number(f,7,"track z2")};
  if(std::hypot(t.b.x-t.a.x,t.b.y-t.a.y)<.3f)throw std::runtime_error("a piece of track is at least 0.3 metres long, along the floor");if(std::fabs(t.b.z-t.a.z)>1.8f*std::hypot(t.b.x-t.a.x,t.b.y-t.a.y))throw std::runtime_error("that track is too steep for a cart");
  if(f.size()>8&&!f[8].empty()){const auto v=decode(f[8]);const auto at=std::find_if(std::begin(trackWords),std::end(trackWords),[&](const char* w){return v==w;});if(at==std::end(trackWords))throw std::runtime_error("track is plain, powered or brake, not "+v);t.kind=TrackPiece::Kind(at-std::begin(trackWords));}
  for(const auto& n:named){const auto& k=n.key;if(k=="speed")t.speed=real(n,-12,12);else if(k=="when")t.when=stateField(word(n));else if(k=="sets")t.sets=stateField(word(n));}
  map.tracks.push_back(t);return;}
 if(tag=="CART"){
  count(4,4,"CART|map|x|y and then named fields");full(map.carts.size(),MineCart::Limit);MineCart c;c.x=number(f,2,"cart x");c.y=number(f,3,"cart y");inside(c.x,c.y);if(const auto* n=findNamedField(named,"name"))c.name=decode(n->value);
  const std::string key=c.name.empty()?"cart_"+f[1]+"_"+std::to_string(map.carts.size()):c.name;c.place=stateField(key+"_mm");c.pace=stateField(key+"_v");map.carts.push_back(c);return;}
 if(tag=="CHUTE"){
  count(8,8,"CHUTE|map|x1|y1|z1|x2|y2|z2 and then named fields");full(map.chutes.size(),ItemChute::Limit);ItemChute c;const Point3 a{number(f,2,"chute x1"),number(f,3,"chute y1"),number(f,4,"chute z1")},b{number(f,5,"chute x2"),number(f,6,"chute y2"),number(f,7,"chute z2")};
  c.path.push_back(a);
  for(const auto& n:named){const auto& k=n.key;if(k=="speed")c.speed=real(n,.2,20);else if(k=="radius")c.radius=real(n,.12,1);else if(k=="takes")kindOf(word(n),c.takesModel,c.takesGroup);else if(k=="when")c.when=stateField(word(n));else if(k=="sets")c.sets=stateField(word(n));
   else if(k=="look"){const auto v=word(n);if(v!="glass"&&v!="steel")throw std::runtime_error("a CHUTE looks like glass or steel");c.glass=v=="glass";}
   else if(k=="over"){const float up=a.z+real(n,.2,20);c.path.push_back({a.x,a.y,up});c.path.push_back({b.x,b.y,up});}
   else if(k=="via")for(const auto& corner:split(word(n),';')){const auto xyz=split(corner,',');if(xyz.size()!=3)throw std::runtime_error("via= is the corners between the two ends, each x,y,z from the first end, with ; between them");c.path.push_back(a+Point3{number(xyz,0,"corner x"),number(xyz,1,"corner y"),number(xyz,2,"corner z")});}}
  c.path.push_back(b);if(c.path.size()>16)throw std::runtime_error("a CHUTE has 14 corners at most");
  for(size_t i=1;i<c.path.size();++i){const Point3 d=c.path[i]-c.path[i-1];if(std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z)<.2f)throw std::runtime_error("the ends and corners of a CHUTE are at least 0.2 metres apart");}
  map.chutes.push_back(std::move(c));return;}
 if(tag=="MACHINE"){
  count(5,7,"MACHINE|map|kind|x|y|z|yaw and then named fields");full(map.machines.size(),ItemMachine::Limit);ItemMachine m;const auto v=decode(f[2]);const auto at=std::find_if(std::begin(machineWords),std::end(machineWords),[&](const char* w){return v==w;});
  if(at==std::end(machineWords))throw std::runtime_error("a MACHINE is a dispenser or a maker, not "+v);m.kind=ItemMachine::Kind(at-std::begin(machineWords));const bool maker=m.kind==ItemMachine::Kind::Maker;
  m.at={number(f,3,"machine x"),number(f,4,"machine y"),f.size()>5&&!f[5].empty()?number(f,5,"machine z"):0};inside(m.at.x,m.at.y);if(f.size()>6&&!f[6].empty())m.yaw=number(f,6,"machine turn");
  if(maker)m.speed=.4f;
  for(const auto& n:named){const auto& k=n.key;if(k=="name")m.name=decode(n.value);else if(k=="gives"){m.gives=modelNumber(word(n));if(m.gives<0)throw std::runtime_error("gives= is a model's number");}
   else if(k=="count")m.stock=int(multiplayerValue(n,1,ItemMachine::StockLimit,true));else if(k=="again")m.again=yes(n);else if(k=="every")m.every=real(n,.2,3600);else if(k=="speed")m.speed=real(n,0,20);
   else if(k=="seconds")m.seconds=real(n,.1,600);else if(k=="when")m.when=stateField(word(n));else if(k=="sets")m.sets=stateField(word(n));else if(k=="group")m.group=stateField(word(n));else if(k=="worth")m.worth=int(multiplayerValue(n,0,100000,true));
   else if(k=="wants")for(const auto& one:split(word(n),',')){const auto part=split(one,'*');ItemMachine::Want w;kindOf(part[0],w.model,w.group);if(part.size()>1)w.count=integer(part,1,"count in wants=");if(part.size()>2||w.count<1||w.count>99)throw std::runtime_error("wants= is what goes in, as 131*2,scrap*3");m.wants.push_back(w);}}
  if(m.gives<0)throw std::runtime_error("a MACHINE needs gives=, the model that comes out");if(maker&&m.wants.empty())throw std::runtime_error("a maker needs wants=, what goes in");if(!maker&&!m.wants.empty())throw std::runtime_error("wants= is for a maker");
  if(m.wants.size()>4)throw std::runtime_error("a maker takes four different things at most");if(!maker&&!m.when&&m.every<=0)throw std::runtime_error("a dispenser needs when= (a state that sets it off) or every= (seconds)");
  const std::string key=m.name.empty()?"machine_"+f[1]+"_"+std::to_string(map.machines.size()):m.name;m.made=stateField(key+"_made");m.busy=stateField(key+"_busy");m.seen=stateField(key+"_seen");
  for(size_t i=0;i<m.wants.size();++i)m.wants[i].have=stateField(key+"_in"+std::to_string(i+1));map.machines.push_back(std::move(m));return;}
 count(5,7,"STORAGE|map|kind|x|y|z|yaw and then named fields");full(map.storages.size(),Storage::Limit);Storage s;const auto v=decode(f[2]);const auto at=std::find_if(std::begin(storageWords),std::end(storageWords),[&](const char* w){return v==w;});
 if(at==std::end(storageWords))throw std::runtime_error("a STORAGE is a crate, chest, locker or shelf, not "+v);s.kind=Storage::Kind(at-std::begin(storageWords));
 s.at={number(f,3,"storage x"),number(f,4,"storage y"),f.size()>5&&!f[5].empty()?number(f,5,"storage z"):0};inside(s.at.x,s.at.y);if(f.size()>6&&!f[6].empty())s.yaw=number(f,6,"storage turn");
 for(const auto& n:named){const auto& k=n.key;if(k=="name")s.name=decode(n.value);else if(k=="size")s.size=real(n,.4,2.5);else if(k=="locked")s.locked=word(n);else if(k=="needs")s.need=stateField(word(n));else if(k=="start"){const auto w=word(n);if(w!="open"&&w!="shut")throw std::runtime_error("a STORAGE starts open or shut");s.startOpen=w=="open";}
  else if(k=="room")s.room=int(multiplayerValue(n,1,200,true));else if(k=="open")s.open=stateField(word(n));else if(k=="count")s.count=stateField(word(n));else if(k=="full")s.full=stateField(word(n));
  else if(k=="holds"){int all=0;for(const auto& one:split(word(n),',')){const auto part=split(one,'*');const int model=modelNumber(part[0]),many=part.size()>1?integer(part,1,"count in holds="):1;if(model<0||many<1||part.size()>2||(all+=many)>64)throw std::runtime_error("holds= is models and how many, as 131*2,57 (64 things at most)");s.holds.push_back({model,many});}}}
 if(!s.open)s.open=stateField((s.name.empty()?"storage_"+f[1]+"_"+std::to_string(map.storages.size()):s.name)+"_open");map.storages.push_back(std::move(s));
}
// A prefab turned round takes with it whatever its records' named fields say about direction.
void turnNamed(const std::string& tag,NamedFields& named,float yaw){
 if(yaw==0)return;const float c=std::cos(yaw),s=std::sin(yaw);const auto text=[](float v){char b[32];auto e=std::to_chars(b,b+sizeof b,v);return std::string(b,e.ptr);};
 if(tag=="MOVER"){float dx=0,dy=0;NamedField *x=nullptr,*y=nullptr;for(auto& n:named){if(n.key=="dx"){x=&n;dx=std::strtof(n.value.c_str(),nullptr);}if(n.key=="dy"){y=&n;dy=std::strtof(n.value.c_str(),nullptr);}}
  if(!x&&!y)return;const std::string nx=text(dx*c-dy*s),ny=text(dx*s+dy*c);if(x)x->value=nx;if(y)y->value=ny;if(!x)named.push_back({"dx",nx});if(!y)named.push_back({"dy",ny});}
 else if(tag=="CHUTE"){for(auto& n:named)if(n.key=="via"){std::string out;std::stringstream in(n.value);for(std::string one;std::getline(in,one,';');){float x=0,y=0,z=0;if(std::sscanf(one.c_str(),"%f,%f,%f",&x,&y,&z)!=3)return;out+=(out.empty()?"":";")+text(x*c-y*s)+","+text(x*s+y*c)+","+text(z);}n.value=out;}}
}
