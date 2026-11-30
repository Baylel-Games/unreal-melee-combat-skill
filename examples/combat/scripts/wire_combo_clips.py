"""Builds the combo montage from separate clips, one per hit, and gives an ability a lunge.
Safe to rerun; run with the editor closed:

  UnrealEditor-Cmd.exe <Project.uproject> -ExecutePythonScript=<this file, forward slashes>
      -unattended -nosplash -nullrhi

Use it to change a combo's moves (new attacks, a different weapon, punches and kicks) without
touching the Blueprint: the montage asset keeps its path and its section names (Hit1,
Hit1Recovery, Hit2, Hit2Recovery, Hit3), and gets fresh notify tracks:

  VFX     Sword Trace: hit detection. bone=None follows the sword; a bone name (hand_r, foot_l)
          follows a fist or foot, and Blade Radius is then its size
  Aim     Sword Face Aim: the body may turn to the aim during the wind-up
  Combo   Sword Combo Window: a click here chains to the next hit
  Cancel  Sword Cancel Window: moving or an ability may cut the recovery short from here

The previous montage is kept once as a copy (COMBO_BACKUP). Every time below is in seconds of its
own clip; find them by scrubbing the clip (when the strike lands, when the arm is back). They are
starting points: the notifies are there to be dragged in the montage editor afterwards.
"""
import traceback

import unreal

BLUEPRINT = "/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter"
COMBO = "/Game/ThirdPerson/Animations/AM_SwordV1_Combo"
COMBO_BACKUP = "/Game/ThirdPerson/Animations/AM_SwordV1_Combo_Previous"
ABILITY_DIR = "/Game/ThirdPerson/Animations/Abilities"
CLIPS = "/Game/YourAttackPack/Animations/"
SKELETON = "/Game/Characters/Mannequins/Meshes/SK_Mannequin"
PACK_SKELETON = None            # the pack's own skeleton asset, if its clips are not on SKELETON
IMPACT = None                   # a Niagara system path for the hit effect, or None

# The combo: clip, where its recovery section starts, play rate, and whether the clip's own root
# motion should move the character (packs often ship stepping attacks with the flag off; a copy
# with it on is made, the pack is not edited). The last hit has no recovery section.
COMBO_HITS = [
    dict(clip="A_Jab", recovery=0.30, rate=1.0),
    dict(clip="A_Hook", recovery=0.50, rate=1.0),
    dict(clip="A_Uppercut", rate=1.0, root_motion=True),
]
COMBO_TIMING = [
    dict(bone="hand_l", trace=(0.02, 0.14), chain=(0.08, 0.30), aim=(0.00, 0.06), cancel=(0.30, 0.48)),
    dict(bone="hand_r", trace=(0.06, 0.26), chain=(0.22, 0.50), aim=(0.00, 0.08), cancel=(0.52, 0.81)),
    dict(bone="hand_r", trace=(0.05, 0.35), chain=None, aim=(0.00, 0.09), cancel=(0.52, 0.81)),
]
COMBO_BUFFER = 0.25
TRACE_RADIUS = 14.0             # size of a fist; a blade uses the notify's own default
IMPACT_SCALE = 0.45
# Ability rows that should step toward the aim as they start, moved by code: (cm, seconds). For
# attack clips that stay in place. 0 cm leaves the row to its animation's own root motion.
LUNGES = {
    "SpecialQ": (110.0, 0.20),
}

AL = unreal.AnimationLibrary
EAL = unreal.EditorAssetLibrary
report = []


def share_skeleton():
    if not PACK_SKELETON:
        return
    skeleton, pack = unreal.load_asset(SKELETON), unreal.load_asset(PACK_SKELETON)
    shared = list(skeleton.get_editor_property("compatible_skeletons"))
    if pack and pack.get_path_name() not in [s.get_path_name() if hasattr(s, "get_path_name") else str(s) for s in shared]:
        shared.append(pack)
        skeleton.set_editor_property("compatible_skeletons", shared)
        EAL.save_asset(SKELETON, only_if_is_dirty=False)
        report.append("the character's skeleton now accepts animations from the pack's skeleton")


def clip_for(spec, name):
    clip = unreal.load_asset(CLIPS + spec["clip"])
    if not clip:
        raise RuntimeError("missing " + CLIPS + spec["clip"])
    if not spec.get("root_motion"):
        return clip
    path = "%s/AS_%s" % (ABILITY_DIR, name)
    if not EAL.does_asset_exist(path):
        EAL.duplicate_asset(CLIPS + spec["clip"], path)
    copy = unreal.load_asset(path)
    AL.set_root_motion_enabled(copy, True)
    EAL.save_asset(path, only_if_is_dirty=False)
    return copy


def window(montage, track, start, end, cls):
    return AL.add_animation_notify_state_event(montage, track, start, max(0.02, end - start), cls)


def build_combo():
    if not EAL.does_asset_exist(COMBO_BACKUP):
        EAL.duplicate_asset(COMBO, COMBO_BACKUP)
        report.append("kept the previous combo as " + COMBO_BACKUP.split("/")[-1])
    montage = unreal.load_asset(COMBO)
    clips = [clip_for(spec, "ComboHit%d" % (i + 1)) for i, spec in enumerate(COMBO_HITS)]
    rates = [spec.get("rate", 1.0) for spec in COMBO_HITS]
    recoveries = [spec.get("recovery", 0.0) for spec in COMBO_HITS]
    # C++ helper: lays the clips end to end, names the sections and links each hit to its recovery.
    # It removes all notifies, whose times no longer mean anything.
    length = unreal.SwordAssetTools.build_combo_montage(montage, clips, recoveries, rates)
    montage.set_editor_property("blend_out_trigger_time", 0.0)
    for prop, seconds in (("blend_in", 0.08), ("blend_out", 0.2)):
        blend = montage.get_editor_property(prop)
        blend.set_editor_property("blend_time", seconds)
        montage.set_editor_property(prop, blend)
    for track in ("VFX", "Aim", "Combo", "Cancel"):
        AL.add_animation_notify_track(montage, track)
    impact = unreal.load_asset(IMPACT) if IMPACT else None
    offset = 0.0
    for timing, clip, rate in zip(COMBO_TIMING, clips, rates):
        at = lambda pair: (offset + pair[0] / rate, offset + pair[1] / rate)  # noqa: E731
        trace = window(montage, "VFX", *at(timing["trace"]), unreal.SwordTraceNotifyState)
        if timing.get("bone"):
            trace.set_editor_property("fist_bone", timing["bone"])
            trace.set_editor_property("blade_radius", TRACE_RADIUS)
        if impact:
            trace.set_editor_property("impact_effect", impact)
            trace.set_editor_property("effect_scale", IMPACT_SCALE)
        aim = window(montage, "Aim", *at(timing["aim"]), unreal.SwordFaceAimNotifyState)
        aim.set_editor_property("turn_rate", 1080.0)
        if timing["chain"]:
            chain = window(montage, "Combo", *at(timing["chain"]), unreal.SwordComboWindowNotifyState)
            chain.set_editor_property("buffer_time", COMBO_BUFFER)
        window(montage, "Cancel", *at(timing["cancel"]), unreal.SwordCancelWindowNotifyState)
        offset += clip.get_play_length() / rate
    EAL.save_asset(COMBO, only_if_is_dirty=False)
    report.append("combo montage rebuilt: %.2f s from %s" % (length, [c.get_name() for c in clips]))
    for i in range(montage.get_num_sections()):
        report.append("   section %s" % montage.get_section_name(i))


def set_lunges():
    bp = unreal.load_asset(BLUEPRINT)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    for handle in sds.k2_gather_subobject_data_for_blueprint(bp):
        obj = lib.get_object(sds.k2_find_subobject_data_from_handle(handle))
        if obj and isinstance(obj, unreal.SwordAbilityComponent):
            rows = list(obj.get_editor_property("abilities"))
            for row in rows:
                if str(row.name) in LUNGES:
                    cm, seconds = LUNGES[str(row.name)]
                    row.set_editor_property("dash_distance", cm)
                    row.set_editor_property("dash_duration", seconds)
                    report.append("row %s: lunge %.0f cm in %.2f s" % (row.name, cm, seconds))
            obj.set_editor_property("abilities", rows)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    EAL.save_asset(BLUEPRINT, only_if_is_dirty=False)


def main():
    share_skeleton()
    build_combo()
    set_lunges()


try:
    main()
except Exception:  # noqa: BLE001
    report.append("FAILED\n" + traceback.format_exc())

with open(__file__.replace(".py", ".result.txt"), "w", encoding="utf-8") as f:
    f.write("\n".join(report) + "\n")
