// Squads that change sides, and conversations with choices.
//
// A squad's stance lives in a state its actors share (ActorAiConfig::stance):
// hostile, a truce, or allied with the player. Every hostility test in the AI
// asks npcFaction(), so a stance changes who a squad shoots, who it covers and
// whom it reports, the same way for every chunk and campaign.
//
// A truce holds while the player keeps the peace: a shot at one of them ends
// it at once, and a gun held on a man warns him and then ends it. An ally
// forgives one stray hit with a warning; the second turns the squad.
//
// Actors with ActorTrack::talk open a conversation on E: the speaker's line,
// then up to four replies that may need or set states and change the
// speaker's squad stance.
#include "../../Game.h"
#include <algorithm>
#include <cmath>
#include <fstream>

namespace retro {
namespace {
constexpr float TalkRange=2.4f;
// A gun on a truce: the warning after this long, the truce gone after the longer.
constexpr int AimWarnMs=1200,AimBreakMs=4500;
// An ally's second stray hit within this window turns the squad.
constexpr int AllyForgiveMs=20000;
}

SquadStance Game::npcStance(const ActorTrack& track)const{
 if(!track.ai.stance)return SquadStance::Declared;
 int value=state(track.ai.stance);return value>=0&&value<=3?SquadStance(value):SquadStance::Declared;
}
AiFaction Game::npcFaction(const ActorTrack& track)const{
 // The console's `ally`/`enemy` on one man (Summon.cpp) outranks his squad's stance.
 for(const auto&[who,faction]:m_factionOverrides)if(who==&track)return faction;
 AiFaction declared=actorFaction(track);
 switch(npcStance(track)){
  case SquadStance::Hostile:return declared==AiFaction::Creature?declared:AiFaction::Raider;
  case SquadStance::Truce:return declared==AiFaction::Creature?declared:AiFaction::Wary;
  case SquadStance::Ally:return declared==AiFaction::Creature?declared:AiFaction::Facility;
  default:return declared;
 }
}
void Game::setSquadStance(size_t actor,SquadStance stance){
 if(actor>=m_friendlyActors.size())return;const auto&track=m_friendlyActors[actor].track();if(!track.ai.stance)return;
 SquadStance old=npcStance(track);setState(track.ai.stance,int(stance));
 for(size_t i=0;i<m_friendlyActors.size();++i)if(m_friendlyActors[i].track().ai.stance==track.ai.stance)
  for(const char*field:{"stance_aim_ms","stance_warned","stance_strike_ms"})setState(friendlyKey(i,field),0);
 if(old!=SquadStance::Hostile&&stance==SquadStance::Hostile)npcVoice(actor,NpcVoiceCue::Betrayed);
 if(m_talk.actor>=0&&m_friendlyActors[size_t(m_talk.actor)].track().ai.stance==track.ai.stance&&stance==SquadStance::Hostile)closeDialogue();
}
int Game::squadMood(size_t actor)const{
 if(actor>=m_friendlyActors.size())return 1;const auto&track=m_friendlyActors[actor].track();
 int members=0,down=0;
 for(size_t i=0;i<m_friendlyActors.size();++i){const auto&t=m_friendlyActors[i].track();
  if(i!=actor&&(!track.ai.squad||t.ai.squad!=track.ai.squad))continue;++members;
  if((t.deadState&&state(t.deadState))||npcIncapacitated(i))++down;}
 bool hurt=track.health&&state(track.damageState)*2>=track.health;
 if(members>1&&down*2>=members)return 3;
 return down||hurt?2:1;
}
void Game::stanceStruck(size_t actor,AiTargetRef attacker){
 if(attacker.kind!=ShotKind::Player||actor>=m_friendlyActors.size())return;
 const auto&track=m_friendlyActors[actor].track();
 switch(npcStance(track)){
  case SquadStance::Truce:setSquadStance(actor,SquadStance::Hostile);break;
  case SquadStance::Ally:
   if(state(friendlyKey(actor,"stance_strike_ms"))>0)setSquadStance(actor,SquadStance::Hostile);
   else{for(size_t i=0;i<m_friendlyActors.size();++i)if(m_friendlyActors[i].track().ai.stance==track.ai.stance)setState(friendlyKey(i,"stance_strike_ms"),AllyForgiveMs);npcVoice(actor,NpcVoiceCue::Warn);}
   break;
  default:break;
 }
}
void Game::updateStances(float dt){
 int ms=std::max(0,int(std::round(dt*1000)));
 const bool armed=equippedWeapon()!=WeaponId::Fists;
 const Vec2 forward{std::cos(m_player.angle),std::sin(m_player.angle)};
 for(size_t i=0;i<m_friendlyActors.size();++i){const auto&npc=m_friendlyActors[i];const auto&track=npc.track();if(!track.ai.stance)continue;
  if(int strike=state(friendlyKey(i,"stance_strike_ms")))setState(friendlyKey(i,"stance_strike_ms"),std::max(0,strike-ms));
  if(npcStance(track)!=SquadStance::Truce||!autonomousActor(track)||!chunkResident(npc.level)||(track.deadState&&state(track.deadState))||npcIncapacitated(i))continue;
  // A gun held on him: inside 10 m, within a few degrees of his chest, nothing in between.
  Vec2 at=npc.pose.position+chunkOffset(npc.level)-chunkOffset(m_level),delta=at-m_player.pos;float distance=length(delta);
  bool covered=false;
  if(armed&&!talking()&&distance>.3f&&distance<10.f){
   float across=std::fabs(delta.x*forward.y-delta.y*forward.x),along=delta.x*forward.x+delta.y*forward.y;
   Point3 eye{m_player.pos.x+chunkOffset(m_level).x,m_player.pos.y+chunkOffset(m_level).y,m_player.z+m_player.eye};
   Point3 chest{at.x+chunkOffset(m_level).x,at.y+chunkOffset(m_level).y,npc.pose.z+track.scale*.7f};
   covered=along>0&&across<std::max(.35f,along*.07f)&&friendlyRayClear(eye,chest);
  }
  int aimed=state(friendlyKey(i,"stance_aim_ms"));aimed=covered?aimed+ms:std::max(0,aimed-ms*2);setState(friendlyKey(i,"stance_aim_ms"),aimed);
  if(aimed>=AimWarnMs&&!state(friendlyKey(i,"stance_warned"))){setState(friendlyKey(i,"stance_warned"),1);npcVoice(i,NpcVoiceCue::Warn);}
  if(!aimed)setState(friendlyKey(i,"stance_warned"),0);
  if(aimed>=AimBreakMs)setSquadStance(i,SquadStance::Hostile);
 }
}

// --- Conversations ---------------------------------------------------------------------
int Game::nearbyTalker()const{
 int best=-1;float nearest=TalkRange;Vec2 forward{std::cos(m_player.angle),std::sin(m_player.angle)};
 for(size_t i=0;i<m_friendlyActors.size();++i){const auto&npc=m_friendlyActors[i];const auto&track=npc.track();
  if(!track.talk||!autonomousActor(track)||!chunkResident(npc.level)||npcIncapacitated(i)||npc.pose.clip==4||(track.deadState&&state(track.deadState)))continue;
  if(factionsHostile(npcFaction(track),AiFaction::Player))continue;
  if(track.ai.mode==ActorAiMode::Guard&&guardState(i)==GuardState::Alert)continue;
  Vec2 at=npc.pose.position+chunkOffset(npc.level)-chunkOffset(m_level),delta=at-m_player.pos;float distance=length(delta);
  if(distance>=nearest||std::fabs(npc.pose.z-m_player.z)>1.2f)continue;
  if(distance>.4f&&(delta.x*forward.x+delta.y*forward.y)<distance*.6f)continue;
  Point3 eye{m_player.pos.x+chunkOffset(m_level).x,m_player.pos.y+chunkOffset(m_level).y,m_player.z+m_player.eye};
  if(!friendlyRayClear(eye,{at.x+chunkOffset(m_level).x,at.y+chunkOffset(m_level).y,npc.pose.z+track.scale*.85f}))continue;
  nearest=distance;best=int(i);
 }
 return best;
}
const DialogueNode* Game::dialogueNode()const{
 if(!talking())return nullptr;
 if(m_talk.creature>=0){   // its lines live on the map it was placed on, wherever it has followed to
  if(size_t(m_talk.creature)>=m_enemies.size())return nullptr;const auto&e=m_enemies[size_t(m_talk.creature)];
  const int home=e.originLevel>=0?e.originLevel:m_level;const World&w=home==m_level?m_world:m_chunks[size_t(home)].world;
  if(const auto*map=w.mapData())for(const auto&node:map->dialogue)if(node.id==m_talk.node)return &node;
  return nullptr;}
 const auto&npc=m_friendlyActors[size_t(m_talk.actor)];
 for(const auto&node:npc.definition->dialogue)if(node.id==m_talk.node)return &node;
 return nullptr;
}
std::vector<int> Game::dialogueReplies()const{
 std::vector<int> shown;const auto*node=dialogueNode();if(!node)return shown;
 for(size_t i=0;i<node->replies.size();++i){const auto&reply=node->replies[i];
  if(reply.require&&state(reply.require)<reply.requireValue)continue;
  if(reply.hide&&state(reply.hide))continue;
  if(shown.size()<size_t(m_talk.creature>=0?8:4))shown.push_back(int(i));}
 return shown;
}
std::optional<Game::DialogueView> Game::dialogueView()const{
 const auto*node=dialogueNode();if(!node)return std::nullopt;
 DialogueView view{node->speaker,node->line,{},m_talk.selected,m_talk.age};
 for(int i:dialogueReplies())view.replies.push_back(node->replies[size_t(i)].text);
 // A line with nothing to answer is closed with E: show that as the reply.
 if(view.replies.empty())view.replies.push_back("[Leave]");
 if(m_talk.creature>=0){const auto&e=m_enemies[size_t(m_talk.creature)];view.floating=true;view.at={e.pos.x,e.pos.y,e.bodyTop()};}
 else if(m_talk.actor>=0&&size_t(m_talk.actor)<m_friendlyActors.size()){const auto& npc=m_friendlyActors[size_t(m_talk.actor)];
  const Vec2 p=npc.pose.position+chunkOffset(npc.level)-chunkOffset(m_level);view.floating=true;view.at={p.x,p.y,npc.pose.z+friendlyHullHeight(size_t(m_talk.actor),npc.track())};}
 return view;
}
Game::DialogueCard Game::dialogueCard()const{
 DialogueCard card;const auto talk=dialogueView();if(!talk)return card;
 card.count=int(talk->replies.size());
 {std::string line,word;for(char ch:talk->line+' '){if(ch!=' '){word+=ch;continue;}if(word.empty())continue;const std::string next=line.empty()?word:line+' '+word;
   if(!line.empty()&&next.size()>size_t(DialogueCard::LineChars)){card.lines.push_back(line);line=word;}else line=next;word.clear();}
  if(!line.empty())card.lines.push_back(line);if(card.lines.size()>4){card.lines.resize(4);card.lines.back()+="...";}}
 card.rowsY=DialogueCard::Top+int(card.lines.size())*DialogueCard::LineH+DialogueCard::Gap;   // from the card's top, for now
 // The renderer's own lens (RemotePlayers' name tags do the same sum): 1.3 across, so focal is .65 of the width.
 const Player v=view();
 const float cy=std::cos(v.angle),sy=std::sin(v.angle),cp=std::cos(v.pitch/140.f),sp=std::sin(v.pitch/140.f),focal=1600.f*.65f;
 const Point3 eye{v.pos.x,v.pos.y,v.z+v.eye},forward{cy*cp,sy*cp,sp},right{-sy,cy,0},up{-cy*sp,-sy*sp,cp},d=talk->at-eye;
 const float depth=d.x*forward.x+d.y*forward.y+d.z*forward.z;
 if(talk->floating&&depth>.3f&&!m_vrInputActive){   // in VR the card rides its own overlay to the speaker
 card.headX=int(800+(d.x*right.x+d.y*right.y+d.z*right.z)/depth*focal);card.headY=int(450-(d.x*up.x+d.y*up.y+d.z*up.z)/depth*focal);
  card.onScreen=card.headX>-80&&card.headX<1680&&card.headY>-80&&card.headY<980;}
 if(card.onScreen){card.x=card.headX<820?card.headX+120:card.headX-120-DialogueCard::Width;card.y=card.headY-90;}else{card.x=900;card.y=240;}
 const int h=card.rowsY+card.count*DialogueCard::Step+12;
 card.x=std::clamp(card.x,60,1600-60-DialogueCard::Width);card.y=std::clamp(card.y,100,std::max(100,770-h));card.rowsY+=card.y;
 return card;
}
// The voiced take for a line: the catalog clip its record names, or, when it names none, the clip
// catalogued under the node's own state name, so a line voices itself once its take is baked.
static int dialogueVoiceClip(const DialogueNode& node){
 if(!node.voice.empty()){for(size_t clip=0;clip<NpcVoiceClips.size();++clip)if(node.voice==NpcVoiceClips[clip].line)return int(clip);return -1;}
 static const auto byName=[]{std::vector<StateId> ids(NpcVoiceClips.size());for(size_t clip=0;clip<ids.size();++clip)ids[clip]=*NpcVoiceClips[clip].line?stateId(NpcVoiceClips[clip].line):0;return ids;}();
 for(size_t clip=0;clip<byName.size();++clip)if(byName[clip]&&byName[clip]==node.id)return int(clip);
 return -1;
}
// Play a recorded line from a spot in this map. Silently does nothing if the line isn't baked.
float Game::speakLine(std::string_view line,Point3 at){
 for(size_t clip=0;clip<NpcVoiceClips.size();++clip)if(line==NpcVoiceClips[clip].line){
  std::erase_if(m_sounds,[&](const auto&event){return event.speech>=0&&event.speaker==100000;});
  m_sounds.push_back({Sound::WorkerDying,{at.x,at.y},.95f,1,true,22,at.z,int(clip),100000,3});return NpcVoiceClips[clip].seconds;}
 return 0;
}
// The ally in front of you that you can talk to, or -1.
int Game::nearbyTalkingCreature()const{
 int best=-1;float nearest=TalkRange+.4f;const Vec2 forward{std::cos(m_player.angle),std::sin(m_player.angle)};
 for(size_t i=0;i<m_enemies.size();++i){const auto&e=m_enemies[i];
  if(!e.alive||e.sleeping()||!e.traits||!e.traits->talk||e.faction!=AiFaction::Facility||std::fabs(e.z-m_player.z)>1.6f)continue;
  const Vec2 to=e.pos-m_player.pos;const float far=length(to);
  if(far<nearest&&far>.01f&&dot(forward,to*(1.f/far))>.75f){nearest=far;best=int(i);}}
 return best;
}
// Where is this body's head? Used to float a caption over it. HACK: matches on the display
// name, because captions are only text. Two things named alike will fight over it.
bool Game::speakerHead(std::string_view name,Point3& head)const{
 for(const auto&e:m_enemies)if(e.alive&&!e.sleeping()&&e.traits&&e.traits->display==name){head={e.pos.x,e.pos.y,e.bodyTop()};return true;}
 return false;
}
bool Game::openDialogue(){
 int actor=nearbyTalker();
 if(actor<0){const int c=nearbyTalkingCreature();if(c<0)return false;
  m_talk={};m_talk.creature=c;m_talk.node=m_enemies[size_t(c)].traits->talk;m_talk.previous.use=true;
  const DialogueNode*node=dialogueNode();if(!node){m_talk={};return false;}
  m_suppressFire=true;sound(Sound::Exit,.35f);
  const auto&e=m_enemies[size_t(c)];for(size_t clip=0;clip<NpcVoiceClips.size();++clip)if(NpcVoiceClips[clip].line[0]&&stateId(NpcVoiceClips[clip].line)==node->id){speakLine(NpcVoiceClips[clip].line,{e.pos.x,e.pos.y,e.bodyTop()});break;}
  return true;}
 m_talk={};m_talk.actor=actor;m_talk.node=m_friendlyActors[size_t(actor)].track().talk;m_talk.previous.use=true;
 if(!dialogueNode()){m_talk={};return false;}
 setState(friendlyKey(size_t(actor),"talking"),1);m_suppressFire=true;sound(Sound::Exit,.35f);
 // The speaker's voiced take, if one was recorded for this line.
 if(const auto*node=dialogueNode())if(const int clip=dialogueVoiceClip(*node);clip>=0){
  const auto&npc=m_friendlyActors[size_t(actor)];
  std::erase_if(m_sounds,[&](const auto&event){return event.speech>=0&&event.speaker==size_t(actor)+1;});
  m_sounds.push_back({Sound::WorkerDying,npc.pose.position+chunkOffset(npc.level)-chunkOffset(m_level),.95f,1,true,22,npc.pose.z+npc.track().scale*.85f,clip,size_t(actor)+1,3});}
 return true;
}
// One frame of talking to a creature. It stops and looks at you, the menu is read from keys,
// pad or mouse, and the reply you pick sets its states. FIXME: VR pointer rows are not tested.
void Game::updateCreatureTalk(const InputState& input){
 if(size_t(m_talk.creature)>=m_enemies.size()||!m_enemies[size_t(m_talk.creature)].alive){closeDialogue();return;}
 auto&e=m_enemies[size_t(m_talk.creature)];
 if(length(e.pos-m_player.pos)>TalkRange+1.4f||e.sleeping()||!dialogueNode()){closeDialogue();return;}
 // It stands and faces whoever is speaking to it.
 e.moving=false;const Vec2 to=m_player.pos-e.pos;if(lengthSq(to)>.01f)e.heading=std::atan2(to.y,to.x);
 auto pressed=[&](bool now,bool before){return now&&!before;};
 const auto shown=dialogueReplies();const int count=std::max(1,int(shown.size()));
 m_talk.selected=std::clamp(m_talk.selected,0,count-1);
 if(pressed(input.menuUp,m_talk.previous.menuUp))m_talk.selected=(m_talk.selected+count-1)%count;
 if(pressed(input.menuDown,m_talk.previous.menuDown))m_talk.selected=(m_talk.selected+1)%count;
 int picked=-1;
 if(input.choice>=1&&input.choice<=count&&input.choice!=m_talk.previous.choice)picked=input.choice-1;
 if(pressed(input.menuAccept,m_talk.previous.menuAccept)||pressed(input.use,m_talk.previous.use))picked=m_talk.selected;
 if(input.pointerX>=0&&input.pointerY>=0){const int row=dialogueCard().rowAt(studyFromPointer(input.pointerX),studyFromPointer(input.pointerY));if(row>=0&&row<count){m_talk.selected=row;if(pressed(input.fire,m_talk.previous.fire))picked=row;}}
 const bool leave=pressed(input.escape,m_talk.previous.escape);
 m_talk.previous=input;
 if(m_talk.age<.35f)return;
 if(leave||(picked>=0&&shown.empty())){closeDialogue();return;}
 if(picked<0)return;
 const auto reply=dialogueNode()->replies[size_t(shown[size_t(picked)])];
 for(auto [id,value]:reply.sets)setState(id,value);
 if(m_netCreaturesRemote)m_netHands.push_back({net::NetHand::Kind::Reply,m_talk.creature,m_level,true,m_talk.node,shown[size_t(picked)]});
 else if(m_talk.creature>=0&&size_t(m_talk.creature)<m_enemies.size())m_enemies[size_t(m_talk.creature)].lead=0;
 if(!reply.next){closeDialogue();return;}
 m_talk.node=reply.next;m_talk.selected=0;m_talk.age=0;
 if(const auto*node=dialogueNode())for(size_t clip=0;clip<NpcVoiceClips.size();++clip)if(NpcVoiceClips[clip].line[0]&&stateId(NpcVoiceClips[clip].line)==node->id){speakLine(NpcVoiceClips[clip].line,{e.pos.x,e.pos.y,e.bodyTop()});break;}
 sound(Sound::Exit,.25f,1.2f);
}
void Game::closeDialogue(){
 if(m_talk.actor>=0)setState(friendlyKey(size_t(m_talk.actor),"talking"),0);
 m_talk={};m_suppressFire=true;m_previousUse=true;
}
void Game::updateDialogue(const InputState& input,float dt){
 if(!talking())return;m_talk.age+=dt;
 if(m_talk.creature>=0){updateCreatureTalk(input);return;}
 const auto&npc=m_friendlyActors[size_t(m_talk.actor)];const auto&track=npc.track();
 Vec2 at=npc.pose.position+chunkOffset(npc.level)-chunkOffset(m_level);
 // Walked off, shot, or turned on: the conversation is over.
 if(length(at-m_player.pos)>TalkRange+1.f||!chunkResident(npc.level)||npcIncapacitated(size_t(m_talk.actor))||(track.deadState&&state(track.deadState))||factionsHostile(npcFaction(track),AiFaction::Player)){closeDialogue();return;}
 auto pressed=[&](bool now,bool before){return now&&!before;};
 const auto shown=dialogueReplies();const int count=std::max(1,int(shown.size()));
 m_talk.selected=std::clamp(m_talk.selected,0,count-1);
 if(pressed(input.menuUp,m_talk.previous.menuUp))m_talk.selected=(m_talk.selected+count-1)%count;
 if(pressed(input.menuDown,m_talk.previous.menuDown))m_talk.selected=(m_talk.selected+1)%count;
 int picked=-1;
 if(input.choice>=1&&input.choice<=count&&input.choice!=m_talk.previous.choice)picked=input.choice-1;
 if(pressed(input.menuAccept,m_talk.previous.menuAccept)||pressed(input.use,m_talk.previous.use))picked=m_talk.selected;
 // The mouse: the reply rows are on the card beside the speaker (dialogueCard).
 if(input.pointerX>=0&&input.pointerY>=0){const int row=dialogueCard().rowAt(studyFromPointer(input.pointerX),studyFromPointer(input.pointerY));if(row>=0&&row<count){m_talk.selected=row;if(pressed(input.fire,m_talk.previous.fire))picked=row;}}
 bool leave=pressed(input.escape,m_talk.previous.escape);
 m_talk.previous=input;
 // The first half second ignores input: the E that opened it must not answer too.
 if(m_talk.age<.35f)return;
 if(leave){closeDialogue();return;}
 if(picked<0)return;
 if(shown.empty()){closeDialogue();return;}
 const auto&reply=dialogueNode()->replies[size_t(shown[size_t(picked)])];
 for(auto [id,value]:reply.sets)setState(id,value);
 // A guest's answer counts: the host sets it too, for everyone.
 if(m_netCreaturesRemote)m_netHands.push_back({net::NetHand::Kind::Reply,m_talk.actor,m_level,false,m_talk.node,shown[size_t(picked)]});
 size_t speaker=size_t(m_talk.actor);StateId next=reply.next;
 if(reply.stance>=0)setSquadStance(speaker,SquadStance(reply.stance));
 if(!talking())return; // the stance ended it
 if(!next){closeDialogue();return;}
 m_talk.node=next;m_talk.selected=0;m_talk.age=0;
 if(const auto*node=dialogueNode())if(const int clip=dialogueVoiceClip(*node);clip>=0){
  std::erase_if(m_sounds,[&](const auto&event){return event.speech>=0&&event.speaker==speaker+1;});
  m_sounds.push_back({Sound::WorkerDying,at,.95f,1,true,22,npc.pose.z+track.scale*.85f,clip,speaker+1,3});}
 sound(Sound::Exit,.25f,1.2f);
}
}
