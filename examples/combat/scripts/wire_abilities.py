"""Wires block, special attacks, dash, ultimate and double jump onto BP_ThirdPersonCharacter.
Safe to rerun; run with the editor closed:

  UnrealEditor-Cmd.exe <Project.uproject> -ExecutePythonScript=<this file, forward slashes>
      -unattended -nosplash -nullrhi

What it makes (anything that already exists is left as it is, so hand tuning survives a rerun):

1. Input actions in /Game/Input/Actions and their keys in IMC_Default.
2. Copies of the pack's root-motion clips with root motion switched on, in ABILITY_DIR. The pack
   ships them with it off, which would leave the character behind while the body lunges away.
3. One montage per ability, each with a "Cancel" track holding a Sword Cancel Window notify over
   the recovery. Drag that bar in the montage editor to tune how committed the move is.
4. "Cancel" windows over the recoveries of the attack combo, so abilities can cut those short.
5. A Sword Abilities component (C++ USwordAbilityComponent) on the character, with one row per
   ability. Keys, montages, cooldowns and rules are all edited there or in IMC_Default.
"""
import traceback

import unreal

BLUEPRINT = "/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter"
IMC = "/Game/Input/IMC_Default"
ACTION_DIR = "/Game/Input/Actions"
ABILITY_DIR = "/Game/ThirdPerson/Animations/Abilities"
COMBO = "/Game/ThirdPerson/Animations/AM_SwordV1_Combo"
PACK = "/Game/BCD_Anims/Animations/"
TEMPLATE = "/Game/Characters/Mannequins/Anims/Unarmed/Jump/"
CANCEL_TRACK = "Cancel"

K = unreal.SwordAbilityKind
# name, key, source clip, copy with root motion on?, kind, cooldown, cancel window opens at (s, None = no window), flags
ABILITIES = [
    dict(name="Block", key="RightMouseButton", kind=K.HOLD, cooldown=0.0, cancel=None,
         clip=PACK + "CoolSwordShield/Manny_UE5/InPlace/Block_Loop/Anim_CSAS_Block_Loop_A_IP", root_motion=False),
    dict(name="SpecialQ", key="Q", kind=K.ACTION, cooldown=3.0, cancel=0.82,
         clip=PACK + "CoolSwordV1/Manny_UE5/RootMotion/Attack/Stab/Anim_CS1_Stab03_RM", root_motion=True),
    dict(name="SpecialE", key="E", kind=K.ACTION, cooldown=6.0, cancel=1.40,
         clip=PACK + "CoolSwordV1/Manny_UE5/RootMotion/Attack/JumpAttack/Anim_CS1_JumpAttack02_RM", root_motion=True),
    dict(name="Dash", key="LeftShift", kind=K.DASH, cooldown=0.8, cancel=0.45, air=True, interrupts=True, scale=0.55,
         clip=TEMPLATE + "MM_Dash", root_motion=False),
    dict(name="Ultimate", key="R", kind=K.ACTION, cooldown=20.0, cancel=3.15, uninterruptible=True,
         clip=PACK + "CoolSwordV3/Manny_UE5/RootMotion/Attack/ComboAttack/Anim_CS3_ComboB_RM", root_motion=True),
]
DOUBLE_JUMP_CLIP = TEMPLATE + "MM_Jump"
# Recoveries of the three combo hits, in montage seconds.
COMBO_CANCEL_WINDOWS = [(0.66, 1.29), (2.49, 2.89), (3.45, 4.12)]

AL = unreal.AnimationLibrary
EAL = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
report = []


def key_named(name):
    key = unreal.Key()
    key.set_editor_property("key_name", name)
    return key


def make_input(spec, imc):
    path = "%s/IA_%s" % (ACTION_DIR, spec["name"])
    action = unreal.load_asset(path) if EAL.does_asset_exist(path) else None
    if action is None:
        action = tools.create_asset("IA_" + spec["name"], ACTION_DIR, unreal.InputAction, unreal.InputAction_Factory())
        EAL.save_asset(path, only_if_is_dirty=False)
        report.append("input: created IA_%s" % spec["name"])
    mapped = [str(m.get_editor_property("key").get_editor_property("key_name"))
              for m in imc.get_editor_property("default_key_mappings").get_editor_property("mappings")
              if m.get_editor_property("action") == action]
    if not mapped:
        imc.map_key(action, key_named(spec["key"]))
        mapped = [spec["key"]]
        report.append("input: mapped %s to IA_%s" % (spec["key"], spec["name"]))
    spec["keys"] = mapped
    return action


def make_clip(name, source, root_motion):
    """The clip a montage is built from: the pack's own, or a copy with root motion on."""
    if not root_motion:
        clip = unreal.load_asset(source)
        if not clip:
            raise RuntimeError("missing clip " + source)
        return clip
    path = "%s/AS_Sword_%s" % (ABILITY_DIR, name)
    if not EAL.does_asset_exist(path):
        if not EAL.duplicate_asset(source, path):
            raise RuntimeError("could not copy %s" % source)
        report.append("clip: copied %s to AS_Sword_%s" % (source.rsplit("/", 1)[1], name))
    clip = unreal.load_asset(path)
    if not AL.is_root_motion_enabled(clip):
        AL.set_root_motion_enabled(clip, True)
        EAL.save_asset(path, only_if_is_dirty=False)
    return clip


def make_montage(name, clip, cancel_from, blend_in=0.12, blend_out=0.2):
    path = "%s/AM_Sword_%s" % (ABILITY_DIR, name)
    if EAL.does_asset_exist(path):
        montage = unreal.load_asset(path)
    else:
        factory = unreal.AnimMontageFactory()
        factory.set_editor_property("source_animation", clip)
        factory.set_editor_property("target_skeleton", clip.get_editor_property("skeleton"))
        montage = tools.create_asset("AM_Sword_" + name, ABILITY_DIR, unreal.AnimMontage, factory)
        if not montage:
            raise RuntimeError("could not create montage for " + name)
        for prop, seconds in (("blend_in", blend_in), ("blend_out", blend_out)):
            blend = montage.get_editor_property(prop)
            blend.set_editor_property("blend_time", seconds)
            montage.set_editor_property(prop, blend)
        report.append("montage: created AM_Sword_%s from %s (%.2f s)" % (name, clip.get_name(), montage.get_play_length()))
    add_cancel_windows(montage, [(cancel_from, montage.get_play_length() - 0.02)] if cancel_from is not None else [])
    EAL.save_asset(path, only_if_is_dirty=False)
    return montage


def add_cancel_windows(montage, windows):
    if not windows:
        return
    if CANCEL_TRACK in [str(t) for t in AL.get_animation_notify_track_names(montage)]:
        report.append("montage: %s already has a Cancel track, left as it is" % montage.get_name())
        return
    AL.add_animation_notify_track(montage, CANCEL_TRACK)
    for start, end in windows:
        AL.add_animation_notify_state_event(montage, CANCEL_TRACK, start, end - start, unreal.SwordCancelWindowNotifyState)
    report.append("montage: %s cancel windows %s" % (montage.get_name(), ", ".join("%.2f-%.2f" % w for w in windows)))


def wire_component(rows, double_jump):
    bp = unreal.load_asset(BLUEPRINT)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    handles = sds.k2_gather_subobject_data_for_blueprint(bp)
    component = None
    for handle in handles:
        obj = lib.get_object(sds.k2_find_subobject_data_from_handle(handle))
        if obj and isinstance(obj, unreal.SwordAbilityComponent):
            component = obj
    if component is None:
        params = unreal.AddNewSubobjectParams(parent_handle=handles[0], new_class=unreal.SwordAbilityComponent,
                                              blueprint_context=bp)
        new_handle, fail_reason = sds.add_new_subobject(params)
        if not lib.is_handle_valid(new_handle):
            raise RuntimeError("could not add the component: %s" % fail_reason)
        sds.rename_subobject(new_handle, unreal.Text("SwordAbilities"))
        component = lib.get_object(sds.k2_find_subobject_data_from_handle(new_handle))
        report.append("blueprint: added the SwordAbilities component")
    if len(component.get_editor_property("abilities")) == 0:
        component.set_editor_property("abilities", rows)
        component.set_editor_property("double_jump_montage", double_jump)
        report.append("blueprint: filled in %d abilities" % len(rows))
    else:
        report.append("blueprint: SwordAbilities already has abilities, left as they are")
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    EAL.save_asset(BLUEPRINT, only_if_is_dirty=False)
    for a in component.get_editor_property("abilities"):
        report.append("  ability %-9s input=%s montage=%s kind=%s cooldown=%.1f air=%s interrupts=%s uninterruptible=%s root_motion_scale=%.2f" % (
            a.name, a.input.get_name() if a.input else None, a.montage.get_name() if a.montage else None,
            a.kind.name, a.cooldown, a.allow_in_air, a.interrupts_actions, a.uninterruptible, a.root_motion_scale))
    report.append("  max_jumps=%d air_control=%.2f double_jump=%s" % (
        component.get_editor_property("max_jumps"), component.get_editor_property("air_control"),
        component.get_editor_property("double_jump_montage").get_name()))


def main():
    if not EAL.does_directory_exist(ABILITY_DIR):
        EAL.make_directory(ABILITY_DIR)
    imc = unreal.load_asset(IMC)
    rows = []
    for spec in ABILITIES:
        action = make_input(spec, imc)
        montage = make_montage(spec["name"], make_clip(spec["name"], spec["clip"], spec["root_motion"]), spec["cancel"],
                               blend_in=0.15 if spec["kind"] == K.HOLD else 0.12)
        row = unreal.SwordAbility()
        row.set_editor_property("name", spec["name"])
        row.set_editor_property("input", action)
        row.set_editor_property("montage", montage)
        row.set_editor_property("kind", spec["kind"])
        row.set_editor_property("cooldown", spec["cooldown"])
        row.set_editor_property("allow_in_air", spec.get("air", False))
        row.set_editor_property("interrupts_actions", spec.get("interrupts", False))
        row.set_editor_property("uninterruptible", spec.get("uninterruptible", False))
        row.set_editor_property("root_motion_scale", spec.get("scale", 1.0))
        rows.append(row)
        report.append("key %-16s -> %s" % (", ".join(spec["keys"]), spec["name"]))
    EAL.save_asset(IMC, only_if_is_dirty=False)
    double_jump = make_montage("DoubleJump", make_clip("DoubleJump", DOUBLE_JUMP_CLIP, False), None, blend_in=0.08, blend_out=0.2)

    combo = unreal.load_asset(COMBO)
    add_cancel_windows(combo, COMBO_CANCEL_WINDOWS)
    EAL.save_asset(COMBO, only_if_is_dirty=False)

    wire_component(rows, double_jump)


try:
    main()
except Exception:  # noqa: BLE001
    report.append("FAILED\n" + traceback.format_exc())

with open(__file__.replace(".py", ".result.txt"), "w", encoding="utf-8") as f:
    f.write("\n".join(report) + "\n")
