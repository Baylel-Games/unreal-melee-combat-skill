"""Play-session test of the abilities and movement: presses inputs and records what happened.

  UnrealEditor.exe <Project.uproject> -ExecCmds="py <this file, forward slashes>" -RenderOffscreen -unattended -nosplash

Run it from a copy in a folder whose path has no spaces: the -ExecCmds quoting breaks on one.

Ability buttons go through Enhanced Input (the component's own input injection), so the real
bindings are exercised. Attack clicks call the Blueprint's left-mouse event. Movement keys are
simulated with AddMovementInput, which is what the Blueprint's Move graph calls. Results go next
to this file as ability_test.result.txt: for each scenario a timeline of what was playing, and
how the character moved. Scenarios with a "shot" step also save a picture next to the results.
"""
import os
import traceback

import unreal

HERE = os.path.dirname(__file__).replace("\\", "/") if "__file__" in globals() else "."
OUT = HERE + "/ability_test.result.txt"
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


def push(direction, t, until):
    return [(t, ("move", direction)), (until, ("move", None))]


def shot(name, t):
    return [(t, ("shot", name))]


# name, steps [(seconds since the scenario began, action)], how long to watch
SCENARIOS = [
    # movement and facing
    ("Push forward (W) for 1 s", push("forward", 0, 1.0), 1.3),
    ("Push back (S) for 1 s", push("back", 0, 1.0) + shot("strafe_back", 0.7), 1.3),
    ("Push left (A) for 1 s", push("left", 0, 1.0) + shot("strafe_left", 0.7), 1.3),
    ("Push right (D) for 1 s", push("right", 0, 1.0), 1.3),
    ("Push left (A) for 2.5 s (leg cycles)", push("left", 0, 2.5), 2.8),
    ("Push forward (W) for 2 s (leg cycles)", push("forward", 0, 2.0), 2.3),
    ("Camera turns 90 degrees, no keys", [(0, ("look", 90.0))], 1.0),
    ("Camera turns 90 degrees, then push forward", [(0, ("look", 90.0))] + push("forward", 0.4, 1.0), 1.3),
    ("Camera turns 90 degrees, then block", [(0, ("look", 90.0))] + tap("Block", 0.4, hold=0.8), 1.6),
    ("Camera turns 90 degrees while pushing left", push("left", 0, 1.2) + [(0.3, ("look", 90.0))], 1.5),
    # block
    ("Block held, standing", tap("Block", 0, hold=1.2) + shot("block_stand", 0.8), 2.0),
    ("Block held while pushing forward", tap("Block", 0, hold=3.8) + push("forward", 0.2, 3.7) + shot("block_walk", 1.0), 4.4),
    ("Block held while pushing left", tap("Block", 0, hold=3.8) + push("left", 0.2, 3.7), 4.4),
    ("Block held while pushing back", tap("Block", 0, hold=3.8) + push("back", 0.2, 3.7), 4.4),
    ("Push forward for 1 s again (speed back to normal)", push("forward", 0, 1.0), 1.3),
    ("Block held, click at 0.5", tap("Block", 0, hold=1.5) + click(0.5), 2.4),
    ("Block held, jump at 0.5", tap("Block", 0, hold=1.2) + jump(0.5), 1.8),
    # jumps
    ("Jump, no keys", jump(0), 1.6),
    ("Jump while pushing left (A + Space)", push("left", 0, 1.2) + jump(0.3) + shot("jump_left", 0.6), 1.9),
    ("Jump while pushing right (D + Space)", push("right", 0, 1.2) + jump(0.3) + shot("jump_right", 0.6), 1.9),
    ("Jump while pushing forward", push("forward", 0, 1.2) + jump(0.3), 1.9),
    ("Jump while pushing forward, click at 0.45 (attack mid-air)", push("forward", 0, 1.2) + jump(0.3) + click(0.45), 1.9),
    ("Jump, click at 0.15, then push left from 0.3 (steer during an air attack)", jump(0) + click(0.15) + push("left", 0.3, 1.0), 1.9),
    ("Jump, jump again at 0.35", jump(0) + jump(0.35), 2.0),
    ("Jump left, then jump again right", push("left", 0, 0.5) + jump(0.2) + push("right", 0.5, 1.2) + jump(0.6), 2.2),
    ("Jump, Q at 0.3 (not allowed in the air)", jump(0) + tap("SpecialQ", 0.3), 1.8),
    ("Jump, Shift at 0.3 (air dash)", jump(0) + tap("Dash", 0.3), 1.9),
    # abilities
    ("Q", tap("SpecialQ", 0), 2.0),
    ("Q, then Q again at 1.6 (cooldown is 3 s)", tap("SpecialQ", 0) + tap("SpecialQ", 1.6), 2.6),
    ("E", tap("SpecialE", 0), 2.7),
    ("R, then Shift at 1.0 and a click at 1.5", tap("Ultimate", 0) + tap("Dash", 1.0) + click(1.5), 4.6),
    ("Shift, no direction held", tap("Dash", 0) + shot("dash_gust", 0.16), 1.6),
    ("Shift while pushing right", push("right", 0, 0.6) + tap("Dash", 0.2), 1.8),
    ("Shift while pushing back", push("back", 0, 0.6) + tap("Dash", 0.2), 1.8),
    ("Q, then Shift at 0.3", tap("SpecialQ", 0) + tap("Dash", 0.3), 1.8),
    ("Shift, then Q at 0.1 (too early to be remembered)", tap("Dash", 0) + tap("SpecialQ", 0.1), 2.2),
    ("Shift, then Q at 0.3 (remembered until the dash opens)", tap("Dash", 0) + tap("SpecialQ", 0.3), 2.4),
    ("Q, click at 0.2 (committed, too early)", tap("SpecialQ", 0) + click(0.2), 2.2),
    ("Q, click at 0.7 (just before it opens)", tap("SpecialQ", 0) + click(0.7), 2.4),
    ("Click, Shift at 0.3, click at 1.6", click(0) + tap("Dash", 0.3) + click(1.6), 3.4),
    ("Click, Q at 0.3 (waits for the combo window)", click(0) + tap("SpecialQ", 0.3), 2.2),
    ("Click, Q at 0.05 (too early)", click(0) + tap("SpecialQ", 0.05), 1.8),
    ("Q with a move key held throughout", push("forward", 0, 1.6) + tap("SpecialQ", 0), 1.9),
    ("Q, jump at 0.3 (committed)", tap("SpecialQ", 0) + jump(0.3), 1.8),
    ("Combo: clicks at 0, 0.56 and 1.65 (inside each window)", click(0) + click(0.56) + click(1.65), 4.0),
    ("Combo with the camera turned 90 degrees before each hit", click(0) + [(0.3, ("look", 90.0))] + click(0.56) + click(1.65), 4.0),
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


def turn(a, b):
    return (b - a + 180.0) % 360.0 - 180.0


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
        # a key is relative to the camera, like the Blueprint's Move graph
        S["move"] = action[1]
    elif kind == "look":
        pc = pawn.get_controller()
        rot = pc.get_control_rotation()
        rot.yaw += action[1]
        pc.set_control_rotation(rot)
    elif kind == "shot":
        try:
            unreal.AutomationLibrary.take_high_res_screenshot(960, 540, "%s/shot_%s.png" % (HERE, action[1]))
        except Exception as e:  # noqa: BLE001
            log("   screenshot failed:", e)


def playing(anim, comp, combo):
    active = str(comp.get_active_ability())
    montage = anim.get_current_active_montage()
    if montage == combo:
        return str(anim.montage_get_current_section(combo))
    if active != "None":
        return active
    return montage.get_name() if montage else "-"


def step(dt):
    # a hitch (the first screenshot compiles shaders) must not eat a scenario's time
    dt = min(dt, 0.05)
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
        yaw = unreal.Rotator(roll=0.0, pitch=0.0, yaw=pawn.get_controller().get_control_rotation().yaw)
        fwd, right = yaw.get_forward_vector(), yaw.get_right_vector()
        pawn.add_movement_input({"forward": fwd, "back": fwd * -1.0, "right": right, "left": right * -1.0}[S["move"]], 1.0)

    if S["phase"] == "settle" and age > 0.5 and "warm" not in S:
        S["warm"] = True
        do(("shot", "warmup"), pawn, comp)
    if S["phase"] == "settle" and age > 4.0:
        log("character: jump_max_count=%d air_control=%.2f orient_to_movement=%s controller_desired_rotation=%s walk_speed=%.0f" % (
            pawn.get_editor_property("jump_max_count"), move.get_editor_property("air_control"),
            move.get_editor_property("orient_rotation_to_movement"), move.get_editor_property("use_controller_desired_rotation"),
            move.get_editor_property("max_walk_speed")))
        if not comp:
            log("no SwordAbilities component"); finish(); return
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
                     yaw=pawn.get_actor_rotation().yaw, top=0.0, jumps=0, blocked=False, idle=0.0, move=None,
                     lean=[0.0, 0.0], fastest=0.0, lead=None, crossings=[], fov=0.0)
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
        if move.is_falling():
            S["air"] = S.get("air", 0.0) + dt
        S["jumps"] = max(S["jumps"], pawn.get_editor_property("jump_current_count"))
        S["blocked"] = S["blocked"] or comp.is_blocking()
        cam = pawn.get_component_by_class(unreal.CameraComponent)
        S["fov"] = max(S["fov"], cam.field_of_view if cam else 0.0)
        vel = pawn.get_velocity()
        S["fastest"] = max(S["fastest"], (vel.x ** 2 + vel.y ** 2) ** 0.5)
        # how far the head sits to the character's right of its feet (negative = leaning left)
        head = pawn.mesh.get_socket_location("head")
        side = (head - loc).dot(pawn.get_actor_right_vector())
        S["lean"] = [min(S["lean"][0], side), max(S["lean"][1], side)]
        # leg cycles: each time the left foot passes the right one in the direction of travel
        speed = (vel.x ** 2 + vel.y ** 2) ** 0.5
        if speed > 50.0 and not move.is_falling():
            along = unreal.Vector(vel.x / speed, vel.y / speed, 0.0)
            lead = (pawn.mesh.get_socket_location("foot_l") - pawn.mesh.get_socket_location("foot_r")).dot(along)
            if S["lead"] is not None and S["lead"] <= 0.0 < lead:
                S["crossings"].append((age, loc))
            S["lead"] = lead
        else:
            S["lead"] = None
        if age >= watch:
            for a in SCENARIOS[S["i"]][1]:
                if a[1][0] == "input":
                    comp.inject_ability_input(a[1][1], False)
            S["move"] = None
            home_yaw = unreal.Rotator(roll=0.0, pitch=0.0, yaw=S["yaw"])
            delta = loc - S["start"]
            log("   played: " + ", ".join("%s @%.2f" % (n, t) for n, t in S["timeline"]))
            log("   moved %.0f cm forward, %.0f cm right; top speed %.0f; rose %.0f cm; jumps %d; body turned %.0f deg; camera turned %.0f deg" % (
                delta.dot(home_yaw.get_forward_vector()), delta.dot(home_yaw.get_right_vector()), S["fastest"], S["top"], S["jumps"],
                turn(S["yaw"], pawn.get_actor_rotation().yaw), turn(S["yaw"], pawn.get_controller().get_control_rotation().yaw)))
            log("   head offset left/right of feet: %.0f to %.0f cm; blocking seen: %s; widest camera view %.0f deg" % (
                S["lean"][0], S["lean"][1], S["blocked"], S["fov"]))
            if S.get("air", 0.0) > 0.0:
                log("   in the air for %.2f s" % S.pop("air"))
            if S["fastest"] > 50.0:
                c = S["crossings"]
                if len(c) >= 2:
                    seconds = (c[-1][0] - c[0][0]) / (len(c) - 1)
                    ground = (c[-1][1] - c[0][1]).length() / (len(c) - 1)
                    log("   legs: %d cycles seen, %.2f s and %.0f cm of ground per cycle" % (len(c) - 1, seconds, ground))
                else:
                    log("   legs: less than one full cycle seen while moving")
            go("rest")


def tick(dt):
    try:
        step(dt)
    except Exception:
        log(traceback.format_exc())
        finish()


S["handle"] = unreal.register_slate_post_tick_callback(tick)
