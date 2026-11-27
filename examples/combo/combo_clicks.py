"""Play-session test of the combo: real clicks through the Blueprint's own input event.

  UnrealEditor.exe <Project.uproject> -ExecCmds="py <this file, forward slashes>" -RenderOffscreen -unattended -nosplash

Starts play in the editor, runs each scenario, writes what sections played to OUT, then quits.
Set OUT, MONTAGE and CLICK (the input event's function name: search the Blueprint .uasset for
"InpActEvt_") for the project. Holding a move key is simulated by calling the Blueprint's own
move-cancel function every tick.
"""
import traceback

import unreal

OUT = "C:/path/to/combo_clicks.txt"      # where the results go: set this
MONTAGE = "/Game/ThirdPerson/Animations/AM_SwordV1_Combo"
CLICK = "InpActEvt_LeftMouseButton_K2Node_InputKeyEvent_0"
out = open(OUT, "w", encoding="utf-8")
S = {"t": 0.0, "phase": "boot", "mark": 0.0, "handle": None}

# name, hold move?, montage times to click at, aim yaw change at start
SCENARIOS = [
    ("timed clicks in the windows, move held", True, [0.56, 2.32], 120.0),
    ("clicks 0.15 s before each window, move held", True, [0.30, 2.00], -90.0),
    ("clicks 0.15 s before each window, standing", False, [0.30, 2.00], 0.0),
    ("no click, move held", True, [], 0.0),
    ("one click far too early (0.10)", False, [0.10], 0.0),
    ("one late click (0.80, in recovery)", False, [0.80], 0.0),
    ("double click in the first window", False, [0.50, 0.56], 0.0),
    ("three fast clicks at the start", False, [0.03, 0.08, 0.13], 0.0),
    ("mashing every 0.15 s", False, [0.15 * n for n in range(1, 30)], 0.0),
]


def log(*a):
    out.write(" ".join(str(x) for x in a) + "\n")
    out.flush()


def finish():
    unreal.unregister_slate_post_tick_callback(S["handle"])
    try:
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
    except Exception:
        pass
    out.close()
    unreal.SystemLibrary.quit_editor()


def go(phase):
    S["phase"], S["mark"] = phase, S["t"]


def click(pawn):
    key = unreal.Key()
    key.set_editor_property("key_name", "LeftMouseButton")
    pawn.call_method(CLICK, (key,))


def step(dt):
    S["t"] += dt
    age = S["t"] - S["mark"]
    if S["phase"] == "boot":
        if S["t"] > 6.0:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            go("wait_pawn")
        return
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
    pawn = unreal.GameplayStatics.get_player_pawn(world, 0) if world else None
    if S["phase"] == "wait_pawn":
        if pawn and pawn.mesh.get_anim_instance():
            go("settle")
        elif age > 40:
            log("no pawn"); finish()
        return
    anim, pc, m = pawn.mesh.get_anim_instance(), pawn.get_controller(), unreal.load_asset(MONTAGE)
    if S["phase"] == "settle" and age > 2.0:
        S["i"] = -1
        go("next")
    elif S["phase"] == "next" and age > 0.8:
        S["i"] += 1
        if S["i"] >= len(SCENARIOS):
            finish(); return
        name, hold, clicks, turn = SCENARIOS[S["i"]]
        rot = pc.get_control_rotation()
        rot.yaw = pawn.get_actor_rotation().yaw + turn
        pc.set_control_rotation(rot)
        S.update(clicks=list(clicks), sections=[], yaws=[], n=0)
        log("SCENARIO %s (pawn yaw %.0f, aim yaw %.0f)" % (name, pawn.get_actor_rotation().yaw, rot.yaw))
        click(pawn)
        if not anim.montage_is_playing(m):
            log("   the opening click did not start the montage"); finish(); return
        go("run")
    elif S["phase"] == "run":
        name, hold, clicks, turn = SCENARIOS[S["i"]]
        active = anim.montage_is_active(m)
        pos = anim.montage_get_position(m)
        if active:
            sec = str(anim.montage_get_current_section(m))
            if not S["sections"] or S["sections"][-1][0] != sec:
                S["sections"].append([sec, pos, pos])
                S["yaws"].append(None)
            S["sections"][-1][2] = pos
            if pos - S["sections"][-1][1] > 0.3 and S["yaws"][-1] is None:
                S["yaws"][-1] = pawn.get_actor_rotation().yaw
            if S["clicks"] and pos >= S["clicks"][0]:
                while S["clicks"] and pos >= S["clicks"][0]:
                    S["clicks"].pop(0)
                click(pawn)
                S["n"] += 1
                if len(clicks) < 6:
                    log("   click at %.3f in %s" % (pos, sec))
            if hold:
                pawn.call_method("TryLeaveSwordRecovery", (1.0,))
        if not active or age > 8:
            log("   %d clicks; played: " % S["n"] + ", ".join("%s %.2f-%.2f" % (s, a, b) for s, a, b in S["sections"]))
            log("   yaw 0.3 s into each section: " + ", ".join("-" if y is None else "%.0f" % y for y in S["yaws"]))
            go("next")


def tick(dt):
    try:
        step(dt)
    except Exception:
        log(traceback.format_exc())
        finish()


S["handle"] = unreal.register_slate_post_tick_callback(tick)
