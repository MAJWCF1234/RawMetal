// Peeking. Q and E already have jobs (a knockout, using things), so they keep them: with somebody to knock out or something to
// use, that is what the key does. With neither, held down, it puts your head round the corner on that side. Only your head and
// the gun go: your body stays behind the wall. Whatever can see your head can see you, or it would be a periscope.
#include "Game.h"
#include <algorithm>
#include <cmath>
namespace retro {
namespace {constexpr float Reach=.44f,Clear=.13f,Speed=11;}
// How far the head can go that way before there is a wall, a door or a cupboard in its ear.
float Game::leanRoom(int side)const{
 const Vec2 out{-std::sin(m_player.angle)*float(side),std::cos(m_player.angle)*float(side)};const float z=m_player.z+m_player.eye;float room=0;
 for(float d=.08f;d<=Reach+.001f;d+=.04f){const Vec2 at=m_player.pos+out*(d+Clear);
  if(!m_world.rayClear(m_player.pos,z,at,z,true,true)||!m_world.fits(at.x,at.y,z-.1f,.2f))break;room=d;}
 return room;}
void Game::updateLean(const InputState& input,float dt){
 const std::array<bool,2> key{input.subdue,input.use};
 const bool can=!m_vrInputActive&&!input.vrTracked&&!dead()&&!m_won&&!m_paused&&!m_inventoryOpen&&m_player.grounded&&!m_player.prone&&!climbing()&&!swimming()&&hiddenLocker()<0&&!captured()&&heldNpc()<0&&!handlingBody()&&!holdingClutter()&&!crewWatching()&&!talking();
 for(int k=0;k<2;++k){
  if(key[k]&&!m_leanHeld[k])m_leanKey[k]=can&&!input.sprint&&nearbyTakedown()<0&&(k==0||!interactionHint());
  if(!key[k]||!can||input.sprint)m_leanKey[k]=false;
  m_leanHeld[k]=key[k];}
 const int side=int(m_leanKey[1])-int(m_leanKey[0]);const float want=side?float(side)*leanRoom(side):0.f;
 // Turned into a wall while leaning: the head comes in at once, not in its own time.
 if(m_player.lean!=0){const int s=m_player.lean>0?1:-1;const float room=leanRoom(s);if(std::fabs(m_player.lean)>room)m_player.lean=float(s)*room;}
 m_player.lean+=(want-m_player.lean)*(1-std::exp(-Speed*dt));if(std::fabs(want-m_player.lean)<.004f)m_player.lean=want;
}
}
