# Physics verification checkpoint

## Changes in this checkpoint

- HUD now reports live tire grip, lateral acceleration in g, pitch/roll angles, lateral road offset, off-road factor, and each wheel's contact/compression state.
- The wheel model now shows suspension struts and keeps grounded tire bottoms aligned to the sampled road height.
- Suspension load now influences chassis ride-height target instead of using only a fixed ground offset.
- Corrected pitch transfer sign: front spring compression now pitches the nose down; braking acceleration also pitches the nose down.

## Validation

- PSP CI build for HUD telemetry integration: passed, workflow run 50898806552, commit 63578634a93b195ef42a7c29f744dbc58bee2dcc.
- The later suspension and wheel-rendering commits have not yet been covered by a completed CI run at this checkpoint.
- No PPSSPP or physical PSP runtime test has been performed.
- Existing host test suite includes an autopilot/braking/grip smoke test, but does not yet contain isolated suspension-contact, pitch-transfer, roll-transfer, or airborne-fall assertions.

## Remaining engineering work

1. Add deterministic suspension and tire-force tests using a controllable test surface.
2. Replace heading-velocity interpolation with a tire slip-angle/lateral-force model, bounded by surface grip.
3. Couple wheel contact forces into chassis heave, pitch, and roll with fixed-step integration.
4. Add collision response for roadside props and traffic, not only corridor boundary correction.
5. Verify telemetry and handling in PPSSPP at 30 FPS and on PSP hardware if available.

This checkpoint records implemented behavior separately from unverified runtime behavior.


## Autopilot and tire handling update (2026-12-21)

- Autopilot now samples the road at near, mid, and far look-ahead distances and plans corner speed from measured curvature, surface grip, and a braking-distance estimate instead of three fixed curvature buckets.
- Clear-road cruise target raised from 30.0 m/s to 41.5 m/s (about 149 km/h); the vehicle speed clamp remains 44.0 m/s (about 158 km/h).
- Passing logic checks for oncoming traffic and vehicles occupying the passing lane. It abandons an unsafe pass and only applies an oncoming-traffic speed reduction when the bot is committed to the left lane.
- Engine acceleration increased from 11.2 to 12.2 m/s² and high-speed torque falloff reduced, so the car can approach its rated speed instead of asymptotically stalling below it.
- Replaced direct world-velocity blending with a vehicle-local lateral slip velocity damped by a tire-force acceleration limit derived from surface and weather grip. This is a bounded arcade tire model, not a full Pacejka model or a complete four-wheel force simulation.

### Code checkpoints

- Autopilot look-ahead, curvature/braking planner and safe passing: `aea971d5fe9acd585a8376ac0f61b11f1bd7532a`.
- Avoid unnecessary braking for oncoming traffic outside a passing maneuver: `30c48e5f1facf69ed329858d47dca18f4ba30cae`.
- Grip-limited lateral slip model: `74a4bfe3d6cb3df27c0985a20c063ce083dfa13c`.
- Higher cruise target and stronger acceleration: `69e5e71c753b46a3bf8849444e330b63afa98e7e`, `2528121052e7ab2ad1bfc84d5e2823ded0c75066`.

### Validation status

- PSP CI passed for the initial autopilot and safe-passing revisions (workflow runs 50899673970 and 50899723772).
- The later cruise/engine tuning commits are awaiting their PSP CI result.
- CI builds the PSP executable; it does not run the host simulation test suite or validate handling in PPSSPP.
- Runtime driving, overtaking edge cases, braking points, and maximum-speed behavior still require in-game verification.


## Traffic AI safety pass (2026-12-21)

- Traffic now evaluates the passing lane continuously while an overtake is active, including oncoming vehicles and same-direction vehicles already occupying that lane.
- An active pass is cancelled immediately when its safety envelope becomes occupied; the vehicle returns its target to its own lane and brakes when the threat is close.
- A vehicle remains in the passing lane until it has cleared the slower vehicle, then waits briefly before returning, rather than returning after a fixed timer regardless of progress.
- Player interaction now uses road-relative lateral position and time-to-collision. Same-direction traffic matches player speed when following closely; oncoming traffic yields speed when the player occupies its lane.
- Added regression coverage in `tests/run_tests.cpp` for initiating a pass with a clear lane and aborting it when oncoming traffic appears.

### Code checkpoints

- Continuous pass-lane safety checks and player TTC response: `699f6a6b8615231d5fa59e8d4dd56ae2955d99dc`.
- Hold passing lane until clear and return with a short delay: `5f85353df314539729235b09af762e6778a1d8ab`.
- Overtake regression test: `28499e93a8f81948a9dd0860d115f5975f178841`.

### Validation

- PSP CI passed for the first traffic safety implementation (run 50900270134).
- Follow-up traffic lane-return and test commits are queued/running; the PSP workflow compiles the game but does not compile `tests/run_tests.cpp`.
- The new regression test is added but is not yet host-executed. PPSSPP/PSP runtime behavior remains unverified.


## Vehicle-to-traffic collision response (2026-12-21)

- Replaced world-axis overlap checks with a four-axis oriented-box SAT test using both vehicle headings and dimensions. This reduces false collisions when cars are angled relative to the world axes on bends.
- Collision resolution now separates along the minimum-penetration axis and applies an impulse only when relative velocity is closing along the contact normal.
- Player speed is reduced from the collision impulse; damage is rate-limited with a 0.55-second cooldown to avoid adding damage every rendered frame while two boxes remain overlapped.
- Horn cooldown remains independent from collision-damage cooldown.

### Code checkpoints

- OBB collision and contact-normal impulse: `a6f83945bac7ec717c19c6b9293818077311a516`.
- Collision cooldown state and reset: `ce2a1966f88ce7bfca6e4ae1e6035374a30ada83`, `7d12cb60c9f2364905e5f26917272b7fcb1155bc`.

### Validation

- The previous traffic overtake regression-test commit compiled through PSP CI (run 50900395996); the PSP workflow does not compile or execute the host test source.
- Collision-response commits are queued for PSP CI at the time of this checkpoint.
- OBB collision behavior and impact tuning still need PPSSPP/PSP runtime verification.
