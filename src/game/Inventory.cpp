// The backpack (Stalker's shape): two large and two small weapon slots on the left, a grid of everything else with each
// thing at its own size in the middle, and what the chosen one is on the right. Weapons come from the engine's weapon
// table (Combat.h kWeapons: size class, weight, a line about it), so a new weapon is one row there and nothing here.
// The boxes you see and the boxes you click come from the same numbers (Game::Inv).
// Keep it that way. Two copies would disagree by Tuesday.
#include "Game.h"
#include <algorithm>
#include <cmath>
#include <fstream>
namespace retro {
namespace {
constexpr int GoodKey=101;   // something to use up, under its item name like the other quest things
constexpr int FirstWeaponKey=1000,FirstAmmoKey=2000,MedkitKey=2,QuestKey=100;
std::string placeState(const Game::InvItem& it){
 if(it.quest)return "inv_cell_q"+std::to_string(it.quest);
 return (it.weapon?"inv_cell_w":"inv_cell_")+std::to_string(it.key);
}
std::string slotState(int key){return "inv_slot_"+std::to_string(key);}
constexpr int Stowed=9;   // the stored value for "carried in the grid, not in a slot"
}

// Everything you carry, as one list, each with a slot or a place in the grid.
// Weapons come from kWeapons so a new gun needs no change here. If you find yourself adding
// a case for a weapon in this file, stop and add a row to the table instead.
std::vector<Game::InvItem> Game::inventoryItems()const{
 std::vector<InvItem> items;
 auto weapons=[&](auto&& each){for(const auto& def:kWeapons)if(def.id!=WeaponId::Fists&&ownsWeapon(def.id))each(def);};
 weapons([&](const WeaponDef& def){
  InvItem it;it.key=FirstWeaponKey+int(def.id);it.weapon=true;it.smallArm=def.smallArm;it.w=def.smallArm?2:5;it.h=2;it.name=def.label;it.text=def.blurb;it.weight=def.kilograms;
  it.held=m_weaponEquipped&&m_equippedWeapon==def.id;items.push_back(it);});
 if(m_medkits>0){InvItem it;it.key=MedkitKey;it.w=it.h=2;it.count=m_medkits;it.weight=.8f*m_medkits;it.name="FIRST AID KIT";it.text="Dressings and a stimulant. Gives back 35 health.";items.push_back(it);}
 weapons([&](const WeaponDef& def){
  const int n=m_player.pool(def.id).total;if(n<=0)return;
  InvItem it;it.key=FirstAmmoKey+int(def.id);it.count=n;it.w=it.h=1;it.weight=n*.02f;it.name=std::string(def.cycle.caliber)+" ROUNDS";it.text=std::string("For the ")+def.label+". Total includes loaded rounds.";items.push_back(it);});
 for(const auto* t:goods()){const int n=goodsCarried(m_netSlot,t->id)+questItemCount(t->id);if(n<=0)continue;
  InvItem it;it.key=GoodKey;it.quest=t->id;it.count=n;it.w=it.h=1;it.weight=t->weight*n;it.name=t->name;it.text=t->text;it.look=t->look;it.verb=t->mends&&crewRule()?"":t->verb.empty()?"USE":t->verb;items.push_back(it);}
 for(const auto& q:m_questItems){
  if(q.id==HandgunItem||q.id==MachinePistolItem||q.id==SniperItem)continue;
  if(const auto* t=itemText(q.id);t&&t->use())continue;   // up there already, with the bought ones
  InvItem it;it.key=QuestKey;it.quest=q.id;it.count=q.count;it.w=it.h=1;it.weight=.1f*q.count;it.name=questItemName(q.id);it.text="Kept for the job it belongs to.";
  for(int level=0;level<chunkCount();++level){const World& w=level==m_level?m_world:m_chunks[size_t(level)].world;
   if(const auto* map=w.mapData())for(const auto& t:map->itemTexts)if(t.id==q.id){it.name=t.name;it.text=t.text;it.weight=t.weight*q.count;}}
  items.push_back(it);}
 // Slots: where the player put each weapon (kept in a state, so a save has it), else the first free slot of its class;
 // what finds none rides in the grid.
 std::array<bool,Inv::Slots> taken{};
 auto classOf=[](const InvItem& it,int slot){return (slot>=Inv::LargeSlots)==it.smallArm;};
 for(auto& it:items){if(!it.weapon)continue;const int kept=state(slotState(it.key));if(kept>=1&&kept<=Inv::Slots&&classOf(it,kept-1)&&!taken[size_t(kept-1)]){it.slot=kept-1;taken[size_t(kept-1)]=true;}}
 for(auto& it:items){if(!it.weapon||it.slot>=0||state(slotState(it.key))==Stowed)continue;
  for(int s=0;s<Inv::Slots;++s)if(!taken[size_t(s)]&&classOf(it,s)){it.slot=s;taken[size_t(s)]=true;break;}}
 // Places in the grid: where the player last put each, else the first room that takes it.
 std::array<bool,Inv::Cols*Inv::Rows> used{};
 auto fits=[&](int cell,int w,int h){const int x=cell%Inv::Cols,y=cell/Inv::Cols;if(cell<0||x+w>Inv::Cols||y+h>Inv::Rows)return false;
  for(int dy=0;dy<h;++dy)for(int dx=0;dx<w;++dx)if(used[size_t((y+dy)*Inv::Cols+x+dx)])return false;return true;};
 auto take=[&](InvItem& it,int cell){it.cell=cell;for(int dy=0;dy<it.h;++dy)for(int dx=0;dx<it.w;++dx)used[size_t((cell/Inv::Cols+dy)*Inv::Cols+cell%Inv::Cols+dx)]=true;};
 for(auto& it:items){if(it.slot>=0)continue;const int kept=state(placeState(it))-1;if(kept>=0&&fits(kept,it.w,it.h))take(it,kept);}
 for(auto& it:items){if(it.slot>=0||it.cell>=0)continue;for(int cell=0;cell<Inv::Cols*Inv::Rows;++cell)if(fits(cell,it.w,it.h)){take(it,cell);break;}}
 return items;
}
Game::InvRect Game::inventorySlotRect(int slot){return {Inv::SlotX,Inv::SlotY+slot*(Inv::SlotH+Inv::SlotGap),Inv::SlotW,Inv::SlotH};}
Game::InvRect Game::inventoryRect(const InvItem& it){
 if(it.slot>=0)return inventorySlotRect(it.slot);
 if(it.cell<0)return {};
 return {Inv::GridX+1+it.cell%Inv::Cols*Inv::Cell,Inv::GridY+1+it.cell/Inv::Cols*Inv::Cell,it.w*Inv::Cell-4,it.h*Inv::Cell-4};
}
// ----- Handing things over -----
// Within arm's reach of each other, near enough. What goes across is what is in the grid; the guns stay on their owners.
int Game::mateNear()const{
 if(!m_match||m_matchView.mode!=net::Mode::Coop)return -1;int best=-1;float near=3.f;
 for(const auto& r:m_remotePlayers){if(!r.alive||std::fabs(r.position.z-m_player.z)>1.6f)continue;if(const float d=length(Vec2{r.position.x,r.position.y}-m_player.pos);d<near){near=d;best=r.slot;}}
 return best;
}
bool Game::canGive(const InvItem& it)const{return !it.weapon&&it.count>0&&(it.key==GoodKey||it.key==QuestKey||it.key==MedkitKey||it.key>=FirstAmmoKey)&&!(it.key==QuestKey&&it.quest==Flashlight)&&mateNear()>=0;}
void Game::giveItem(const InvItem& it){
 if(!canGive(it))return;net::NetHand h;h.kind=net::NetHand::Kind::Give;h.actor=mateNear();h.reply=1;
 if(it.key==MedkitKey){h.level=2;--m_medkits;}
 else if(it.key==QuestKey||it.key==GoodKey){h.node=it.quest;if(!takeQuestItem(it.quest,1)){if(it.key==QuestKey)return;h.level=1;}}
 else{const WeaponId id=WeaponId(it.key-FirstAmmoKey);auto& pool=m_player.pool(id);h.level=3;h.node=std::uint32_t(id);h.reply=std::min(pool.total,std::max(1,playerWeaponDef(id).cycle.pickupAmount));
  pool.total-=h.reply;pool.loaded=std::min(pool.loaded,pool.total);}
 m_netHands.push_back(h);sound(Sound::Pickup,.45f,.85f);
}
void Game::receiveGift(int what,StateId id,int n,const std::string& from){
 n=std::clamp(n,1,99);std::string name;
 if(what==2){m_medkits+=n;name="FIRST AID KIT";}
 else if(what==3){if(id<1||id>4)return;auto& pool=m_player.pool(WeaponId(id));pool.total+=n;name=std::string(playerWeaponDef(WeaponId(id)).cycle.caliber)+" x "+std::to_string(n);}
 else{if(!id)return;if(what==0)giveQuestItem(id,n);if(const auto* t=itemText(id))name=t->name;else name=questItemName(id);}
 for(auto& c:name)c=char(std::toupper(static_cast<unsigned char>(c)));
 std::string who=from;for(auto& c:who)c=char(std::toupper(static_cast<unsigned char>(c)));
 m_pickupNotice=who.empty()?name+" / NOBODY TOOK IT":who+" GAVE YOU "+name;m_pickupNoticeTime=3;sound(Sound::Pickup,.6f);
}
void Game::useItem(const InvItem& it){
 if(it.weapon){const WeaponId id=WeaponId(it.key-FirstWeaponKey);equipWeapon(it.held?WeaponId::Fists:id);return;}
 if(it.key==GoodKey){if(it.verb.empty()){m_pickupNotice="FOR WHOEVER IS BLEEDING";m_pickupNoticeTime=2;}else useGood(it.quest);return;}
 if(it.key==MedkitKey&&crewRule()){m_pickupNotice="MEDKITS ARE FOR TEAMMATES";m_pickupNoticeTime=2;return;}
 if(it.key==MedkitKey&&m_medkits>0&&m_player.health<100){
  if(m_netScriptsOff){net::NetHand h;h.kind=net::NetHand::Kind::Mend;h.actor=m_netSlot;m_netHands.push_back(h);}   // the host keeps our health: tell it, or the next hit takes the lot back
  --m_medkits;m_player.health=std::min(100.f,m_player.health+35);sound(Sound::Pickup,.6f);}
}
// Where a dragged thing would land: its top-left cell, the nearest to where its picture is (field.js placeHere),
// kept inside the grid while the pointer is over it.
void Game::inventoryLanding(const InvItem& it,int px,int py,int grabX,int grabY,int& cx,int& cy){
 const float X=float(px-Inv::GridX)/Inv::Cell,Y=float(py-Inv::GridY)/Inv::Cell;
 cx=int(std::floor(X-float(grabX)/Inv::Cell+.5f));cy=int(std::floor(Y-float(grabY)/Inv::Cell+.5f));
 if(X>=0&&X<Inv::Cols&&Y>=0&&Y<Inv::Rows){cx=std::clamp(cx,0,Inv::Cols-it.w);cy=std::clamp(cy,0,Inv::Rows-it.h);}
}
Game::InvDrag Game::inventoryDrag()const{
 InvDrag d;if(!m_inventoryOpen||m_inv.drag<0||!m_inv.moved||m_inv.lastX<0)return d;
 const auto items=inventoryItems();if(m_inv.drag>=int(items.size()))return d;const InvItem& it=items[size_t(m_inv.drag)];
 d.item=m_inv.drag;d.x=m_inv.lastX;d.y=m_inv.lastY;d.grabX=m_inv.grabX;d.grabY=m_inv.grabY;
 auto in=[&](const InvRect& r){return d.x>=r.x&&d.x<r.x+r.w&&d.y>=r.y&&d.y<r.y+r.h;};
 if(it.weapon)for(int s=0;s<Inv::Slots;++s)if(in(inventorySlotRect(s))&&(s>=Inv::LargeSlots)==it.smallArm)d.slot=s;
 inventoryLanding(it,d.x,d.y,d.grabX,d.grabY,d.cellX,d.cellY);
 if(d.cellX>=0&&d.cellY>=0&&d.cellX+it.w<=Inv::Cols&&d.cellY+it.h<=Inv::Rows){d.fits=true;
  for(const auto& other:items){if(&other==&it||other.slot>=0||other.cell<0)continue;const int ox=other.cell%Inv::Cols,oy=other.cell/Inv::Cols;
   if(d.cellX<ox+other.w&&ox<d.cellX+it.w&&d.cellY<oy+other.h&&oy<d.cellY+it.h)d.fits=false;}}
 else d.cellX=d.cellY=-1;
 return d;
}
// One frame of the backpack. Arrows and stick move, click selects, drag moves, double click uses.
// The pointer is remembered because a pad (or a hand off the panel) lets go with no position.
void Game::updateInventory(const InputState& input){
 const auto items=inventoryItems();
 const bool down=input.fire,click=down&&!m_inventoryClick,release=!down&&m_inventoryClick;
 const bool use=(input.use||input.menuAccept)&&!m_inventoryUse,give=input.reload&&!m_inv.previous.reload;
 m_inventoryClick=down;m_inventoryUse=input.use||input.menuAccept;m_inv.clickAge+=1;
 if(items.empty())return;
 m_inv.selected=std::clamp(m_inv.selected,0,int(items.size())-1);
 // Arrows and the pad's stick: to the nearest thing that way on the screen.
 const int dx=int(input.menuRight&&!m_inv.previous.menuRight)-int(input.menuLeft&&!m_inv.previous.menuLeft);
 const int dy=int(input.menuDown&&!m_inv.previous.menuDown)-int(input.menuUp&&!m_inv.previous.menuUp);
 m_inv.previous=input;
 if(dx||dy){const InvRect from=inventoryRect(items[size_t(m_inv.selected)]);int best=-1;float score=1e9f;
  for(int i=0;i<int(items.size());++i){if(i==m_inv.selected)continue;const InvRect r=inventoryRect(items[size_t(i)]);
   const float ax=float(r.x+r.w/2-from.x-from.w/2),ay=float(r.y+r.h/2-from.y-from.h/2),along=ax*dx+ay*dy,across=std::fabs(ax*dy)+std::fabs(ay*dx);
   if(along<=1)continue;if(along+across*2<score){score=along+across*2;best=i;}}
  if(best>=0){m_inv.selected=best;sound(Sound::Exit,.12f,1.6f);}}
 if(use)useItem(items[size_t(m_inv.selected)]);
 if(give){giveItem(items[size_t(m_inv.selected)]);return;}
 // Where the pointer last was: letting go may arrive without one (a pad, a hand off the panel).
 if(input.pointerX>=0){m_inv.lastX=Inv::study(input.pointerX);m_inv.lastY=Inv::study(input.pointerY);}
 const int px=input.pointerX>=0?Inv::study(input.pointerX):m_inv.lastX,py=input.pointerX>=0?Inv::study(input.pointerY):m_inv.lastY;
 auto inside=[&](const InvRect& r){return r.w>0&&px>=r.x&&px<r.x+r.w&&py>=r.y&&py<r.y+r.h;};
 if(click){
  if(inside({Inv::CloseX,Inv::CloseY,Inv::CloseW,Inv::CloseH})){m_inventoryOpen=false;m_suppressFire=true;m_inv.drag=-1;return;}
  if(inside({Inv::UseX,Inv::UseY,Inv::UseW,Inv::ButtonH})){useItem(items[size_t(m_inv.selected)]);return;}
  if(const auto& it=items[size_t(m_inv.selected)];canGive(it)&&inside({Inv::StowX,Inv::UseY,Inv::StowW,Inv::ButtonH})){giveItem(it);return;}
  // STOW: a gun off its mount and into the pack (and out of the hand, if it was in it).
  if(const auto& it=items[size_t(m_inv.selected)];it.weapon&&it.slot>=0&&inside({Inv::StowX,Inv::UseY,Inv::StowW,Inv::ButtonH})){
   if(it.held)equipWeapon(WeaponId::Fists);setState(stateId(slotState(it.key)),Stowed);return;}
  m_inv.drag=-1;
  for(int i=0;i<int(items.size());++i){const InvRect r=inventoryRect(items[size_t(i)]);if(!inside(r))continue;
   if(m_inv.selected==i&&m_inv.clickAge<30){useItem(items[size_t(i)]);m_inv.clickAge=100;return;}   // twice quickly: use it
   m_inv.selected=i;m_inv.clickAge=0;m_inv.drag=i;m_inv.grabX=px-r.x;m_inv.grabY=py-r.y;m_inv.downX=px;m_inv.downY=py;m_inv.moved=false;return;}
 }
 // Five study pixels of travel and it is a drag, not a click (field.js).
 if(down&&m_inv.drag>=0&&std::hypot(float(px-m_inv.downX),float(py-m_inv.downY))>=5)m_inv.moved=true;
 // Let go: onto a slot of its size it goes in the slot (the one there swaps out), onto the grid it goes there if it fits.
 if(release&&m_inv.drag>=0&&m_inv.drag<int(items.size())){const InvItem& it=items[size_t(m_inv.drag)];m_inv.drag=-1;
  if(it.weapon)for(int s=0;s<Inv::Slots;++s)if(inside(inventorySlotRect(s))&&(s>=Inv::LargeSlots)==it.smallArm){
   for(const auto& other:items)if(other.weapon&&other.slot==s&&&other!=&it){   // the one that was there takes the slot this left, or the grid
    setState(stateId(slotState(other.key)),it.slot>=0?it.slot+1:Stowed);}
   setState(stateId(slotState(it.key)),s+1);return;}
  if(px<Inv::GridX||py<Inv::GridY)return;
  int cx=0,cy=0;inventoryLanding(it,px,py,m_inv.grabX,m_inv.grabY,cx,cy);
  if(cx<0||cy<0||cx+it.w>Inv::Cols||cy+it.h>Inv::Rows)return;
  for(const auto& other:items){if(&other==&it||other.slot>=0||other.cell<0)continue;const int ox=other.cell%Inv::Cols,oy=other.cell/Inv::Cols;
   if(cx<ox+other.w&&ox<cx+it.w&&cy<oy+other.h&&oy<cy+it.h)return;}
  if(it.weapon)setState(stateId(slotState(it.key)),Stowed);
  setState(stateId(placeState(it)),cy*Inv::Cols+cx+1);}
}
bool Game::testInventory(){
 std::ofstream report("inventory-test.txt");bool passed=true;
 auto check=[&](bool ok,const char* what){report<<(ok?"PASS ":"FAIL ")<<what<<'\n';passed&=ok;};
 auto g=validationScene(Enemy::Kind::Huntsman);InputState i{};i.inventory=true;g.update(i,.02f);
 check(g.inventoryOpen(),"opens");auto pos=g.player().pos;
 g.update(i,.02f);i={};i.forward=true;i.mouseDx=100;g.update(i,.02f);check(length(g.player().pos-pos)==0,"the world holds still");
 g.m_medkits=2;g.m_player.health=40;g.giveQuestItem(stateId("keycard"),1);
 auto find=[&](int key){const auto items=g.inventoryItems();for(int n=0;n<int(items.size());++n)if(items[size_t(n)].key==key)return std::pair{n,items[size_t(n)]};return std::pair{-1,InvItem{}};};
 {auto& pool=g.m_player.pool(WeaponId::Shotgun);const auto saved=pool;
  for(int loaded:{0,4,6}){
   pool={6,loaded};const auto ammo=find(FirstAmmoKey+int(WeaponId::Shotgun)).second;
   const auto hud=g.hudAmmo();
   check(ammo.count==6&&hud.shown&&hud.loaded==loaded&&hud.reserve==6-loaded&&ammo.count==hud.loaded+hud.reserve,
         "pack total includes loaded shells, HUD reserve excludes them");
  }
  pool=saved;}
 check(find(QuestKey).first>=0&&find(QuestKey).second.name=="KEYCARD","a quest item is listed by name");
 check(find(FirstWeaponKey+int(WeaponId::Shotgun)).second.slot==0,"the shotgun sits in the first large slot");
 auto press=[&](int x,int y,bool held){InputState c{};c.fire=held;c.pointerX=x;c.pointerY=y;g.update(c,.02f);};
 const auto r=inventoryRect(find(MedkitKey).second);
 press(-1,-1,false);press(Inv::pointer(r.x+8),Inv::pointer(r.y+8),true);press(Inv::pointer(Inv::GridX+4*Inv::Cell+8),Inv::pointer(Inv::GridY+3*Inv::Cell+8),true);press(Inv::pointer(Inv::GridX+4*Inv::Cell+8),Inv::pointer(Inv::GridY+3*Inv::Cell+8),false);
 check(find(MedkitKey).second.cell==3*Inv::Cols+4,"drag moves it in the grid");
 {InputState e{};e.use=true;g.update(e,.02f);g.update({},.02f);}
 check(g.medkits()==1&&g.player().health==75,"first aid is used");
 {InputState e{};e.escape=true;g.update(e,.02f);}check(!g.inventoryOpen()&&!g.paused(),"Escape closes it");
 return passed;
}
}
