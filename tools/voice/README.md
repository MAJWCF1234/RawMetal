# Voices

Every spoken line in the game, as it was directed: the words, with the ElevenLabs v4 tags in `[brackets]`.

| File | What is in it |
|---|---|
| `barks.txt` | Combat and patrol shouts, one per clip |
| `story.txt` | Scenes, radio, PA and D4 |
| `held.txt` | The locker capture, once per soldier's voice |
| `extra.txt` | Lines that had a caption and no voice |

To change a line:

1. Edit its text. One feeling per phrase, a tag at each turn, `[short pause]` for a breath.
2. `python tools/voice/record.py KEY` records two takes, listens back to them and scores them. `takes=5:0.5,9:0` tries other seeds. It needs `RM_VOICE_KEYS`, the path of a text file with the key in it. The key never goes in the repository.
3. `python tools/voice/wire.py` lists lines whose best take still has a problem. Empty is good.
4. `python tools/voice/wire.py catalog`, then `python tools/BakeNpcVoices.py`, then `python tools/voice/wire.py maps` puts the take in the bank and the words and timing in the maps.
5. Copy the maps, the bank and `NpcVoiceCatalog.h` to the Builder's copy (section 6 of the handoff), touch both `assets.rc`, build.
6. `python tools/voice/review.py` makes the page people listen to.

The scoring reads and times a take. It cannot tell whether it is any good. A person has to.

Written but not voiced, on purpose: the Silent Acre townspeople, the museum curator and Lab 4's typed messages.
