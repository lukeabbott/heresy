#pragma once
// Procedural catacomb generator. The map is a 4x4 grid of 18x18 slots. A tree
// of used slots is grown from an outer-ring start, hand-drawn rooms are placed
// in them, and corridors join neighbouring rooms through their sockets. The
// result is validated by a flood fill from the start cell.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>
#include "level.hpp"
#include "rooms.hpp"
#include "room_templates.hpp"

// Bookkeeping for the most recent generateCatacombs call (read by tools/gen_test.cpp).
struct CatacombStats { int rooms = 0; int attempts = 0; };
inline CatacombStats g_catacombStats;

namespace catacomb_detail {

constexpr int SLOT = 18;
constexpr int GRID = 4;
constexpr int MAP = SLOT * GRID;
constexpr int ENEMY_CAP = 18;

// xorshift32. Seed 0 is mapped to 1 so the state never sticks at zero.
struct GenRng {
    uint32_t s;
    explicit GenRng(uint32_t seed) : s(seed ? seed : 1u) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    int range(int n) { return (int)(next() % (uint32_t)n); }
};

struct Sock { int gx, gz, lx, lz; bool used; };

struct Room {
    int sx = 0, sz = 0;
    int kind = 0;                  // 0 normal, 1 start, 2 exit, 3 relic
    const RoomTemplate* t = nullptr;
    std::vector<std::string> g;    // rows after optional mirroring
    int w = 0, h = 0;
    int x0 = 0, z0 = 0;            // global cell of the room's top-left corner
    std::vector<Sock> socks;       // row-major order
};

struct Enemy { int kind; float x, z; };   // kind 0..2 = UndeadType, 3 = gargoyle

struct TemplateSet {
    std::vector<RoomTemplate> all;
    std::vector<int> start, exit, relic, normal;
};

// Direction ids: 0 = +x (east), 1 = -x (west), 2 = +z (south), 3 = -z (north).
inline int neighbourSlot(int s, int d) {
    static const int DX[4] = {1, -1, 0, 0};
    static const int DZ[4] = {0, 0, 1, -1};
    int nx = s % GRID + DX[d], nz = s / GRID + DZ[d];
    if (nx < 0 || nz < 0 || nx >= GRID || nz >= GRID) return -1;
    return nz * GRID + nx;
}

template <class V>
inline void shuffleVec(V& v, GenRng& rng) {
    for (int i = (int)v.size() - 1; i > 0; i--) {
        int j = rng.range(i + 1);
        std::swap(v[(size_t)i], v[(size_t)j]);
    }
}

// Is socket s on the given side of room r?
inline bool onSide(const Room& r, const Sock& s, int dir) {
    switch (dir) {
        case 0: return s.lx == r.w - 1;
        case 1: return s.lx == 0;
        case 2: return s.lz == r.h - 1;
        default: return s.lz == 0;
    }
}

// The cell just outside a socket. Prefers the side `pref` when the socket is on it.
inline bool outsideOf(const Room& r, const Sock& s, int pref, int& ox, int& oz) {
    int dir = -1;
    if (onSide(r, s, pref)) dir = pref;
    for (int d = 0; d < 4 && dir < 0; d++)
        if (onSide(r, s, d)) dir = d;
    if (dir < 0) return false;
    ox = s.gx + (dir == 0 ? 1 : 0) - (dir == 1 ? 1 : 0);
    oz = s.gz + (dir == 2 ? 1 : 0) - (dir == 3 ? 1 : 0);
    return true;
}

// Socket on room r facing `dir`, preferring unused ones. Falls back to the socket
// closest to the target point (tx, tz) when no socket faces that way.
inline int pickSocket(const Room& r, int dir, float tx, float tz, GenRng& rng) {
    std::vector<int> c;
    for (int i = 0; i < (int)r.socks.size(); i++)
        if (!r.socks[i].used && onSide(r, r.socks[i], dir)) c.push_back(i);
    if (c.empty())
        for (int i = 0; i < (int)r.socks.size(); i++)
            if (onSide(r, r.socks[i], dir)) c.push_back(i);
    if (!c.empty()) return c[(size_t)rng.range((int)c.size())];

    int best = -1;
    float bestD = 1e30f;
    for (int pass = 0; pass < 2 && best < 0; pass++) {
        for (int i = 0; i < (int)r.socks.size(); i++) {
            if (pass == 0 && r.socks[i].used) continue;
            float dx = r.socks[i].gx + 0.5f - tx, dz = r.socks[i].gz + 0.5f - tz;
            float d = dx * dx + dz * dz;
            if (d < bestD) { bestD = d; best = i; }
        }
    }
    return best;
}

inline bool inRoomBox(const std::vector<Room>& rooms, int x, int z) {
    for (const Room& r : rooms)
        if (x >= r.x0 && x < r.x0 + r.w && z >= r.z0 && z < r.z0 + r.h) return true;
    return false;
}

// Carves a 2-wide L-shaped corridor from outside cell (ax,az) to outside cell (bx,bz):
// horizontal leg along row az, then vertical leg along column bx. Only solid cells
// are carved, so room floors are never overwritten. The 2-wide pair of each leg is
// chosen to hit as few room cells as possible.
inline void carveLink(Level& L, const std::vector<Room>& rooms, int ax, int az, int bx, int bz, GenRng& rng) {
    const int xlo = std::min(ax, bx), xhi = std::max(ax, bx);
    const int zlo = std::min(az, bz), zhi = std::max(az, bz);

    int cntPlus = 0, cntMinus = 0;
    for (int x = xlo; x <= xhi; x++) {
        cntPlus += inRoomBox(rooms, x, az + 1) ? 1 : 0;
        cntMinus += inRoomBox(rooms, x, az - 1) ? 1 : 0;
    }
    const int rowOff = cntMinus < cntPlus ? -1 : 1;

    cntPlus = cntMinus = 0;
    for (int z = zlo; z <= zhi; z++) {
        cntPlus += inRoomBox(rooms, bx + 1, z) ? 1 : 0;
        cntMinus += inRoomBox(rooms, bx - 1, z) ? 1 : 0;
    }
    const int colOff = cntMinus < cntPlus ? -1 : 1;

    std::vector<char> carved((size_t)(MAP * MAP), 0);
    auto carve = [&](int x, int z) {
        if (x < 0 || z < 0 || x >= MAP || z >= MAP) return;
        Cell& c = L.at(x, z);
        if (!c.solid) return;
        c = Cell{};
        c.solid = false;
        c.floor = 0;
        c.ceil = 3.0f;
        c.ftex = L_DIRT;
        c.ctex = L_STONE;
        c.wtex = L_STONE;
        c.sky = false;
        carved[(size_t)(z * MAP + x)] = 1;
    };

    // centreline of the corridor, in walking order, for the crawlspace roll
    std::vector<std::pair<int, int>> path;
    const int sx = ax <= bx ? 1 : -1;
    for (int x = ax; ; x += sx) {
        carve(x, az);
        carve(x, az + rowOff);
        path.push_back({x, az});
        if (x == bx) break;
    }
    const int sz = az <= bz ? 1 : -1;
    if (az != bz) {
        for (int z = az + sz; ; z += sz) {
            carve(bx, z);
            carve(bx + colOff, z);
            path.push_back({bx, z});
            if (z == bz) break;
        }
    }

    if (path.size() >= 5 && rng.range(100) < 20) {
        const int m = (int)path.size() / 2;
        bool all3 = true;
        for (int k = m - 1; k <= m + 1; k++) {
            const int idx = path[(size_t)k].second * MAP + path[(size_t)k].first;
            if (!carved[(size_t)idx]) all3 = false;
        }
        if (all3)
            for (int k = m - 1; k <= m + 1; k++)
                L.at(path[(size_t)k].first, path[(size_t)k].second).ceil = 1.25f;
    }
}

// Writes one template into the level and records its markers in global cells.
inline void stampRoom(Level& L, Room& r, std::vector<Enemy>& enemies,
                      std::vector<std::pair<int, int>>& starts,
                      std::vector<std::pair<int, int>>& portals,
                      std::vector<RelicSpot>& relics) {
    for (int lz = 0; lz < r.h; lz++) {
        for (int lx = 0; lx < r.w; lx++) {
            const char ch = r.g[(size_t)lz][(size_t)lx];
            const int gx = r.x0 + lx, gz = r.z0 + lz;
            const float fx = gx + 0.5f, fz = gz + 0.5f;

            Cell c;
            c.solid = false;
            c.floor = 0;
            c.ceil = r.t->ceil;
            c.ftex = L_FLAG;
            c.ctex = L_STONE;
            c.wtex = L_CRYPTWALL;
            c.sky = false;

            switch (ch) {
                case '#': c.solid = true; break;
                case 'P': c.solid = true; c.wover = L_STONE; break;
                case '+':
                    c.solid = true;   // stays a wall unless a corridor uses it
                    r.socks.push_back(Sock{gx, gz, lx, lz, false});
                    break;
                case ',': c.floor = -0.3f; break;
                case '^': c.floor = 0.4f; break;
                case '=': c.floor = 0.9f; break;
                case '~': c.floor = -0.4f; c.water = true; c.ftex = L_WATER; break;
                case '_': c.ceil = 1.25f; break;
                case 'E':
                    c.floor = 3.0f;
                    c.wtex = L_STONE;
                    c.ftex = L_STONE;
                    portals.push_back({gx, gz});
                    break;
                case 'S':
                    L.props.push_back({gx + 0.05f, gz + 0.1f, gx + 0.95f, gz + 1.9f, 0.85f, P_SARCO});
                    break;
                case 'c': L.decor.push_back({fx, fz, L_CANDLES, 0.6f, 0.6f}); break;
                case 'B': L.decor.push_back({fx, fz, L_BRAZIER, 0.9f, 1.4f}); break;
                case 'R': relics.push_back(RelicSpot{fx, fz}); break;
                case '@': starts.push_back({gx, gz}); break;
                case 'a': enemies.push_back(Enemy{0, fx, fz}); break;
                case 'd': enemies.push_back(Enemy{1, fx, fz}); break;
                case 'n': enemies.push_back(Enemy{2, fx, fz}); break;
                case 'g': enemies.push_back(Enemy{3, fx, fz}); break;
                default: break;   // '.', 's'
            }
            L.at(gx, gz) = c;
        }
    }
}

// Can the player walk from cell a to the 4-neighbour cell b?
inline bool canStep(const Cell& a, const Cell& b) {
    if (a.solid || b.solid) return false;
    if (b.floor - a.floor > 0.95f) return false;
    return std::min(a.ceil, b.ceil) - std::max(a.floor, b.floor) >= 1.0f;
}

// One full generation attempt. Returns false if placement or validation fails.
inline bool tryGenerate(Level& L, const TemplateSet& T, GenRng& rng) {
    L.name = "THE CATACOMBS";
    L.hint = "SLAY ALL THAT LURKS IN THE CATACOMBS";
    L.hasBoss = false;
    L.slayAll = true;
    L.rimTex = 255;
    L.chapelDoorX = L.chapelDoorZ = -100;
    L.fog[0] = 0.035f; L.fog[1] = 0.03f; L.fog[2] = 0.04f;
    L.fogD = 0.05f;
    L.amb[0] = 0.13f; L.amb[1] = 0.11f; L.amb[2] = 0.12f;
    L.W = L.H = MAP;
    L.cells.assign((size_t)(MAP * MAP), Cell{});
    L.gargs.clear();
    L.decor.clear();
    L.props.clear();
    L.murals.clear();
    L.crypts.clear();
    L.wisps.clear();
    L.undead.clear();
    L.relics.clear();
    g_catacombStats.rooms = 0;

    // --- slot tree: start on the outer ring, grow to 7..9 used slots
    std::vector<int> ring;
    for (int s = 0; s < GRID * GRID; s++)
        if (s % GRID == 0 || s % GRID == GRID - 1 || s / GRID == 0 || s / GRID == GRID - 1) ring.push_back(s);
    const int startSlot = ring[(size_t)rng.range((int)ring.size())];
    bool used[GRID * GRID] = {};
    used[startSlot] = true;
    std::vector<int> slots{startSlot};
    std::vector<std::pair<int, int>> links;   // (parent, child)
    const int target = 7 + rng.range(3);
    while ((int)slots.size() < target) {
        std::vector<std::pair<int, int>> cand;
        for (int s : slots)
            for (int d = 0; d < 4; d++) {
                const int n = neighbourSlot(s, d);
                if (n >= 0 && !used[n]) cand.push_back({s, n});
            }
        if (cand.empty()) return false;
        const auto p = cand[(size_t)rng.range((int)cand.size())];
        used[p.second] = true;
        slots.push_back(p.second);
        links.push_back(p);
    }

    // tree depth from the start, used to pick the farthest slot for the exit
    int depth[GRID * GRID] = {};
    for (const auto& ln : links) depth[ln.second] = depth[ln.first] + 1;
    int maxDepth = 0;
    for (int s : slots) maxDepth = std::max(maxDepth, depth[s]);
    std::vector<int> ties;
    for (int s : slots)
        if (depth[s] == maxDepth) ties.push_back(s);
    const int exitSlot = ties[(size_t)rng.range((int)ties.size())];

    // --- room kinds
    int kind[GRID * GRID] = {};
    kind[startSlot] = 1;
    kind[exitSlot] = 2;
    std::vector<int> others;
    for (int s : slots)
        if (kind[s] == 0) others.push_back(s);
    shuffleVec(others, rng);
    for (int i = 0; i < 2 && i < (int)others.size(); i++) kind[others[i]] = 3;

    // --- place and stamp rooms
    std::vector<Room> rooms;
    int roomOf[GRID * GRID];
    for (int& v : roomOf) v = -1;
    std::vector<int> bag;   // normal templates not yet used in this round
    std::vector<Enemy> enemies;
    std::vector<std::pair<int, int>> starts, portals;
    std::vector<RelicSpot> relicSpots;

    for (int s : slots) {
        const int k = kind[s];
        int tid = 0;
        if (k == 1) tid = T.start[(size_t)rng.range((int)T.start.size())];
        else if (k == 2) tid = T.exit[(size_t)rng.range((int)T.exit.size())];
        else if (k == 3) tid = T.relic[(size_t)rng.range((int)T.relic.size())];
        else {
            if (bag.empty()) {
                bag = T.normal;
                shuffleVec(bag, rng);
            }
            tid = bag.back();
            bag.pop_back();
        }

        Room r;
        r.sx = s % GRID;
        r.sz = s / GRID;
        r.kind = k;
        r.t = &T.all[(size_t)tid];
        r.g = r.t->rows;
        r.w = r.t->width;
        r.h = r.t->height;
        if (r.w > SLOT - 4 || r.h > SLOT - 4) return false;
        if (rng.range(2) == 1)
            for (auto& row : r.g) std::reverse(row.begin(), row.end());
        r.x0 = r.sx * SLOT + 2 + rng.range(SLOT - 4 - r.w + 1);
        r.z0 = r.sz * SLOT + 2 + rng.range(SLOT - 4 - r.h + 1);

        roomOf[s] = (int)rooms.size();
        stampRoom(L, r, enemies, starts, portals, relicSpots);
        rooms.push_back(std::move(r));
    }

    // --- links: one per tree edge plus one loop edge between adjacent used slots
    std::vector<std::pair<int, int>> all = links;
    std::vector<std::pair<int, int>> extra;
    auto linked = [&](int a, int b) {
        for (const auto& l : all)
            if ((l.first == a && l.second == b) || (l.first == b && l.second == a)) return true;
        return false;
    };
    for (int a : slots)
        for (int d = 0; d < 4; d++) {
            const int b = neighbourSlot(a, d);
            if (b > a && used[b] && !linked(a, b)) extra.push_back({a, b});
        }
    if (!extra.empty()) all.push_back(extra[(size_t)rng.range((int)extra.size())]);

    for (const auto& ln : all) {
        const int A = ln.first, B = ln.second;
        Room& ra = rooms[(size_t)roomOf[A]];
        Room& rb = rooms[(size_t)roomOf[B]];
        int dAB = -1;
        for (int d = 0; d < 4; d++)
            if (neighbourSlot(A, d) == B) dAB = d;
        if (dAB < 0) return false;
        const int dBA = dAB ^ 1;
        const float acx = (A % GRID) * SLOT + SLOT * 0.5f, acz = (A / GRID) * SLOT + SLOT * 0.5f;
        const float bcx = (B % GRID) * SLOT + SLOT * 0.5f, bcz = (B / GRID) * SLOT + SLOT * 0.5f;

        const int ia = pickSocket(ra, dAB, bcx, bcz, rng);
        const int ib = pickSocket(rb, dBA, acx, acz, rng);
        if (ia < 0 || ib < 0) return false;
        Sock& sa = ra.socks[(size_t)ia];
        Sock& sb = rb.socks[(size_t)ib];
        sa.used = true;
        sb.used = true;

        int ax = 0, az = 0, bx = 0, bz = 0;
        if (!outsideOf(ra, sa, dAB, ax, az) || !outsideOf(rb, sb, dBA, bx, bz)) return false;
        carveLink(L, rooms, ax, az, bx, bz, rng);
    }

    // sockets: used ones become floor, unused ones stay walls
    for (const Room& r : rooms)
        for (const Sock& sk : r.socks) {
            Cell c;
            c.solid = !sk.used;
            c.floor = 0;
            c.ceil = r.t->ceil;
            c.ftex = L_FLAG;
            c.ctex = L_STONE;
            c.wtex = L_CRYPTWALL;
            L.at(sk.gx, sk.gz) = c;
        }

    // --- sparse lights (Phase 0): several templates and every corridor were
    // completely unlit. Give unlit rooms corner candles, light the corridors
    // at a regular spacing, and put a candle right outside the start door so
    // the spawn sightline reads. Decor only: cells stay walkable as before.
    {
        auto enemyCell = [&](int gx, int gz) {
            for (const Enemy& e : enemies)
                if ((int)(e.x - 0.5f) == gx && (int)(e.z - 0.5f) == gz) return true;
            return false;
        };
        for (const Room& r : rooms) {
            bool hasLight = false;
            for (const auto& row : r.t->rows)
                for (char ch : row)
                    if (ch == 'c' || ch == 'B') hasLight = true;
            if (hasLight) continue;
            std::vector<std::pair<int, int>> cand;
            for (int lz = 0; lz < r.h; lz++)
                for (int lx = 0; lx < r.w; lx++) {
                    char ch = r.g[(size_t)lz][(size_t)lx];
                    if (ch != '.' && ch != ',') continue;
                    int gx = r.x0 + lx, gz = r.z0 + lz;
                    if (enemyCell(gx, gz)) continue;
                    cand.push_back({gx, gz});
                }
            // 0.35/0.65 insets keep the 0.6 m billboard (+/-0.30) clear of walls
            if (cand.size() >= 2) {
                L.decor.push_back({cand.front().first + 0.35f, cand.front().second + 0.35f, L_CANDLES, 0.6f, 0.6f});
                L.decor.push_back({cand.back().first + 0.65f, cand.back().second + 0.65f, L_CANDLES, 0.6f, 0.6f});
            } else if (!cand.empty()) {
                L.decor.push_back({cand[0].first + 0.5f, cand[0].second + 0.5f, L_CANDLES, 0.6f, 0.6f});
            }
        }
        // candle just outside the start room's used socket (spawn sightline),
        // recorded first so corridor candles keep their distance from it
        std::vector<std::pair<float, float>> placed;
        {
            Room& sr = rooms[(size_t)roomOf[startSlot]];
            for (const Sock& sk : sr.socks) {
                if (!sk.used) continue;
                int ox = 0, oz = 0;
                if (outsideOf(sr, sk, -1, ox, oz) && ox >= 0 && ox < MAP && oz >= 0 && oz < MAP && !L.at(ox, oz).solid) {
                    L.decor.push_back({ox + 0.35f, oz + 0.35f, L_CANDLES, 0.6f, 0.6f});
                    placed.push_back({(float)ox, (float)oz});
                }
                break;
            }
        }
        // corridor candles: never in crawlspaces, never closer than ~6 cells
        for (int z = 0; z < MAP; z++)
            for (int x = 0; x < MAP; x++) {
                const Cell& c = L.at(x, z);
                if (c.solid || c.water || c.ceil < 2.0f || inRoomBox(rooms, x, z)) continue;
                if (((x * 7 + z * 13) % 11) != 0) continue;
                bool tooClose = false;
                for (const auto& p : placed) {
                    float dx = p.first - (float)x, dz = p.second - (float)z;
                    if (dx * dx + dz * dz < 36.0f) tooClose = true;
                }
                if (tooClose) continue;
                L.decor.push_back({x + 0.35f, z + 0.35f, L_CANDLES, 0.6f, 0.6f});
                placed.push_back({(float)x, (float)z});
            }
    }

    // --- start
    if (starts.size() != 1) return false;
    const int startX = starts[0].first, startZ = starts[0].second;
    L.startX = startX + 0.5f;
    L.startZ = startZ + 0.5f;
    bool haveYaw = false;
    for (const Sock& sk : rooms[(size_t)roomOf[startSlot]].socks) {
        if (!sk.used) continue;
        const float dx = sk.gx + 0.5f - L.startX, dz = sk.gz + 0.5f - L.startZ;
        L.startYaw = std::atan2(dx, -dz);
        haveYaw = true;
        break;
    }
    if (!haveYaw) return false;

    // --- portal: the two E cells, left one is the anchor
    if (portals.size() != 2) return false;
    const auto p0 = portals[0], p1 = portals[1];
    if (p0.second != p1.second || std::abs(p0.first - p1.first) != 1) return false;
    L.portalX0 = std::min(p0.first, p1.first);
    L.portalX1 = L.portalX0 + 1;
    L.portalZ = p0.second;
    L.portalFloor = 0;

    // --- enemies: cap, then split into undead and gargoyles
    while ((int)enemies.size() > ENEMY_CAP)
        enemies.erase(enemies.begin() + rng.range((int)enemies.size()));
    for (const Enemy& e : enemies) {
        if (e.kind < 3) L.undead.push_back(UndeadSpawn{e.x, e.z, e.kind});
        else L.gargs.push_back(GargSpawn{e.x, e.z, rng.range(100) < 30, -1});
    }

    // --- relics: three random spots (or all, if fewer)
    std::vector<int> ri(relicSpots.size());
    for (int i = 0; i < (int)ri.size(); i++) ri[(size_t)i] = i;
    shuffleVec(ri, rng);
    for (int i = 0; i < (int)ri.size() && i < 3; i++)
        L.relics.push_back(relicSpots[(size_t)ri[(size_t)i]]);

    // --- validation: flood fill from the start over walkable cells
    std::vector<char> excluded((size_t)(MAP * MAP), 0);
    for (const auto& p : portals) excluded[(size_t)(p.second * MAP + p.first)] = 1;

    std::vector<char> seen((size_t)(MAP * MAP), 0);
    const int startIdx = startZ * MAP + startX;
    if (L.cells[(size_t)startIdx].solid) return false;
    std::vector<int> queue{startIdx};
    seen[(size_t)startIdx] = 1;
    for (size_t qi = 0; qi < queue.size(); qi++) {
        const int i = queue[qi];
        const int x = i % MAP, z = i / MAP;
        const Cell& a = L.cells[(size_t)i];
        for (int d = 0; d < 4; d++) {
            const int nx = x + (d == 0 ? 1 : d == 1 ? -1 : 0);
            const int nz = z + (d == 2 ? 1 : d == 3 ? -1 : 0);
            if (nx < 0 || nz < 0 || nx >= MAP || nz >= MAP) continue;
            const int j = nz * MAP + nx;
            if (seen[(size_t)j] || excluded[(size_t)j]) continue;
            if (!canStep(a, L.cells[(size_t)j])) continue;
            seen[(size_t)j] = 1;
            queue.push_back(j);
        }
    }

    auto reached = [&](float x, float z) {
        const int cx = (int)std::floor(x), cz = (int)std::floor(z);
        if (cx < 0 || cz < 0 || cx >= MAP || cz >= MAP) return false;
        return seen[(size_t)(cz * MAP + cx)] != 0;
    };
    for (const RelicSpot& r : L.relics)
        if (!reached(r.x, r.z)) return false;
    for (const UndeadSpawn& u : L.undead)
        if (!reached(u.x, u.z)) return false;
    for (const GargSpawn& g : L.gargs)
        if (!reached(g.x, g.z)) return false;
    if (!reached(L.portalX0 + 0.5f, L.portalZ + 1.5f)) return false;

    g_catacombStats.rooms = (int)rooms.size();
    return true;
}

}  // namespace catacomb_detail

// Fills L with a catacomb level for `seed`. Returns false if no attempt validates.
inline bool generateCatacombs(Level& L, uint32_t seed) {
    using namespace catacomb_detail;
    g_catacombStats = CatacombStats{};

    TemplateSet T;
    T.all = loadRoomTemplates();
    for (int i = 0; i < (int)T.all.size(); i++) {
        const std::string& tg = T.all[(size_t)i].tags;
        if (tg == "start") T.start.push_back(i);
        else if (tg == "exit") T.exit.push_back(i);
        else if (tg == "relic") T.relic.push_back(i);
        else if (tg == "normal") T.normal.push_back(i);
    }
    if (T.start.empty() || T.exit.empty() || T.relic.empty() || T.normal.empty()) return false;

    GenRng rng(seed);
    for (int attempt = 0; attempt < 20; attempt++) {
        g_catacombStats.attempts = attempt + 1;
        if (tryGenerate(L, T, rng)) return true;
        rng = GenRng(rng.next());
    }
    return false;
}
