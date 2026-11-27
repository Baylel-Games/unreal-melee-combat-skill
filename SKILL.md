---
name: unreal-melee-combat
description: >-
  Builds melee attack and combo timing in Unreal Engine the way action games normally do it:
  a combo window authored on the animation montage, an input buffer, cancel priority between the
  next attack and movement, and one chain per swing. Includes working C++ notify states, a
  script that wires the Blueprint and montage headlessly (no hand-clicking in the editor), and a
  play-session test that fires real clicks and reports which attacks played. Use whenever the
  user works on sword, melee or attack combos in an Unreal project: attack chaining, combo
  windows, input buffering, clicks feeling insensitive or too strict, mashing completing a
  combo, movement or a held key cancelling attacks, attack cancel timing, turning attacks toward
  the aim or mouse, or montage sections and notifies for attacks. Use it even when they describe
  a timing rule in their own words ("only chain if I click in the last 20%"): the structure is
  known and should not be tuned by trial. Verified on UE 5.8; Blueprint scripting needs the
  engine's experimental EditorToolset plugin (shipped with 5.8). Not for Niagara effects on
  attacks (use unreal-vfx), retargeting, blend spaces or locomotion state machines.
---

# Unreal melee combat: combo timing

Combo timing is a known mechanic with a standard structure. Build that structure first; only
the final numbers need play-testing. When a user describes a rule in their own words, say what
the standard structure is and offer it before building the literal rule.

Working code for everything below is in `examples/combo/` (verified on UE 5.8). It uses the
placeholder `MYGAME_API` export macro: replace it with your module's (`<MODULENAME>_API`).
The asset paths in the two scripts are examples too.

## The mechanic

An attack has three phases: **wind-up**, **active** (the blade is moving and can hit), and
**recovery**. A combo is the rule for leaving one attack early to start the next. The standard
design has four parts:

1. **Combo window, authored on the animation.** Each attack that has a follow-up gets a window,
   placed by eye per attack. It opens when the blade lands and usually ends with the swing or
   runs a little into the recovery. A click inside it chains.
2. **Input buffer.** A click shortly *before* the window opens is remembered and fires the moment
   it opens. This is what makes a combo feel responsive. Without it the player has to hit the
   window exactly.
3. **Cancel priority.** The next attack may cancel an attack earlier than movement may. A held
   move key must never eat the combo window.
4. **One chain per swing.** A swing that has already been chained ignores further clicks, so two
   clicks in one window do not also queue the attack after next.

Clicks outside the window and the buffer are dropped, not remembered. That is what stops three
fast clicks at the start from playing the whole combo.

### Starting numbers

| Thing | Start with | Notes |
|---|---|---|
| Window opens | when the blade lands | the hit-trace window's end, or the recovery notify |
| Window closes | end of the swing section | later is more forgiving but delays walking out |
| Buffer | 0.25 s | 0.2 to 0.4 is the usual range; 0 means frame-exact |
| Movement cancel | when the window closes | never before it opens |

Steady mashing completes the combo under any buffer longer than the mash interval. That is
normal. If mashing should be punished, shorten the buffer.

### What goes wrong without it

- **A window defined as a percentage of the attack.** "The last 20%" of a 0.64 s swing is 0.13 s,
  shorter than human reaction time, and no percentage fixes that. The user will say it feels
  insensitive. Windows are placed per attack; forgiveness comes from the buffer.
- **A window after the movement cancel.** If moving cancels the recovery at 0.49 s and the window
  opens at 1.04 s, the combo is impossible while a move key is held. The user will say the combo
  broke while holding W.
- **No window at all.** Every click queues the next attack, so three fast clicks play the whole
  combo with no timing involved.

## Workflow

1. **Read what exists.** Dump the montage's sections and notifies and the Blueprint's attack
   graph (see "Scripting the Blueprint and montage"). Find where a click is handled and where
   movement cancels an attack.
2. **Add the C++** from `examples/combo/` and build. The build is refused while any editor with
   Live Coding is running: ask the user to close the editor; never close it for them.
3. **Back up** the montage and Blueprint `.uasset` files and tell the user where.
4. **Place the windows and wire the Blueprint** with a rerunnable script.
5. **Run the click test** and report its table.
6. **Hand over the tuning.** Tell the user which bars to drag and what the buffer property does.
   How the timing feels in hand is theirs to judge; say so.

## Building it in Unreal

Assumes a montage with one section per phase, named `Hit1`, `Hit1Recovery`, `Hit2`,
`Hit2Recovery`, `Hit3`, where each hit's next section is its own recovery. Chaining during a hit
is `Montage_SetNextSection(Hit1 -> Hit2)`; chaining during a recovery is `Montage_JumpToSection`.

- **The window is an `AnimNotifyState` that does nothing but exist**
  (`SwordComboWindowNotifyState`). It holds `BufferTime`. The designer drags its ends in the
  montage editor, which is the whole point: tuning stops needing code.
- **A gate function decides each click** (`SwordComboLibrary::SwordComboAcceptsClick`). It finds
  the window notify that starts inside the current attack by walking `Montage->Notifies`
  (`NotifyStateClass->IsA`, `GetTriggerTime()`, `GetEndTriggerTime()`). True when the montage is
  not playing, or the position is inside the window and the swing is not already chained
  (`Instance->GetNextSection()` is still the recovery). A click before the window is stamped
  with the world time.
- **The buffer fires from the window's `NotifyBegin`.** If the stamped click is no older than
  `BufferTime`, it calls a no-input custom event on the character that runs the same path as a
  real click. Calling back into the Blueprint keeps its own state (variables, gates) correct;
  do not reimplement the chain in C++ beside it.
- **Movement asks before cancelling** (`SwordComboWindowAhead`): true until the current attack's
  window has closed. Branch on it in front of the montage stop.
- **Turn to the aim during the wind-up** with a second notify state (`SwordFaceAimNotifyState`),
  so each hit goes where the camera looks even if the aim changed mid combo.

In the Blueprint that comes to: `Pressed -> Branch(AcceptsClick) -> existing logic`, a custom
event into the same Branch, and `Branch(WindowAhead) -> False -> Montage Stop`.

### Engine details that cost time

- `GetActiveInstanceForMontage` returns null while the montage blends out, so the tail of the
  last section reads as "not playing". If the montage's blend-out starts before its end, set
  `blend_out_trigger_time` to 0 so the last section plays at full weight.
- Do not trust the montage position inside `NotifyBegin` to be past the notify's start. When
  replaying a buffered click, tell the gate explicitly (a scope object) instead of relying on a
  position compare.
- A `BlueprintPure` function is re-evaluated per use. Stamping the early click inside the gate
  works because the Branch evaluates it once per click; do not wire the same pure node into a
  second consumer.
- Removing or renaming a C++ function parameter that a Blueprint node has a value on leaves an
  orphaned pin. Keep the signature when changing behaviour.

## Scripting the Blueprint and montage

Both are binary assets; edit them by driving a headless editor. Use forward slashes in script
paths. There is often no system Python on Windows; these scripts run inside the editor's own.

**Montage notifies** with `unreal.AnimationLibrary`: `add_animation_notify_track`,
`add_animation_notify_state_event(montage, track, start, duration, NotifyStateClass)` (returns
the notify state, so set its properties), `remove_animation_notify_events_by_track`,
`get_animation_notify_events`. Place a track the user will tune by hand only when it does not
exist yet, so a rerun keeps their tuning.

**Blueprint graphs** with the experimental `EditorToolset` plugin (5.8), enabled per run so the
`.uproject` is not modified:

```
UnrealEditor-Cmd.exe <Project.uproject> -ExecutePythonScript=<file> \
    -EnablePlugins=EditorToolset,ToolsetRegistry -unattended -nosplash -nullrhi -culture=en -stdout
```

```python
from editor_toolset.toolsets.blueprint import BlueprintTools as BT
graph = BT.get_graph(bp, "SwordCombo")
infos = BT.get_node_infos(BT.find_nodes(graph))      # type_id, position, input_pins, output_pins
types = BT.find_node_types(graph, "SwordComboAcceptsClick")
node = BT.create_node(graph, types[0], unreal.IntPoint(x, y))
event = BT.create_node(graph, "AddEvent|Custom|SwordComboBufferedClick", unreal.IntPoint(x, y))
BT.break_pins(out_pin_id, in_pin_id); BT.connect_pins(out_pin_id, in_pin_id)
BT.set_pin_value(pin_id, "0.2"); BT.compile_blueprint(bp)
```

- Read a graph with `get_node_infos`, not `read_graph_dsl`; the DSL drops detail.
- Pins are found by name on a node's info (`execute`, `then`, `else`, `Condition`,
  `ReturnValue`, `self`); each has `pin_id`, `value` and `connected_pins`.
- An exec input accepts several sources, so a second event can join an existing Branch.
- Make the script safe to rerun: look for the node before adding it.
- Have the script write its own result file; a headless run's exit code says little.

`examples/combo/wire_combo.py` is a complete, rerunnable example.

## Testing without hands

Feel cannot be tested, but the rules can. `examples/combo/combo_clicks.py` starts a play
session offscreen, fires the Blueprint's real input event at chosen montage times and records
which sections played:

```
UnrealEditor.exe <Project.uproject> -ExecCmds="py <file>" -RenderOffscreen -unattended -nosplash
```

- Call the input event itself: `pawn.call_method("InpActEvt_LeftMouseButton_K2Node_InputKeyEvent_0", (key,))`.
  Find the name by searching the Blueprint `.uasset` for `InpActEvt_`. Calling montage
  functions directly skips the Blueprint and proves nothing about it.
- Blueprint instance variables cannot be set from Python; drive state through the Blueprint's
  own events and functions.
- Simulate a held move key by calling the Blueprint's move-cancel function every tick.

Run every row; each one has been a real bug or a real complaint:

| Scenario | Expect |
|---|---|
| Clicks inside each window, move held | full combo |
| Clicks just before each window (inside the buffer), move held and standing | full combo |
| No click, move held | walks out when the window closes |
| One click far too early | one attack, no chain |
| One late click, in the recovery after the window | no chain |
| Two clicks in the first window | second attack only |
| Three fast clicks at the start | one attack |
| Steady mashing | full combo (say so to the user) |

Report the table, and say plainly that how the timing feels in hand is theirs to judge.

## Example files

- `examples/combo/SwordComboLibrary.h/.cpp`: the click gate, the move-cancel check and the buffer.
- `examples/combo/SwordComboWindowNotifyState.h/.cpp`: the window notify and the buffered replay.
- `examples/combo/SwordFaceAimNotifyState.h/.cpp`: turn toward the aim during the wind-up.
- `examples/combo/wire_combo.py`: adds the Branch gates and the buffered-click event to a Blueprint.
- `examples/combo/combo_clicks.py`: the click-driven play test. Set `OUT`, `MONTAGE` and `CLICK`.
