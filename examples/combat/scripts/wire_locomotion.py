"""Strafing, walking while blocking and sideways jumps for BP_ThirdPersonCharacter.
Safe to rerun; run with the editor closed, after wire_abilities.py:

  UnrealEditor-Cmd.exe <Project.uproject> -ExecutePythonScript=<this file, forward slashes>
      -unattended -nosplash -nullrhi

1. Sideways jump clips. The project has no left or right jump animation, so this makes two from
   the template's MM_Jump by leaning the whole body from the pelvis (LEAN_DEGREES at the peak).
   They are stand-ins: replace JumpLeftMontage / JumpRightMontage on the SwordAbilities component
   when real clips exist. Delete AS_Sword_JumpLeft / Right and rerun to regenerate them.
2. The block montage is moved to the anim blueprint's UpperBody slot, which is layered over the
   locomotion from spine_01 up, so the legs keep walking under a raised guard.
3. On the SwordAbilities component: the two jump montages, and a walking speed for Block.

Facing the camera is a setting on the component (Face Camera). The strafe animations are
swapped into the walk/run blend space by wire_strafe.py; run that too.
"""
import math
import traceback

import unreal

BLUEPRINT = "/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter"
ABILITY_DIR = "/Game/ThirdPerson/Animations/Abilities"
JUMP_CLIP = "/Game/Characters/Mannequins/Anims/Unarmed/Jump/MM_Jump"
BLOCK_MONTAGE = ABILITY_DIR + "/AM_Sword_Block"
UPPER_BODY_SLOT = "UpperBody"
BLOCK_WALK_SPEED = 200.0        # cm/s; running is 600
LEAN_DEGREES = 24.0
LEAN_BONE = "pelvis"
# The mannequin mesh faces +Y, so +Y is the axis to roll about. A positive angle tips the head
# toward mesh +X, which is the character's left.
LEAN_AXIS = (0.0, 1.0, 0.0)

AL = unreal.AnimationLibrary
EAL = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
report = []


def quat_mul(a, b):
    """Hamilton product a*b of (x, y, z, w) tuples: rotate by b, then by a."""
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by,
            aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw,
            aw * bw - ax * bx - ay * by - az * bz)


def lean_amount(u):
    """0-1 through the clip -> 0-1 of the lean: in quickly, held, eased most of the way out."""
    if u < 0.3:
        t = u / 0.3
        return t * t * (3 - 2 * t)
    if u < 0.65:
        return 1.0
    t = (u - 0.65) / 0.35
    return 1.0 - 0.7 * t * t * (3 - 2 * t)


def make_jump_clip(name, sign):
    path = "%s/AS_Sword_%s" % (ABILITY_DIR, name)
    if EAL.does_asset_exist(path):
        report.append("clip: AS_Sword_%s already exists, left as it is" % name)
        return unreal.load_asset(path)
    if not EAL.duplicate_asset(JUMP_CLIP, path):
        raise RuntimeError("could not copy " + JUMP_CLIP)
    clip = unreal.load_asset(path)
    frames = AL.get_num_frames(clip)
    keys = frames + 1
    positions, rotations, scales = [], [], []
    for f in range(keys):
        pose = AL.get_bone_pose_for_frame(clip, LEAN_BONE, min(f, frames), False)
        half = math.radians(sign * LEAN_DEGREES * lean_amount(f / float(frames))) / 2.0
        lean = (LEAN_AXIS[0] * math.sin(half), LEAN_AXIS[1] * math.sin(half), LEAN_AXIS[2] * math.sin(half), math.cos(half))
        r = pose.rotation
        x, y, z, w = quat_mul(lean, (r.x, r.y, r.z, r.w))
        positions.append(pose.translation)
        rotations.append(unreal.Quat(x, y, z, w))
        scales.append(pose.scale3d)
    controller = clip.get_editor_property("controller")
    controller.open_bracket(unreal.Text("Lean for a sideways jump"), False)
    ok = controller.set_bone_track_keys(LEAN_BONE, positions, rotations, scales, False)
    controller.close_bracket(False)
    if not ok:
        raise RuntimeError("could not write the %s track of %s" % (LEAN_BONE, name))
    EAL.save_asset(path, only_if_is_dirty=False)
    report.append("clip: made AS_Sword_%s from MM_Jump, %d keys, leaning %+.0f degrees" % (name, keys, sign * LEAN_DEGREES))
    return clip


def make_montage(name, clip):
    path = "%s/AM_Sword_%s" % (ABILITY_DIR, name)
    if EAL.does_asset_exist(path):
        return unreal.load_asset(path)
    factory = unreal.AnimMontageFactory()
    factory.set_editor_property("source_animation", clip)
    factory.set_editor_property("target_skeleton", clip.get_editor_property("skeleton"))
    montage = tools.create_asset("AM_Sword_" + name, ABILITY_DIR, unreal.AnimMontage, factory)
    for prop, seconds in (("blend_in", 0.1), ("blend_out", 0.25)):
        blend = montage.get_editor_property(prop)
        blend.set_editor_property("blend_time", seconds)
        montage.set_editor_property(prop, blend)
    EAL.save_asset(path, only_if_is_dirty=False)
    report.append("montage: created AM_Sword_%s (%.2f s)" % (name, montage.get_play_length()))
    return montage


def move_block_to_upper_body():
    montage = unreal.load_asset(BLOCK_MONTAGE)
    tracks = list(montage.get_editor_property("slot_anim_tracks"))
    if [str(t.get_editor_property("slot_name")) for t in tracks] != [UPPER_BODY_SLOT]:
        tracks[0].set_editor_property("slot_name", UPPER_BODY_SLOT)
        montage.set_editor_property("slot_anim_tracks", tracks)
        EAL.save_asset(BLOCK_MONTAGE, only_if_is_dirty=False)
    report.append("montage: AM_Sword_Block plays in slot %s" % [str(t.get_editor_property("slot_name"))
                                                              for t in montage.get_editor_property("slot_anim_tracks")])


def wire_component(left, right):
    bp = unreal.load_asset(BLUEPRINT)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    component = None
    for handle in sds.k2_gather_subobject_data_for_blueprint(bp):
        obj = lib.get_object(sds.k2_find_subobject_data_from_handle(handle))
        if obj and isinstance(obj, unreal.SwordAbilityComponent):
            component = obj
    if component is None:
        raise RuntimeError("no SwordAbilities component: run wire_abilities.py first")
    for prop, montage in (("jump_left_montage", left), ("jump_right_montage", right)):
        if not component.get_editor_property(prop):
            component.set_editor_property(prop, montage)
    rows = list(component.get_editor_property("abilities"))
    for row in rows:
        if row.kind == unreal.SwordAbilityKind.HOLD and row.hold_walk_speed <= 0.0:
            row.set_editor_property("hold_walk_speed", BLOCK_WALK_SPEED)
    component.set_editor_property("abilities", rows)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    EAL.save_asset(BLUEPRINT, only_if_is_dirty=False)
    report.append("component: face_camera=%s turn_rate=%.0f jump_left=%s jump_right=%s" % (
        component.get_editor_property("face_camera"), component.get_editor_property("face_camera_turn_rate"),
        component.get_editor_property("jump_left_montage").get_name(), component.get_editor_property("jump_right_montage").get_name()))
    for row in component.get_editor_property("abilities"):
        if row.kind == unreal.SwordAbilityKind.HOLD:
            report.append("component: %s walks at %.0f cm/s" % (row.name, row.hold_walk_speed))


def main():
    left = make_montage("JumpLeft", make_jump_clip("JumpLeft", +1.0))
    right = make_montage("JumpRight", make_jump_clip("JumpRight", -1.0))
    move_block_to_upper_body()
    wire_component(left, right)


try:
    main()
except Exception:  # noqa: BLE001
    report.append("FAILED\n" + traceback.format_exc())

with open(__file__.replace(".py", ".result.txt"), "w", encoding="utf-8") as f:
    f.write("\n".join(report) + "\n")
