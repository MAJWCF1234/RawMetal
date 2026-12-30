#include "Game.h"
#include "../net/Match.h"
#include "../world/ModelIds.h"
#include <algorithm>
#include <cmath>
#include <utility>
// Operations: a crew, the things they use, and the shift they are on.
//
// The host decides, and what it decides is a named state. States already reach guests, already sit in saves and are
// already what scripts read, so none of this needed a packet or a save section of its own. If you find yourself adding
// a second copy of any of it, stop.
//   crew_c_ID  0 fit, 1 bleeding, 2 down      crew_t_ID  seconds left to bleed
//   crew_d_ID  who has hold of them, +1       crew_b_ID  per cent done on a med bay
//   cell/ID    seconds left in a cell, +1     seat/MAP/N  the cell in that station
//   paid/ID    this prop went into a drop-off
//   shift_on, shift_left, shift_number, shift_warned, shift_made, and the SHIFT record's own three
namespace retro {
namespace {
const StateId (&crewKeys(char what))[Game::CrewSeats]{
 static const auto make=[](char c){std::array<StateId,Game::CrewSeats> out{};for(int i=0;i<Game::CrewSeats;++i)out[size_t(i)]=stateId(std::string("crew_")+c+"_"+std::to_string(i));return out;};
 static StateId c[Game::CrewSeats],t[Game::CrewSeats],d[Game::CrewSeats],b[Game::CrewSeats];
 static const bool once=[&]{auto put=[&](char w,StateId (&to)[Game::CrewSeats]){const auto from=make(w);std::copy(from.begin(),from.end(),to);};put('c',c);put('t',t);put('d',d);put('b',b);return true;}();(void)once;
 return what=='c'?c:what=='t'?t:what=='d'?d:b;
}
bool seat(int id){return id>=0&&id<Game::CrewSeats;}
constexpr StateId ShiftOn=stateId("shift_on"),ShiftLeft=stateId("shift_left"),ShiftNumber=stateId("shift_number"),ShiftWarned=stateId("shift_warned"),ShiftMade=stateId("shift_made");
StateId numbered(const char* what,std::uint32_t id){return stateId(what+std::to_string(id));}
StateId seatState(int level,size_t station){return stateId("seat/"+std::to_string(level)+"/"+std::to_string(station));}
float apart(Point3 a,Point3 b){return std::hypot(a.x-b.x,a.y-b.y);}
std::string clockText(int s){s=std::max(0,s);return std::to_string(s/60)+":"+(s%60<10?"0":"")+std::to_string(s%60);}
constexpr float DragReach=1.7f,DragBehind=.95f,MendReach=1.8f,SeatReach=.75f,BedReach=2.6f,BedSeconds=4;
}

// ----- The crew -----
bool Game::crewRule()const{return m_worldId==WorldId::Custom&&m_customCampaign&&m_customCampaign->multiplayer.bleeds&&!(m_match&&m_matchView.mode==net::Mode::Deathmatch);}
Game::CrewState Game::crewState(int id)const{return seat(id)?CrewState(std::clamp(state(crewKeys('c')[id]),0,3)):CrewState::Fit;}
int Game::crewSeconds(int id)const{return seat(id)?state(crewKeys('t')[id]):0;}
int Game::crewDragger(int id)const{return seat(id)?state(crewKeys('d')[id])-1:-1;}
int Game::crewDragging()const{if(!crewRule())return -1;for(int i=0;i<CrewSeats;++i)if(crewDragger(i)==m_netSlot)return i;return -1;}
std::vector<Game::CrewMember> Game::crew()const{
 std::vector<CrewMember> out;const Vec2 here=chunkOffset(m_level);
 auto add=[&](int id,int level,Vec2 at,float z,float angle,std::string name,bool practice){out.push_back({id,level,{at.x,at.y,z},angle,crewState(id),std::move(name),practice});};
 // A dead player's own body stays where it fell; their m_player is off looking over somebody's shoulder.
 const auto own=std::find_if(m_remotePlayers.begin(),m_remotePlayers.end(),[&](const auto& r){return int(r.slot)==m_netSlot;});
 if(m_match&&own!=m_remotePlayers.end())add(m_netSlot,m_level,Vec2{own->position.x,own->position.y}+here,own->position.z,own->angle,own->name,false);
 else add(m_netSlot,m_level,m_player.pos+here,m_player.z,m_player.angle,"YOU",false);
 if(!m_remoteBodies.empty())for(const auto& r:m_remoteBodies){
  std::string name="PLAYER "+std::to_string(r.id+1);for(const auto& s:m_matchView.scores)if(int(s.slot)==r.id)name=s.name;
  add(r.id,r.level,r.body.pos+here,r.body.z,r.body.angle,std::move(name),false);}
 else if(m_match)for(const auto& r:m_remotePlayers)if(int(r.slot)!=m_netSlot)add(int(r.slot),m_level,Vec2{r.position.x,r.position.y}+here,r.position.z,r.angle,r.name,false);
 for(size_t i=0;i<m_mates.size();++i)add(CrewPractice+int(i),m_mates[i].level,{m_mates[i].at.x,m_mates[i].at.y},m_mates[i].at.z,m_mates[i].angle,m_mates[i].name,true);
 return out;
}
int Game::nearbyCrew()const{
 if(!crewRule()||dead()||heldNpc()>=0)return -1;
 const Vec2 me=m_player.pos+chunkOffset(m_level),forward{std::cos(m_player.angle),std::sin(m_player.angle)};int best=-1;float reach=DragReach;
 for(const auto& m:crew()){if(m.id==m_netSlot||m.state==CrewState::Fit||m.state==CrewState::Waiting||crewDragger(m.id)>=0||std::fabs(m.at.z-m_player.z)>1.2f)continue;
  if(m.level!=m_level&&!inPlayerFrame(m.level))continue;
  const Vec2 d=Vec2{m.at.x,m.at.y}-me;const float l=length(d);if(l<reach&&(l<.6f||dot(d,forward)>l*.35f)){best=m.id;reach=l;}}
 return best;
}
void Game::order(const CrewOrder& o){
 if(m_match){m_crewOrders.push_back(o);return;}
 using K=CrewOrder::Kind;
 if(o.kind==K::Fresh){freshStart();return;}
 if(o.id>=CrewPractice){const size_t i=size_t(o.id-CrewPractice);if(i<m_mates.size()&&(o.kind==K::Move||o.kind==K::Raise)){m_mates[i].at=o.at;m_mates[i].level=o.level;}return;}
 if(o.kind==K::Move){if(o.level!=m_level)enterChunk(o.level);const Vec2 at=Vec2{o.at.x,o.at.y}-chunkOffset(m_level);m_player.pos=at;m_player.z=o.at.z;m_velocity={};m_player.verticalVelocity=0;return;}
 if(o.kind==K::Raise)m_player.crouched=m_player.prone=false;
 if(o.kind==K::Health||o.kind==K::Raise)m_player.health=o.health;else if(o.kind==K::Heal)m_player.health=std::min(100.f,m_player.health+o.health);else if(o.kind==K::Settle)m_player.health=sober(m_player.health,o.health);else if(o.kind==K::Drop)m_player.health=0;
}
bool Game::crewFall(int id){
 if(!crewRule()||!seat(id)||!opsHost()||crewState(id)!=CrewState::Fit)return false;
 // When it is D4 doing it there is no bleeding politely. He has been patient three times already.
 if(const auto& s=m_customCampaign->shift;s.on&&state(s.lost))return false;
 const float bleed=m_customCampaign->multiplayer.bleed;setState(crewKeys('c')[id],1);m_crewClock[size_t(id)]=bleed;setState(crewKeys('t')[id],int(std::ceil(bleed)));
 if(id==m_netSlot)m_crewGrace=1;
 return true;
}
void Game::crewDown(int id){
 if(!crewRule()||!seat(id)||!opsHost())return;setState(crewKeys('c')[id],2);setState(crewKeys('t')[id],0);setState(crewKeys('b')[id],0);m_crewTreat[size_t(id)]=0;wearOff(id);
 if(id<CrewPractice&&!m_saidDown&&state(ShiftOn)){m_saidDown=true;shiftSay(ShiftSay::When::Down,state(ShiftNumber)-1,.8f);}   // once a shift. He has other things to supervise
 for(int i=0;i<CrewSeats;++i)if(crewDragger(i)==id)setState(crewKeys('d')[i],0);   // whoever they were dragging is on their own now
}
void Game::crewMend(int id){if(seat(id)&&crewState(id)==CrewState::Hurt){setState(crewKeys('c')[id],0);setState(crewKeys('t')[id],0);}}
void Game::crewClear(int id){if(seat(id))for(char w:{'c','t','d','b'})setState(crewKeys(w)[id],0);wearOff(id);}
bool Game::crewMendBy(int by,int id,StateId with,bool own){
 if(!crewRule()||by==id||crewState(id)!=CrewState::Hurt||crewState(by)==CrewState::Down)return false;
 const auto all=crew();const CrewMember *a=nullptr,*b=nullptr;for(const auto& m:all){if(m.id==by)a=&m;if(m.id==id)b=&m;}
 if(!a||!b||apart(a->at,b->at)>MendReach+.6f)return false;   // (a guest's own idea of where they stand runs a step ahead of ours)
 float back=60;if(with){const auto* t=itemText(with);if(!t||!t->mends)return false;back=std::max(CrewHurtHealth,t->health);
  if(!own){const int have=goodsCarried(by,with);if(have<=0)return false;setState(stateId("bag/"+std::to_string(by)+"/"+std::to_string(with)),have-1);}}
 crewMend(id);order({CrewOrder::Kind::Health,id,b->level,{},back});soundAt(Sound::Pickup,{b->at.x-chunkOffset(m_level).x,b->at.y-chunkOffset(m_level).y,b->at.z+1},.6f,.8f);
 return true;
}
void Game::crewGrab(int by,int id){
 if(!crewRule()||!opsHost())return;for(int i=0;i<CrewSeats;++i)if(crewDragger(i)==by)setState(crewKeys('d')[i],0);
 if(id>=0&&id!=by&&crewState(id)==CrewState::Down&&crewState(by)!=CrewState::Down&&crewDragger(id)<0)setState(crewKeys('d')[id],by+1);
}
bool Game::crewInteract(){
 using K=net::NetHand::Kind;auto ask=[&](K kind,int who){net::NetHand h;h.kind=kind;h.actor=std::max(0,who);h.reply=who<0?1:0;m_netHands.push_back(h);};
 if(crewDragging()>=0){if(opsHost())crewGrab(m_netSlot,-1);else ask(K::Drag,-1);return true;}
 const int who=nearbyCrew();if(who<0)return false;
 if(crewState(who)==CrewState::Down){equipWeapon(WeaponId::Fists);if(opsHost())crewGrab(m_netSlot,who);else ask(K::Drag,who);return true;}
 if(const StateId with=m_medkits>0?0:dressing()){const bool own=goodsCarried(m_netSlot,with)<=0;if(own)takeQuestItem(with);
  if(opsHost()){if(!crewMendBy(m_netSlot,who,with,own))return false;}else{ask(K::Mend,who);m_netHands.back().node=with;m_netHands.back().reply=own?1:0;}
  m_pickupNotice="THE BLEEDING STOPPED";m_pickupNoticeTime=2;return true;}
 if(m_medkits<=0){m_pickupNotice="YOU HAVE NO MEDKIT";m_pickupNoticeTime=2;sound(Sound::Pickup,.3f,.5f);return true;}
 if(opsHost()){if(!crewMendBy(m_netSlot,who))return false;}else ask(K::Mend,who);
 --m_medkits;m_pickupNotice="THE BLEEDING STOPPED";m_pickupNoticeTime=2;return true;
}
void Game::tellAll(std::string text,float seconds){ScriptAction a;a.type=ScriptAction::Type::ShowMessage;a.text=std::move(text);a.amount=seconds;executeScriptAction(a);}
void Game::shiftSay(ShiftSay::When when,int turn,float wait,StateId item){
 if(!m_customCampaign||!opsHost())return;const auto& all=m_customCampaign->shiftSays;
 const int count=int(std::count_if(all.begin(),all.end(),[&](const auto& s){return s.when==when&&(s.sells.empty()?0:stateId(s.sells))==item;}));if(!count)return;
 int nth=(turn%count+count)%count;for(size_t i=0;i<all.size();++i)if(all[i].when==when&&(all[i].sells.empty()?0:stateId(all[i].sells))==item&&nth--==0){m_sayNext=int(i);m_sayWait=wait;return;}
}
void Game::updateSays(float dt){
 m_sayQuiet=std::max(0.f,m_sayQuiet-dt);updateStoreTalk(dt);
 if(m_sayNext<0||(m_sayWait-=dt)>0)return;const auto& all=m_customCampaign->shiftSays;
 if(size_t(m_sayNext)<all.size()){const auto& s=all[size_t(m_sayNext)];ScriptAction a;a.type=ScriptAction::Type::ShowMessage;a.text=s.words;a.voice=s.voice;a.amount=4;m_lastSaid=s.words;m_sayQuiet=9;executeScriptAction(a);}
 m_sayNext=-1;
}

// The practice teammates of the maps (STATION teammate), for a player on their own. In a match there are real people.
void Game::applyMates(){
 if(m_match||!crewRule()){m_mates.clear();m_matesFor=~0u;return;}
 if(m_matesFor==m_sessionRevision)return;m_matesFor=m_sessionRevision;m_mates.clear();
 for(int level=0;level<chunkCount();++level){const World& w=level==m_level?m_world:m_chunks[size_t(level)].world;const auto& data=m_customCampaign->maps[size_t(level)];if(!data)continue;
  for(const auto& s:data->stations){if(s.kind!=Station::Kind::Teammate||m_mates.size()>=size_t(CrewSeats-CrewPractice))continue;
   const int id=CrewPractice+int(m_mates.size());Mate m;m.level=level;const Vec2 o=chunkOffset(level);m.at={s.position.x+o.x,s.position.y+o.y,w.floorHeight(s.position.x,s.position.y)+s.z};m.angle=s.yaw;m.again=s.again;m.character=s.character;
   m.name=s.display.empty()?"TEAMMATE":s.display;m_mates.push_back(m);
   if(!state(numbered("mate/",unsigned(id)))){setState(numbered("mate/",unsigned(id)),1);if(s.begins==1)crewFall(id);else if(s.begins==2)crewDown(id);}}}
}
void Game::updateCrew(float dt){
 if(m_customCampaign&&opsHost())updateSays(dt);
 m_crewGrace=std::max(0.f,m_crewGrace-dt);
 if(!crewRule()){m_crewDrawn.clear();m_watch=-1;if(m_customCampaign&&m_worldId==WorldId::Custom){if(opsHost()&&m_customCampaign->shift.on&&updateRun(dt,1,1))return;updateStations(dt);updateShift(dt);}return;}
 applyMates();
 // Alone, the end of your health is the start of your bleeding. In a match the host says so for everyone (Match::damage).
 if(!m_match&&dead()){if(crewFall(m_netSlot))m_player.health=CrewHurtHealth;else if(crewState(m_netSlot)!=CrewState::Down)crewDown(m_netSlot);}
 const auto all=crew();const Vec2 here=chunkOffset(m_level);
 for(const auto& m:all)if(m.state==CrewState::Hurt&&(m_crewDrip[size_t(m.id)]-=dt)<=0){   // everybody sees everybody bleed
  m_crewDrip[size_t(m.id)]=.8f;const Vec2 at=Vec2{m.at.x,m.at.y}-chunkOffset(m.level);const float side=std::sin(m_elapsed*7+m.id)*.16f;
  if(chunkResident(m.level)||m.level==m_level)m_bulletImpacts.push_back({{at.x+side,at.y-side*.7f},friendlyWorld(m.level).floorHeight(at.x,at.y)+.012f,{0,0},m_elapsed,m.level,true,int(CreatureKind::Mutant)});   // (the one creature that bleeds as we do)
  if(m_bulletImpacts.size()>96)m_bulletImpacts.erase(m_bulletImpacts.begin());}
 if(opsHost()){
  int up=0,people=0;
  for(const auto& m:all){auto& clock=m_crewClock[size_t(m.id)];
   if(!m.practice&&m.state!=CrewState::Waiting){++people;up+=m.state!=CrewState::Down;}
   if(m.state==CrewState::Hurt){
    if(int(std::ceil(clock))!=crewSeconds(m.id))clock=float(crewSeconds(m.id));   // loaded, or set by a script
    clock-=dt;setState(crewKeys('t')[m.id],std::max(0,int(std::ceil(clock))));
    if(clock<=0){order({CrewOrder::Kind::Drop,m.id,m.level,m.at,0});crewDown(m.id);}
   }else if(m.practice&&m.state==CrewState::Fit){auto& mate=m_mates[size_t(m.id-CrewPractice)];if(mate.again>0&&(mate.since+=dt)>=float(mate.again)){mate.since=0;crewFall(m.id);}}
   if(m.state!=CrewState::Down)continue;
   // Dragged: the body comes along behind whoever has it, through doors and over seams.
   const int by=crewDragger(m.id);const auto puller=std::find_if(all.begin(),all.end(),[&](const auto& o){return o.id==by;});
   if(by>=0&&(puller==all.end()||puller->state==CrewState::Down||(puller->level==m.level&&apart(puller->at,m.at)>3.5f)))setState(crewKeys('d')[m.id],0);
   else if(by>=0){
    const Vec2 to{puller->at.x,puller->at.y},from{m.at.x,m.at.y},d=from-to;const float l=length(d);
    // Only the slack is taken up: they trail behind like a dropped coat, they are not a hat.
    if(l>DragBehind||puller->level!=m.level){const Vec2 at=l>.05f?to+d*(DragBehind/l):to;const World& w=friendlyWorld(puller->level);const Vec2 o=chunkOffset(puller->level);
     float z=w.supportBelow(at.x-o.x,at.y-o.y,puller->at.z+.6f);if(!std::isfinite(z)||std::fabs(z-puller->at.z)>1.2f)z=puller->at.z;
     order({CrewOrder::Kind::Move,m.id,puller->level,{at.x,at.y,z},0});}}
   // A med bay with power to it puts them right, dragged there or simply lucky about where they fell.
   bool bed=false;const auto* map=friendlyWorld(m.level).mapData();const bool hunted=m_customCampaign->shift.on&&state(m_customCampaign->shift.lost);
   if(map&&!hunted)for(const auto& s:map->stations){if(s.kind!=Station::Kind::MedBay||(s.when&&!state(s.when)))continue;
    const Vec2 at=s.position+chunkOffset(m.level);if(length(at-Vec2{m.at.x,m.at.y})>(s.radius>0?s.radius:BedReach))continue;
    bed=true;auto& done=m_crewTreat[size_t(m.id)];done+=dt/std::max(.1f,s.seconds>0?s.seconds:BedSeconds);setState(crewKeys('b')[m.id],std::min(100,int(done*100)));
    if(done>=1){done=0;crewClear(m.id);order({CrewOrder::Kind::Raise,m.id,m.level,m.at,60});soundAt(Sound::Pickup,{at.x-here.x,at.y-here.y,m.at.z+1},.8f,.7f);if(m.practice)m_mates[size_t(m.id-CrewPractice)].since=0;}
    break;}
   if(!bed&&m_crewTreat[size_t(m.id)]>0){m_crewTreat[size_t(m.id)]=0;setState(crewKeys('b')[m.id],0);}
  }
  // Somebody left with our blood still on the floor: their seat is clean for whoever sits in it next.
  for(int i=0;i<CrewPractice;++i)if(state(crewKeys('c')[i])&&std::none_of(all.begin(),all.end(),[&](const auto& m){return m.id==i;})){if(crewState(i)==CrewState::Down&&state(ShiftOn))setState(stateId("shift_short"),1);crewClear(i);}
  seatPockets();if(updateRun(dt,up,people))return;
 }
 updateStations(dt);updateShift(dt);updateFetchers(dt);
 // The practice crew are drawn as players are.
 m_crewDrawn.clear();
 // On your own, being collected: you look at yourself from outside, like everybody else would.
 const bool taken=!m_match&&dead()&&(crewFetching()||state(stateId("shift_over"))>0);if(!m_match)m_watch=taken?m_netSlot:-1;
 if(taken){m_takenFor+=dt;net::RemotePlayer r;r.slot=std::uint8_t(m_netSlot);r.name="YOU";r.position={m_player.pos.x,m_player.pos.y,m_player.z};r.angle=m_takenAngle;r.character=std::uint8_t(m_settings.character);r.team=1;r.health=0;r.alive=false;r.deathAge=m_takenFor;m_crewDrawn.push_back(std::move(r));}
 else{m_takenFor=0;m_takenAngle=m_player.angle;}
 if(!m_match)for(size_t i=0;i<m_mates.size();++i){auto& mate=m_mates[i];if(!inPlayerFrame(mate.level))continue;const int id=CrewPractice+int(i);const auto how=crewState(id);
  net::RemotePlayer r;r.slot=std::uint8_t(id);r.name=mate.name;r.position={mate.at.x-here.x,mate.at.y-here.y,mate.at.z};r.angle=mate.angle;r.character=mate.character;r.team=1;
  r.health=how==CrewState::Fit?100.f:CrewHurtHealth;r.crouched=how==CrewState::Hurt;r.alive=how!=CrewState::Down;mate.down=r.alive?0.f:mate.down+dt;r.deathAge=mate.down;m_crewDrawn.push_back(std::move(r));}
}
// Over the shoulder of whoever we are watching, close enough to breathe on them.
Player Game::watchBody()const{
 Player v=m_player;v.health=100;v.crouched=v.prone=false;v.eye=0;
 for(const auto& r:remotePlayers())if(int(r.slot)==m_watch){
  const Point3 head{r.position.x,r.position.y,r.position.z+(r.alive?1.62f:.7f)};const float pitch=std::clamp(m_player.pitch/140.f,-1.1f,.6f);
  const Vec2 back{-std::cos(m_player.angle)*std::cos(pitch),-std::sin(m_player.angle)*std::cos(pitch)};
  for(float away=2.4f;away>.25f;away-=.2f){const Point3 at{head.x+back.x*away,head.y+back.y*away,head.z+.18f-std::sin(pitch)*away};
   v.pos={at.x,at.y};v.z=at.z;if(lensFits(at)&&m_world.rayClear({head.x,head.y},head.z,{at.x,at.y},at.z))break;v.pos={head.x,head.y};v.z=head.z+.2f;}
  v.pitch=pitch*140.f;break;}
 return v;
}

// ----- What the crew uses -----
// Cells, sockets, chargers and drop-offs. Which cell sits where is a state, so a guest pins the same cell to the same
// spot without being told anything new.
void Game::updateStations(float dt){
 const auto listOf=[&](int level)->std::vector<Clutter>&{return level==m_level?m_clutter:m_chunks[size_t(level)].clutter;};
 const Vec2 here=chunkOffset(m_level);std::vector<std::uint32_t> seated;
 for(int level=0;level<chunkCount();++level){
  if(level!=m_level&&!chunkResident(level))continue;auto& list=listOf(level);
  const auto held=[&](size_t i){const auto& c=list[i];return c.netHolder>=0||(level==m_level&&int(i)==m_heldClutter);};
  for(auto& c:list)if(c.traits&&(c.traits->charge>0||c.traits->worth>0)&&c.netId!=Clutter::NetDebris){
   if(c.traits->worth>0){const bool paid=state(numbered("paid/",c.netId))!=0;   // in the cart, on every machine; back where it was when the next shift opens (home is the campaign's metres, not the map's: all the ore of shift two used to be in a field)
    if(paid&&!c.broken){c.broken=true;c.velocity={};c.vz=0;c.sleeping=true;}
    else if(!paid&&c.broken&&c.traits->breakable<=0){c.broken=false;c.pos=c.home-chunkOffset(level);c.z=c.homeZ;c.velocity={};c.vz=0;c.sleeping=false;
     if(c.traits->dig>0||c.traits->attached>0){for(const auto& spawn:(level==m_level?m_world:m_chunks[size_t(level)].world).clutterSpawns())if(spawn.model==c.model&&length(spawn.position-c.pos)<.01f){c.yaw=spawn.yaw;c.pitch=spawn.pitch;c.roll=spawn.roll;break;}
      c.orientEuler={1e9f,1e9f,1e9f};c.hung=c.pinned=c.sleeping=true;c.dug=0;}}}   // and back in the rock, if it came out of the rock
   if(c.traits->charge>0&&(c.model==model::anl_cell_charged||c.model==model::anl_cell_spent)){const int left=state(numbered("cell/",c.netId));c.model=left==1?model::anl_cell_spent:model::anl_cell_charged;}
  }
  const World& w=level==m_level?m_world:m_chunks[size_t(level)].world;const auto* map=w.mapData();if(!map)continue;
  for(size_t n=0;n<map->stations.size();++n){const auto& s=map->stations[n];using K=Station::Kind;const bool works=!s.when||state(s.when)!=0;
   if(s.kind==K::DropOff){
    if(!opsHost()||!works)continue;const float reach=s.radius>0?s.radius:1.1f,floor=w.floorHeight(s.position.x,s.position.y);
    for(size_t i=0;i<list.size();++i){auto& c=list[i];if(c.broken||!c.traits||c.traits->worth<=0||c.netId==Clutter::NetDebris||held(i)||(s.takes&&c.traits->group!=s.takes))continue;
     if(length(c.pos-s.position)>reach||c.z>floor+3||c.z<floor-.5f)continue;
     setState(numbered("paid/",c.netId),1);setState(s.sets,std::clamp(state(s.sets)+c.traits->worth,0,100000));
     const Vec2 at=s.position+chunkOffset(level)-here;soundAt(Sound::OneMetalBang,{at.x,at.y,floor+1},.45f,1.3f);}
    continue;}
   if(s.kind!=K::Socket&&s.kind!=K::Charger)continue;
   const StateId in=seatState(level,n);const Point3 lip=stationSeat(s);const float floor=w.floorHeight(s.position.x,s.position.y);
   const Point3 at{lip.x,lip.y,floor+lip.z};
   int inside=-1;const auto want=std::uint32_t(state(in));
   if(want)for(size_t i=0;i<list.size();++i)if(list[i].netId==want&&!list[i].broken&&!held(i))inside=int(i);
   if(opsHost()){
    if(want&&inside<0){setState(in,0);if(s.kind==K::Socket)setState(s.sets,0);}   // pulled out
    if(inside<0&&!want)for(size_t i=0;i<list.size();++i){const auto& c=list[i];if(c.broken||!c.traits||c.traits->charge<=0||c.netId==Clutter::NetDebris||held(i)||(s.takes&&c.traits->group!=s.takes))continue;
     if(std::hypot(c.pos.x-at.x,c.pos.y-at.y)>SeatReach||std::fabs(c.z-at.z)>1.1f||std::find(seated.begin(),seated.end(),c.netId)!=seated.end())continue;
     inside=int(i);setState(in,int(c.netId));const Vec2 to=Vec2{at.x,at.y}+chunkOffset(level)-here;soundAt(Sound::OneMetalBang,{to.x,to.y,at.z},.5f,1.6f);break;}
   }
   if(inside<0)continue;auto& c=list[size_t(inside)];seated.push_back(c.netId);
   c.pos={at.x,at.y};c.z=at.z;c.yaw=-s.yaw;c.pitch=c.roll=0;c.velocity={};c.vz=c.spin=c.pitchSpeed=c.rollSpeed=0;c.projectile=false;c.sleeping=true;
   if(!opsHost())continue;
   const StateId left=numbered("cell/",c.netId);auto known=m_cellClock.find(left);const int said=state(left);
   if(known==m_cellClock.end())known=m_cellClock.emplace(left,said?float(said-1):c.traits->charge).first;
   else if(said&&int(std::ceil(known->second))!=said-1)known->second=float(said-1);
   auto& power=known->second;const float was=power;
   if(s.kind==K::Socket){if(works)power=std::max(0.f,power-dt);const bool on=works&&power>0;if((state(s.sets)!=0)!=on)setState(s.sets,on?1:0);
    if(was>0&&power<=0){const Vec2 to=s.position+chunkOffset(level)-here;soundAt(Sound::LeadArc,{to.x,to.y,at.z},.5f,.6f);}}
   else if(works){power=std::min(c.traits->charge,power+dt*c.traits->charge/(s.seconds>0?s.seconds:20));if(s.sets)setState(s.sets,power>=c.traits->charge?1:0);}
   setState(left,int(std::ceil(power))+1);
  }}
 for(int level=0;level<chunkCount();++level)if(level==m_level||chunkResident(level))for(auto& c:listOf(level)){const bool in=!seated.empty()&&std::find(seated.begin(),seated.end(),c.netId)!=seated.end();
  if(c.seated&&!in){c.pinned=false;c.sleeping=false;c.restTime=0;}c.seated=in;}
}

// ----- The shift -----
void Game::updateShift(float dt){
 updateJobs(dt);
 if(!m_customCampaign||!m_customCampaign->shift.on||!opsHost())return;const auto& s=m_customCampaign->shift;
 // The run is lost, and whatever is awake on somebody's map knows where they are. No losing it round a corner, no
 // sitting it out in a locker: being woken only tells a creature where you were six seconds ago, and it went home.
 if(s.lost&&state(s.lost)&&(m_huntTell-=dt)<=0){m_huntTell=.5f;const auto all=crew();
  for(int level=0;level<chunkCount();++level){if(level!=m_level&&!chunkResident(level))continue;
   for(auto& e:level==m_level?m_enemies:m_chunks[size_t(level)].enemies){if(!e.alive||e.wakeState||e.summon||!factionsHostile(e.faction,AiFaction::Player))continue;
    const Vec2 at=e.pos+chunkOffset(level);float best=1e30f;Point3 who{};
    for(const auto& m:all){if(m.practice||m.level!=level||m.state==CrewState::Down)continue;const float d=lengthSq(Vec2{m.at.x,m.at.y}-at);if(d<best){best=d;who=m.at;}}
    if(best>1e29f)continue;
    e.lastKnown=Vec2{who.x,who.y}-chunkOffset(level);e.lastKnownZ=who.z;e.awareness=std::max(e.awareness,3.f);e.recognition=1;e.lostPath=false;if(e.state!=Enemy::State::Chase)e.state=Enemy::State::Chase;}}}
 if(!state(ShiftOn)){
  if(!state(s.start)||state(s.lost)||state(stateId("shift_over")))return;
  setState(ShiftOn,1);setState(ShiftNumber,state(ShiftNumber)+1);setState(s.counts,0);setState(ShiftMade,0);m_shiftClock=s.seconds;setState(ShiftLeft,int(std::ceil(s.seconds)));
  std::vector<StateId> paid;for(int level=0;level<chunkCount();++level)for(const auto& c:level==m_level?m_clutter:m_chunks[size_t(level)].clutter)if(c.traits&&c.traits->worth>0)paid.push_back(numbered("paid/",c.netId));
  for(auto id:paid)setState(id,0);
  tellAll("SHIFT "+std::to_string(state(ShiftNumber))+" / BRING IN "+std::to_string(s.quota)+" "+s.called+" IN "+clockText(int(s.seconds)),5);sound(Sound::Exit,.5f);m_saidDown=false;shiftSay(ShiftSay::When::Start,state(ShiftNumber)-1);return;}
 if(int(std::ceil(m_shiftClock))!=state(ShiftLeft))m_shiftClock=float(state(ShiftLeft));
 const float was=m_shiftClock;m_shiftClock=std::max(0.f,m_shiftClock-dt);setState(ShiftLeft,int(std::ceil(m_shiftClock)));
 if(was>60&&m_shiftClock<=60&&s.seconds>90){tellAll("ONE MINUTE LEFT ON THIS SHIFT",4);shiftSay(ShiftSay::When::Minute,state(ShiftNumber)-1,1.4f);}
 // The count going over the line, not being over it: a run opened halfway through has been congratulated already.
 const int had=std::exchange(m_sayCount,state(s.counts));if(had>=0&&had<s.quota&&m_sayCount>=s.quota)shiftSay(ShiftSay::When::Quota,state(ShiftNumber)-1,.6f);
 if(m_shiftClock>0)return;
 endShift(false);
}
// A lost run is gone: maps, money, everything in your pockets. Same people, first day.
void Game::freshStart(){m_level=m_customCampaign?std::clamp(m_customCampaign->startMap,0,chunkCount()-1):0;const auto habits=rememberedHabits();restart();for(const auto& [id,v]:habits)setState(id,v);m_suppressFire=true;}

// ----- What scripts can count (SCRIPT_REQUIRE @props, @worth, @players, @crew_...) -----
int Game::propTally(const ScriptEvent& event,StateId group,bool worth)const{
 if(event.level<0||event.level>=chunkCount()||(event.level!=m_level&&!chunkResident(event.level)))return 0;
 const auto& list=event.level==m_level?m_clutter:m_chunks[size_t(event.level)].clutter;const bool box=event.scope==ScriptEvent::Scope::Box;int total=0;
 for(size_t i=0;i<list.size();++i){const auto& c=list[i];if(c.broken||c.kind==6||(group&&(!c.traits||c.traits->group!=group)))continue;
  if(c.netHolder>=0||(event.level==m_level&&int(i)==m_heldClutter))continue;   // still in somebody's hands
  const float mid=c.z+c.height()*.5f;if(box&&(c.pos.x<event.x1||c.pos.x>event.x2||c.pos.y<event.y1||c.pos.y>event.y2||mid<event.bottom||mid>event.top))continue;
  total+=worth?(c.traits?c.traits->worth:0):1;}
 return total;
}
int Game::peopleTally(const ScriptEvent& event,ScriptCondition::Source source)const{
 using S=ScriptCondition::Source;int total=0;const Vec2 o=chunkOffset(std::clamp(event.level,0,chunkCount()-1));
 for(const auto& m:crew())switch(source){
  case S::Players:total+=!m.practice;break;
  case S::PlayersHere:{const Vec2 at=Vec2{m.at.x,m.at.y}-o;total+=!m.practice&&m.state!=CrewState::Down&&m.state!=CrewState::Waiting&&m.level==event.level&&(event.scope!=ScriptEvent::Scope::Box||(at.x>=event.x1&&at.x<=event.x2&&at.y>=event.y1&&at.y<=event.y2&&m.at.z>=event.bottom&&m.at.z<=event.top));break;}
  case S::CrewUp:total+=m.state!=CrewState::Down&&m.state!=CrewState::Waiting;break;
  case S::CrewHurt:total+=m.state==CrewState::Hurt;break;
  case S::CrewDown:total+=m.state==CrewState::Down;break;
  default:break;}
 return total;
}

// ----- What the screen says -----
Game::OpsView Game::opsView()const{
 OpsView v;if(!m_customCampaign||m_worldId!=WorldId::Custom||m_titleScreen)return v;const auto& s=m_customCampaign->shift;
 if(s.on&&(state(ShiftOn)||state(ShiftWarned)||state(s.lost))){v.shift=true;v.warnings=s.warnings;v.warned=std::min(state(ShiftWarned),s.warnings);v.lost=state(s.lost)!=0;
  const int left=state(ShiftLeft),have=state(s.counts);v.title=v.lost?"NO WARNINGS LEFT":"SHIFT "+std::to_string(std::max(1,state(ShiftNumber)));
  if(state(ShiftOn)){v.clock=clockText(left);v.hurry=left<=60;v.count=s.called+" "+std::to_string(have)+" / "+std::to_string(s.quota);v.part=std::clamp(float(have)/float(std::max(1,s.quota)),0.f,1.f);}
  else v.clock=v.lost?"RUN":"OFF SHIFT";}
 if(s.on&&!state(ShiftOn)&&!state(s.lost)&&state(s.credit)>0){if(!v.shift){v.shift=true;v.warnings=s.warnings;v.title="COMPANY STORE OPEN";v.clock="OFF SHIFT";}v.count="CREDIT "+std::to_string(state(s.credit));}
 effectLines(v.crew);jobView(v);
 runView(v);if(!crewRule())return v;
 const auto all=crew();const Vec2 me=m_player.pos+chunkOffset(m_level);
 for(const auto& m:all){const bool self=m.id==m_netSlot;if(m.state==CrewState::Fit)continue;
  if(m.state==CrewState::Waiting){if(self)v.self="YOU ARE IN ON THE NEXT SHIFT / FIRE TO WATCH SOMEBODY ELSE";else v.crew.push_back({m.name+"  IN ON THE NEXT SHIFT",false});continue;}
  if(self&&crewFetching()){v.self="THEY HAVE COME TO COLLECT YOU";continue;}
  std::string how=m.state==CrewState::Hurt?"BLEEDING "+clockText(crewSeconds(m.id)):state(crewKeys('b')[m.id])>0?"MED BAY "+std::to_string(state(crewKeys('b')[m.id]))+"%":crewDragger(m.id)>=0?"DOWN / BEING DRAGGED":"DOWN";
  if(self){v.self=m.state==CrewState::Hurt?"YOU ARE BLEEDING / "+clockText(crewSeconds(m.id))+" / A TEAMMATE'S MEDKIT OR A HEALTH DROP STOPS IT":how+(m_watch>=0?std::string(" / WATCHING ")+[&]{for(const auto& o:all)if(o.id==m_watch)return o.name;return std::string("NOBODY");}()+" / FIRE FOR THE NEXT":std::string());continue;}
  std::string name=m.name;for(auto& c:name)c=char(std::toupper(static_cast<unsigned char>(c)));
  v.crew.push_back({name+"  "+how+"  "+std::to_string(int(length(Vec2{m.at.x,m.at.y}-me)))+" M",true});}
 return v;
}
}
