"""Gates the sword combo click in BP_ThirdPersonCharacter. Safe to rerun; run with the editor closed:

  UnrealEditor-Cmd.exe <Project.uproject> -ExecutePythonScript=<this file, forward slashes>
      -EnablePlugins=EditorToolset,ToolsetRegistry -unattended -nosplash -nullrhi

In the SwordCombo graph the left mouse press used to go straight into the section switch, so a
click at any time queued the next hit. This puts a Branch in between:

  Left Mouse Pressed -> Branch(SwordComboAcceptsClick(AnimInstance, Montage, 0.2)) -> True -> switch

SwordComboAcceptsClick is C++ (Source/<Module>/SwordComboLibrary). It lets a click through when the
montage is not playing, or while the current attack's "Sword Combo Window" notify on the montage is
open (wire_sword.py places them; drag them in the montage editor to tune). A click up to the
window's Buffer Time before it opens is remembered: when the window opens, the notify calls the
custom event SwordComboBufferedClick, which this script adds and wires into the same Branch.

In the TryLeaveSwordRecovery function, moving used to stop the montage as soon as the recovery
notify fired, which is before the click window. This adds a Branch in front of Montage Stop:

  ... -> Branch(SwordComboWindowAhead(AnimInstance, Montage)) -> False -> Montage Stop

so holding a move key only walks out of the attack once the swing's click window has closed.
"""
import traceback

import unreal

BLUEPRINT = "/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter"
MONTAGE = "/Game/ThirdPerson/Animations/AM_SwordV1_Combo.AM_SwordV1_Combo"
GRAPH = "SwordCombo"
FUNCTION = "SwordComboAcceptsClick"
WINDOW = 0.2                # fallback only, for an attack with no Sword Combo Window on the montage
BUFFERED_EVENT = "AddEvent|Custom|SwordComboBufferedClick"

LEAVE_GRAPH = "TryLeaveSwordRecovery"
AHEAD = "SwordComboWindowAhead"

report = []


def pin(info, name, outputs):
    for p in (info.output_pins if outputs else info.input_pins):
        if str(p.name) == name:
            return p
    raise RuntimeError("no pin %r on %s (has %s)" % (name, info.type_id, [str(p.name) for p in (
        info.output_pins if outputs else info.input_pins)]))


def wire_leave(BT, bp):
    graph = BT.get_graph(bp, LEAVE_GRAPH)
    infos = BT.get_node_infos(BT.find_nodes(graph))
    if any(AHEAD in str(i.type_id) for i in infos):
        report.append("blueprint: move-cancel hold already present")
        return
    stop = next(i for i in infos if str(i.type_id).endswith("Montage_Stop"))
    stop_exec = pin(stop, "execute", False)
    if len(stop_exec.connected_pins) != 1:
        raise RuntimeError("expected one exec into Montage Stop, found %d" % len(stop_exec.connected_pins))
    source = stop_exec.connected_pins[0]
    anim_out = pin(stop, "self", False).connected_pins[0]
    types = BT.find_node_types(graph, AHEAD)
    if not types:
        raise RuntimeError("%s is not available: is the C++ module built?" % AHEAD)
    x, y = stop.position.x, stop.position.y
    stop.node.set_node_pos(unreal.IntPoint(x + 320, y))
    ahead_node = BT.create_node(graph, types[0], unreal.IntPoint(x - 260, y + 170))
    branch_node = BT.create_node(graph, "Utilities|FlowControl|Branch", unreal.IntPoint(x, y))
    ahead, branch = BT.get_node_infos([ahead_node, branch_node])
    BT.break_pins(source, stop_exec.pin_id)
    BT.connect_pins(source, pin(branch, "execute", False).pin_id)
    BT.connect_pins(pin(branch, "else", True).pin_id, stop_exec.pin_id)
    BT.connect_pins(pin(ahead, "ReturnValue", True).pin_id, pin(branch, "Condition", False).pin_id)
    BT.connect_pins(anim_out, pin(ahead, "AnimInstance", False).pin_id)
    BT.set_pin_value(pin(ahead, "Montage", False).pin_id, MONTAGE)
    report.append("blueprint: added the move-cancel hold")


def wire():
    from editor_toolset.toolsets.blueprint import BlueprintTools as BT

    bp = unreal.load_asset(BLUEPRINT)
    graph = BT.get_graph(bp, GRAPH)
    infos = BT.get_node_infos(BT.find_nodes(graph))

    gate = next((i for i in infos if FUNCTION in str(i.type_id)), None)
    if gate is None:
        key = next(i for i in infos if isinstance(i.node, unreal.K2Node_InputKey))
        pressed = pin(key, "Pressed", True)
        if len(pressed.connected_pins) != 1:
            raise RuntimeError("expected Pressed to drive one node, found %d" % len(pressed.connected_pins))
        target = pressed.connected_pins[0]                       # the section switch's exec input
        anim = next(i for i in infos if str(i.type_id).endswith("GetAnimInstance")
                    and len(pin(i, "ReturnValue", True).connected_pins) > 2)

        types = BT.find_node_types(graph, FUNCTION)
        if not types:
            raise RuntimeError("%s is not available: is the C++ module built?" % FUNCTION)
        x, y = key.position.x, key.position.y
        gate_node = BT.create_node(graph, types[0], unreal.IntPoint(x + 200, y - 190))
        branch_node = BT.create_node(graph, "Utilities|FlowControl|Branch", unreal.IntPoint(x + 500, y - 16))
        gate, branch = BT.get_node_infos([gate_node, branch_node])

        BT.break_pins(pressed.pin_id, target)
        BT.connect_pins(pressed.pin_id, pin(branch, "execute", False).pin_id)
        BT.connect_pins(pin(branch, "then", True).pin_id, target)
        BT.connect_pins(pin(gate, "ReturnValue", True).pin_id, pin(branch, "Condition", False).pin_id)
        BT.connect_pins(pin(anim, "ReturnValue", True).pin_id, pin(gate, "AnimInstance", False).pin_id)
        BT.set_pin_value(pin(gate, "Montage", False).pin_id, MONTAGE)
        report.append("blueprint: added the combo window gate")
    else:
        report.append("blueprint: combo window gate already present")
    BT.set_pin_value(pin(gate, "WindowFraction", False).pin_id, "%g" % WINDOW)

    # The buffered click: a Sword Combo Window notify calls this event when it opens and a click
    # arrived just before. It goes into the same Branch as the mouse press.
    infos = BT.get_node_infos(BT.find_nodes(graph))
    if any(str(i.type_id) == BUFFERED_EVENT for i in infos):
        report.append("blueprint: buffered click event already present")
    else:
        gate = next(i for i in infos if FUNCTION in str(i.type_id))
        branch_node = pin(gate, "ReturnValue", True).connected_pins[0].node
        branch = next(i for i in infos if i.node == branch_node)
        event_node = BT.create_node(graph, BUFFERED_EVENT,
                                    unreal.IntPoint(branch.position.x - 300, branch.position.y + 220))
        event = BT.get_node_infos([event_node])[0]
        BT.connect_pins(pin(event, "then", True).pin_id, pin(branch, "execute", False).pin_id)
        report.append("blueprint: added the buffered click event")

    wire_leave(BT, bp)
    BT.compile_blueprint(bp)
    unreal.EditorAssetLibrary.save_asset(BLUEPRINT, only_if_is_dirty=False)

    for info in BT.get_node_infos(BT.find_nodes(graph)):
        if FUNCTION in str(info.type_id) or isinstance(info.node, (unreal.K2Node_InputKey, unreal.K2Node_IfThenElse)):
            for tag, pins in (("in ", info.input_pins), ("out", info.output_pins)):
                for p in pins:
                    links = ", ".join("%s.%d" % (c.node.get_name(), c.index_id) for c in p.connected_pins)
                    if links or (tag == "in " and str(p.value)):
                        report.append("  %s %s %s = %r -> %s" % (info.node.get_name(), tag, p.name, str(p.value), links))


try:
    wire()
except Exception:  # noqa: BLE001
    report.append("FAILED\n" + traceback.format_exc())

with open(__file__.replace(".py", ".result.txt"), "w", encoding="utf-8") as f:
    f.write("\n".join(report) + "\n")
