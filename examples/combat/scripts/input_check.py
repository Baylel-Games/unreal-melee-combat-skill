"""Checks that the real keyboard and mouse path is live for every player.

  UnrealEditor.exe <Project.uproject> -ExecCmds="py <this file, forward slashes>" -RenderOffscreen -unattended -nosplash

The other tests call movement and abilities directly, so they pass even when no key is mapped.
This one starts a hosted two-player session and asks each player's input system how many keys are
really mapped to each action through the active mapping contexts. Any 0 means that control is dead.
Run it from a copy in a folder whose path has no spaces; the result goes next to the file.
"""
import os
import traceback

import unreal

HERE = os.path.dirname(__file__).replace("\\", "/")
ACTIONS = ["IA_Move", "IA_MouseLook", "IA_Look", "IA_Jump", "IA_Block", "IA_SpecialQ", "IA_SpecialE", "IA_Dash", "IA_Ultimate"]
S = {"t": 0.0, "phase": "boot"}
LOG = []


def finish():
    unreal.unregister_slate_post_tick_callback(S["handle"])
    open(HERE + "/input_check.result.txt", "w").write("\n".join(LOG) + "\n")
    unreal.SystemLibrary.quit_editor()


def find(name):
    for folder in ("/Game/Input/Actions/", "/Game/Input/"):
        asset = unreal.load_asset(folder + name)
        if asset:
            return asset
    return None


def step(dt):
    S["t"] += min(dt, 0.05)
    if S["phase"] == "boot":
        if S["t"] > 6.0:
            unreal.SwordAssetTools.start_hosted_play_session(2)
            S["phase"] = "wait"
        return
    worlds = list(unreal.SwordAssetTools.get_play_worlds())
    if S["t"] < 16.0 or len(worlds) < 2:
        if S["t"] > 60.0:
            LOG.append("no two-player session"); finish()
        return
    dead = 0
    for world in worlds:
        pawn = unreal.GameplayStatics.get_player_pawn(world, 0)
        pc = unreal.GameplayStatics.get_player_controller(world, 0)
        who = "host" if unreal.SystemLibrary.is_server(world) else "joiner"
        if not pawn or not pc:
            LOG.append("%s: no pawn or controller" % who); dead += 1
            continue
        comp = pawn.get_component_by_class(unreal.SwordAbilityComponent)
        counts = []
        for name in ACTIONS:
            action = find(name)
            n = comp.count_keys_mapped_to(action) if (comp and action) else -1
            counts.append("%s=%d" % (name, n))
            # IA_Look is the gamepad stick; with no gamepad mapping context it may be 1 or 0
            dead += 1 if n <= 0 and name != "IA_Look" else 0
        LOG.append("%s: controller %s, character %s, mesh %s" % (who, pc.get_class().get_name(), pawn.get_class().get_name(),
                                                                pawn.mesh.get_skeletal_mesh_asset().get_name()))
        LOG.append("   keys mapped: " + ", ".join(counts))
    LOG.append("RESULT: %s" % ("all controls are mapped" if dead == 0 else "%d controls are dead" % dead))
    finish()


def tick(dt):
    try:
        step(dt)
    except Exception:
        LOG.append(traceback.format_exc())
        finish()


S["handle"] = unreal.register_slate_post_tick_callback(tick)
