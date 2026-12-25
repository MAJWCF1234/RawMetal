// Info lines: the small print with the blue "i" at the lower right. A line comes up, stays long enough to be read twice,
// and goes. What the player has to be told lives here, so that nobody has to print it on a wall in a factory.
#include "Game.h"
#include <algorithm>
namespace retro {
void Game::showInfo(std::string text,float seconds){
 if(text.empty())return;
 // Said again while it is still up: the same line starts its clock over. Two of them would just look broken.
 for(auto& line:m_infoLines)if(line.text==text){line.seconds=std::max(seconds,1.f);line.age=std::min(line.age,InfoFadeIn);return;}
 if(m_infoLines.size()>=3)m_infoLines.erase(m_infoLines.begin());
 m_infoLines.push_back({std::move(text),std::max(seconds,1.f),0});
}
float Game::infoAlpha(const InfoLine& line){
 return std::clamp(std::min(line.age/InfoFadeIn,(line.seconds-line.age)/InfoFadeOut),0.f,1.f);
}
void Game::updateInfoLines(float dt){
 for(auto& line:m_infoLines)line.age+=std::min(dt,.05f);
 std::erase_if(m_infoLines,[](const InfoLine& line){return line.age>=line.seconds;});
 // A new objective says so once, here. After that it is on the pause page. Loading a save says it again: it has been a week.
 if(const auto goal=activeObjectiveText();goal!=m_infoGoal){m_infoGoal=std::string(goal);if(!goal.empty()&&!dead()&&!won())showInfo(m_infoGoal,std::clamp(3.5f+.07f*float(goal.size()),5.f,11.f));}
}
}
