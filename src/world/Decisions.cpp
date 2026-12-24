#include "World.h"
#include <algorithm>

namespace retro {
// A decision point (DECISION) is a place where somebody without a player stops being on rails. Whoever comes within reach
// of one looks at the things there are to do from there (CHOICE), throws out what does not suit the state they are in, and
// picks one of the rest, the likelier ones oftener. What picking it means is up to whoever picked it: a computer player
// runs, a guard walks, and a thing with too many legs does whatever it is that they do.
int World::decisionNear(Vec2 at,float feet,int who)const{
 int best=-1;float nearest=1e9f;if(!m_mapData)return best;const auto& all=m_mapData->decisions;
 for(int i=0;i<int(all.size());++i){const auto& d=all[size_t(i)];if(!(d.who&who)||std::fabs(d.z-feet)>1.6f)continue;const float gap=length(d.position-at);if(gap<=d.radius&&gap<nearest){nearest=gap;best=i;}}
 return best;
}
int World::decide(int decision,bool hurt,bool hunting,float dice,const std::function<int(StateId)>& state)const{
 if(!m_mapData||decision<0)return -1;const auto& all=m_mapData->choices;
 const auto open=[&](const Choice& c){return c.of==decision&&c.chance>0&&(!c.when||state(c.when))&&(c.only==Choice::Only::Always||(c.only==Choice::Only::Hurt&&hurt)||(c.only==Choice::Only::Fit&&!hurt)||(c.only==Choice::Only::Hunting&&hunting)||(c.only==Choice::Only::Calm&&!hunting));};
 float sum=0;for(const auto& c:all)if(open(c))sum+=c.chance;if(sum<=0)return -1;
 float left=std::clamp(dice,0.f,.99999f)*sum;int last=-1;for(int i=0;i<int(all.size());++i)if(open(all[size_t(i)])){last=i;if((left-=all[size_t(i)].chance)<0)return i;}
 return last;
}
// Which point each thing to do belongs to: the one it names, and of several with that name (somebody copied a corner of the
// map, points and all) the nearest. One that names nobody waits there quietly until somebody makes it one.
void linkChoices(std::vector<Decision>& decisions,std::vector<Choice>& choices){
 for(auto& c:choices){c.of=-1;float nearest=1e9f;for(int i=0;i<int(decisions.size());++i){const auto& d=decisions[size_t(i)];if(d.id!=c.id)continue;const float gap=length(d.position-c.position)+std::fabs(d.z-c.z)*4;if(gap<nearest){nearest=gap;c.of=i;}}
  // Looking is always at the flag. Nobody who drags one about should have to work out the angle.
  if(c.of>=0&&c.what==Choice::Do::Look){const Vec2 to=c.position-decisions[size_t(c.of)].position;if(length(to)>.1f)c.yaw=std::atan2(to.y,to.x);}}
}
}
