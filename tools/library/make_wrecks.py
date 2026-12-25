"""Wrecked robots, broken the way robots break: cut at the joints, some joints snapped, dropped on a floor.

  blender -b --python tools/library/make_wrecks.py -- OUT_DIR [NAME ...]

The first robot graveyard was five clean models standing upright in each other. Nobody threw those away.
Here a skeleton says where the joints are, Blender's rigid bodies say how the thing lands, and a few bent
plates and torn cables say it did not go quietly. Same seed, same wreck.

Sources are purchased packs (O:/retro official); output goes to src/assets/library (never committed).
"""
import bpy, json, math, os, random, shutil, sys
from mathutils import Matrix, Vector, noise

ARGS = sys.argv[sys.argv.index('--') + 1:]
OUT = ARGS[0]
PACK = 'O:/retro official/'
LIB = 'N:/rawmetal/src/assets/library/'
XRK_TEX = {'MainBody': 'mainbody', 'Head': 'head', 'Hands': 'hands'}

JOINTS = [  # child, parent, bone whose head is the joint
    ('belly', 'chest', 'Chest'), ('head', 'chest', 'Head'),
    ('armL', 'chest', 'Upperarm_L'), ('foreL', 'armL', 'Forearm_L'),
    ('armR', 'chest', 'Upperarm_R'), ('foreR', 'armR', 'Forearm_R'),
    ('thighL', 'belly', 'Thigh_L'), ('shinL', 'thighL', 'Shin_L'),
    ('thighR', 'belly', 'Thigh_R'), ('shinR', 'thighR', 'Shin_R')]


def part_of(bone):
    side = bone[-1]
    if bone.startswith('Upperarm') or bone.startswith('Shoulder'):
        return 'arm' + side if bone.startswith('Upperarm') else 'chest'
    if bone.startswith('Thigh'):
        return 'thigh' + side
    if bone.startswith('Shin') or bone.startswith('Foot'):
        return 'shin' + side
    if bone in ('Hips', 'Spine', 'Root'):
        return 'belly'
    if bone in ('Chest', 'NeckLower'):
        return 'chest'
    if bone.startswith('Head') or bone.startswith('Neck'):
        return 'head'
    if bone.endswith('_L') or bone.endswith('_R') or '_L' in bone or '_R' in bone:
        return 'fore' + ('L' if '_L' in bone else 'R')
    return 'chest'


def material(name, image):
    m = bpy.data.materials.get(name)
    if m:
        return m
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    t = m.node_tree.nodes.new('ShaderNodeTexImage')
    t.image = bpy.data.images.load(image)
    m.node_tree.links.new(t.outputs[0], m.node_tree.nodes['Principled BSDF'].inputs[0])
    m['file'] = image
    return m


def activate(o):
    bpy.ops.object.select_all(action='DESELECT')
    o.select_set(True)
    bpy.context.view_layer.objects.active = o


def pieces(rng, pose, keep=None, dents=1.0, ratio=.30):
    """One robot, posed, cut into loose parts. Returns {part: object} and {bone: joint position}."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=PACK + 'mining robot-drone/source/XRKReduxShowcase.fbx')
    new = [o for o in bpy.data.objects if o not in before]
    mesh = next(o for o in new if o.type == 'MESH')
    arm = next(o for o in new if o.type == 'ARMATURE')
    if arm.animation_data:
        arm.animation_data.action = None
    for p in arm.pose.bones:
        p.matrix_basis = Matrix()
    bpy.context.view_layer.update()
    for bone, (axis, degrees) in pose.items():
        p = arm.pose.bones[bone]
        head = (arm.matrix_world @ p.matrix).translation
        turn = Matrix.Translation(head) @ Matrix.Rotation(math.radians(degrees), 4, axis) @ Matrix.Translation(-head)
        p.matrix = arm.matrix_world.inverted() @ turn @ arm.matrix_world @ p.matrix
        bpy.context.view_layer.update()
    at = {b: (arm.matrix_world @ arm.pose.bones[b].matrix).translation.copy() for b in {j[2] for j in JOINTS}}
    groups = {g.index: g.name for g in mesh.vertex_groups}
    owner = [part_of(groups[max(v.groups, key=lambda g: g.weight).group]) if v.groups else 'chest' for v in mesh.data.vertices]
    ev = mesh.evaluated_get(bpy.context.evaluated_depsgraph_get())
    baked = bpy.data.meshes.new_from_object(ev)
    baked.transform(mesh.matrix_world)
    out = {}
    for part in sorted(set(owner)):
        if keep and part not in keep:
            continue
        o = bpy.data.objects.new(part, baked.copy())
        bpy.context.scene.collection.objects.link(o)
        import bmesh
        b = bmesh.new()
        b.from_mesh(o.data)
        b.verts.ensure_lookup_table()
        votes = [f for f in b.faces if sorted(owner[v.index] for v in f.verts)[len(f.verts) // 2] != part]
        bmesh.ops.delete(b, geom=votes, context='FACES')
        bmesh.ops.delete(b, geom=[v for v in b.verts if not v.link_faces], context='VERTS')
        b.to_mesh(o.data)
        b.free()
        if len(o.data.polygons) < 4:
            bpy.data.objects.remove(o)
            continue
        for i, m in enumerate(o.data.materials):
            stem = XRK_TEX[m.name.split('.')[0]]
            o.data.materials[i] = material('xrk_' + stem, LIB + 'xrk_hung_' + stem + '.png')
        d = o.modifiers.new('d', 'DECIMATE')
        d.ratio = ratio
        activate(o)
        bpy.ops.object.modifier_apply(modifier='d')
        dent(o, rng, dents)
        out[part] = o
    for o in new:
        bpy.data.objects.remove(o)
    return out, at


def dent(o, rng, amount):
    """Push in a few plates and let the rest buckle a little."""
    if amount <= 0:
        return
    vs = o.data.vertices
    c = sum((v.co for v in vs), Vector()) / len(vs)
    size = max(o.dimensions)
    for _ in range(3):
        hit = vs[rng.randrange(len(vs))].co.copy()
        inward = (c - hit).normalized()
        reach = size * rng.uniform(.18, .32)
        for v in vs:
            d = (v.co - hit).length
            if d < reach:
                v.co += inward * amount * size * .10 * (1 - d / reach) ** 1.5
    off = Vector((rng.random() * 9, rng.random() * 9, rng.random() * 9))
    for v in vs:
        v.co += noise.noise_vector(v.co * 5 + off) * .014 * amount


def cables(o, joint, away, rng, n=5):
    """What is left hanging out of a torn joint. They hang off the part, so they fall with it."""
    m = bpy.data.materials.get('wreck_wire') or material('wreck_wire', wire_png())
    made = []
    for _ in range(n):
        c = bpy.data.curves.new('wire', 'CURVE')
        c.dimensions = '3D'
        c.bevel_depth = rng.uniform(.006, .011)
        c.bevel_resolution = 0
        c.resolution_u = 2
        s = c.splines.new('POLY')
        p = joint + Vector([rng.uniform(-.035, .035) for _ in range(3)])
        way = (away + Vector([rng.uniform(-.7, .7) for _ in range(3)])).normalized()
        pts = [p - way * .05]
        for k in range(5):
            pts.append(pts[-1] + way * rng.uniform(.03, .055))
            way = (way + Vector([rng.uniform(-.5, .5) for _ in range(3)])).normalized()
        s.points.add(len(pts) - 1)
        for a, q in zip(s.points, pts):
            a.co = (*q, 1)
        w = bpy.data.objects.new('wire', c)
        bpy.context.scene.collection.objects.link(w)
        activate(w)
        bpy.ops.object.convert(target='MESH')
        w = bpy.context.view_layer.objects.active
        if not w.data.uv_layers:
            w.data.uv_layers.new()
        w.data.materials.clear()
        w.data.materials.append(m)
        made.append(w)
    bpy.ops.object.select_all(action='DESELECT')
    for w in made:
        w.select_set(True)
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.join()


def wire_png():
    path = os.path.join(OUT, 'wreck_wire.png')
    if not os.path.exists(path):
        i = bpy.data.images.new('w', 8, 8)
        i.pixels = [v for k in range(64) for v in ((.09, .085, .08, 1) if k % 8 not in (3, 4) else (.17, .15, .13, 1))]
        i.filepath_raw = path
        i.file_format = 'PNG'
        i.save()
    return path


def scrapped(name, seed, spans, length, turn, lift, tear=()):
    """One of the machines in the Scrapped Robots pack (they stand in one file, told apart by where they stand)."""
    fresh()
    rng = random.Random(seed)
    bpy.ops.wm.obj_import(filepath=PACK + 'Scrapped Robots/model_0.obj')
    o = bpy.context.view_layer.objects.active
    activate(o)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.mesh.separate(type='LOOSE')
    bpy.ops.object.mode_set(mode='OBJECT')
    mine, legs = [], [[] for _ in tear]
    for b in list(bpy.context.selected_objects):
        lo = [min(v.co[i] for v in b.data.vertices) for i in range(3)]
        hi = [max(v.co[i] for v in b.data.vertices) for i in range(3)]
        inside = all(spans[i][0] <= (lo[i] + hi[i]) / 2 <= spans[i][1] for i in range(2))
        flat_disc = hi[2] - lo[2] < .5 and lo[2] < .5  # the shadow cards under it
        if not inside or flat_disc:
            bpy.data.objects.remove(b)
            continue
        for k, (x0, x1, y0, y1, z) in enumerate(tear):
            c = [(lo[i] + hi[i]) / 2 for i in range(3)]
            if x0 <= c[0] <= x1 and y0 <= c[1] <= y1 and c[2] < z:
                legs[k].append(b)
                break
        else:
            mine.append(b)
    made = []
    for group in [mine] + legs:
        if not group:
            continue
        bpy.ops.object.select_all(action='DESELECT')
        for b in group:
            b.select_set(True)
        bpy.context.view_layer.objects.active = group[0]
        if len(group) > 1:
            bpy.ops.object.join()
        made.append(bpy.context.view_layer.objects.active)
    vs = [v.co for b in made for v in b.data.vertices]
    size = [max(v[i] for v in vs) - min(v[i] for v in vs) for i in range(3)]
    mid = Vector([(max(v[i] for v in vs) + min(v[i] for v in vs)) / 2 for i in range(3)])
    k = length / max(size)
    m = Matrix.Translation((0, 0, lift)) @ turn @ Matrix.Scale(k, 4) @ Matrix.Translation(-mid)
    for n, b in enumerate(made):
        b.data.transform(m)
        b.data.materials.clear()
        b.data.materials.append(material('wreck_scrap', scrap_png()))
        dent(b, rng, .35)
        if n:
            cables(b, max((v.co for v in b.data.vertices), key=lambda c: c.z).copy(), Vector((0, 0, 1)), rng, 3)
            b.location += Vector((rng.uniform(.5, .8) * (1 if n % 2 else -1), rng.uniform(-.7, -.5), 0))
        body(b, 60 if not n else 8)
    save(name)


def scrap_png():
    path = os.path.join(OUT, 'wreck_scrap.png')
    if not os.path.exists(path):
        i = bpy.data.images.load(PACK + 'Scrapped Robots/robots_low_Material _28_BaseColor.png')
        i.scale(256, 256)
        px = list(i.pixels)  # it was painted for a brighter room than ours
        i.pixels = [min(1, v ** .72 * 1.12) if n % 4 != 3 else 1 for n, v in enumerate(px)]
        i.filepath_raw = path
        i.file_format = 'PNG'
        i.save()
    return path


def body(o, mass, passive=False, shape='CONVEX_HULL'):
    activate(o)
    bpy.ops.object.origin_set(type='ORIGIN_GEOMETRY', center='BOUNDS')
    bpy.ops.rigidbody.object_add(type='PASSIVE' if passive else 'ACTIVE')
    r = o.rigid_body
    r.collision_shape = shape
    r.mass = mass
    r.friction = .8
    r.restitution = .02
    r.linear_damping = .12
    r.angular_damping = .45
    r.use_margin = True
    r.collision_margin = .002


def slab(at, size):
    bpy.ops.mesh.primitive_cube_add(size=1, location=at)
    s = bpy.context.view_layer.objects.active
    s.scale = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    body(s, 1, True, 'BOX')
    s['prop'] = 1
    return s


def tie(a, b, at, limit):
    e = bpy.data.objects.new('joint', None)
    e.location = at
    bpy.context.scene.collection.objects.link(e)
    activate(e)
    bpy.ops.rigidbody.constraint_add(type='GENERIC')
    c = e.rigid_body_constraint
    c.object1, c.object2, c.disable_collisions = a, b, True
    for ax in 'xyz':
        setattr(c, f'use_limit_lin_{ax}', True)
        setattr(c, f'limit_lin_{ax}_lower', 0)
        setattr(c, f'limit_lin_{ax}_upper', 0)
        setattr(c, f'use_limit_ang_{ax}', True)
        setattr(c, f'limit_ang_{ax}_lower', -math.radians(limit))
        setattr(c, f'limit_ang_{ax}_upper', math.radians(limit))
    return e


def robot(rng, pose, turn, lift, snapped=(), missing=(), where=(0, 0), dents=1.0, ratio=.30, limits=None):
    """A whole robot let go: `snapped` joints are torn (the part lies wherever it lands), `missing` parts are gone."""
    parts, at = pieces(rng, pose, dents=dents, ratio=ratio)
    m = Matrix.Translation((where[0], where[1], lift)) @ turn
    for o in parts.values():
        o.data.transform(m)
    at = {k: m @ v for k, v in at.items()}
    for child, parent, bone in JOINTS:
        if child in snapped or child in missing:
            if parent in parts and parent not in missing:
                cables(parts[parent], at[bone], (at[bone] - centre(parts[parent])).normalized(), rng)
            if child in parts and child not in missing:
                cables(parts[child], at[bone], (at[bone] - centre(parts[child])).normalized(), rng, 3)
    for name in missing:
        if name in parts:
            bpy.data.objects.remove(parts.pop(name))
    mass = dict(chest=30, belly=18, head=8)
    for name, o in parts.items():
        body(o, mass.get(name, 6))
    for child, parent, bone in JOINTS:
        if child in snapped or child not in parts or parent not in parts:
            continue
        tie(parts[parent], parts[child], at[bone], (limits or {}).get(child, 62 if child[:4] in ('fore', 'shin') else 48))
    for name in snapped:  # it came off with some force
        if name in parts:
            parts[name].location += Vector((rng.uniform(-.35, .35), rng.uniform(-.35, .35), rng.uniform(.05, .3)))
    return list(parts.values())


def centre(o):
    return sum((v.co for v in o.data.vertices), Vector()) / len(o.data.vertices)


def settle(frames=260):
    s = bpy.context.scene
    s.rigidbody_world.substeps_per_frame = 20
    s.rigidbody_world.solver_iterations = 40
    s.rigidbody_world.point_cache.frame_end = frames + 10
    s.frame_end = frames + 10
    for f in range(1, frames + 1):
        s.frame_set(f)
    dg = bpy.context.evaluated_depsgraph_get()
    return {o: o.evaluated_get(dg).matrix_world.copy() for o in s.objects if o.type == 'MESH' and not o.get('prop')}


def rest(frames=150):
    """Let what is falling land, then make it part of the floor for the next one. All at once, they blew each other up."""
    where = settle(frames)
    bpy.context.scene.frame_set(1)
    for o in [o for o in bpy.context.scene.objects if o.type == 'EMPTY']:
        bpy.data.objects.remove(o)
    for o, m in where.items():
        if o.rigid_body.type == 'ACTIVE':
            o.matrix_world = m
            o.rigid_body.type = 'PASSIVE'
            o.rigid_body.collision_shape = 'MESH'


def save(name, crush=None):
    """Everything that is not floor or wall becomes one model standing on 0, middle at 0."""
    where = settle()
    bodies = list(where)
    for o in bodies:
        activate(o)
        bpy.ops.rigidbody.object_remove()
        o.parent = None
        o.matrix_world = where[o]
    bpy.ops.object.select_all(action='DESELECT')
    for o in bodies:
        o.select_set(True)
    bpy.context.view_layer.objects.active = bodies[0]
    bpy.ops.object.join()
    o = bpy.context.view_layer.objects.active
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    if crush:
        crush(o)
    vs = o.data.vertices
    lo = [min(v.co[i] for v in vs) for i in range(3)]
    hi = [max(v.co[i] for v in vs) for i in range(3)]
    o.data.transform(Matrix.Translation((-(lo[0] + hi[0]) / 2, -(lo[1] + hi[1]) / 2, -lo[2])))
    o.name = o.data.name = name
    materials = {}
    for slot in o.material_slots:
        base = slot.material.name.split('.')[0]
        file = f'{name}_{base.replace("xrk_", "").replace("wreck_", "")}.png'
        source = bpy.data.materials[base]['file']
        if os.path.abspath(source) != os.path.abspath(os.path.join(OUT, file)):
            shutil.copyfile(source, os.path.join(OUT, file))
        materials[file[:-4]] = file
        slot.material = bpy.data.materials.get(file[:-4]) or named(slot.material, file[:-4])
    for p in o.data.polygons:
        p.use_smooth = False
    activate(o)
    path = os.path.join(OUT, name + '.obj')
    bpy.ops.wm.obj_export(filepath=path, export_selected_objects=True, forward_axis='NEGATIVE_Z', up_axis='Y',
                          export_materials=True, export_normals=True, export_uv=True, apply_modifiers=True)
    if os.path.exists(path[:-4] + '.mtl'):
        os.remove(path[:-4] + '.mtl')
    tris = sum(len(p.vertices) - 2 for p in o.data.polygons)
    size = [round(hi[i] - lo[i], 3) for i in range(3)]
    with open(os.path.join(OUT, name + '.json'), 'w') as f:
        json.dump(dict(name=name, source='tools/library/make_wrecks.py', width=size[0], depth=size[1], height=size[2],
                       triangles=tris, materials=materials), f, indent=1)
    print('WRECK', name, size, tris)
    picture(o, name, size)


def named(m, name):
    n = m.copy()
    n.name = name
    return n


def picture(o, name, size):
    s = bpy.context.scene
    w = bpy.data.worlds.new('w')
    s.world = w
    w.use_nodes = True
    w.node_tree.nodes['Background'].inputs[0].default_value = (.5, .5, .55, 1)
    w.node_tree.nodes['Background'].inputs[1].default_value = 1.6
    sun = bpy.data.objects.new('s', bpy.data.lights.new('s', 'SUN'))
    sun.data.energy = 4
    sun.rotation_euler = (.7, .3, .5)
    s.collection.objects.link(sun)
    cam = bpy.data.objects.new('c', bpy.data.cameras.new('c'))
    s.collection.objects.link(cam)
    s.camera = cam
    cam.data.type = 'ORTHO'
    cam.data.ortho_scale = max(size) * 1.45
    s.render.engine = 'BLENDER_EEVEE'
    s.render.resolution_x, s.render.resolution_y = 480, 360
    for p in s.objects:
        p.hide_render = p.hide_render or (bool(p.get('prop')) and p.location.z > 0)
    for i, yaw in enumerate((-60, 40, 160)):
        a = math.radians(yaw)
        d = Vector((math.cos(a), math.sin(a), .55)).normalized()
        cam.location = Vector((0, 0, size[2] / 2)) + d * 12
        cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler()
        s.render.filepath = os.path.join(OUT, f'{name}-look{i}')
        bpy.ops.render.render(write_still=True)


def fresh():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.rigidbody.world_add()
    slab((0, 0, -.5), (20, 20, 1))


R = Matrix.Rotation
rad = math.radians
SIT = {'Thigh_L': ('X', 82), 'Thigh_R': ('X', 74), 'Shin_L': ('X', -16), 'Shin_R': ('X', -40),
       'Upperarm_L': ('Y', 72), 'Upperarm_R': ('Y', -66)}
LIMP = {'Upperarm_L': ('Y', 55), 'Upperarm_R': ('Y', -20), 'Forearm_L': ('Z', 30), 'Shin_R': ('X', -45)}


def slump():
    rng = random.Random(4)
    slab((0, .50, 1.5), (6, .5, 3))
    robot(rng, SIT, R(rad(-7), 4, 'X'), -.70, missing=('foreR',), limits={'belly': 14, 'head': 60, 'thighL': 16, 'thighR': 20, 'shinL': 14, 'shinR': 20})
    for o in bpy.context.scene.objects:
        if o.rigid_body and not o.get('prop'):
            o.rigid_body.angular_damping, o.rigid_body.friction = .95, 2
    save('wreck_slump')


def prone():
    robot(random.Random(11), LIMP, R(rad(78), 4, 'X'), .75, snapped=('shinL',), missing=('shinR',))
    save('wreck_prone')


def side():
    robot(random.Random(23), {**LIMP, 'Thigh_L': ('X', 60), 'Thigh_R': ('X', 25)}, R(rad(80), 4, 'Y'), .8, snapped=('head',), missing=('foreL',))
    save('wreck_side')


def torso():
    robot(random.Random(31), LIMP, R(rad(-70), 4, 'X') @ R(rad(20), 4, 'Z'), .7, missing=('belly', 'thighL', 'thighR', 'shinL', 'shinR', 'armL', 'foreL'))
    save('wreck_torso')


def top():
    zs = [(o.matrix_world @ Vector(c)).z for o in bpy.context.scene.objects if o.type == 'MESH' and not o.get('prop') for c in o.bound_box]
    return max(zs, default=0)


def tip(rng, spread, falling, before):
    """Hold what was just made over the pile, clear of it and of the walls, and let go."""
    bpy.context.view_layer.update()
    new = [o for o in bpy.context.scene.objects if o not in before]
    pts = [o.matrix_world @ Vector(c) for o in new if o.type == 'MESH' for c in o.bound_box]
    lo = Vector([min(q[i] for q in pts) for i in range(3)])
    hi = Vector([max(q[i] for q in pts) for i in range(3)])
    room = [max(0, spread[i] - (hi[i] - lo[i]) / 2) for i in range(2)]
    move = Vector((rng.uniform(-room[0], room[0]) - (lo.x + hi.x) / 2, rng.uniform(-room[1], room[1]) - (lo.y + hi.y) / 2, falling + .04 - lo.z))
    for o in new:
        o.location += move
    rest(110)


def limb(rng, pair, spread, ratio=.24):
    """An arm or a leg on its own, bent wherever the joint left it."""
    before = set(bpy.context.scene.objects)
    high = top()
    parts, at = pieces(rng, LIMP, keep=pair, ratio=ratio)
    m = R(rng.uniform(0, 6.28), 4, 'Z') @ R(rng.uniform(.9, 2.2), 4, 'X') @ R(rng.uniform(-.6, .6), 4, 'Y')
    for o in parts.values():
        o.data.transform(m)
    bones = {j[0]: j[2] for j in JOINTS}
    root = parts[pair[0]]
    joint = m @ at[bones[pair[0]]]
    cables(root, joint, (joint - centre(root)).normalized(), rng, 4)
    for o in parts.values():
        body(o, 6)
    if len(pair) > 1:
        tie(root, parts[pair[1]], m @ at[bones[pair[1]]], 70)
    tip(rng, spread, high, before)


def limbs():
    rng = random.Random(47)
    for pair in (('armL', 'foreL'), ('thighR', 'shinR'), ('armR', 'foreR'), ('thighL', 'shinL'), ('foreL',), ('head',), ('armR', 'foreR')):
        limb(rng, pair, (.75, .55))
    save('wreck_limbs')


def flat():
    """What the crusher gives back."""
    rng = random.Random(59)
    robot(rng, LIMP, R(rad(84), 4, 'X'), .6, dents=1.4)

    def press(o):
        for v in o.data.vertices:
            n = noise.noise_vector(v.co * 3.1)
            v.co.z = v.co.z * .34 + max(0, n.z) * .06
            v.co.x += n.x * .07
            v.co.y += n.y * .07
    save('wreck_flat', press)


def heap():
    """The pile behind the crusher: robots and what fell off them, tipped in on top of each other."""
    rng = random.Random(71)
    for sx, sy, w, d in ((0, 1.6, 5, .2), (-2.1, 0, .2, 4), (2.1, 0, .2, 4)):  # the bay it was tipped into
        slab((sx, sy, 2.5), (w, d, 5))
    tear = ['armL', 'armR', 'foreL', 'foreR', 'thighL', 'thighR', 'shinL', 'shinR', 'head']
    loose = [('armL', 'foreL'), ('shinR',), ('head',), ('thighL', 'shinL')]
    for k in range(6):
        before = set(bpy.context.scene.objects)
        high = top()
        robot(rng, LIMP if k % 2 else SIT, R(rng.uniform(0, 6.28), 4, 'Z') @ R(rng.uniform(1.1, 2.0), 4, 'X'), 0, missing=chain(rng.sample(tear, 2)), ratio=.13, dents=1.2)
        tip(rng, (1.9, 1.4), high, before)
        if k < len(loose):
            limb(rng, loose[k], (1.7, 1.2), .13)
    save('wreck_heap')


def chain(gone):
    """An arm that is gone took its hand with it."""
    return tuple(gone) + tuple(c for c, p, _ in JOINTS if p in gone)


def dog():
    scrapped('wreck_dog', 5, ((-45, 52), (-20, 60)), 2.3, R(rad(100), 4, 'X'), .8, tear=((-30, -8, 22, 40, 34),))


def small():
    # The third machine in the pack, the one in a skirt, stays home: it looks like something off the television.
    scrapped('wreck_small', 6, ((46, 95), (-60, 20)), 1.25, R(rad(82), 4, 'X') @ R(rad(35), 4, 'Z'), .6)


ALL = dict(dog=dog, small=small, slump=slump, prone=prone, side=side, torso=torso, limbs=limbs, flat=flat, heap=heap)
if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    for name in ARGS[1:] or ALL:
        fresh()
        ALL[name]()
