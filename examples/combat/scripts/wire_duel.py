"""Sets the character up for a networked duel. Safe to rerun; run with the editor closed:

  UnrealEditor-Cmd.exe <Project.uproject> -ExecutePythonScript=<this file, forward slashes>
      -unattended -nosplash -nullrhi

1. The character Blueprint gets two components:
   - SwordNetMontage (C++ USwordNetMontageComponent): shows this player's attack and ability
     animations to everyone else, through the server.
   - SwordHealth (C++ USwordHealthComponent): health decided by the server, block reduction, hit
     reactions, knock-out and respawn, and a health bar over the head.
2. Damage per attack, set on the hit-detection windows (Sword Trace notifies) of each montage.
3. An attack montage that has no hit-detection window yet can be given one (EXTRA_WINDOWS).
4. The open level gets a second PlayerStart so two players do not spawn on top of each other.

To play two players on one machine: in the editor, open the Play menu (the three dots next to
Play), set Number of Players to 2 and Net Mode to "Play As Listen Server", then press Play.
"""
import traceback

import unreal

BLUEPRINT = "/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter"
MAX_HEALTH = 100.0
# Plain fallback reactions, used when the directional table (wire_hitreact.py) has no match.
HIT_REACTIONS = []              # montage paths, for example "/Game/YourPack/Hits/AM_Hit01"
# montage -> damage of each hit-detection window, in order of time
DAMAGE = {
    "/Game/ThirdPerson/Animations/AM_SwordV1_Combo": [8.0, 8.0, 14.0],
    "/Game/ThirdPerson/Animations/Abilities/AM_Sword_SpecialQ": [18.0],
}
# A montage without a window: where to add one. bone=None traces the sword; a bone name traces a
# fist or foot. The times are yours to place: watch the clip, or start from a guess and drag the
# notify in the montage editor (track "VFX").
EXTRA_WINDOWS = {
    # "/Game/ThirdPerson/Animations/Abilities/AM_Sword_SpecialE": dict(bone="hand_r", start=0.75, end=1.30, radius=32.0, damage=22.0),
}
IMPACT_EFFECT = None            # a Niagara system path, or None
SECOND_START = (unreal.Vector(700.0, 0.0, 302.0), unreal.Rotator(roll=0.0, pitch=0.0, yaw=180.0))

AL = unreal.AnimationLibrary
EAL = unreal.EditorAssetLibrary
report = []


def add_component(bp, sds, lib, cls, name):
    handles = sds.k2_gather_subobject_data_for_blueprint(bp)
    for handle in handles:
        obj = lib.get_object(sds.k2_find_subobject_data_from_handle(handle))
        if obj and isinstance(obj, cls):
            return obj
    params = unreal.AddNewSubobjectParams()
    params.set_editor_property("parent_handle", handles[0])
    params.set_editor_property("new_class", cls)
    params.set_editor_property("blueprint_context", bp)
    handle, reason = sds.add_new_subobject(params)
    if not lib.is_handle_valid(handle):
        raise RuntimeError("could not add %s: %s" % (name, reason))
    sds.rename_subobject(handle, unreal.Text(name))
    report.append("added component " + name)
    return lib.get_object(sds.k2_find_subobject_data_from_handle(handle))


def traces(montage):
    out = []
    for ev in AL.get_animation_notify_events(montage):
        state = ev.get_editor_property("notify_state_class")
        if state and isinstance(state, unreal.SwordTraceNotifyState):
            out.append((AL.get_anim_notify_event_trigger_time(ev), state))
    return [s for _, s in sorted(out, key=lambda p: p[0])]


def main():
    bp = unreal.load_asset(BLUEPRINT)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    add_component(bp, sds, lib, unreal.SwordNetMontageComponent, "SwordNetMontage")
    health = add_component(bp, sds, lib, unreal.SwordHealthComponent, "SwordHealth")
    reactions = [m for m in (unreal.load_asset(p) for p in HIT_REACTIONS) if m]
    if reactions:
        health.set_editor_property("hit_reactions", reactions)
    health.set_editor_property("max_health", MAX_HEALTH)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    EAL.save_asset(BLUEPRINT, only_if_is_dirty=False)
    report.append("health %.0f, fallback hit reactions %s" % (MAX_HEALTH, [m.get_name() for m in reactions]))

    for path, spec in EXTRA_WINDOWS.items():
        montage = unreal.load_asset(path)
        if montage and not traces(montage):
            if "VFX" not in [str(t) for t in AL.get_animation_notify_track_names(montage)]:
                AL.add_animation_notify_track(montage, "VFX")
            state = AL.add_animation_notify_state_event(montage, "VFX", spec["start"], spec["end"] - spec["start"], unreal.SwordTraceNotifyState)
            if spec.get("bone"):
                state.set_editor_property("fist_bone", spec["bone"])
                state.set_editor_property("blade_radius", spec.get("radius", 16.0))
            if IMPACT_EFFECT:
                state.set_editor_property("impact_effect", unreal.load_asset(IMPACT_EFFECT))
            EAL.save_asset(path, only_if_is_dirty=False)
            report.append("%s: added a hit window %.2f-%.2f" % (montage.get_name(), spec["start"], spec["end"]))
        if montage:
            DAMAGE[path] = [spec["damage"]]
    for path, values in DAMAGE.items():
        montage = unreal.load_asset(path)
        states = traces(montage) if montage else []
        for state, value in zip(states, values):
            state.set_editor_property("damage", value)
        if montage:
            EAL.save_asset(path, only_if_is_dirty=False)
        report.append("%s: damage %s on %d windows%s" % (path.split("/")[-1], values, len(states),
                                                        "" if len(states) == len(values) else "  <-- counts differ"))

    starts = [a for a in unreal.EditorLevelLibrary.get_all_level_actors() if isinstance(a, unreal.PlayerStart)]
    if len(starts) < 2:
        actor = unreal.EditorLevelLibrary.spawn_actor_from_class(unreal.PlayerStart, SECOND_START[0], SECOND_START[1])
        saved = unreal.EditorLevelLibrary.save_current_level()
        report.append("added a second PlayerStart %s (level saved: %s)" % (actor.get_name() if actor else None, saved))
    else:
        report.append("level already has %d PlayerStarts" % len(starts))


try:
    main()
except Exception:  # noqa: BLE001
    report.append("FAILED\n" + traceback.format_exc())

with open(__file__.replace(".py", ".result.txt"), "w", encoding="utf-8") as f:
    f.write("\n".join(report) + "\n")
