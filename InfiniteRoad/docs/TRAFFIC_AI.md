# Traffic AI: behavior and validation

## Current behavior

- Vehicles use deterministic, per-spawn target-speed variation by vehicle class.
- Same-direction following uses longitudinal headway and speed matching.
- Overtaking is available in both travel directions, is restricted to suitable road sections, and continuously checks the passing corridor.
- An active pass is cancelled when oncoming or same-direction traffic enters the corridor.
- Traffic reacts to the player using road-relative gap and time-to-collision estimates.
- Emergency vehicles with an active siren request a corridor: nearby traffic (including far-field simulated traffic) moves toward the outer shoulder of its own travel direction, reduces target speed, and cancels an active pass. The yield rule does not instruct traffic to cross the road centre line.
- Traffic collision detection uses oriented-box SAT, followed by a normal impulse and a damage cooldown.

## Regression coverage

`tests/run_tests.cpp` includes:
- pass initiation when the passing lane is clear;
- pass cancellation when an oncoming vehicle enters the passing lane;
- mirrored pass initiation for traffic travelling in the reverse direction;
- shoulder yielding and deceleration for an emergency vehicle approaching from behind;
- emergency yielding while the regular far-field AI shortcut is active.

## Validation status

The PSP GitHub Actions workflow compiles the game and packages `EBOOT.PBP`. It does not compile or execute `tests/run_tests.cpp`; the regression cases are source-level additions until a host test harness is wired to PSP-independent audio and platform abstractions. A successful PSP build is not a runtime test on physical PSP hardware or an emulator.
