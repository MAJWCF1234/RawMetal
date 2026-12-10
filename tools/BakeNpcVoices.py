"""Generate cached ElevenLabs masters and bake the NPC voice bank.

Credentials are read only at generation time from ELEVENLABS_API_KEY or an
explicit private --key-file. They are never written into assets or logs.
Running without --generate only rebakes existing local masters. Clips already
in the shipped bank whose masters are not cached here are carried over as they
are, so adding lines never regenerates (or changes) the existing voices.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import urllib.request
import urllib.error
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from scipy.signal import butter, sosfilt, resample_poly

ROOT = Path(__file__).resolve().parents[1]
# Eleven v3 reads the bracketed audio tags in each line ([shouting], [whispers],
# [grunts]...) as performance direction rather than words. Its stability is
# one of 0 (creative), .5 (natural) or 1 (robust).
MODEL = 'eleven_v3'
# Chapter 2's later lines were auditioned (several seeded takes, each checked by speech-to-text) on
# eleven_v4, which follows the tags more reliably; their catalog entries carry model and seed.
SETTINGS = {'stability': .5, 'similarity_boost': .75}
# What a speaker wears over the mouth is applied live by the audio engine from
# the speaker's model (bare face, face plate, respirator, sealed hood). The bake
# only adds the radio channel the squad roles and checkpoint soldiers call over.
# 11 is the Investigator heard over a squad's radio; 12 is the Investigator in person.
RADIO = {1, 3, 4, 6, 8, 11}
# 13 is a public-address horn or a film soundtrack heard through the facility's own speakers.
PA = {13}
# 14 is a machine's own voice: D4.
ROBOT = {14}
# Clips ship as MP3, 22050 Hz mono, LAME VBR q6 (about 40 kbps): Half-Life 2's
# speech bandwidth (~10 kHz) at under half the size of the IMA ADPCM they
# replaced. The engine decodes them with miniaudio like the music.
CLIP_CODEC = ['-c:a', 'libmp3lame', '-q:a', '6']


def encode_clip(ffmpeg, wav_or_none, samples=None):
    """MP3 clip bytes from processed float samples, or from a shipped WAV clip."""
    if samples is not None:
        source = ['-f', 'f32le', '-ar', '22050', '-ac', '1', '-i', '-']
        data = np.asarray(samples, dtype='<f4').tobytes()
    else:
        source = ['-i', '-']
        data = wav_or_none
    return subprocess.run([ffmpeg, '-v', 'error', *source, '-ar', '22050', '-ac', '1', *CLIP_CODEC, '-f', 'mp3', '-'],
                          input=data, capture_output=True, check=True).stdout


def radio_channel(samples, rate=22050):
    """Squad radio: narrow band, driven, light bit-crush and sample hold."""
    samples = sosfilt(butter(4, [380, 3000], btype='bandpass', fs=rate, output='sos'), samples)
    peak = max(np.max(np.abs(samples)), 1e-6)
    samples = np.tanh(samples / peak * 2.0) / np.tanh(2.0)
    coarse = resample_poly(samples, 1, 2)
    samples = np.repeat(coarse, 2)[:len(samples)]
    return np.round(samples * 2048) / 2048


def pa_channel(samples, rate=22050):
    """Public address: a horn speaker's band (no bass, a peaky upper mid), lightly driven, no crush."""
    samples = sosfilt(butter(3, [260, 4800], btype='bandpass', fs=rate, output='sos'), samples)
    samples = samples + .6 * sosfilt(butter(2, [1800, 3200], btype='bandpass', fs=rate, output='sos'), samples)
    peak = max(np.max(np.abs(samples)), 1e-6)
    return np.tanh(samples / peak * 1.4) / np.tanh(1.4)


def robot_voice(samples, rate=22050):
    """A service unit's speaker: a metal comb, a slow ring under the words, a narrowed band and a coarse step."""
    t = np.arange(len(samples)) / rate
    ringed = samples * (0.72 + 0.28 * np.sin(2 * np.pi * 62 * t))
    out = ringed.copy()
    for delay, gain in ((int(rate * .0053), .45), (int(rate * .0121), .28)):
        out[delay:] += gain * ringed[:-delay]
    out = sosfilt(butter(3, [170, 5200], btype='bandpass', fs=rate, output='sos'), out)
    peak = max(np.max(np.abs(out)), 1e-6)
    return np.round(np.tanh(out / peak * 1.5) / np.tanh(1.5) * 700) / 700


def curse_voice(samples, rate=22050):
    """What shows through a machine's voice (catalog "curse": seconds): a lower self under it, an old wireless set's
    band driven hard, crackle in the gaps and a slow waver. Same length as it was given."""
    grain, hop = int(rate * .055), int(rate * .055) // 4
    window = np.hanning(grain)
    shadow = np.zeros(len(samples) + grain)
    for start in range(0, len(samples), hop):
        read = start + np.arange(grain) * .79
        shadow[start:start + grain] += np.interp(read, np.arange(len(samples)), samples, right=0) * window
    shadow = shadow[:len(samples)] / 2.0
    out = sosfilt(butter(3, [330, 3300], btype='bandpass', fs=rate, output='sos'), samples + .7 * shadow)
    peak = max(np.max(np.abs(out)), 1e-6)
    out = np.tanh(out / peak * 3.0) / np.tanh(3.0)
    noise = np.random.default_rng(404)
    crackle = (noise.random(len(out)) > .9988) * noise.uniform(-.5, .5, len(out))
    hiss = sosfilt(butter(2, [900, 5000], btype='bandpass', fs=rate, output='sos'), noise.normal(0, .018, len(out)))
    out = out * (1 - .16 * (.5 + .5 * np.sin(2 * np.pi * 5.3 * np.arange(len(out)) / rate))) + crackle * .5 + hiss
    return out * np.sqrt(np.mean(samples * samples) / max(np.mean(out * out), 1e-12))


def master_voice(samples, rate=22050):
    """Mastering shared by every role: rumble high-pass, a gentle compressor
    so whispers and shouts sit at one level in the mix, and a soft limiter."""
    samples = sosfilt(butter(2, 75, btype='highpass', fs=rate, output='sos'), samples)
    # Envelope follower: 5 ms attack, 120 ms release; 3:1 above -20 dBFS.
    attack, release = np.exp(-1 / (.005 * rate)), np.exp(-1 / (.12 * rate))
    level = np.abs(samples)
    envelope = np.empty_like(level)
    current = 0.0
    for i, value in enumerate(level):
        coeff = attack if value > current else release
        current = coeff * current + (1 - coeff) * value
        envelope[i] = current
    threshold = 10 ** (-20 / 20)
    over = np.maximum(envelope / threshold, 1.0)
    samples = samples * over ** (1 / 3 - 1)
    return np.tanh(samples * 1.6) / np.tanh(1.6)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--generate', action='store_true')
    parser.add_argument('--key-file', type=Path)
    parser.add_argument('--masters', type=Path, default=ROOT / '.build/npc-voice-masters')
    args = parser.parse_args()
    catalog_path = ROOT / 'source-assets/cleanup-voices/catalog.json'
    catalog = json.loads(catalog_path.read_text(encoding='utf-8'))
    key = os.environ.get('ELEVENLABS_API_KEY', '')
    if args.generate and not key and args.key_file:
        lines = args.key_file.read_text().splitlines()
        candidates = []
        for i, line in enumerate(lines):
            if 'eleven' in line.lower():
                candidates += re.findall(r'(?:sk_)?[A-Za-z0-9_-]{30,}', line)
                if i + 1 < len(lines):
                    candidates += re.findall(r'(?:sk_)?[A-Za-z0-9_-]{30,}', lines[i + 1])
        candidates = list(dict.fromkeys(candidates))
        if len(candidates) != 1:
            raise SystemExit('Expected exactly one explicitly labelled ElevenLabs key')
        key = candidates[0]
    if args.generate and not key:
        raise SystemExit('Set ELEVENLABS_API_KEY or provide --key-file privately')
    ffmpeg = shutil.which('ffmpeg')
    if not ffmpeg:
        raise SystemExit('ffmpeg (with libmp3lame) is required to encode the voice clips')
    args.masters.mkdir(parents=True, exist_ok=True)
    processed = args.masters / 'processed'
    processed.mkdir(exist_ok=True)

    # The shipped bank, for clips whose masters are not cached locally.
    shipped, shipped_proof = [], []
    bank_path = ROOT / 'src/assets/cleanup-voices.bank'
    provenance_path = catalog_path.parent / 'provenance.json'
    if bank_path.exists() and provenance_path.exists():
        data = bank_path.read_bytes()
        count = struct.unpack_from('<I', data, 4)[0]
        offset = 8
        for _ in range(count):
            size = struct.unpack_from('<I', data, offset)[0]
            shipped.append(data[offset + 4:offset + 4 + size])
            offset += 4 + size
        shipped_proof = json.loads(provenance_path.read_text())['clips']

    def bake(indexed):
        index, entry = indexed
        # A line may name its own model, settings and seed (the take chosen in an audition);
        # lines that do not keep the original identity, so their masters and clips never change.
        identity = {'voice_id': entry['voice_id'], 'text': entry['text'],
                    'model_id': entry.get('model', MODEL), 'voice_settings': entry.get('settings', SETTINGS)}
        if 'seed' in entry:
            identity['seed'] = entry['seed']
        digest = hashlib.sha256(json.dumps(identity, sort_keys=True).encode()).hexdigest()
        master = args.masters / (digest + '.mp3')
        if entry.get('curse') is None and not master.exists() and index < len(shipped) and shipped_proof[index]['id'] == entry['id']                 and shipped_proof[index].get('generation_identity') == digest:
            # Carried over without its master: an older ADPCM clip is re-encoded once.
            data, proof = shipped[index], dict(shipped_proof[index])
            if data[:4] == b'RIFF':
                data = encode_clip(ffmpeg, data)
            proof.pop('wav_bytes', None)
            proof['clip_bytes'] = len(data)
            return data, proof
        if not master.exists():
            if not args.generate:
                raise RuntimeError('Missing cached master: ' + entry['id'])
            body = {k: v for k, v in identity.items() if k != 'voice_id'}
            request = urllib.request.Request(
                'https://api.elevenlabs.io/v1/text-to-speech/' + entry['voice_id'] + '?output_format=mp3_44100_128',
                data=json.dumps(body).encode(), headers={'xi-api-key': key, 'Content-Type': 'application/json'})
            try:
                with urllib.request.urlopen(request, timeout=120) as response:
                    data = response.read()
            except urllib.error.HTTPError as error:
                # Do not print request objects, headers, or private service payloads.
                raise RuntimeError(f'ElevenLabs HTTP {error.code} for {entry["id"]}; no automatic paid retry') from None
            if len(data) < 200:
                raise RuntimeError('Truncated generation: ' + entry['id'])
            temporary = master.with_suffix('.tmp')
            temporary.write_bytes(data)
            temporary.replace(master)
        decoded = subprocess.run([ffmpeg, '-v', 'error', '-i', str(master), '-f', 'f32le', '-ac', '1',
                                  '-ar', '22050', '-'], capture_output=True, check=True).stdout
        samples = np.frombuffer(decoded, dtype='<f4').copy()
        if not 0.2 < len(samples) / 22050 < 12 or np.max(np.abs(samples)) < .005:
            raise RuntimeError('Silent or implausible duration: ' + entry['id'])
        # Preserve delivery and timing; only trim extended encoder lead/tail silence.
        active = np.flatnonzero(np.abs(samples) > .008)
        lead = max(0, active[0]-1102)
        samples = samples[lead:min(len(samples), active[-1]+2205)]
        if entry['role'] in RADIO:
            samples = radio_channel(samples)
        elif entry['role'] in PA:
            samples = pa_channel(samples)
        elif entry['role'] in ROBOT:
            samples = robot_voice(samples)
        if entry.get('curse') is not None:   # from that second of the take on, eased in over a tenth
            k = np.clip((np.arange(len(samples)) - (entry['curse'] * 22050 - lead)) / 2205, 0, 1)
            samples = samples * (1 - k) + curse_voice(samples) * k
        samples = master_voice(samples)
        rms = np.sqrt(np.mean(samples*samples))
        samples *= min(.15 / max(rms, 1e-6), .88 / max(np.max(np.abs(samples)), 1e-6))
        fade = min(110, len(samples)//2)
        samples[:fade] *= np.linspace(0, 1, fade)
        samples[-fade:] *= np.linspace(1, 0, fade)
        clip = processed / (entry['id'] + '.mp3')
        clip.write_bytes(encode_clip(ffmpeg, None, samples))
        result = {'id': entry['id'], 'master_sha256': hashlib.sha256(master.read_bytes()).hexdigest(),
                  'generation_identity': digest, 'seconds': round(len(samples)/22050, 4),
                  'clip_bytes': clip.stat().st_size, 'radio': entry['role'] in RADIO}
        if 'seed' in entry:
            result.update(model=identity['model_id'], seed=entry['seed'], public_address=entry['role'] in PA)
        print('Ready:', entry['id'], result['seconds'], 'seconds', flush=True)
        return clip.read_bytes(), result

    # Two concurrent calls stay within the account's normal request capacity.
    with ThreadPoolExecutor(max_workers=2) as pool:
        results = list(pool.map(bake, enumerate(catalog['clips'])))
    bank = b'RVB1' + struct.pack('<I', len(results))
    for data, _ in results:
        bank += struct.pack('<I', len(data)) + data
    target = ROOT / 'src/assets/cleanup-voices.bank'
    target.write_bytes(bank)
    cues = catalog['cues']
    header = ['#pragma once', '#include <array>', 'namespace retro {',
              'enum class NpcVoiceCue {' + ','.join(cues) + '};',
              'struct NpcVoiceClip {int role; NpcVoiceCue cue; float seconds; int stance=0; int mood=0; const char* line="";};',
              f'inline constexpr std::array<NpcVoiceClip,{len(results)}> NpcVoiceClips={{{{']
    for entry, (_, proof) in zip(catalog['clips'], results):
        # stance (1 hostile, 2 truce, 3 ally), mood (1 steady, 2 shaken, 3 broken) and a dialogue line key are optional.
        header.append(f' {{{entry["role"]},NpcVoiceCue::{entry["cue"]},{proof["seconds"]:.4f}f,{entry.get("stance",0)},{entry.get("mood",0)},"{entry.get("line","")}"}},')
    header += ['}};', '}']
    (ROOT / 'src/audio/NpcVoiceCatalog.h').write_text('\n'.join(header)+'\n')
    provenance = {'provider': 'ElevenLabs', 'model': MODEL, 'settings': SETTINGS,
                  'codec': 'MP3 22050 Hz mono, LAME VBR q6',
                  'bank_bytes': len(bank), 'bank_sha256': hashlib.sha256(bank).hexdigest(),
                  'clips': [proof for _, proof in results]}
    (catalog_path.parent / 'provenance.json').write_text(json.dumps(provenance, indent=2)+'\n')
    print('Baked', len(results), 'clips;', len(bank), 'bytes')


if __name__ == '__main__':
    main()
