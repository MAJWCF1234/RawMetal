// Companions with a job to do: SCRIPT_ACTION SEND puts one on a spot and keeps it there, and the piece of a wrecked one
// that you carry about with you (CREATURE keeps=, mutter=).
#include "Game.h"
#include "../audio/NpcVoiceCatalog.h"
#include <cmath>
#include <map>
#include <string>

namespace retro {
namespace {
constexpr int Posted=4; // from here up, an orders= value means "where the script put it"; 1 to 3 are the player's
const DialogueNode* lineOf(const World& w,StateId id){if(const auto* map=w.mapData())for(const auto& node:map->dialogue)if(node.id==id)return &node;return nullptr;}
}
// What orders= holds is Posted plus which of this map's SENDs to him it was, so a load can put him back on it. It used to
// say only that he was posted somewhere, and he came back from a save at your heels with nobody on the crank.
void Game::postFollower(Enemy& e,const ScriptAction& action){
 e.ordered=true;e.order=std::uint8_t(SummonOrder::Guard);e.anchor=e.home=action.position;e.anchorZ=e.homeZ=action.z>-900?action.z:e.z;e.orderClock=0;
}
void Game::sendFollower(const ScriptAction& action){
 int which=0;bool found=false;
 for(const auto& event:m_scriptEvents)if(event.level==m_level&&!found)for(const auto& other:event.actions)if(other.type==ScriptAction::Type::Send&&other.text==action.text&&!found){
  if(other.id==action.id&&lengthSq(other.position-action.position)<.0001f)found=true;else ++which;}
 if(!found)which=0;
 for(auto& e:m_enemies){
  if(!e.companion()||!e.alive||e.sleeping()||!e.traits||!e.traits->orders||e.traits->display!=action.text)continue;
  e.moveOut(m_level);setState(e.traits->orders,Posted+which);postFollower(e,action);setState(action.id,0);return;
 }
}
void Game::updateSentFollowers(){
 std::map<std::string,int> counted;
 for(const auto& event:m_scriptEvents){if(event.level!=m_level)continue;
  for(const auto& action:event.actions){if(action.type!=ScriptAction::Type::Send)continue;
   bool there=false;const int which=counted[action.text]++;
   for(auto& e:m_enemies){
    if(!e.companion()||!e.alive||e.sleeping()||e.arrive>0||!e.traits||!e.traits->orders||e.traits->display!=action.text)continue;
    if(state(e.traits->orders)!=Posted+which)continue;
    if(e.order!=std::uint8_t(SummonOrder::Guard)||lengthSq(e.anchor-action.position)>.04f)postFollower(e,action);
    there=lengthSq(e.pos-action.position)<.75f*.75f;
    if(there){e.heading=action.amount;e.moving=false;}
   }
   if((state(action.id)!=0)!=there)setState(action.id,there?1:0);
  }}
}
void Game::updateKeptParts(float dt){
 // Whose is it? He may be hanging three rooms away by now.
 auto owner=[&](const std::vector<Enemy>& list,const World& w)->bool{
  for(const auto& e:list){
   if(!e.alive||!e.traits||e.traits->keeps.empty())continue;
   const StateId kept=stateId("kept_"+e.traits->keeps);if(!state(kept))continue;
   if(&list==&m_enemies&&length(m_player.pos-e.pos)<2.1f&&std::fabs(e.z-m_player.z)<2.6f){
    bool rest=true;const CreaturePart* mine=nullptr;
    for(const auto& part:e.traits->parts){if(part.name==e.traits->keeps)mine=&part;else rest&=state(part.state)!=0;}
    if(mine&&rest){setState(mine->state,1);setState(kept,0);soundAt(Sound::OneMetalBang,{e.pos.x,e.pos.y,e.z+1.2f},.55f,1.5f);return true;}
   }
   if(e.traits->mutter.empty())return true;
   m_mutterClock-=dt;if(m_mutterClock>0||talking())return true;
   const int from=e.originLevel>=0&&e.originLevel<chunkCount()?e.originLevel:-1;const World& home=from<0||from==m_level?(from<0?w:m_world):m_chunks[size_t(from)].world;
   const DialogueNode* node=lineOf(home,stateId(e.traits->mutter+std::to_string(++m_mutterLine)));
   if(!node&&m_mutterLine>1){m_mutterLine=1;node=lineOf(home,stateId(e.traits->mutter+"1"));}
   m_mutterClock=26.f+float((m_mutterLine*7)%13);if(!node)return true;
   showMessage(node->speaker+": "+node->line,4,e.traits->mutter+std::to_string(m_mutterLine));
   // Small, but it is a voice in a quiet place, and you are the one holding it.
   SoundEvent heard{Sound::OneMetalBang,m_player.pos,.05f,1.6f,true,9,m_player.z+1.f};heard.aiRadius=9;m_sounds.push_back(heard);
   return true;
  }
  return false;};
 if(owner(m_enemies,m_world))return;
 for(int level=0;level<chunkCount();++level)if(level!=m_level&&owner(m_chunks[size_t(level)].enemies,m_chunks[size_t(level)].world))return;
}
}
