#pragma once
// The Match's messages: the first byte of every packet (Match.cpp, MatchPlay.cpp). Bump ProtocolVersion
// (Match.h) whenever one changes shape.
#include <cstdint>
namespace retro::net::protocol {
enum Message:std::uint8_t{
 // Control (reliable)
 Hello=1,        // guest -> host: u16 version, u8 character, str name, u8 slot hint (255 none), u8 already playing
 Welcome=2,      // host -> guest: u8 slot, u8 mode, u16 frag limit, u16 time limit (s), u8 friendly fire, u8 max players,
                 //   str map file, str map hash, u8 map index, u8 round, u32 host clock (ms)
 MapRequest=3,   // guest -> host: send me the map
 Ready=4,        // guest -> host: u8 already spawned (a new host's guest playing on)
 Roster=5,       // host -> all: u8 count, {u8 slot, str peer, str name, u8 character, i16 frags, i16 deaths, i16 ping, u8 host|alive|ready}
 Refuse=6,       // host -> guest: str why
 // State (unreliable, newest wins)
 GuestState=10,  // guest -> host: u16 seq, u32 echoed host ms, u16 held ms, player state
 Snapshot=11,    // host -> all: u32 host ms, u8 round, i16 time left (ds, -1 none), u8 over, u8 count, {u8 slot, player state + health}
 Creatures=12,   // host -> guests on or beside that map (co-op): u32 host ms, u8 level, u16 list size, u16 count, {creature}
 Doors=13,       // host -> guests on or beside that map (co-op): u8 level, u8 count, {u8 open, u8 opening}
 Actors=14,      // host -> all (co-op): u32 host ms, u8 count, {u16 actor, u8 level, i16 x y z (1/256 m), u8 yaw, u8 clip,
                 //   u8 phase, u8 field count, {u8 field, zigzag varint value}} (MatchCoop.cpp ActorFields)
 PropState=15,   // host -> guests on or beside that map: u32 host ms, u8 level, u8 count, {u16 id, u8 flags (1 asleep, 2 broken,
                 //   4 carried, 8 liquid byte follows, 16 map byte follows), [u8 map the id was named on], i16 x y z (1/256 m),
                 //   u32 orientation (smallest three, 10 bits each), [u8 liquid level 0-255]} (MatchProps.cpp, ~13 bytes a prop)
 SkinbotPose=17, // host -> guests: u32 host ms, u8 level, flags, body, head, four blade contacts,
                 //   [on hold: u8 victim (255 if local to host), then u8 life and i16 x y z for a guest victim]
 SkinbotSound=18,// host -> guests: u8 level, u8 sound, position, gain, pitch and radius
 PropCarry=16,   // guest -> host: u8 level, u8 map named on, u16 id, i16 x y z (1/256 m), u32 orientation (what its hand holds)
 // Events (reliable)
 SkinbotSquib=19, // host -> guests: u8 level, i16 x y z, i16 direction x y z, u8 power
 Shot=20,        // guest -> host: u8 weapon, u8 level, f32 x y z, i16 direction x y z, u32 seed, u32 view time (host ms)
 ShotFx=21,      // host -> all: u8 shooter, u8 weapon, u8 level, f32 origin, f32 end, u8 kind (0 world, 1 flesh, 2 nothing), i8 normal x y z
 Hit=22,         // host -> all: u8 victim, u8 attacker (255 the world), u8 damage, u8 health after
 Death=23,       // host -> all: u8 victim, u8 killer (255 the world), u8 weapon, u8 respawn (ds)
 Respawn=24,     // host -> all: u8 slot, u8 life, u8 level, f32 x y z, u16 yaw
 Correct=25,     // host -> guest: u8 life, u8 level, f32 x y z (a move the host would not take)
 PickupTaken=26, // host -> others: u8 level, u16 index
 PickupClaim=63, // guest -> host: u8 round, life, level, u16 index, u8 may store first aid
 PickupResult=64,// host -> claimant: same through index, f32 result (-1 refused, 0 taken, >0 health after healing)
 DoorUse=27,     // guest -> host: u8 level, u16 index, u8 opening
 Travel=28,      // host -> all (co-op): u8 level, f32 x y z, u16 angle, u8 map it left, u8 follow (the host went somewhere new;
                 //   with follow on, the host also places the guests who were on the map it left beside it)
 RoundOver=29,   // host -> all: str winner
 RoundStart=31,  // host -> all: u8 round
 PickupsInit=32, // host -> joining guest: u16 count, {u8 level, u16 index}
 Use=33,         // guest -> host (co-op): u8 level, u16 terminal (a switch, lever or lift call the host works for them)
 ScriptFx=34,    // host -> all (co-op): u8 action type, u32 id, i32 value, u16 sound, f32 amount, str text (a script's
                 //   sound, shake, caption, release, ending; or an item for the guest it is sent to)
 PickupBack=36,   // host -> all: u8 level, u16 index (a taken pickup is lying there again)
 StateSync=35,   // host -> all (co-op): u8 flags (1 full, 2 goals), u16 count {u32 id, i32 value},
                 //   if goals: u32 count {u32 objective, u8 status} in announcement order, replacing the whole list,
                 //   u16 count {u32 property, i32 value}; full replaces, otherwise only what changed
 ChatSay=50,     // guest -> host: str text (MatchChat.cpp: the host cleans it, rate-limits it and relays it)
 ChatRelay=51,    // host -> all: u8 slot, str name, str text (a chat line everyone shows, the sender too)
                 //   An older game ignores both (handleEvent drops unknown types), so the protocol stays 1.
 PropThrow=40,   // guest -> host: u8 level, u8 map named on, u16 id, f32 x y z, u32 orientation, f32 velocity x y z, f32 spin x y z
                 //   (its hand let go: dropped, punted or thrown; the host carries on from there)
 PropKnock=41,   // guest -> host: u8 level, u8 map named on, u16 id, u8 kind (0 a blow: v the impulse; 1 damage: v the way; 2 a door dented: id its place),
                 //   f32 at x y z, f32 v x y z, f32 amount
 PropBreak=42,   // host -> all: u8 level, u8 map named on, u16 id, i8 way x y z, u8 taken (the host broke it; shards are each machine's own. taken: it went into somebody's pack)
 PropSpawn=43,   // host -> all: u8 level, u16 id, u8 kind, i16 model, u16 size x y z (mm), i16 x y z (1/256 m), u32 orientation
 PaneBreak=44,   // host -> all: u8 level, u16 breakable (a pane or a wall the host's world lost)
 // MapData (reliable)
 // The rest of the world (MatchWorld.cpp), to the guests on or beside that map; at: i16 x y (1/512 m) and z (1/256 m)
 Fires=45,       // host -> guests: u32 host ms, u8 level, u8 count, {at, u8 kind, u16 seed, u8 skirt half tall (1/64 m), u8 strength,
                 //   u8 age, u8 left (ds)}: every flame on that map; none: it is out
 Burnt=46,       // host -> guests: u8 level, u16 count {u8 map named on, u16 prop, u8 heat (8 C), u8 burnt, u8 alight|live|wet},
                 //   u16 count {u8 kind, u16 index, u8 burnt, u8 alight}, u8 count {u16 cloth, u16 beads, {u8 burnt}},
                 //   u8 count {u8 door, u8 burnt, u8 flags (1 alight, 2 gone)}
 Heard=47,       // host -> one guest: u32 host ms, u8 count, {u8 level, u8 flags (1 z, 2 speech), u16 sound, i16 x y z (1/256 m), u8 gain
                 //   pitch radius, [u16 clip, u16 speaker, u8 priority]}
 Blast=48,       // host -> guests: u8 level, u8 barrel, u8 tile x y, at
 MapState=49,    // host -> guests: u8 level, u16 count {u16 broken pane}, u16 count {u8 x y destroyed tile}, u8 count {i16 x y crate (1/1024 m)},
                 //   u16 count {u16 snapped joint}, u16 count {u8 cloth, u16 bead that came off its clip}
 Arc=52,         // host -> guests: u8 level, u8 sparks, u8 length (1/50 s), u8 strength, at from, at to
 Upset=53,       // host -> guests: u16 actor, u8 fell, at, i16 push x y (1/1024), u8 hurt (a man knocked off his balance)
 Grenades=54,    // host -> one guest: u8 count {u8 level, u8 fuse (1/50 s), u8 danger, at}
 Drones=55,      // host -> one guest: u8 count {u8 slot, u16 owner+1, u8 level, u8 walking, at, u16 yaw, u8 health flash repair phase}
 Hand=56,        // guest -> host: u8 kind (NetHand), u8 creature, u8 level, u16 actor, u32 line, u16 reply
 HandPose=57,    // guest -> host: u16 actor, u8 level, u8 dragged, at, u16 yaw (the man in its hands)
 CrateShove=58,  // guest -> host: u8 level, u8 crate, i8 way x y
 BodyPose=60,    // either way, and the host passes a guest's on: u8 level, u8 flags (1 creature, 2 at rest), u32 slot
                 //   high, u32 slot low, i16 centre x y z, u8 count, {i16 turn w x y z, i16 middle x y z, i16 velocity x y z}
                 //   (a body being dragged: Game::BodyPoseNet; unreliable while it moves, reliable as it comes to rest)
 Pushed=65,      // host -> the guest it happens to: i16 velocity x y (1/512 m/s): thrown back by somebody's shield
 Puddles=61,     // host -> guests: u8 level, u8 count {u8 kind, i16 x y (1/512 m), f32 z, f32 cubic metres}: what is spilt on that map's floors
 Keep=67,        // host -> guests: u8 flags (1 forget the rest), u16 count {u8 what (1 event gone by, 2 dead creature, 3 in the host's
                 //   pocket; |128 no longer; 4 a gun, 5 a thing, for a latecomer), u32, u32} (MatchKeep.cpp)
 Given=68,       // host -> one guest: u8 what (0 thing, 2 medkit, 3 rounds), u32 id, u16 count, str who from (empty: it came back)
 Stir=66,        // host -> guests: u8 level, u8 kind (0 a round past a cloth, 1 a blast by one, 2 a splash), at a, i16 b x y z (1/256),
                 //   u8 reach (1/16), u8 strength (1/64): what moves the guest's own cloth and water
 Dents=62,       // host -> guests: u8 level, u8 count {u8 door, u32 id (a prop's name, a door's place), u8 count {i16 at x y z (1/1024 m),
                 //   i8 in x y z, u8 depth (mm), u8 radius (1/256 m)}}: what has been bent on that map, all of it
 MapChunk=30,    // host -> guest: u32 total, u32 offset, bytes (<= MapChunkBytes)
};
}
