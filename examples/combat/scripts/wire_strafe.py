"""Makes the character's walk/run blend space strafe with the body facing forward.
Safe to rerun; run with the editor closed:

  UnrealEditor-Cmd.exe <Project.uproject> -ExecutePythonScript=<this file, forward slashes>
      -unattended -nosplash -nullrhi

ABP_Unarmed already drives BS_Idle_Walk_Run by direction and speed, but the template's sideways
and backward clips turn the whole body toward the direction of travel (hips about 85 degrees),
which is wrong for a character that always faces the camera. The sword pack's walk clips are true
strafes (shoulders and hips within 8 degrees of forward), so this swaps them in:

- the walk row (speed 300): all eight directions use the SwordV1 walk clips, sped up so the feet
  match 300 cm/s;
- the run row (speed 600): straight ahead and the two forward diagonals keep the template jog;
  sideways and backwards use the same strafe clips. The SwordAbilities component limits sideways
  and backward speed to Strafe Speed, so that row is only passed through briefly.

- a slow row (speed 150): the same clips at close to their own speed. Without it, any speed
  below the walk row is a mix of the walk clip and the idle. A blend space stretches the cycle
  toward the longer clip, and the idle is several times longer than a step cycle, so the legs
  move far too slowly for the ground covered. Walking while blocking uses this row: the Block
  ability's walking speed is set to it.

The pack's clips are on their own copy of the mannequin skeleton, so that skeleton is added to
SK_Mannequin's compatible skeletons (the engine's own way to share animations between them).
"""
import traceback

import unreal

BLEND_SPACE = "/Game/Characters/Mannequins/Anims/Unarmed/BS_Idle_Walk_Run"
SKELETON = "/Game/Characters/Mannequins/Meshes/SK_Mannequin"
PACK_SKELETON = "/Game/BCD_Anims/Demo/Characters/Manny_UE5/Meshes/SKEL_Manny_CS1"
WALK = "/Game/BCD_Anims/Animations/CoolSwordV1/Manny_UE5/InPlace/Locomotion/Anim_CS1_Walk_%s_IP"
WALK_ROOT_MOTION = "/Game/BCD_Anims/Animations/CoolSwordV1/Manny_UE5/RootMotion/Locomotion/Anim_CS1_Walk_F_RM"
BLUEPRINT = "/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter"
BY_DIRECTION = {0: "F", 45: "FR", 90: "R", 135: "BR", 180: "B", -180: "B", -135: "BL", -90: "L", -45: "FL"}
WALK_ROW, RUN_ROW = 300.0, 600.0
SLOW_ROW = 150.0                # must be a grid line of the speed axis (0..600 in 4 steps)
MAX_RATE = 1.7                  # do not speed a clip up more than this

AL = unreal.AnimationLibrary
EAL = unreal.EditorAssetLibrary
report = []


def clip_speed():
    """Ground speed the walk clip was animated at, from its root-motion twin."""
    clip = unreal.load_asset(WALK_ROOT_MOTION)
    frames = AL.get_num_frames(clip)
    a = AL.get_bone_pose_for_frame(clip, "root", 0, False).translation
    b = AL.get_bone_pose_for_frame(clip, "root", frames, False).translation
    return ((b.x - a.x) ** 2 + (b.y - a.y) ** 2) ** 0.5 / clip.get_play_length()


def share_skeleton():
    skeleton, pack = unreal.load_asset(SKELETON), unreal.load_asset(PACK_SKELETON)
    shared = list(skeleton.get_editor_property("compatible_skeletons"))
    if pack.get_path_name() not in [str(s.get_path_name()) if hasattr(s, "get_path_name") else str(s) for s in shared]:
        shared.append(pack)
        skeleton.set_editor_property("compatible_skeletons", shared)
        EAL.save_asset(SKELETON, only_if_is_dirty=False)
        report.append("skeleton: SK_Mannequin now accepts animations from %s" % pack.get_name())
    else:
        report.append("skeleton: already shares %s" % pack.get_name())


def main():
    speed = clip_speed()
    report.append("walk clip speed: %.0f cm/s" % speed)
    share_skeleton()

    bs = unreal.load_asset(BLEND_SPACE)
    samples = list(bs.get_editor_property("sample_data"))
    if any(s.get_editor_property("animation") and s.get_editor_property("animation").get_name().startswith("Anim_CS1_Walk")
           for s in samples):
        report.append("blend space: already uses the strafe clips, left as it is")
    else:
        changed = 0
        for s in samples:
            value = s.get_editor_property("sample_value")
            direction, row = int(round(value.x)), value.y
            if row < 1.0 or direction not in BY_DIRECTION:
                continue                                            # the idle row
            if row > WALK_ROW + 1.0 and abs(direction) <= 45:
                continue                                            # running ahead keeps the jog
            clip = unreal.load_asset(WALK % BY_DIRECTION[direction])
            if not clip:
                raise RuntimeError("missing " + WALK % BY_DIRECTION[direction])
            s.set_editor_property("animation", clip)
            s.set_editor_property("rate_scale", min(MAX_RATE, row / speed))
            changed += 1
        bs.set_editor_property("sample_data", samples)
        EAL.save_asset(BLEND_SPACE, only_if_is_dirty=False)
        report.append("blend space: %d samples now use the strafe clips" % changed)
    samples = list(bs.get_editor_property("sample_data"))
    if any(abs(s.get_editor_property("sample_value").y - SLOW_ROW) < 1.0 for s in samples):
        report.append("blend space: already has the slow row")
    else:
        for direction, suffix in sorted(BY_DIRECTION.items()):
            s = unreal.BlendSample()
            s.set_editor_property("animation", unreal.load_asset(WALK % suffix))
            s.set_editor_property("sample_value", unreal.Vector(float(direction), SLOW_ROW, 0.0))
            s.set_editor_property("rate_scale", SLOW_ROW / speed)
            samples.append(s)
        bs.set_editor_property("sample_data", samples)
        EAL.save_asset(BLEND_SPACE, only_if_is_dirty=False)
        report.append("blend space: added a slow row at speed %.0f (%d samples)" % (SLOW_ROW, len(BY_DIRECTION)))
    # Changing samples by script does not rebuild the data the blend space interpolates with
    # (the editor only does that from its own blend space window), so added samples would be
    # stored but never played. The project's C++ helper rebuilds it.
    valid = unreal.SwordAssetTools.rebuild_blend_space(bs)
    EAL.save_asset(BLEND_SPACE, only_if_is_dirty=False)
    report.append("blend space: rebuilt, %d of %d samples valid" % (valid, len(bs.get_editor_property("sample_data"))))
    for s in bs.get_editor_property("sample_data"):
        value, clip = s.get_editor_property("sample_value"), s.get_editor_property("animation")
        valid = s.get_editor_property("is_valid") if hasattr(s, "is_valid") else "?"
        report.append("  direction %+4.0f speed %3.0f  %-28s rate %.2f valid=%s" % (
            value.x, value.y, clip.get_name() if clip else None, s.get_editor_property("rate_scale"), valid))

    # Strafe speed: what the walk clips can cover without sliding or looking frantic.
    strafe = min(WALK_ROW, speed * MAX_RATE)
    bp = unreal.load_asset(BLUEPRINT)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    for handle in sds.k2_gather_subobject_data_for_blueprint(bp):
        obj = lib.get_object(sds.k2_find_subobject_data_from_handle(handle))
        if obj and isinstance(obj, unreal.SwordAbilityComponent):
            obj.set_editor_property("strafe_speed", round(strafe))
            rows = list(obj.get_editor_property("abilities"))
            for row in rows:
                if row.kind == unreal.SwordAbilityKind.HOLD and row.hold_walk_speed > 0.0:
                    row.set_editor_property("hold_walk_speed", SLOW_ROW)
                    report.append("component: %s walks at %.0f cm/s" % (row.name, SLOW_ROW))
            obj.set_editor_property("abilities", rows)
            report.append("component: strafe_speed=%.0f forward_run_angle=%.0f" % (
                obj.get_editor_property("strafe_speed"), obj.get_editor_property("forward_run_angle")))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    EAL.save_asset(BLUEPRINT, only_if_is_dirty=False)


try:
    main()
except Exception:  # noqa: BLE001
    report.append("FAILED\n" + traceback.format_exc())

with open(__file__.replace(".py", ".result.txt"), "w", encoding="utf-8") as f:
    f.write("\n".join(report) + "\n")
