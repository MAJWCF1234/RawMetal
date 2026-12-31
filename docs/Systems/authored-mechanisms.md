# Shared authored mechanisms

With pictures: [Machines](../Tech/machines.md).

`world/CampaignMaps.cpp` registers built-in campaign geometry. It contains map content, not a separate engine for an area. `CustomCampaign.cpp` parses external campaign content into the same `AuthoredMapData` representation.

`game/Mechanisms.cpp` updates authored moving cargo platforms and saved timelines. It does not reference campaign IDs, map numbers, or freight state names. The renderer draws a cargo cage whenever the active world authors a cargo lift. Native and custom content supply their own state IDs.

`ChunkDefinition.residencyGroup` keeps every chunk with the same nonnegative group loaded together. The existing nearby-chunk buffer and spatial door synchronization still apply. The optional eighteenth MAP field sets this group; omitted fields retain existing custom campaign behavior.

Custom payload extensions (all numbers use metres except timeline milliseconds):

```text
CARGO_LIFT|map|x1|y1|x2|y2|lower|upper|speed|callState|releaseState|positionState|downState|arrivedState|descendedState
TIMED_SEQUENCE|map|timerState|finishState|x1|y1|x2|y2|bottom|top|durationMs|finishAtMs|soundIntervalMs|soundUntilMs|soundId|gain|pitch
SEQUENCE_CUE|map|timerState|timeMs|soundId|x|y|gain|pitch|caption|absoluteZ
SIGN|map|x|y|absoluteZ|width|height|yawRadians|title|subtitle|accentRGBDecimal
```

The optional nineteenth MAP field sets the floor material: 0 industrial (default), 1 office carpet. Signs use absolute elevation and face along `{sin(yaw), cos(yaw)}`. Author their mounting structures separately; a sign is a surface, not collision geometry. Fixture models 15, 16 and 17 are a wooden cargo pallet, service van and wooden crate. The crate uses the original PSX Bunkers wooden_crate_8 model and texture and is available to native and custom campaigns through the same fixture record. Structure materials 8, 9, 10 and 11 are dark steel, opaque cab glazing, cargo wood and rusty steel.

The optional twelfth TERMINAL field names its prerequisite state. State names are campaign-authored identifiers; the existing state save codec persists platform positions and sequence timers. Platform position uses millimetres relative to the authored lower stop. Timelines start when the player enters the trigger volume, advance while that chunk remains resident, and set the completion state at the authored time. A zero sound interval disables the recurring sound.

The final `SEQUENCE_CUE` height field is optional. Supply absolute elevation for
sounds on an upper deck, in a shaft or attached to machinery. The original
ten-field format and caption position remain unchanged. Recurring sequence ticks
use their associated actor's position/contact height; without an actor they use
the trigger region's center and source floor. They do not use the player's position.

Structure materials 12, 13, 14 and 15 are weathered structural steel, hazard
stripes, route paint and industrial concrete. Material 12 retains the original
pressureworks steel texture's rust and scratches; it is not a flat color fill.
These IDs are available to native maps and custom campaigns through the shared
structure renderer.

Existing payloads remain valid. Invalid mechanism definitions are rejected during campaign discovery. `--mechanisms-test` verifies shared mechanisms in a custom campaign with different map IDs and state names, including residency, passenger movement, timeline completion and save/load. `--campaign-map-test` verifies the main campaign traversal; its old `--freight-district-test` command is retained as a diagnostic alias.

The optional twentieth MAP field chooses music: 0 original (default), 1 freight.
Music routes through authored metadata in native and custom campaigns and keeps its
playback cursor across chunk seams. CREATURE kind 4 is the mutated human, with
180 health and a 1.85 m standing hull. Save version 13 preserves this new kind;
versions 1–12 remain readable and receive newly authored encounters automatically.
CREATURE kinds run 0 huntsman, 1 wasp, 2 brute, 3 warden, 4 mutated human,
5 Snatcher, 6 Chimera and 7 the transformed (`CREATURE|map|kind|x|y|z`). Three
optional fields follow: scale (.5-2, empty 1), health (empty or 0 the kind's
own) and a wake state name that keeps the creature dormant, blind and deaf
until the state is set or it is hurt.

Human guards use the shared actor AI rather than a campaign-specific NPC system.
The existing `ACTOR_AI` record accepts mode 3 for Guard; modes 0 (Scripted),
1 (Civilian) and 2 (Escort) retain their existing meanings. Define the actor and
its normal timeline first, then configure its AI and append patrol points:

```text
ACTOR_AI|map|actor|mode|enableFlag|speed|followDistance|dangerRange
ACTOR_GUARD|map|actor|sightRange|sightDot|recognitionMs|searchMs|alertFlag
ACTOR_PATROL|map|actor|x|y|absoluteZ|pauseMs
ACTOR_WEAPON|map|actor|weapon|aimMs|recoveryMs|attackRange|attackDamage
ACTOR_FACTION|map|actor|faction|squad
ACTOR_TACTICS|map|actor|suppress|grenades
ACTOR_ROLE|map|actor|role
ACTOR_RISE|map|actor|seconds
```

Somebody who means the player no harm (modes 1 to 3, a Guard only while he is on patrol) steps aside when a player
leans on him. A Scripted actor holds his mark, and so does anybody in the middle of a conversation.

An objective set by a map's script follows the player into the next maps until it is done or a newer one is set. The
`OBJECTIVE_TEXT` still has to be in every map file whose script changes that objective: files are checked one at a time.

## Info lines

```
SCRIPT_ACTION|map|event|TIP|text|seconds
TERMINAL|...|info=text
```

An info line is a small dark strip with a blue "i" at the lower right. It fades in, stays for its 1 to 20 seconds, and
fades out; up to three stack, newest at the bottom, and they keep clear of the prompts in the middle. `{state}` in the
text shows that state's value. Every new objective comes up as one, once, and after that it is on the pause page; it is no
longer pinned to the corner card. In a headset the newest one uses the caption strip. Co-op guests see them all.

`info=` on a terminal is what the player notices when its `requireState` is not set yet: the switch clunks, the line comes
up, and no page opens. Without `info=` the old READ WHY LOCKED page is shown.

Write what somebody would notice or want ("It swings loose. There is a piece missing out of it."), not the next step. A
plate names the machine and what it feeds. `tools/campaign/no_meta_signs.py` holds all of Chapter 2's; run it last.

`ACTOR_RISE` is how long he lies after he is knocked over before he gets up: 0 never, up to 120. Left out, 3 to 8
seconds, longer the harder he went down. Choked out or shot, he stays where he is (`game/GetUp.cpp`).

`ACTOR_GUARD` is optional: defaults are an 11 m sight range, a 0.65 sight-cone dot
threshold, 600 ms recognition delay and 4000 ms search duration. An empty alert
flag disables the authored alert output; an empty enable flag enables the AI
immediately. These configuration records do not change an actor's AI mode.
Guard configuration, patrol and weapon records require an existing actor whose
final mode is Guard, including when records are reordered. Faction configuration
also accepts other actor modes; only nonempty squads require Guard mode.

Guards must use a human visual and cannot be moving platforms. Visual 0 is Worker,
4 Cleanup Assault, 5 Cleanup Engineer, 6 Cleanup Sharpshooter, 7 Cleanup Heavy,
8 Cleanup Medic and 9 Cleanup Rusher. The research staff are 10 Scientist,
11 Senior Scientist, 12 Female Scientist, 13 Female Doctor and 14 Lab Tech (light
hazmat suit and respirator); they play the Worker's clips. 15 is the Investigator,
16 the Incinerator and 17 the riot guard (an armed Guard with this body has a shield instead of
a gun, whatever ACTOR_WEAPON says: he charges, shoves, and stops shots from the front). Author 1–64
patrol points, visited in the listed order. Points use coordinates within the
guard's home chunk (0.25–23.75 m on each horizontal axis) and absolute elevation
(-100–100 m). Each point pauses for 0–60000 ms. Patrol routes remain in the home
chunk. Threat pursuit may physically migrate through permitted seams/transfers;
after its search expires the guard returns to its original home patrol. A single point authors a stationary
post with the configured pause. Sight range accepts 1–30 m, the sight dot threshold
0–0.99, recognition 100–5000 ms and search 250–30000 ms. Existing actor records and
save version 13 remain compatible.

Guards are unarmed unless `ACTOR_WEAPON` is present. Weapon 1 selects the existing
Shotgun; weapon 2 selects the shared Handgun; weapon 3 is a flamethrower (`src/game/Flame.cpp`),
whose reach is 5.2 m whatever the record says. Role 7 carries one unless the weapon is 2. With nobody
to chase, whoever has one walks round his post burning what grows there. Other values are rejected. The record has exactly eight fields and may
appear anywhere after its actor's `ACTOR` record. Its final AI mode must be Guard,
even if the weapon parameters are all defaults. Aim duration accepts 100–3000 ms,
recovery 300–5000 ms, range 1–18 m and damage 1–100. Omitted weapon configuration
defaults to 650 ms aim, 1000 ms recovery, 9 m range and 18 damage, but keeps the
guard unarmed. Nonfinite range or damage is rejected. This record configures the
engine's shared guard attack behavior; it adds no campaign-specific combat case.

`ACTOR_FACTION` has exactly five fields, must follow an existing `ACTOR`, and
does not change its AI mode. Faction IDs are 0 default, 1 Player, 2 Facility,
3 Creature, 4 Raider and 5 Neutral. Default guards are Raider; other human
actors are Facility, Wasp/Huntsman actors Creature and other visuals Neutral.
Player and Facility are allied. Creature and Raider oppose those allies and
each other. Neutral actors are ignored as automatic threats, but a guard can
retaliate against its explicitly identified personal attacker.

An empty squad keeps independent behavior. A nonempty authored squad name is
allowed only on Guard mode and groups guards of the same faction for fresh
sight reports within 18 m, at most two firing leases and one bounded flank
attempt per target encounter. Reports do not authorize shots through cover or
bystanders. Patrol failure, confirmed threat memory, bash/reload/retreat clocks
and squad decisions use shared engine state and persist without changing save
version 13. See [AI behavior](../AI/ai-perception.md) and
[the policy verification report](../Archive/Passes/guard-policy-pass-20261011.md).

`ACTOR_TACTICS` has exactly five fields, follows an existing actor and requires
final Guard mode. Suppress is 0 or 1; grenades is 0–4. Active tactics require an
equipped weapon. Defaults are both zero. Suppression needs a fresh observed solid
cover point and a teammate still flanking that target. Grenades use finite shared
projectile physics and saved inventory, with throw/reload exclusion and allied
landing checks. See [the cleanup squad pass](../Content/Cleanup/kill-squad-pass-20261011.md).

`ACTOR_ROLE` values are 0 Independent, 1 Assault, 2 Engineer, 3 Sharpshooter,
4 Heavy, 5 Medic, 6 Rusher and 7 Incinerator. Explicit roles require an armed Guard and a named
squad. They select flank, spacing, suppression and support policies independently
of visual appearance. Medic has two 30-point treatments with a 2400 ms stationary
work interval and a six-second cooldown. Engineer has two drone deployments,
one active drone at a time, 80 total repair points and a four-drone shared pool.
Drones hold visible firing positions, follow their living Engineer through open
seams, spend 24 cannon rounds, and retire when the owner dies or is disabled.
