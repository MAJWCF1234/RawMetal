#include "Game.h"
#include "Containers.h"
#include "../world/Goods.h"
#include <algorithm>
#include <cmath>
// The company store, and what the things in it do to you.
//
// The company does not pay you. It gives you credit, which you may spend at the company, on things you need because you
// work for the company. It is the oldest trick in the book and it still works in 640 by 360.
//
// Goods are ITEM_TEXT records that do something. A STATION of kind store sells one of them. As with everything else a
// crew shares, the host decides and what it decides is a named state:
//   bag/WHO/ITEM   how many of that item they are carrying
//   fast_WHO, fed_WHO, numb_WHO   seconds left of each      fastby_WHO, fedby_WHO   how much, in per cent
//   owed_WHO       what they would have felt, sober
namespace retro {
namespace {
constexpr int Seats=Game::CrewPractice;
struct SeatKeys {StateId left[3][Seats],by[3][Seats],owed[Seats];};
const SeatKeys& keys(){
 static const SeatKeys all=[]{SeatKeys k;const char* names[]{"fast","fed","numb"};
  for(int i=0;i<Seats;++i){const auto n="_"+std::to_string(i);for(int e=0;e<3;++e){k.left[e][i]=stateId(names[e]+n);k.by[e][i]=stateId(std::string(names[e])+"by"+n);}k.owed[i]=stateId("owed"+n);}
  return k;}();
 return all;
}
bool seated(int who){return who>=0&&who<Seats;}
StateId quietKey(int who){static const auto all=[]{std::array<StateId,Seats> k{};for(int i=0;i<Seats;++i)k[size_t(i)]=stateId("suppressor_"+std::to_string(i));return k;}();return all[size_t(who)];}
StateId bagState(int who,StateId item){return stateId("bag/"+std::to_string(who)+"/"+std::to_string(item));}
constexpr StateId ShiftOn=stateId("shift_on");
constexpr StateId ShiftNumber=stateId("shift_number");
constexpr float ReachForIt=1.9f,InTheShop=3.6f,Forgotten=45;   // Forgotten: seconds of nobody going near it before he brings it up
constexpr int PocketFull=9;
std::string timeText(int s){return std::to_string(s/60)+":"+(s%60<10?"0":"")+std::to_string(s%60);}
}

// The map's own word on an item beats the stock one of the same name.
const ItemText* Game::itemText(StateId id)const{
 if(m_customCampaign&&m_worldId==WorldId::Custom)for(const auto& map:m_customCampaign->maps)if(map)for(const auto& t:map->itemTexts)if(t.id==id)return &t;
 for(const auto& t:stockGoods())if(t.id==id)return &t;
 return nullptr;
}
std::vector<const ItemText*> Game::goods()const{
 std::vector<const ItemText*> out;
 if(m_customCampaign&&m_worldId==WorldId::Custom)for(const auto& map:m_customCampaign->maps)if(map)for(const auto& t:map->itemTexts)if(t.use())out.push_back(&t);
 const size_t own=out.size();for(const auto& t:stockGoods())if(std::none_of(out.begin(),out.begin()+std::ptrdiff_t(own),[&](const auto* o){return o->id==t.id;}))out.push_back(&t);
 return out;
}
// The maps are full of bandages somebody put down as props. You could pick one up, carry it about and throw it at a man,
// and that was all it was good for. Now one in your hand is one in your pack, wherever it came from.
// (Not a bottle: a bottle holds whatever it holds, and an empty one is not a beer.)
const ItemText* Game::goodOf(const Clutter& c)const{
 if(c.model<0||c.broken||liquid::vessel(c.model)||(c.traits&&!c.traits->part.empty()))return nullptr;
 for(const auto* t:goods())if(t->look==c.model)return t;
 return nullptr;
}
bool Game::pocketClutter(int index){
 if(index<0||index>=int(m_clutter.size()))return false;
 const auto* item=goodOf(m_clutter[size_t(index)]);if(!item||goodsCarried(m_netSlot,item->id)+questItemCount(item->id)>=9)return false;   // no room: it is a prop again
 giveQuestItem(item->id);m_heldClutter=-1;takeAwayClutter(m_level,size_t(index));
 m_pickupNotice="TOOK "+item->name+(item->mends&&crewRule()?" / FOR WHOEVER IS BLEEDING":m_vrInputActive?" / IT IS IN YOUR PACK":" / I TO USE");m_pickupNoticeTime=2;sound(Sound::Pickup,.6f);return true;
}
// Gone from the world with no noise and no pieces: kept as a broken prop is, so a save and a late guest agree it is not there.
void Game::takeAwayClutter(int level,size_t index){
 auto& list=level==m_level?m_clutter:m_chunks[size_t(level)].clutter;auto& c=list.at(index);if(c.broken)return;
 if(c.netId&&c.netId!=Clutter::NetDebris){if(m_netPropsRemote&&!m_netPropApply)m_netPropIntents.push_back({3,level,c.netId,{c.pos.x,c.pos.y,c.z}});if(m_netPropsHost)m_netPropEvents.push_back({level,c.netId,{},true});}
 rouseBodies(level,{c.pos.x-.3f,c.pos.y-.3f,c.z},{c.pos.x+.3f,c.pos.y+.3f,c.z+.6f});containers::release(list,index);
 c.broken=true;c.sleeping=true;c.velocity={};c.vz=c.spin=c.pitchSpeed=c.rollSpeed=0;
}
int Game::goodsCarried(int who,StateId item)const{return seated(who)?state(bagState(who,item)):0;}
int Game::effectLeft(int who,Effect e)const{return seated(who)?state(keys().left[int(e)][who]):0;}
float Game::effectBy(int who,Effect e)const{return effectLeft(who,e)>0?std::max(100,state(keys().by[int(e)][who]))/100.f:1.f;}
StateId Game::creditState()const{return m_customCampaign&&m_customCampaign->shift.credit?m_customCampaign->shift.credit:stateId("company_credit");}
bool Game::storeOpen()const{return !m_customCampaign||!m_customCampaign->shift.on||(!state(ShiftOn)&&!state(m_customCampaign->shift.lost));}

int Game::priceOf(const Station& s)const{const auto* t=itemText(s.sells);return s.price>=0?s.price:t?t->price:0;}

// ----- The shelf -----
// The thing you are looking at, out of everything in reach. They stand a hand apart, so it goes by where your eyes are
// and not by who is nearest; the nearest one is usually the beer.
int Game::nearbyGood()const{
 const auto* map=m_worldId==WorldId::Custom?m_world.mapData():nullptr;
 if(!map||dead()||(m_match&&m_matchView.mode==net::Mode::Deathmatch))return -1;
 const float pitch=m_player.pitch/140.f,flat=std::cos(pitch);const Point3 eye{m_player.pos.x,m_player.pos.y,m_player.z+m_player.eye},ahead{std::cos(m_player.angle)*flat,std::sin(m_player.angle)*flat,std::sin(pitch)};
 int best=-1;float aim=.93f;
 for(size_t n=0;n<map->stations.size();++n){const auto& s=map->stations[n];if(s.kind!=Station::Kind::Store||(s.when&&!state(s.when)))continue;
  const Point3 d{s.position.x-eye.x,s.position.y-eye.y,m_world.floorHeight(s.position.x,s.position.y)+s.z+stationLook(s).height*.5f-eye.z};
  const float l=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);if(l>ReachForIt||l<.05f)continue;
  const float c=(d.x*ahead.x+d.y*ahead.y+d.z*ahead.z)/l;if(c>aim){aim=c;best=int(n);}}
 return best;
}
const char* Game::storeHint()const{
 const int n=nearbyGood();if(n<0||holdingClutter())return nullptr;const auto& s=m_world.mapData()->stations[size_t(n)];const auto* item=itemText(s.sells);if(!item)return nullptr;
 // (Held here for the same reason the doors do it: the hint is read once a frame, before the next one writes it.)
 static std::string line;const int have=state(creditState()),price=priceOf(s);const auto cost=std::to_string(price)+" "+(m_customCampaign&&m_customCampaign->shift.on?m_customCampaign->shift.called:"CREDIT");
 if(!storeOpen())line=item->name+" / THE STORE OPENS WHEN THE SHIFT IS OVER";
 else if(goodsCarried(m_netSlot,s.sells)>=PocketFull)line=item->name+" / YOUR POCKETS ARE FULL OF THEM";
 else if(have<price)line=item->name+" / "+cost+" / THE CREW HAS "+std::to_string(have);
 else line=std::string(m_vrInputActive?"GRIP":"E")+" / BUY "+item->name+" / "+cost;
 return line.c_str();
}
bool Game::buy(int who,int level,int n){
 if(!opsHost()||!seated(who)||level<0||level>=chunkCount())return false;const auto* map=friendlyWorld(level).mapData();if(!map||n<0||size_t(n)>=map->stations.size())return false;
 const auto& s=map->stations[size_t(n)];const auto* item=s.kind==Station::Kind::Store&&(!s.when||state(s.when))?itemText(s.sells):nullptr;const StateId credit=creditState();
 if(!item||goodsCarried(who,item->id)>=PocketFull)return false;
 if(!storeOpen()){storeTalk(ShiftSay::When::Closed,.3f);return false;}
 if(state(credit)<priceOf(s)){storeTalk(ShiftSay::When::Short,.3f);return false;}
 setState(credit,state(credit)-priceOf(s));setState(bagState(who,item->id),goodsCarried(who,item->id)+1);
 const Vec2 at=s.position+chunkOffset(level)-chunkOffset(m_level);soundAt(Sound::Pickup,{at.x,at.y,friendlyWorld(level).floorHeight(s.position.x,s.position.y)+s.z},.6f,1.15f);
 m_shopped=true;m_storeSaid.push_back(StateId(ShiftSay::When::Store)+1);   // nobody is made welcome with the shopping already in their hands
 storeTalk(ShiftSay::When::Bought,2.6f,item->id);   // (after BOUGHT has had its two and a half seconds)
 return true;
}
bool Game::storeInteract(){
 const int n=nearbyGood();if(n<0)return false;const auto& s=m_world.mapData()->stations[size_t(n)];const auto* item=itemText(s.sells);if(!item)return false;
 if(!storeOpen()||state(creditState())<priceOf(s)||goodsCarried(m_netSlot,item->id)>=PocketFull){
  // The host is told anyway: the supervisor likes to be asked, so that he can say no.
  sound(Sound::Pickup,.3f,.5f);if(opsHost())buy(m_netSlot,m_level,n);else{net::NetHand h;h.kind=net::NetHand::Kind::Buy;h.level=m_level;h.actor=n;m_netHands.push_back(h);}return true;}
 if(opsHost()){if(!buy(m_netSlot,m_level,n))return true;}
 else{net::NetHand h;h.kind=net::NetHand::Kind::Buy;h.level=m_level;h.actor=n;m_netHands.push_back(h);}
 m_pickupNotice="BOUGHT "+item->name+(item->mends?" / FOR WHOEVER IS BLEEDING":m_vrInputActive?" / IT IS IN YOUR PACK":" / I TO USE");m_pickupNoticeTime=2.5f;return true;
}

// What the supervisor has to say about shopping. All of it is small talk: it waits for nothing, it never talks over the
// things that matter, and each kind is said once between two shifts. A shopkeeper who comments on everything is a robbery.
void Game::storeTalk(ShiftSay::When when,float wait,StateId item){
 if(!m_customCampaign||!opsHost()||m_sayNext>=0)return;
 // Buying is worth waiting to hear about: people do it while he is still saying welcome.
 if(when==ShiftSay::When::Bought)wait=std::max(wait,m_sayQuiet-2.5f);else if(m_sayQuiet>0)return;
 const auto& all=m_customCampaign->shiftSays;
 if(item&&std::none_of(all.begin(),all.end(),[&](const auto& s){return s.when==when&&!s.sells.empty()&&stateId(s.sells)==item;}))item=0;   // nothing about this one in particular
 const StateId said=item?item:StateId(when)+1;if(std::find(m_storeSaid.begin(),m_storeSaid.end(),said)!=m_storeSaid.end())return;
 shiftSay(when,state(ShiftNumber)-1,wait,item);if(m_sayNext>=0)m_storeSaid.push_back(said);
}
void Game::updateStoreTalk(float dt){
 if(m_customCampaign->shiftSays.empty()||m_worldId!=WorldId::Custom)return;
 const int part=state(ShiftNumber)*2+(state(ShiftOn)?1:0);if(part!=m_storePart){m_storePart=part;m_storeSaid.clear();m_shopped=false;m_storeClock=0;}
 if(!storeOpen()||state(creditState())<=0||state(stateId("shift_over"))){m_storeClock=0;return;}
 const int before=int(m_storeClock*2);m_storeClock+=dt;if(int(m_storeClock*2)==before)return;   // twice a second is plenty to notice a customer
 for(const auto& m:crew()){if(m.practice||m.state!=CrewState::Fit||m.level<0||m.level>=chunkCount())continue;const auto& data=m_customCampaign->maps[size_t(m.level)];if(!data)continue;
  const World& w=m.level==m_level?m_world:m_chunks[size_t(m.level)].world;const Vec2 at=Vec2{m.at.x,m.at.y}-chunkOffset(m.level);
  for(const auto& s:data->stations)if(s.kind==Station::Kind::Store&&(!s.when||state(s.when))&&length(s.position-at)<InTheShop&&std::fabs(w.floorHeight(s.position.x,s.position.y)-m.at.z)<1.5f){m_shopped=true;storeTalk(ShiftSay::When::Store,.5f);return;}}
 if(!m_shopped&&state(ShiftNumber)>0&&m_storeClock>Forgotten)storeTalk(ShiftSay::When::Spend,.2f);
}

// ----- The suppressor -----
int Game::suppressorLeft(int who)const{return seated(who)?std::max(0,state(quietKey(who))):0;}
bool Game::suppressed()const{return m_equippedWeapon==WeaponId::Handgun&&suppressorLeft(m_netSlot)>0;}
int Game::quietRounds(const ItemText& item)const{const int hard=hardness();return std::max(1,hard==0?item.quiet*3/2:hard==2?item.quiet*2/3:item.quiet);}
void Game::spendSuppressor(int who){if(const int left=suppressorLeft(who);left>0)setState(quietKey(who),left-1);}

// ----- What it does to you -----
const char* Game::goodRefused(const ItemText& item)const{
 if(crewState(m_netSlot)!=CrewState::Fit)return "NOT WHILE YOU ARE BLEEDING";
 // One at a time, or a determined enough drunk would never have to die of anything.
 if(item.numb&&effectLeft(m_netSlot,Effect::Numb)>0)return "YOU HAVE HAD ENOUGH";
 if(item.quiet>0){if(suppressorLeft(m_netSlot)>0)return "ONE IS ALREADY ON";if(!hasHandgun())return "NOTHING TO FIT IT TO";}
 if(item.health>0&&item.speed<=1&&item.stamina<=1&&!item.numb&&m_player.health>=100)return "NOTHING NEEDS FIXING";
 return nullptr;
}
void Game::useGood(StateId id){
 const auto* item=itemText(id);if(!item||!item->use())return;
 if(const char* no=goodRefused(*item)){m_pickupNotice=no;m_pickupNoticeTime=2;return;}
 const bool own=goodsCarried(m_netSlot,id)<=0;if(own&&!takeQuestItem(id))return;   // found lying about, or handed over by a script
 if(opsHost())consume(m_netSlot,id,own);
 else{net::NetHand h;h.kind=net::NetHand::Kind::Use;h.node=id;h.reply=own?1:0;m_netHands.push_back(h);}
 sound(Sound::Pickup,.5f,.8f);m_pickupNotice=item->name;m_pickupNoticeTime=1.5f;
 if(item->quiet>0){sound(Sound::LockerLatch,.35f,1.5f);m_pickupNotice="SUPPRESSOR ON / "+std::to_string(quietRounds(*item))+" ROUNDS";m_pickupNoticeTime=2.5f;}
}
void Game::passGood(int from,int to,StateId id){
 const int have=goodsCarried(from,id);if(!opsHost()||!seated(to)||have<=0)return;setState(bagState(from,id),have-1);setState(bagState(to,id),std::min(9,goodsCarried(to,id)+1));
}
bool Game::consume(int who,StateId id,bool own){
 const auto* item=itemText(id);if(!opsHost()||!seated(who)||!item||crewState(who)!=CrewState::Fit||(item->numb&&effectLeft(who,Effect::Numb)>0)||(item->quiet>0&&suppressorLeft(who)>0))return false;
 if(!own){const int have=goodsCarried(who,id);if(have<=0)return false;setState(bagState(who,id),have-1);}
 const auto start=[&](Effect e,float by){setState(keys().by[int(e)][who],int(std::lround(by*100)));setState(keys().left[int(e)][who],std::max(1,int(std::ceil(item->seconds))));m_effectClock[size_t(e)][size_t(who)]=item->seconds;};
 if(item->quiet>0)setState(quietKey(who),quietRounds(*item));
 if(item->speed>1)start(Effect::Fast,item->speed);
 if(item->stamina>1)start(Effect::Fed,item->stamina);
 if(item->numb){start(Effect::Numb,1);setState(keys().owed[who],0);m_owed[size_t(who)]=0;}
 if(item->health>0)order({CrewOrder::Kind::Heal,who,m_level,{},item->health});
 return true;
}
// Something for somebody else's bleeding: a medkit if you have one, or whatever else on you says it mends.
StateId Game::dressing()const{for(const auto* t:goods())if(t->mends&&(goodsCarried(m_netSlot,t->id)>0||questItemCount(t->id)>0))return t->id;return 0;}
// Hits still land on a drunk. They are only not mentioned.
bool Game::numbs(int who,float amount){
 if(amount<=0||effectLeft(who,Effect::Numb)<=0)return false;
 auto& owed=m_owed[size_t(who)];
 if(opsHost()){if(int(std::ceil(owed))!=state(keys().owed[who]))owed=float(state(keys().owed[who]));owed=std::min(owed+amount,9999.f);setState(keys().owed[who],int(std::ceil(owed)));}
 else if((owed+=amount)>=1){net::NetHand h;h.kind=net::NetHand::Kind::Owe;h.reply=std::min(255,int(owed));owed-=float(h.reply);m_netHands.push_back(h);}   // our own fall, in our own world: the host keeps the bill
 return true;
}
float Game::sober(float health,float owed){return health<=10?health:std::max(10.f,health-owed);}
void Game::wearOff(int who){if(!seated(who))return;for(auto& e:keys().left)setState(e[who],0);setState(keys().owed[who],0);m_owed[size_t(who)]=0;}

void Game::updateGoods(float dt){
 if(m_titleScreen)return;
 const bool drunk=effectLeft(m_netSlot,Effect::Numb)>0&&!dead();
 // (Nobody's head is turned for them in a headset. That is not being drunk, that is being ill.)
 if(drunk&&!m_vrInputActive){const float t=m_elapsed;m_player.angle+=(std::cos(t*1.27f)*.075f+std::cos(t*.61f)*.05f)*dt;m_player.pitch+=std::cos(t*.93f)*5*dt;}
 if(m_wasDrunk&&!drunk&&!dead()){m_pickupNotice="IT WEARS OFF";m_pickupNoticeTime=2.5f;m_damageFlash=std::max(m_damageFlash,.7f);sound(Sound::Hurt,.6f,.8f);}
 m_wasDrunk=drunk;
 // The can wears out in the hand, and the hand is told: once when it starts to go, once when it has gone.
 const int quiet=suppressorLeft(m_netSlot);
 if(!dead()&&quiet<m_quietWas){if(quiet==10){m_pickupNotice="THE SUPPRESSOR IS GOING";m_pickupNoticeTime=2.5f;}
  else if(!quiet&&m_quietWas==1){m_pickupNotice="THE SUPPRESSOR IS SHOT OUT";m_pickupNoticeTime=2.5f;sound(Sound::LockerLatch,.4f,1.2f);}}
 m_quietWas=quiet;
 if(!opsHost())return;
 if(m_match)if(const int hard=hardness()+1;state(stateId("crew_difficulty"))!=hard)setState(stateId("crew_difficulty"),hard);
 for(int i=0;i<Seats;++i)for(int e=0;e<3;++e){
  const int left=state(keys().left[e][i]);auto& clock=m_effectClock[size_t(e)][size_t(i)];if(left<=0){clock=0;continue;}
  if(int(std::ceil(clock))!=left)clock=float(left);
  clock-=dt;const int now=std::max(0,int(std::ceil(clock)));if(now==left)continue;setState(keys().left[e][i],now);
  if(now||Effect(e)!=Effect::Numb)continue;
  const int owed=state(keys().owed[i]);setState(keys().owed[i],0);m_owed[size_t(i)]=0;if(owed>0)order({CrewOrder::Kind::Settle,i,m_level,{},float(owed)});}
 // They left, and their pockets went with them. The next one into that seat starts with their own.
 std::array<bool,Seats> here{};for(const auto& m:crew())if(!m.practice&&seated(m.id))here[size_t(m.id)]=true;
 for(int i=0;i<Seats;++i){if(m_seatTaken[size_t(i)]&&!here[size_t(i)]){wearOff(i);setState(quietKey(i),0);for(const auto* t:goods())if(goodsCarried(i,t->id))setState(bagState(i,t->id),0);}m_seatTaken[size_t(i)]=here[size_t(i)];}
}
void Game::effectLines(std::vector<OpsLine>& out)const{
 static constexpr const char* say[]{"WIRED","WELL FED","FEELING NO PAIN"};
 for(int e=0;e<3;++e)if(const int left=effectLeft(m_netSlot,Effect(e));left>0)out.push_back({std::string(say[e])+"  "+timeText(left),false});
}

// ----- Running out of breath -----
// Off unless a map asks for it (MULTIPLAYER stamina=, or one MAP on its own): everywhere else she can run for ever, and people have planned
// around that. False: she has to walk for a bit.
float Game::breathHere()const{const auto* map=m_world.mapData();const float own=map?map->definition.stamina:-1;return own>=0?own:m_customCampaign&&m_worldId==WorldId::Custom?m_customCampaign->multiplayer.stamina:0;}
// A swing of a pick costs about what a second and a half of running does. How fast the arm goes: a drink helps it, having no breath left does not.
float Game::swingCost(){
 if(const float base=breathHere();base>0&&!m_god){m_staminaRest=.6f;if(!m_winded&&(m_stamina=std::max(0.f,m_stamina-1.5f/(base*effectBy(m_netSlot,Effect::Fed))))<=0){m_winded=true;sound(Sound::VoxGasp2,.45f,1);}}
 return effectBy(m_netSlot,Effect::Fast)*(m_winded?.65f:1.f);
}
bool Game::spendStamina(bool running,float dt){
 const float base=breathHere();if(base<=0||m_god){m_stamina=1;m_winded=false;return true;}
 const float fed=effectBy(m_netSlot,Effect::Fed);const bool spending=running&&!m_winded&&length(m_velocity)>3.8f;
 if(spending){m_stamina=std::max(0.f,m_stamina-dt/(base*fed));m_staminaRest=.6f;if(m_stamina<=0){m_winded=true;sound(Sound::VoxGasp2,.45f,1);}}
 else if((m_staminaRest-=dt)<=0)m_stamina=std::min(1.f,m_stamina+dt*fed/6);
 if(m_winded&&m_stamina>=.3f)m_winded=false;
 return !m_winded;
}
}
