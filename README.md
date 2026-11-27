# unreal-melee-combat

A Claude skill for building melee attack and combo timing in Unreal Engine the way action games normally do it: a combo window authored on the animation montage, an input buffer, cancel priority between the next attack and movement, and one chain per swing. It also covers scripting the montage and Blueprint headlessly and testing the rules with real clicks in a play session.

- `SKILL.md`: the skill. The mechanic and starting numbers, what goes wrong without it, how to build it in Unreal, how to script the montage and Blueprint, and the click test.
- `examples/combo/SwordComboLibrary.h/.cpp`: the click gate, the move-cancel check and the input buffer.
- `examples/combo/SwordComboWindowNotifyState.h/.cpp`: the combo window notify state, which also replays a buffered click when it opens.
- `examples/combo/SwordFaceAimNotifyState.h/.cpp`: turns the character toward the aim during the wind-up.
- `examples/combo/wire_combo.py`: adds the Branch gates and the buffered-click event to a character Blueprint. Safe to rerun.
- `examples/combo/combo_clicks.py`: starts a play session offscreen, fires the Blueprint's own click event at chosen montage times and records which attacks played.

## Requirements

- Unreal Engine 5.8 with a C++ module in the project. The Blueprint scripting relies on the engine's experimental `EditorToolset` and `ToolsetRegistry` plugins, which ship with 5.8 and are enabled per run only; your `.uproject` is not modified.
- A montage with one section per attack phase (`Hit1`, `Hit1Recovery`, `Hit2`, ...).

## Install

Copy this folder to `~/.claude/skills/unreal-melee-combat`.

## Using the example code

The C++ uses a placeholder export macro, `MYGAME_API`; replace it with your module's. The asset paths, graph names and the input event name in the two Python scripts come from the project the code was written for and need changing to yours.

## Status

Tested on UE 5.8 on Windows on one third-person project with a three-hit sword combo: the click test's scenarios all pass there. That proves the rules, not the feel; the windows and the buffer are meant to be tuned by hand in the montage editor. Epic marks the toolset plugins experimental, so they may change in later engine versions.

Pairs with [unreal-vfx-skill](https://github.com/andthattoo/unreal-vfx-skill) for the effects on the attacks.

## License

MIT. See `LICENSE`.
