# Traffic AI: behavior and validation

## Current behavior

- Vehicles use deterministic, per-spawn target-speed variation by vehicle class, plus stable cautious/normal/assertive driver profiles. Trucks and buses bias toward more cautious following; emergency vehicles use a quicker response profile.
- Following distance scales with speed and each driver's reaction time. A lead vehicle's braking state expands the safety envelope and triggers earlier speed reduction, rather than relying on one fixed gap. Far-field traffic retains lightweight longitudinal following and corner-speed limits, so the near-field optimization does not disable collision avoidance. The player's road-relative lane is queried once per traffic update and shared by all vehicles, avoiding duplicate world queries.
- Same-direction following uses longitudinal headway and speed matching.
- Overtaking is available in both travel directions, is restricted to suitable road sections, and continuously checks the passing corridor.
- An active pass is cancelled when oncoming or same-direction traffic enters the corridor.
- Traffic reacts to the player using road-relative gap and time-to-collision estimates.
- Emergency vehicles with an active siren request a corridor: nearby traffic (including far-field simulated traffic) moves toward the outer shoulder of its own travel direction, reduces target speed, and cancels an active pass. The yield rule does not instruct traffic to cross the road centre line.
- Traffic collision detection uses oriented-box SAT, followed by a normal impulse and a damage cooldown. A vertical-overlap guard prevents false impacts between vehicles on separated road decks.

## Regression coverage

`tests/run_tests.cpp` includes:
- pass initiation when the passing lane is clear;
- pass cancellation when an oncoming vehicle enters the passing lane;
- mirrored pass initiation for traffic travelling in the reverse direction;
- shoulder yielding and deceleration for an emergency vehicle approaching from behind;
- emergency yielding while the regular far-field AI shortcut is active;
- cautious-driver reaction to a lead vehicle braking while the far-field AI shortcut is active;
- brake-light activation on the first small deceleration step;
- bounded per-spawn driver aggression/reaction-time variation and class-specific heavy/emergency profiles;
- oriented-box collision impulse/damage and no-collision behavior for vertically separated road decks;
- traffic braking for a stationary player occupying its lane.

## Validation status

The host GitHub Actions workflow compiles and executes `tests/run_tests.cpp` on Ubuntu. The complete suite passed on commit `680d7a11ffb26b1a4ff8ae6846ecdbe799acac11` (run `50905071941`), including immediate brake-light response, closest-road AABB projection before/after origin shifts, far-field braking, player-lane avoidance, oriented-box collision/damage, vertical deck separation, road continuity/diversity, autopilot, grip, traffic, and audio checks. The host build uses `-Werror` and passed. The separate PSP workflow compiles the game and packages `EBOOT.PBP`; a successful build is not a runtime test on physical PSP hardware or an emulator.
