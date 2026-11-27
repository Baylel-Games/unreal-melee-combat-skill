"""Play-session test of the abilities: presses each input action and records what played.

  UnrealEditor.exe <Project.uproject> -ExecCmds="py <this file, forward slashes>" -RenderOffscreen -unattended -nosplash

Ability buttons go through Enhanced Input (the component's own input injection), so the real
bindings are exercised. Attack clicks call the Blueprint's left-mouse event. Results go next to
OUT: for each scenario, a timeline of what was playing. Run it from a path without spaces; the
-ExecCmds quoting breaks on one.
"""
import traceback

import unreal

OUT = "C:/path/to/ability_test.result.txt"      # where the results go: set this (a path without spaces)
COMBO = "/Game/ThirdPerson/Animations/AM_SwordV1_Combo"
CLICK = "InpActEvt_LeftMouseButton_K2Node_InputKeyEvent_0"
out = open(OUT, "w", encoding="utf-8")
S = {"t": 0.0, "phase": "boot", "mark": 0.0, "handle": None, "move": None, "idle": 0.0}


def tap(name, t, hold=0.1):
    return [(t, ("input", name, True)), (t + hold, ("input", name, False))]


def click(t):
    return [(t, ("click",))]


def jump(t):
    return [(t, ("jump", True)), (t + 0.15, ("jump", False))]


# name, steps [(time, action)], how long to watch
SCENARIOS = [
    ("Q", tap("SpecialQ", 0), 2.0),
    ("Q, then Q again at 1.6 (cooldown is 3 s)", tap("SpecialQ", 0) + tap("SpecialQ", 1.6), 2.6),
    ("E", tap("SpecialE", 0), 2.7),
    ("R, then Shift at 1.0 and a click at 1.5", tap("Ultimate", 0) + tap("Dash", 1.0) + click(1.5), 4.6),
    ("Shift, no direction held", tap("Dash", 0), 1.4),
    ("Shift while pushing right", [(0, ("move", "right"))] + tap("Dash", 0.2) + [(0.6, ("move", None))], 1.5),
    ("Q, then Shift at 0.3", tap("SpecialQ", 0) + tap("Dash", 0.3), 1.8),
    ("Shift, then Q at 0.1 (too early to be remembered)", tap("Dash", 0) + tap("SpecialQ", 0.1), 2.2),
    ("Shift, then Q at 0.3 (remembered until the dash opens)", tap("Dash", 0) + tap("SpecialQ", 0.3), 2.4),
    ("Block held for 1.2 s", tap("Block", 0, hold=1.2), 2.0),
    ("Block held, click at 0.5", tap("Block", 0, hold=1.5) + click(0.5), 2.4),
    ("Q, click at 0.2 (committed, too early)", tap("SpecialQ", 0) + click(0.2), 2.2),
    ("Q, click at 0.7 (just before it opens)", tap("SpecialQ", 0) + click(0.7), 2.4),
    ("Click, Shift at 0.3, click at 1.6", click(0) + tap("Dash", 0.3) + click(1.6), 3.4),
    ("Click, Q at 0.3 (waits for the combo window)", click(0) + tap("SpecialQ", 0.3), 2.2),
    ("Click, Q at 0.05 (too early)", click(0) + tap("SpecialQ", 0.05), 1.8),
    ("Jump, jump again at 0.35", jump(0) + jump(0.35), 2.0),
    ("Jump once (for comparison)", jump(0), 1.6),
    ("Jump, Q at 0.3 (not allowed in the air)", jump(0) + tap("SpecialQ", 0.3), 1.8),
    ("Jump, Shift at 0.3 (air dash)", jump(0) + tap("Dash", 0.3), 1.9),
    ("Q with a move key held throughout", [(0, ("move", "forward"))] + tap("SpecialQ", 0) + [(1.6, ("move", None))], 1.9),
    ("Q, jump at 0.3 (committed)", tap("SpecialQ", 0) + jump(0.3), 1.8),
    ("Combo: clicks at 0, 0.56 and 1.65 (inside each window)", click(0) + click(0.56) + click(1.65), 4.0),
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


def do(action, pawn, comp):
    kind = action[0]
    if kind == "input":
        comp.inject_ability_input(action[1], action[2])
    elif kind == "click":
        key = unreal.Key()
        key.set_editor_property("key_name", "LeftMouseButton")
        pawn.call_method(CLICK, (key,))
    elif kind == "jump":
        pawn.jump() if action[1] else pawn.stop_jumping()
    elif kind == "move":
        S["move"] = None if action[1] is None else (pawn.get_actor_right_vector() if action[1] == "right" else pawn.get_actor_forward_vector())


def playing(anim, comp, combo):
    active = str(comp.get_active_ability())
    if active != "None":
        return active
    montage = anim.get_current_active_montage()
    if not montage:
        return "-"
    return str(anim.montage_get_current_section(combo)) if montage == combo else montage.get_name()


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
    anim, combo = pawn.mesh.get_anim_instance(), unreal.load_asset(COMBO)
    comp = pawn.get_component_by_class(unreal.SwordAbilityComponent)
    move = pawn.character_movement
    if S["move"]:
        pawn.add_movement_input(S["move"], 1.0)

    if S["phase"] == "settle" and age > 2.0:
        log("character: jump_max_count=%d air_control=%.2f component=%s" % (
            pawn.get_editor_property("jump_max_count"), move.get_editor_property("air_control"), comp.get_name() if comp else None))
        if not comp:
            finish(); return
        S["i"] = -1
        go("rest")
    elif S["phase"] == "rest":
        # wait until nothing is playing and the character is on the ground
        busy = playing(anim, comp, combo) != "-" or move.is_falling()
        S["idle"] = 0.0 if busy else S["idle"] + dt
        if S["idle"] > 0.6 or age > 8:
            S["i"] += 1
            if S["i"] >= len(SCENARIOS):
                finish(); return
            name, steps, watch = SCENARIOS[S["i"]]
            comp.reset_cooldowns()
            # every scenario starts from the same spot, facing the same way as the camera
            S.setdefault("home", (pawn.get_actor_location(), pawn.get_actor_rotation()))
            pawn.set_actor_location_and_rotation(S["home"][0], S["home"][1], False, True)
            pawn.get_controller().set_control_rotation(S["home"][1])
            S.update(steps=sorted(steps, key=lambda s: s[0]), timeline=[], start=pawn.get_actor_location(),
                     yaw=pawn.get_actor_rotation().yaw, top=0.0, jumps=0, blocked=False, idle=0.0, move=None)
            log("SCENARIO", name)
            go("run")
    if S["phase"] == "run":
        name, steps, watch = SCENARIOS[S["i"]]
        age = S["t"] - S["mark"]
        while S["steps"] and age >= S["steps"][0][0]:
            do(S["steps"].pop(0)[1], pawn, comp)
        now = playing(anim, comp, combo)
        if not S["timeline"] or S["timeline"][-1][0] != now:
            S["timeline"].append([now, age])
        loc = pawn.get_actor_location()
        S["top"] = max(S["top"], loc.z - S["start"].z)
        S["jumps"] = max(S["jumps"], pawn.get_editor_property("jump_current_count"))
        S["blocked"] = S["blocked"] or comp.is_blocking()
        if age >= watch:
            for a in SCENARIOS[S["i"]][1]:
                if a[1][0] == "input":
                    comp.inject_ability_input(a[1][1], False)
            S["move"] = None
            flat = unreal.Vector(loc.x - S["start"].x, loc.y - S["start"].y, 0.0)
            log("   played: " + ", ".join("%s @%.2f" % (n, t) for n, t in S["timeline"]))
            log("   moved %.0f cm, rose %.0f cm, jumps %d, turned %.0f deg, blocking seen: %s" % (
                flat.length(), S["top"], S["jumps"],
                (pawn.get_actor_rotation().yaw - S["yaw"] + 180.0) % 360.0 - 180.0, S["blocked"]))
            go("rest")


def tick(dt):
    try:
        step(dt)
    except Exception:
        log(traceback.format_exc())
        finish()


S["handle"] = unreal.register_slate_post_tick_callback(tick)
