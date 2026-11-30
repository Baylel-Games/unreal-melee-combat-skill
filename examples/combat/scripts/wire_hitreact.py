"""Directional hit reactions and knock-downs. Safe to rerun; run with the editor closed:

  UnrealEditor-Cmd.exe <Project.uproject> -ExecutePythonScript=<this file, forward slashes>
      -unattended -nosplash -nullrhi

Makes one montage per reaction clip and fills the Reactions table on the character's SwordHealth
component. The component looks a reaction up by name, <Tier>_<Part>_<Direction>:

  Tier       Medium for ordinary hits, Heavy for hits of Heavy Damage or more
  Part       Head, Chest or Gut, from how high the hit landed
  Direction  F, B, L or R: where the attacker stands, seen from the victim

A knock-out plays Knockdown_Torso_<Direction> and the body stays down until the respawn.

Reaction packs usually name their clips along these lines already. CLIP below says how to turn a
key into a clip path in yours; change it (or fill RENAME) to match. Missing clips are reported
and simply fall back: Part to Chest, then to the component's plain Hit Reactions list.
Light "flinch" clips in such packs are usually additive overlays and do not work as montages.
"""
import traceback

import unreal

BLUEPRINT = "/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter"
CLIP = "/Game/YourReactionPack/Anims/Hitreact_%s"      # %s is the key, for example Medium_Chest_F
SUFFIXES = ("_01", "")                                  # tried in order after the key
RENAME = {}                                             # key -> clip path, for clips named differently
FOLDER = "/Game/ThirdPerson/Animations/HitReactions"
PARTS = ["Head", "Chest", "Gut"]
DIRECTIONS = ["F", "B", "L", "R"]
EAL = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
report = []


def find_clip(key):
    if key in RENAME:
        return unreal.load_asset(RENAME[key])
    for suffix in SUFFIXES:
        clip = unreal.load_asset(CLIP % key + suffix)
        if clip:
            return clip
    return None


def montage_for(key, clip, hold_last_frame):
    path = "%s/AM_Hit_%s" % (FOLDER, key)
    if EAL.does_asset_exist(path):
        return unreal.load_asset(path)
    factory = unreal.AnimMontageFactory()
    factory.set_editor_property("source_animation", clip)
    factory.set_editor_property("target_skeleton", clip.get_editor_property("skeleton"))
    m = tools.create_asset("AM_Hit_" + key, FOLDER, unreal.AnimMontage, factory)
    for prop, seconds in (("blend_in", 0.06), ("blend_out", 0.2)):
        blend = m.get_editor_property(prop)
        blend.set_editor_property("blend_time", seconds)
        m.set_editor_property(prop, blend)
    if hold_last_frame:
        # a knock-down ends lying on the ground and must stay there
        m.set_editor_property("enable_auto_blend_out", False)
    EAL.save_asset(path, only_if_is_dirty=False)
    return m


def main():
    table, missing = {}, []
    for tier in ("Medium", "Heavy"):
        for part in PARTS:
            for d in DIRECTIONS:
                key = "%s_%s_%s" % (tier, part, d)
                clip = find_clip(key)
                if clip:
                    table[key] = montage_for(key, clip, False)
                else:
                    missing.append(key)
    for d in DIRECTIONS:
        key = "Knockdown_Torso_%s" % d
        clip = find_clip(key)
        if clip:
            table[key] = montage_for(key, clip, True)
        else:
            missing.append(key)
    report.append("%d reaction montages; missing clips: %s" % (len(table), missing))
    for key in ("Medium_Chest_F", "Heavy_Chest_F", "Knockdown_Torso_F"):
        if key in table:
            report.append("  %s: %.2f s" % (key, table[key].get_play_length()))

    bp = unreal.load_asset(BLUEPRINT)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    for handle in sds.k2_gather_subobject_data_for_blueprint(bp):
        obj = lib.get_object(sds.k2_find_subobject_data_from_handle(handle))
        if obj and isinstance(obj, unreal.SwordHealthComponent):
            obj.set_editor_property("reactions", {unreal.Name(k): v for k, v in table.items()})
            report.append("SwordHealth: %d reactions set; heavy from %.0f damage; rates %.1f / %.1f; stagger %.0f%%" % (
                len(obj.get_editor_property("reactions")), obj.get_editor_property("heavy_damage"),
                obj.get_editor_property("medium_reaction_rate"), obj.get_editor_property("heavy_reaction_rate"),
                obj.get_editor_property("stagger_fraction") * 100.0))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    EAL.save_asset(BLUEPRINT, only_if_is_dirty=False)


try:
    main()
except Exception:  # noqa: BLE001
    report.append("FAILED\n" + traceback.format_exc())

with open(__file__.replace(".py", ".result.txt"), "w", encoding="utf-8") as f:
    f.write("\n".join(report) + "\n")
