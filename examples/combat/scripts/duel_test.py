"""Two-player network test: one player hosts, one joins, both in this process.

  UnrealEditor.exe <Project.uproject> -ExecCmds="py <this file, forward slashes>" -RenderOffscreen -unattended -nosplash

Run it from a copy in a folder whose path has no spaces. Results go next to the file as
duel_test.result.txt. It drives each player through that player's own world (real input for
abilities, the Blueprint's click event for attacks) and reads the result from BOTH worlds, so it
shows what the server decided and what the other player sees.
"""
import math
import os
import traceback

import unreal

HERE = os.path.dirname(__file__).replace("\\", "/")
CLICK = "InpActEvt_LeftMouseButton_K2Node_InputKeyEvent_0"
# Seconds after the first click at which the second and third clicks land inside your combo's
# windows. The timeline below assumes a quick combo (three clicks inside a second); stretch its
# times if yours is slower.
CHAIN = (0.15, 0.60)
S = {"t": 0.0, "phase": "boot", "mark": 0.0, "i": 0}
LOG = []


def log(*a):
    LOG.append(" ".join(str(x) for x in a))
    open(HERE + "/duel_test.result.txt", "w").write("\n".join(LOG) + "\n")


def finish():
    unreal.unregister_slate_post_tick_callback(S["handle"])
    log("END")
    unreal.SystemLibrary.quit_editor()


def chars(world):
    return list(unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Character))


def nearest(world, loc):
    return min(chars(world), key=lambda c: (c.get_actor_location() - loc).length())


def health(pawn):
    return pawn.get_component_by_class(unreal.SwordHealthComponent)


def playing(pawn):
    anim = pawn.mesh.get_anim_instance()
    m = anim.get_current_active_montage() if anim else None
    if not m:
        return "-"
    name = m.get_name()
    return str(anim.montage_get_current_section(m)) if "Combo" in name else name


def click(pawn):
    key = unreal.Key()
    key.set_editor_property("key_name", "LeftMouseButton")
    pawn.call_method(CLICK, (key,))


def press(pawn, ability, down):
    pawn.get_component_by_class(unreal.SwordAbilityComponent).inject_ability_input(ability, down)


def aim_at(pawn, target_loc):
    d = target_loc - pawn.get_actor_location()
    pawn.get_controller().set_control_rotation(unreal.Rotator(roll=0.0, pitch=0.0, yaw=math.degrees(math.atan2(d.y, d.x))))


def snap(name):
    unreal.AutomationLibrary.take_high_res_screenshot(960, 540, "%s/duel_%s.png" % (HERE, name))


def setup():
    worlds = list(unreal.SwordAssetTools.get_play_worlds())
    if len(worlds) < 2:
        return False
    server = [w for w in worlds if unreal.SystemLibrary.is_server(w)]
    client = [w for w in worlds if not unreal.SystemLibrary.is_server(w)]
    if not server or not client:
        return False
    sw, cw = server[0], client[0]
    host = unreal.GameplayStatics.get_player_pawn(sw, 0)
    joiner = unreal.GameplayStatics.get_player_pawn(cw, 0)
    if not host or not joiner or len(chars(sw)) < 2 or len(chars(cw)) < 2:
        return False
    S.update(sw=sw, cw=cw, host=host, joiner=joiner)
    return True


def views():
    """host as the server sees it, joiner as the server sees it, host as the joiner sees it, joiner on its own machine"""
    host, joiner = S["host"], S["joiner"]
    joiner_on_server = [c for c in chars(S["sw"]) if c != host][0]
    host_on_client = [c for c in chars(S["cw"]) if c != joiner][0]
    return host, joiner_on_server, host_on_client, joiner


def status(label):
    host, js, hc, joiner = views()
    log("  [%5.2f] %-22s host hp %5.1f (joiner sees %5.1f) playing %-14s (joiner sees %-14s) | joiner hp %5.1f (own view %5.1f) playing %-14s (server sees %-14s) | joiner at %s server has it at %s (%.0f cm apart)" % (
        S["t"] - S["mark"], label, health(host).get_health(), health(hc).get_health(), playing(host), playing(hc),
        health(js).get_health(), health(joiner).get_health(), playing(joiner), playing(js),
        "(%.0f %.0f)" % (joiner.get_actor_location().x, joiner.get_actor_location().y),
        "(%.0f %.0f)" % (js.get_actor_location().x, js.get_actor_location().y),
        (joiner.get_actor_location() - js.get_actor_location()).length()))


def face_off(distance=95.0):
    """Server puts the joiner in front of the host; both aim at each other."""
    host, js, hc, joiner = views()
    base = host.get_actor_location()
    js.set_actor_location(base + unreal.Vector(distance, 0.0, 0.0), False, True)
    S["face"] = True


def aim_both():
    host, js, hc, joiner = views()
    aim_at(host, js.get_actor_location())
    aim_at(joiner, hc.get_actor_location())


def combo(pawn, t):
    return [(t, lambda: click(pawn)), (t + CHAIN[0], lambda: click(pawn)), (t + CHAIN[1], lambda: click(pawn))]


def script():
    host, js, hc, joiner = views()
    steps = []

    def at(t, label, fn=None):
        steps.append((t, label, fn))

    at(0.0, "spawned")
    at(0.2, "face off", face_off)
    at(1.0, "facing", aim_both)
    # joiner attacks the host
    at(1.5, "joiner: first hit", lambda: click(joiner))
    at(1.5 + CHAIN[0], None, lambda: click(joiner))
    at(1.57 + CHAIN[0], "joiner: mid second hit")
    at(1.5 + CHAIN[1], None, lambda: click(joiner))
    at(1.85 + CHAIN[1], "joiner: third hit")
    at(1.90 + CHAIN[1], None, lambda: snap("hit_reaction"))
    at(3.6, "after joiner combo")
    # host blocks, joiner attacks again
    at(3.8, "re-face", face_off)
    at(4.4, None, aim_both)
    at(4.5, "host: block down", lambda: press(host, "Block", True))
    for when, fn in combo(joiner, 4.9):
        at(when, None, fn)
    at(6.6, "after blocked combo")
    at(6.7, "host: block up", lambda: press(host, "Block", False))
    # host attacks the joiner
    at(6.9, "re-face", face_off)
    at(7.5, None, aim_both)
    at(7.7, "host: first hit", lambda: click(host))
    at(7.7 + CHAIN[0], None, lambda: click(host))
    at(7.8 + CHAIN[0], "host: mid second hit")
    at(7.7 + CHAIN[1], None, lambda: click(host))
    at(9.6, "after host combo")
    # joiner specials
    at(9.8, "re-face", face_off)
    at(10.4, None, aim_both)
    at(10.5, "joiner: Q", lambda: press(joiner, "SpecialQ", True))
    at(10.55, None, lambda: press(joiner, "SpecialQ", False))
    at(10.75, "joiner: Q mid")
    at(11.6, "after Q")
    # joiner dash: where does the server think it is?
    # the joiner turns its back on the host first, so the dash has room
    at(11.60, None, lambda: S.update(strafe=True))    # hold "right" so the dash goes sideways, clear of the host
    at(11.8, "joiner: dash", lambda: press(joiner, "Dash", True))
    at(11.85, None, lambda: press(joiner, "Dash", False))
    at(11.90, "dash early")
    at(11.98, "dash mid")
    at(12.06, "dash late")
    at(12.15, "dash end")
    at(12.30, None, lambda: S.update(strafe=False))
    at(13.0, "after dash")
    # joiner strafes for a second
    at(13.1, "joiner: strafe on", lambda: S.update(strafe=True))
    at(14.1, "strafe 1 s")
    at(14.2, "joiner: strafe off", lambda: S.update(strafe=False))
    at(14.9, "after strafe")
    # knock the host out: host just stands there
    t = 15.2
    for round_ in range(6):
        at(t, "re-face" if round_ == 0 else None, face_off)
        at(t + 0.6, None, aim_both)
        for when, fn in combo(joiner, t + 0.8):
            at(when, None, fn)
        at(t + 2.3, "after combo %d" % (round_ + 1))
        t += 2.5
    at(20.6, "knocked down", lambda: snap("knockdown"))
    at(t + 0.5, "knock-out check")
    at(t + 4.5, "after respawn delay")
    at(t + 5.0, "done")
    return sorted(steps, key=lambda s: s[0])


def step(dt):
    S["t"] += min(dt, 0.05)
    if S["phase"] == "boot":
        if S["t"] > 6.0:
            unreal.SwordAssetTools.start_hosted_play_session(2)
            S["phase"] = "wait"
        return
    if S["phase"] == "wait":
        if S["t"] > 14.0 and setup():
            host, js, hc, joiner = views()
            log("two players: host %s, joiner %s; server sees %d characters, joiner sees %d" % (
                host.get_name(), joiner.get_name(), len(chars(S["sw"])), len(chars(S["cw"]))))
            log("spawn: host at %s, joiner at %s" % (host.get_actor_location(), joiner.get_actor_location()))
            S.update(phase="run", mark=S["t"] + 2.0, steps=None)
        elif S["t"] > 60.0:
            log("no two-player session after 60 s: worlds %d" % len(list(unreal.SwordAssetTools.get_play_worlds())))
            finish()
        return
    if S["phase"] == "run":
        if S["steps"] is None:
            if S["t"] < S["mark"]:
                return
            S["steps"] = script()
        age = S["t"] - S["mark"]
        if S.get("strafe"):
            joiner = S["joiner"]
            yaw = unreal.Rotator(roll=0.0, pitch=0.0, yaw=joiner.get_controller().get_control_rotation().yaw)
            joiner.add_movement_input(yaw.get_right_vector(), 1.0)
        while S["steps"] and age >= S["steps"][0][0]:
            _, label, fn = S["steps"].pop(0)
            if fn:
                fn()
            if label:
                status(label)
        if not S["steps"]:
            finish()


def tick(dt):
    try:
        step(dt)
    except Exception:
        log(traceback.format_exc())
        finish()


S["handle"] = unreal.register_slate_post_tick_callback(tick)
