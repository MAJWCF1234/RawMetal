// The backpack (Stalker's shape): two large and two small weapon slots on the left, a grid of everything else with each
// thing at its own size in the middle, and what the chosen one is on the right. Weapons come from the engine's weapon
// table (Combat.h kWeapons: size class, weight, a line about it), so a new weapon is one row there and nothing here.
// Mouse (click, drag, double click), keys and pad all drive the same screen; Game::Inv holds the places, so the picture
// and the clicks cannot drift apart.
#include "Game.h"
#include <algorithm>
#include <cmath>
#include <fstream>
namespace retro {
namespace {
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
  InvItem it;it.key=FirstAmmoKey+int(def.id);it.count=n;it.w=it.h=1;it.weight=n*.02f;it.name=std::string(def.cycle.caliber)+" ROUNDS";it.text=std::string("Ammunition for the ")+def.label+".";items.push_back(it);});
 for(const auto& q:m_questItems){
  if(q.id==HandgunItem||q.id==MachinePistolItem||q.id==SniperItem)continue;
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
Game::InvRect Game::inventorySlotRect(int slot){
 if(slot<Inv::LargeSlots)return {Inv::SlotX,Inv::SlotY+slot*(Inv::SlotH+6),Inv::SlotW,Inv::SlotH};
 const int half=Inv::SlotW/2-2;return {Inv::SlotX+(slot-Inv::LargeSlots)*(half+4),Inv::SlotY+Inv::LargeSlots*(Inv::SlotH+6),half,Inv::SlotH};
}
Game::InvRect Game::inventoryRect(const InvItem& it){
 if(it.slot>=0)return inventorySlotRect(it.slot);
 if(it.cell<0)return {};
 return {Inv::GridX+it.cell%Inv::Cols*Inv::Cell,Inv::GridY+it.cell/Inv::Cols*Inv::Cell,it.w*Inv::Cell-2,it.h*Inv::Cell-2};
}
void Game::useItem(const InvItem& it){
 if(it.weapon){const WeaponId id=WeaponId(it.key-FirstWeaponKey);equipWeapon(it.held?WeaponId::Fists:id);return;}
 if(it.key==MedkitKey&&m_medkits>0&&m_player.health<100){--m_medkits;m_player.health=std::min(100.f,m_player.health+35);sound(Sound::Pickup,.6f);}
}
// One frame of the backpack. Arrows and stick move, click selects, drag moves, double click uses.
// The pointer is remembered because a pad (or a hand off the panel) lets go with no position.
void Game::updateInventory(const InputState& input){
 const auto items=inventoryItems();
 const bool down=input.fire,click=down&&!m_inventoryClick,release=!down&&m_inventoryClick;
 const bool use=(input.use||input.menuAccept)&&!m_inventoryUse;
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
 // Where the pointer last was: letting go may arrive without one (a pad, a hand off the panel).
 if(input.pointerX>=0){m_inv.lastX=input.pointerX;m_inv.lastY=input.pointerY;}
 const int px=input.pointerX>=0?input.pointerX:m_inv.lastX,py=input.pointerX>=0?input.pointerY:m_inv.lastY;
 auto inside=[&](const InvRect& r){return r.w>0&&px>=r.x&&px<r.x+r.w&&py>=r.y&&py<r.y+r.h;};
 if(click){
  if(inside({Inv::CloseX,Inv::CloseY,Inv::CloseW,Inv::CloseH})){m_inventoryOpen=false;m_suppressFire=true;m_inv.drag=-1;return;}
  if(inside({Inv::InfoX,Inv::UseY,Inv::InfoW,Inv::ButtonH})){useItem(items[size_t(m_inv.selected)]);return;}
  m_inv.drag=-1;
  for(int i=0;i<int(items.size());++i){const InvRect r=inventoryRect(items[size_t(i)]);if(!inside(r))continue;
   if(m_inv.selected==i&&m_inv.clickAge<30){useItem(items[size_t(i)]);m_inv.clickAge=100;return;}   // twice quickly: use it
   m_inv.selected=i;m_inv.clickAge=0;m_inv.drag=i;m_inv.grabX=(px-r.x)/Inv::Cell;m_inv.grabY=(py-r.y)/Inv::Cell;return;}
 }
 // Let go: onto a slot of its size it goes in the slot (the one there swaps out), onto the grid it goes there if it fits.
 if(release&&m_inv.drag>=0&&m_inv.drag<int(items.size())){const InvItem& it=items[size_t(m_inv.drag)];m_inv.drag=-1;
  if(it.weapon)for(int s=0;s<Inv::Slots;++s)if(inside(inventorySlotRect(s))&&(s>=Inv::LargeSlots)==it.smallArm){
   for(const auto& other:items)if(other.weapon&&other.slot==s&&&other!=&it){   // the one that was there takes the slot this left, or the grid
    setState(stateId(slotState(other.key)),it.slot>=0?it.slot+1:Stowed);}
   setState(stateId(slotState(it.key)),s+1);return;}
  if(px<Inv::GridX||py<Inv::GridY)return;
  const int cx=(px-Inv::GridX)/Inv::Cell-m_inv.grabX,cy=(py-Inv::GridY)/Inv::Cell-m_inv.grabY;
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
 check(find(QuestKey).first>=0&&find(QuestKey).second.name=="KEYCARD","a quest item is listed by name");
 check(find(FirstWeaponKey+int(WeaponId::Shotgun)).second.slot==0,"the shotgun sits in the first large slot");
 auto press=[&](int x,int y,bool held){InputState c{};c.fire=held;c.pointerX=x;c.pointerY=y;g.update(c,.02f);};
 const auto r=inventoryRect(find(MedkitKey).second);
 press(-1,-1,false);press(r.x+4,r.y+4,true);press(Inv::GridX+4*Inv::Cell+4,Inv::GridY+3*Inv::Cell+4,true);press(Inv::GridX+4*Inv::Cell+4,Inv::GridY+3*Inv::Cell+4,false);
 check(find(MedkitKey).second.cell==3*Inv::Cols+4,"drag moves it in the grid");
 {InputState e{};e.use=true;g.update(e,.02f);g.update({},.02f);}
 check(g.medkits()==1&&g.player().health==75,"first aid is used");
 {InputState e{};e.escape=true;g.update(e,.02f);}check(!g.inventoryOpen()&&!g.paused(),"Escape closes it");
 return passed;
}
}
