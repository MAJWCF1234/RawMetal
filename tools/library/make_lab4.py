"""LAB 4, as Claire finds her: two purchased models, taken out of their T-poses.

  blender -b --python tools/library/make_lab4.py -- changed OUT.blend     "3d model", on her own two legs
  blender -b --python tools/library/make_lab4.py -- boss    OUT.blend     "horror 3d model - pixel", rooted to the floor

Arms straight out reads as a crucifix or a scarecrow. She is neither: she is still on shift. The boss form gets
both hands on the keyboard in her own ribs and tips the screen she has for a face to one side. The earlier form
keeps one hand typing and holds out the other.
Then import_model.py (--scale 2) and register.py take OUT.blend like any other model.
"""
import bpy, sys
import numpy as np
from pathlib import Path
from mathutils import Vector, Matrix

PACK = 'O:/retro official/'
FORMS = {  # the file, the picture its skin comes from
    'changed': ('3d model/3d_model_sharp_dither.blend', '3d model/3d_model_basecolor_sharp_dither.png'),
    'boss': ('horror 3d model - pixel/horror 3d model - pixel.blend',
             'horror 3d model - pixel/tripo_convert_1ff98beb-ae08-4e69-ae5b-3eeb115cc0b0.fbm/horror_3d_model_basecolor_ps2.png'),
}
form, out = sys.argv[sys.argv.index('--') + 1:][:2]
SRC, SKIN = (PACK + p for p in FORMS[form])
bpy.ops.wm.open_mainfile(filepath=SRC)
arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
mesh = next(o for o in bpy.data.objects if o.type == 'MESH')
bpy.context.view_layer.objects.active = arm
bpy.ops.object.mode_set(mode='POSE')


def aim(name, toward):
    """Turn a bone about its own head until it points along `toward` (armature space)."""
    bpy.context.view_layer.update()
    b = arm.pose.bones[name]
    turn = (b.tail - b.head).rotation_difference(Vector(toward)).to_matrix().to_4x4()
    b.matrix = Matrix.Translation(b.head) @ turn @ Matrix.Translation(-b.head) @ b.matrix


def turn(name, axis, degrees):
    bpy.context.view_layer.update()
    import math
    b = arm.pose.bones[name]
    b.matrix = Matrix.Translation(b.head) @ Matrix.Rotation(math.radians(degrees), 4, axis) @ Matrix.Translation(-b.head) @ b.matrix


if form == 'boss':
    for side, s in (('L', -1), ('R', 1)):
        # The right hand is a key or two ahead of the left. Nobody types in mirror image.
        late = .012 if side == 'L' else 0
        aim(f'J_Bip_{side}_Shoulder', (s * .065, -.012, -.022))
        aim(f'J_Bip_{side}_UpperArm', (s * .062, -.045, -.092))
        aim(f'J_Bip_{side}_LowerArm', (-s * .045, -.088, -.004 + late))
        aim(f'J_Bip_{side}_Hand', (-s * .022, -.046, -.016 + late))
    turn('J_Bip_C_Neck', 'X', 6)
    turn('J_Bip_C_Head', 'Y', 9)
else:
    # The hand the array took stays on the keys; it does not seem to know how to stop. The other one, the one
    # with the glove, is still hers, and it is held out to whoever just came down the lamps.
    aim('mixamorig:LeftShoulder', (.046, -.006, -.020))
    aim('mixamorig:LeftArm', (.062, -.030, -.108))
    aim('mixamorig:LeftForeArm', (-.030, -.094, .004))
    aim('mixamorig:LeftHand', (-.030, -.044, -.014))
    aim('mixamorig:RightShoulder', (-.046, -.004, -.018))
    aim('mixamorig:RightArm', (-.044, -.040, -.112))
    aim('mixamorig:RightForeArm', (-.004, -.092, .040))
    aim('mixamorig:RightHand', (.006, -.056, .014))
    turn('mixamorig:Head', 'Y', -7)
    aim('mixamorig:RightUpLeg', (-.022, -.012, -.238))
bpy.context.view_layer.update()
bpy.ops.object.mode_set(mode='OBJECT')
bpy.context.view_layer.objects.active = mesh
for m in list(mesh.modifiers):
    if m.type == 'ARMATURE':
        bpy.ops.object.select_all(action='DESELECT'); mesh.select_set(True)
        bpy.ops.object.modifier_apply(modifier=m.name)
world = mesh.matrix_world.copy(); mesh.parent = None; mesh.matrix_world = world
bpy.data.objects.remove(arm)

# The screens keep their own light. The engine lights a *_glow material from its bright texels, so the
# faces that carry amber type get one, over a copy of the picture in which only the amber is bright:
# the same casing round them, dimmed to just under the line, or every beige box she wears would shine.
image = bpy.data.images.load(SKIN); w, h = image.size
px = np.empty(w * h * 4, np.float32); image.pixels.foreach_get(px); px = px.reshape(h, w, 4)
r, g, b = px[..., 0], px[..., 1], px[..., 2]
amber = (r > .55) & (g > .25) & (r - b > .42) & (g - b > .16)
folder = Path(out).parent


def save(pixels, name):
    i = bpy.data.images.new(name, w, h); i.pixels.foreach_set(pixels.astype(np.float32).ravel())
    i.filepath_raw = str(folder / f'{name}.png'); i.file_format = 'PNG'; i.save()
    m = bpy.data.materials.new(name); m.use_nodes = True
    t = m.node_tree.nodes.new('ShaderNodeTexImage'); t.image = i
    m.node_tree.links.new(t.outputs['Color'], next(n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED').inputs['Base Color'])
    return m


lit = px.copy(); luma = r * .3 + g * .59 + b * .11
lit[..., :3] *= np.where(amber, 1.25, np.minimum(1, .24 / np.maximum(luma, .01)))[..., None]
materials = [save(px, 'body'), save(np.clip(lit, 0, 1), 'screens_glow')]
mesh.data.materials.clear()
for m in materials:
    mesh.data.materials.append(m)
uv = mesh.data.uv_layers.active.data; count = 0
for f in mesh.data.polygons:
    c = np.array([uv[i].uv[:] for i in f.loop_indices]) * (w, h)
    hits = total = 0
    for k in np.linspace(.05, .95, 14):                # a spread of points over the face: how much of it is type
        for j in np.linspace(.05, .95, 14):
            a, d = (k, j) if k + j <= 1 else (1 - k, 1 - j)
            x, y = c[0] + (c[1] - c[0]) * a + (c[-1] - c[0]) * d
            hits += bool(amber[int(y) % h, int(x) % w]); total += 1
    f.material_index = int(hits / total > .06); count += f.material_index
print('LAB4', form, len(mesh.data.polygons), 'faces,', count, 'of them screen')
bpy.ops.wm.save_as_mainfile(filepath=out)
