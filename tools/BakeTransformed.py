"""Get a body ready to be one of the Transformed (CREATURE kind 7, body=distilled|hollowed|receiver).

  blender -b --python tools/BakeTransformed.py -- SOURCE.fbx BASECOLOR.png OUT.fbx OUT.png MATERIAL
  RawMetalCreatureBake --skeletal-takes OUT.fbx OUT-animation.bin <the six takes of docs/Design/descent-assets.md>

The packs (O:/retro official/the distilled|hollowed|receiver - pixel) are a metre tall and unanimated. This stands them
at a man's height, renames a rig that is not Mixamo's into one that is, and shrinks a 2048 sheet the game would only
ever show you in the dark.
"""
import bpy, sys, os
from mathutils import Matrix

src, sheet, out_fbx, out_png, material = sys.argv[sys.argv.index('--') + 1:][:5]
HEIGHT, SHEET = 1.8, 512
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=os.path.abspath(src), use_anim=False)
sc = bpy.context.scene
arm = next(o for o in sc.objects if o.type == 'ARMATURE'); body = next(o for o in sc.objects if o.type == 'MESH')
for o in list(sc.objects):
    if o not in (arm, body):
        bpy.data.objects.remove(o)
for a in list(bpy.data.actions):
    bpy.data.actions.remove(a)
for b in arm.pose.bones:
    b.matrix_basis = Matrix()

# ---- names: the Hollowed came on a rig of its own ("Dangling_physics_rig"), one spine bone short of Mixamo's
NAMES = {'Hips': 'Hips', 'Spine': 'Spine', 'Chest': 'Spine2', 'Neck': 'Neck', 'Head': 'Head'}
for s, side in (('L', 'Left'), ('R', 'Right')):
    for ours, theirs in (('Shoulder', 'Shoulder'), ('UpperArm', 'Arm'), ('Forearm', 'ForeArm'), ('Hand', 'Hand'),
                         ('Thigh', 'UpLeg'), ('Shin', 'Leg'), ('Foot', 'Foot'), ('Toe', 'ToeBase')):
        NAMES[ours + '.' + s] = side + theirs
if 'mixamorig:Hips' not in arm.data.bones:
    for old, new in NAMES.items():
        arm.data.bones[old].name = 'mixamorig:' + new   # takes the vertex group with it
    bpy.context.view_layer.objects.active = arm; arm.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    eb = arm.data.edit_bones; low, high = eb['mixamorig:Spine'], eb['mixamorig:Spine2']
    mid = eb.new('mixamorig:Spine1'); tail = low.tail.copy(); low.tail = (low.head + tail) / 2
    mid.head, mid.tail, mid.parent, mid.roll = low.tail, tail, low, low.roll
    high.use_connect = False; high.parent = mid
    bpy.ops.object.mode_set(mode='OBJECT')

# ---- a man's height, feet on the floor
low = min((body.matrix_world @ v.co).z for v in body.data.vertices); high = max((body.matrix_world @ v.co).z for v in body.data.vertices)
k = HEIGHT / (high - low)
root = arm
root.matrix_world = Matrix.Translation((0, 0, -low * k)) @ Matrix.Scale(k, 4) @ root.matrix_world
bpy.context.view_layer.update()
bpy.ops.object.select_all(action='DESELECT')
for o in (arm, body):
    o.select_set(True)
bpy.context.view_layer.objects.active = arm
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

image = bpy.data.images.load(os.path.abspath(sheet)); image.scale(SHEET, SHEET)
image.filepath_raw = os.path.abspath(out_png); image.file_format = 'PNG'; image.save()
mat = bpy.data.materials.new(material); body.data.materials.clear(); body.data.materials.append(mat)
for p in body.data.polygons:
    p.material_index = 0

bpy.ops.export_scene.fbx(filepath=os.path.abspath(out_fbx), use_selection=False, object_types={'ARMATURE', 'MESH'},
                         add_leaf_bones=False, bake_anim=False, path_mode='COPY', embed_textures=False)
print('TRANSFORMED', material, 'scale', round(k, 3), 'bones', len(arm.data.bones), 'tris', sum(len(p.vertices) - 2 for p in body.data.polygons))
