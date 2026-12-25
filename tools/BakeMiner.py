"""Build the XRK mining robot's runtime FBX and texture (creature kind Miner).

  blender -b --python tools/BakeMiner.py -- XRKReduxShowcase.fbx TEXTURES_DIR OUT.fbx OUT.png nightmare-creature-1_PSX.fbx [SHEET.png]
  RawMetalAuthoredCreatureBake OUT.fbx OUT-animation.bin Miner_Idle Miner_Walk Miner_Attack Miner_Pain Miner_Death Miner_Crawl Miner_CrawlGrab

The pack (O:/retro official/old-xrk-mining robot-standalone.zip / mining robot-drone.zip) brings a 65-bone rig, one
skinned mesh on three sheets, and no usable takes. The mesh is thinned, its sheets packed into one, a lamp lens added to
the face (material *_glow, which the engine lights while it is awake), and seven clips keyed here at 30 fps from turns
about world axes, every frame set down on the floor.

The crawl is somebody else's: the Pointer's captured one, put on this skeleton, with most of its poses thrown away and
the joints left to get from one to the next like servos do. A dead man's crawl with a machine's idea of smooth.
"""
import bpy, sys, os, math
import numpy as np
from mathutils import Matrix, Vector

src, texdir, out_fbx, out_png, crawler = sys.argv[sys.argv.index('--') + 1:][:5]
extra = sys.argv[sys.argv.index('--') + 1:][5:]
FPS, TRIS = 30, 5200
# Which of its bones drives which of ours. Fingers, toes and the jaw stay home.
DRIVES = {'Hips': 'Hips_ctrl', 'Spine': 'spine_2', 'Chest': 'spine_4', 'NeckLower': 'Neck', 'Head': 'Head'}
for a, b in (('L', '.L'), ('R', '.R')):
    DRIVES.update({'Shoulder_' + a: 'Clavicle' + b, 'Upperarm_' + a: 'Upper_arm' + b, 'Forearm_' + a: 'Bottom_arm' + b, 'Hand_' + a: 'Hand' + b,
                   'Thigh_' + a: 'Upper_leg' + b, 'Shin_' + a: 'Bottom_low_leg' + b, 'Foot_' + a: 'Foot' + b})


def capture(path, names):
    """Each clip as [frame][our bone] -> how far its bone has turned from rest, in the world; and which way it pointed at rest."""
    bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.fbx(filepath=os.path.abspath(path))
    rig = next(o for o in bpy.context.scene.objects if o.type == 'ARMATURE'); w = rig.matrix_world.to_quaternion(); out = {}
    along = {t: (w @ (rig.data.bones[s].tail_local - rig.data.bones[s].head_local)).normalized() for t, s in DRIVES.items()}
    for name in names:
        act = next(a for a in bpy.data.actions if a.name.split('|')[-1] == name); rig.animation_data_create(); rig.animation_data.action = act
        if act.slots:
            rig.animation_data.action_slot = act.slots[0]
        a, b = (int(round(v)) for v in act.frame_range); frames = []
        for f in range(a, b + 1):
            bpy.context.scene.frame_set(f); bpy.context.view_layer.update()
            frames.append({t: (w @ rig.pose.bones[s].matrix.to_quaternion() @ (w @ rig.data.bones[s].matrix_local.to_quaternion()).inverted()) for t, s in DRIVES.items()})
        out[name] = frames
    return out, along


CAPTURED, ALONG = capture(crawler, ('crawl', 'crawl_bite'))
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene; sc.render.fps = FPS
bpy.ops.wm.fbx_import(filepath=os.path.abspath(src))
arm = next(o for o in sc.objects if o.type == 'ARMATURE')
body = next(o for o in sc.objects if o.type == 'MESH')
for a in list(bpy.data.actions):
    bpy.data.actions.remove(a)
for o in (arm, body):
    if o.animation_data:
        o.animation_data_clear()
for pb in arm.pose.bones:
    pb.matrix_basis = Matrix()
bpy.context.view_layer.update()

# ---- one space: the mesh and the rig both in world metres, feet on the floor
MA, MB = arm.matrix_world.copy(), body.matrix_world.copy()
body.parent = None
body.data.transform(MB); body.matrix_world = Matrix.Identity(4)
arm.data.transform(MA); arm.matrix_world = Matrix.Identity(4)
zs = [v.co.z for v in body.data.vertices]
D = Matrix.Translation((0, 0, -min(zs))); body.data.transform(D); arm.data.transform(D)

# ---- one sheet: body, head, hands, and a lamp tile
size = 1024; half = size // 2
sheet = np.zeros((size, size, 4), np.float32); sheet[..., 3] = 1
slot = {'MainBody': (0, 0), 'Head': (1, 0), 'Hands': (0, 1)}
for name, (ix, iy) in slot.items():
    im = bpy.data.images.load(os.path.join(os.path.abspath(texdir), name + '_Base_color_sRGB.png')); im.scale(half, half)
    px = np.array(im.pixels[:], np.float32).reshape(half, half, 4)
    sheet[iy * half:(iy + 1) * half, ix * half:(ix + 1) * half, :3] = np.clip(px[..., :3] * 1.25, 0, 1)
sheet[half:, half:, :3] = (1.0, .62, .22)
uv = body.data.uv_layers.active.data
for p in body.data.polygons:
    ix, iy = slot[body.data.materials[p.material_index].name.split('.')[0]]
    for l in p.loop_indices:
        u, v = uv[l].uv; uv[l].uv = ((u % 1.0 + ix) * .5, (v % 1.0 + iy) * .5)
img = bpy.data.images.new('miner', size, size); img.pixels = sheet.ravel(); img.filepath_raw = os.path.abspath(out_png); img.file_format = 'PNG'; img.save()
mat = bpy.data.materials.new('miner_body'); body.data.materials.clear(); body.data.materials.append(mat)
for p in body.data.polygons:
    p.material_index = 0
glow = bpy.data.materials.new('miner_lamp_glow'); body.data.materials.append(glow)

# ---- thin the mesh in its rest pose (the skin weights are interpolated)
for m in list(body.modifiers):
    body.modifiers.remove(m)
bpy.context.view_layer.objects.active = body; body.select_set(True)
body.data.calc_loop_triangles()
dm = body.modifiers.new('thin', 'DECIMATE'); dm.ratio = TRIS / len(body.data.loop_triangles); dm.use_collapse_triangulate = True
bpy.ops.object.modifier_apply(modifier='thin')

# ---- the pieces that can be off a unit (CREATURE parts=): the triangles each limb's bones carry get their own material,
# on the same sheet, so the engine can leave one out or paint it, and the same cut makes the loose part
PIECES = {'head': ('Head', 'NeckUpper'), 'arm': ('Upperarm_L',), 'leg': ('Thigh_R',)}


def chain(name):
    """The bone and everything hanging from it."""
    out = [name]
    for child in arm.data.bones[name].children_recursive:
        out.append(child.name)
    return out


piece_of = {}
for piece, roots in PIECES.items():
    for root in roots:
        for bone in chain(root):
            piece_of[bone] = piece
group_names = {g.index: g.name for g in body.vertex_groups}


def piece_vertex(v):
    weight = {}
    for g in v.groups:
        key = piece_of.get(group_names[g.group])
        weight[key] = weight.get(key, 0.) + g.weight
    return max(weight, key=weight.get) if weight else None


owners = [piece_vertex(v) for v in body.data.vertices]
index = {}
for piece in PIECES:
    index[piece] = len(body.data.materials)
    body.data.materials.append(bpy.data.materials.new('miner_piece_' + piece))
for p in body.data.polygons:
    votes = [owners[v] for v in p.vertices]
    for piece in PIECES:
        if votes.count(piece) * 2 > len(votes):
            p.material_index = index[piece]
print('MINER pieces', {piece: sum(1 for p in body.data.polygons if p.material_index == i) for piece, i in index.items()})

# ---- the lamp: a small disc on the front of the face, rigid to the head
gi = body.vertex_groups['Head'].index
hv = [v.co.copy() for v in body.data.vertices if any(g.group == gi and g.weight > .5 for g in v.groups)]
lo = Vector(map(min, *hv)); hi = Vector(map(max, *hv)); c = Vector(((lo.x + hi.x) / 2, lo.y - .012, lo.z + (hi.z - lo.z) * .5))
front = [v for v in hv if v.y < lo.y + .05]; c.x = sum(v.x for v in front) / len(front); c.z = sum(v.z for v in front) / len(front)
import bmesh
bm = bmesh.new(); bm.from_mesh(body.data); dl = bm.verts.layers.deform.verify(); ul = bm.loops.layers.uv.active
ring = []
for i in range(8):
    a = i * math.tau / 8; v = bm.verts.new(c + Vector((math.cos(a) * .045, 0, math.sin(a) * .045))); v[dl][gi] = 1.0; ring.append(v)
f = bm.faces.new(ring); f.material_index = 1
f.normal_update()
if f.normal.y > 0:
    f.normal_flip()
for l in f.loops:
    l[ul].uv = (.75, .75)
bm.to_mesh(body.data); bm.free()
body.modifiers.new('Rig', 'ARMATURE').object = arm; body.parent = arm
arm.data.pose_position = 'POSE'
print('MINER mesh', len(body.data.polygons), 'faces, head', [round(x, 2) for x in lo], [round(x, 2) for x in hi])

# ================================================================= posing: chains solved by hand, in rest space
BONES = list(arm.data.bones); REST = {b.name: b.matrix_local.copy() for b in BONES}
VERTS = [(np.array([v.co[:] + (1.,) for v in body.data.vertices]))][0]
W = np.zeros((len(body.data.vertices), len(BONES)), np.float32); gname = {g.index: g.name for g in body.vertex_groups}; bi = {b.name: i for i, b in enumerate(BONES)}
for v in body.data.vertices:
    for g in v.groups:
        if gname[g.group] in bi:
            W[v.index, bi[gname[g.group]]] = g.weight
W /= np.maximum(W.sum(1, keepdims=True), 1e-6)


class Pose:
    """World turns about each bone's own head, applied parent first. x: + tips the top forward (-Y); y: + tips toward +X; z: yaw."""
    def __init__(self):
        self.t = {}; self.move = Vector()
    def turn(self, bone, x=0., y=0., z=0.):
        a = self.t.setdefault(bone, [0., 0., 0.]); a[0] += x; a[1] += y; a[2] += z
    def solve(self):
        out = {}
        for b in BONES:
            up = b.parent.name if b.parent else None
            m = (out[up] @ REST[up].inverted() @ REST[b.name]) if up else Matrix.Translation(self.move) @ REST[b.name]
            if b.name in self.t:
                x, y, z = (math.radians(v) for v in self.t[b.name])
                R = Matrix.Rotation(z, 4, 'Z') @ Matrix.Rotation(x, 4, 'X') @ Matrix.Rotation(y, 4, 'Y'); h = m.to_translation()
                m = Matrix.Translation(h) @ R @ Matrix.Translation(-h) @ m
            out[b.name] = m
        return out


def skin(out):
    v = np.zeros((len(VERTS), 3), np.float64)
    for b in BONES:
        w = W[:, bi[b.name]]
        if w.any():
            k = np.array(out[b.name] @ REST[b.name].inverted()); v += (VERTS @ k.T)[:, :3] * w[:, None]
    return v


clips = {}


def clip(name, frames, fn, grounded=True, make=None):
    act = bpy.data.actions.new(name); act.use_fake_user = True
    ad = arm.animation_data or arm.animation_data_create(); ad.action = act
    for i in range(frames + 1):
        p = make(i / frames) if make else Pose()
        if fn:
            fn(p, i / frames)
        out = p.solve()
        if grounded:
            p.move.z -= float(skin(out)[:, 2].min()); out = p.solve()
        for b in BONES:
            pb = arm.pose.bones[b.name]; pb.rotation_mode = 'QUATERNION'
            local = (out[b.parent.name].inverted() @ out[b.name]) if b.parent else out[b.name]
            rest = (REST[b.parent.name].inverted() @ REST[b.name]) if b.parent else REST[b.name]
            d = rest.inverted() @ local
            pb.location = d.to_translation(); q = d.to_quaternion()
            if i and pb.rotation_quaternion.dot(q) < 0:
                q.negate()
            pb.rotation_quaternion = q; pb.scale = (1, 1, 1)
            pb.keyframe_insert('rotation_quaternion', frame=i + 1)
            if b.parent is None:
                pb.keyframe_insert('location', frame=i + 1)
    clips[name] = (act, 1, frames + 1)


S, TAU = math.sin, math.tau


def ramp(t, a, b):
    w = min(1., max(0., (t - a) / max(1e-6, b - a))); return w * w * (3 - 2 * w)


def jolt(t, at, width=.022):
    """A servo fault: snaps out in a frame or two and rings back."""
    d = t - at
    return 0. if d < 0 or d > width * 9 else math.cos(d / width * 2.2) * math.exp(-d / width / 2.4)


def slump(p, k=1.):
    """Hung off its own spine: arms dead, one shoulder lower, the head fallen to one side."""
    p.turn('Upperarm_L', y=80 * 1); p.turn('Upperarm_R', y=-74)
    p.turn('Forearm_L', x=-12 * k); p.turn('Forearm_R', x=-26 * k)
    p.turn('Spine', x=12 * k, y=-5 * k); p.turn('Chest', x=9 * k, z=6 * k)
    p.turn('NeckLower', x=20 * k); p.turn('Head', x=16 * k, y=15 * k, z=-9 * k)
    p.turn('Thigh_L', x=-9 * k); p.turn('Shin_L', x=15 * k); p.turn('Foot_L', x=-6 * k)
    p.turn('Thigh_R', x=-3 * k, y=-3 * k); p.turn('Shin_R', x=7 * k); p.turn('Foot_R', x=-4 * k)


def idle(p, t):
    slump(p); b = S(TAU * t)
    p.turn('Spine', x=1.5 * b, y=1.2 * S(TAU * t + 1)); p.turn('Upperarm_L', x=2.5 * b); p.turn('Upperarm_R', x=-2 * b)
    a, c, d, e = jolt(t, .24), jolt(t, .31), jolt(t, .62), jolt(t, .66, .014)
    p.turn('Head', z=34 * a - 12 * e, x=-18 * a + 10 * d); p.turn('NeckUpper', y=-20 * c)
    p.turn('Upperarm_R', x=-38 * c, y=16 * c); p.turn('Forearm_R', x=-46 * a - 20 * c); p.turn('Hand_R', x=40 * c)
    p.turn('Chest', z=-13 * d, x=-6 * a); p.turn('Upperarm_L', y=-22 * d, x=-30 * e); p.turn('Forearm_L', x=-50 * d)
    p.turn('Thigh_R', x=-10 * e); p.turn('Shin_R', x=16 * e)


def walk(p, t):
    # A dragging lurch: the left leg throws itself forward and slams down, the right is hauled after it.
    s = S(TAU * t); cL, cR = max(0., math.cos(TAU * t)), max(0., -math.cos(TAU * t))
    p.turn('Hips', x=7, y=5 * S(TAU * t + .4), z=7 * s)
    p.turn('Spine', x=13 + 4 * S(2 * TAU * t), y=-7 * S(TAU * t + .4), z=-9 * s); p.turn('Chest', x=8, z=-5 * s)
    p.turn('NeckLower', x=-8); p.turn('Head', x=-12, y=11 + 4 * S(TAU * t), z=6 * S(TAU * t * 2))
    p.turn('Thigh_L', x=-32 * s - 36); p.turn('Shin_L', x=14 + 40 * cL); p.turn('Foot_L', x=-6 - 10 * cL)
    p.turn('Thigh_R', x=28 * s - 30); p.turn('Shin_R', x=12 + 26 * cR); p.turn('Foot_R', x=14 * cR)
    p.turn('Upperarm_L', y=70, x=-42 + 12 * s); p.turn('Forearm_L', x=-34 + 8 * S(TAU * t + 1))
    p.turn('Upperarm_R', y=-77, x=-8 - 16 * s); p.turn('Forearm_R', x=-14); p.turn('Hand_L', x=26); p.turn('Hand_R', x=14)
    j = jolt(t, .55, .018); p.turn('Head', z=20 * j); p.turn('Forearm_R', x=-30 * j)


def attack(p, t):
    # Rears back with both arms, throws itself on what is in front (lands at .4), and hangs there before it lifts.
    up, down, back = ramp(t, 0, .27), ramp(t, .3, .4), ramp(t, .58, 1)
    r, h = up * (1 - down), down * (1 - back); k = 1 - max(r, h)
    slump(p, k)
    p.turn('Hips', x=-6 * r + 16 * h); p.turn('Spine', x=-16 * r + 24 * h); p.turn('Chest', x=-12 * r + 14 * h, z=12 * r - 12 * h); p.turn('NeckLower', x=-10 * h); p.turn('Head', x=-14 * r - 30 * h)
    p.turn('Upperarm_L', x=-128 * r - 62 * h, y=-8 * r); p.turn('Upperarm_R', x=-146 * r - 74 * h, y=8 * r)
    p.turn('Forearm_L', x=-40 * r - 8 * h); p.turn('Forearm_R', x=-34 * r - 4 * h); p.turn('Hand_L', x=-20 * r + 34 * h); p.turn('Hand_R', x=-20 * r + 34 * h)
    p.turn('Thigh_L', x=-10 * r - 58 * h); p.turn('Shin_L', x=14 * r + 42 * h); p.turn('Thigh_R', x=12 * h); p.turn('Shin_R', x=10 * r + 14 * h)


def pain(p, t):
    k = math.exp(-t * 3.2) * ramp(t, 0, .07); j = jolt(t, .12, .035); slump(p)
    p.turn('Spine', x=-30 * k, z=20 * k); p.turn('Chest', x=-14 * k, z=10 * j); p.turn('Head', x=-34 * k, z=30 * j)
    p.turn('Upperarm_L', x=-40 * k, y=-34 * k); p.turn('Upperarm_R', x=24 * k, y=30 * k); p.turn('Forearm_L', x=-40 * k + 20 * j); p.turn('Forearm_R', x=-30 * k)
    p.turn('Thigh_R', x=18 * k); p.turn('Shin_R', x=10 * k); p.turn('Thigh_L', x=-12 * k); p.turn('Shin_L', x=22 * k)


def death(p, t):
    # The current lets go of it: it locks rigid and shakes, the knees give, it falls on its face and twitches once.
    sh = ramp(t, 0, .05) * (1 - ramp(t, .26, .34)); kneel = ramp(t, .26, .46); fall = ramp(t, .44, .64) ** 1.5
    slump(p, (1 - .8 * sh) * (1 - fall))
    n = S(t * 190) * sh; m = S(t * 151 + 1) * sh; j = jolt(t, .8, .016) + jolt(t, .9, .012) * .6
    p.turn('Spine', x=-18 * sh + 8 * n + 14 * kneel * (1 - fall), z=5 * m); p.turn('Head', x=-30 * sh + 14 * m - 22 * fall, z=12 * n + 26 * fall + 14 * j)
    p.turn('Upperarm_L', y=-24 * sh + 8 * n, x=-92 * fall); p.turn('Upperarm_R', y=20 * sh - 8 * m, x=80 * fall - 10 * j); p.turn('Forearm_L', x=-26 * sh + 10 * m - 14 * j); p.turn('Forearm_R', x=-16 * sh + 10 * n)
    p.turn('Thigh_L', x=-28 * kneel * (1 - fall)); p.turn('Shin_L', x=100 * kneel * (1 - .95 * fall)); p.turn('Thigh_R', x=-8 * kneel * (1 - fall)); p.turn('Shin_R', x=92 * kneel * (1 - .97 * fall))
    p.turn('Root', x=86 * fall); p.move.y += .5 * fall


# Our bones at rest point somewhere else than its do: turn each onto its bone first, then turn both together.
NEXT = {'Hips': 'Spine', 'Spine': 'Chest', 'Chest': 'NeckLower', 'NeckLower': 'Head', 'Head': 'Head_end'}
for i in 'LR':
    NEXT.update({'Shoulder_' + i: 'Upperarm_' + i, 'Upperarm_' + i: 'Forearm_' + i, 'Forearm_' + i: 'Hand_' + i, 'Hand_' + i: 'FingerMiddle_0_' + i, 'Thigh_' + i: 'Shin_' + i, 'Shin_' + i: 'Foot_' + i, 'Foot_' + i: 'Foot_' + i + '_end'})
ONTO = {b: (REST[n].to_translation() - REST[b].to_translation()).normalized().rotation_difference(ALONG[b]) for b, n in NEXT.items()}
for b in ('Hips', 'Head', 'Foot_L', 'Foot_R'):
    ONTO[b] = Matrix.Identity(3).to_quaternion()              # these two agree on which way a face is; do not "correct" it


def servo(name, t, step, loop=True):
    """The captured clip at t with one pose in `step` kept. The joints go to each kept pose quickly, a hair too far, and wait there."""
    frames = CAPTURED[name]; n = len(frames) - 1; keys = max(2, round(n / step)); u = t * keys; k = int(math.floor(u)); f = u - k
    at = lambda i: frames[round((i % keys if loop else min(i, keys)) * n / keys)]
    g = min(1., f / .62); g = g * g * (3 - 2 * g); g += .07 * S(math.pi * min(1., max(0., (f - .5) / .5)))
    def between(a, b):
        if g <= 1:
            return a.slerp(b, max(0., g))
        return Matrix.Identity(3).to_quaternion().slerp(b @ a.inverted(), g - 1) @ b
    return {b: between(at(k)[b], at(k + 1)[b]) for b in DRIVES}


class Driven(Pose):
    def __init__(self, turns):
        super().__init__(); self.turns = turns
    def solve(self):
        out = {}
        for b in BONES:
            up = b.parent.name if b.parent else None
            m = (out[up] @ REST[up].inverted() @ REST[b.name]) if up else Matrix.Translation(self.move) @ REST[b.name]
            if b.name in self.turns:
                m = Matrix.Translation(m.to_translation()) @ (self.turns[b.name] @ ONTO[b.name] @ REST[b.name].to_quaternion()).to_matrix().to_4x4()
            if b.name in self.t:
                x, y, z = (math.radians(v) for v in self.t[b.name]); h = m.to_translation()
                m = Matrix.Translation(h) @ (Matrix.Rotation(z, 4, 'Z') @ Matrix.Rotation(x, 4, 'X') @ Matrix.Rotation(y, 4, 'Y')) @ Matrix.Translation(-h) @ m
            out[b.name] = m
        return out


def tipped(turns, by):
    """Its arms are shorter than the creature's and its shins longer: tip the lot forward till the hands are the ones on the floor."""
    over = lambda a: Matrix.Rotation(math.radians(a), 3, 'X').to_quaternion()
    return {b: over(by * .25 if b == 'Head' else by * 1.9 if b[:4] in ('Shin', 'Foot') else by) @ q for b, q in turns.items()}


def crawl(t):
    p = Driven(tipped(servo('crawl', t, STEP), TIP)); j = jolt(t, .52, .016); p.turn('Head', z=24 * j, y=-28 * j); return p


def grab(t):
    p = Driven(tipped(servo('crawl_bite', t, STEP, False), TIP * (1 - .5 * ramp(t, .05, .25) * (1 - ramp(t, .3, .4))))); return p


STEP, TIP = 4, 21
clip('Miner_Idle', 96, idle); clip('Miner_Walk', 38, walk); clip('Miner_Attack', 32, attack); clip('Miner_Pain', 18, pain); clip('Miner_Death', 56, death)
clip('Miner_Crawl', 40, None, make=crawl); clip('Miner_CrawlGrab', 30, None, make=grab)

for name, make in (('crawl', crawl), ('grab', grab)):
    tops = [skin(make(i / 20).solve()) for i in range(21)]
    print('MINER', name, 'tall %.2f' % max(float(v[:, 2].max() - v[:, 2].min()) for v in tops), 'wide %.2f' % max(float(v[:, 0].max() - v[:, 0].min()) for v in tops),
          'ahead %.2f' % max(float(-v[:, 1].min()) for v in tops), 'behind %.2f' % max(float(v[:, 1].max()) for v in tops))

# How far a planted foot slides back in a walk cycle: the game's gaitPerMetre is 2 pi over it.
toes = []
for i in range(39):
    p = Pose(); walk(p, i / 38); o = p.solve(); toes.append([(o['Foot_' + s].to_translation().y, o['Foot_' + s].to_translation().z) for s in 'LR'])
slide = sum(max(0., b[k][0] - a[k][0]) for a, b in zip(toes, toes[1:]) for k in (0, 1) if a[k][1] <= a[1 - k][1])
print('MINER walk cycle covers %.2f m' % slide)

if extra:     # a contact sheet: each clip at eight phases, from the side and the front
    sc.render.engine = 'BLENDER_WORKBENCH'; sc.render.resolution_x, sc.render.resolution_y = 260, 260; sc.world = bpy.data.worlds.new('w'); sc.display.shading.light = 'STUDIO'; sc.view_settings.exposure = 1.5
    rows = []
    cams = []
    for loc in ((9, -2.5, 1.1), (3, -9, 1.1)):
        cam = bpy.data.objects.new('c', bpy.data.cameras.new('c')); sc.collection.objects.link(cam); cam.data.type = 'ORTHO'; cam.data.ortho_scale = 3.1; cam.location = loc
        cam.rotation_euler = (Vector((0, -.3, 1)) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler(); cams.append(cam)
    tmp = os.path.abspath(extra[0]) + '_t.png'
    for name, (act, a, b) in clips.items():
        arm.animation_data.action = act
        if act.slots:
            arm.animation_data.action_slot = act.slots[0]
        row = []
        for k in range(8):
            sc.frame_set(round(a + (b - a) * k / 7)); sc.camera = cams[0 if name not in ('Miner_Idle',) else 1]; sc.render.filepath = tmp; bpy.ops.render.render(write_still=True)
            im = bpy.data.images.load(tmp); row.append(np.array(im.pixels[:], np.float32).reshape(260, 260, 4)); bpy.data.images.remove(im)
        rows.append(np.concatenate(row, 1))
    s = np.concatenate(rows[::-1], 0); s[..., 3] = 1; im = bpy.data.images.new('s', s.shape[1], s.shape[0]); im.pixels = s.ravel(); im.filepath_raw = os.path.abspath(extra[0]); im.file_format = 'PNG'; im.save()
    for cam in cams:
        bpy.data.objects.remove(cam)

ad = arm.animation_data; ad.action = None
# Idle goes on last, on top of the pile: whatever is up there is the pose we get saved in, and the engine sizes a body by how tall
# it was saved. Saved in the crawl, every mining robot in the building came out 3.2 m.
for name, (act, first, last) in reversed(clips.items()):
    tr = ad.nla_tracks.new(); tr.name = name; st = tr.strips.new(name, first, act)
    if hasattr(st, 'action_slot') and act.slots:
        st.action_slot = act.slots[0]
    st.action_frame_start, st.action_frame_end = first, last
for pb in arm.pose.bones:
    pb.location, pb.rotation_quaternion, pb.scale = (0, 0, 0), (1, 0, 0, 0), (1, 1, 1)
sc.frame_set(1)
os.makedirs(os.path.dirname(os.path.abspath(out_fbx)), exist_ok=True)
bpy.ops.export_scene.fbx(filepath=os.path.abspath(out_fbx), use_selection=False, object_types={'ARMATURE', 'MESH'}, add_leaf_bones=False,
                         bake_anim=True, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=True, bake_anim_force_startend_keying=True, path_mode='STRIP', embed_textures=False)
print('MINER exported', out_fbx)
