# Operations: the crew mechanics

With pictures: [Together](../Tech/together.md).

What the planned co-op mode runs on. Code: `src/game/Operations.cpp`, and `src/game/CrewRun.cpp` for what happens between shifts and at the end of a run. Played by `--each-test=operations` (alone, then a host and two guests) and, in the maps as shipped, by the lab tubes `claim` and `claim-old`. `shift-sim` plays two whole shifts there with four people over a bad line (nobody is moved by the test, they walk and press E), `crew-vr` does it with made-up tracked hands, and `crew-look` takes the pictures. In VR a teammate is held by a closed grip: open the hand and they are on the floor.

## One idea
The host decides, and everything it decides is a **named state**. States already reach guests, sit in saves and are what scripts read, so there is no new packet and no new save section for any of this.

| State | Means |
|---|---|
| `crew_c_ID` | 0 fit, 1 bleeding, 2 down, 3 waiting for the next shift (ID is the match slot; 0 alone; 16 and up are practice teammates) |
| `crew_t_ID`, `crew_d_ID`, `crew_b_ID` | seconds left to bleed, who is dragging them (+1), per cent done on a med bay |
| `cell/NETID` | seconds left in a power cell, +1 |
| `seat/MAP/STATION` | which cell stands in that socket or charger |
| `paid/NETID` | that prop went into a drop-off |
| `shift_on`, `shift_left`, `shift_number`, `shift_warned`, `shift_made` | the shift |
| `shift_total`, `shift_short`, `shift_over` | everything brought in on this run; somebody left the shift while down; seconds left of the GAME OVER card |
| `crew_fetch`, `crew_fetch_cost` | seconds until the collection units have everybody back; 1 when it costs a warning |
| `who/SEAT` | the name in that seat, as a number, so pockets find their owner in a reopened run |

## Crew down (`MULTIPLAYER|...|downed=bleed|bleed=60`)
- No health: bleeding, on your feet, for `bleed` seconds. A teammate's medkit stops it (E). So does a health drop. A second blow after the first second of grace finishes it.
- Out of time: down. A teammate takes hold with E, walks, and lets go with E. A med bay in reach gets them up where they lie, with what they carried.
- Down in a match, you watch a teammate; Fire goes to the next. The world keeps running when the host is the one who is down.
- Everyone down, in a match or on a shift alone: **collection units** (the four-legged robots) come, drag everybody toward the nearest med bay, and nine seconds later they are up beside it, healed, with their things. The shift is over and it is one warning. The units are drawn by each machine from the states; nothing about them is sent.
- Somebody still down when a shift ends is fetched the same way, for nothing.
- Alone with no shift on, or on maps with no med bay, it is the ordinary death screen. In a match with no med bay it is a new run.
- **Joining late:** while a shift is on and somebody is down (or left while they were), a new player waits, watching, and is in on the next one. Otherwise they come in fit.
- Without `downed=bleed` nothing here happens and players come back after a few seconds, as before.

## Things you place (`STATION`)
`medbay`, `socket`, `charger`, `dropoff`, `teammate`, `store`. Fields are in the guide. A cell is any `CLUTTER` with `charge=`, ore is any with `worth=`. A socket's state can run anything that already takes a state: lamps, doors, lifts, a room's air (`airwhen=`), other stations (`when=`).

## The shift (`SHIFT`)
`start` set: the clock runs, `counts` is zeroed, and everything that was paid in is back where it began. Out of time: quota met, or one more warning. At `warnings` the `lost` state is set: nobody bleeds, med bays are off, and whatever sleeps on that state wakes. It ends when one person is left standing, nobody is, or `chase` seconds have gone by (150 unless the record says; 0 for no limit). Then every screen says **GAME OVER** with the shifts worked and what was brought in, and the run starts over with nothing kept. With no `lost` state the last warning goes straight to that card.

A quota that was met pays the crew what they brought in, in `company_credit` (or `SHIFT credit=`). One that was missed pays nothing. A new run starts with none.

### What the supervisor says (`SHIFT_SAY|when=MOMENT|words=TEXT|voice=TAKE`)
- He has something to say at seventeen moments. Ten are the shift: `start`, `quota` (just reached), `minute` (one left), `met`, `missed`, `down` (somebody is), `fetch` (everybody is), `lost` (the last warning), `outlast` (somebody lived), `over`. Five are the store: `spend` (credit, and nobody near a shelf for 45 seconds), `store` (somebody comes within 3.6 m of a shelf), `bought` (with `sells=ITEM`, only for that item), `short` (they cannot afford it), `closed` (they try it during a shift).
- Store talk is small talk (`Game::storeTalk`): it never interrupts, it waits nine seconds after anything else he says, and each kind is said once between two shifts (`bought` once an item). A guest who is refused asks the host all the same, so he can answer.
- Every line is a record, so the words, the voice and the moment are the map maker's. The Builder's Multiplayer page (its Crew part) writes them: **Supervisor > Speaks up** puts in the stock lines, and each can be changed or taken out. A file with none has a supervisor who says nothing.
- Several lines for one moment take turns, one a shift. The game's own notices (the quota, the warning count) go first, and he waits for them.
- The host picks the line and sends the words and the name of the take. Every screen shows it and every machine plays it, for as long as the recording lasts.
- The stock lines are in one place, `world/ShiftSays.h` (`waterworks.py` reads them from there), and their takes are the `shift_` lines in `tools/voice/extra.txt`.

### The jobs he thinks of (`TASK`, `ShiftWork.cpp`)
- `TASK|goal=|words=|voice=|does=STATE|count=1|pays=10|seconds=75|when=STATE|again=1`, at most 32 a file; `SHIFT jobs=N` (2) is how many a shift. The first comes 14 seconds in, the next 12 seconds after the last one ended, one at a time. The goal is under the clock with its own time and pay, and by the blue i for eight seconds.
- Done is `does` reaching `count`: a switch, a pad, a lever, or the counter itself (`claim_ore`, 50). It pays at once. Late, he takes it back and nothing else happens; a warning is for quotas.
- All of it is states (`job_now`, `job_left`, `job_done`, `job_late`, `job/N`), so guests, saves and scripts have it for nothing. `SHIFT_SAY` has two moments for it, `done` and `late`.

### Ore in the rock (`dig=`, `digs=`)
- `dig=12` on a prop: it hangs in the wall until that much hitting has been done to it. A fist does 1, a pick its `digs=` (4 in the Claim: three swings). No hand, no Physgloves and no jolt takes it out sooner. Out, it is thrown at the feet of whoever did it and is a prop like any other.
- A pick is any prop with `digs=`. Carried, Fire swings it instead of throwing it; in VR you swing it.
- Where people get out of breath (`stamina=`) a swing costs what a second and a half of running does (`Game::swingCost`). A Volt Mine speeds the arm up as it does the legs; out of breath it goes at two thirds. Alone, that is what a Volt Mine is for.
- Every blow is heard 16 m away by whatever hunts. That is the price, and the reason the loose lumps are worth less.
- A guest's blows go to the host as any other knock does. A lump that was paid for is back in the rock next shift.

## A run for another evening
In co-op the host saves the run after every shift (`run-FILE.rms` beside the saves). The Host page then offers **Saved run**: go on, or start a new one. States come back (credit, warnings, shifts, what the store sold), pockets find their owners by name whatever seat they take, and the host has their own pack and guns. The maps start as built, and a guest's own guns are not in the file. GAME OVER deletes it. There is no hand-over when the host leaves: the game ends, and the last finished shift is safe.

## The company store (`STATION|map|store|x|y|z|yaw|sells=ITEM|price=N`, `Store.cpp`)
- One station is one thing on a shelf. Look at it and press E. It costs what the item costs (`ITEM_TEXT price=`) unless the shelf has its own `price=`.
- It sells between shifts, out of the crew's shared credit. The host does the sums. A pocket holds nine of each.
- What somebody bought is `bag/SEAT/ITEM`, a state, so it saves and every guest has it. What was found lying about is an ordinary backpack item. Both are used from the pack.
- Four goods come with the engine (`Goods.h`), in every campaign, and a file's own `ITEM_TEXT` can change them or add more:

| Item | Does | Costs |
|---|---|---|
| `volt_mine` | a quarter faster for a minute | 10 |
| `bandage` | 20 health, or stops a teammate bleeding | 12 |
| `field_meal` | 25 health, runs twice as long for five minutes | 10 |
| `detta_beer` | no hit takes health for 45 seconds, then all of it does | 20 |

- Where the prices come from: the `store-worth-1`, `-2` and `-4` lab tubes work the Claim with the keys, flat out, with and without the goods. A hundred ore takes one person 54 s, two 29 s and four 12 s. With a Volt Mine each it is 35, 17 and 8.5 s, so by the time the quota is in, a can has brought in about 35, 20 or 7 ore for whoever drank it. At 10 it is a bargain alone and an even bet in a full crew. A meal saves next to no time in a mine that small, so it is priced as health (it was 15, more than a bandage for the same thing). A minute of Volt Mine covers one person's whole quota, and a meal outlasts the four-minute shift. Real people are slower than the simulation; if a price feels wrong in play, change `Goods.h` or the shelf's `price=`.
- **Numb** (`numb=1`): hits land, nothing is taken, and the total is kept in `owed_SEAT`. When it wears off the total comes off all at once and stops at 10 health. Somebody already at 10 or under keeps what they had. You cannot take another until it has worn off.
- `MULTIPLAYER stamina=SECONDS`: how long anybody can run before they have to walk (0, the default, for ever). A meal doubles it. Without it a meal is only the health.
- States: `fast_SEAT`, `fed_SEAT`, `numb_SEAT` (seconds left) and `fastby_SEAT`, `fedby_SEAT` (by how much, in hundredths).

## What the hunter learns (`AI learns=0..1`, `Habits.cpp`)
- An AI zone with `learns=` watches how the crew gets about inside it: running, creeping, hiding in lockers, torches on. Each is a number from 0 to 100 in a state: `NAME_runs`, `NAME_creeps`, `NAME_hides`, `NAME_torch`. A block can read them.
- A creature that has just lost somebody in that zone looks where people like that go: on ahead for runners, close by for creepers, the locker they use most for hiders. It never knows where anybody is.
- Two creatures after the same person inside that zone split up (`Game::goRound`): the near one comes straight on and is loud, the far one walks round and comes in from behind, quietly. It needs a real way round on its own floor of at most 34 metres, gives up when it is seen within 3 m or hurt, and no creature does it where nothing learns.
- It also reads how each of you is taking it (`Nerves.cpp`): fear from running, backing off, looking behind you, hiding and being hurt; calm from strolling. `NAME_fear` (0-100) can drive scripts. Frightened people wait up to a third longer for the next thing, calm ones a third less (`Game::beatWait`).
- Whoever is 7 m from the nearest friend for 4 seconds has strayed: `NAME_strayed` is their seat + 1, and creatures prefer them. It never tells a creature where anybody is.
- From two creatures up each gets a role (`Game::giveRoles`): one presses, one goes round, one stands at the way out, the rest wait in the dark until you run. `NAME_roles` is how many are at it.

## Difficulty and where a game starts

- `Settings::difficulty` (Easy, Normal, Hard; New Game page and Settings): what hurts you is multiplied by 0.6, 1 or 1.5 (`Game::toughness`), guards recognise you slower or faster, a suppressor lasts longer or shorter. Normal is the game as it was. In a match it is the host's.
- `Game::startChapter`: Chapter 1 with or without its introduction, or Chapter 2 (only listed once it is released, or with the dev tools).
- It keeps this through a lost run. A new game forgets it.
- `NOISE` can be told to come from `nook` (the hiding place used most) or `alone` (near whoever is furthest from the others).

## Scripts
`SCRIPT_REQUIRE` can count what lies in the event's box (`@props`, `@worth`, or one group: `@props:ore`) and people (`@players`, `@players_here`, `@crew_up`, `@crew_hurt`, `@crew_down`). Things in somebody's hands do not count yet.

## In the Builder
The **Crew kit** tool places all of it, the shelf goods too (**Something for sale**), and **Ore in the rock** and the **Pick**. The **Multiplayer** page has the bleeding rule, the shift and its jobs (**Jobs on the side**). A **Cable** dragged from a socket to a lamp, a door, a lift or a station wires it. The trigger's list of steps has the counters.
