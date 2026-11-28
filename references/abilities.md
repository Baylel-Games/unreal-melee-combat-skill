# Abilities: block, specials, dash, ultimate, double jump

The rest of a fighter's kit follows the same pattern as the combo: an animation montage per move,
a window on the montage that says when it may be cut short, and one buffer for early presses.
Build it as data on one component, not as a Blueprint graph per button.

Working code: `examples/combat/source/SwordAbilityComponent.*`,
`SwordCancelWindowNotifyState.*`, and the scripts `wire_abilities.py` and `ability_test.py`.

## The model

Every ability is a row: **input action, montage, kind, cooldown, rules**.

| Kind | Meaning | Used for |
|---|---|---|
| Action | press once, the montage plays through | special attacks, ultimate |
| Hold | lasts while the button is held, the montage loops, release stops it | block |
| Dash | press once, the character turns to the pushed direction, root motion carries it | dash |

| Rule | Meaning | Typical |
|---|---|---|
| Cooldown | seconds from one use to the next | specials 3 to 8, dash under 1, ultimate 20+ |
| Allow in air | may start while falling | dash yes, attacks no |
| Interrupts actions | may start in the middle of an attack or ability | dash |
| Uninterruptible | nothing cuts it short before its cancel window | ultimate |
| Root motion scale | scales how far the animation carries the character | tune dash distance here |

## Commitment and the cancel window

Each ability montage, and each recovery of the attack combo, carries a **cancel window** notify
state over its recovery. It is the same idea as the combo window, for everything else:

- **Before the window the move is committed.** Movement input and jumps are swallowed. Another
  ability waits unless it is marked as interrupting. An attack click is remembered.
- **Once the window is open, anything ends it:** another ability, an attack, a jump, a move key.
- **One buffer for all of it.** A press that cannot start yet is remembered for about 0.25 s and
  starts the moment it can. So a special pressed late in a dash, or shortly before an attack's
  combo window, fires as the window opens; one pressed far too early is dropped.
- **A hold never commits.** An attack or ability comes straight out of a block.

The combo window counts as a cancel window for abilities, so a special can replace the next hit.

Place the windows by script once, guessing from clip length (roughly the last 35 to 45 percent),
then leave them for the designer to drag. Say that the starting values are guesses.

## Unreal specifics

- **Use Enhanced Input.** One `InputAction` per ability, keys in the mapping context. The
  component binds `Started` to press and `Completed` to release with `BindActionValueLambda`,
  lazily in tick once the pawn has an input component. Needs `EnhancedInput` in `Build.cs`.
- **Tick order matters.** The component must see the frame's move input before the movement
  component uses it up: same tick group (`TG_PrePhysics`), movement given a tick prerequisite on
  the component, and the component a prerequisite on the controller, where input is processed.
- **Hold movement by consuming it** (`ConsumeMovementInputVector`) and jumps with `StopJumping`,
  each tick while committed. Ignoring move input on the controller hides whether a key is down,
  which the walk-out needs to know.
- **A Blueprint-owned combo and a C++ component must agree.** The combo's click gate asks the
  component whether an ability is committed and stamps the click if so; the cancel window's
  `NotifyBegin` replays it. Starting an ability interrupts the combo montage; check that the
  Blueprint's own state recovers (the test's "click, dash, click" row).
- **Root motion.** Animation packs often ship "root motion" clips with the flag off, which
  leaves the capsule behind while the body lunges. Do not edit the pack: duplicate the clip,
  call `AnimationLibrary.set_root_motion_enabled(copy, True)`, and build the montage from the
  copy. The anim blueprint needs Root Motion From Montages Only. Root motion works in the air.
- **Distance is `SetAnimRootMotionTranslationScale`** on the character, set when the ability
  starts and back to 1 when it ends. Measure before choosing: a template dash clip moved 8.9 m.
- **Double jump** is `JumpMaxCount = 2` plus `AirControl`; the component applies both at
  BeginPlay so they are tuned in one place. Watch `JumpCurrentCount` to play a second-jump
  montage; the first jump belongs to the anim blueprint.
- **Looping a hold** needs no special montage: `Montage_SetNextSection(Section, Section)` at
  play time.
- **Skeletons.** Pack clips usually sit on the pack's own copy of the mannequin skeleton. As
  montages they played on the project's character here with no compatible-skeleton setup, but
  confirm it: the test's timeline shows whether each montage actually played. Putting them in a
  blend space is different; see `locomotion.md`.
- **Expose events** (`OnAbilityStarted`, `OnAbilityEnded`) so effects and sound can hook in later.

## Scripting the assets

`wire_abilities.py` is the complete example. With `AssetTools` and the standard factories:

```python
action = tools.create_asset("IA_Dash", "/Game/Input/Actions", unreal.InputAction, unreal.InputAction_Factory())
imc.map_key(action, key)                      # key = unreal.Key(); key.set_editor_property("key_name", "LeftShift")
factory = unreal.AnimMontageFactory(); factory.set_editor_property("source_animation", clip)
montage = tools.create_asset("AM_Dash", folder, unreal.AnimMontage, factory)
```

- Read existing key mappings from `imc.get_editor_property("default_key_mappings").mappings`
  (5.8); check for clashes before mapping.
- Add the component with `SubobjectDataSubsystem.add_new_subobject`, parented to the first
  handle, then set its struct array on the returned template object.
- Fill the rows only when the array is empty, and add notify tracks only when missing, so a
  rerun never overwrites hand tuning.

## Testing

`ability_test.py` runs a play session offscreen and records, per scenario, a timeline of what
was playing plus distance moved, height gained and jump count.

- Press abilities through Enhanced Input, not by calling the component: the component has a
  test hook that calls `StartContinuousInputInjectionForAction` / `Stop...` on the local player
  subsystem, which is not reachable from Python directly. That exercises the real bindings.
- Reset cooldowns and **teleport the character home before every scenario**. Otherwise earlier
  dashes leave it against a wall and later distances mean nothing.
- Capture a movement direction once, in world space. Pushing "actor right" every tick spins
  with the character.
- Scenario times are seconds since the scenario began, not montage positions; after a chained
  hit they differ.
- Run the script from a path without spaces; the `-ExecCmds` quoting breaks on one and the
  editor then sits idle until killed. Only ever kill an editor process you started.

Rows worth running, each of which caught something:

| Scenario | Expect |
|---|---|
| Each ability alone | plays; distance moved is sane |
| Same ability again inside its cooldown | refused |
| Ultimate, then dash and a click during it | plays through |
| Dash with no key, and while pushing sideways | forward; turned to the pushed direction |
| Special, then dash | dash cuts it |
| Dash, then a special far too early / shortly before the window | dropped / fires as it opens |
| Block held; block held then click | up while held; attack comes out |
| Block held while moving, facing and strafing, sideways jumps | see `locomotion.md` |
| Special, then a click early / just before the window | ignored / combo starts as it opens |
| Click, dash, click | attack cut by dash, new combo starts |
| Click, then a special shortly before the combo window | special replaces the next hit |
| Jump twice; jump once | second jump is higher, its montage plays |
| Jump then a ground-only special; jump then dash | refused; air dash |
| Special with a move key held; special then jump | walks out when the window opens; no jump |
| The original combo | still chains |

## What to tell the user

- Which key does what, including any you chose (a block key, for instance).
- That clips were chosen by name and length if you did not watch them, and how to swap one.
- Which numbers are guesses (cancel windows, cooldowns, distances) and where each is tuned.
- If their editor opens mid-work: the build is refused, the editor holds the previous binary,
  and they should not use the Live Coding compile shortcut until you have rebuilt.
