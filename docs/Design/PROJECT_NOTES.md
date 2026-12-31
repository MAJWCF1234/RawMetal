---
tags: [project, notes]
aliases: [Project notes, PROJECT_NOTES, Project Notes]
---

# Project notes

Vault: [Home](../Home.md) · Performance: [Exclusion Zone](../Performance/Exclusion%20Zone.md) · Design: [Design](Index.md)

## October 23, 2026 — opening prologue and the two lift falls

A Security Office prologue (custom map) tests an opening scene: the friend messages
from her Lab 4 terminal, the alarm sounds, the guard runs for the service lift, the
cable fails and the drop hands off to campaign Map 0. The user chose to keep both
lift falls. Map 3's surface lift is a second escape attempt that fails the same way;
its terminals reference the service lift's brake. See
[the prologue design](security-office-prologue-20261023.md).

## October 10, 2026 — campaign direction and asset availability

The user supplied the [Campaign & System Overview](campaign-system-overview-20261010.md).
That document is preserved verbatim as a design reference. It describes intended
narrative, gameplay, pacing and future areas; statements about functional systems
in the supplied document are not a fresh implementation audit.

The protagonist is a Depthworks security guard searching for surviving coworkers
and a close friend, starting with her workstation terminal. The cleanup force
recognizes the protagonist as a colleague who is absent from its assigned roster.
Progression uses local media, access consoles and mechanical overrides. Industrial
exploration and quieter intervals should precede the research, mining and Dark
Below reveals; show human exploitation and containment before explaining the anomaly.

The new reference labels its master manifest as 136 maps and lists areas 14–136.
Keep that supplied numbering as planning information. Reconcile it with earlier
scope notes and the actual stitched runtime chunks before authoring or renumbering
content. Chapter 4 names are tonal placeholders. Medical Screening is the primary
medical hub, with preliminary aid outposts in Maintenance District.

Near-term design priorities are a flashlight viewmodel, clear floppy/terminal
interaction prompts, and guard distraction from crouched object throwing.
Unconscious takedowns, grappling/human shields and neck snaps are design targets.
Implement reusable behavior through engine systems and authored content bindings;
the design reference does not validate the previously quarantined human-system
experiment. See [current shared AI behavior](../AI/ai-perception.md) and
[the AI/GitHub recovery report](../Archive/Passes/ai-streaming-pass-20261009.md).

**External asset library temporarily unavailable:** the user reported taking the
external drive away on October 10, 2026. Treat `O:\retro official` and its source
archives, including `forklift.zip`, as offline until the user reports their return.
Continue work with assets already present in the project and embedded runtime
resources. New imports requiring that drive must wait for its return. Retain the
existing source provenance in [ASSET_SOURCES.md](../Assets/ASSET_SOURCES.md).

## October 10, 2026 — evolving custom Ash playground

The user clarified that the Ash testing area in **Custom Maps** is temporary
experimental content that should change with engine updates. Use the existing
`custom maps/RawMetal-Horror-OpenWorld.json` and matching TXT as the evolving
testbed. This is separate from the built-in Ashfall world and campaign maps.

The current [guard lab](../Content/Ashfall/ashfall-playground.md) tests engine-owned patrol,
recognition and distraction using the existing Worker visual rig. Its authored
runtime records survive editor save/load/export. These are shared authoring
records; there is no Ash-specific guard behavior or new custom human subsystem.

On October 11 the same playground gained opt-in armed combat: shared explicit-origin
ballistics, blocked shots, aim/recovery/reload timing, persistent ammunition and
two-hand weapon rendering. The external asset drive remains unnecessary for this
prototype. See [the combat verification report](../Archive/Passes/guard-combat-pass-20261011.md).

The subsequent [cover-repositioning pass](../Archive/Passes/guard-tactics-pass-20261011.md) repairs
armed guards stopping forever behind low cover. Shared shot geometry selects
bounded local detours; movement keeps target-facing and uses a lowered weapon.
The same custom Ash playground now includes low cover for runtime observation.

## October 11, 2026 — shared guard policy and squad pass

The [policy pass](../Archive/Passes/guard-policy-pass-20261011.md) adds entity/faction targeting,
identified-attacker retaliation, confirmed threat memory across short occlusion,
search expiry and recovery from stalled patrol points. The shared engine now
provides limited squad sight reports, two rotating fire leases, one bounded
flank per encounter, an interruptible 12-damage bash and protected reload/injury
retreat. These decisions and clocks restore through the existing save system.
See [AI behavior](../AI/ai-perception.md) and the generic
[`ACTOR_FACTION` schema](../Systems/authored-mechanisms.md).

The same [custom Ash playground](../Content/Ashfall/ashfall-playground.md) has an opt-in southern
experiment: entering `X17–17.8, Y12–13` enables a second Raider guard and a
Creature target. The original solo encounter remains available before activation.
Existing Worker/Wasp/shotgun resources provide the demonstration; the external
asset library is still unnecessary. Full GoldSrc AI parity remains unproven.

## October 11, 2026 — cleanup models and stitched kill squad

The [cleanup squad pass](../Content/Cleanup/kill-squad-pass-20261011.md) adds six supplied cleanup
visuals, shared cross-chunk guard pursuit/home return, timed combat events,
observed-cover suppression and saved physical grenades. The evolving Ash pack
now has a three-chunk test route with Assault, Engineer, Sharpshooter, Heavy,
Medic and Rusher roles, finite Medic treatments and supervised Engineer drones. Limitator stays out of ordinary squads. Supplied originals are retained
and verified; only the six requested Downloads originals were removed.
The main campaign has no added maps. Animations are newly authored prototype
vertex motion; full GoldSrc parity and physical VR playtesting remain unproven.
