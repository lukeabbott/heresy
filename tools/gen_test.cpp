// Standalone checker for the catacomb generator (no SDL, no OpenGL).
//   gen_test            run seeds 1..50, one summary line per seed
//   gen_test --print N  print seed N's map as ASCII
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "generator.hpp"

static int countEnemies(const Level& L) {
    return (int)(L.undead.size() + L.gargs.size());
}

static void printMap(const Level& L) {
    const int W = L.W, H = L.H;
    int minX = W, minZ = H, maxX = -1, maxZ = -1;
    for (int z = 0; z < H; z++)
        for (int x = 0; x < W; x++) {
            if (L.cells[(size_t)(z * W + x)].solid) continue;
            minX = std::min(minX, x);
            maxX = std::max(maxX, x);
            minZ = std::min(minZ, z);
            maxZ = std::max(maxZ, z);
        }
    minX = std::max(0, minX - 1);
    minZ = std::max(0, minZ - 1);
    maxX = std::min(W - 1, maxX + 1);
    maxZ = std::min(H - 1, maxZ + 1);

    std::vector<char> ch((size_t)(W * H), ' ');
    for (int z = 0; z < H; z++)
        for (int x = 0; x < W; x++) {
            const Cell& c = L.cells[(size_t)(z * W + x)];
            char o;
            if (c.solid) o = '#';
            else if (c.floor > 2.5f) o = 'E';
            else if (c.water) o = '~';
            else if (c.floor > 0.2f) o = '^';
            else if (c.floor < -0.1f) o = ',';
            else if (c.ceil < 2.0f) o = '_';
            else o = '.';
            ch[(size_t)(z * W + x)] = o;
        }
    auto put = [&](float x, float z, char o) {
        const int cx = (int)std::floor(x), cz = (int)std::floor(z);
        if (cx >= 0 && cz >= 0 && cx < W && cz < H) ch[(size_t)(cz * W + cx)] = o;
    };
    put(L.startX, L.startZ, '@');
    for (const RelicSpot& r : L.relics) put(r.x, r.z, 'R');
    for (const UndeadSpawn& u : L.undead) put(u.x, u.z, u.type == U_ACOLYTE ? 'a' : u.type == U_DEACON ? 'd' : 'n');
    for (const GargSpawn& g : L.gargs) put(g.x, g.z, 'g');

    std::printf("    x:");
    for (int x = minX; x <= maxX; x++) std::printf("%c", (x % 10 == 0) ? '|' : ' ');
    std::printf("\n");
    for (int z = minZ; z <= maxZ; z++) {
        std::printf("%3d ", z);
        for (int x = minX; x <= maxX; x++) std::printf("%c", ch[(size_t)(z * W + x)]);
        std::printf("\n");
    }
}

int main(int argc, char** argv) {
    if (argc >= 2 && std::strcmp(argv[1], "--print") == 0) {
        if (argc < 3) {
            std::fprintf(stderr, "usage: gen_test --print SEED\n");
            return 2;
        }
        const uint32_t seed = (uint32_t)std::strtoul(argv[2], nullptr, 10);
        Level L;
        const bool ok = generateCatacombs(L, seed);
        std::printf("seed %u rooms %d enemies %d relics %d %s\n", (unsigned)seed, g_catacombStats.rooms,
                    countEnemies(L), (int)L.relics.size(), ok ? "ok" : "FAIL");
        if (!ok) return 1;
        printMap(L);
        return 0;
    }

    int fails = 0;
    for (uint32_t seed = 1; seed <= 50; seed++) {
        Level L;
        const bool ok = generateCatacombs(L, seed);
        if (!ok) fails++;
        std::printf("seed %2u  rooms %d  enemies %2d  relics %d  attempts %d  %s\n", (unsigned)seed,
                    g_catacombStats.rooms, countEnemies(L), (int)L.relics.size(), g_catacombStats.attempts,
                    ok ? "ok" : "FAIL");
    }
    std::printf("%d of 50 seeds ok\n", 50 - fails);
    return fails ? 1 : 0;
}
