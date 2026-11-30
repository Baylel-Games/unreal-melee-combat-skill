"""A dash moved by code, with its own clip per direction. Safe to rerun; run with the editor closed:

  UnrealEditor-Cmd.exe <Project.uproject> -ExecutePythonScript=<this file, forward slashes>
      -unattended -nosplash -nullrhi

For dash clips that stay in place (the character does not travel in them) and are long: they
start and end in an idle pose. So the dash is moved by code (distance and duration below), and
each montage starts partway into its clip, at the dash pose, and is cut off when the dash ends.

Forward and backward use the forward clip (the body turns to the pushed direction). Left and
right use their own clips and the body keeps facing the camera.

Find each START by scrubbing the clip to the first frame that reads as a dash. To try another
clip, effect or feel, change the values below and rerun.
"""
import traceback

import unreal

CLIPS = "/Game/YourDashPack/Animation/Dash/Anim_Dash_"          # prefix of the clip paths
FOLDER = "/Game/ThirdPerson/Animations/Abilities"
BLUEPRINT = "/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter"
SKELETON = "/Game/Characters/Mannequins/Meshes/SK_Mannequin"
PACK_SKELETON = "/Game/YourDashPack/Demo/Characters/Mannequins/Meshes/SK_Mannequin"   # or None if the clips are on SKELETON
# name of the montage: (clip, seconds into the clip where the dash pose begins)
MONTAGES = {
    "AM_Sword_DashForward": ("Forward", 0.08),
    "AM_Sword_DashLeft": ("Left", 0.30),
    "AM_Sword_DashRight": ("Right", 0.45),
}
DISTANCE = 700.0                # cm; the character coasts a little further (see Dash Brake Time)
DURATION = 0.32                 # seconds; shorter is faster
EFFECT = None                   # a Niagara system path, spawned on the character for the dash
FOV_KICK = 14.0                 # degrees the camera's view widens during the dash; 0 for none

EAL = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
report = []


def montage(name, clip_name):
    path = "%s/%s" % (FOLDER, name)
    clip = unreal.load_asset(CLIPS + clip_name)
    if not clip:
        raise RuntimeError("missing " + CLIPS + clip_name)
    if EAL.does_asset_exist(path):
        m = unreal.load_asset(path)
        tracks = list(m.get_editor_property("slot_anim_tracks"))
        track = tracks[0].get_editor_property("anim_track")
        segments = list(track.get_editor_property("anim_segments"))
        if segments[0].get_editor_property("anim_reference") == clip:
            return m
        # a different clip was chosen: rebuild. This fails while something still refers to it.
        if not EAL.delete_asset(path):
            raise RuntimeError("could not replace %s (still in use); delete it in the editor and rerun" % name)
    factory = unreal.AnimMontageFactory()
    factory.set_editor_property("source_animation", clip)
    factory.set_editor_property("target_skeleton", clip.get_editor_property("skeleton"))
    m = tools.create_asset(name, FOLDER, unreal.AnimMontage, factory)
    for prop, seconds in (("blend_in", 0.06), ("blend_out", 0.2)):
        blend = m.get_editor_property(prop)
        blend.set_editor_property("blend_time", seconds)
        m.set_editor_property(prop, blend)
    EAL.save_asset(path, only_if_is_dirty=False)
    report.append("montage %s from %s (%.2f s)" % (name, clip.get_name(), m.get_play_length()))
    return m


def main():
    skeleton = unreal.load_asset(SKELETON)
    pack = unreal.load_asset(PACK_SKELETON) if PACK_SKELETON else None
    shared = list(skeleton.get_editor_property("compatible_skeletons"))
    if pack and pack.get_path_name() not in [s.get_path_name() if hasattr(s, "get_path_name") else str(s) for s in shared]:
        shared.append(pack)
        skeleton.set_editor_property("compatible_skeletons", shared)
        EAL.save_asset(SKELETON, only_if_is_dirty=False)
        report.append("the character's skeleton now accepts animations from the pack's skeleton")
    made = {name: montage(name, clip) for name, (clip, _) in MONTAGES.items()}
    effect = unreal.load_asset(EFFECT) if EFFECT else None

    bp = unreal.load_asset(BLUEPRINT)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    for handle in sds.k2_gather_subobject_data_for_blueprint(bp):
        obj = lib.get_object(sds.k2_find_subobject_data_from_handle(handle))
        if obj and isinstance(obj, unreal.SwordAbilityComponent):
            rows = list(obj.get_editor_property("abilities"))
            for row in rows:
                if row.kind != unreal.SwordAbilityKind.DASH:
                    continue
                row.set_editor_property("montage", made["AM_Sword_DashForward"])
                row.set_editor_property("montage_left", made["AM_Sword_DashLeft"])
                row.set_editor_property("montage_right", made["AM_Sword_DashRight"])
                row.set_editor_property("start_time", MONTAGES["AM_Sword_DashForward"][1])
                row.set_editor_property("start_time_left", MONTAGES["AM_Sword_DashLeft"][1])
                row.set_editor_property("start_time_right", MONTAGES["AM_Sword_DashRight"][1])
                row.set_editor_property("dash_distance", DISTANCE)
                row.set_editor_property("dash_duration", DURATION)
                row.set_editor_property("play_rate", 1.0)
                row.set_editor_property("root_motion_scale", 1.0)
                row.set_editor_property("camera_fov_kick", FOV_KICK)
                row.set_editor_property("start_effect", effect)
                report.append("Dash row: %s / %s / %s, %.0f cm in %.2f s, effect %s" % (
                    row.montage.get_name(), row.montage_left.get_name(), row.montage_right.get_name(),
                    row.dash_distance, row.dash_duration, effect.get_name() if effect else None))
            obj.set_editor_property("abilities", rows)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    EAL.save_asset(BLUEPRINT, only_if_is_dirty=False)


try:
    main()
except Exception:  # noqa: BLE001
    report.append("FAILED\n" + traceback.format_exc())

with open(__file__.replace(".py", ".result.txt"), "w", encoding="utf-8") as f:
    f.write("\n".join(report) + "\n")
