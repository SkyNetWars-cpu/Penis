import { SurfaceType, Vehicle } from './types';

function normalizeAngle(a: number): number {
  while (a > Math.PI) a -= Math.PI * 2;
  while (a < -Math.PI) a += Math.PI * 2;
  return a;
}

export class VehiclePhysics {
  public update(
    v: Vehicle,
    dt: number,
    throttleInput: number,
    brakeInput: number,
    steerInput: number,
    surface: SurfaceType,
    weatherGrip: number,
    tireUpgradeFactor = 1.0,
    suspensionUpgradeFactor = 1.0,
  ): { hardBraking: boolean; skidIntensity: number } {
    const p = v.phys;
    p.throttle = Math.max(0, Math.min(1, throttleInput));
    p.brake = Math.max(0, Math.min(1, brakeInput));

    const targetSteer = Math.max(-0.56, Math.min(0.56, steerInput));
    p.steerAngle += (targetSteer - p.steerAngle) * Math.min(1, dt * 8.5);

    // Surface traction multiplier
    const surfaceGrip = surface === 'cobble' ? 0.88 : surface === 'bridge' ? 0.94 : 1.0;
    const tireHealthMult = v.isPlayerTaxi ? Math.max(0.65, 1.0 - (p.tireWear / 100) * 0.35) : 1.0;
    const grip = Math.min(1.2, weatherGrip * surfaceGrip * tireUpgradeFactor * tireHealthMult);

    // Forward & lateral unit vectors
    const fx = Math.cos(p.heading);
    const fy = Math.sin(p.heading);
    const rx = -fy;
    const ry = fx;

    const forwardVel = p.vx * fx + p.vy * fy;
    const lateralVel = p.vx * rx + p.vy * ry;

    const prevSpeed = forwardVel;

    // Engine propulsion & braking
    const engineForce = v.accelPower * p.throttle * (p.fuel > 0 || !v.isPlayerTaxi ? 1.0 : 0.15);
    const brakeForce = v.brakePower * p.brake * Math.max(0.62, grip);
    const drag = 0.28 + Math.abs(forwardVel) * 0.0042;
    const rollingResistance = forwardVel !== 0 ? Math.sign(forwardVel) * 14 : 0;

    let netAccel = 0;
    if (p.brake > 0.05 && Math.abs(forwardVel) > 6) {
      netAccel = -Math.sign(forwardVel) * brakeForce;
    } else {
      netAccel = engineForce - rollingResistance - forwardVel * drag;
    }

    // Clamp top speed
    let newForward = forwardVel + netAccel * dt;
    if (p.brake > 0.08 && Math.sign(newForward) !== Math.sign(forwardVel) && Math.abs(forwardVel) < 28) {
      newForward = 0;
    }
    if (newForward > v.maxSpeed) newForward += (v.maxSpeed - newForward) * Math.min(1, dt * 4);
    if (newForward < -v.maxSpeed * 0.32) newForward = -v.maxSpeed * 0.32;

    // Kinematic-dynamic bicycle turning model with slip resistance
    const wheelBase = v.length * 0.68;
    const speedForTurn = Math.abs(newForward);
    const effectiveSteer = p.steerAngle * Math.min(1, grip);
    const targetAngVel =
      speedForTurn > 4 ? (newForward / wheelBase) * Math.tan(effectiveSteer) : 0;
    const clampedAngVel = Math.max(-2.6, Math.min(2.6, targetAngVel));
    p.angularVel += (clampedAngVel - p.angularVel) * Math.min(1, dt * 9.5);
    p.heading = normalizeAngle(p.heading + p.angularVel * dt);

    // Lateral damping (grip keeps car on its arc; lower grip in rain adds slight drift feel)
    const latDamp = Math.exp(-dt * (6.2 * grip + 2.2));
    const newLateral = lateralVel * latDamp;

    // Reconstruct world velocity along updated heading
    const nfx = Math.cos(p.heading);
    const nfy = Math.sin(p.heading);
    const nrx = -nfy;
    const nry = nfx;

    p.vx = nfx * newForward + nrx * newLateral;
    p.vy = nfy * newForward + nry * newLateral;
    p.x += p.vx * dt;
    p.y += p.vy * dt;

    p.speed = Math.hypot(p.vx, p.vy);
    p.accel = (newForward - prevSpeed) / Math.max(0.008, dt);
    v.reversing = newForward < -4;

    // Gearbox & RPM simulation
    if (v.reversing) {
      p.gear = -1;
      p.rpm = Math.min(1, 0.25 + Math.abs(newForward) / 45);
    } else if (p.speed < 4) {
      p.gear = 1;
      p.rpm = 0.16 + p.throttle * 0.18;
    } else {
      const ratio = p.speed / Math.max(80, v.maxSpeed);
      if (ratio < 0.22) p.gear = 1;
      else if (ratio < 0.42) p.gear = 2;
      else if (ratio < 0.64) p.gear = 3;
      else if (ratio < 0.84) p.gear = 4;
      else p.gear = 5;
      const bandMin = (p.gear - 1) * 0.2;
      p.rpm = Math.max(0.22, Math.min(0.98, 0.26 + ((ratio - bandMin) / 0.24) * 0.66 + p.throttle * 0.08));
    }

    // Suspension pitch (dive on brake, squat on accel) & body roll on turns
    const soft = 1.0 / suspensionUpgradeFactor;
    const targetPitch = Math.max(-1, Math.min(1, p.accel / 210)) * soft;
    const targetRoll = Math.max(-1, Math.min(1, (newForward * p.angularVel) / 145)) * soft;
    p.pitch += (targetPitch - p.pitch) * Math.min(1, dt * 8);
    p.roll += (targetRoll - p.roll) * Math.min(1, dt * 8);
    const cobbleBuzz = surface === 'cobble' ? 0.45 * Math.min(1, p.speed / 80) : 0.08;
    p.vib = Math.sin(performance.now() * 0.032 + p.x * 0.04) * (cobbleBuzz + (p.throttle * 0.12));

    v.braking = p.brake > 0.12 && p.speed > 5;

    // Signals blink animation
    if (v.blinker !== 'none') {
      v.blinkerTimer += dt;
    } else {
      v.blinkerTimer = 0;
    }

    // Taxi wear & fuel consumption (gentle so it plays nicely as an ambient sim)
    if (v.isPlayerTaxi && p.speed > 6) {
      p.fuel = Math.max(0, p.fuel - dt * (0.042 + p.throttle * 0.048));
      p.tireWear = Math.min(100, p.tireWear + dt * (0.012 + (v.braking ? 0.035 : 0)));
    }

    const hardBraking = v.braking && p.accel < -115 && p.speed > 55;
    const skidIntensity = hardBraking
      ? Math.min(1, (Math.abs(p.accel) - 105) / 140)
      : Math.abs(newLateral) > 26
        ? Math.min(0.85, Math.abs(newLateral) / 65)
        : 0;

    return { hardBraking, skidIntensity };
  }

  public resolveCollision(a: Vehicle, b: Vehicle): number {
    const dx = b.phys.x - a.phys.x;
    const dy = b.phys.y - a.phys.y;
    const dist = Math.hypot(dx, dy);
    const minDist = (a.length * 0.44 + b.length * 0.44 + (a.width + b.width) * 0.22) * 0.72;
    if (dist <= 0.001 || dist >= minDist) return 0;

    const nx = dx / dist;
    const ny = dy / dist;
    const overlap = minDist - dist;
    const totalMass = a.mass + b.mass;
    const aShare = b.mass / totalMass;
    const bShare = a.mass / totalMass;

    a.phys.x -= nx * overlap * aShare;
    a.phys.y -= ny * overlap * aShare;
    b.phys.x += nx * overlap * bShare;
    b.phys.y += ny * overlap * bShare;

    const rvx = b.phys.vx - a.phys.vx;
    const rvy = b.phys.vy - a.phys.vy;
    const relNormal = rvx * nx + rvy * ny;
    if (relNormal > 0) return 0;

    const restitution = 0.22;
    const impulse = (-(1 + restitution) * relNormal) / (1 / a.mass + 1 / b.mass);
    const ix = impulse * nx;
    const iy = impulse * ny;

    a.phys.vx -= ix / a.mass;
    a.phys.vy -= iy / a.mass;
    b.phys.vx += ix / b.mass;
    b.phys.vy += iy / b.mass;

    const impactStrength = Math.abs(relNormal);
    if (impactStrength > 35) {
      const dmg = Math.min(18, (impactStrength - 30) * 0.08);
      a.phys.damage = Math.min(100, a.phys.damage + dmg * aShare * 1.4);
      b.phys.damage = Math.min(100, b.phys.damage + dmg * bShare * 1.4);
      a.phys.angularVel += (Math.random() - 0.5) * 0.8;
      b.phys.angularVel += (Math.random() - 0.5) * 0.8;
    }
    return impactStrength;
  }
}
