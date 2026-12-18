"""The interface's sounds: the hologram menu's hum, the swish of moving through it and the select kerchunk.

  python tools/audio/import_ui_sfx.py

The sources are the takes the user picked from the study (.build/interface-study/sounds), themselves cut from packs
the user owns (ROT Horror Audio Bundle: Pure Sci-Fi, Melee, Firearms/Reloading). They sit at the END of Sound.h
(UiHum on), resources 3600 on, in this order. Every one ships as RMS1 so the hum loops on its exact samples and the
clicks land where they were cut.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_horror_sfx as h  # noqa: E402  (its decode, writer, encoder and paths)

FIRST_RESOURCE = 3600
TAKES = h.ROOT / '.build' / 'interface-study' / 'sounds'
# (name, the take, seconds long at most)
UI = [
    ('hum', 'holo_hum_loop.mp3', 30),
    ('move_1', 'holo_move_1.mp3', 3),
    ('move_2', 'holo_move_2.mp3', 3),
    ('select', 'holo_select_kerchunk_D_bitcrushed.mp3', 3),
    ('hiss', 'study:hiss', 30),
    ('static', 'holo_static_feed_change.mp3', 2),
    *[(f'spit_{n}', f'holo_spit_{n}.mp3', 1) for n in range(1, 8)],
]
STUDY_BANK = h.ROOT / '.build' / 'interface-study' / 'Interface' / 'hologram-sounds.js'


def take(source):
    """A take on disk, or one of the clips the study keeps inline (hologram-sounds.js), written out to decode."""
    if not source.startswith('study:'):
        return TAKES / source
    import base64
    key = source.split(':', 1)[1]
    found = h.re.search(rf"\n{key}:'([A-Za-z0-9+/=]+)'", STUDY_BANK.read_text(encoding='utf8'))
    h.WORK.mkdir(parents=True, exist_ok=True)
    path = h.WORK / f'study_{key}.ogg'
    path.write_bytes(base64.b64decode(found.group(1)))
    return path


def main():
    h.OUT.mkdir(parents=True, exist_ok=True)
    lines = []
    for index, (name, source, length) in enumerate(UI):
        samples = h.decode(take(source), 0, length)
        master = h.OUT / f'ui_{name}.wav'
        h.write_wav(master, samples)
        out = h.OUT / f'ui_{name}.sfx'
        h.EncodeEffects.encode(master, out)
        master.unlink()
        print(f'{FIRST_RESOURCE + index} {out.name}: {len(samples) / 44100:.2f} s, {out.stat().st_size} bytes')
        lines.append(f'{FIRST_RESOURCE + index} RCDATA "assets/library/audio/{out.name}"')
    text = h.RC.read_text()
    text = h.re.sub(r'^\d+ RCDATA "assets/library/audio/ui_[^"]+"\n', '', text, flags=h.re.M)
    if not text.endswith('\n'):
        text += '\n'
    h.RC.write_text(text + '\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
