#pragma once
// Player profiles: "who you are". A profile keeps everything persistent across runs
// (Renown, unlocks, lifetime stats) plus at most one active run, checkpointed at the
// start of each level. Stored as simple key=value text files, one per profile.
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <algorithm>
#include <ctime>
#include <cstdint>
#include <cctype>

namespace fs = std::filesystem;

struct Profile {
    std::string path;  // file on disk
    std::string name;
    int64_t created = 0, lastPlayed = 0;

    // persistent (across runs)
    int renown = 0;
    int runsStarted = 0, runsWon = 0, deaths = 0, totalKills = 0, bestLevel = 0;
    std::vector<std::string> unlocks;

    // the active run (checkpoint = start of runLevel)
    bool runActive = false;
    std::string runClass = "priest";
    int runLevel = 1;
    float runHp = 100, runMaxHp = 100, runMana = 100, runMaxMana = 100;
    int runKills = 0;
    float runTime = 0;
    std::vector<std::string> runPrayers, runItems;  // the loadout drafted for this run
    std::vector<std::string> runWeapons;             // extra weapons drafted or found this run (the scepter is always owned)
    int scepterTier = 1;                             // 1-3: SCEPTER OF DAWN, II, III (raised by dawnstones)
    uint32_t runSeed = 1;                            // drives generated zones
};

inline std::string joinList(const std::vector<std::string>& v) {
    std::string s;
    for (size_t i = 0; i < v.size(); i++) s += (i ? "," : "") + v[i];
    return s;
}
inline std::vector<std::string> splitList(const std::string& s) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, ','))
        if (!item.empty()) out.push_back(item);
    return out;
}

class ProfileStore {
public:
    std::string dir;

    void init(const std::string& baseDir) {
        dir = (fs::path(baseDir) / "profiles").string();
        std::error_code ec;
        fs::create_directories(dir, ec);
    }

    std::vector<Profile> list() const {
        std::vector<Profile> out;
        std::error_code ec;
        for (auto& e : fs::directory_iterator(dir, ec)) {
            if (e.path().extension() != ".txt") continue;
            Profile p;
            if (load(e.path().string(), p)) out.push_back(p);
        }
        std::sort(out.begin(), out.end(), [](const Profile& a, const Profile& b) { return a.lastPlayed > b.lastPlayed; });
        return out;
    }

    bool nameTaken(const std::string& name) const {
        for (auto& p : list())
            if (p.name == name) return true;
        return false;
    }

    Profile create(const std::string& name) const {
        Profile p;
        p.name = name;
        p.created = p.lastPlayed = (int64_t)std::time(nullptr);
        std::string base;
        for (char c : name) base += (std::isalnum((unsigned char)c) ? (char)std::tolower((unsigned char)c) : '_');
        if (base.empty()) base = "profile";
        std::string path = (fs::path(dir) / (base + ".txt")).string();
        for (int i = 2; fs::exists(path); i++) path = (fs::path(dir) / (base + "_" + std::to_string(i) + ".txt")).string();
        p.path = path;
        save(p);
        return p;
    }

    bool save(Profile& p) const {
        p.lastPlayed = (int64_t)std::time(nullptr);
        std::string tmp = p.path + ".tmp";
        {
            std::ofstream f(tmp);
            if (!f) return false;
            f << "name=" << p.name << "\n"
              << "created=" << p.created << "\n"
              << "lastPlayed=" << p.lastPlayed << "\n"
              << "renown=" << p.renown << "\n"
              << "runsStarted=" << p.runsStarted << "\n"
              << "runsWon=" << p.runsWon << "\n"
              << "deaths=" << p.deaths << "\n"
              << "totalKills=" << p.totalKills << "\n"
              << "bestLevel=" << p.bestLevel << "\n"
              << "unlocks=" << joinList(p.unlocks) << "\n"
              << "run.active=" << (p.runActive ? 1 : 0) << "\n"
              << "run.class=" << p.runClass << "\n"
              << "run.level=" << p.runLevel << "\n"
              << "run.hp=" << p.runHp << "\n"
              << "run.maxHp=" << p.runMaxHp << "\n"
              << "run.mana=" << p.runMana << "\n"
              << "run.maxMana=" << p.runMaxMana << "\n"
              << "run.kills=" << p.runKills << "\n"
              << "run.time=" << p.runTime << "\n"
              << "run.prayers=" << joinList(p.runPrayers) << "\n"
              << "run.items=" << joinList(p.runItems) << "\n"
              << "run.weapons=" << joinList(p.runWeapons) << "\n"
              << "run.scepterTier=" << p.scepterTier << "\n"
              << "run.seed=" << p.runSeed << "\n";
            if (!f) return false;
        }
        std::error_code ec;
        fs::rename(tmp, p.path, ec);  // atomic replace: a crash never leaves a half-written save
        return !ec;
    }

    void remove(const Profile& p) const {
        std::error_code ec;
        fs::remove(p.path, ec);
    }

    static bool load(const std::string& path, Profile& p) {
        std::ifstream f(path);
        if (!f) return false;
        p = Profile();
        p.path = path;
        std::string line;
        auto num = [](const std::string& v) { try { return std::stod(v); } catch (...) { return 0.0; } };
        while (std::getline(f, line)) {
            auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string k = line.substr(0, eq), v = line.substr(eq + 1);
            if (k == "name") p.name = v;
            else if (k == "created") p.created = (int64_t)num(v);
            else if (k == "lastPlayed") p.lastPlayed = (int64_t)num(v);
            else if (k == "renown") p.renown = (int)num(v);
            else if (k == "runsStarted") p.runsStarted = (int)num(v);
            else if (k == "runsWon") p.runsWon = (int)num(v);
            else if (k == "deaths") p.deaths = (int)num(v);
            else if (k == "totalKills") p.totalKills = (int)num(v);
            else if (k == "bestLevel") p.bestLevel = (int)num(v);
            else if (k == "unlocks") p.unlocks = splitList(v);
            else if (k == "run.active") p.runActive = num(v) != 0;
            else if (k == "run.class") p.runClass = v;
            else if (k == "run.level") p.runLevel = (int)num(v);
            else if (k == "run.hp") p.runHp = (float)num(v);
            else if (k == "run.maxHp") p.runMaxHp = (float)num(v);
            else if (k == "run.mana") p.runMana = (float)num(v);
            else if (k == "run.maxMana") p.runMaxMana = (float)num(v);
            else if (k == "run.kills") p.runKills = (int)num(v);
            else if (k == "run.time") p.runTime = (float)num(v);
            else if (k == "run.prayers") p.runPrayers = splitList(v);
            else if (k == "run.items") p.runItems = splitList(v);
            else if (k == "run.weapons") p.runWeapons = splitList(v);
            else if (k == "run.scepterTier") p.scepterTier = std::clamp((int)num(v), 1, 3);
            else if (k == "run.seed") p.runSeed = (uint32_t)num(v);
        }
        return !p.name.empty();
    }
};
