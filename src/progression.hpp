#pragma once
// Abilities (prayers and oaths) and the catalog of unlockables found in reliquaries.
#include <string>
#include <cstring>
#include <sstream>

enum PrayerId { PR_MEND, PR_SMITE, PR_RENEWAL, PR_RADIANCE, PR_AEGIS, PR_PURIFY,
                PR_SHIELD_BASH, PR_LAY_ON_HANDS, PR_CHARGE, PR_CONSECRATE, PR_AVENGERS_SHIELD,
                PR_ROOTS, PR_REGROWTH, PR_BARKSKIN, PR_SWARM, PR_MOONFIRE, PR_CALL_LIGHTNING, PR_COUNT };
// which resource an ability spends: Faith (Priest), Zeal (Paladin), or the caster's class resource (shared)
enum AbilityRes { RES_FAITH, RES_ZEAL, RES_CLASS };
struct PrayerDef { const char* id; const char* name; float cost; float cooldown; int res; };
static const PrayerDef PRAYERS[PR_COUNT] = {
    {"mend", "MEND", 35, 1.2f, RES_FAITH},
    {"smite", "SMITE", 25, 0.9f, RES_CLASS},
    {"renewal", "RENEWAL", 20, 1.0f, RES_FAITH},
    {"radiance", "RADIANCE", 40, 1.5f, RES_FAITH},
    {"aegis", "AEGIS", 30, 1.0f, RES_FAITH},
    {"purify", "PURIFY", 25, 1.0f, RES_CLASS},
    {"shield_bash", "SHIELD BASH", 20, 4.0f, RES_ZEAL},
    {"lay_on_hands", "LAY ON HANDS", 50, 12.0f, RES_ZEAL},
    {"charge", "CHARGE", 30, 6.0f, RES_ZEAL},
    {"consecrate", "CONSECRATE", 40, 10.0f, RES_ZEAL},
    {"avengers_shield", "AVENGER'S SHIELD", 35, 8.0f, RES_ZEAL},
    {"roots", "ROOTS", 0, 6, RES_CLASS},
    {"regrowth", "REGROWTH", 0, 12, RES_CLASS},
    {"barkskin", "BARKSKIN", 0, 14, RES_CLASS},
    {"swarm", "SWARM", 0, 8, RES_CLASS},
    {"moonfire", "MOONFIRE", 0, 7, RES_CLASS},
    {"call_lightning", "LIGHTNING", 0, 10, RES_CLASS},
};
inline int prayerIndex(const std::string& id) {
    for (int i = 0; i < PR_COUNT; i++)
        if (id == PRAYERS[i].id) return i;
    return -1;
}

enum UnlockKind { UK_PRAYER, UK_ITEM, UK_WEAPON, UK_CALLING };
struct Unlockable {
    const char* id;
    const char* name;
    int kind;
    const char* cls;  // "priest", "druid", "priest,paladin", ... or "any"
    int minRenown;    // lifetime Renown a profile needs before this can be unlocked
    const char* desc;
};
static const Unlockable CATALOG[] = {
    {"smite", "SMITE", UK_PRAYER, "priest,paladin", 0, "A HEAVY STRIKE OF LIGHT WHERE YOU AIM"},
    {"renewal", "RENEWAL", UK_PRAYER, "priest", 0, "HEALS 40 OVER EIGHT SECONDS"},
    {"radiance", "RADIANCE", UK_PRAYER, "priest", 40, "A BURST THAT HURTS AND HURLS FOES BACK"},
    {"aegis", "AEGIS", UK_PRAYER, "priest", 80, "TURNS ASIDE MOST HARM FOR SIX SECONDS"},
    {"purify", "PURIFY", UK_PRAYER, "priest,paladin", 20, "CLEANSES BURNS, POISON AND CURSES"},
    {"charge", "CHARGE", UK_PRAYER, "paladin", 0, "A RUSH FORWARD. THE FIRST FOE STRUCK IS STUNNED"},
    {"consecrate", "CONSECRATE", UK_PRAYER, "paladin", 40, "A HOLY CIRCLE. FOES WITHIN BURN, YOU TAKE LESS HARM"},
    {"avengers_shield", "AVENGER'S SHIELD", UK_PRAYER, "paladin", 80, "A THROWN SHIELD THAT LEAPS BETWEEN THREE FOES"},
    {"ember_heart", "EMBER HEART", UK_ITEM, "any", 0, "+20 MAXIMUM HEALTH"},
    {"pilgrim_flask", "PILGRIM'S FLASK", UK_ITEM, "priest,paladin", 30, "+25 MAXIMUM FAITH"},
    {"vigil_censer", "VIGIL CENSER", UK_ITEM, "priest", 60, "FAITH RETURNS 60% FASTER"},
    {"zealot_sigil", "ZEALOT'S SIGIL", UK_ITEM, "paladin", 30, "ZEAL BUILDS 50% FASTER"},
    {"thornwood_charm", "THORNWOOD CHARM", UK_ITEM, "druid", 100, "+20% THRIVE GROWTH"},
    {"abbess_staff", "STAFF OF THE ABBESS", UK_WEAPON, "priest", 0, "LIGHTNING THAT LEAPS BETWEEN THREE FOES"},
    {"barkskin", "BARKSKIN", UK_PRAYER, "druid", 60, "REDUCES INCOMING DAMAGE. STRONGEST AS BEAR"},
    {"swarm", "SWARM", UK_PRAYER, "druid", 100, "STING NEARBY FOES. STRONGEST AS WOLF"},
    {"moonfire", "MOONFIRE", UK_PRAYER, "druid", 140, "BURN THE FOE YOU AIM AT. STRONGEST AS RAVEN"},
    {"call_lightning", "CALL LIGHTNING", UK_PRAYER, "druid", 200, "LIGHTNING GAINS POWER UNDER OPEN SKY. STRONGEST AS RAVEN"},
    {"deep_roots", "DEEP ROOTS", UK_ITEM, "druid", 300, "BEAR SOLSTICE LASTS TWICE AS LONG"},
    {"endless_summer", "ENDLESS SUMMER", UK_ITEM, "druid", 320, "WOLF POWER FADES HALF AS FAST IN WANE"},
    {"evergreen", "EVERGREEN", UK_ITEM, "druid", 340, "FORMS KEEP A LOWER SOLSTICE PEAK AND NEVER WANE"},
    {"quickening", "QUICKENING", UK_ITEM, "druid", 360, "THRIVE GROWS 35% FASTER"},
    {"turning_storm", "TURNING STORM", UK_ITEM, "druid", 380, "TURNING BURSTS LAST LONGER OR HIT HARDER"},
    {"thornwood_seed", "THE THORNWOOD SEED", UK_CALLING, "any", 300, "THE CALLING OF THE DRUID. UNLOCKS THE DRUID"},
    {"oathstone", "THE OATHSTONE", UK_CALLING, "any", 150, "THE CALLING OF THE PALADIN. UNLOCKS THE PALADIN"},
};
static const int CATALOG_N = sizeof(CATALOG) / sizeof(CATALOG[0]);

inline const Unlockable* findUnlock(const std::string& id) {
    for (const auto& u : CATALOG)
        if (id == u.id) return &u;
    return nullptr;
}
// u.cls is "any" or a comma-separated list of class ids
inline bool usableBy(const Unlockable& u, const std::string& cls) {
    if (!strcmp(u.cls, "any")) return true;
    std::stringstream ss(u.cls);
    std::string t;
    while (std::getline(ss, t, ','))
        if (t == cls) return true;
    return false;
}
