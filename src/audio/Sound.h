#pragma once
#include "../core/Math.h"
#include <limits>
#include <cstdint>
namespace retro {
enum class Sound {
 Shot, Pump, Metal1, Metal2, Metal3, Metal4, Concrete1, Concrete2, Concrete3, Concrete4,
 Jump, Land, Pickup, Hurt, SpiderCall, SpiderAttack, SpiderDeath, WaspCall, WaspAttack,
 WaspDeath, BruteCall, BruteAttack, BruteDeath, Music, Machine, Wings, Empty, Exit, Door, PunchSwing, PunchHit, JunkMetal, JunkGlass, JunkSoft, LiftCrash, LiftMotor, LiftCreak, ReactorMusic, LiftSnap, WaterReturn, FreightMusic, WorkerDying, Alarm, AlarmDistant,
 // Open-zone ambience beds and positional loops, then footsteps on painted ground.
 ZoneWind, ZoneForest, ZoneCrickets, ZoneFrogs, FireCrackle, AnomalyHum,
 StepDirt1, StepDirt2, StepDirt3, StepDirt4, StepGrass1, StepGrass2, StepGrass3, StepGrass4, StepGravel1, StepGravel2, StepGravel3, StepGravel4,
 // Area score: one loop per part of the facility (MusicCue).
 MusicUndercover, MusicSubliminal, MusicPitchBlack, MusicHeat, MusicDarkness, MusicLastChapter, MusicDeathClose,
 // The sting under an area title card.
 AreaTitle,
 // Hiding lockers: the latch, a hinge creak, the leaves shutting, a guard
 // ripping them open (and its sting), and a knock from inside.
 LockerLatch, LockerCreak, LockerShut, LockerBang, LockerSting, LockerKnock,
 // Being seen: the player's sting on a guard's '!', the tick as his '?' goes up, and a guard's radio keying.
 DetectSting, SuspicionTick, RadioSquelch,
 // The loop under ALERT and EVASION.
 MusicAlert, GlassShatter, BottleBreak, WoodBreak, WoodImpact, PlasterBreak,
 // The player's handgun: the shot, the dry click, the magazine out and in, the slide released.
 PistolShot, PistolDry, PistolMagOut, PistolMagIn, PistolRack,
 // A live lead's clip arcing as it tears off, and the crackle after (leadArc keeps its sparks in time).
 LeadArc,
 // The sound bank (SoundBank.h): sounds a map places by name. Beds that loop,
 // then single sounds, stingers and the plant's announcement voice. Resources
 // 2370 on, in this order (tools/audio/import_horror_sfx.py).
 AmbVent, AmbAirConditioner, AmbFan, AmbLightBuzz, AmbFluorescent, AmbStatic, AmbRadioStatic, AmbWaterDrip, AmbGasLeak, AmbDrone, AmbHaunting, AmbCrying, AmbMechanical, AmbMetalTapping,
 OneMetalCreak, OneMetalMoan, OneMetalBang, OneMetalDrag, OneMetalFall, OneGlassBang, OneDistantYell, OneDistantYell2, OneHouseCreak, OneDebris, OneMonsterGroan, OneMonsterBreath, OneMonsterGrowl,
 Sting, StingPiano, StingScratch,
 PaAccessDenied, PaAccessGranted, PaDoorsLocked, PaDoorsUnlocked, PaContainmentBreach, PaEvacuate, PaCautionHazard, PaVentilationOffline, PaUnauthorized, PaSystemLockdown, PaBackupGenerators, PaHostileDetected,
 // Chapter 2's area scores (MusicCue Research and Clinic): resources 2412 and
 // 2413, straight after the bank.
 MusicResearch, MusicClinic,
 // Deaths and pain (tools/audio/import_horror_sfx.py VOX, resources 2600 on, in this order):
 // the transformed workers' four death groans, then two gasps for a scripted person hit.
 // The people's own cries are takes in the NPC voice bank (NpcVoiceCatalog.h, Down/Hurt/LastGasp).
 VoxTransformedDeath1, VoxTransformedDeath2, VoxTransformedDeath3, VoxTransformedDeath4, VoxGasp1, VoxGasp2,
 // Bullet hitting standing water: resource 248 (assets/audio/water-splash.sfx).
 WaterSplash,
 // The MAC-11 (the shot, the dry click, the magazine out and in, the bolt
 // slamming home) and spent cases landing, brass and a shotgun shell:
 // resources 3346 on, in this order (tools/audio/import_mac11_sounds.py).
 MacShot, MacDry, MacMagOut, MacMagIn, MacRack, CasingBrass, CasingShell,
 // Skinbot's positional Foley and electric motor, resources 3401-3406.
 SkinbotBlade, SkinbotJoint, SkinbotMotor, SkinbotHit, SkinbotSurge, SkinbotScrape,
 // The city (SoundBank.h too; tools/audio/import_city_sfx.py, resources 3500 on): three beds, then single sounds.
 CityBirds, CityStreet, CarEngine, CarPass, CarPassFast, CarHorn, CarDoor, SirenFar,
 // The interface: the hologram menu's hum, moving through it, choosing (tools/audio/import_ui_sfx.py, 3600 on).
 UiHum, UiMove1, UiMove2, UiSelect,
 // Its hiss, a feed changing or the picture tearing, and the projector spitting.
 UiHiss, UiStatic, UiSpit1, UiSpit2, UiSpit3, UiSpit4, UiSpit5, UiSpit6, UiSpit7,
 // The handgun through its suppressor: resource 3616 (tools/audio/import_pistol_quiet.py).
 PistolQuiet,
 Count
};
// AudioEngine maps every sound from ZoneWind on to consecutive library resources
// and AreaTitle, the locker sounds, the detection sounds and the alert loop to their own: a sound appended after them
// needs its resource mapped there explicitly, or it would load an unrelated file.
// GlassShatter to PistolRack take consecutive resources from 2255 (the pistol from 2260); LeadArc is mapped on its own;
// the bank block (AmbVent on) and Chapter 2's two scores after it take consecutive resources from 2370;
// the Vox block takes consecutive resources from 2600; the MAC-11 block (MacShot on) from 3346.
static_assert(int(Sound::Count)==int(Sound::PistolQuiet)+1&&int(Sound::PistolQuiet)==int(Sound::UiSpit7)+1&&int(Sound::UiHum)==int(Sound::SirenFar)+1&&int(Sound::CityBirds)==int(Sound::SkinbotScrape)+1&&int(Sound::SkinbotBlade)==int(Sound::CasingShell)+1&&int(Sound::MacShot)==int(Sound::WaterSplash)+1&&int(Sound::WaterSplash)==int(Sound::VoxGasp2)+1&&int(Sound::VoxTransformedDeath1)==int(Sound::MusicClinic)+1&&int(Sound::MusicResearch)==int(Sound::PaHostileDetected)+1&&int(Sound::AmbVent)==int(Sound::LeadArc)+1,"map the new sound's resource in AudioEngine");
inline bool gunshotSound(Sound s){return s==Sound::Shot||s==Sound::PistolShot||s==Sound::MacShot||s==Sound::PistolQuiet;}
// Footsteps: the facility's metal and concrete plus the zone's dirt, grass and gravel.
inline bool footstepSound(Sound s){return (s>=Sound::Metal1&&s<=Sound::Concrete4)||(s>=Sound::StepDirt1&&s<=Sound::StepGravel4);}
// A finite z captures the emission origin even when the player's own sound is
// mixed at the listener. NaN retains legacy events without authored elevation.
// aiRadius: how far the AI hears it (0: by its kind and gain; below 0: never,
// a sound for the player's ears alone).
struct SoundEvent { Sound sound; Vec2 position{}; float gain=1, pitch=1; bool spatial=false; float radius=17; float z=std::numeric_limits<float>::quiet_NaN(); int speech=-1; size_t speaker=0; int speechPriority=0; float aiRadius=0;int owner=-1;
 bool told=false; };   // told: every machine in a match has this one already (or it came from the host): not passed on
}
