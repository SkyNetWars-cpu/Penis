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
