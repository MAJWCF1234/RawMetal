"""Build the Pointer's runtime FBX and texture (creature kind Pointer: R-46 and R-47, the Field Measurement dogs).

  blender -b --python tools/BakePointer.py -- nightmare-creature-1_PSX.fbx OUT.fbx OUT.png
  RawMetalAuthoredCreatureBake OUT.fbx OUT-animation.bin Pointer_Idle Pointer_Walk Pointer_Strike Pointer_Hit
      Pointer_Death Pointer_Crawl~ Pointer_Lunge Pointer_Grab Pointer_Eat~ Pointer_Roar

The pack (O:/retro official/Creatures/Nightmare-Creature-1-PSX-2112) comes with its own rig and 21 good takes, so this
only picks ten, drops the control bones nothing hangs on, and writes one take each. It is the easiest creature we have
ever put in. Be suspicious.
"""
import bpy, sys, os, shutil

src, out_fbx, out_png = sys.argv[sys.argv.index('--') + 1:][:3]
# name: (take, first frame, last frame); no window is the whole take. The lunge is the air time of the jump alone: the
# game has already crouched it, and the landing is the stumble.
CLIPS = {
    'Pointer_Idle': ('crawl_idol',), 'Pointer_Walk': ('walk',), 'Pointer_Strike': ('attack_1',), 'Pointer_Hit': ('hit_1',),
    'Pointer_Death': ('death_1',), 'Pointer_Crawl': ('crawl',), 'Pointer_Lunge': ('jump', 12, 36), 'Pointer_Grab': ('crawl_bite',),
    'Pointer_Eat': ('eating',), 'Pointer_Roar': ('roar',),
}
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=os.path.abspath(src))
sc = bpy.context.scene
arm = next(o for o in sc.objects if o.type == 'ARMATURE'); body = next(o for o in sc.objects if o.type == 'MESH')
arm.name = 'Pointer'

# ---- bones: keep what carries skin and what that hangs from
names = {g.index: g.name for g in body.vertex_groups}
keep = set()
for v in body.data.vertices:
    for g in v.groups:
        if g.weight > .001 and names[g.group] in arm.data.bones:
            b = arm.data.bones[names[g.group]]
            while b:
                keep.add(b.name); b = b.parent
bpy.context.view_layer.objects.active = arm; arm.select_set(True)
bpy.ops.object.mode_set(mode='EDIT')
for b in list(arm.data.edit_bones):
    if b.name not in keep:
        arm.data.edit_bones.remove(b)
bpy.ops.object.mode_set(mode='OBJECT')
print('POINTER bones', len(arm.data.bones))

# ---- the sheet
shutil.copyfile(os.path.join(os.path.dirname(os.path.abspath(src)), 'nightmare-creature-1_PSX_Texture.png'), out_png)
mat = bpy.data.materials.new('pointer_body'); body.data.materials.clear(); body.data.materials.append(mat)
for p in body.data.polygons:
    p.material_index = 0

# ---- one strip a clip
takes = {a.name.split('|')[-1]: a for a in bpy.data.actions}
ad = arm.animation_data or arm.animation_data_create(); ad.action = None
for track in list(ad.nla_tracks):
    ad.nla_tracks.remove(track)
for name, (take, *window) in CLIPS.items():
    action = takes[take]; first, last = window or [int(round(f)) for f in action.frame_range]
    track = ad.nla_tracks.new(); track.name = name
    strip = track.strips.new(name, first, action)
    if hasattr(strip, 'action_slot') and action.slots:
        strip.action_slot = action.slots[0]
    strip.action_frame_start, strip.action_frame_end = first, last
    track.mute = False
    print('POINTER clip', name, take, first, last)

os.makedirs(os.path.dirname(os.path.abspath(out_fbx)), exist_ok=True)
bpy.ops.export_scene.fbx(filepath=os.path.abspath(out_fbx), use_selection=False, object_types={'ARMATURE', 'MESH'},
                         add_leaf_bones=False, bake_anim=True, bake_anim_use_all_actions=False,
                         bake_anim_use_nla_strips=True, bake_anim_force_startend_keying=True, path_mode='COPY', embed_textures=False)
print('POINTER exported', out_fbx)
