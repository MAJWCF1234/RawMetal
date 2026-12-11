"""The city's sounds, from packs the user owns: Horror SFX (YourPalRob) and PSX Style Cars (GGBot).

  python tools/audio/import_city_sfx.py

They sit at the END of Sound.h (maps name sounds by number in places, so nothing before them may move), resources
3500 on, in this order. Loops first; Sound.h, SoundBank.h and AudioEngine.cpp keep the same order.
"""
import subprocess
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_horror_sfx as h  # noqa: E402  (its decode, levelling and encoders)

FIRST_RESOURCE = 3500
CARS = Path('O:/retro official/psx-style-cars/Sound effects')
PACK = Path('O:/retro official/Audio/Horror SFX Complete (ogg files).zip')
# (name, loop, source: a path in the pack, or a file of the car pack, seconds from, length, level)
CITY = [
    ('suburb_birds', True, 'Ambient/Birds in suburban neighborhood.ogg', 0, 20, .5),
    ('street_day', True, 'Ambient/Suburban Neighborhood_2.ogg', 0, 20, .5),
    ('car_engine', True, CARS / 'Car_Engine_Loop.ogg', 0, 8, .5),
    ('car_pass', False, 'Ambient/Car Driving By.ogg', 0, 9, .75),
    ('car_pass_fast', False, 'Ambient/Car_driving by_fast.ogg', 0, 7, .75),
    ('car_horn', False, CARS / 'Car_Horn.ogg', 0, 3, .6),
    ('car_door', False, 'Character/Car_door_shutting.ogg', 0, 2, .7),
    ('siren_far', False, 'Ambient/Cop Cars with Sirens_In The Distance.ogg', 0, 10, .6),
]


def main():
    h.WORK.mkdir(parents=True, exist_ok=True)
    h.OUT.mkdir(parents=True, exist_ok=True)
    lines = []
    with zipfile.ZipFile(PACK) as archive:
        members = {name.lower(): name for name in archive.namelist()}
        for index, (name, loop, source, start, length, peak) in enumerate(CITY):
            if isinstance(source, str):
                temp = h.WORK / f'{name}.ogg'
                temp.write_bytes(archive.read(members[(h.PACK + source).lower()]))
                source = temp
            samples = h.decode(source, start, length)
            if loop:
                master = h.WORK / f'{name}.wav'
                h.write_wav(master, h.level_bed(samples, -20.0))
                out = h.OUT / f'city_{name}.mp3'
                subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', str(master), '-ac', '1', '-c:a', 'libmp3lame', '-q:a', '6', str(out)], check=True)
            else:
                master = h.OUT / f'city_{name}.wav'
                h.write_wav(master, h.fade(h.level(h.trim_silence(samples), peak), 64, 2205))
                out = h.OUT / f'city_{name}.sfx'
                h.EncodeEffects.encode(master, out)
                master.unlink()
            print(f'{FIRST_RESOURCE + index} {out.name}: {len(samples) / 44100:.1f} s, {out.stat().st_size} bytes')
            lines.append(f'{FIRST_RESOURCE + index} RCDATA "assets/library/audio/{out.name}"')
    text = h.RC.read_text()
    text = h.re.sub(r'^\d+ RCDATA "assets/library/audio/city_[^"]+"\n', '', text, flags=h.re.M)
    if not text.endswith('\n'):
        text += '\n'
    with open(h.RC, 'w', newline='') as file:
        file.write(text + '\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
