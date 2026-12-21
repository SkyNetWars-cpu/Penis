#include "VehiclePhysics.h"
#include "MathUtil.h"
#include <cmath>

namespace ac {

static float getCorneringStiffness(VehicleKind kind) {
    switch (kind) {
        case VK_MOTORCYCLE: return 9.5f;
        case VK_POLICE:     return 8.6f;
        case VK_PLAYER_TAXI:return 8.2f;
        case VK_TAXI:
        case VK_SEDAN:      return 7.6f;
        case VK_VAN:        return 6.4f;
        case VK_AMBULANCE:  return 6.6f;
        case VK_BUS:        return 5.4f;
        case VK_TRUCK:      return 5.0f;
        case VK_FIRE:       return 5.2f;
        default:            return 7.0f;
    }
}

static float getWheelbase(const Vehicle& v) {
    if (v.kind == VK_MOTORCYCLE) return v.length * 0.62f;
    if (v.kind == VK_BUS || v.kind == VK_TRUCK || v.kind == VK_FIRE) return v.length * 0.64f;
    return v.length * 0.60f;
}

PhysicsStepResult VehiclePhysics::update(Vehicle& v, float dt, float throttleIn, float brakeIn, float steerIn,
                                         SurfaceType surf, float weatherGrip, float simTime,
                                         float tireUpg, float suspUpg, float relUpg) const {
    VehiclePhysicsState& p = v.phys;
    p.throttle = clampf(throttleIn, 0.0f, 1.0f);
    p.brake = clampf(brakeIn, 0.0f, 1.0f);

    float maxSteer = (v.kind == VK_MOTORCYCLE) ? 0.64f : (v.kind == VK_BUS || v.kind == VK_TRUCK) ? 0.56f : 0.62f;
    float steerRate = (v.kind == VK_BUS || v.kind == VK_TRUCK) ? 6.8f : 11.0f;
    float targetSteer = clampf(steerIn, -maxSteer, maxSteer);
    p.steerAngle += (targetSteer - p.steerAngle) * clampf(dt * steerRate, 0.0f, 1.0f);

    // Surface & tire grip curve
    float surfGrip = (surf == SURF_COBBLE) ? 0.82f : ((surf == SURF_BRIDGE) ? 0.92f : 1.0f);
    float tireHealth = v.isPlayerTaxi ? clampf(1.0f - (p.tireWear / 100.0f) * 0.38f, 0.62f, 1.0f) : 1.0f;
    float mu = clampf(weatherGrip * surfGrip * tireUpg * tireHealth, 0.48f, 1.25f);

    float fx = std::cos(p.heading), fy = std::sin(p.heading);
    float rx = -fy, ry = fx;
    float fwdVel = p.vx * fx + p.vy * fy;
    float latVel = p.vx * rx + p.vy * ry;
    float prevSpeed = fwdVel;

    // 5-speed automatic transmission with shift hysteresis & realistic mid-band torque curve
    float speedAbs = std::fabs(fwdVel);
    float top = (v.maxSpeed > 80.0f) ? v.maxSpeed : 80.0f;
    if (fwdVel < -4.0f) {
        p.gear = -1;
        p.rpm = clampf(0.24f + speedAbs / 48.0f, 0.18f, 1.0f);
    } else if (speedAbs < 4.0f) {
        p.gear = 1;
        p.rpm = 0.16f + p.throttle * 0.22f;
    } else {
        float ratio = speedAbs / top;
        static const float UP_SHIFT[5] = {0.22f, 0.42f, 0.63f, 0.83f, 2.0f};
        static const float DN_SHIFT[5] = {0.0f, 0.16f, 0.34f, 0.54f, 0.74f};
        int g = (p.gear < 1) ? 1 : (p.gear > 5 ? 5 : p.gear);
        if (ratio > UP_SHIFT[g - 1] && g < 5) g++;
        else if (ratio < DN_SHIFT[g - 1] && g > 1) g--;
        p.gear = g;
        float bMin = (g == 1) ? 0.0f : DN_SHIFT[g - 1];
        float bMax = (g == 5) ? 1.0f : UP_SHIFT[g - 1];
        p.rpm = clampf(0.28f + ((ratio - bMin) / ((bMax - bMin) > 0.05f ? (bMax - bMin) : 0.2f)) * 0.64f + p.throttle * 0.08f, 0.24f, 0.99f);
    }

    // Torque curve peaks around 0.55..0.75 RPM; engine braking applies off-throttle
    float torqueCurve = 0.68f + 0.50f * std::sin(clampf(p.rpm, 0.1f, 0.98f) * PI_F);
    float gearMult = (p.gear == -1) ? 1.35f : (1.55f - (p.gear - 1) * 0.18f);
    float fuelMult = (!v.isPlayerTaxi || p.fuel > 0.0f) ? 1.0f : 0.15f;

    float tractionCap = mu * 310.0f;
    float engForce = v.accelPower * p.throttle * torqueCurve * gearMult * fuelMult;
    if (engForce > tractionCap) engForce = tractionCap;

    float brkForce = v.brakePower * p.brake * clampf(mu, 0.58f, 1.15f);
    float aeroDrag = 0.0044f * fwdVel * speedAbs;
    float rolling = (speedAbs > 0.5f) ? ((fwdVel > 0.0f) ? 13.5f : -13.5f) : 0.0f;
    float engBrake = (p.throttle < 0.05f && speedAbs > 10.0f) ? (fwdVel * 0.34f) : 0.0f;

    float netAccel = (p.brake > 0.04f && speedAbs > 3.0f)
        ? -((fwdVel > 0.0f) ? 1.0f : -1.0f) * brkForce - aeroDrag
        : engForce - rolling - aeroDrag - engBrake;

    float newFwd = fwdVel + netAccel * dt;
    if (p.brake > 0.06f && speedAbs < 34.0f && (newFwd * fwdVel <= 0.0f)) newFwd = 0.0f;
    if (p.throttle < 0.02f && speedAbs < 4.0f && p.brake > 0.02f) newFwd = 0.0f;
    if (newFwd > v.maxSpeed) newFwd += (v.maxSpeed - newFwd) * clampf(dt * 4.2f, 0.0f, 1.0f);
    if (newFwd < -v.maxSpeed * 0.28f) newFwd = -v.maxSpeed * 0.28f;

    // Ackermann bicycle kinematics blended with Pacejka-style lateral tire slip cap
    float wb = getWheelbase(v);
    float effSteer = p.steerAngle * clampf(0.80f + mu * 0.25f, 0.72f, 1.05f);
    float kinYaw = (std::fabs(newFwd) > 2.5f) ? (newFwd / wb) * std::tan(effSteer) : 0.0f;
    float maxYawForGrip = (mu * 290.0f) / (std::fabs(newFwd) + 45.0f);
    float maxYaw = (maxYawForGrip < 3.4f) ? maxYawForGrip : 3.4f;
    if (std::fabs(newFwd) > 2.5f && std::fabs(kinYaw) > maxYaw) {
        kinYaw = (kinYaw > 0.0f) ? maxYaw : -maxYaw;
    }
    p.angularVel += (kinYaw - p.angularVel) * clampf(dt * 12.0f, 0.0f, 1.0f);
    p.heading = wrapAngle(p.heading + p.angularVel * dt);

    // Simplified Pacejka lateral tire force (smooth grip, slight wet-surface slip)
    float slip = (speedAbs > 8.0f) ? std::atan2(latVel, speedAbs + 6.0f) : 0.0f;
    float latStiff = getCorneringStiffness(v.kind) * mu;
    float latAccel = clampf(-latStiff * slip * (speedAbs + 26.0f), -mu * 280.0f, mu * 280.0f);
    float newLat = (latVel + latAccel * dt) * std::exp(-dt * (5.2f * mu + 2.8f));
    if (speedAbs < 6.0f) newLat *= 0.6f;

    float nfx = std::cos(p.heading), nfy = std::sin(p.heading);
    float nrx = -nfy, nry = nfx;
    p.vx = nfx * newFwd + nrx * newLat;
    p.vy = nfy * newFwd + nry * newLat;
    p.x += p.vx * dt;
    p.y += p.vy * dt;

    p.speed = std::sqrt(p.vx * p.vx + p.vy * p.vy);
    p.accel = (newFwd - prevSpeed) / ((dt > 0.008f) ? dt : 0.008f);
    v.reversing = (newFwd < -4.0f);

    // Suspension pitch, body roll & road surface vibration
    float soft = 1.0f / suspUpg;
    float loadLong = clampf(p.accel / 195.0f, -1.0f, 1.0f);
    float loadLat = clampf((newFwd * p.angularVel) / 130.0f, -1.0f, 1.0f);
    p.pitch += (loadLong * soft - p.pitch) * clampf(dt * 9.0f, 0.0f, 1.0f);
    p.roll += (loadLat * soft - p.roll) * clampf(dt * 8.5f, 0.0f, 1.0f);
    float surfBuzz = (surf == SURF_COBBLE) ? 0.52f * clampf(p.speed / 70.0f, 0.0f, 1.0f) :
                     (surf == SURF_BRIDGE) ? 0.18f * clampf(p.speed / 95.0f, 0.0f, 1.0f) : 0.05f;
    p.vib = std::sin(simTime * 24.0f + p.x * 0.05f) * (surfBuzz + p.throttle * 0.08f);

    v.braking = (p.brake > 0.10f && p.speed > 5.0f);
    v.blinkerTimer = (v.blinker != 0) ? (v.blinkerTimer + dt) : 0.0f;

    if (v.isPlayerTaxi && p.speed > 6.0f) {
        p.fuel = clampf(p.fuel - dt * (0.042f + p.throttle * 0.048f) / relUpg, 0.0f, 100.0f);
        p.tireWear = clampf(p.tireWear + dt * (0.012f + (v.braking ? 0.032f : 0.0f) + std::fabs(newLat) * 0.0005f) / relUpg, 0.0f, 100.0f);
    }

    PhysicsStepResult res{false, false, 0.0f};
    res.hardBraking = (v.braking && p.accel < -115.0f && p.speed > 52.0f);
    if (res.hardBraking) res.skidIntensity = clampf((std::fabs(p.accel) - 105.0f) / 140.0f, 0.0f, 1.0f);
    else if (std::fabs(newLat) > 22.0f) res.skidIntensity = clampf(std::fabs(newLat) / 60.0f, 0.0f, 0.85f);
    return res;
}

bool VehiclePhysics::constrainToRoad(Vehicle& v, const RoadNetwork& net, const RoadEdge* nextEdge) const {
    if (v.currentEdge < 0 || v.currentEdge >= net.edgeCount) return false;
    const RoadEdge& e = net.edges[v.currentEdge];

    // Inside intersection box near start/end node, allow smooth turning across pavement
    const RoadNode& nA = net.nodes[e.from];
    const RoadNode& nB = net.nodes[e.to];
    float dNodeA = distf(v.phys.x, v.phys.y, nA.x, nA.y);
    float dNodeB = distf(v.phys.x, v.phys.y, nB.x, nB.y);

    // Roundabout ring radial containment
    if (e.isRoundabout) {
        float rx = v.phys.x - RB_CX;
        float ry = v.phys.y - RB_CY;
        float rad = std::sqrt(rx * rx + ry * ry);
        float minR = RB_R - RB_W * 0.44f + v.width * 0.45f;
        float maxR = RB_R + RB_W * 0.44f - v.width * 0.45f;
        if (rad > 1.0f && (rad < minR || rad > maxR)) {
            float clampedR = clampf(rad, minR, maxR);
            float nx = rx / rad, ny = ry / rad;
            v.phys.x = RB_CX + nx * clampedR;
            v.phys.y = RB_CY + ny * clampedR;
            float vn = v.phys.vx * nx + v.phys.vy * ny;
            if ((rad < minR && vn < 0.0f) || (rad > maxR && vn > 0.0f)) {
                v.phys.vx -= vn * nx * 1.15f;
                v.phys.vy -= vn * ny * 1.15f;
            }
            return true;
        }
        return false;
    }

    // Also allow smooth transition if inside upcoming edge pavement
    if (nextEdge && !nextEdge->isRoundabout) {
        float nx = -nextEdge->dirY, ny = nextEdge->dirX;
        float nproj = (v.phys.x - nextEdge->cx1) * nextEdge->dirX + (v.phys.y - nextEdge->cy1) * nextEdge->dirY;
        float nlat = std::fabs((v.phys.x - nextEdge->cx1) * nx + (v.phys.y - nextEdge->cy1) * ny);
        if (nproj >= -16.0f && nproj <= nextEdge->length + 12.0f && nlat <= nextEdge->roadWidth * 0.46f) {
            return false;
        }
    }

    // Keep smoothly inside the active node intersection disk (prevents false bumps while turning)
    float intRad = e.roadWidth * 0.62f;
    if (dNodeA < intRad || dNodeB < intRad) return false;

    // Signed offset from road CENTERLINE (keeps cars off sidewalks on both sides!)
    float nx = -e.dirY, ny = e.dirX;
    float latFromCenter = (v.phys.x - e.cx1) * nx + (v.phys.y - e.cy1) * ny;
    float halfPave = e.roadWidth * 0.47f - v.width * 0.42f;
    if (halfPave < 6.0f) halfPave = 6.0f;

    // Stay in own half on two-way roads unless dodging a blocked edge
    float minLat = -halfPave;
    float maxLat = halfPave;
    if (!e.oneWay && !v.sirenActive && e.blockedUntil <= 0.0f) {
        minLat = 1.0f; // slight divider margin prevents drifting into oncoming traffic
    }

    if (latFromCenter < minLat || latFromCenter > maxLat) {
        float target = clampf(latFromCenter, minLat, maxLat);
        float corr = target - latFromCenter;
        v.phys.x += nx * corr;
        v.phys.y += ny * corr;
        float vn = v.phys.vx * nx + v.phys.vy * ny;
        if ((corr > 0.0f && vn < 0.0f) || (corr < 0.0f && vn > 0.0f)) {
            v.phys.vx -= vn * nx * 1.15f;
            v.phys.vy -= vn * ny * 1.15f;
            v.phys.speed *= 0.94f;
        }
        return true;
    }
    return false;
}

float VehiclePhysics::resolveCollision(Vehicle& a, Vehicle& b) const {
    float dx = b.phys.x - a.phys.x;
    float dy = b.phys.y - a.phys.y;
    float d = std::sqrt(dx * dx + dy * dy);
    float rA = (a.length * 0.36f + a.width * 0.28f);
    float rB = (b.length * 0.36f + b.width * 0.28f);
    float minD = rA + rB;
    if (d <= 0.001f || d >= minD) return 0.0f;

    float nx = dx / d, ny = dy / d;
    float overlap = minD - d;
    float totalM = a.mass + b.mass;
    float aShare = b.mass / totalM;
    float bShare = a.mass / totalM;

    a.phys.x -= nx * overlap * aShare;
    a.phys.y -= ny * overlap * aShare;
    b.phys.x += nx * overlap * bShare;
    b.phys.y += ny * overlap * bShare;

    float rvx = b.phys.vx - a.phys.vx;
    float rvy = b.phys.vy - a.phys.vy;
    float relN = rvx * nx + rvy * ny;
    if (relN > 0.0f) return 0.0f;

    float restitution = 0.26f;
    float imp = (-(1.0f + restitution) * relN) / (1.0f / a.mass + 1.0f / b.mass);
    a.phys.vx -= (imp * nx) / a.mass;
    a.phys.vy -= (imp * ny) / a.mass;
    b.phys.vx += (imp * nx) / b.mass;
    b.phys.vy += (imp * ny) / b.mass;

    // Slight realistic yaw kick on off-center impact
    float crossA = std::cos(a.phys.heading) * ny - std::sin(a.phys.heading) * nx;
    float crossB = std::cos(b.phys.heading) * (-ny) - std::sin(b.phys.heading) * (-nx);
    float strength = std::fabs(relN);
    if (strength > 18.0f) {
        a.phys.angularVel += clampf(crossA * strength * 0.012f * aShare, -0.8f, 0.8f);
        b.phys.angularVel += clampf(crossB * strength * 0.012f * bShare, -0.8f, 0.8f);
        a.phys.pitch += clampf(-0.35f * aShare, -0.8f, 0.8f);
        b.phys.pitch += clampf(0.35f * bShare, -0.8f, 0.8f);
    }

    if (strength > 32.0f) {
        float dmg = clampf((strength - 28.0f) * 0.075f, 0.0f, 18.0f);
        a.phys.damage = clampf(a.phys.damage + dmg * aShare * 1.3f, 0.0f, 100.0f);
        b.phys.damage = clampf(b.phys.damage + dmg * bShare * 1.3f, 0.0f, 100.0f);
    }
    return strength;
}

} // namespace ac
