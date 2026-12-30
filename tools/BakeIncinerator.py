"""Bake the Incinerator (cleanup body 7): somebody else's skeleton doing Mixamo's and Carnegie Mellon's motion.
And the riot guard (body 8), who came with a walk, a run and a shove of his own and borrows the rest.

blender -b --python-exit-code 1 --python tools/BakeIncinerator.py -- [--who incinerator|riotguard] [--out DIR]
BakeCleanupDirect.py copies poses between identical rigs. This one has no fingers, a different spine and arms that hang
in an A, so every limb is first swung to where the source's rests, then turned the way the source turned. Same four files
out (mesh, RMA3 bank with RML1 joints and RMD1 clocks, RMC2 arms), so nothing downstream can tell.
"""
import argparse, json, math, struct, sys
from pathlib import Path
import bpy
import numpy as np
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parents[1]
PACK = Path('O:/retro official/rigged_pyro_incinerator - pixel/rigged_pyro_incinerator.fbx')
HEAVY = ROOT / 'source-assets/mixamo-motion/heavy-direct'
CMU = ROOT / 'source-assets/cmu-mocap/79_77.bvh'
ap = argparse.ArgumentParser()
ap.add_argument('--out', type=Path, default=ROOT / 'src/assets/actors/cleanup')
ap.add_argument('--who', choices=('incinerator', 'riotguard'), default='incinerator')
args = ap.parse_args(sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else [])

# Slots the squad already uses: 0 standing, 1 walking, 2 the attack, 3 hit, 4 death, 5 crouched; then the two get-ups.
CLIPS = [
    dict(path=HEAVY / 'pro-rifle-pack/idle.fbx', loop=True),
    dict(path=HEAVY / 'pro-rifle-pack/walk forward.fbx', loop=True),
    # Nobody has filmed a man with a flamethrower for free. Subject 79 did, however, vacuum a floor, and it is the same job.
    dict(path=CMU, loop=False, seconds=(2.0, 6.6), eased=.10),
    dict(path=HEAVY / 'basic-shooter-pack/hit reaction.fbx', loop=False),
    dict(path=HEAVY / 'pro-rifle-pack/death from front headshot.fbx', loop=False),
    dict(path=HEAVY / 'pro-rifle-pack/idle crouching.fbx', loop=True),
    dict(path=HEAVY / 'special/getting-up-getting-up-from-back.fbx', loop=False, stays=True, rate=12, seconds=(2.4, 6.0)),
    dict(path=HEAVY / 'special/getting-up-getting-up-from-stomach.fbx', loop=False, stays=True, rate=12, seconds=(1.5, 6.1)),
]
RIOT = args.who == 'riotguard'
if RIOT:
    PACK = Path('O:/retro official/enforcer riot guard - pixel/enforcer riot guard.fbx')
    CLIPS = [
        dict(path=HEAVY / 'locomotion-pack/idle.fbx', loop=True),
        dict(path=PACK, action='Walking', loop=True),
        # Idle to braced in nine frames, then all of the shove, which ends braced. Behind the plate he holds still at frame 9.
        dict(path=PACK, action='Shield_Push_Left', loop=False, lead=9, plate=True),
        CLIPS[3], dict(CLIPS[4], path=HEAVY / 'pro-rifle-pack/death from the front.fbx'), CLIPS[5], CLIPS[6], CLIPS[7],
        dict(path=PACK, action='Running', loop=True),
    ]
# Which way the bone goes, what it shows the front, and which side of the bone that is.
PLATE = {'LeftArm': ((0, -.82, -.5), (0, -1, .4), (0, 0, 1)), 'LeftForeArm': ((-.7, -.12, .7), (0, -1, 0), (-.0841, 0, -.9965)), 'LeftHand': None}


def aimed(along, front, side):
    d, f, y, n = Vector(along).normalized(), Vector(front), Vector((0, 1, 0)), Vector(side).normalized()
    f = (f - d * f.dot(d)).normalized()
    return Matrix((d, f, d.cross(f))).transposed() @ Matrix((y, n, y.cross(n)))


M = lambda n: 'mixamorig:' + n
MIXAMO = {'Hips': M('Hips'), 'Spine02': M('Spine'), 'Spine01': M('Spine1'), 'Spine': M('Spine2'), 'neck': M('Neck'), 'Head': M('Head')}
BVH = {'Hips': 'Hips', 'Spine02': 'LowerBack', 'Spine01': 'Spine', 'Spine': 'Spine1', 'neck': 'Neck', 'Head': 'Head'}
for s in ('Left', 'Right'):
    for b in ('Shoulder', 'Arm', 'ForeArm', 'Hand', 'UpLeg', 'Leg', 'Foot', 'ToeBase'):
        MIXAMO[s + b] = M(s + b)
        BVH[s + b] = s + b
NEXT = {'Arm': 'ForeArm', 'ForeArm': 'Hand', 'UpLeg': 'Leg', 'Leg': 'Foot'}   # limbs that are swung to the source's rest


def engine(p):
    return np.stack([p[..., 0], p[..., 2], -p[..., 1]], -1)


def load(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if path.suffix == '.bvh':
        bpy.ops.import_anim.bvh(filepath=str(path), axis_up='Y', axis_forward='-Z', use_fps_scale=False, update_scene_fps=True)
    else:
        bpy.ops.import_scene.fbx(filepath=str(path))
    return next(o for o in bpy.context.scene.objects if o.type == 'ARMATURE')


# ---- The body ----
rig = load(PACK)
mesh = next(o for o in bpy.context.scene.objects if o.type == 'MESH')
if RIOT:   # the same bones by the other pack's names, so there is one set of names below
    for b in list(rig.data.bones):
        for ours, theirs in MIXAMO.items():
            if b.name == theirs:
                b.name = ours
                break
order = [b.name for b in rig.data.bones]            # parents first
parent = {b.name: b.parent.name if b.parent else None for b in rig.data.bones}
rest = {b.name: (rig.matrix_world @ b.matrix_local).copy() for b in rig.data.bones}
head = {n: rest[n].to_translation() for n in order}
me = mesh.data
me.calc_loop_triangles()
raw = np.array([mesh.matrix_world @ v.co for v in me.vertices])
names = [g.name for g in mesh.vertex_groups]
W = np.zeros((len(raw), len(order)))
for i, v in enumerate(me.vertices):
    for g in v.groups:
        if names[g.group] in order:
            W[i, order.index(names[g.group])] += g.weight
assert (W.sum(1) > 0).all()
W /= W.sum(1, keepdims=True)
low, high = raw[:, 2].min(), raw[:, 2].max()
SCALE = 1.6 / (high - low)
origin = np.array([head['Hips'].x, head['Hips'].y, low])
norm = lambda p: engine((np.asarray(p) - origin) * SCALE)
uv = me.uv_layers.active.data
corners, uvs, mats = [], [], []
hw = W[:, order.index('Head')] + W[:, order.index('neck')]
for t in me.loop_triangles:
    corners += list(t.vertices)
    uvs += [tuple(uv[li].uv) for li in t.loops]
    mats.append('cleanup_head' if hw[list(t.vertices)].mean() > .5 else 'cleanup_body')
points = norm(raw)
key, reps, remap = {}, [], []
for i in range(len(raw)):
    k = (tuple(np.round(points[i], 6)), tuple(np.round(W[i], 6)))
    if k not in key:
        key[k] = len(reps)
        reps.append(i)
    remap.append(key[k])
idx = [remap[i] for i in corners]
rawU, WU, pointsU = raw[reps], W[reps], points[reps]
lines = ['# Incinerator, retargeted skin; Y-up, +Z forward', 'o Cleanup']
for f in range(len(mats)):
    for k in range(3):
        lines += ['v %.7f %.7f %.7f' % tuple(points[corners[f * 3 + k]]), 'vt %.7f %.7f' % uvs[f * 3 + k]]
    lines += ['usemtl ' + mats[f], 'f %d/%d %d/%d %d/%d' % tuple(n for k in (1, 2, 3) for n in (f * 3 + k,) * 2)]
col = lambda n: WU[:, [i for i, b in enumerate(order) if b == n or (n.endswith('Hand') and b.startswith(M(n)))]].sum(1)   # a hand and its fingers
handDir, joints, palms = {}, [], []
for s in ('Right', 'Left'):
    w = col(s + 'Hand')
    c = (rawU * w[:, None]).sum(0) / w.sum()
    d = Vector(c) - head[s + 'Hand']
    handDir[s] = rest[s + 'Hand'].to_3x3().inverted() @ d.normalized()
    for b in ('Arm', 'ForeArm', 'Hand'):
        joints += list(norm(head[s + b]))
    palms += list(engine(np.array(d.normalized())))
arm = []
for i in range(len(rawU)):
    vals = []
    for s in ('Right', 'Left'):
        h, f, u = col(s + 'Hand')[i], col(s + 'ForeArm')[i], col(s + 'Arm')[i]
        vals.append((u + f + h, f + h, h))
    side = int(vals[1][0] > vals[0][0])
    a, l, p = vals[side]
    a = max(a, 1e-9)
    arm.append((round(min(1, a) * 255), round(min(1, l / a) * 255), round(min(1, p / a) * 255), side))
calibration = b'RMC2' + struct.pack('<24fI', *(joints + palms), len(idx)) + bytes(v for i in idx for v in arm[i])
print('BODY', len(raw), len(rawU), len(mats), 'hands', [int((col(s + 'Hand') > .5).sum()) for s in ('Right', 'Left')],
      'hoses', [int((col(b) > .3).sum()) for b in ('Bone_021', 'Bone_022', 'Bone_023')] if not RIOT else None)
restU = {n: rest[n].inverted() for n in order}

# ---- The motion ----
frames_all, layers_all, counts, times = [], [], [], []
idle = None
for number, spec in enumerate(CLIPS):
    assert spec['path'].is_file(), spec['path']
    src = load(spec['path'])
    bvh = spec['path'].suffix == '.bvh'
    names_of = BVH if bvh else MIXAMO
    acts = [a for a in bpy.data.actions if (a.name.split('|')[-1] == spec['action'] if 'action' in spec else bvh or '|mixamo.com|Layer0' in a.name)]
    act = min(acts, key=lambda a: a.name.count('|'))
    src.animation_data_create()
    src.animation_data.action = act
    if act.slots:
        src.animation_data.action_slot = act.slots[0]
    fps = 120. if bvh else bpy.context.scene.render.fps / bpy.context.scene.render.fps_base
    first, last = act.frame_range
    if 'seconds' in spec:
        first, last = first + spec['seconds'][0] * fps, first + spec['seconds'][1] * fps
    seconds = (last - first) / fps
    n = max(2, math.ceil(seconds * spec.get('rate', 24) - 1e-6) + 1)
    sr = {t: (src.matrix_world @ src.data.bones[s].matrix_local) for t, s in names_of.items()}
    sh = {t: m.to_translation() for t, m in sr.items()}
    up = lambda h, a, b, c: (h[a] - h[b]).length + (h[b] - h[c]).length
    ratio = up(head, 'LeftUpLeg', 'LeftLeg', 'LeftFoot') / up(sh, 'LeftUpLeg', 'LeftLeg', 'LeftFoot')
    swing = {}
    for t in names_of:
        limb = t.replace('Left', '').replace('Right', '')
        side = t[:len(t) - len(limb)]
        q = Matrix.Identity(3)
        if limb in NEXT:
            q = (head[side + NEXT[limb]] - head[t]).rotation_difference(sh[side + NEXT[limb]] - sh[t]).to_matrix()
        elif limb == 'Hand':
            to = sh[t] - sh[side + 'ForeArm']
            q = (rest[t].to_3x3() @ handDir[side]).rotation_difference(to).to_matrix()
        elif bvh and limb in ('Foot', 'ToeBase'):   # their rest stands on tiptoe; ours does not
            to = sh[side + 'ToeBase'] - sh[side + 'Foot']
            q = Vector((to.x, to.y, 0)).rotation_difference(to).to_matrix()
        swing[t] = q
    srR = {t: m.to_quaternion().to_matrix() for t, m in sr.items()}
    grab = []
    for k in range(n):
        at = first + (last - first) * k / (n - 1)
        bpy.context.scene.frame_set(int(at), subframe=at - int(at))
        bpy.context.view_layer.update()
        grab.append({t: (src.matrix_world @ src.pose.bones[s].matrix).copy() for t, s in names_of.items()})
    face = Matrix.Identity(3)
    if bvh:   # which way he was going in their lab, turned to straight ahead (-Y here)
        ahead = Vector((0, 0, 0))
        for g in grab:
            across = g['LeftUpLeg'].to_translation() - g['RightUpLeg'].to_translation()
            across.z = 0
            ahead += across.normalized().cross(Vector((0, 0, 1)))
        ahead.normalize()
        face = Matrix.Rotation(-math.atan2(ahead.x, -ahead.y), 3, 'Z')
        assert (face @ ahead).y < -.999, face @ ahead
    frames, layers, hold, held = [], [], None, {}
    ramp = lambda a, b, k: min(1, max(0, (k - a) / (b - a)))
    for k, g in enumerate(([grab[-1]] if spec.get('stays') else []) + grab):
        world = {}
        for b in order:
            if b in names_of:
                turn = face @ g[b].to_quaternion().to_matrix() @ srR[b].inverted()
                r = turn @ swing[b] @ rest[b].to_3x3()
                if 'plate' in spec and b in PLATE:   # braced, it is across his chest and he looks over it. The pack had it lying flat
                    if b == 'LeftHand':
                        to = held['LeftForeArm'] @ rest['LeftForeArm'].to_3x3().inverted() @ rest[b].to_3x3()
                    else:
                        to = aimed(*PLATE[b])
                    held[b] = to
                    r = r.to_quaternion().slerp(to.to_quaternion(), ease(1 - ramp(4, 13, k) + ramp(44, n - 1, k))).to_matrix()
            else:
                r = world[parent[b]].to_3x3() @ rest[parent[b]].to_3x3().inverted() @ rest[b].to_3x3()
            if parent[b]:
                p = world[parent[b]] @ (rest[parent[b]].inverted() @ head[b])
            else:
                p = head[b] + face @ (g[b].to_translation() - sh[b]) * ratio
            world[b] = Matrix.Translation(p) @ r.to_4x4()
        T = np.array([np.array(world[b] @ restU[b]) for b in order])
        v4 = np.concatenate([rawU, np.ones((len(rawU), 1))], 1)
        posed = norm(np.einsum('vb,bij,vj->vi', WU, T, v4)[:, :3])
        root = norm(world['Hips'].to_translation())
        drift = np.array([root[0], 0, root[2]])
        if spec.get('stays'):
            if hold is None:
                hold = drift
                continue
            drift = hold
        off = drift + np.array([0, posed[:, 1].min(), 0])
        J = lambda b: norm(world[b].to_translation()) - off
        layer = [J('Hips'), J('Spine')]
        for s in ('Right', 'Left'):
            d = world[s + 'Hand'].to_3x3() @ handDir[s]
            layer += [J(s + 'Arm'), J(s + 'ForeArm'), J(s + 'Hand'), engine(np.array(d.normalized()))]
        frames.append(posed - off)
        layers.append(np.array(layer))
    frames, layers = np.array(frames), np.array(layers)
    ease = lambda t: t * t * (3 - 2 * t)
    if spec['loop']:
        gap = np.linalg.norm(frames[0] - frames[-1], axis=1).max()
        start = int((n - 1) * .875)
        for i in range(start, n):
            t = ease((i - start) / max(1, n - 1 - start))
            frames[i] += (frames[0] - frames[i]) * t
            layers[i] += (layers[0] - layers[i]) * t
        print('CLOSURE', number, round(float(gap), 3))
        assert gap < .2, gap
    if 'lead' in spec:
        m = spec['lead']
        t = [ease(i / m) for i in range(m)]
        frames = np.concatenate([[idle[0] + (frames[0] - idle[0]) * k for k in t], frames])
        layers = np.concatenate([[idle[1] + (layers[0] - idle[1]) * k for k in t], layers])
        n, seconds = n + m, seconds + m / 24
    if number == 0:
        idle = frames[0].copy(), layers[0].copy()
    if 'eased' in spec:   # out of standing about, into it, and back: a tenth of the take at either end
        m = max(2, int((n - 1) * spec['eased']))
        for i in range(m):
            for j in (i, n - 1 - i):
                t = ease(i / m)
                frames[j] = idle[0] + (frames[j] - idle[0]) * t
                layers[j] = idle[1] + (layers[j] - idle[1]) * t
    for l in layers:
        for c in (5, 9):
            l[c] /= np.linalg.norm(l[c])
    assert np.isfinite(frames).all() and abs(frames).max() < 32
    frames_all.append(frames)
    layers_all.append(layers)
    counts.append(n)
    times.append(seconds)
    print('CLIP', number, spec['path'].name, 'seconds %.2f samples %d tall %.2f' % (seconds, n, frames[:, :, 1].max()))
F, L = np.concatenate(frames_all), np.concatenate(layers_all)
bank = b'RMA3' + struct.pack('<4I', len(idx), len(F), len(CLIPS), len(rawU)) + struct.pack('<%dH' % len(idx), *idx) + struct.pack('<%dI' % len(CLIPS), *counts)
bank += np.round(F * 1000).astype('<i2').tobytes()
bank += b'RML1' + struct.pack('<4I', 2, len(F), len(CLIPS), 120) + L.astype('<f4').tobytes()
bank += b'RMD1' + struct.pack('<I', len(CLIPS)) + struct.pack('<%df' % len(CLIPS), *times)
args.out.mkdir(parents=True, exist_ok=True)
for name, data in (('.obj', ('\n'.join(lines) + '\n').encode()), ('-animation.bin', bank), ('-skin.bin', calibration)):
    (args.out / (args.who + name)).write_bytes(data)
print('BAKED', args.who, len(bank))
