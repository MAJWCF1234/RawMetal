# Walking

With pictures: [Bodies](../Tech/bodies.md).

Everybody with two legs walks on `biped::Walker` (`src/world/BipedWalker.h`): guards, staff, scripted people on rails,
other players, and your own legs, on the desk and in a headset. A foot that is down stays where it was put, in the
world, until it is lifted. The clip still decides how somebody walks. The walker decides where the feet go.

The method is Valve's: [The Right Foot in the Wrong Place](https://history.siggraph.org/wp-content/uploads/2022/06/2021-Talks-Heuvel_The-Right-Foot-in-the-Wrong-Place.pdf) (SIGGRAPH 2021).


**Walking straight, the legs are the clip's**, at the clip's own quick pace, sliding a little and looking better for it. The
walker takes the feet only for turns, starts, stops, stairs, sidesteps, backing, crouching and shoves (`Walker::busy`, `care`,
and `keep` for each foot). A foot is taken where it is and given back in the air. While they are his, his body dips as each
foot lands and his hips go over the foot that has him (`dip`, `sway`).

## How it works

1. **The gait table** (`src/world/GaitData.inc`, `StandData.inc`) holds what each walk clip does: when each foot leaves
   and lands, how high it goes and how far a cycle travels. It is measured from the clips, in heights rather than
   metres. Do not edit it. After changing a clip or a body, run `lab.py run --feature=gait-table` and check in what it writes.
2. **The walker** plants feet. When the clip lifts one, it predicts where he will be when that foot comes down, from his
   speed and his turn, finds the floor there and swings the foot to it. It keeps correcting until just before it lands.
   A landing is moved off a wall, off a ledge, onto the tread of a stair and out of the way of his other foot.
3. **Early steps.** A foot further behind than its leg allows is lifted without waiting for the clip. That is what a
   square corner needs. `Walker::tired` is the drawing's way of saying the same thing: this leg came up short.
4. **Standing still**, a foot is only moved when he has turned or been moved away from it, one at a time.
5. **A foot out of step with its clip is levelled** (`Foot::level`), or an early step would land on its toes.
6. **`limber::bend`** draws it: two-bone legs, the heel coming up before the hips come down, the hips turning a little
   with the feet.

## Who runs it

| Who | Where |
| --- | --- |
| Guards, staff, railed people | `Game::updateStrides` (`src/game/Stride.cpp`), within `stride::Near` (26 m) |
| Other players | `PlayerFeet` in `RemotePlayers.cpp` |
| You | `PlayerFeet m_bodyFeet` in `Scene3D.cpp` |

- **Guests** work out their own. Nothing is sent and nothing is saved; everybody's feet are found again on loading.
- **Balance** still wins: a shoved man's recovery steps (`Balance.cpp`) start from where his feet really are.
- **Footsteps** are heard when a foot lands. Beyond 26 m they go by the metre, as they always did.
- **In a headset**, walking about your own room moves your legs too, and ducking bends your knees.
- **A player's cadence** follows the footsteps, unless that would ask for a stride longer than the body's legs.

`stride::Enabled = false` gives the old walk back, for comparing.

## Checking it

- `foot-slide`: twelve paths, eight bodies, old walk against new. Prints how far each planted foot moved.
- `foot-slide-game`: a guard and a scientist round a pillar in the real game, footsteps counted, saved in mid-stride.
- `foot-film`: before and now, side by side. `foot-players`: the four players, your own feet, and a headset walking and ducking.
- `gait-table`: the checked-in table against the clips.
