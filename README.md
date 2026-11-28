# unreal-melee-combat

A Claude skill for building melee combat in Unreal Engine the way action games normally do it. Combo timing: a combo window authored on the animation montage, an input buffer, cancel priority between the next attack and movement, and one chain per swing. Abilities: block, special attacks, dash, ultimate and double jump as data on one component, each with a cancel window, cooldown and interrupt rules. Combat locomotion: always facing the camera and strafing, walking under a raised block, and sideways jumps. It also covers scripting the montage and Blueprint headlessly and testing the rules with real clicks in a play session.

- `SKILL.md`: the skill. The combo mechanic and starting numbers, what goes wrong without it, how to build it in Unreal, how to script the montage and Blueprint, and the click test.
- `references/abilities.md`: block, special attacks, dash, ultimate and double jump as rows on one component: the model, cancel windows, Unreal details, asset scripting and test scenarios.
- `references/locomotion.md`: facing the camera and strafing (and why template sideways clips look wrong), layering a block over walking legs, sideways jump clips, and the movement tests.
- `examples/combat/source/`: the C++. The combo library (click gate, buffer), the combo window and cancel window notify states, the ability component, and a notify that turns the character toward the aim.
- `examples/combat/scripts/wire_combo.py`: adds the Branch gates and the buffered-click event to a character Blueprint. Safe to rerun.
- `examples/combat/scripts/combo_clicks.py`: starts a play session offscreen, fires the Blueprint's own click event at chosen times and records which attacks played.
- `examples/combat/scripts/wire_abilities.py`: creates input actions, key mappings and montages, places cancel windows, and adds the ability component to the character. Safe to rerun.
- `examples/combat/scripts/wire_strafe.py`: swaps true strafe clips into the walk/run blend space and sets the strafe speed. Safe to rerun.
- `examples/combat/scripts/wire_locomotion.py`: generates left and right jump clips, moves the block to the upper-body slot and sets its walking speed. Safe to rerun.
- `examples/combat/scripts/ability_test.py`: presses each ability through Enhanced Input in a play session, pushes movement and turns the camera, and records a timeline, movement and stills.

## Requirements

- Unreal Engine 5.8 with a C++ module in the project that depends on `EnhancedInput`. The Blueprint scripting relies on the engine's experimental `EditorToolset` and `ToolsetRegistry` plugins, which ship with 5.8 and are enabled per run only; your `.uproject` is not modified.
- A montage with one section per attack phase (`Hit1`, `Hit1Recovery`, `Hit2`, ...).

## Install

Copy this folder to `~/.claude/skills/unreal-melee-combat`.

## Using the example code

The C++ uses a placeholder export macro, `MYGAME_API`; replace it with your module's. The asset paths, graph names and the input event name in the Python scripts come from the project the code was written for and need changing to yours.

## Status

Tested on UE 5.8 on Windows on one third-person project with a three-hit sword combo, five abilities and camera-facing strafing: the combo and ability tests' scenarios all pass there. That proves the rules, not the feel; the windows and the buffer are meant to be tuned by hand in the montage editor. Epic marks the toolset plugins experimental, so they may change in later engine versions.

Pairs with [unreal-vfx-skill](https://github.com/andthattoo/unreal-vfx-skill) for the effects on the attacks.

## License

MIT. See `LICENSE`.
