#pragma once
#include "../audio/Sound.h"
#include <cstdint>
namespace retro {

// Compact combat tables for industrial-horror loadouts. Add a WeaponDef row to
// expand firearms; fists stay a MeleeDef so holster/stow does not need a gun stub.
// MachinePistol: the MAC-11, a full-auto sidearm worn at the hip (docs/Systems/weapons.md): its own .380 pool,
// box and pickup, key 4 and the wheel after the handgun.
// Sniper: the bolt-action rifle (docs/Systems/weapons.md): five rounds of .308, one hit for most things, a head hit doubly so,
// a slow bolt and a slower reload, a scope on the aim. Key 5.
enum class WeaponId : std::uint8_t { Fists=0, Shotgun=1, Handgun=2, MachinePistol=3, Sniper=4 };

struct HitscanDef {
 float maxRange=18.f;
 float coneBase=.38f;
 float conePerMeter=.018f;
 float dmgNear=34.f,dmgMid=28.f,dmgFar=21.f;
 float nearDist=4.f,midDist=9.f;
 float actorDamage=34.f;
 float closeHitStop=2.5f;
 float ragdollImpulse=2.5f;
 float propImpulse=6.f;
 float headMultiplier=1.f;   // a hit in the top fifth of a creature's body deals this times the damage (the sniper rifle)
};

struct GunCycleDef {
 float fireCooldown=.55f;
 float reloadTime=.62f;
 float reloadKick=.18f;
 float pumpSoundAt=.12f;
 float boltStart=.08f,boltEnd=.42f;
 float autoHolsterAfter=.42f;
 float raiseHolster=.05f;
 int tubeCapacity=6;
 int pickupAmount=16;
 Sound fireSound=Sound::Shot;
 Sound pumpSound=Sound::Pump;
 Sound emptySound=Sound::Empty;
 // Player magazine weapons (appended, so the positional guard row keeps its
 // meaning). A semi-automatic gun fires once per trigger press. A magazine
 // reload from empty takes emptyReloadTime and ends with the slide released.
 // magOutAt/magInAt/rackAt are fractions of the reload; 0 plays no sound.
 bool semiAuto=false;
 float emptyReloadTime=0.f;
 float magOutAt=0.f,magInAt=0.f,rackAt=0.f;
 Sound magOutSound=Sound::Empty,magInSound=Sound::Empty,rackSound=Sound::Pump;
 const char* caliber="12 GA";
 // Full automatic (appended): held, it fires every fireCooldown, the remainder
 // carried so the rate holds at any frame rate. Each round climbs the view by
 // recoilClimb (pitch units, 140 a radian) and wanders it by up to recoilYaw
 // (radians); the climb comes back by recoilReturn of itself once the trigger
 // is let go. Each round blooms the spread by spreadPerShot (radians, to
 // spreadMax), which settles at spreadSettle radians a second; spreadAimed
 // scales it all down the sights.
 bool fullAuto=false;
 float recoilClimb=0,recoilYaw=0,recoilReturn=0;
 float spreadBase=0,spreadPerShot=0,spreadMax=0,spreadSettle=0,spreadAimed=1;
};

struct MeleeDef {
 float damage=28.f;
 float range=1.35f;
 float facingDot=.72f;
 float swingCooldown=.58f;
 float impactAt=.22f;
 float animLen=.48f;
 float guardFrontDot=.3f;
 float guardScale=.3f;
 float vrCooldown=.38f;
 float vrMinSpeed=1.2f;
 float clutterDamage=5.f;
 float paneDamage=15.f,propImpulse=3.f;
 float barrelDamage=150.f;
 float barrelRadius=3.5f;
};

struct WeaponDef {
 WeaponId id=WeaponId::Shotgun;
 const char* label="SHOTGUN";
 HitscanDef hitscan{};
 GunCycleDef cycle{};
 // How the backpack carries it: a small arm (two small slots) or a large one (two large slots), its weight in kilograms
 // and a line about it. Anything past the slots rides in the grid. Nothing else about the screen knows this weapon.
 bool smallArm=false;float kilograms=2.f;const char* blurb="";
};

inline constexpr MeleeDef kUnarmedMelee{};
// The player's firearms, in wheel order. The handgun is the Cleanup sidearm
// taken off a body: a 12-round magazine, a tighter cone and lighter hits than
// the shotgun (about five body hits for a Cleanup soldier). The MAC-11 is the
// full-auto machine pistol: 32 rounds of .380 at eighteen a second, lighter
// hits than the handgun that fall away fast with range (9 body hits for a
// Cleanup soldier, half a second of fire), its spread blooming as it is held.
inline constexpr WeaponDef kWeapons[]={
 {WeaponId::Shotgun,"SHOTGUN",{},{},false,3.4f,"Pump action, twelve gauge. Loud enough to bring everything on the floor."},
 {WeaponId::Handgun,"HANDGUN",
  {24.f,.2f,.009f,20.f,16.f,12.f,6.f,14.f,20.f,0.f,1.1f,2.8f},
  {.2f,1.5f,.06f,0.f,0.f,0.f,.42f,.05f,12,12,Sound::PistolShot,Sound::Pump,Sound::PistolDry,
   true,1.9f,.14f,.58f,.84f,Sound::PistolMagOut,Sound::PistolMagIn,Sound::PistolRack,"9MM"},true,.9f,"Nine millimetre sidearm."},
 {WeaponId::MachinePistol,"MAC-11",
  {20.f,.12f,.006f,10.f,7.f,4.f,4.f,10.f,9.f,0.f,.8f,1.6f},
  {1/18.f,1.35f,.10f,0.f,0.f,.05f,.42f,.05f,32,32,Sound::MacShot,Sound::Pump,Sound::MacDry,
   false,1.9f,.30f,.765f,.824f,Sound::MacMagOut,Sound::MacMagIn,Sound::MacRack,".380",
   true,1.05f,.0045f,.6f,.006f,.007f,.075f,.16f,.45f},true,1.6f,"Machine pistol, .380. Empties itself fast."},
 {WeaponId::Sniper,"SNIPER RIFLE",
  {100.f,.01f,.0003f,95.f,95.f,85.f,30.f,80.f,95.f,0.f,3.f,9.f,3.f},
  {1.7f,3.1f,.5f,.55f,.5f,1.1f,.6f,.05f,5,10,Sound::Shot,Sound::Pump,Sound::Empty,
   true,3.6f,.12f,.45f,.82f,Sound::Pump,Sound::PistolMagIn,Sound::Pump,".308"},false,6.2f,"Bolt action with a scope. For what you would rather not meet."},
};
// A head hit with the sniper rifle: damage times this, and the hit is marked.
inline constexpr float kSniperHeadMultiplier=3.f;
// The scope: the view's field of view divided by this while the rifle is at the eye.
inline constexpr float kSniperZoom=4.f;

inline constexpr int weaponCount(){return int(sizeof(kWeapons)/sizeof(kWeapons[0]));}
// NPC sidearm uses the same first-hit ballistics, with a compact magazine and
// lower impulse. The player's authored firearm inventory remains separate.
inline constexpr WeaponDef kGuardHandgun{WeaponId::Handgun,"HANDGUN",
 {18.f,.05f,.004f,10.f,8.f,6.f,4.f,9.f,10.f,0.f,.7f,2.f},
 {.32f,1.8f,.08f,0.f,0.f,0.f,.42f,.05f,12,12,Sound::Shot,Sound::Pump,Sound::Empty}};

// NPC meaning: a guard's sidearm is kGuardHandgun, a long gun the shotgun row.
inline const WeaponDef& weaponDef(WeaponId id){
 if(id==WeaponId::Handgun)return kGuardHandgun;
 for(const auto&def:kWeapons)if(def.id==id)return def;
 return kWeapons[0];
}
// Player meaning: the kWeapons row (Fists falls back to the shotgun's cycle).
inline const WeaponDef& playerWeaponDef(WeaponId id){
 for(const auto&def:kWeapons)if(def.id==id)return def;
 return kWeapons[0];
}
constexpr bool playerFirearm(WeaponId id){return id==WeaponId::Shotgun||id==WeaponId::Handgun||id==WeaponId::MachinePistol||id==WeaponId::Sniper;}
// The sidearms: carried at the hip, drawn one-handed from the holster.
constexpr bool sidearm(WeaponId id){return id==WeaponId::Handgun||id==WeaponId::MachinePistol;}

inline float hitscanDamageAt(const HitscanDef& def,float along){
 return along<def.nearDist?def.dmgNear:(along<def.midDist?def.dmgMid:def.dmgFar);
}

inline WeaponId nextFirearm(WeaponId current,int delta){
 if(weaponCount()<=0)return WeaponId::Shotgun;
 int index=0;for(int i=0;i<weaponCount();++i)if(kWeapons[i].id==current){index=i;break;}
 index=(index+delta)%weaponCount();if(index<0)index+=weaponCount();
 return kWeapons[index].id;
}

}
