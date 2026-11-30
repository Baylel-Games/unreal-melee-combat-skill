# unreal-melee-combat

A Claude skill for building melee combat in Unreal Engine the way action games normally do it. Combo timing: a combo window authored on the animation montage, an input buffer, cancel priority between the next attack and movement, and one chain per swing. Abilities: block, special attacks, dash, ultimate and double jump as data on one component, each with a cancel window, cooldown and interrupt rules. Combat locomotion: always facing the camera and strafing, walking under a raised block, and sideways jumps. Hit detection for blades, fists and feet, and a prototype two-player layer: listen-server play with server-decided damage, blocking, directional hit reactions, knock-out and respawn. It also covers scripting the montage and Blueprint headlessly and testing the rules with real clicks in a play session.

- `SKILL.md`: the skill. The combo mechanic and starting numbers, what goes wrong without it, how to build it in Unreal, how to script the montage and Blueprint, and the click test.
- `references/abilities.md`: block, special attacks, dash, ultimate and double jump as rows on one component: the model, cancel windows, Unreal details, asset scripting and test scenarios.
- `references/locomotion.md`: facing the camera and strafing (and why template sideways clips look wrong), layering a block over walking legs, sideways jump clips, and the movement tests.
- `references/networking.md`: two players on a listen server: who runs what, showing montages to other players, hit detection, health and blocking, hit reactions and knock-out, the two-player test, and a check that real keys reach every action. It states its limits: the server believes the client and there is no lag compensation.
- `examples/combat/source/`: the C++. The combo library (click gate, buffer), the combo window and cancel window notify states, the ability component, a notify that turns the character toward the aim, the hit-detection notify, the network montage component, the health component, and editor-only helpers for the scripts.
- `examples/combat/scripts/wire_combo.py`: adds the Branch gates and the buffered-click event to a character Blueprint. Safe to rerun.
- `examples/combat/scripts/combo_clicks.py`: starts a play session offscreen, fires the Blueprint's own click event at chosen times and records which attacks played.
- `examples/combat/scripts/wire_abilities.py`: creates input actions, key mappings and montages, places cancel windows, and adds the ability component to the character. Safe to rerun.
- `examples/combat/scripts/wire_strafe.py`: swaps true strafe clips into the walk/run blend space and sets the strafe speed. Safe to rerun.
- `examples/combat/scripts/wire_locomotion.py`: generates left and right jump clips, moves the block to the upper-body slot and sets its walking speed. Safe to rerun.
- `examples/combat/scripts/ability_test.py`: presses each ability through Enhanced Input in a play session, pushes movement and turns the camera, and records a timeline, movement and stills.
- `examples/combat/scripts/wire_dash.py`: a dash moved by code, with a clip per direction, a camera kick and an effect. Safe to rerun.
- `examples/combat/scripts/wire_combo_clips.py`: rebuilds the combo montage from one clip per hit and places its windows. Safe to rerun.
- `examples/combat/scripts/wire_duel.py`: adds the network and health components, sets damage per hit, adds a second PlayerStart. Safe to rerun.
- `examples/combat/scripts/wire_hitreact.py`: builds hit reaction and knock-down montages and the reaction table. Safe to rerun.
- `examples/combat/scripts/duel_test.py`: runs a host and a joiner in one process and logs what both machines see.
- `examples/combat/scripts/input_check.py`: counts the keys that really reach each action for every player.

## Requirements

- Unreal Engine 5.8 with a C++ module in the project that depends on `EnhancedInput` and `Niagara` (and `UnrealEd` for editor builds, for the script helpers). The Blueprint scripting relies on the engine's experimental `EditorToolset` and `ToolsetRegistry` plugins, which ship with 5.8 and are enabled per run only; your `.uproject` is not modified.
- A montage with one section per attack phase (`Hit1`, `Hit1Recovery`, `Hit2`, ...).

## Install

Copy this folder to `~/.claude/skills/unreal-melee-combat`.

## Using the example code

The C++ uses a placeholder export macro, `MYGAME_API`; replace it with your module's. The asset paths, graph names and the input event name in the Python scripts come from the project the code was written for and need changing to yours.

## Status

Tested on UE 5.8 on Windows on one third-person project with a three-hit combo (sword, later punches), five abilities and camera-facing strafing: the combo and ability tests' scenarios all pass there. The two-player layer was tested with a host and a joiner on one machine with no latency; it is a prototype, not production netcode. That proves the rules, not the feel; the windows and the buffer are meant to be tuned by hand in the montage editor. Epic marks the toolset plugins experimental, so they may change in later engine versions.

Pairs with [unreal-vfx-skill](https://github.com/Baylel-Games/unreal-vfx-skill) for the effects on the attacks.

## License

MIT. See `LICENSE`.
