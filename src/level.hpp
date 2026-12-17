#pragma once
// Grid-based level. Each cell has its own floor and ceiling height (like the
// sector heights in classic 2.5D shooters). Outdoor cells have "sky" instead of a
// ceiling. Small solid objects (gravestones, coffins, tree trunks) are Props.
#include <vector>
#include <string>
#include <cstdint>
#include <cmath>

enum Layer {
    L_STONE, L_MOSSY, L_VINE, L_GRASS, L_FLAG, L_ROOTS, L_BARK, L_WATER,
    L_GATE, L_GATE_OPEN, L_DIRT, L_EXIT, L_ENTRY,
    L_G_PERCH, L_G_UP, L_G_DOWN, L_G_ATK, L_FERN, L_SHROOM, L_BRAZIER,
    L_IMP_WALK1, L_IMP_WALK2, L_IMP_ATK, L_IMP_CAST,
    L_TREELINE, L_CHAPEL, L_GREATSTONE, L_HEADSTONE, L_CROSS, L_SLAB, L_CRYPTWALL,
    L_DEADTREE, L_CANDLES, L_BRAZIER_OFF,
    L_ACO_1, L_ACO_2, L_ACO_ATK, L_DEA_1, L_DEA_2, L_DEA_ATK, L_CEN_1, L_CEN_2, L_CEN_ATK,
    L_RELIQUARY, L_CHAPELWALL, L_STAINED, L_BEAMS, L_TILES, L_WOOD,
    L_ABB_1, L_ABB_2, L_ABB_ATK, L_ABB_CAST, L_ABC_1, L_ABC_2, L_ABC_FIRE, L_ABC_BREATH,
    L_COUNT
};

struct Cell {
    float floor = 0, ceil = 0;
    float top = 1e9f;     // roof height of the building this cell is inside (for walls seen from outdoors)
    uint8_t ftex = L_FLAG, ctex = L_ROOTS, wtex = L_STONE;
    uint8_t wover = 255;  // for solid cells: texture of faces that touch this cell
    bool solid = true, door = false, exitPad = false, water = false, sky = false;
};

enum PropKind { P_HEADSTONE, P_CROSS, P_SLAB, P_SARCO, P_TRUNK, P_PEW, P_RUBBLE, P_ALTAR };
// h = height above the floor; base (the floor under it) is filled in when the level loads
struct Prop { float x0, z0, x1, z1, h; int kind; float base = 0; };

// A texture painted once across a whole wall span (chapel front, great headstone)
// instead of tiling. Applies to faces running along the x axis.
struct Mural { int layer; float a0, a1, y0, y1; };

struct GargSpawn { float x, z; bool spitter; int crypt; };
struct DecorSpawn { float x, z; int layer; float w, h; int crypt = -1; };
struct Crypt { std::string name; float doorX, doorZ; };
struct Wisp { float x, y, z; };
enum UndeadType { U_ACOLYTE, U_DEACON, U_CENSER };
struct UndeadSpawn { float x, z; int type; };
struct RelicSpot { float x, z; };

struct Level {
    std::string name;
    int W = 44, H = 44;
    std::vector<Cell> cells;
    std::vector<GargSpawn> gargs;
    std::vector<DecorSpawn> decor;
    std::vector<Prop> props;
    std::vector<Mural> murals;
    std::vector<Crypt> crypts;
    std::vector<Wisp> wisps;
    std::vector<UndeadSpawn> undead;
    std::vector<RelicSpot> relics;
    int number = 1;
    std::string hint;
    float startX = 22, startZ = 40, startYaw = 0;
    bool hasBoss = true;                 // crypts summon the Imp Champion
    float bossX = 22, bossZ = 20.6f;
    int portalX0 = 21, portalX1 = 22, portalZ = 18;
    float portalFloor = 0;
    float chapelDoorX = -100, chapelDoorZ = -100;
    int rimTex = 255;                    // texture for the broken edge where a roof opens to the sky
    bool slayAll = false;                // the portal opens when every enemy is dead
    // atmosphere
    float fog[3] = {0.05f, 0.06f, 0.09f}, fogD = 0.03f;
    float amb[3] = {0.07f, 0.07f, 0.085f};
    float moonCol[3] = {0.20f, 0.23f, 0.32f};
    float moonDir[3] = {0.45f, 0.62f, -0.64f};

    Cell& at(int x, int z) { return cells[z * W + x]; }
    const Cell* get(int x, int z) const {
        if (x < 0 || z < 0 || x >= W || z >= H) return nullptr;
        return &cells[z * W + x];
    }
    const Mural* mural(int layer) const {
        for (auto& m : murals)
            if (m.layer == layer) return &m;
        return nullptr;
    }

    void carve(int x0, int z0, int x1, int z1, float fl, float ce, int ft, int ct, int wt, bool sky = false, float top = 1e9f) {
        for (int z = z0; z <= z1; z++)
            for (int x = x0; x <= x1; x++) {
                Cell c;
                c.floor = fl; c.ceil = ce; c.ftex = ft; c.ctex = ct; c.wtex = wt;
                c.solid = false; c.sky = sky; c.top = top;
                at(x, z) = c;
            }
    }
    void paint(int x0, int z0, int x1, int z1, int ft) {
        for (int z = z0; z <= z1; z++)
            for (int x = x0; x <= x1; x++) at(x, z).ftex = ft;
    }
    void raise(int x0, int z0, int x1, int z1, float fl, int ft, int wt) {
        for (int z = z0; z <= z1; z++)
            for (int x = x0; x <= x1; x++) { at(x, z).floor = fl; at(x, z).ftex = ft; at(x, z).wtex = wt; }
    }
    void solidify(int x0, int z0, int x1, int z1, int tex) {
        for (int z = z0; z <= z1; z++)
            for (int x = x0; x <= x1; x++) { Cell c; c.solid = true; c.wover = tex; at(x, z) = c; }
    }

    // A crypt: a stone mass 4 m tall with a hollow interior and a doorway.
    void crypt(int id, const char* nm, int x0, int z0, int x1, int z1, bool doorSouth, bool roofSpitter, bool innerSpitter) {
        carve(x0, z0, x1, z1, 4.0f, 12, L_MOSSY, L_STONE, L_CRYPTWALL, true);
        carve(x0 + 1, z0 + 1, x1 - 1, z1 - 1, 0, 3.2f, L_FLAG, L_STONE, L_CRYPTWALL, false, 4.0f);
        int dx = (x0 + x1) / 2, dz = doorSouth ? z1 : z0;
        carve(dx, dz, dx + 1, dz, 0, 3.0f, L_FLAG, L_STONE, L_CRYPTWALL, false, 4.0f);
        float outZ = doorSouth ? z1 + 1.5f : z0 - 0.5f;
        crypts.push_back({nm, dx + 1.0f, outZ});
        // unlit braziers flank the door; they light when the crypt is cleansed
        decor.push_back({dx - 0.7f, outZ, L_BRAZIER_OFF, 0.9f, 1.4f, id});
        decor.push_back({dx + 2.7f, outZ, L_BRAZIER_OFF, 0.9f, 1.4f, id});
        // two sarcophagi against the back wall, a gargoyle sleeping on each
        float backZ0 = doorSouth ? z0 + 1.8f : z1 - 2.8f;
        float sxA = x0 + 1.6f, sxB = x1 - 1.6f;
        props.push_back({sxA, backZ0, sxA + 1.0f, backZ0 + 2.0f, 0.85f, P_SARCO});
        props.push_back({sxB - 1.0f, backZ0, sxB, backZ0 + 2.0f, 0.85f, P_SARCO});
        gargs.push_back({sxA + 0.5f, backZ0 + 1.0f, innerSpitter, id});
        gargs.push_back({sxB - 0.5f, backZ0 + 1.0f, false, id});
        // and one watching from the roof above the door
        gargs.push_back({x0 + 0.6f, doorSouth ? z1 + 0.4f : z0 + 0.6f, roofSpitter, id});
        // candles inside
        float cz = doorSouth ? z0 + 1.35f : z1 - 0.35f;
        decor.push_back({x0 + 1.35f, cz, L_CANDLES, 0.6f, 0.6f});
        decor.push_back({x1 - 0.35f, cz, L_CANDLES, 0.6f, 0.6f});
        decor.push_back({(x0 + x1 + 1) * 0.5f, cz, L_CANDLES, 0.6f, 0.6f});
    }

    void build(int n) {
        number = n;
        if (n == 2) buildChapel();
        else buildGraveyard();
    }

    void buildGraveyard() {
        name = "THE GRAVEYARD";
        hint = "CLEANSE THE FOUR CRYPTS OF GARGOYLES";
        chapelDoorX = 22; chapelDoorZ = 7.5f;
        cells.assign(W * H, Cell{});
        for (auto& c : cells) c.wover = L_TREELINE;  // everything outside is dead forest

        // the yard, open to the night sky
        carve(2, 7, 41, 41, 0, 12, L_GRASS, L_STONE, L_MOSSY, true);
        // low boundary wall (its top is a raised cell nobody can reach)
        carve(1, 7, 1, 42, 2.2f, 12, L_MOSSY, L_STONE, L_MOSSY, true);
        carve(42, 7, 42, 42, 2.2f, 12, L_MOSSY, L_STONE, L_MOSSY, true);
        carve(1, 42, 42, 42, 2.2f, 12, L_MOSSY, L_STONE, L_MOSSY, true);
        carve(1, 6, 15, 6, 2.2f, 12, L_MOSSY, L_STONE, L_MOSSY, true);
        carve(28, 6, 42, 6, 2.2f, 12, L_MOSSY, L_STONE, L_MOSSY, true);

        // the boarded chapel looms over the north side
        solidify(16, 0, 27, 6, L_CHAPEL);
        murals.push_back({L_CHAPEL, 16, 28, 0, 12});

        // paths
        paint(21, 8, 22, 41, L_FLAG);
        paint(3, 25, 40, 26, L_FLAG);

        // the great grave: headstone + freshly disturbed plot
        carve(20, 18, 23, 18, 3.6f, 12, L_STONE, L_STONE, L_GREATSTONE, true);
        murals.push_back({L_GREATSTONE, 20, 24, 0, 3.6f});
        paint(20, 19, 23, 21, L_DIRT);

        // four crypts
        crypt(0, "NORTHWEST", 4, 9, 11, 15, true, true, false);
        crypt(1, "NORTHEAST", 32, 9, 39, 15, true, false, false);
        crypt(2, "SOUTHWEST", 4, 30, 11, 36, false, false, true);
        crypt(3, "SOUTHEAST", 32, 30, 39, 36, false, true, false);

        // scattered graves (deterministic)
        uint32_t r = 1234567;
        auto rnd = [&]() { r = r * 1664525u + 1013904223u; return (r >> 8) / 16777216.0f; };
        auto keepClear = [&](float x, float z) {
            if (std::fabs(x - 22) < 2.7f) return true;                         // main path
            if (std::fabs(z - 26) < 2.0f) return true;                         // cross path
            if (x > 16.5f && x < 27.5f && z > 15.5f && z < 23.5f) return true; // great grave
            if (z > 37.5f && std::fabs(x - 22) < 6.5f) return true;           // entrance
            if (z < 9.5f) return true;                                         // chapel front
            if (x < 2.8f || x > 40.2f || z > 40.6f) return true;
            const int cr[4][4] = {{4, 9, 11, 15}, {32, 9, 39, 15}, {4, 30, 11, 36}, {32, 30, 39, 36}};
            for (int i = 0; i < 4; i++) {
                bool south = i < 2;
                float zz0 = cr[i][1] - 1.0f - (south ? 0 : 2.5f), zz1 = cr[i][3] + 2.0f + (south ? 2.5f : 0);
                if (x > cr[i][0] - 1.0f && x < cr[i][2] + 2.0f && z > zz0 && z < zz1) return true;
            }
            return false;
        };
        for (float gz = 9.8f; gz < 41; gz += 2.6f)
            for (float gx = 3.4f; gx < 41; gx += 2.2f) {
                float x = gx + (rnd() - 0.5f) * 0.7f, z = gz + (rnd() - 0.5f) * 0.5f;
                float k = rnd();
                if (keepClear(x, z) || k < 0.15f) continue;
                if (k < 0.58f) props.push_back({x - 0.36f, z - 0.09f, x + 0.36f, z + 0.09f, 0.95f + rnd() * 0.25f, P_HEADSTONE});
                else if (k < 0.82f) props.push_back({x - 0.36f, z - 0.07f, x + 0.36f, z + 0.07f, 1.25f + rnd() * 0.2f, P_CROSS});
                else props.push_back({x - 0.45f, z - 0.9f, x + 0.45f, z + 0.9f, 0.3f, P_SLAB});
            }

        // dead trees
        const float trees[][2] = {{5.5f, 21.5f}, {15.5f, 12.0f}, {30.0f, 19.5f}, {38.5f, 22.0f}, {13.5f, 38.5f},
                                  {31.0f, 39.0f}, {3.5f, 39.5f}, {40.0f, 8.5f}, {17.5f, 31.0f}, {27.0f, 33.5f}, {3.5f, 8.5f}};
        for (auto& t : trees) {
            props.push_back({t[0] - 0.22f, t[1] - 0.22f, t[0] + 0.22f, t[1] + 0.22f, 6.0f, P_TRUNK});
            decor.push_back({t[0], t[1], L_DEADTREE, 4.2f, 5.6f});
        }

        // light: braziers at the entrance and flanking the great grave, wandering wisps
        decor.push_back({19.4f, 40.6f, L_BRAZIER, 0.9f, 1.4f});
        decor.push_back({24.6f, 40.6f, L_BRAZIER, 0.9f, 1.4f});
        decor.push_back({18.6f, 19.6f, L_BRAZIER, 0.9f, 1.4f});
        decor.push_back({25.4f, 19.6f, L_BRAZIER, 0.9f, 1.4f});
        relics = {{36.0f, 11.3f}, {8.0f, 34.7f}, {13.0f, 8.8f}};
        wisps = {{8.0f, 1.6f, 22.0f}, {35.5f, 1.8f, 23.0f}, {15.0f, 1.5f, 33.0f}, {29.5f, 1.7f, 12.5f},
                 {12.5f, 1.6f, 8.6f}, {36.0f, 1.6f, 39.0f}, {27.5f, 1.5f, 28.5f}};
    }

    // Level 2: inside the boarded chapel. Fallen priests; the altar screen opens when they rest.
    void buildChapel() {
        name = "THE BOARDED CHAPEL";
        hint = "PUT THE FALLEN PRIESTS TO REST";
        W = 40; H = 48;
        cells.assign(W * H, Cell{});
        hasBoss = false;
        slayAll = true;
        fog[0] = 0.04f; fog[1] = 0.036f; fog[2] = 0.05f; fogD = 0.04f;
        amb[0] = 0.15f; amb[1] = 0.13f; amb[2] = 0.14f;
        rimTex = L_BEAMS;
        startX = 20; startZ = 44.5f; startYaw = 0;

        // narthex (you arrive here through the portal); the boarded front doors behind you
        carve(15, 40, 24, 45, 0, 4.0f, L_FLAG, L_BEAMS, L_CHAPELWALL);
        for (int x = 18; x <= 21; x++) at(x, 46).wover = L_ENTRY;
        carve(18, 39, 21, 39, 0, 4.0f, L_TILES, L_BEAMS, L_CHAPELWALL);

        // the nave, with pillars and a collapsed roof open to the moon
        carve(12, 12, 27, 38, 0, 9.0f, L_TILES, L_BEAMS, L_STAINED, false, 10.0f);
        for (int z : {15, 19, 23, 27, 31, 35}) { solidify(14, z, 14, z, L_STONE); solidify(25, z, 25, z, L_STONE); }
        for (int z = 21; z <= 28; z++)
            for (int x = 16; x <= 23; x++) { at(x, z).sky = true; at(x, z).ceil = 14; at(x, z).top = 1e9f; }
        // pews in rows either side of the aisle (gaps where the roof fell in)
        for (float z = 13.6f; z < 37.5f; z += 1.6f) {
            bool fallen = z > 20.5f && z < 28.8f;
            if (!fallen) {
                props.push_back({15.3f, z, 18.3f, z + 0.5f, 0.9f, P_PEW});
                props.push_back({21.7f, z, 24.7f, z + 0.5f, 0.9f, P_PEW});
            }
        }
        // rubble from the roof
        props.push_back({16.4f, 22.0f, 17.6f, 23.1f, 0.6f, P_RUBBLE});
        props.push_back({22.2f, 24.2f, 23.6f, 25.0f, 0.45f, P_RUBBLE});
        props.push_back({16.8f, 26.4f, 18.0f, 27.2f, 0.8f, P_RUBBLE});
        props.push_back({15.6f, 24.8f, 18.6f, 25.1f, 0.35f, P_PEW});   // a fallen beam
        props.push_back({21.5f, 27.6f, 23.0f, 28.4f, 0.5f, P_RUBBLE});

        // sanctuary: two steps up to the altar
        carve(14, 3, 25, 10, 0.6f, 9.0f, L_TILES, L_BEAMS, L_STAINED, false, 10.0f);
        carve(14, 11, 25, 11, 0.3f, 9.0f, L_TILES, L_BEAMS, L_STAINED, false, 10.0f);
        props.push_back({18.4f, 6.0f, 21.6f, 7.2f, 1.0f, P_ALTAR});
        // the altar screen behind it, which crumbles into the way onward
        carve(18, 3, 21, 3, 3.6f, 9.0f, L_STONE, L_BEAMS, L_STONE, false, 10.0f);
        portalX0 = 19; portalX1 = 20; portalZ = 3; portalFloor = 0.6f;

        // west side chapel
        carve(3, 16, 10, 24, 0, 5.0f, L_FLAG, L_BEAMS, L_CHAPELWALL);
        carve(11, 19, 11, 21, 0, 3.5f, L_FLAG, L_BEAMS, L_CHAPELWALL);
        // east side chapel
        carve(29, 16, 36, 24, 0, 5.0f, L_FLAG, L_BEAMS, L_CHAPELWALL);
        carve(28, 19, 28, 21, 0, 3.5f, L_FLAG, L_BEAMS, L_CHAPELWALL);
        // bell tower, climbed by broken landings
        carve(26, 6, 28, 7, 0.6f, 3.5f, L_FLAG, L_BEAMS, L_CHAPELWALL);
        carve(29, 3, 36, 10, 0.6f, 12.0f, L_FLAG, L_BEAMS, L_CHAPELWALL);
        raise(33, 8, 36, 10, 1.0f, L_WOOD, L_WOOD);
        raise(35, 5, 36, 7, 1.4f, L_WOOD, L_WOOD);
        raise(33, 3, 36, 4, 1.8f, L_WOOD, L_WOOD);

        // light: candles down the aisle, braziers at the altar, candles in the side chapels
        auto C = [&](float x, float z) { decor.push_back({x, z, L_CANDLES, 0.6f, 0.6f}); };
        auto B = [&](float x, float z) { decor.push_back({x, z, L_BRAZIER, 0.9f, 1.4f}); };
        for (float z : {14.0f, 18.0f, 30.0f, 34.0f, 37.5f}) { C(12.5f, z); C(27.5f, z); }
        B(16.0f, 4.0f); B(24.0f, 4.0f); B(15.0f, 10.0f); B(25.0f, 10.0f);
        C(3.5f, 16.5f); C(10.4f, 16.5f); C(3.5f, 24.4f); C(10.4f, 24.4f);
        C(29.6f, 16.5f); C(36.4f, 16.5f); C(29.6f, 24.4f); C(36.4f, 24.4f);
        C(29.6f, 3.5f); C(36.4f, 10.4f);
        B(15.5f, 40.6f); B(24.5f, 40.6f);

        // the fallen
        undead = {
            {13.0f, 30.0f, U_ACOLYTE}, {26.5f, 33.0f, U_ACOLYTE}, {20.0f, 24.5f, U_ACOLYTE}, {13.0f, 17.5f, U_ACOLYTE},
            {26.5f, 17.0f, U_ACOLYTE}, {20.0f, 31.0f, U_CENSER}, {20.0f, 9.0f, U_DEACON}, {16.0f, 12.3f, U_DEACON},
            {5.0f, 18.0f, U_ACOLYTE}, {8.5f, 23.0f, U_ACOLYTE}, {6.5f, 21.0f, U_CENSER},
            {34.0f, 22.0f, U_DEACON}, {31.0f, 18.0f, U_ACOLYTE}, {33.0f, 23.5f, U_ACOLYTE},
            {34.5f, 3.6f, U_DEACON},
        };
        relics = {{4.2f, 20.0f}, {35.8f, 20.0f}, {35.6f, 3.7f}};
    }
};
