# Multiplayer

With pictures: [Together](../Tech/together.md).

DepthWorks plays deathmatch on custom maps and co-op through Epic Online Services (EOS), free, player-hosted.

## Layers (src/net/NetTypes.h is the contract)

1. **Session**: who plays together.
   - It handles signing in (EOS Connect with a Device ID, so players need no Epic account), lobbies (host, browse, join code, quick match) and peer-to-peer packets between lobby members.
   - **EosSession** (src/net/EosSession.cpp) is the real session.
   - **LoopbackSession** (src/net/Loopback.cpp) runs in memory for tests: several sessions in one process on one LoopbackHub.
2. **Match** (src/net/Match.cpp): the game over a Session.
   - The host's game is the truth. Guests send their input and shots; the host sends back what happened.
   - Deathmatch and co-op rules, spawns, respawns and scores.
   - A guest who lacks the map is sent the host's .rmc file.
   - The Match fills `Game::m_remotePlayers` and `Game::m_matchView`.
3. **Presentation**: the levelled-up title menu with MULTIPLAYER, the multiplayer menus, the scoreboard (Tab), the kill feed, and other players drawn as Claire or the Limitator. It reads only `Game::remotePlayers()` and `Game::matchView()`, and calls the Session.

Nothing below Session knows about the game. Nothing in the game knows about EOS.

## Finding each other

- **Browser:** public games are listed, filtered by mode and map, sorted by ping.
- **Join code:** six characters such as `K7QM-2X`, with no 0, O, 1, I or L. Private games are reached only this way.
- **Quick match:** joins the fullest open game of a mode, or hosts one.
- **NAT:** EOS P2P punches through and falls back to Epic's relays, so nobody needs port forwarding.
- **Host leaves:** the lobby passes to another member. The game carries on under the new host, in deathmatch and in co-op ("Going on" below).

## Channels

| Channel | Carries | Delivery |
|---|---|---|
| 0 Control | hello, welcome, rules, goodbye | reliable |
| 1 State | snapshots | unreliable, newest wins |
| 2 Events | shots, hits, deaths, pickups, chat | reliable |
| 3 MapData | the .rmc file in chunks | reliable |

## Maps

- The `MULTIPLAYER` record and `SPAWN` records of a custom campaign arrive as `CustomCampaign::multiplayer` (src/world/World.h).
- The Campaign Builder sets them on its Multiplayer page, with a spawn tool.
- A campaign with neither still plays: every mode is on, and spawns are found on open floor of the start map.
- **Record syntax** (map format v2, named fields only, so the file needs `FORMAT|2`):
  ```
  MULTIPLAYER|deathmatch=1|coop=1|dmmap=-1|maxplayers=8|fraglimit=20|timelimit=10|friendlyfire=0
  SPAWN|map=0|x=12.5|y=4|z=0|yaw=90|team=0
  ```
- **MULTIPLAYER** (at most one): `deathmatch`, `coop`, `friendlyfire` 1 or 0; `dmmap` -1 (the start map) or a map of the campaign; `maxplayers` 2-16; `fraglimit` 0-999 (0 none); `timelimit` 0-120 minutes (0 none). A field left out keeps its default.
- **SPAWN** (at most 64): `map`, `x` and `y` are needed. x and y are metres in that map (0-24), `z` the floor the player stands on (absolute, as the MAP spawn height), `yaw` degrees (0 east, 90 south), `team` 0 (anyone) to 4. z, yaw and team default to 0.
- **An arena can cover several maps.** A deathmatch takes the SPAWNs of `dmmap`, and of every map with a SPAWN that touches it edge to edge, directly or through others with one. SPAWNs on a map that does not touch are left out.
- A bad value is refused with the line and the field named (src/world/CustomCampaign.cpp `readMultiplayerRecord`).
- The fields ride on map 0 like every campaign-wide record's, so `exportRmc` writes them back as they were written, under CAMPAIGN.
- **Computer players** (`MatchBots.cpp`): `bots=0..15` fills a deathmatch up to that many, `botskill=0..2` is how well they aim. The host's menu starts from the map's numbers and can change both.
  - Each one is a slot the host plays: it walks the navigation grid, picks up guns, sees only what is in front of it and not behind a wall, and dies and comes back like anybody. Guests get it as an ordinary player and need nothing new.
  - **How it thinks.** An empty gun and nothing to pick up sends it walking or into cover, never to a stop. It looks ten times a second and changes its mind eight times a second (`Bot::Plan`). Noticing somebody takes a moment, longer from the corner of the eye or far off (`noticed`). It remembers where they went and how fast, hears shots and running, and knows roughly where a hit came from. Out of sight it hunts, holds the corner, comes round another way or hides, depending on its nerve and patience, which come from its name.
  - **Hurt, empty or outnumbered**, it looks for a place nearby that whoever is shooting cannot see (`botCover`), reloads there and comes back. It carries every gun it finds and picks by distance.
  - **Aim** is a throw that lands near the target and settles, with a tremor that grows with movement (`botskill` scales both). It is never exactly on.
  - **Routes** treat a shut door as a way through (`World::DoorPlan`); a plain graph query calls such a room a box. A thing it could not reach is left alone, twice as long each time.
  - `engine.bots-arena`, `-industry`, `-easy` and `-deadly` in the lab play three-minute matches on the real maps and print what gives a bot away: time standing still, life length, rounds a kill, how much of the place it uses, time in each plan.
  - Give them ideas with a DECISION (map-format.md).
  - Somebody joining a full match takes a computer player's place. They are not counted as people in the lobby.
- The Campaign Builder: the **Multiplayer** tab on the right sets the record in plain words and warns when deathmatch is on with fewer than 4 spawns on its map. The **Spawn** tool (People) places spawns: a ghost figure with an arrow follows the pointer on the plan and in 3D, R turns it, a click sets it down. tools/Level Editor/EDITOR.md has the rest.
- The Starter Map shows it off: deathmatch in the Ground paint yard, with 8 spawns round its middle.
- **Tests:** `--each-test=map-format` / `engine.map-format` (parse, defaults, refusals, round trip, the Starter Map's spawns); `RawMetalEditor.exe --multiplayer-test` (also inside `--editing-test`).

## Credentials

- `src/ThirdParty/EOS/eos_config.json` is gitignored, because the repository is public. It is baked into the exe at build time.
- Without it, or when the SDK cannot load, the Session is Offline: the MULTIPLAYER menu says why, and the game plays on alone.
- The EOS DLL (and XAudio 2.9 for voice, resource 5991) is packed inside the exe and unpacked to `%LOCALAPPDATA%\RawMetal\eos\` on first use, so there is still one exe.
  - Resource 5990: the asset packer's LZMS record (`RawMetalAssetPacker --pack-file`), 19.5 MB down to 5.7 MB. The folder is named after the record's hash, so a new SDK unpacks beside the old one.
  - The import library is delay-loaded; the session loads the unpacked DLL by full path before the first EOS call.
- The EOS product version follows app.rc's ProductVersion. Lobbies carry it as `version`: the browser and quick match list only the same version, and a code for another version says so.
- Sign-in, lobby results and SDK warnings go to `RawMetal-eos.txt` beside the exe. The client secret is never written.

## Packets over EOS

- Socket `DepthWorks`. Reliable sends are ReliableOrdered; the rest are UnreliableUnordered. Relays are allowed.
- Every EOS packet starts with a one-byte header, so an unreliable message holds at most 1169 bytes (`EosUnreliableMax`); a bigger one is refused (`send` returns false).
- A reliable message up to 64 KB (`EosReliableMax`) is cut into fragments and arrives whole.
- Connections are accepted only from members of the current lobby.

## State kept network-friendly

- `AvatarPose` is sent as it is for VR players. `solveAvatar` is pure, so a remote body poses the same as the local one. Its hand, back and hip slots (WeaponId+1, the MAC-11 is 4) take three bits each.
- `RemotePlayer::character` picks the body: 0 Claire, 1 the Limitator.

## The Match (src/net/Match.cpp, MatchPlay.cpp)

- **Game's frame:** `Game::update` ticks the Session, makes a Match when the Session is in a lobby, runs the game's own frame, then the Match. The Match reads the session's state, members and host (it never takes its events, which stay for the menus). It is dropped, and the title comes back, when the session leaves, the lobby closes or the match ends; quitting to the title from the pause menu leaves the lobby.
- **In a match:** no loading, and only a co-op host saves ("Going on" below); the pause menu does not stop the world.
- **Joining:**
  - A guest sends hello (name, `Settings::character`, protocol version). The host answers welcome: slot, rules, the map's file name and content hash (`contentHash`, FNV-1a 64; `mapFileHash` for a file).
  - A guest without that exact file asks for it. The host streams it on MapData in chunks of 1100 bytes, and the guest saves it as `custom maps/Downloaded/<name>.rmc`, loads it and starts.
  - Deathmatch plays `multiplayer.deathmatchMap` (-1 the start map); co-op plays the start map.
- **State:**
  - Guests send their own state at 30 Hz; the host sends everyone's at 20 Hz. Both are unreliable, newest wins.
  - A player is 20 bytes in a snapshot (80 in VR, with the avatar pose): feet, angles, velocity, stance, weapon, shots, reload, life, torch and locker (protocol 2), health. A snapshot of 8 players is 170 bytes, and a guest's own state is 28. That is 3.3 KB/s down and 0.8 KB/s up per guest, and 23 KB/s out of the host to 7 guests. These are payload figures; EOS adds its own headers.
  - Health is the host's to keep. A guest reporting less than the host has is a new wound (a fall, a hazard), except just after the host healed them (`Match::give`): for 1.5 s, or until they report the new number, only what they lost since counts.
  - Others are drawn 100 ms behind, in the host's clock.
  - Movement is the guest's own. The host refuses a move too fast or through a wall, and sends a correction. Every respawn and correction bumps the player's `life`, so older reports are ignored.
- **Shots:**
  - The host traces every shot, its own included (`Game::shoot` hands it to `Match::localShot`), against the world and every player's stance hull.
  - Players are rewound to the time the shooter saw (at most 0.3 s). They are lent to `traceShot` as `Game::NetBody` and come back as `ShotKind::Player`, index slot+1.
  - Damage, hits, deaths and the shot's marks go to everyone.
- **Deathmatch:**
  - No creatures.
  - Players spawn at the map's SPAWN records, or on open floor spread from the start. A respawn comes after 3 s, at the spawn farthest from living opponents, with full health. Deathmatch starts bare: guns and ammunition are taken from the map, a taken pickup is gone from every screen, and it lies there again 30 s later, or after the map's own `respawn=` (`Match::PickupRespawn`, `Game::restockPickups`, on the host's word). Guests count too, so whoever inherits the match carries on from the same second.
  - A co-op map with `downed=bleed` has no timed respawn: players bleed, go down and are dragged to a med bay ([operations.md](operations.md)). `Match::crewFall` asks before a death, `Match::watchCrew` is the view of whoever is down.
  - The frag or time limit ends the round, and the host starts the next 10 s later.
- **Co-op:**
  - Guests' minds and scripts are off (`Game::m_netCreaturesRemote`, `m_netScriptsOff`): creatures, guards, civilians, escorts and engineers think on the host only, and scripts run there. Each guest is sent the creatures (15 Hz) and doors (5 Hz) of the map it stands on and the maps stitched beside it, and the people (10 Hz).
  - Players may be on different maps at once: see "Several maps at once" below.
  - Protocol 17 requires matching builds. A guest asks for one pickup at a time (PickupClaim). The host checks the round, life, map, reach and availability before granting it to one player (PickupResult). Only that guest gets the item or healing. Everyone else receives PickupTaken. The host also calls PickupBack when a pickup respawns, even with the inventory open.
  - The host samples airless zones and water at each player's eyes in that player's own map, including rooms sharing an origin. Leaving clears the slot's breath and choke timers.
  - The host changing map does not move anyone: every map with a player on it runs. With `COOPFOLLOW ON` (host console) the host places the guests who were on the map it left beside it.
  - A downed player returns beside the host after 10 s. Friendly fire follows the map's setting.
  - The host's minds know every player: see "One path" below.

## One path: every player, one list (Game::players())
Single player and co-op run the same code. Scripts, creatures and people read `Game::players()`, never `m_player` alone; single player is that list with one entry, the local player (id 0, its body `&m_player`, live). On a co-op host the Match adds each guest's body (src/net/MatchCoop.cpp `syncBodies`): id is their slot (the host is slot 0), feet in the active chunk's frame like `m_player`, stance, eye, angles, health as the host counts it. The only difference between single player and co-op is how many players are in the list, and on a guest that the minds run on the host. What a mind reads beyond the body comes through `playerVelocity`, `playerLit` (light on them: `Game::lightAt`, the formula the local exposure uses, measured on the host for a guest), `playerHidden` (shut in a locker) and `playerTorch`. A blow on a player goes through `Game::hurtPlayer`: the local player takes it as `receiveDamage` did; a guest's is queued (`m_netHurts`) and the Match takes it off that guest (`damage`, then Hit and Death to everyone, so the guest's health comes from the host).
- **Scripts:**
  - A SCRIPT_EVENT is tested for each player (`scriptEventReadyFor`): on its map, its gates, inside its box. It fires for the first player it is ready for, or with `players=all` (map format 2) only when it is ready for every player. `@health` and `@map` read the player tested; `@kills`, `@remaining`, states and entity properties are the world's.
  - A timed sequence starts when any player stands in its box (and looks at its actor when it asks). On a guest only the host starts one; its clock comes over.
  - ITEM and TAKE go to the player who fired the event: the host's own, or sent to that guest (ScriptFx). Sounds, shakes, captions (MESSAGE, its `{state}` filled in on the host), RELEASE and the ending go to everyone (`Game::m_scriptFx`, drained by the Match after the frame).
  - A guest's hand on a terminal (a switch, a lever, a lift call: `Game::operateTerminal`) is sent to the host (Use), which works it for them: the state it throws, the lift if that guest stands in it, the reactor console, the cursed equipment it wakes. The screen and its sounds are the guest's own. Doors were already sent (DoorUse).
  - Protocol 17 sends the ordered objective list whenever its contents or priority change, on join and on full refresh. A 32-bit count replaces the previous 255-entry limit. A zero-length list clears the journal.
  - The state store reaches guests (StateSync, reliable): every named state, objective and entity property that changed, every 0.2 s; the whole store every 10 s and to a guest who joins (it replaces theirs). So a guest's HUD (objectives, `{state}` captions, lamps switched by states, sequence captions and voiced cues, lift and props frozen by a property) shows what the host's does, and a hand-over would know it. Running clocks (sequence timers, people's idle and step counters, the lift, the storm) are sent when they start or stop and once a second between; a guest runs them itself and takes the host's value only when it has drifted more than 0.5 s. Each player's own states stay theirs (`flashlight_on`, `player_locker`), and the minds' working states (the top bit, `actorAiState`) stay on the host.
- **Creatures** (`Game::creatureTarget`, src/game/ai/enemy/EnemyAI.cpp): each think, a creature picks its prey from the living players. One player: that one, nothing weighed. Several: each is scored through the creature's own senses and the stealth rules it always used: in sight now (`aiCanSee` from its eyes, a locker hides) +40; the player who wounded it in the last 6 s (`Enemy::aggro`, set by any player's shot, a guest's included) +25; near where it last knew someone (what it saw or heard last) +12; each metre nearer +1; each other creature close by already on that player -8, so a pack spreads. It keeps its prey unless another scores 6 more, and never changes within a second of choosing. Downed and dead players are no one's prey. The rest of its think (recognition at its notice time, crouch, speed and light; the stalker's stare-down against that player's gaze; the lunge, the bite, the swing) runs against that player's body. A guest's footsteps are heard as the local player's are: the host makes them into sounds from the guest's speed and stance (`stepHeard`); their shots were already sounds on the host. Grapples: the Transformed's and the Snatcher's holds bite a guest as they bite you, but only the local player is pinned and hauled (a guest's body moves on its own machine); creatures that take the player out of a locker (LockerCapture) only do it to the local player. A recurring hunter's ear (`m_playerNoise`) is the local player's alone.
- **Guards and people** (src/game/ai/guard, src/game/ai/friendly): a guard's targets (`AiTargetRef` kind Player) carry the player's id as their index (single player: 0). He considers every player (`guardThreat`), sees each by the same cone, range, crouch and light (`guardCanSee`), makes them out by the same rate (`aiRecognitionRate`), blames the nearest player for a body he finds, and his fire is traced against every player's body (`traceShot` with the players) and lands through `hurtPlayer`. A crouching player near a civilian has him crouch; escorts keep with the nearest player; nobody walks through any player's body. The stings and ticks of being seen are the local player's own. Holding a player at gunpoint, hauling them out of a locker and detaining them are the local player's only (the hold moves the body); a guest who hides is still out of every guard's sight.
- **People on guests** (Actors, 10 Hz, unreliable): each guard, civilian and escort who thinks: feet, facing, clip and phase, and the fields their weapon, crouch, hold and cards are drawn by when not zero (MatchCoop.cpp `ActorFields`). A guest eases them to it (as creatures) and runs none of their minds, combat, drones or grenades.
- **Bandwidth per guest** (payload, `--net-test` measures it): a person is 13 bytes plus about 3 bytes for each live field (an armed guard in a fight about 30), so ten at 10 Hz is 1.5-3 KB/s; the state store at rest is under 0.1 KB/s and a burst of script changes is 8 bytes a state; a script effect is 16 bytes and its text. Creatures (unchanged) are 20 bytes each at 15 Hz. Up, a guest adds 4 bytes per terminal used.
- **Hands, sounds, fires, blasts:** see "What a guest sees, hears and does" below.
- **Not sent:** the scripted breach of map 14's receiving bay runs on each machine as before.
- **The host leaves:** the new host carries on from its own state, and the others hello it again. In co-op that state is topped up first: see "Going on".

## What a guest sees, hears and does (src/net/MatchWorld.cpp; protocol 16)

The player state's flags byte carries `suppressed`, so everybody sees the suppressor on the handgun that made no noise.

A guest runs no minds, no heat and no scripts, so everything those would have shown or sounded like is sent. Everything goes only to the guests on that map or beside it.
- **Hands on people** (Hand, HandPose): a guest's choke (F), hold (E), release, knock-out, kill, order (Follow, Wait), stowing a body in a locker and answers in a conversation are asked of the host, which checks that the guest is near enough and that the man can be taken (a guard already on alert cannot), and does them. A held guard carries his holder's number (`restraint_by`), so `heldNpc()` is only ever this player's own man. While he is held the guest says where he is 15 times a second; if the holder dies, leaves or goes quiet for 2 s, the man is dropped, out cold. The guest believes its own hands for 0.9 s, so a grab does not slip while the news travels.
- **Conversations:** the man stops for a guest as he does for the host. The states a reply sets and a squad's stance are the host's, so they count for everyone.
- **Fires** (Fires, 5 Hz; Burnt, when it changes): the flames as they are drawn, and what the heat did to props, people and cloth. The guest draws, lights and sounds them, burns oil puddles down, lets burnt cloth go and loses the doors that burn through. A guest who catches fire sees his flames at his own feet. Fire and electric current on the host hurt every player who touches them, in deathmatch too. A flame carries how much of it a crystal has drunk.
- **Vaulting** (game/Vault.cpp) is movement, so it is the guest's own. The host's wall check tries "up, then across" before it calls a move a cheat: with the packet that said "up" lost, the straight line cuts the corner off the wall.
- **Smoke** is not sent: every machine works it out from the same fires, winds and sprays. An **extinguisher** is: a guest spraying one says so in his PropCarry, the host puts the fire out and tells the others which way it points (PropState).
- **Puddles** (when they change): what is spilt on the host's floors is on the guest's, by kind, place and amount. **Doors** carry a second bit: broken, or burnt through, so a door a Brute took down is down for everyone.
- **Dents** (when they change, and every so often): each map's bent props and doors. A guest's own shots at a door go to the host as a prop blow of kind 2.
- **Photo mode and shown cameras:** each player's own. A co-op match runs on while somebody takes a picture, and they stand idle; deathmatch refuses photo mode. A shown camera plays on each machine when the host's state reaches it.
- **Sounds** (Heard): monsters, guards, radio, NPC gunfire and things falling, to each guest within earshot, at most 14 a frame. Speech and gunshots go reliably. A sound the guest already made itself (within 1.6 m and 0.7 s) is not played twice. A `SoundEvent` marked `told` is one every machine has already: it is never passed on. NPC voices are chosen on the host only.
- **Blasts** (Blast): a barrel or grenade goes off for everyone; the guest shows it, and the harm is the host's.
- **Grenades and drones** (12 Hz, only while there are any); men knocked off their balance (Upset); arcs of current (Arc).
- **What is broken** (MapState): broken panes, destroyed tiles and push crates, when they change and every 4 s, so someone who joins late finds the map as it is.
- **Push crates** (CrateShove): a guest's shoulder is worked on the host. Crates slide on every occupied map, and none slides into a player.
- **Water and cloth:** every machine wades, splashes and brushes curtains for every player it can see.
- **Bandwidth:** `--net-test` measured under 3 KB/s to each of two guests, for everything, with three crates burning.
- **Cloth on other maps:** a co-op host hangs the cloth of every occupied map (`Game::clothsOn`, turned in with the map by `ChunkFrame`) and steps another map's only while fire is at it (`Game::clothStirs`), so it burns there as it does in front of him.
- **Shouldering people aside:** a prop of 8 kg or more that a guest carries into someone moves them on the host too (`Match::handlePropState` runs `Game::pushBodiesFromCarried` on a copy, so the prop stays where the guest's hand says).

## Going on (co-op; src/net/MatchKeep.cpp, Game::saveCoop)
- **When the host leaves**, `Match::inherit` makes the heir's world whole. Once a second the host tells the guests what they would need (Keep, 67; only what changed, everything to somebody who joins): the script events that have been, who is dead on every map, and what is in the host's pockets, so a key does not leave with him. Props keep their names. Computer teammates do not come along.
- **The save.** The host's campaign is one file, `coop-the campaign.rms` or `coop-<file>.rms`, in the save folder. It is an ordinary save, written at every checkpoint and by any slot of the pause menu. Guests' own pockets are not in it: they come back as latecomers. A crew (Operations) is kept by its shift as before.
- **The host's menu:** START AT (the game's own campaign: GO ON, CHAPTER 1, CHAPTER 1 NO INTRO, CHAPTER 2), SAVED GAME (a custom campaign: go on, or start a new one) and COMPUTER TEAMMATES (0 to 3, none unless asked for).
- **Latecomers** are handed the guns the host carries, two loads each, and a torch if there is one. Not on a crew, who buy their own. Props that turned up since the map was built are sent too.
- **Computer teammates** (`Match::driveMate`) share their legs with the deathmatch players. They stay a step behind whoever is nearest, crouch and light a torch when that person does, and are put beside them when left behind. They have a pistol and no end of rounds, start nothing, and shoot at creatures already after somebody and guards already in an alert. They hold fire when a player is in the way.
- **Handing things over:** in the inventory, GIVE (the button, or R) passes one of a thing, a medkit or a box of rounds to the nearest player within 3 m. Guns stay on their owners. The host decides (`NetHand::Give`, then Given, 68). If the other one has walked off, it comes back.
- **Ropes, cloth, water:** a rope or chain that broke and the beads of a curtain torn off its rail are in MapState, so latecomers see them; shots and blasts through cloth and shots into water are sent as they happen (Stir, 66). Every player's weight tips a seesaw.

## Several maps at once (co-op; src/game/ForeignChunks.cpp, MatchPlay.cpp `trackLevels`)
The host runs every map a player stands on, not only its own.
- **Which maps:** each update the Match lists the maps the guests stand on. `Game::m_netKeep` holds them and the maps stitched beside them (touching on the grid): `updateStreaming` keeps those resident, as it keeps the local player's. `Game::m_netForeign` holds the occupied maps other than the host's own.
- **How another map runs:** everything that thinks was written against the active chunk (`m_world`, `m_enemies`, `m_clutter`, the players in its frame). So after the host's own frame, each map in `m_netForeign` gets a frame of its own (`Game::updateForeignChunks`): `ChunkFrame` swaps that map in as the active chunk (a three-way swap of world, creatures, pickups, props, nav graph and kills: nothing is copied) and the host's map out, its scripts, people, guards and creatures run, and the host's map comes back. Doors and props of every resident map already run in the host's own frame, so they are not run twice.
- **Who is in a frame:** `players()` holds the players in the active chunk's frame: its map and the maps stitched beside it (`Game::inPlayerFrame`). A player on another map is not there, even where a custom campaign's maps share an origin (a file's maps are kept apart by the loader; nothing else needs them to be). In another map's frame the host is in the list only if its map is beside that one. A person thinks in the frame of the map they are on (`actorInFrame`); a map's script events run in its frame, campaign-wide ones in the host's.
- **Teleports keep state:** the Match's moves to another map (`teleportLocal`: a correction, a respawn, TP) use `Game::enterChunk`, which stores the map left and swaps the next in as a seam crossing does, so a map someone is still on is not reloaded. A point inside the active map is the active map's (`crossChunkBoundary`, `worldAt`, `Match::levelAt` with a preferred map) where maps overlap.
- **What a guest is sent:** the creatures and doors of its map and of the maps beside it (`seesLevel`); a Creatures message carries the list's size, so a creature the guest's own crossing carried along is dropped. Shots on another map are traced in that map's frame and their marks reach only players who can see that map. A guest's lever on another map is worked in that map's frame. A guest's footsteps are heard on its own map.
- **A guest leaving a map:** a guest walks over a seam on its own; the host takes the new map (its own reports change map with a continuous world position) and makes it resident. Nothing pulls it back.
- **Frame cost** (`--net-test`, lab build, one host and three guests, six hunting creatures on each map): 0.85 ms with one occupied map, 0.64 ms with two, 1.26 ms with four. A frame for another map costs its creatures' and people's thinking; props and doors of every resident map ran before.
- **Drones and grenades:** each is run by exactly one frame (`Game::frameFor`): its map's own if that is occupied, else the host's if he is on it or beside it, else an occupied map's beside it. A grenade keeps the map it is on (state `map`), because maps may share an origin.
- **What follows a player over a seam:** a hunter, or anything in full chase within 12 m, comes through after the player it is hunting, host or guest (`Game::chaseThrough`, called by `Match::syncBodies` when a guest walks over; not for a teleport or a respawn). One hunting a guest does not leave with the host.

## Props (src/net/MatchProps.cpp; deathmatch and co-op)
The host's props are the truth.
- **Names:** every prop has a match name (`Clutter::netId`): (map+1)<<16 | its CLUTTER record+1 for an authored prop, given by `seedClutter` alike on every machine; (map+1)<<16 | 0x8000+n for one the host spawned (announced by PropSpawn). Shards and gibs are `Clutter::NetDebris`: each machine's own, never sent.
- **The host** simulates every prop. Fifteen times a second each guest is sent, for its map and the maps beside it, every prop that moved since it was last sent (3 mm or about half a degree, a flag or the liquid level changed), three times more once it stops (against loss), and eight more a tick in turn whether they moved or not, so a late joiner or a lost packet catches up (PropState, unreliable). Breaks (PropBreak), spawns (PropSpawn) and panes or walls lost (PaneBreak) go reliably.
- **A guest** poses its props from that, 100 ms behind the host's clock as it draws players, and keeps them asleep: whatever its own solver woke that the host did not goes back where the host last had it. Nothing breaks on a guest but what the host breaks; a break arrives as PropBreak and the guest breaks its copy (its own shards, its own spill).
- **Hands:** what a guest's hand holds (desktop or VR, one hand or two) and the prop its Physgloves are pulling it moves itself at once and reports at 30 Hz (PropCarry); the host poses that prop from the reports (`netHolder`, out of its solver) and does not send it back to that guest. Let go (dropped, punted, thrown) the guest sends where it is and how it moves (PropThrow, exact floats): the host carries on from there; the guest's solver carries that prop on alone until the host's word on it is newer than the throw, then eases onto the host's.
- **Blows:** a guest's punch, kick or VR fist on a prop (`knockClutter`) and its damage (`damageClutter`) go to the host as PropKnock and are dealt there. Shots were already the host's. A guest walking into a prop pushes it on the host (co-op: the guests' bodies shove props as the player's does; a guest leaning on a heavy one, walking keys held while stopped, shoves it the way they face: the `pushing` bit of the player state).
- **Liquids:** a bottle's level rides in PropState; a broken bottle spills on every machine as it breaks; pouring from a tipped bottle runs on each machine from the pose it was sent.
- **Single player:** none of this runs; with no match props behave exactly as before.
- **Bandwidth** (payload): a prop in PropState is 13 bytes (14 with liquid). Fifty props awake on a guest's map: 657 bytes a tick, 9.6 KB/s at most; `--net-test` measured 9.0 KB/s while fifty knocked crates fell. At rest a map costs eight props a tick (1.6 KB/s). Up, a guest carrying something sends 15 bytes at 30 Hz (0.44 KB/s); PropThrow is 45 bytes, PropKnock 33.
- **Walking into a prop** pushes it on the host in deathmatch as in co-op.
- **VR hands:** a guest's open hand pushes props under 12 kg on the host (`Game::m_netReaches`, a small ball per hand chasing the last report; `VrHands.cpp`). The guest sees the prop move once the host has moved it. Tested with scripted hands, not with a headset.
- **Not yet:** containers' contents are props and follow as props, not as one.
- **VR:** main hands the solved `AvatarPose` to `Game::setNetAvatar` each frame in a match.

## Chat and voice (src/net/MatchChat.cpp, src/game/SettingsMenu.cpp, EosSession's voice section)

- **Text chat:**
  - T opens a chat line in a match (not in VR); Enter sends, Esc drops it. The world runs on while typing; the player stands still. `InputState::chat` is T, `InputState::textInput` carries the letters.
  - A line goes to the host as `ChatSay` on Events (reliable). The host cleans it (printable ASCII, spaces folded, at most 120 characters) and holds each sender to an allowance: 4 lines at once, then one every 1.5 s (`Match::ChatBurst`, `ChatRefill`). The rest are dropped. The sender keeps the same count and is told "Too fast" without sending.
  - The host relays every line as `ChatRelay` to everyone, the sender too, so every machine shows the same lines in the same order. An older game ignores both messages, so the protocol stays 1.
  - Notices are made on each machine, with no traffic: "X joined the game" and "X left the game" from the roster, "X killed Y" and "The dark took Y" from the kill feed. A newcomer is not told about those already there.
  - What the box shows follows this machine's settings (`MatchView::chat`, newest last): text chat off hides the players' lines and keeps the notices; the chat filter masks a small built-in word list with asterisks (whole words, and stems such as "fuck"; "Scunthorpe" is left alone); a muted player's lines are dropped.
  - The box (FrontEnd.cpp `drawChat`) sits lower left above the HUD: four lines, each full for 8 s and gone by 10 s; while typing, the last six and the line under them with a count of what is left.
  - VR: PAUSE has one row more in a match, SAY SOMETHING (`PauseMatchSay`, `Game::pauseRow`): six things people say anyway, then TYPE IT, which opens SteamVR's own keyboard (`VrRuntime::update`), and what comes back is sent like any line. If SteamVR will not open it the page says so. The newest line or notice (6 s) rides the VR caption strip when no subtitle, objective or alarm needs it (`Game::vrChatCaption`, read in SoftwareRenderer's VR card stamping).
- **Voice (EOS RTC):**
  - The platform starts with RTC options naming XAudio 2.9.
    - Windows' own `System32\xaudio2_9.dll` does not work: the SDK delay-loads `XAudio2_9Redist.dll` by that name, and the process stops (exception 0xC06D007E) when no module of that name is loaded.
    - So the SDK's `xaudio2_9redist.dll` is packed like the SDK DLL: resource 5991, an LZMS record of 383,838 bytes (847 KB unpacked). It is unpacked to `%LOCALAPPDATA%\RawMetal\eos\<hash>\xaudio2_9redist.dll` and handed to the platform by path.
    - Without it, or if the platform will not start with RTC, the game starts without voice and says why.
  - Every hosted lobby has an RTC room (`bEnableRTCRoom`); members join it on joining the lobby and leave it on leaving. If a deployment refuses lobbies with voice, the host hosts again without it and voice says why.
  - The gate is in the audio thread's `AudioBeforeSend`. It measures the mic for the meter (peak on a 60 dB scale, `micLevelOf`) and sends silence unless push-to-talk is held or, in open mic, the level is over the threshold (with 350 ms of hangover). Voice off disables sending and receiving.
  - Devices come from `EOS_RTCAudio_Query{Input,Output}DevicesInformation` and refresh when Windows' devices change. Settings keep them by name ("" the system default).
  - Mic volume and voice volume go to `UpdateSendingVolume` and `UpdateReceivingVolume` (EOS 50 = as it comes, so the settings' 0-2 map to 0-100).
  - Muted players go to `UpdateReceiving(participant, off)`. Proximity goes to `UpdateParticipantVolume`.
  - Speaking comes from `AddNotifyParticipantUpdated`.
  - Everything fails quietly to "voice off" with a reason: Offline, signing in, no XAudio, no microphone ("no microphone was found"), a microphone unplugged or failed. None of it blocks a frame.
- **Session interface** (NetTypes.h, additive): `setVoice(VoiceSettings)`, `setTalking`, `voiceStatus()` (available, inRoom, transmitting, reason), `inputDevices`/`outputDevices`, `micLevel`, `peerSpeaking`, `setPeerMuted`, `setPeerVolume`.
  - OfflineSession answers "multiplayer is offline (why)".
  - LoopbackSession fakes it for tests: a member transmits while push-to-talk is held or `fakeMicLevel` is over the open-mic threshold; `fakeVoiceRoom`, `fakeInputs`/`fakeOutputs`; mutes and volumes are kept in `mutedPeers`/`peerVolumes`.
- **The game's side:**
  - `Game::updateVoice` hands the COMMUNICATION settings to the session whenever they change, and the push-to-talk key every frame (Win32Window reads `Settings::pushToTalkKey`; VR's push-to-talk sets `InputState::talk` too).
  - `Match::publishComms`, every frame, fills `ScoreRow::speaking`/`muted` and `RemotePlayer::speaking`. Every 0.2 s it sets the session's mutes (by display name, from `Settings::mutedPlayers`) and, in co-op with proximity voice on, each voice's volume: full within 3 m, gone by 30 m (a 1.5 power), a wall between (Game::lineOfSight) keeps 35 %, a player not near here is silent. Deathmatch is always heard in full.
  - Speaking shows as three small amber bars beside the name on the scoreboard and over the head (RemotePlayers.cpp). A muted player says MUTED in red on the scoreboard.
  - With Tab held, the arrows pick a scoreboard row and Enter mutes or unmutes that player.
- **TEST MY MIC** (the COMMUNICATION page) listens with Windows waveIn (`audio/MicMonitor`), only while it is on and the page is open, and shows the same meter. Nothing is recorded or sent.

## The settings menu (src/game/SettingsMenu.cpp, drawn by renderer/FrontEnd.cpp)

- **PAUSE** (Esc) is short, in the title's language (grouped rows, the lit red row, a line saying what it does):
  - Out of a match: RESUME, SETTINGS | SAVE GAME, LOAD GAME | RESTART, QUIT TO TITLE. RESTART and QUIT ask for a second press.
  - In a match: RESUME, SETTINGS | JOIN CODE (Enter copies it) | LEAVE MATCH.
  - `PauseMenuLayout` and `PauseRow` name the rows for the pointer, the renderer and the tests.
- **SETTINGS** (from PAUSE or the title) has a column of pages: AUDIO, VIDEO, CONTROLS, GAMEPLAY, COMMUNICATION, VR, then BACK.
  - The column has the keys first: up and down turn the pages, right or Enter goes into the rows, Esc leaves.
  - In the rows: left and right change a value, Enter toggles or acts, Esc goes back to the column.
  - The mouse and the VR laser click pages, hover and click rows and drag sliders.
  - The chosen row's one plain line sits at the foot. Every page ends with RESET TO DEFAULTS (a second press; muted players stay muted).
  - Changes apply at once. Leaving SETTINGS asks main to save (`Game::takeSettingsSave`).
- **What each page holds:**
  - AUDIO: master, music, effects, voice chat volume.
  - VIDEO: render scale (50/75/100 %, the console's `scale`), depth of field, lens effects, the frame-time readout.
  - CONTROLS: mouse sensitivity, invert Y, and the keys (read-only).
  - GAMEPLAY: pull highlight, character (Claire or the Limitator).
  - COMMUNICATION: text chat, chat filter, voice chat (off / push to talk / open mic), the push-to-talk key (V, B, X, H, Caps Lock, Left Alt, Mouse 4, Mouse 5), open mic sensitivity with the live meter, microphone, speakers, mic volume, voice volume, proximity voice in co-op, muted players (a list to mute and unmute; the players in the match and everyone muted before), test my mic.
  - VR: the comfort settings (turn speed, vignette, seated, recalibrate height, left-handed, render scale, frame-rate readout). Turning is smooth only.
- **The settings file** stays append-only. After the character come text chat, filter, voice mode, push-to-talk key, open-mic threshold, mic volume, voice volume, proximity, render scale and frame-time readout. Then come named lines (`mic <name>`, `speakers <name>`, `muted <name>`) for what can hold spaces. An older file loads with the new defaults.

## Tests

- `--net-loopback-test` / `engine.net-loopback`: the in-memory hub.
- `--net-test` / `engine.net`: Games in one process play matches over the hub (deathmatch, co-op, map transfer, loss). Co-op's one world (a FORMAT 2 map written by the test): a guest's step fires a box trigger on the host and its state, door and caption reach the guest; a `players=all` trigger waits for both; a guest's lever runs on the host; a creature that sees only the guest hunts and wounds the guest through the host; with both in sight it takes the nearer and does not flip in a second of small moves; a pack of two splits; a downed guest is dropped; a guard walks on the host and the guest's copy follows; the guard takes the guest as his target and wounds them; the co-op traffic. Several maps (a campaign written by the test: two maps stitched with an open seam, a third on the first's own origin, a fourth with fifty crates): host and guest on different maps at once, neither drawing the other; each map's creature hunts the player on it, the guest's wounds the guest through the host while the host's map runs too; the guest is sent only its own map's creatures; a guest walks over the seam alone and is neither pulled back nor put in a wall; the host changing map leaves the guest where it is, and with COOPFOLLOW brings the guest on the map it left; a crate the host knocks over moves on the guest; a box the guest picks up follows on the host and, thrown, lands in the same place on both; a bottle broken on the host breaks and spills on the guest; a guest's blow on a crate is dealt on the host; fifty knocked crates come to rest alike (and their traffic); the host's frame with 1, 2 and 4 occupied maps; props over a hub with 20% loss and latency.
- `engine.streaming` (lab tube for `--each-test=streaming`): door streaming, seams both ways, Ashfall residency, visible halls.
- The single-player suites prove one player is the old game: `engine.scripting`, `engine.saves`, `engine.ai`, `engine.creature-behaviour`, `engine.creature-schedule`, `engine.chimera-hunt`, `engine.friendly-ai`, `engine.stealth`, `engine.dialogue`, `engine.map-format`.
- `--eos-test` / `engine.eos`: signs in to the Dev sandbox, hosts, finds, leaves. Needs the internet and the keys.
- **Two machines:** the real test. See the playtest list at the end of this file once it exists.
- `--net-test` / `engine.net`: Games in one process play matches over the hub (deathmatch, co-op, map transfer, loss).
  - Chat: a guest's line reaches the host and the other guest; it is cut to 120 characters; the filter masks for whoever has it on; a muted sender's lines are hidden; text chat off hides lines; a burst of 10 is cut to 4 by the sender and again by the host; join, leave and kill notices.
  - Voice: push-to-talk marks the speaker on the scoreboard and the name tag; voice off reaches the session; deathmatch voices are full; co-op proximity follows distance and the wall.
- `--eos-test` / `engine.eos`: signs in to the Dev sandbox, hosts, finds, leaves. Voice too: the lobby's RTC room is joined, the microphones and speakers are listed (or it says the machine has none), open mic over the loudest level sends nothing, and leaving leaves the room. Needs the internet and the keys.
- `engine.settings`: PAUSE and SETTINGS by pointer and keys, sliders, resets, restart and quit confirmations, the settings file round trip; it runs `Game::testSettingsMenu` (settings-menu-test.txt). VR's `--vr-test` runs `Game::testComfortMenu` (the VR page).
- Lab tube `communication`: the chat box talking and typing, the speaking marks, PAUSE alone and in a match, and every SETTINGS page with a fake mic and device list (`.build/lab-out/communication-*.png`).
- **Two machines:** the real test. For chat and voice:
  - Each hears the other on push-to-talk and in open mic.
  - Speaking marks show on the scoreboard and the name tag.
  - Muting from the scoreboard silences voice and chat.
  - Co-op proximity fades the voice with distance and walls.
  - Changing the microphone and speakers mid-match works.
  - Unplugging the mic says so on the COMMUNICATION page.
