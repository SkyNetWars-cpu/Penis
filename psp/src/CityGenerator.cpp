#include "CityGenerator.h"
#include "MathUtil.h"
#include <cstring>

namespace ac {

DistrictId CityGenerator::getDistrictAt(float x, float y) const {
    if (x >= RIVER_X1 && y >= 1680.0f) return DIST_NIGHTLIFE;
    if (x < 900.0f && y < 1250.0f) return DIST_INDUSTRIAL;
    if (x < 900.0f) return DIST_RESIDENTIAL;
    if (x < RIVER_X0 && y < 830.0f) return DIST_BUSINESS;
    if (x < RIVER_X0 && y < 1950.0f) return DIST_DOWNTOWN;
    if (x >= RIVER_X1 && y < 1680.0f) return DIST_OLDTOWN;
    return DIST_NIGHTLIFE;
}

const char* CityGenerator::getDistrictName(DistrictId id) const {
    switch (id) {
        case DIST_INDUSTRIAL: return "INDUSTRIAL";
        case DIST_RESIDENTIAL: return "RESIDENTIAL";
        case DIST_BUSINESS: return "BUSINESS";
        case DIST_DOWNTOWN: return "DOWNTOWN";
        case DIST_OLDTOWN: return "OLD TOWN";
        case DIST_NIGHTLIFE: return "NIGHTLIFE";
        default: return "CITY";
    }
}

Vec2 CityGenerator::getDistrictCenter(DistrictId id) const {
    const Rect& r = districts[id].bounds;
    return {r.x + r.w * 0.5f, r.y + r.h * 0.5f};
}

void CityGenerator::addProp(PropKind k, float x, float y, float r, float angle, uint32_t c1, uint32_t c2) {
    if (propCount >= MAX_PROPS) return;
    props[propCount++] = {k, x, y, r, angle, c1, c2};
}

void CityGenerator::addPOI(const char* name, POIKind kind, DistrictId d, float x, float y,
                           float curbX, float curbY, float heading, int nodeId, uint32_t accent) {
    if (poiCount >= MAX_POIS) return;
    PointOfInterest& p = pois[poiCount];
    p.id = poiCount;
    p.x = x; p.y = y;
    p.curbX = curbX; p.curbY = curbY;
    p.heading = heading;
    p.nodeId = nodeId;
    p.kind = kind;
    p.district = d;
    p.accent = accent;
    std::strncpy(p.name, name, sizeof(p.name) - 1);
    p.name[sizeof(p.name) - 1] = '\0';
    poiCount++;
}

void CityGenerator::generate(uint32_t seed) {
    FastRng rng(seed);
    network.reset();
    buildingCount = 0;
    sidewalkCount = 0;
    parkCount = 0;
    parkingLotCount = 0;
    propCount = 0;
    poiCount = 0;

    districts[0] = {DIST_INDUSTRIAL,  "INDUSTRIAL",  {0, 0, 900, 1250}};
    districts[1] = {DIST_RESIDENTIAL, "RESIDENTIAL", {0, 1250, 900, 1310}};
    districts[2] = {DIST_BUSINESS,    "BUSINESS",    {900, 0, 1265, 830}};
    districts[3] = {DIST_DOWNTOWN,    "DOWNTOWN",    {900, 830, 1265, 1120}};
    districts[4] = {DIST_OLDTOWN,     "OLD TOWN",    {2355, 0, 1245, 1680}};
    districts[5] = {DIST_NIGHTLIFE,   "NIGHTLIFE",   {900, 1950, 2700, 610}};

    static const float COL_X[8] = {240, 680, 1120, 1580, 2020, 2500, 2940, 3360};
    static const float ROW_Y[6] = {220, 620, 1040, 1460, 1900, 2340};

    bridges[0] = {ROW_Y[1], RIVER_X0 - 24, RIVER_X1 + 24, 78};
    bridges[1] = {ROW_Y[3], RIVER_X0 - 24, RIVER_X1 + 24, 88};
    bridges[2] = {ROW_Y[4], RIVER_X0 - 24, RIVER_X1 + 24, 76};

    int grid[8][6];
    for (int c = 0; c < 8; ++c) {
        for (int r = 0; r < 6; ++r) {
            if (c == 2 && r == 3) { grid[c][r] = -1; continue; }
            bool isBorder = (c == 0 || c == 7 || r == 0 || r == 5);
            bool hasLight = !isBorder && !(c == 6 && r == 2);
            grid[c][r] = network.addNode(COL_X[c], ROW_Y[r], hasLight, false,
                                         static_cast<float>((c * 3 + r * 5) % 4) * 5.2f,
                                         getDistrictAt(COL_X[c], ROW_Y[r]));
        }
    }

    // 8-node counter-clockwise roundabout ring
    int rb[8];
    for (int i = 0; i < 8; ++i) {
        float a = -static_cast<float>(i) * (PI_F / 4.0f);
        rb[i] = network.addNode(RB_CX + std::cos(a) * RB_R, RB_CY + std::sin(a) * RB_R,
                                false, true, 0.0f, DIST_DOWNTOWN);
    }
    for (int i = 0; i < 8; ++i) {
        network.addDirectedEdge(rb[i], rb[(i + 1) % 8], RB_W, 0.0f, true, SURF_ASPHALT,
                                120.0f, DIST_DOWNTOWN, false, true);
    }

    // Horizontal roads
    for (int r = 0; r < 6; ++r) {
        for (int c = 0; c < 7; ++c) {
            if (c == 4 && r != 1 && r != 3 && r != 4) continue;
            bool isBr = (c == 4);
            if (r == 3 && c == 1) {
                network.addRoadSegment(grid[1][3], rb[4], 80.0f, false, SURF_ASPHALT, 165.0f, DIST_DOWNTOWN, false);
                continue;
            }
            if (r == 3 && c == 2) {
                network.addRoadSegment(rb[0], grid[3][3], 84.0f, false, SURF_ASPHALT, 175.0f, DIST_DOWNTOWN, false);
                continue;
            }
            bool oneWay = (c >= 5 && r == 2);
            SurfaceType surf = isBr ? SURF_BRIDGE : ((c >= 5 && r <= 3) ? SURF_COBBLE : SURF_ASPHALT);
            float rw = isBr ? ((r == 3) ? 88.0f : 76.0f) : (oneWay ? 48.0f : ((r == 1 || r == 3) ? 82.0f : 68.0f));
            float spd = oneWay ? 115.0f : ((c >= 5 && r <= 3) ? 130.0f : ((r == 3) ? 185.0f : 165.0f));
            network.addRoadSegment(grid[c][r], grid[c + 1][r], rw, oneWay, surf, spd,
                                   getDistrictAt((COL_X[c] + COL_X[c + 1]) * 0.5f, ROW_Y[r]), isBr);
        }
    }

    // Vertical roads
    for (int c = 0; c < 8; ++c) {
        for (int r = 0; r < 5; ++r) {
            if (c == 2 && r == 2) {
                network.addRoadSegment(grid[2][2], rb[2], 82.0f, false, SURF_ASPHALT, 175.0f, DIST_DOWNTOWN, false);
                continue;
            }
            if (c == 2 && r == 3) {
                network.addRoadSegment(rb[6], grid[2][4], 82.0f, false, SURF_ASPHALT, 175.0f, DIST_DOWNTOWN, false);
                continue;
            }
            bool oneWay = (c == 6 && r < 2);
            SurfaceType surf = (c >= 5 && r <= 2) ? SURF_COBBLE : SURF_ASPHALT;
            float rw = oneWay ? 48.0f : ((c == 2 || c == 3) ? 82.0f : 68.0f);
            float spd = oneWay ? 115.0f : ((c == 3) ? 185.0f : 165.0f);
            network.addRoadSegment(grid[c][r], grid[c][r + 1], rw, oneWay, surf, spd,
                                   getDistrictAt(COL_X[c], (ROW_Y[r] + ROW_Y[r + 1]) * 0.5f), false);
        }
    }

    network.buildCrosswalks();

    static const char* SIGNS_DT[5] = {"CAFE", "CINEMA", "BANK", "HOTEL", "MALL"};
    static const char* SIGNS_BZ[4] = {"PLAZA", "TOWER", "BANK", "OFFICE"};
    static const char* SIGNS_NL[5] = {"CLUB", "BAR 24", "NEON", "JAZZ", "DINER"};
    static const char* SIGNS_OT[4] = {"BAKERY", "BOOKS", "BISTRO", "ART"};
    static const char* SIGNS_RS[3] = {"MARKET", "PHARM", "POST"};
    static const char* SIGNS_IN[3] = {"DEPOT", "CARGO", "UNIT 4"};

    for (int c = 0; c < 7; ++c) {
        if (c == 4) continue;
        for (int r = 0; r < 5; ++r) {
            float pL = (c == 2 || c == 3) ? 41.0f : 34.0f;
            float pR = (c + 1 == 2 || c + 1 == 3) ? 41.0f : 34.0f;
            float pT = (r == 1 || r == 3) ? 41.0f : 34.0f;
            float pB = (r + 1 == 1 || r + 1 == 3) ? 41.0f : 34.0f;
            float bx = COL_X[c] + pL;
            float by = ROW_Y[r] + pT;
            float bw = COL_X[c + 1] - pR - bx;
            float bh = ROW_Y[r + 1] - pB - by;
            float cx = bx + bw * 0.5f;
            float cy = by + bh * 0.5f;
            DistrictId dist = getDistrictAt(cx, cy);
            bool nearRb = (c == 1 || c == 2) && (r == 2 || r == 3);

            if (sidewalkCount < MAX_SIDEWALKS) {
                sidewalks[sidewalkCount++] = {bx, by, bw, bh, (c >= 5 && r <= 2)};
            }

            // Corner streetlamps
            float li = 9.0f;
            float lx[4] = {bx + li, bx + bw - li, bx + li, bx + bw - li};
            float ly[4] = {by + li, by + li, by + bh - li, by + bh - li};
            for (int k = 0; k < 4; ++k) {
                if (nearRb && distf(lx[k], ly[k], RB_CX, RB_CY) < RB_R + 40.0f) continue;
                addProp(PR_LAMP, lx[k], ly[k], 4.0f, 0.0f);
            }

            // Landmark 1: Railway Station (3,0)
            if (c == 3 && r == 0 && buildingCount < MAX_BUILDINGS) {
                Building& b = buildings[buildingCount++];
                b = {bx + 26, by + 26, bw - 52, bh * 0.55f, 44, abgr(72, 89, 102), abgr(176, 166, 149),
                     abgr(98, 92, 84), abgr(245, 179, 26), BS_STATION, DIST_BUSINESS, 8, 42, false, true, true, "STATION"};
                if (parkCount < MAX_PARKS) parks[parkCount++] = {bx + 26, by + bh * 0.61f, bw - 52, bh * 0.30f, true};
                addProp(PR_BUS_SHELTER, bx + 78, by + bh - 12, 18, 0);
                addPOI("RAILWAY STATION", POI_STATION, DIST_BUSINESS, cx, by + bh - 24, cx, by + bh + 18, 0, grid[3][1], abgr(245, 179, 26));
                continue;
            }
            // Landmark 2: Hospital with Helipad (2,0)
            if (c == 2 && r == 0 && buildingCount < MAX_BUILDINGS) {
                Building& b = buildings[buildingCount++];
                b = {bx + 30, by + 26, bw - 60, bh - 88, 56, abgr(208, 214, 220), abgr(226, 230, 234),
                     abgr(220, 38, 38), abgr(239, 68, 68), BS_HOSPITAL, DIST_BUSINESS, 7, 99, true, true, false, "HOSPITAL"};
                addProp(PR_PARKED_CAR, bx + 64, by + bh - 34, 14, PI_F * 0.5f, abgr(248, 250, 252), abgr(220, 38, 38));
                addPOI("CITY HOSPITAL", POI_HOSPITAL, DIST_BUSINESS, cx, by + bh - 20, cx, by + bh + 18, 0, grid[2][1], abgr(239, 68, 68));
                continue;
            }
            // Landmark 3: Gas Station North (0,1)
            if (c == 0 && r == 1 && buildingCount + 2 <= MAX_BUILDINGS) {
                buildings[buildingCount++] = {bx + 24, by + 26, bw * 0.42f, bh * 0.35f, 22, abgr(86, 96, 107), abgr(209, 213, 219),
                                              abgr(245, 158, 11), abgr(245, 158, 11), BS_WAREHOUSE, DIST_INDUSTRIAL, 4, 12, false, false, false, "SHOP"};
                buildings[buildingCount++] = {bx + 54, by + bh * 0.56f, bw - 108, 62, 26, abgr(217, 119, 6), abgr(229, 231, 235),
                                              abgr(31, 41, 55), abgr(251, 191, 36), BS_GAS_CANOPY, DIST_INDUSTRIAL, 0, 1, false, false, false, "GAS 24"};
                for (int p = 0; p < 3; ++p) addProp(PR_PUMP, bx + 92 + p * 68, by + bh * 0.56f + 31, 7, 0);
                addPOI("GAS STATION N", POI_GAS, DIST_INDUSTRIAL, cx, by + bh - 18, cx, by + bh + 18, 0, grid[1][2], abgr(245, 158, 11));
                continue;
            }
            // Landmark 4: Service Bay STO + Gas Station East (5,4)
            if (c == 5 && r == 4 && buildingCount + 2 <= MAX_BUILDINGS) {
                buildings[buildingCount++] = {bx + 26, by + 28, bw * 0.46f, bh * 0.42f, 26, abgr(72, 84, 96), abgr(154, 165, 177),
                                              abgr(56, 189, 248), abgr(56, 189, 248), BS_SERVICE_BAY, DIST_NIGHTLIFE, 3, 77, false, false, false, "SERVICE"};
                buildings[buildingCount++] = {bx + bw * 0.56f, by + bh * 0.52f, bw * 0.36f, 62, 26, abgr(2, 132, 199), abgr(226, 232, 240),
                                              abgr(15, 23, 42), abgr(56, 189, 248), BS_GAS_CANOPY, DIST_NIGHTLIFE, 0, 2, false, false, false, "GAS 24"};
                addPOI("SERVICE BAY", POI_SERVICE, DIST_NIGHTLIFE, bx + 92, by + 16, bx + 92, by - 18, PI_F, grid[5][4], abgr(56, 189, 248));
                addPOI("GAS STATION E", POI_GAS, DIST_NIGHTLIFE, bx + bw - 82, by + bh - 16, bx + bw - 82, by + bh + 18, 0, grid[6][5], abgr(14, 165, 233));
                continue;
            }
            // Landmark 5: Shopping Mall (3,2)
            if (c == 3 && r == 2 && buildingCount < MAX_BUILDINGS) {
                buildings[buildingCount++] = {bx + 24, by + 24, bw - 48, bh - 88, 48, abgr(92, 101, 112), abgr(196, 188, 174),
                                              abgr(245, 158, 11), abgr(251, 191, 36), BS_MALL, DIST_DOWNTOWN, 8, 31, false, true, true, "CITY MALL"};
                if (parkingLotCount < MAX_PARKING_LOTS) parkingLots[parkingLotCount++] = {bx + 24, by + bh - 54, bw - 48, 38};
                static const uint32_t PC[6] = {abgr(185,28,28), abgr(51,65,85), abgr(226,232,240), abgr(37,99,235), abgr(202,138,4), abgr(75,85,99)};
                for (int i = 0; i < 6; ++i) {
                    if (rng.next01() > 0.25f) addProp(PR_PARKED_CAR, bx + 54 + i * 48, by + bh - 35, 13, PI_F * 0.5f, PC[i]);
                }
                addPOI("CITY MALL", POI_MALL, DIST_DOWNTOWN, cx, by + bh - 18, cx, by + bh + 18, 0, grid[3][3], abgr(251, 191, 36));
                continue;
            }
            // Landmark 6: Parks & Old Town Plaza
            if (c == 1 && r == 1) {
                if (parkCount < MAX_PARKS) parks[parkCount++] = {bx + 18, by + 18, bw - 36, bh - 36, false};
                addProp(PR_FOUNTAIN, cx, cy, 32, 0);
                for (int i = 0; i < 12; ++i) {
                    float tx = bx + 40 + rng.next01() * (bw - 80);
                    float ty = by + 40 + rng.next01() * (bh - 80);
                    if (distf(tx, ty, cx, cy) > 64) addProp(PR_TREE, tx, ty, rng.range(16, 26), 0);
                }
                addProp(PR_BENCH, cx - 50, cy, 10, PI_F * 0.5f);
                addProp(PR_BENCH, cx + 50, cy, 10, PI_F * 0.5f);
                addPOI("CENTRAL PARK", POI_PARK, DIST_INDUSTRIAL, cx, by + bh - 16, cx, by + bh + 18, 0, grid[1][2], abgr(34, 197, 94));
                continue;
            }
            if (c == 1 && r == 4) {
                if (parkCount < MAX_PARKS) parks[parkCount++] = {bx + 18, by + 18, bw - 36, bh - 36, false};
                addProp(PR_STATUE, cx, cy, 16, 0);
                for (int i = 0; i < 10; ++i) {
                    float tx = bx + 38 + rng.next01() * (bw - 76);
                    float ty = by + 38 + rng.next01() * (bh - 76);
                    if (distf(tx, ty, cx, cy) > 48) addProp(PR_TREE, tx, ty, rng.range(15, 24), 0);
                }
                addPOI("SOUTH SQUARE", POI_PARK, DIST_RESIDENTIAL, cx, by + 18, cx, by - 18, PI_F, grid[1][4], abgr(74, 222, 128));
                continue;
            }
            if (c == 6 && r == 1) {
                if (parkCount < MAX_PARKS) parks[parkCount++] = {bx + 18, by + 18, bw - 36, bh - 36, true};
                addProp(PR_FOUNTAIN, cx, cy, 28, 0);
                for (int i = 0; i < 5; ++i) {
                    addProp(PR_UMBRELLA_TABLE, bx + 54 + i * 54, by + 56, 13, 0, (i % 2 == 0) ? abgr(220, 38, 38) : abgr(254, 243, 199));
                }
                addPOI("OLD PLAZA", POI_PLAZA, DIST_OLDTOWN, cx, by + bh - 16, cx, by + bh + 18, 0, grid[6][2], abgr(234, 88, 12));
                continue;
            }
            // Landmark 7: Industrial Depot + Silo + Crane (0,0)
            if (c == 0 && r == 0 && buildingCount + 2 <= MAX_BUILDINGS) {
                buildings[buildingCount++] = {bx + 24, by + 24, bw * 0.54f, bh * 0.52f, 28, abgr(82, 88, 96), abgr(109, 115, 122),
                                              abgr(217, 119, 6), abgr(217, 119, 6), BS_WAREHOUSE, DIST_INDUSTRIAL, 5, 8, false, true, false, "DEPOT 7"};
                buildings[buildingCount++] = {bx + bw * 0.68f, by + 42, 68, 68, 42, abgr(124, 130, 138), abgr(152, 158, 166),
                                              abgr(75, 85, 99), 0, BS_SILO, DIST_INDUSTRIAL, 0, 4, false, false, false, ""};
                addProp(PR_CRANE, bx + bw * 0.72f, by + bh - 58, 22, -0.4f);
                addPOI("WEST DEPOT", POI_WAREHOUSE, DIST_INDUSTRIAL, cx, by + bh - 16, cx, by + bh + 18, 0, grid[0][1], abgr(217, 119, 6));
                continue;
            }

            // General procedural district buildings
            float pad = nearRb ? 36.0f : 22.0f;
            float ix = bx + pad, iy = by + pad;
            float iw = bw - pad * 2.0f, ih = bh - pad * 2.0f;
            int subC = (dist == DIST_OLDTOWN) ? 3 : 2;
            int subR = 2;
            float gap = (dist == DIST_OLDTOWN) ? 10.0f : 16.0f;
            float cw = (iw - gap * (subC - 1)) / subC;
            float ch = (ih - gap * (subR - 1)) / subR;

            for (int sx = 0; sx < subC; ++sx) {
                for (int sy = 0; sy < subR; ++sy) {
                    float x = ix + sx * (cw + gap);
                    float y = iy + sy * (ch + gap);
                    if (nearRb) {
                        float nx = clampf(RB_CX, x, x + cw);
                        float ny = clampf(RB_CY, y, y + ch);
                        if (distf(nx, ny, RB_CX, RB_CY) < RB_R + RB_W * 0.65f + 10.0f) {
                            addProp(PR_TREE, x + cw * 0.5f, y + ch * 0.5f, 16, 0);
                            continue;
                        }
                    }
                    if (dist == DIST_RESIDENTIAL && rng.next01() < 0.14f && parkingLotCount < MAX_PARKING_LOTS) {
                        parkingLots[parkingLotCount++] = {x, y, cw, ch};
                        addProp(PR_PARKED_CAR, x + cw * 0.35f, y + ch * 0.5f, 13, 0, abgr(71, 85, 105));
                        if (rng.next01() > 0.3f) addProp(PR_PARKED_CAR, x + cw * 0.72f, y + ch * 0.5f, 13, PI_F, abgr(153, 27, 27));
                        continue;
                    }
                    if (buildingCount >= MAX_BUILDINGS) continue;
                    Building& b = buildings[buildingCount++];
                    b.x = x + 2; b.y = y + 2; b.w = cw - 4; b.h = ch - 4;
                    b.district = dist;
                    b.hasHelipad = false;
                    b.hasACUnits = (dist != DIST_OLDTOWN && rng.next01() > 0.4f);
                    b.hasSkylight = (dist == DIST_BUSINESS && rng.next01() > 0.55f);
                    b.windowCols = static_cast<uint8_t>(clampf(cw / 22.0f, 2, 7));
                    b.windowSeed = static_cast<uint16_t>(rng.nextU32() & 1023u);
                    b.signText[0] = '\0';

                    const char* sign = nullptr;
                    if (dist == DIST_BUSINESS) {
                        b.height = rng.range(58, 102);
                        b.roofColor = abgr(64, 78, 94); b.facadeColor = abgr(80, 108, 136); b.trimColor = abgr(38, 48, 60);
                        b.style = BS_TOWER; b.signColor = abgr(56, 189, 248);
                        if (rng.next01() < 0.38f) sign = SIGNS_BZ[rng.rangeInt(0, 3)];
                    } else if (dist == DIST_OLDTOWN) {
                        b.height = rng.range(24, 40);
                        b.roofColor = (rng.next01() > 0.5f) ? abgr(148, 82, 60) : abgr(162, 96, 68);
                        b.facadeColor = abgr(206, 184, 152); b.trimColor = abgr(92, 54, 40);
                        b.style = BS_OLDTOWN; b.signColor = abgr(251, 191, 36);
                        if (rng.next01() < 0.35f) sign = SIGNS_OT[rng.rangeInt(0, 3)];
                    } else if (dist == DIST_NIGHTLIFE) {
                        b.height = rng.range(28, 52);
                        b.roofColor = abgr(62, 58, 76); b.facadeColor = abgr(92, 76, 104); b.trimColor = abgr(36, 32, 46);
                        b.style = BS_CLUB;
                        b.signColor = (rng.next01() > 0.5f) ? abgr(244, 63, 94) : abgr(56, 189, 248);
                        if (rng.next01() < 0.72f) sign = SIGNS_NL[rng.rangeInt(0, 4)];
                    } else if (dist == DIST_INDUSTRIAL) {
                        b.height = rng.range(18, 30);
                        b.roofColor = abgr(84, 90, 98); b.facadeColor = abgr(112, 118, 126); b.trimColor = abgr(217, 119, 6);
                        b.style = BS_WAREHOUSE; b.signColor = abgr(245, 158, 11);
                        if (rng.next01() < 0.3f) sign = SIGNS_IN[rng.rangeInt(0, 2)];
                    } else if (dist == DIST_RESIDENTIAL) {
                        b.height = rng.range(30, 52);
                        b.roofColor = abgr(110, 96, 86); b.facadeColor = abgr(182, 168, 152); b.trimColor = abgr(72, 66, 62);
                        b.style = BS_APARTMENT; b.signColor = abgr(230, 232, 236);
                        if (rng.next01() < 0.22f) sign = SIGNS_RS[rng.rangeInt(0, 2)];
                    } else {
                        b.height = rng.range(40, 74);
                        b.roofColor = abgr(84, 88, 96); b.facadeColor = abgr(152, 144, 134); b.trimColor = abgr(58, 62, 68);
                        b.style = BS_APARTMENT; b.signColor = abgr(245, 179, 26);
                        if (rng.next01() < 0.48f) sign = SIGNS_DT[rng.rangeInt(0, 4)];
                    }
                    if (sign) {
                        std::strncpy(b.signText, sign, sizeof(b.signText) - 1);
                        b.signText[sizeof(b.signText) - 1] = '\0';
                    }
                }
            }

            // Street trees
            if (dist == DIST_RESIDENTIAL || dist == DIST_OLDTOWN || dist == DIST_DOWNTOWN) {
                if (rng.next01() > 0.35f) addProp(PR_TREE, bx + 13, cy, rng.range(12, 17), 0);
                if (rng.next01() > 0.35f) addProp(PR_TREE, bx + bw - 13, cy, rng.range(12, 17), 0);
            }

            // Curbside POI
            if (!nearRb && rng.next01() < 0.85f) {
                bool bot = (r < 4);
                float cyPos = bot ? (by + bh + 18.0f) : (by - 18.0f);
                int nid = bot ? grid[c + 1][r + 1] : grid[c][r];
                POIKind k = (dist == DIST_NIGHTLIFE) ? POI_CLUB : (dist == DIST_OLDTOWN) ? POI_CAFE : (dist == DIST_BUSINESS) ? POI_OFFICE : (rng.next01() < 0.3f) ? POI_BUS_STOP : POI_SHOP;
                if (k == POI_BUS_STOP) addProp(PR_BUS_SHELTER, cx, bot ? (by + bh - 8) : (by + 8), 16, 0);
                addPOI(getDistrictName(dist), k, dist, cx, bot ? (by + bh - 12) : (by + 12), cx, cyPos, bot ? 0.0f : PI_F, nid, abgr(245, 179, 26));
            }
        }
    }
}

} // namespace ac
