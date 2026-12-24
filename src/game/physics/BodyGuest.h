#pragma once
// A dead body as a guest in the props' solver.
//
// A corpse has its own Vectra space, and for a long time the props near it were cardboard cutouts in there: infinitely
// heavy, deaf, and on rails. A crate went through a man like a bus. Now a body with props in reach is stepped *in the
// props' space*: his sections are ordinary dynamic bodies next to the crate's, so weight, friction and blows go both
// ways without anybody writing a rule about it. Alone on a floor he goes back to his own space and costs what he did.
//
// The renderer owns the corpses (Carcass) and publishes them (Game::publishBody); the game borrows them by weak_ptr,
// because a renderer is allowed to throw a corpse away whenever it likes, and does.
#include "Vectra.h"
#include "../../world/World.h"
namespace retro::vectra {
// Guests' Body::user: this one's place in the step's list times GuestStride, and which part of him, counting down from
// GuestBody. Parts from GuestSolid are the living who are near him (kinematic, his alone); GuestHand is the hand on him.
inline constexpr int GuestBody=-1000000,GuestStride=256,GuestSolid=192,GuestHand=255;
inline constexpr bool isGuest(int user){return user<=GuestBody;}
inline constexpr int guestOf(int user){return (GuestBody-user)/GuestStride;}
inline constexpr int guestPart(int user){return (GuestBody-user)%GuestStride;}
inline constexpr int guestUser(int guest,int part){return GuestBody-guest*GuestStride-part;}
struct BodyGuest {
 virtual ~BodyGuest()=default;
 virtual bool resting()const=0;                              // asleep: something has to touch him first
 virtual bool willing()const=0;                              // false: he is busy with something only his own step does
 virtual void where(Point3& centre,float& radius)const=0;
 virtual void rouse()=0;                                     // what he was lying on is not there any more: up, and find out
 // This frame he is (or is not) the props' to step: the renderer's own clock leaves him alone while he is.
 virtual void adopt(bool taken)=0;
 // One props step, half of one of his own ticks: his sections, joints and the living near him go into `space` as guest
 // `index`; after the step what became of them comes back out.
 virtual void join(const World& world,Space& space,int index)=0;
 virtual void leave(const World& world,Space& space)=0;
 // What the Space asks its caller about a guest's bodies.
 virtual bool meets(const Body& a,const Body& b)const=0;
 virtual bool skinContacts(Space& space,int a,int b,float margin,std::vector<Manifold>& out)=0;
 virtual void groundContacts(const World& world,Space& space,int body,float margin,std::vector<Manifold>& out)=0;
};
}
