"""The handgun through its suppressor, from the purchased firearms pack.

Writes src/assets/audio/pistol-quiet.wav (mono 16-bit 44.1 kHz) and its RMS1
effect pistol-quiet.sfx; assets.rc names the .sfx as resource 3616.

  python tools/audio/import_pistol_quiet.py
"""
import array
import subprocess
import sys
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'tools'))
import EncodeEffects  # noqa: E402

SOURCE = Path('O:/retro official/Audio/Sound Effects/Firearms/Fire/pistol_fire_suppressed_ufx_1.ogg')
OUT = ROOT/'src/assets/audio'


def main():
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', str(SOURCE), '-ac', '1', '-ar', '44100', '-f', 's16le', '-'], capture_output=True, check=True).stdout
    s = array.array('h')
    s.frombytes(raw)
    s = s[:int(.7*44100)]
    top, fade = max(1, max(abs(x) for x in s)), int(.15*44100)
    out = array.array('h', (int(x*.62*32767/top*min(1.0, i/44.0)*min(1.0, (len(s)-i)/fade)) for i, x in enumerate(s)))
    wav = OUT/'pistol-quiet.wav'
    with wave.open(str(wav), 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(44100)
        w.writeframes(out.tobytes())
    frames, size = EncodeEffects.encode(wav, OUT/'pistol-quiet.sfx')
    print(f'pistol-quiet: {frames} frames, {size+12} bytes')


if __name__ == '__main__':
    main()
