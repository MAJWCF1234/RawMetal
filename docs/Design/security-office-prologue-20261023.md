---
tags: [design, narrative, prologue]
date: 2026-10-23
---

# Security Office prologue (test map)

**Approved 2026-10-23 as the opening of the main campaign.** New Game starts it
as map 179, an ordinary campaign map since 2026-12-15
(`src/assets/campaigns/maps/179 SECURITY OFFICE.rmc`, see "The night shift" below).
Originally a
custom map, it tested a
playable opening scene that leads into the current game start (campaign Map 0).
It is in-engine and stays playable throughout: the player keeps control,
Half-Life style, rather than watching a locked camera.

## Lore check

Against [campaign-system-overview-20261010](campaign-system-overview-20261010.md) section 1.1:

- **Fits.** The inciting incident is an elevator failure that drops the guard
  into sub-levels beyond their clearance. The prologue plays out exactly that.
- **Fits.** The friend "was stationed at her terminal sending messages" when it
  happened. She talks to the player over the workstation chat. Her last line is
  cut off and the crash ends on "NO SIGNAL FROM LAB 4". That sets up the
  breadcrumb: retrace her steps to her workstation terminal.
- **Fits.** The Cleanup Force lockdown is to eliminate witnesses. The chat hints
  that sub-level doors are being sealed and nobody says why, before the alarm.
- **Tension in the doc itself.** "The Mission: Returning to the facility
  immediately in the wake of the disaster" reads as if the guard was away. The
  prologue puts the guard on shift instead, which matches the elevator-failure
  line. Pick one.
- **Two falls (decided 2026-10-23: keep both).** The prologue's service lift
  is the first failure. Map 3's surface lift is a second escape attempt that
  fails the same way: jam, cable snap, brake catch, crash into the reactor
  level. Its mechanics are unchanged. Its terminals now carry the echo:
  - `LIFT SYSTEM / OVERRIDE`: "LAST CAB TO THE TOP. BOARD AND DISPATCH."
  - `CAB CONTROL / DISPATCH`: "WARNING: SAME BRAKE MODEL AS SERVICE LIFT."

  The Map 1 night-shift log, "SURFACE LIFT IS ON EMERGENCY POWER", stays as
  the setup.
- **Who she is (2026-12-16):** `LAB 4` is Claire's girlfriend. See "LAB 4" at
  the end. Her name is still open; her workstation is Map 83.

## Beat sheet

1. Night shift at Security Desk 2. The objective is to answer the message on
   your workstation. The service lift is called up, unseen, behind the lobby.
2. **E** opens the chat (about 30 s):
   - "you still on shift?" / "always. home by seven. you?"
   - "don't wait up. i love you. i ate your sandwich"
   - "how's your head?" / "same. it comes when the array spikes. it's nothing"
   - "readings just went off the scale"
   - "they're sealing the sub-level doors"
   - "something's wrong. really wrong. hold on"
3. Facility alarm: a repeating high beep plus "CONTAINMENT LOCKDOWN". The
   friend says "RUN. the service lift past the lobby. GO". The objective
   changes to "Get to the service lift".
4. Run: office, doorway, corridor east, corridor south, lobby, cab. Signs and
   lamps lead the way.
5. Boarding seals the doors, then "LOAD UNSTABLE", then "CABLE FAILURE". The
   cab drops 9 m at 7 m/s.
6. Impact: screen shake and flash, the crash sound, then "EMERGENCY POWER /
   SUB-LEVEL / NO SIGNAL FROM LAB 4".
7. The game hands off to campaign Map 0. A checkpoint is saved at the run order.

## Set dressing (rebuilt 2026-10-23)

The first pass used generic stand-ins and the user rejected it. The office is
now dressed from the purchased OFFICE pack and PSX Textures (see
`src/assets/office/OFFICE-SOURCE.md`):

- A CCTV bank of four CRT sets on wide filing cabinets.
- A wooden security desk with a CRT, keyboard, phone, mug and binder, a PC
  tower underneath, and an L-shaped corner desk with a second CRT.
- An office chair, tall file cabinets, a water cooler, a coffee machine, and a
  bookcase with binders.
- Painted block walls, a drop ceiling and green office carpet. The corridor is
  office tile up to the industrial service lobby.

The workstation terminal sits on the desk's front edge and draws no console of
its own: the desk CRT is the computer.

## Service lift model

The `CARGO_LIFT` cab now uses the same freight-cab kit as Map 3's surface lift,
because it is the same brake model:

- a tread-plate deck with hazard-striped edges, and yellow corner posts;
- kick panels with cage windows, handrails, and a split back gate;
- dispatch lamps that flash red when the brake lets go, and a keypad control
  station;
- a roof light that turns to dim emergency red after the drop;
- a hoist crosshead with cables that go slack on release, and shaft guide rails.

The Freight map's lift uses the same model.

## Systems used

Everything is an existing custom-map record. Chat lines and the alarm are
`TIMED_SEQUENCE`s chained by finish states, with `SEQUENCE_CUE` captions. The
lift is a `CARGO_LIFT` with a flush `STAIR` threshold (the Freight pattern).
Objectives and events use the existing script records.

Two script actions were exposed to custom maps:

- `SHAKE|amount`: the engine's existing Shake action.
- `ENTER_CAMPAIGN`: starts the main campaign at Map 0 through the same path as
  the title screen's New Game. It applies at the start of the next update,
  because actions run while the event list is being iterated.

## Verification

- `--prologue-test`, 11 checks, using real input from desk to hand-off:
  - workstation usable from the spawn;
  - chat before the alarm;
  - alarm orders the run;
  - real movement through the corridor onto the cab;
  - 9 m drop with the passenger;
  - impact;
  - Map 0 at full health.
- `--prologue-inspection` renders the desk, chat, corridor during the alarm,
  lobby, cab after impact, and four views around the workstation.

## Known gaps for a production version

- Done since the first pass:
  - real alarm audio (ROT `warning_signal_smx_1` klaxon over the Echoes
    `alarm_distant_1` bed);
  - the red beacon wash on each blast;
  - a lit green terminal on the desk CRT and CCTV corridor feeds.
- Raised floors render as walkway unless dressed. The office lays carpet and
  tile `STRUCT` slabs over the deck.
- Captions use the small subtitle strip. A dedicated chat window on the CRT
  would read better for longer exchanges.
- Her name is still open. The game only ever calls her `LAB 4`.

## The night shift (2026-12-15)

The prologue is an ordinary campaign map now: `src/assets/campaigns/maps/179 SECURITY OFFICE.rmc`, opened and edited in the Builder
like the rest. Resource 398, its loader and its generator are gone.

What was added, all in the map file:

- The office is lit by one tired ceiling lamp, the desk lamp and the glow of the CCTV wall, and somebody has lived in it.
- The corridor passes a records room behind wired glass. A man is filing in it (an `ACTOR_PRELUDE` loop).
- `office_power` runs the evening: 0 the lights are on; 1 at 16.8 s into the chat the floor shakes and they begin to go; 2 at the
  alarm they have gone, the emergency reds are up, and the man is at the glass because his door has sealed.
- Only the lift keeps its own power. It is framed, signed and lit, so in the dark it is where you go.
- The stairs are there, and shut.
- The foot of the shaft has hanging cables, dust, sparks, a drip with its puddle, and one good lamp at the far end.

`--prologue-test` covers the sequence; `--prologue-inspection` photographs it (views 11-14 are the new beats).

## LAB 4 (2026-12-16)

Set by the user: she is the protagonist's girlfriend. By the night of the prologue the research has already got into her, and
she changes slowly, with every resonance spike. The player does not see her until the end.

| Where | What it tells you |
| --- | --- |
| 179, the chat | They live in each other's pockets. Her head hurts when the array spikes. |
| 179, the note on the side desk | Her handwriting: the key, the coats, three years, "come home to me". |
| 70, her personnel card | Claire is written in by hand as her contact, which is how the Investigator knows to look for Claire. |
| 80, 84 | Her blood reads higher every draw. |
| 83, her drafts | She put a hand on the array and it read her like a cell. The last draft is the one she should have sent first. |
| 94, 100, 105, 109 | Doors open for nobody; "follow the lamps". |
| 176, The Other Side / Arrival | Her, at the end of two rows of lamps, typing. |

**Rules.** Never show her before 176: no silhouette, no corpse, no photograph of her face. Her own writing is lowercase. The
first meeting is not a jump scare: she is still on shift, and she opens with the same line she always does.

**Two forms**, both purchased models posed by `tools/library/make_lab4.py`:

| Fixture | Pack folder | What it is |
| --- | --- | --- |
| 638 `lab4_changed` | `3d model` | The earlier form, on her own legs, and the one you meet in 176. The array has her left side; her right hand, the gloved one, is still hers. The taken hand types, the other is held out to you. |
| 637 `lab4_boss` | `horror 3d model - pixel` | The boss form, rooted to the floor. For the fight in 177, where she loses the rest of her humanity. Not placed yet: there is no fight. |

**The room** is Map 176, through the gate (it was 178 until the City of Angels, city-of-angels-20261216.md), still behind the Chapter 3 seal, so it cannot be reached in a normal run yet. Its scene is a
`TIMED_SEQUENCE` (`heart_her`) and ends on "hold it still. i want to look at you." What happens next belongs to Chapter 3.
