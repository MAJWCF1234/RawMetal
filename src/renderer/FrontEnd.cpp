#include "SoftwareRenderer.h"
#include "../net/NetTypes.h"
#include "../net/Match.h"
#include "../world/WorldDefinition.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
// The front door and a match's HUD, in the game's own type and colours: bone on near-black, one red for what is
// chosen or wrong, amber for what is under way. The title (main menu, the custom map archive, the multiplayer pages
// built by Game::titleItems) and, in a match, the scoreboard, kill feed, status line and respawn count.
namespace retro {
namespace {
std::uint32_t rgb(int r,int g,int b){return 0xff000000u|(std::uint32_t(r)<<16)|(std::uint32_t(g)<<8)|std::uint32_t(b);}
// Words wrapped at spaces to `columns` characters, at most `limit` lines (the last cut with "...").
std::vector<std::string> wrapUiText(std::string remaining,size_t columns,size_t limit){
 std::vector<std::string> lines;columns=std::max(size_t(1),columns);
 while(!remaining.empty()&&lines.size()<limit){size_t count=std::min(columns,remaining.size());
  if(count<remaining.size()){auto space=remaining.rfind(' ',count);if(space!=std::string::npos&&space>0)count=space;}
  lines.push_back(remaining.substr(0,count));remaining.erase(0,count);while(!remaining.empty()&&remaining.front()==' ')remaining.erase(0,1);}
 if(!remaining.empty()&&!lines.empty()&&columns>=3){auto& last=lines.back();last.resize(std::min(last.size(),columns-3));last+="...";}
 return lines;
}
const char* weaponWord(int weapon){return weapon==1?"SHOTGUN":weapon==2?"9MM":weapon==3?"MAC-11":weapon==4?"SNIPER":"HANDS";}
std::string upper(std::string s){for(auto& c:s)c=char(std::toupper(static_cast<unsigned char>(c)));return s;}
}

const char* SoftwareRenderer::titleBuild(){return "V1.10.12  CHAPTERS 1-2";}   // the build line on the title and every menu
void SoftwareRenderer::drawTitle(const Game& game){
 static unsigned tick=0;++tick;const bool blink=(tick/30)%2==0;
 if(!hardwarePresentsWindow()){const float exposure=titleExposure(game);for(auto&p:m_pixels)p=shade(p,exposure);}
 const auto bone=rgb(236,228,214),dim=rgb(160,174,172),red=rgb(255,86,69),amber=rgb(255,173,57);
 const auto page=game.customMapsOpen()?Game::TitlePage::Main:game.titlePage();
 const bool main=page==Game::TitlePage::Main&&!game.customMapsOpen();
 const char* build=titleBuild();
 std::string version=build;if(auto gap=version.find("  ");gap!=std::string::npos)version.replace(gap,2,"  /  ");
 if(main){drawHologramTitle(game,tick);return;}
 drawTitleItems(game);
}

// Every other page of the title, as the study draws them: the plate with the page's name, its rows on the left where
// Game::titleItems puts them (the pointer hits the same boxes), and on the right whatever the page has to say.
// The archive is the odd one out: Game counts its rows, and the study's picture sits beside them.
void SoftwareRenderer::drawTitleItems(const Game& game){
 static unsigned tick=0;++tick;const bool caret=(tick/24)%2==0;
 const auto saved=beginStudy();struct Back{SoftwareRenderer&r;StudySaved s;~Back(){r.endStudy(s);}} back{*this,saved};
 constexpr int Bold=6,Tahoma=7,TahomaBold=8,Mono=9,Impact=2,X=TitleMenuLayout::X,RX=731,RW=784;
 const auto cream=rgb(226,223,202),amber=rgb(232,174,92),red=rgb(255,86,69),dim=rgb(184,181,164),soft=rgb(195,201,198),ink=rgb(25,21,14),faded=rgb(112,112,104);
 auto fit=[&](std::string s,int face,int size,int width,int tracking=0){while(s.size()>4&&uiTextWidth(s.c_str(),face,size,tracking)>width)s=s.substr(0,s.size()-4)+"...";return s;};
 auto words=[&](int x,int y,int width,const std::string& text,std::uint32_t c,size_t lines,int size=22){for(const auto& l:studyWrap(text,Tahoma,size,width,lines)){uiTextIn(x,y,31,l.c_str(),c,Tahoma,size);y+=31;}return y;};
 auto mapName=[](std::string m){if(m.size()>4&&m.ends_with(".rmc"))m.resize(m.size()-4);return m;};
 const char* build=titleBuild();std::string version=build;if(auto gap=version.find("  ");gap!=std::string::npos)version.replace(gap,2,"  /  ");
 // ---- The archive.
 if(game.customMapsOpen()){
  studyPlate("Custom maps","Single player","Campaigns","Custom map archive",{{"ESC","Back"},{"ARROWS","Navigate"},{"ENTER","Select"}});
  const int rows=game.titleRows(),pick=game.titleSelection();int campaigns=0;
  for(int row=0;row<rows;++row){const int y=TitleMenuLayout::Y+row*TitleMenuLayout::RowHeight;char index[4];std::snprintf(index,sizeof index,"%02d",row+1);
   const std::string label=fit(upper(game.customMenuLabel(row)),TahomaBold,29,TitleMenuLayout::Width-110,2);const bool out=row==rows-1&&label.rfind("BACK",0)==0;campaigns+=!out;
   studyChoice(X,y,TitleMenuLayout::Width,index,label.c_str(),row==pick);}
  const int ly=TitleMenuLayout::Y+rows*TitleMenuLayout::RowHeight+6;fill(X,ly,620,1,rgb(200,188,153),.32f);
  char count[48];std::snprintf(count,sizeof count,"%02d INSTALLED CAMPAIGNS  /  LOCAL",campaigns);uiTextIn(X,ly+16,18,count,dim,Mono,15,1,2);
  uiBake(Bake_a_prev);
  const std::string chosen=pick>=0&&pick<rows?upper(game.customMenuLabel(pick)):"";
  char eyebrow[48];std::snprintf(eyebrow,sizeof eyebrow,"CAMPAIGN %02d  /  LOCAL",pick+1);
  if(!chosen.empty()&&!(pick==rows-1&&chosen.rfind("BACK",0)==0)){uiTextIn(757,577,20,eyebrow,amber,Bold,17,1,3);uiWorn(757,612,46,fit(chosen,Impact,46,739,1).c_str(),cream,Impact,46,1);
   words(757,658,739,"Campaigns other hands have dug. Each opens its own descent, and its saves stay with it.",soft,1);}
  else{uiTextIn(757,577,20,"THE ARCHIVE",amber,Bold,17,1,3);uiWorn(757,612,46,"BACK TO THE TITLE",cream,Impact,46,1);}
  const auto& errors=game.customCampaignErrors();
  if(!errors.empty()){std::string notice=std::to_string(errors.size())+(errors.size()==1?" map could not open: ":" maps could not open: ")+errors.front()+" See RawMetal-custom-maps.txt.";
   uiTextIn(X,770,26,fit(notice,Tahoma,19,1430).c_str(),red,Tahoma,19);}
  return;
 }
 // ---- The multiplayer pages.
 const auto page=game.titlePage();const auto items=game.titleItems();const int selected=game.titleSelection();
 const net::Session* session=game.netSession();
 const char* heading="Multiplayer";const char* line="Others came down after you. Not all of them came to help.";
 switch(page){
  case Game::TitlePage::NewGame:heading="New game";line="The lift is waiting. It has been waiting for some time.";break;
  case Game::TitlePage::QuickMatch:heading="Quick match";line="The fullest open game of its kind, or one of your own.";break;
  case Game::TitlePage::Browse:heading="Open games";line="Lamps in the dark. Each one is somebody's shift.";break;
  case Game::TitlePage::Host:heading="Host a game";line="Your map, your rules. They come down on your word.";break;
  case Game::TitlePage::Lobby:heading="Lobby";line="Give them the code. Then wait for footsteps.";break;
  case Game::TitlePage::JoinCode:heading="Join by code";line="Six characters, given in confidence.";break;
  case Game::TitlePage::PlayerName:heading="Player name";line="Use 2 to 24 characters. Select DONE to save.";break;
  case Game::TitlePage::Character:heading="Character";line="Who the others see coming down the stair.";break;
  default:break;
 }
 const std::string word=game.sessionWord();
 std::string me=game.settings().playerName;if(me.empty()&&session)me=session->displayName();if(me.empty())me="NO NAME";
 std::vector<std::pair<std::string,std::string>> keys{{"ESC","Back"},{"ARROWS","Navigate"},{"ENTER","Select"}};
 if(page==Game::TitlePage::Host||page==Game::TitlePage::Browse||page==Game::TitlePage::NewGame)keys.push_back({"< >","Change"});
 if(page==Game::TitlePage::NewGame)studyPlate("New game","Single player","Campaign",heading,keys);
 else studyPlate("Multiplayer",word.c_str(),upper(me).c_str(),heading,keys);
 int number=0,bottom=TitleMenuLayout::Y;
 for(size_t i=0;i<items.size();++i){const auto& t=items[i];const bool on=int(i)==selected&&t.enabled;bottom=std::max(bottom,t.y+t.h);
  switch(t.kind){
   case TitleItem::Row:case TitleItem::Back:{
    const bool isBack=t.kind==TitleItem::Back;++number;char index[4];std::snprintf(index,sizeof index,"%02d",number);
    std::string value=t.value;if((page==Game::TitlePage::Host||page==Game::TitlePage::NewGame)&&on&&!value.empty()&&t.label!="HOST GAME")value="<  "+value+"  >";
    if(!value.empty())value=fit(upper(value),Mono,17,t.w-300,1);
    if(t.enabled)studyChoice(t.x,t.y,t.w,index,fit(t.label,TahomaBold,29,t.w-110-(value.empty()?0:uiTextWidth(value.c_str(),Mono,17,1)+20),2).c_str(),on,value.empty()?nullptr:value.c_str());
    else{uiTextIn(t.x+14,t.y+20,19,index,faded,Mono,16);uiTextIn(t.x+54,t.y+2,54,t.label.c_str(),faded,TahomaBold,29,1,2);
     if(!value.empty())uiTextRight(t.x+t.w-20,t.y+2,54,value.c_str(),faded,Mono,17,1,1);}
    break;}
   case TitleItem::Chip:{
    std::string text=upper(t.label);if(!t.value.empty())text+="  /  "+upper(t.value);
    const bool key=page==Game::TitlePage::PlayerName;const auto tone=!t.enabled?faded:on?ink:cream;
    if(on)uiBakeAt(Bake_s_choice_s,t.x-8,t.y-8,1,t.w+16,t.h+16);else if(key)fill(t.x,t.y,t.w,t.h,rgb(0,0,0),.3f);
    if(key)uiTextIn(t.x+(t.w-uiTextWidth(text.c_str(),Bold,21,1))/2,t.y,t.h,text.c_str(),tone,Bold,21,1,1);
    else{uiTextIn(t.x+16,t.y,t.h,text.c_str(),tone,Bold,17,1,2);if(on)studyArrow(t.x+t.w-40,t.y+t.h/2-10,ink);}
    break;}
   case TitleItem::Lobby:{
    if(!session||t.lobby<0||t.lobby>=int(session->results().size()))break;const auto& l=session->results()[size_t(t.lobby)];
    if(on)uiBakeAt(Bake_g_opt_s,t.x-8,t.y-8,1,t.w+16,t.h+16);
    const bool full=l.players>=l.maxPlayers;const auto tone=on?ink:!t.enabled?faded:cream;
    uiTextIn(t.x+15,t.y,t.h,fit(l.name,Tahoma,21,450).c_str(),tone,Tahoma,21);
    uiTextIn(581,t.y,t.h,fit(mapName(l.map),Tahoma,21,330).c_str(),tone,Tahoma,21);
    uiTextIn(932,t.y,t.h,net::modeName(l.mode),tone,Tahoma,21);
    char players[16];std::snprintf(players,sizeof players,"%d / %d",l.players,l.maxPlayers);uiTextIn(1174,t.y,t.h,players,full&&!on?faded:tone,Tahoma,21);
    char ping[16];if(full)std::snprintf(ping,sizeof ping,"FULL");else if(l.pingMs<0)std::snprintf(ping,sizeof ping,"--");else std::snprintf(ping,sizeof ping,"%d MS",l.pingMs);
    uiTextRight(t.x+t.w-15,t.y,t.h,ping,on?ink:full?faded:l.pingMs<90?dim:l.pingMs<160?amber:red,Mono,15,1,2);
    fill(t.x,t.y+t.h+1,t.w,1,rgb(200,188,153),.18f);break;}
   case TitleItem::Field:{
    if(page==Game::TitlePage::JoinCode){
     // Six cells, the dash after the fourth: what is typed fills them, the caret waits in the next.
     const std::string& typed=game.joinCodeTyped();const int cell=80,gap=10;int x=t.x;
     for(int c=0;c<6;++c){if(c==4){uiTextIn(x+4,t.y,t.h,"-",dim,Mono,44);x+=40;}
      const bool here=c==int(typed.size());fill(x,t.y,cell,t.h,rgb(0,0,0),.45f);frame(x,t.y,cell,t.h,on&&here?amber:cream,on&&here?.9f:.22f);
      if(c<int(typed.size())){const char g[2]={typed[size_t(c)],0};uiTextIn(x+(cell-uiTextWidth(g,Mono,44))/2,t.y,t.h,g,cream,Mono,44);}
      else if(here&&on&&caret)fill(x+cell/2-12,t.y+t.h-14,24,3,amber,1);
      x+=cell+gap;}
     break;}
    // A line to type in: its number and label, then the text in a box with a caret while chosen.
    ++number;char index[4];std::snprintf(index,sizeof index,"%02d",number);
    if(on)uiBakeAt(Bake_s_choice_s,t.x-8,t.y-8,1,t.w+16,72);
    uiTextIn(t.x+14,t.y+20,19,index,on?rgb(117,71,21):rgb(135,148,148),Mono,16);uiTextIn(t.x+54,t.y+2,54,t.label.c_str(),on?ink:rgb(209,213,207),TahomaBold,29,1,2);
    const int fx=t.x+200,fw=t.w-220;fill(fx,t.y+9,fw,t.h-18,rgb(0,0,0),on?.55f:.35f);
    std::string text=t.value;while(text.size()>1&&uiTextWidth(text.c_str(),Tahoma,21)>fw-24)text.erase(0,1);
    const int w=uiTextIn(fx+12,t.y,t.h,text.c_str(),cream,Tahoma,21);if(on&&caret)fill(fx+14+w,t.y+16,2,t.h-32,amber,1);
    break;}
  }
 }
 // The name being typed, over its keys.
 if(page==Game::TitlePage::PlayerName){std::string name=game.playerNameDraft();const bool none=name.empty();if(none)name="Enter a name";else if(caret&&name.size()<24)name+='_';
  fill(X,251,1080,68,rgb(0,0,0),.45f);fill(X,251,3,68,amber,1);uiTextIn(X+22,251,68,name.c_str(),none?faded:cream,Tahoma,30);}
 // What each page says on the right (the browser and the lobby use the whole plate).
 auto intro=[&](const char* eyebrow,const std::string& title,const std::string& text){studyBracket(RX,251,RW);uiTextIn(RX,284,20,eyebrow,amber,Bold,17,1,3);
  uiWorn(RX,318,54,fit(upper(title),Impact,54,RW,1).c_str(),cream,Impact,54,1);return words(RX,388,RW,text,soft,3);};
 if(page==Game::TitlePage::Multiplayer||page==Game::TitlePage::QuickMatch||page==Game::TitlePage::JoinCode){
  int y=intro("PLAYER PROFILE",me,game.sessionReason().empty()?line:game.sessionReason());
  const int c=game.settings().character;y=std::max(y+10,450);
  studySpread(RX,y,RW,"CHARACTER",c==3?"Kit":c==2?"Leon":c==1?"The Limitator":"Claire",cream);
  studySpread(RX,y+57,RW,"LINK",word.c_str(),game.sessionUsable()?cream:word=="OFFLINE"?red:amber);
  studySpread(RX,y+114,RW,"MUTED",std::to_string(game.settings().mutedPlayers.size()).c_str(),cream);
 }else if(page==Game::TitlePage::NewGame){
  static constexpr const char* says[]={"Blows take less out of you, guards are slower to be sure and a suppressor lasts longer.","As it was meant to be walked.","Everything down here hits harder. Guards make you out sooner. Nothing you find lasts."};
  const int hard=std::clamp(game.settings().difficulty,0,2);const std::string at=selected>=0&&selected<int(items.size())?items[size_t(selected)].label:std::string();
  if(at=="CHAPTER 2")intro("CHAPTER 2","Research","It opens where the great door did, with what you would have been carrying.");
  else if(at=="INTRODUCTION")intro("CHAPTER 1","Introduction","The night shift in the Security Office, and how you came to be under it. Skip it to start at the bottom of the shaft.");
  else if(at=="DIFFICULTY")intro("DIFFICULTY",hard==0?"Easy":hard==2?"Hard":"Normal",says[hard]);
  else if(at=="BACK")intro("NEW GAME","Not yet","Back to the title.");
  else intro("CHAPTER 1","The foundry",line);
 }else if(page==Game::TitlePage::PlayerName){
 }else if(page==Game::TitlePage::Browse){
  int listed=0,lobbies=0;for(const auto& t:items)lobbies+=t.kind==TitleItem::Lobby;
  if(session)for(const auto& l:session->results()){if(game.browseMode()&&int(l.mode)!=game.browseMode())continue;if(l.players>=l.maxPlayers&&game.browseHideFull())continue;++listed;}
  char count[32];std::snprintf(count,sizeof count,listed==1?"%d GAME":"%d GAMES",listed);uiTextRight(1515,251,50,count,dim,Mono,15,1,2);
  const int hy=326;uiTextIn(100,hy,18,"SESSION",dim,Mono,13,1,2);uiTextIn(581,hy,18,"MAP",dim,Mono,13,1,2);uiTextIn(932,hy,18,"MODE",dim,Mono,13,1,2);uiTextIn(1174,hy,18,"PLAYERS",dim,Mono,13,1,2);uiTextRight(1500,hy,18,"PING",dim,Mono,13,1,2);
  fill(X,hy+25,1430,1,rgb(200,188,153),.32f);
  const bool busy=session&&session->state()==net::SessionState::Busy;
  if(!lobbies){const char* empty=!game.sessionUsable()&&!busy?"No link to the others. See why on the MULTIPLAYER page.":busy?"Listening for lamps below...":"No lamps lit. Refresh, or host one yourself.";
   uiTextIn(800-uiTextWidth(empty,Tahoma,22)/2,520,31,empty,busy?amber:soft,Tahoma,22);}
  if(game.browseScroll()>0)uiTextRight(1515,hy-2,22,"^",dim,Mono,18);
  if(game.browseScroll()+6<listed)uiTextRight(1515,758,22,"v",dim,Mono,18);
 }else if(page==Game::TitlePage::Lobby&&session&&session->state()==net::SessionState::InLobby){
  const auto& l=session->lobby();
  fill(X,269,140,3,amber,1);fill(X+140,270,1000,1,rgb(186,198,188),.47f);
  const std::string eyebrow=std::string(net::modeName(l.mode))+"  /  "+upper(mapName(l.map));uiTextIn(X,284,20,fit(eyebrow,Bold,17,1000,3).c_str(),amber,Bold,17,1,3);
  uiWorn(X,318,54,fit(upper(l.name),Impact,54,800,1).c_str(),cream,Impact,54,1);
  char players[48];std::snprintf(players,sizeof players,"%d of %d",l.players,l.maxPlayers);
  studySpread(X,400,800,"DOWN HERE",players,cream);
  studySpread(X,457,800,"THE LAMP",session->isHost()?"You hold it":"Waiting on the host",session->isHost()?amber:cream);
  studySpread(X,514,800,"LISTED",l.privateGame?"By code only":"Anyone may come",cream);
  // The code, big, in its own dark panel on the right.
  const int px=930,py=251,pw=585,ph=300;fill(px,py,pw,ph,rgb(8,10,10),.62f);fill(px,py,2,ph,rgb(186,198,188),.35f);
  uiTextIn(px+28,py+30,20,"JOIN CODE",amber,Bold,17,1,3);
  std::string code=l.joinCode.empty()?"------":l.joinCode;if(code.size()==6)code=code.substr(0,3)+"-"+code.substr(3);
  uiTextIn(px+28,py+70,80,code.c_str(),cream,Mono,64,1,14);
  const float copied=game.joinCodeCopied();
  uiTextIn(px+28,py+172,31,copied>0?"Copied to the clipboard.":"Give it only to those you trust.",copied>0?amber:soft,Tahoma,22,copied>0?std::min(1.f,copied):1.f);
  fill(px+28,py+218,pw-56,1,rgb(200,188,153),.32f);
  char state[64];std::snprintf(state,sizeof state,"%d of %d players  /  %s",l.players,l.maxPlayers,l.privateGame?"Private":"Open");uiTextIn(px+28,py+234,31,state,soft,Tahoma,22);
 }else if(page==Game::TitlePage::Host){
  const auto& d=game.hostDraft();int y=intro("THE GAME",d.name.empty()?"Unnamed":d.name,game.customCampaignName(d.map).empty()?"No map":game.customCampaignName(d.map));y=std::max(y+10,450);
  studySpread(RX,y,RW,"MODE",net::modeName(d.mode),cream);studySpread(RX,y+57,RW,"PLACES",std::to_string(d.maxPlayers).c_str(),cream);
  studySpread(RX,y+114,RW,"LISTED",d.privateGame?"No":"Yes",cream);
  if(const auto* rules=game.campaignMultiplayer(d.map)){
   if(d.mode==net::Mode::Deathmatch)studySpread(RX,y+171,RW,"FRAG LIMIT",rules->fragLimit>0?std::to_string(rules->fragLimit).c_str():"None",cream);
   else studySpread(RX,y+171,RW,"FRIENDLY FIRE",rules->friendlyFire?"On":"Off",cream);}
  if(game.hostableMaps(d.mode).empty())words(RX,y+240,RW,"No loaded campaign allows this mode. Its MULTIPLAYER record is set in the Campaign Builder.",amber,2);
 }else if(page==Game::TitlePage::Character){
  const int c=game.titleSelection()>=0&&game.titleSelection()<4?game.titleSelection():std::clamp(game.settings().character,0,3);
  const char* about=c==3?"Another way to be seen. Her file has not been written yet.":c==2?"White fur, quiet paws and a bow at the throat. He does not say how he got past the guards.":c==1?"A heavier tread on the stair. He came down to set limits on what climbs back up.":"Security, unauthorised. Marked for elimination by the people who signed her shift. She knows the vents.";
  int y=intro("WHO THE OTHERS SEE",c==3?"Kit":c==2?"Leon":c==1?"The Limitator":"Claire",about);
  if(c>=1&&c<=2&&!characterBuilt(c))words(RX,y+16,RW,c==2?"His body is still being made: until it is in this build, the others see the Limitator.":"His body is still being made: until it is in this build, the others see Claire.",amber,2);
 }
 // A failed request, in plain words, under the rows.
 if(const std::string notice=game.titleNotice();!notice.empty()&&page!=Game::TitlePage::Browse){
  const int y=std::min(bottom+18,770);fill(X,y+14,14,2,red,1);uiTextIn(X+26,y,31,fit(notice,Tahoma,20,620).c_str(),red,Tahoma,20);}
}

// A match on screen: the clock and limit at the top, the kill feed under the map at the top right, the status line,
// the respawn count, and while Tab (or back/view) is held, or the match is over, the scoreboard.
void SoftwareRenderer::drawMatchHud(const Game& game){
 const auto& m=game.matchView();if(!m.active)return;
 const int minimap=minimapSize(game);
 const auto saved=beginStudy();struct Back{SoftwareRenderer&r;StudySaved s;~Back(){r.endStudy(s);}} back{*this,saved};
 constexpr int Bold=6,Tahoma=7,Mono=9,Impact=2;
 const auto cream=rgb(226,223,202),amber=rgb(232,174,92),red=rgb(255,86,69),dim=rgb(184,181,164),soft=rgb(195,201,198),black=rgb(0,0,0);
 auto title=[](std::string s){bool start=true;for(auto& c:s){c=char(start?std::toupper((unsigned char)c):std::tolower((unsigned char)c));start=c==' '||c=='/';}return s;};
 auto mapName=[](std::string s){if(s.size()>4&&s.ends_with(".rmc"))s.resize(s.size()-4);return s;};
 int mine=0;std::string self;for(const auto& r:m.scores)if(r.self){mine=r.frags;self=r.name;}
 // The clock, top centre: time left and what you have, the limit under it.
 {char t[16]="--:--";if(m.timeLeft>=0){const int s=int(std::ceil(m.timeLeft));std::snprintf(t,sizeof t,"%02d:%02d",s/60,s%60);}
  char line[64];std::snprintf(line,sizeof line,"%s  /  %02d %s",t,mine,m.mode==net::Mode::Coop?"DOWNED":"KILLS");
  const int w=uiTextWidth(line,Bold,19,3);gradient(800-w/2-60,84,w/2+60,62,black,0.f,.5f,true);gradient(800,84,w/2+60,62,black,.5f,0.f,true);
  uiTextIn(800-w/2,92,26,line,m.timeLeft>=0&&m.timeLeft<60?red:amber,Bold,19,1,3);fill(800-w/2,122,w,2,amber,.75f);
  std::string limit=upper(net::modeName(m.mode));if(m.fragLimit>0&&m.mode==net::Mode::Deathmatch)limit+="  /  FIRST TO "+std::to_string(m.fragLimit);
  uiTextIn(800-uiTextWidth(limit.c_str(),Mono,14,2)/2,130,18,limit.c_str(),dim,Mono,14,1,2);}
 if(!m.status.empty()&&m.respawnIn<0){const std::string s=upper(m.status);const int w=uiTextWidth(s.c_str(),Bold,17,3);
  gradient(800-w/2-80,158,w/2+80,32,black,0.f,.6f,true);gradient(800,158,w/2+80,32,black,.6f,0.f,true);uiTextIn(800-w/2,162,24,s.c_str(),amber,Bold,17,1,3);}
 const bool board=game.scoreboardHeld()||m.over;
 // The kill feed under the map: newest last, each line full for four seconds and gone by six.
 if(!board){const int right=1560;int y=std::max(175,(18+minimap*2/5)*5/2+20);const size_t first=m.feed.size()>5?m.feed.size()-5:0;
  for(size_t i=first;i<m.feed.size();++i){const auto& f=m.feed[i];const float a=f.age<4?1.f:std::max(0.f,1.f-(f.age-4)/2);if(a<=0)continue;
   const std::string killer=f.killer.empty()?"The dark":f.killer,victim=f.victim,how=f.killer.empty()?"TOOK":weaponWord(f.weapon);
   const int wk=uiTextWidth(killer.c_str(),Tahoma,19),wh=uiTextWidth(how.c_str(),Mono,14,2),wv=uiTextWidth(victim.c_str(),Tahoma,19),total=wk+wh+wv+36;
   const bool me=!self.empty()&&(upper(self)==upper(killer)||upper(self)==upper(victim));
   gradient(right-total-60,y,total+70,32,black,0.f,.6f*a,true);if(me)fill(right+6,y+3,4,26,amber,a);
   int x=right-total;uiTextIn(x,y,32,killer.c_str(),f.killer.empty()?red:cream,Tahoma,19,a);x+=wk+18;
   uiTextIn(x,y,32,how.c_str(),dim,Mono,14,a,2);x+=wh+18;uiTextIn(x,y,32,victim.c_str(),cream,Tahoma,19,a*.85f);y+=38;}}
 // Down: the frame dims and counts you back in.
 if(m.respawnIn>=0&&!m.over){char back[48];std::snprintf(back,sizeof back,"Returning in %d",int(std::ceil(m.respawnIn)));
  const std::string where=m.lobbyName.empty()?std::string(net::modeName(m.mode)):m.lobbyName;
  studyEnd(where.c_str(),"You are down",true,back,nullptr,.35f);}
 drawChat(game);
 if(!board)return;
 // The scoreboard: the study's slab, a row a player, yours in amber.
 const int rows=std::min(int(m.scores.size()),9),extra=std::max(0,rows-6)*58,top=m.over?94:94;
 uiBakeAt(Bake_c_board,217,top-8,1,1166,623+extra);
 const std::string heading=m.over?(m.winner.empty()?std::string("Match over"):m.winner+(m.mode==net::Mode::Coop?" holds":" takes it")):title(net::modeName(m.mode));
 uiWorn(273,top+42,54,heading.c_str(),cream,Impact,54,1);
 const std::string where=m.over?"MATCH OVER":upper(m.lobbyName.empty()?mapName(m.map):m.lobbyName);
 uiTextRight(1327,top+59,20,where.c_str(),m.over?red:amber,Mono,17,1,1);
 const bool coop=m.mode==net::Mode::Coop;const int hy=top+129;
 uiTextIn(288,hy,19,"PLAYER",dim,Mono,16,1,2);uiTextIn(641,hy,19,coop?"KILLS":"ELIMINATIONS",dim,Mono,16,1,2);uiTextIn(897,hy,19,"DEATHS",dim,Mono,16,1,2);
 uiTextIn(1074,hy,19,"VOICE",dim,Mono,16,1,2);uiTextIn(1197,hy,19,"PING",dim,Mono,16,1,2);
 for(int i=0;i<rows;++i){const auto& r=m.scores[size_t(i)];const int ry=top+168+i*58;
  if(r.self){fill(273,ry,1054,58,amber,.12f);fill(273,ry,3,58,amber,1);}
  if(i==game.scoreboardPick())frame(273,ry,1054,58,cream,.55f);
  const auto tone=r.self?rgb(255,241,212):cream;
  std::string who=r.name+(r.self?" / You":"")+(r.host?"  (host)":"");while(who.size()>4&&uiTextWidth(who.c_str(),Tahoma,22)>340)who=who.substr(0,who.size()-4)+"...";
  uiTextIn(288,ry+15,27,who.c_str(),r.self?amber:cream,Tahoma,22,r.muted?.55f:1.f);
  uiTextIn(641,ry+15,27,std::to_string(r.frags).c_str(),tone,Tahoma,22);uiTextIn(897,ry+15,27,std::to_string(r.deaths).c_str(),tone,Tahoma,22);
  uiTextIn(1074,ry+15,27,r.muted?"Muted":r.speaking?"Speaking":"On",r.muted?red:r.speaking?amber:tone,Tahoma,22);
  char ping[16];if(r.pingMs<0)std::snprintf(ping,sizeof ping,"--");else std::snprintf(ping,sizeof ping,"%d ms",r.pingMs);
  uiTextIn(1197,ry+15,27,ping,r.pingMs<0||r.pingMs<90?tone:r.pingMs<160?amber:red,Tahoma,22);
  fill(273,ry+57,1054,1,rgb(200,188,153),.14f);}
 if(m.scores.empty())uiTextIn(288,top+183,27,"Nobody else is down here yet.",soft,Tahoma,22);
 const int fy=top+541+extra;int x=273;
 if(!m.over){x+=studyKey(x,fy,"TAB","Close")+14;x+=studyKey(x,fy,"T","Chat")+14;
  uiTextIn(x,fy,28,game.scoreboardPick()>=0?"Enter mutes or unmutes":"Select a name to mute",dim,Mono,17,1,1);}
 if(!m.joinCode.empty()){const std::string code="JOIN CODE  "+m.joinCode;uiTextRight(1327,fy,28,code.c_str(),dim,Mono,17,1,1);}
}

// The chat, lower left: while typing, the study's channel panel with the last lines over the line being typed;
// otherwise the last few lines alone, each fading after eight seconds. Names in amber, words a shade softer.
void SoftwareRenderer::drawChat(const Game& game){
 const auto& m=game.matchView();
 constexpr int Bold=6,Tahoma=7,Mono=9;
 const auto cream=rgb(226,223,202),amber=rgb(232,174,92),dim=rgb(184,181,164),soft=rgb(195,201,198),black=rgb(0,0,0);
 const bool typing=game.chatOpen();
 constexpr int X=98,Width=724,Step=41;
 struct Row{std::string name,text;bool notice,self;float alpha;};std::vector<Row> rows;
 const size_t keep=typing?6:4;
 for(size_t i=m.chat.size();i-->0&&rows.size()<keep;){const auto& c=m.chat[i];
  const float alpha=typing?1.f:c.age<8?1.f:std::max(0.f,1.f-(c.age-8)/2);if(alpha<=0)break;
  const std::string name=c.notice?std::string():c.from+" /";const int nw=c.notice?0:uiTextWidth(name.c_str(),Tahoma,22)+10;
  auto lines=studyWrap(c.text,Tahoma,22,Width-nw,3);
  for(size_t k=lines.size();k-->0;)rows.insert(rows.begin(),Row{k==0?name:std::string(),lines[k],c.notice,c.self,alpha});
  if(rows.size()>keep+2)break;}
 // The newest last; keep what fits.
 const size_t fit=typing?5:4;if(rows.size()>fit)rows.erase(rows.begin(),rows.end()-long(fit));
 if(rows.empty()&&!typing)return;
 const int bottom=typing?683:760;int y=bottom-int(rows.size())*Step;
 if(typing){const int eyebrow=std::min(y,560)-38,top=eyebrow-31;
  fill(70,top,780,815-top,rgb(7,20,22),.92f);fill(70,top,780,3,rgb(186,208,176),1);
  uiTextIn(X,eyebrow,20,"MATCH CHANNEL",amber,Bold,17,1,3);}
 else gradient(0,y-12,X+Width,bottom-y+20,black,.55f,0.f,true);
 int nameW=0;
 for(const auto& r:rows){
  if(!r.name.empty()){nameW=uiTextIn(X,y,31,r.name.c_str(),r.self?rgb(255,241,212):amber,Tahoma,22,r.alpha)+10;}
  else if(r.notice)nameW=0;
  uiTextIn(X+(r.notice?0:nameW),y,31,r.text.c_str(),r.notice?dim:soft,Tahoma,22,r.alpha);y+=Step;}
 if(typing){
  static unsigned tick=0;++tick;
  fill(X,695,Width,49,rgb(4,11,12),.76f);frame(X,695,Width,49,amber,1);
  std::string text=game.chatTyped();const bool empty=text.empty();if(empty)text="Type a message";
  while(text.size()>1&&uiTextWidth(text.c_str(),Tahoma,21)>Width-90)text.erase(0,1);
  const int tw=uiTextIn(X+14,695,49,text.c_str(),empty?rgb(112,112,104):cream,Tahoma,21);
  if((tick/24)%2==0)fill(X+16+(empty?0:tw),706,2,27,amber,1);
  char count[16];std::snprintf(count,sizeof count,"%d",int(net::Match::ChatMax-game.chatTyped().size()));uiTextRight(X+Width-14,695,49,count,dim,Mono,15);
  int kx=X;kx+=studyKey(kx,759,"ENTER","Send",true)+14;studyKey(kx,759,"ESC","Close");
 }
}

// The keys a menu takes, in caps along the bottom (the title's footer).
void SoftwareRenderer::drawMenuFooter(bool change){
 std::string version=titleBuild();if(auto gap=version.find("  ");gap!=std::string::npos)version.replace(gap,2,"  /  ");
 std::vector<std::pair<std::string,std::string>> keys{{"ESC","BACK"},{"ARROWS","NAVIGATE"},{"ENTER","SELECT"}};if(change)keys.push_back({"< >","CHANGE"});
 uiFooter(keys,version.c_str());
}

// PAUSE, as the study has it: the plate, the six rows (the last one stood off), and on the right what you came for
// and what you came with, or the match. RESTART and QUIT TO TITLE ask again in place; the line under the rows says so.
void SoftwareRenderer::drawPauseMenu(const Game& game){
 if(!hardwarePresentsWindow())for(auto&p:m_pixels)p=shade(p,.3f);
 const auto saved=beginStudy();struct Back{SoftwareRenderer&r;StudySaved s;~Back(){r.endStudy(s);}} back{*this,saved};
 constexpr int Mono=9,Bold=6,Tahoma=7,Impact=2;
 const auto cream=rgb(226,223,202),red=rgb(255,86,69),amber=rgb(232,174,92),dim=rgb(184,181,164);
 auto upper=[](std::string s){for(auto& c:s)c=char(std::toupper((unsigned char)c));return s;};
 const bool match=game.inMatch();
 const char* zone=game.world().zoneName(game.player().pos,game.player().z);
 std::string place=zone?zone:game.world().custom()?game.world().customMapName():!game.world().campaign()?"ASHFALL / SURFACE":CampaignMapNames[game.level()];
 const std::vector<std::pair<std::string,std::string>> keys{{"ESC","Back"},{"ARROWS","Navigate"},{"ENTER","Select"}};
 if(match)studyPlate(net::modeName(game.matchView().mode),"Multiplayer","Clock running","Match options",keys);
 else studyPlate(place.c_str(),"Single player","On hold","Paused",keys);
  // SAY SOMETHING has the same plate and its own rows.
 const bool say=game.menuPage()==Game::MenuPage::Say;const int rows=say?game.menuRows():game.pauseCount();
 static const char* labels[]={"RESUME","SETTINGS","SAVE GAME","LOAD GAME","PHOTO MODE","RESTART","QUIT TO TITLE"};
 const int armed=game.menuArmed();
 for(int at=0;at<rows;++at){const int row=say?-1:game.pauseRow(at);
  std::string label=say?(at<Game::SayCount?Game::SayLines[at]:at==Game::SayType?"TYPE IT":"BACK"):match?(row==PauseMatchSay?"SAY SOMETHING":row==0?"RESUME":row==1?"SETTINGS":row==PauseMatchPhoto?"PHOTO MODE":row==PauseMatchCode?"JOIN CODE":"LEAVE MATCH"):labels[row];
  if(armed==row)label=row==PauseRestart?"RESTART: AGAIN":"QUIT: AGAIN";
  char index[4];std::snprintf(index,sizeof index,"%02d",at+1);
  std::string code;if(match&&row==PauseMatchCode)code=game.matchView().joinCode.empty()?"------":game.matchView().joinCode;
  const int y=PauseMenuLayout::rowOf(at,rows);
  studyChoice(PauseMenuLayout::X,y,PauseMenuLayout::Width,index,label.c_str(),at==game.menuSelection(),code.empty()?nullptr:code.c_str());
  if(armed==row)fill(PauseMenuLayout::X,y,6,PauseMenuLayout::RowHeight,red,1);
 }
 // Only when there is something to say: a row asking again, or what the last deed came to.
 const int pick=std::clamp(game.menuSelection(),0,rows-1),noteY=PauseMenuLayout::rowOf(rows-1,rows)+PauseMenuLayout::RowHeight+22;
 if(armed==pick&&!match){fill(PauseMenuLayout::X,noteY+9,14,2,red,1);uiTextIn(PauseMenuLayout::X+24,noteY,20,pick==PauseRestart?"PRESS AGAIN TO START OVER. UNSAVED PROGRESS IS LOST.":"PRESS AGAIN FOR THE TITLE. UNSAVED PROGRESS IS LOST.",red,Mono,15,1,2);}
 else if(!say&&match&&game.pauseRow(pick)==PauseMatchCode)uiTextIn(PauseMenuLayout::X,noteY,20,"ENTER COPIES THE CODE.",dim,Mono,15,1,2);
 if(!game.menuMessage().empty())uiTextIn(PauseMenuLayout::X,noteY+28,20,upper(game.menuMessage()).c_str(),amber,Mono,15,1,2);
 // The right of the plate.
 constexpr int rx=731,rw=784;studyBracket(rx,251,rw);
 if(match){const auto& v=game.matchView();uiTextIn(rx,274,20,"MATCH IN PROGRESS",amber,Bold,17,1,3);
  std::string map=v.map;if(map.size()>4&&map.ends_with(".rmc"))map.resize(map.size()-4);
  uiWorn(rx,325,54,upper(net::modeName(v.mode)).c_str(),cream,Impact,54,1);
  uiTextIn(rx,395,31,"The match goes on without you. Nobody waits down here.",rgb(195,201,198),Tahoma,22);
  studySpread(rx,442,rw,"MAP",upper(map).c_str(),cream);studySpread(rx,515,rw,"PLAYERS",std::to_string(v.scores.size()).c_str(),cream);}
 else{uiTextIn(rx,274,20,"CURRENT OBJECTIVE",amber,Bold,17,1,3);
  std::string where=upper(place);while(where.size()>4&&uiTextWidth(where.c_str(),Impact,54,1)>rw)where=where.substr(0,where.size()-4)+"...";
  uiWorn(rx,325,54,where.c_str(),cream,Impact,54,1);
  const auto lines=studyWrap(std::string(game.activeObjectiveText()),Tahoma,22,rw,3);int y=395;
  for(const auto& l:lines){uiTextIn(rx,y,31,l.c_str(),rgb(195,201,198),Tahoma,22);y+=31;}
  y=std::max(442,y+16);const int hp=std::max(0,int(game.player().health));
  studySpread(rx,y,rw,"CONDITION",(std::to_string(hp)+" HP").c_str(),hp<30?red:cream);
  const auto weapon=game.hudAmmo().weapon;const char* gun=game.unarmed()?"Fists":weapon==WeaponId::Shotgun?"Shotgun":weapon==WeaponId::Handgun?"Handgun":weapon==WeaponId::MachinePistol?"MAC-11":weapon==WeaponId::Sniper?"Sniper":"Fists";
  studySpread(rx,y+73,rw,"LOADOUT",gun,cream);}
}

// SETTINGS, as the study has it: the plate, the pages as tabs across it (the open one marked, the lit one painted),
// six rows of the open page under them (Game keeps the window on the chosen row), each row a label and its slider,
// toggle or choice; on the right, the chosen row (or page) told plainly. BACK is the last tab.
void SoftwareRenderer::drawSettingsMenu(const Game& game){
 if(!hardwarePresentsWindow())for(auto&p:m_pixels)p=shade(p,.22f);
 const auto saved=beginStudy();struct Back{SoftwareRenderer&r;StudySaved s;~Back(){r.endStudy(s);r.m_bakeClip=1<<30;r.m_bakeClipL=0;}} back{*this,saved};
 constexpr int Mono=9,Bold=6,Tahoma=7,Impact=2;
 const auto cream=rgb(226,223,202),amber=rgb(232,174,92),red=rgb(255,86,69),ink=rgb(45,37,24);
 auto upper=[](std::string s){for(auto& c:s)c=char(std::toupper((unsigned char)c));return s;};
 auto title=[](std::string s){bool start=true;for(auto& c:s){c=char(start?std::toupper((unsigned char)c):std::tolower((unsigned char)c));start=c==' '||c=='/';}return s;};
 const auto items=game.settingsItems();const bool onTabs=game.settingsOnTabs();const int pick=game.menuSelection();
 std::string tabName="Audio";for(const auto& m:items)if(m.kind==MenuItem::Tab&&m.current)tabName=title(m.label);
 studyPlate(game.menuFromTitle()?"From the title":"Gameplay is paused","Configuration",tabName.c_str(),"Settings",{{"ESC","Back"},{"ARROWS","Navigate"},{"ENTER","Change"}});
 uiBake(Bake_g_tabbar);
 const MenuItem* told=nullptr;int tab=0,row=0,rows=0,rowIndex=0;
 auto isTab=[](const MenuItem& m){return m.kind==MenuItem::Tab||(m.kind==MenuItem::Back&&m.id>=1000);};   // the muted list's BACK is a row
 for(const auto& m:items)if(!isTab(m))++rows;
 for(const auto& m:items){
  if(isTab(m)){const bool lit=onTabs&&pick==tab;
   if(lit)uiBakeAt(Bake_g_tab_s,m.x-6,m.y-6,1,m.w+12,60);else if(m.current)uiBakeAt(Bake_g_tab_c,m.x-6,m.y-6,1,m.w+12,60);
   const std::string label=m.kind==MenuItem::Back&&m.label.empty()?"BACK":upper(m.label);
   uiTextIn(m.x+(m.w-uiTextWidth(label.c_str(),Bold,19,2))/2,m.y,m.h,label.c_str(),lit?rgb(25,21,14):m.current?amber:cream,Bold,19,1,2);
   if(lit)told=&m;++tab;continue;}
  const int i=rowIndex++;if(m.h<=0)continue;
  const bool lit=!onTabs&&pick==i;if(lit){told=&m;row=i;}
  if(lit)uiBakeAt(Bake_g_opt_s,m.x-8,m.y-8,1,m.w+16,91);
  uiTextIn(m.x+16,m.y+25,25,title(m.label).c_str(),!m.enabled?rgb(130,128,118):lit?ink:cream,Tahoma,21);
  if(m.kind==MenuItem::Slider&&m.fraction>=0){const int tx=SettingsLayout::SliderX-2,ty=m.y+27;
   // The bakes are the study's range input empty and full, thumb and all. Filled up to the thumb, empty after it,
   // and the thumb lifted off the empty bake's left end and set down where the value is.
   const int thumb=tx+1+int(m.fraction*304.f+.5f),empty0=lit?Bake_g_trkS0:Bake_g_trk0,full=lit?Bake_g_trkS1:Bake_g_trk1;
   if(m.fraction<.98f){m_bakeClipL=cx(thumb+18);uiBakeAt(empty0,tx,ty);m_bakeClipL=0;}
   m_bakeClip=cx(thumb);uiBakeAt(full,tx,ty);
   m_bakeClipL=cx(thumb);m_bakeClip=cx(thumb+18);uiBakeAt(empty0,thumb-1,ty);m_bakeClipL=0;m_bakeClip=1<<30;
   if(m.meter>=0)fill(SettingsLayout::SliderX,m.y+53,int(m.meter*SettingsLayout::SliderWidth),4,m.meter>.8f?red:lit?ink:amber,.9f);/* the live mic level */}
  const auto tone=m.armed||m.warn?red:lit?ink:rgb(210,218,207);
  if(!m.value.empty())uiTextRight(919,m.y+26,22,upper(m.value).c_str(),tone,Mono,18);}
 if(rows>SettingsLayout::Visible){char b[48];const int first=game.settingsFirst();std::snprintf(b,sizeof b,"ROWS %02d-%02d OF %02d",first+1,std::min(rows,first+SettingsLayout::Visible),rows);
  uiTextIn(SettingsLayout::RowX,SettingsLayout::rowY(SettingsLayout::Visible)+6,18,b,rgb(184,181,164),Mono,15,1,2);}
 // The right: what the lit thing is and does.
 constexpr int hx=SettingsLayout::HelpX,hw=500;studyBracket(hx,307,hw);
 char eyebrow[64];if(told&&!onTabs)std::snprintf(eyebrow,sizeof eyebrow,"%s / %02d",upper(tabName).c_str(),row+1);else std::snprintf(eyebrow,sizeof eyebrow,"SETTINGS / PAGE");
 uiTextIn(hx,330,20,eyebrow,amber,Bold,17,1,3);
 if(told){std::string head=told->kind==MenuItem::Back?"BACK":upper(told->label);while(head.size()>4&&uiTextWidth(head.c_str(),Impact,32,1)>hw)head=head.substr(0,head.size()-4)+"...";
  uiWorn(hx,376,32,head.c_str(),cream,Impact,32,1);int y=424;for(const auto& l:studyWrap(told->help,Tahoma,22,hw,4)){uiTextIn(hx,y,31,l.c_str(),rgb(195,201,198),Tahoma,22);y+=31;}
  fill(hx,y+16,hw,1,rgb(200,188,153),.32f);
  uiTextIn(hx,y+33,24,told->kind==MenuItem::Slider?"LEFT AND RIGHT, OR DRAG THE BAR":told->kind==MenuItem::Tab||told->kind==MenuItem::Back?"ENTER OPENS IT":"ENTER OR LEFT AND RIGHT CHANGE IT",rgb(184,181,164),Mono,15,1,2);}
 if(!game.menuMessage().empty())uiTextIn(hx,700,20,upper(game.menuMessage()).c_str(),amber,Mono,15,1,2);
}
}
