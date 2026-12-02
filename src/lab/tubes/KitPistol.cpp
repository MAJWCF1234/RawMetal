// The handgun in first person, filmed for looking at: held, aimed, fired and reloaded. KIT_WHO picks the body
// (3 Kit, the default; 0 Claire, to compare the same moments). No judgement is made here: the pictures are the point.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include <cstdio>
#include <cstdlib>
namespace retro::lab { namespace {
const bool kitPistol=add({
 .name="kit-pistol",.summary="the first-person handgun: hip, aim, fire and reload (KIT_WHO=0 for Claire)",
 .fixtures={"kit-pistol"},
 .setup=[](Scene& s){const char* who=std::getenv("KIT_WHO");LabAccess::settings(s.g()).character=who?std::atoi(who):3;LabAccess::playerCamera(s.g());LabAccess::setGod(s.g(),true);SoftwareRenderer::setThirdPerson(false);},
 .step=[](Scene& s,float){if(s.frame==1)LabAccess::equipKitTest(s.g(),WeaponId::Handgun);
  LabAccess::player(s.g()).pitch=0;s.input.guard=s.frame>=90&&s.frame<150;s.input.fire=s.frame==160||s.frame==190;s.input.reload=s.frame==230;},
 .capture=[](Scene& s,const Frame&){const bool still=s.frame==80||s.frame==140||s.frame==163;
  if(still||(s.frame>=232&&s.frame<=408&&s.frame%16==8)){char l[16];std::snprintf(l,sizeof l,"p%03d",s.frame);s.shoot(l);}},
 .metrics=[](Scene& s,Report& r){r.check("filmed",s.frame>=408);},
 .teardown=[](Scene& s){LabAccess::settings(s.g()).character=0;SoftwareRenderer::setThirdPerson(false);}
});
}}
