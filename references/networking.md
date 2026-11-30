# Two players: network play, hit detection, health and hit reactions

Contents: what this is and is not · who runs what · showing montages to other players · abilities
on the server · hit detection · health, blocking, knock-out · hit reactions · setting it up ·
testing with two players in one process · checking the real controls · what was measured · what
to tell the user

This turns the single-player kit into a listen-server duel: one player hosts, others join, and
everyone sees the same attacks, blocks, dashes, damage and knock-outs.

Working code: `examples/combat/source/SwordNetMontageComponent.*`, `SwordHealthComponent.*`,
`SwordTraceNotifyState.*`, the network part of `SwordAbilityComponent.*`, and the scripts
`wire_duel.py`, `wire_hitreact.py`, `duel_test.py` and `input_check.py`.

## What this is and is not

It is a **prototype network layer**, built to find out whether the combat is fun with two
people before investing in the real thing. Say this to the user in these words:

- **The server believes the client** about which attack or ability it started and when. A
  modified client could attack faster than allowed. Fine among friends; not for strangers.
- **No lag compensation.** A hit is judged where the server's copies are when the server's copy
  of the swing passes through. It has been tested on one machine with no latency only.
- **Not the Gameplay Ability System.** A game that ships online will likely move abilities,
  cooldowns and damage to GAS, which has prediction and rollback built in. The rules here (rows,
  cancel windows, buffer) carry over; the transport does not.

What it does give: the single-player feel is untouched for the player who acts (everything
still starts instantly, locally), and damage is decided in one place.

## Who runs what

| Thing | Owning player | Server | Other players |
|---|---|---|---|
| Input, combo Blueprint, ability rows, buffer, cooldowns | runs it all, at once | no | no |
| Montage playback | plays locally | plays what the owner reports | play what the server passes on |
| Movement | predicted by the character movement component, as usual | authoritative | replicated |
| Code-moved dash or lunge, slow block walk, gravity | applies it | applies the same, from the reported state | replicated movement |
| Hit detection (the trace notify) | runs, effect only | runs, **applies damage** | runs, effect only |
| Health, block reduction, knock-out, respawn | reads replicated values | decides | read replicated values |

The rule that makes this work: **the server plays the same montage as the owner.** Its root
motion then moves the server's copy, and its notifies (the hit trace) run on the server, so
movement and damage are authoritative without a second set of rules.

## Showing montages to other players

`USwordNetMontageComponent` needs no knowledge of the combat. Each tick on the owning player it
looks at what the anim instance is playing (montage, section, position, play rate) and, when the
montage or section changes, sends it: a reliable server RPC from a client, or straight into the
replicated property on the host. The property replicates to everyone but the owner
(`COND_SkipOwner`), and both the server and the other clients apply it:

- a different montage: `Montage_Play` from the reported position
- a different section: `Montage_JumpToSection`
- position off by more than `PositionTolerance` (0.3 s): `Montage_SetPosition`
- none: `Montage_Stop`

Details that matter:

- **Resend while playing** (`ResyncInterval`, 0.5 s), so a looping block, a missed packet or a
  late joiner heals.
- **A serial number in the struct**, bumped on every send. Two identical states in a row (the
  same attack twice) otherwise do not replicate as a change.
- **Watching the anim instance, not hooking the callers.** The combo lives in a Blueprint, the
  abilities in C++, jumps in the component: one observer covers all of them and anything added
  later.
- It does nothing in standalone play.

## Abilities on the server

A montage alone does not carry everything. `USwordAbilityComponent` also tells the server which
row is active (`ServerSetActive(Index, Direction, bDriven)`, `ServerClearActive()`), because the
server must:

- **drive a code-moved dash or lunge itself.** These are not root motion, so playing the montage
  moves nothing. The server applies the same distance over the same duration in the reported
  direction, then the same brake.
- **know that a block is up**, to reduce damage, and slow the walk to the block's speed.
- **apply the same gravity** on the way up and down, and the same in-air root motion rule.

A character someone else controls runs `TickRemote` instead of the normal tick: no input, no
buffer, no cooldowns, only those movement effects. The split is one line at the top of
`TickComponent`: `if (!Character->IsLocallyControlled()) { TickRemote(DeltaTime); return; }`.

Set `SetIsReplicatedByDefault(true)` on a component that has RPCs or replicated properties, or
the calls are silently dropped.

## Hit detection

`USwordTraceNotifyState` is a notify state placed over the active part of each swing (a "VFX"
track by convention). Each tick it sweeps from where its sample points were last frame to where
they are now, so a fast swing cannot pass through a target between frames.

- **Sword or limb.** With `FistBone` empty it samples points along the blade of a named static
  mesh component (`BladeStart`, `BladeEnd`, `BladeSamples`, `BladeRadius`). With a bone name
  (`hand_r`, `foot_l`) it follows that bone, and `BladeRadius` is the size of the fist. Punches
  and kicks need about 14 to 18 cm; a wide leaping strike more (32).
- **One hit per target per window**, tracked per mesh component, because one notify object is
  shared by every character playing that montage. Never keep per-swing state in plain members
  of a notify.
- **Damage only where the attacker has authority**; the impact effect everywhere. So every
  machine sees the spark and one machine takes the health.
- **The server's copy must keep animating** even when nobody on that machine looks at it, or the
  fists never move there: the health component sets
  `VisibilityBasedAnimTickOption = AlwaysTickPoseAndRefreshBones` on the server.
- A sweep that starts inside something reports no useful impact point; use the sweep's end.
- A sword's reach is longer than a fist's. After swapping a sword clip onto an unarmed
  character, a slash can look like it connects and miss: check each window with `bDrawDebug`.

## Health, blocking, knock-out

`USwordHealthComponent` holds replicated `Health`, `bDead` and a knock-out count, and has one
entry point, `ApplyHit(Damage, Attacker, Point)`, which does nothing off the server.

- **Block**: if the victim's ability component reports a block and the attacker is within
  `BlockArc` (75 degrees) of straight ahead, the hit does `BlockedDamageFraction` (0.2) of its
  damage and plays no reaction. A block does not cover the back.
- **Reaction and stagger**: an unreliable multicast tells every machine what was hit and which
  reaction to play. For `StaggerFraction` (0.6) of the reaction the victim cannot move or act:
  the ability component treats a staggered character like a dead one and swallows input. The
  rest of the reaction is free recovery, which is what stops a combo from being inescapable.
- **Knock-out**: at zero health the knock-down montage plays and holds its last frame (lying
  down), the capsule stops blocking pawns, and a timer respawns the character after
  `RespawnDelay` (3 s) at the PlayerStart furthest from every other fighter, with full health
  and cooldowns reset. With no knock-down montage it falls back to a ragdoll.
- **The health bar is debug drawing** over the head, on purpose: enough to test with, and gone
  the moment a real HUD exists (`bDrawHealthBar`).
- `OnHit` and `OnDied` are there for effects, sound and score.

Starting numbers that played acceptably: 100 health; combo hits 8, 8, 14; specials 18 and 22.
That is four to five clean combos per knock-out. They are guesses to tune.

## Hit reactions

The component picks a reaction by name from a table, `<Tier>_<Part>_<Direction>`:

- **Tier**: `Heavy` when the hit's damage (before blocking) is at least `HeavyDamage` (14),
  otherwise `Medium`. The combo's last hit and the specials are heavy.
- **Part**: from how high the hit landed relative to the victim's centre: above 45 cm `Head`,
  above 10 cm `Chest`, otherwise `Gut`.
- **Direction**: where the attacker stands in the victim's own space: `F`, `B`, `L` or `R`.

A missing entry falls back to `Chest`, then to a plain list. A knock-out uses
`Knockdown_Torso_<Direction>`. Reaction packs usually name their clips this way already, which
is why the table is keyed by name: `wire_hitreact.py` builds it from a naming pattern.

- **Play reactions faster than authored.** Mocap reactions are long (1 to 2 s). At rate 1 a
  jab locks the victim for over a second. Medium at 2.0 and heavy at 1.5 felt right; the rate
  and the stagger fraction together set how punishing a hit is.
- **Knock-down montages must not blend out**: set `enable_auto_blend_out` off, so the body
  stays on the last frame until the respawn.
- Light "flinch" clips in such packs are additive overlays; they do not work as montages.
- There is no get-up animation here: the respawn teleports a standing character.

## Setting it up

1. Add all of `source/` and build. `Build.cs` needs `EnhancedInput` and `Niagara`, and for the
   editor-only helpers `UnrealEd` under `if (Target.bBuildEditor)`.
2. `wire_duel.py`: adds the two components, sets damage per hit window (fill `DAMAGE`), adds a
   window to a montage that has none, and adds a second PlayerStart.
3. `wire_hitreact.py`: builds the reaction montages and the table.
4. To play: Play menu (the dots beside Play), Number of Players 2, Net Mode "Play As Listen
   Server".

Two things outside the combat code that break a duel:

- **The game mode must spawn the character for every player**, with a player controller that
  adds the input mapping contexts for a *joining* player too. A controller that adds them only
  in `BeginPlay` on the server leaves the joiner with dead controls.
- **Marketplace packs installed with "Add to project" can overwrite template folders**
  (`ThirdPerson`, `Characters/Mannequins`, `Input`), replacing the character Blueprint, the
  input mapping context and the game mode with their own. Keep the game's own assets outside
  those folders, and back up before adding a pack.

## Testing with two players in one process

`duel_test.py` runs a host and a joiner inside one offscreen editor and drives each through its
own world.

- **Start the session from C++**: `USwordAssetTools::StartHostedPlaySession(2)` sets the play
  settings (clients, listen server, one process) and requests the session; `GetPlayWorlds()`
  returns one world per player. The Python API cannot set these.
- **Tell the worlds apart** with `SystemLibrary.is_server(world)`. Each character exists in
  both: read the host as the server sees it and as the joiner sees it, and the joiner on its own
  machine and on the server. Comparing the two views is the whole test.
- **Drive each player in its own world**: the joiner's inputs go to the joiner's pawn in the
  joiner's world. Driving the server's copy of the joiner tests nothing about the network.
- **Wait.** The session takes several seconds to start and the joiner a few more to spawn;
  poll until both worlds have two characters.
- **Place the fighters on the server** (teleport, then re-aim both) before each exchange, or
  earlier knock-back leaves them out of reach.
- **Give a dash room.** With no direction held a dash goes where the body faces, which in a
  face-off is into the opponent. Hold a sideways direction during the dash.
- **Screenshots do not work** in a multi-player session run this way: they capture the editor's
  own view. Judge by the logged values.
- `unreal.Rotator(a, b, c)` is roll, pitch, yaw. Use keywords.

Rows worth running:

| Scenario | Expect |
|---|---|
| Joiner combos the host | host's health drops by the combo's total on both machines; the server plays the joiner's sections |
| Host blocks, joiner combos | a fifth of the damage; no reaction |
| Host combos the joiner | the same, mirrored |
| Joiner's special | its damage, a heavy reaction |
| Joiner dashes sideways | server's position trails during the dash and converges after |
| Joiner strafes for a second | server and joiner agree to within a few centimetres |
| Repeated combos until zero | knock-down plays, health returns after the respawn delay, at a spawn point |

## Checking the real controls

The tests press abilities through input injection and call movement directly, so **they pass
when no key is mapped at all**. That has shipped a build where only one button worked.
`input_check.py` closes the gap: in a hosted two-player session it asks each player's Enhanced
Input subsystem how many keys really reach each action through the active mapping contexts
(`USwordAbilityComponent::CountKeysMappedTo`), and reports any zero. Run it after anything that
touches input assets, the player controller or the game mode, and before telling the user it
is ready to play.

## What was measured

On one machine, no latency, listen server, two players:

- combo damage arrived whole on both machines, and blocked hits at a fifth
- reactions matched direction and height (front chest, front gut, front head; heavy on the
  last hit)
- knock-down and respawn worked, with health back to full
- strafing agreed between server and client to within 5 cm
- during a dash the server's copy trailed the client's by 40 to 67 cm and then converged

Not measured: any real latency or packet loss, more than two players, a dedicated server.

## What to tell the user

- That this is a prototype layer, and the three limits at the top of this file.
- How to start a two-player session from the Play menu.
- Which numbers are guesses: damage per hit, reaction rates, stagger fraction, block arc and
  reduction, respawn delay.
- That the tests prove the rules and the replication, not the feel: only they can judge a duel.
