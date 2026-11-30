# Combat locomotion: facing the aim, strafing, walking under a block, sideways jumps

An action character that aims with the camera usually **always faces where the camera looks**
and strafes: the legs go sideways and backwards without turning the body. This is a movement
mode plus the right animations. The mode takes minutes; the animations are where the time goes.

Working code: the `Facing` and `Jumping` properties of `examples/combat/source/SwordAbilityComponent.*`,
and the scripts `wire_strafe.py`, `wire_locomotion.py` and `ability_test.py`.

## Facing the camera

On the character movement component, at BeginPlay:

```cpp
Movement->bOrientRotationToMovement = false;
Movement->bUseControllerDesiredRotation = true;
Movement->RotationRate.Yaw = 720.f;           // how fast the body follows the camera
Character->bUseControllerRotationYaw = false; // true snaps instead of turning
```

A dash still turns to the pushed direction for its duration; the body comes back to the camera
when it ends. Attacks already face the aim, so they need nothing.

## Strafe animations

The anim blueprint needs a blend space driven by **direction** (-180..180, velocity relative to
the body) and **speed**. The third-person template's `BS_Idle_Walk_Run` already is one, so the
graph usually needs no change. The clips are the problem:

- **Look at the sideways and backward clips before trusting them.** The template's side and back
  jogs turn the whole body toward the direction of travel (hips about 85 degrees). They are
  made for a character that turns to its movement. With the body locked to the camera they look
  like running sideways with a twisted spine. A screenshot from the test shows it at once;
  measuring hip yaw against the root confirms it.
- **True strafes keep hips and shoulders near forward** (within about 8 degrees). Sword and
  shooter packs usually have them, often only at walk speed.
- **Swap the samples by script** (`blend_space.sample_data`: set `animation` and `rate_scale` per
  sample, then set the array back). Back up the blend space first; it is often a template asset.
- **Samples changed by script are stored but not played** until the blend space's interpolation
  data is rebuilt, which the editor only does from its own blend space window. The symptom is a
  new row that is silently ignored. The C++ helper `USwordAssetTools::RebuildBlendSpace` calls
  `ValidateSampleData` and `ResampleData`; call it after setting `sample_data` and save again.
- **A clip on another copy of the skeleton**: add the pack's skeleton to the character
  skeleton's `compatible_skeletons` before putting its clips in a blend space.
- **Match speed to the clip.** Measure the clip's ground speed from the root track of its
  root-motion twin (distance over play length). `rate_scale = row speed / clip speed`, capped at
  about 1.7; beyond that the legs look frantic.
- **Limit sideways and backward speed** to what the strafe clips cover (clip speed times the
  cap). The component does it per tick: movement input within `ForwardRunAngle` (60 degrees) of
  the body's forward keeps the run speed, anything else gets `StrafeSpeed`. Change
  `MaxWalkSpeed` with an interpolation, not a step, and keep the current limit while no key is
  down so a strafe coasts to a stop instead of speeding up.

Tell the user plainly when strafing ends up slower than running because only walk-speed strafe
clips exist, and that run-speed strafe clips are what would lift the limit.

## Walking while blocking

Do not look for a "block walk" clip per direction. **Layer the block over the locomotion:**

- The anim blueprint needs a second montage slot blended in from the spine up (Layered Blend Per
  Bone at `spine_01`). The template's `ABP_Unarmed` has one, `UpperBody`. Check for it before
  adding one.
- Move the block montage's track to that slot (`slot_anim_tracks[0].slot_name`). The legs keep
  playing the strafe blend space underneath.
- Give the Hold row a walking speed (`HoldWalkSpeed`; 0 roots the character) and stop jumps
  while it is up.
- **Add a slow row to the blend space at that speed.** Any speed below the walk row is otherwise
  a mix of the walk clip and the idle. A blend space stretches the cycle toward the longer clip,
  and an idle is several times longer than a step cycle, so the legs move far too slowly for
  the ground covered: the character glides. A row at 150 cm/s holding the same strafe clips at
  `rate_scale = 150 / clip speed` fixes it; set the block's walking speed to that row.
  `wire_strafe.py` does both. Check it by counting leg cycles against distance in the test
  (`ability_test.py` logs seconds per step cycle): about 0.6 s per cycle is a brisk walk.
- **A montage starting in another slot may not stop the hold by itself.** When another montage
  (an attack, an ability) starts over a hold, stop the hold's montage explicitly.
- Speed is one decision per tick in one place: hold speed, else strafe speed, else run speed.
  Saving and restoring `MaxWalkSpeed` around the hold breaks as soon as a second thing changes it.

## Sideways jumps

- Choose the animation when `JumpCurrentCount` rises: project the last movement input on the
  body's right vector; below -0.6 is a left jump, above 0.6 a right jump, otherwise the plain
  jump (anim blueprint) or the double-jump montage. Read `GetLastMovementInputVector`, not the
  velocity, so a standing A + Space counts.
- Play it as a montage and **stop it on landing**; a short hop lands before the clip ends.
- The jump montages must not count as "another montage is playing" for anything else: they
  should not block an ability from starting or stop a hold.
- **No sideways jump clips?** A stand-in can be generated: duplicate the plain jump and rotate
  the pelvis about the mesh's forward axis through the clip (in quickly, held, eased out; 24
  degrees here), writing the keys with the clip's `controller.set_bone_track_keys`. The
  mannequin mesh faces +Y, so the roll axis is +Y. Check the direction in a screenshot or by
  measuring where the head sits relative to the feet. Say that these are stand-ins.

## Testing

`ability_test.py` covers these with movement rows. Additions that mattered:

- Push directions **relative to the camera**, recomputed each tick, like the Blueprint's move
  graph does.
- Turn the camera with `set_control_rotation` and check the body's yaw follows.
- Record per scenario: displacement in the body's frame, top speed, how far the body turned,
  and the head's sideways offset from the feet (shows a lean and its side).
- **Take stills** with `unreal.AutomationLibrary.take_high_res_screenshot` mid-scenario and look
  at them: numbers pass happily on a body that is visibly twisted. Take one warm-up shot first
  and clamp the tick's delta time, because the first screenshot hitches and eats scenario time.

| Scenario | Expect |
|---|---|
| Push forward, back, left, right for 1 s | moves that way; body turned 0 degrees; side and back at strafe speed |
| Camera turns 90 degrees, standing and while strafing | body follows |
| Block held while pushing forward and sideways | moves at the hold speed, block stays up |
| Push forward after the block | run speed is back |
| Block held, then click; block held, then jump | attack comes out; no jump |
| Jump while pushing left / right / forward / nothing | left clip / right clip / plain / plain |
| Jump left, then jump again pushing right | each jump picks its own side |
| Dash while pushing sideways or back | goes that way, then the body returns to the camera |
| Combo with the camera turned before each hit | each hit goes where the camera looks |

## What to tell the user

- Which template or shared assets you changed (blend space, skeleton) and where the backups are.
- Sideways and backward top speed, and why it differs from running if it does.
- Which clips are generated stand-ins.
- Where each number is tuned: turn rate, strafe speed, hold walk speed, lean angle.
