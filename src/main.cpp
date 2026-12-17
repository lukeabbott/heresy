// HERESY: The Overgrown Sanctum — demo level
// A dark-fantasy first-person dungeon crawler in an overgrown ruin.
// SDL3 + OpenGL 3.3. All textures, sprites and sounds are generated at startup.
#include <epoxy/gl.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <vector>
#include <string>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <deque>
#include <sstream>

#include "math.hpp"
#include "textures.hpp"
#include "audio.hpp"
#include "font.hpp"
#include "level.hpp"
#include "profile.hpp"
#include "progression.hpp"
#include "generator.hpp"

// ------------------------------------------------------------------ tuning
static const float PLAYER_R = 0.3f;
static const float STAND_H = 1.75f;
static const float CROUCH_H = 1.0f;
static const float STEP_H = 0.45f;
static const float GRAVITY = 16.0f;
static const float JUMP_V = 5.6f;
static const float DOOR_OPEN_Y = 3.2f;
static const int MAX_LIGHTS = 32;
static const float HEAL_COST = 35.0f, HEAL_AMOUNT = 35.0f;
static const float SPARK_DELAY = 0.26f;
static const float STAFF_DELAY = 0.55f;     // Staff of the Abbess: time between zaps
static const float SCEPTER_RANGE = 18.0f;   // scepter bolts fizzle out here
static const float IMP_DROP_CHANCE = 0.5f;  // chance the Imp Champion leaves a dawnstone
static const float ABBESS_DROP_CHANCE = 0.5f;  // chance the Abbess leaves the staff (or a dawnstone)
static const V3 HOLY(1.0f, 0.82f, 0.42f);  // Scepter of Dawn light
static const V3 ZAP(0.75f, 0.6f, 1.0f);    // Staff of the Abbess light
static const int GARG_HP = 4;
static const int BOSS_HP = GARG_HP * 5;      // five times a gargoyle
static const float BOSS_R = 0.45f, BOSS_H = 2.0f, BOSS_SPEED = 5.2f;
static const int NUM_LEVELS = 3;
// The run's zones in order: 1 Graveyard (known), 2 Catacombs (generated), 3 Boarded Chapel (known)
enum ZoneId { Z_GRAVEYARD = 1, Z_CHAPEL = 2, Z_CATACOMBS = 3 };
enum CurseKind { CURSE_SILENCE, CURSE_FRAILTY, CURSE_ROT };
static int zoneForLevel(int level) { return level == 2 ? Z_CATACOMBS : (level == 3 ? Z_CHAPEL : Z_GRAVEYARD); }
static const int BOSS_VOLLEY = 3;            // fireballs in a row...
static const float BOSS_REST = 5.0f;         // ...then a rest of this many seconds
// Paladin: Zeal, the longsword, the block and charge
static const int W_LONGSWORD = 2;            // weapon id of the longsword (the Paladin's only weapon)
static const int W_THORNWOOD = 3;
enum DruidForm { FORM_HUMAN, FORM_HART, FORM_WOLF, FORM_RAVEN, FORM_BEAR };
static const char* const FORM_NAMES[] = {"HUMAN", "HART", "WOLF", "RAVEN", "BEAR"};
static const V3 THORN_GREEN(0.52f, 0.95f, 0.28f);
static const float ZEAL_MAX = 100.0f;
static const float PALADIN_MAXHP = 130.0f;
static const float CHARGE_SPEED = 20.0f, CHARGE_TIME = 0.4f;  // 8 m over 0.4 s
static const float CONSECRATE_R = 3.0f;
static const V3 ZEAL_GOLD(1.0f, 0.78f, 0.3f);
// a melee weapon: swings start on click, strike after the windup at everything in the arc
struct MeleeDef { const char* name; float damage, reach, arcDeg, windup, recovery, staminaCost; int maxTargets; };
static const MeleeDef LONGSWORD_DEF = {"LONGSWORD", 2.0f, 2.3f, 100.0f, 0.15f, 0.35f, 8.0f, 3};

// ------------------------------------------------------------------ shaders
static const char* WORLD_VS = R"(#version 330 core
layout(location=0) in vec3 aPos; layout(location=1) in vec3 aUVL; layout(location=2) in vec3 aN; layout(location=3) in vec4 aCol; layout(location=4) in float aSky;
uniform mat4 uVP;
out vec3 vPos; out vec3 vUVL; out vec3 vN; out vec4 vCol; out float vSky;
void main(){ vPos=aPos; vUVL=aUVL; vN=aN; vCol=aCol; vSky=aSky; gl_Position=uVP*vec4(aPos,1.0); })";

static const char* WORLD_FS = R"(#version 330 core
in vec3 vPos; in vec3 vUVL; in vec3 vN; in vec4 vCol; in float vSky;
uniform vec3 uMoonDir; uniform vec3 uMoonCol;
uniform sampler2DArray uAlb; uniform sampler2DArray uEmi;
uniform vec3 uEye; uniform int uNL; uniform vec4 uLP[32]; uniform vec3 uLC[32];
uniform vec3 uAmb; uniform vec3 uFog; uniform float uFogD; uniform float uTime; uniform float uWater;
out vec4 o;
void main(){
  vec3 uvl=vUVL;
  if(abs(uvl.z-uWater)<0.5) uvl.xy+=vec2(sin(uTime*0.7+uvl.y*4.0)*0.04, uTime*0.06);
  vec4 a=texture(uAlb,uvl); if(a.a<0.5) discard;
  float em=texture(uEmi,uvl).r;
  vec3 n=normalize(vN); vec3 L=uAmb + uMoonCol*vSky*(max(dot(n,uMoonDir),0.0)*0.6+0.4);
  for(int i=0;i<uNL;i++){
    vec3 d=uLP[i].xyz-vPos; float dist=length(d);
    float att=clamp(1.0-dist/uLP[i].w,0.0,1.0); att*=att;
    float df=max(dot(n,d/max(dist,1e-3)),0.0)*0.75+0.25;
    L+=uLC[i]*att*df;
  }
  vec3 c=a.rgb*vCol.rgb*L*(1.0-em) + a.rgb*em*1.5;
  c=mix(c, vec3(1.0,0.95,0.9), vCol.a);
  float fd=length(vPos-uEye); float f=1.0-exp(-fd*uFogD);
  c=mix(c,uFog,f*(1.0-0.6*em));
  o=vec4(c,1.0);
})";

static const char* SKY_VS = R"(#version 330 core
out vec2 vNdc;
void main(){ vec2 p=vec2(float((gl_VertexID<<1)&2), float(gl_VertexID&2))*2.0-1.0; vNdc=p; gl_Position=vec4(p,0.0,1.0); })";

static const char* SKY_FS = R"(#version 330 core
in vec2 vNdc; out vec4 o;
uniform vec3 uF; uniform vec3 uR; uniform vec3 uU; uniform vec2 uTan; uniform vec3 uMoon; uniform float uTime;
uniform vec3 uHorizon; uniform vec3 uZenith;
float hash(vec2 p){ return fract(sin(dot(p, vec2(127.1,311.7)))*43758.5453); }
float noise(vec2 p){ vec2 i=floor(p), f=fract(p); f=f*f*(3.0-2.0*f);
  return mix(mix(hash(i),hash(i+vec2(1,0)),f.x), mix(hash(i+vec2(0,1)),hash(i+vec2(1,1)),f.x), f.y); }
void main(){
  vec3 d=normalize(uF + uR*vNdc.x*uTan.x + uU*vNdc.y*uTan.y);
  float h=d.y;
  vec3 col=mix(uHorizon, uZenith, clamp(h*1.6,0.0,1.0));
  if(h<0.0) col=uHorizon*0.7;
  // stars
  vec2 sp=vec2(atan(d.z,d.x), asin(clamp(d.y,-1.0,1.0)))*95.0;
  vec2 cell=floor(sp); float r=hash(cell);
  if(r>0.975 && h>0.04){ vec2 f=fract(sp)-0.5; float s=smoothstep(0.22,0.0,length(f));
    col+=vec3(0.75,0.8,1.0)*s*((r-0.975)/0.025)*(0.6+0.4*sin(uTime*1.7+r*80.0))*clamp(h*4.0,0.0,1.0); }
  // thin drifting clouds
  vec2 cp=d.xz/max(h,0.08)*0.6 + vec2(uTime*0.004,0.0);
  float cl=noise(cp*2.0)*0.6+noise(cp*5.0)*0.4;
  col=mix(col, uHorizon*1.6, smoothstep(0.55,0.85,cl)*0.35*clamp(h*3.0,0.0,1.0));
  // moon with halo
  float m=dot(d,uMoon);
  col+=vec3(0.22,0.25,0.32)*pow(max(m,0.0),300.0)*1.2 + vec3(0.06,0.07,0.1)*pow(max(m,0.0),14.0);
  if(m>0.9993){ vec3 t=d-uMoon; float n=noise(t.xy*400.0)*0.5+noise(t.yz*900.0)*0.5;
    col=mix(col, vec3(0.92,0.93,0.86)*(0.78+0.25*n), smoothstep(0.9993,0.99945,m)); }
  o=vec4(col,1.0);
})";

static const char* GLOW_VS = R"(#version 330 core
layout(location=0) in vec3 aPos; layout(location=1) in vec2 aUV; layout(location=2) in vec4 aCol;
uniform mat4 uVP; out vec2 vUV; out vec4 vCol;
void main(){ vUV=aUV; vCol=aCol; gl_Position=uVP*vec4(aPos,1.0); })";

static const char* GLOW_FS = R"(#version 330 core
in vec2 vUV; in vec4 vCol; uniform sampler2D uTex; out vec4 o;
void main(){ o=vec4(vCol.rgb*texture(uTex,vUV).r*vCol.a,1.0); })";

static const char* HUD_VS = R"(#version 330 core
layout(location=0) in vec2 aPos; layout(location=1) in vec2 aUV; layout(location=2) in vec4 aCol;
uniform mat4 uP; out vec2 vUV; out vec4 vCol;
void main(){ vUV=aUV; vCol=aCol; gl_Position=uP*vec4(aPos,0.0,1.0); })";

static const char* HUD_FS = R"(#version 330 core
in vec2 vUV; in vec4 vCol; uniform sampler2D uTex; uniform sampler2D uEm; uniform int uUseEm; uniform vec3 uTint; out vec4 o;
void main(){
  vec4 t=texture(uTex,vUV);
  if(uUseEm==1){ float e=texture(uEm,vUV).r; t.rgb=t.rgb*(uTint*(1.0-e)+vec3(e)*1.25); }
  o=t*vCol;
})";

// Fullscreen post pass over the 3D scene (rendered to an HDR FBO): ACES-ish
// tonemap + exposure, gamma, vignette, subtle grain, hurt/heal edge tints.
// The HUD is drawn afterwards to the default framebuffer, so it stays crisp.
static const char* POST_VS = R"(#version 330 core
out vec2 vNdc;
void main(){ vec2 p=vec2(float((gl_VertexID<<1)&2), float(gl_VertexID&2))*2.0-1.0; vNdc=p; gl_Position=vec4(p,0.0,1.0); })";

static const char* POST_FS = R"(#version 330 core
in vec2 vNdc; out vec4 o;
uniform sampler2D uScene; uniform vec2 uRes; uniform float uTime, uExposure, uHurt, uHeal, uLowHp;
float hash(vec2 p){ return fract(sin(dot(p, vec2(127.1,311.7)))*43758.5453); }
vec3 aces(vec3 x){ return clamp((x*(2.51*x+0.03))/(x*(2.43*x+0.59)+0.14), 0.0, 1.0); }
void main(){
  vec2 uv=vNdc*0.5+0.5;
  vec3 c=texture(uScene, uv).rgb*uExposure;
  c=aces(c);
  c=pow(c, vec3(1.0/1.9));
  float d=distance(uv, vec2(0.5));
  float vig=smoothstep(0.42, 0.92, d);
  c*=1.0-0.38*vig;
  float edge=smoothstep(0.30, 0.85, d);
  float lowPulse=uLowHp*(0.6+0.4*sin(uTime*4.0));
  c=mix(c, vec3(0.45,0.05,0.03), clamp(uHurt*0.55+lowPulse*0.45,0.0,0.85)*edge);
  c=mix(c, vec3(0.10,0.35,0.16), uHeal*edge*0.35);
  float g=hash(floor(uv*uRes)+floor(uTime*24.0)*17.0)-0.5;
  c+=g*0.018;
  o=vec4(clamp(c,0.0,1.0),1.0);
})";

static GLuint compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof log, nullptr, log);
        SDL_Log("Shader compile error:\n%s", log);
        exit(1);
    }
    return s;
}
static GLuint program(const char* vs, const char* fs) {
    GLuint p = glCreateProgram();
    GLuint a = compile(GL_VERTEX_SHADER, vs), b = compile(GL_FRAGMENT_SHADER, fs);
    glAttachShader(p, a);
    glAttachShader(p, b);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(p, sizeof log, nullptr, log);
        SDL_Log("Program link error:\n%s", log);
        exit(1);
    }
    glDeleteShader(a);
    glDeleteShader(b);
    return p;
}

struct Mesh {
    GLuint vao = 0, vbo = 0;
    int count = 0, stride = 0;
    void init(std::initializer_list<int> attribs) {
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        stride = 0;
        for (int a : attribs) stride += a;
        int off = 0, i = 0;
        for (int a : attribs) {
            glVertexAttribPointer(i, a, GL_FLOAT, GL_FALSE, stride * 4, (void*)(intptr_t)(off * 4));
            glEnableVertexAttribArray(i);
            off += a;
            i++;
        }
    }
    void upload(const std::vector<float>& d, GLenum usage = GL_DYNAMIC_DRAW) {
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, d.size() * sizeof(float), d.empty() ? nullptr : d.data(), usage);
        count = (int)d.size() / stride;
    }
    void draw() const {
        if (!count) return;
        glBindVertexArray(vao);
        glDrawArrays(GL_TRIANGLES, 0, count);
    }
};

// ------------------------------------------------------------------ entities
struct Player {
    V3 pos, vel;
    float yaw = 0, pitch = 0;
    float height = STAND_H;
    bool onGround = true;
    float hp = 100, mana = 100;
    float maxHp = 100, maxMana = 100, manaRegen = 5;
    float fireCd = 0, healCd = 0;
    float aegisT = 0, renewT = 0, renewRate = 5;
    float bobT = 0, bobAmt = 0, viewOff = 0, landDip = 0;
    float hurtFlash = 0, healFlash = 0, kick = 0, castAnim = 0;
    float jumpBuffer = 0;
    float stamina = 100, maxStamina = 100, staminaDelay = 0;
    bool exhausted = false;
    bool sprinting = false;  // Shift-sprint active this frame (drives the FOV kick)
    float burnT = 0, burnDps = 0, poisonT = 0, poisonDps = 0, silenceT = 0, frailtyT = 0, rotT = 0;
    DruidForm form = FORM_HUMAN;
    float thrive = 0, shiftCd = 0, barkT = 0, barkReduction = 0, wolfSurge = 0;
    // Paladin
    float zeal = 0, zealIdle = 0;          // Zeal 0..100; seconds since we last dealt or took damage
    float swingT = -1;                     // seconds into a swing (-1: not swinging)
    bool swingDone = false;                // the swing has struck
    bool blocking = false;                 // shield raised
    float blockAge = 99, blockBreakT = 0, blockAmt = 0, parryFlash = 0;
    float chargeT = 0;                     // seconds of charge left
    V3 chargeDir;
    float consecT = 0, consecTick = 0;     // CONSECRATE time left and the next damage tick
    V3 consecC;                            // its centre (at our feet when cast)
};

enum GState { G_PERCH, G_WAKE, G_FLY, G_ATTACK, G_HURT, G_DYING, G_DEAD };
struct Gargoyle {
    V3 pos, vel;
    float hp = 4;
    bool spitter = false;
    GState st = G_PERCH;
    float t = 0, atkCd = 0, shootCd = 1.5f, flash = 0, pipT = 0, animT = 0, alertT = -1, spitAnim = 0, seed = 0;
    int crypt = -1;
};

struct Proj { V3 pos, vel; float life; bool enemy; float size; float dmg; int kind = 1; int curse = -1; float burn = 0; float dist = 0; };  // kind: 0 holy, 1 fire, 2 dark; curse: -1 none, else a CURSE_* kind applied on hit; burn: dps set on hit
static V3 projColor(const Proj& p) { return p.kind == 3 ? THORN_GREEN : p.kind == 0 ? HOLY : (p.kind == 2 ? V3(0.65f, 0.3f, 1.0f) : V3(1.0f, 0.45f, 0.1f)); }

enum UState { U_DORMANT, U_RISE, U_WALK, U_ATTACK, U_HURT, U_DYING, U_DEAD };
struct Undead {
    int type = U_ACOLYTE;
    V3 pos, vel;
    float hp = 5;
    UState st = U_DORMANT;
    float t = 0, atkCd = 0, shotCd = 2, cloudCd = 2, flash = 0, pipT = 0, animDist = 0, alertT = -1, seed = 0;
    bool struck = false;
    bool alive() const { return st != U_DYING && st != U_DEAD; }
};
struct Cloud { V3 p; float r, life, maxLife; };
struct Relic { V3 pos; std::string item; bool seen = false; };
struct Drop { V3 pos; std::string id; float bob; };  // boss drop: "dawnstone" or "abbess_staff"
struct Zap { V3 p; float life; V3 col = V3(0.75f, 0.6f, 1.0f); };  // one point of a lightning arc (or a gold shield arc)
struct Foe { V3 at; int kind; int idx; };
struct Moonfire { Foe target; float tick, damage; int remaining; };             // a living enemy: kind 0 gargoyle, 1 Imp Champion, 2 Abbess, 3 fallen priest
enum SheetKind { SK_LEVEL, SK_DEATH, SK_VICTORY, SK_LIVE };

enum BState { B_NONE, B_RISE, B_CHASE, B_ATTACK, B_CAST, B_DYING, B_DEAD };
struct Boss {
    V3 pos, vel;
    float hp = BOSS_HP;
    BState st = B_NONE;
    float t = 0, atkCd = 0, shotCd = 0, restT = 0, flash = 0, stepDist = 0, animDist = 0;
    int volley = 0;
    bool struck = false;
    bool alive() const { return st == B_RISE || st == B_CHASE || st == B_ATTACK || st == B_CAST; }
};

// Our Lady Abbess (chapel boss): phase 1 casts curses and strikes with her staff; at 0 hp she
// morphs into The Abcess (phase 2), who has claws, hellfire and a poison breath.
enum AState { A_NONE, A_APPEAR, A_WALK, A_STAFF, A_CURSE, A_MORPH, A_FIRE, A_BREATH, A_CLAW, A_DYING, A_DEAD };
struct Abbess {
    V3 pos, vel, facing;     // facing: flat direction her breath streams in
    float hp = 24, maxHp = 24;
    int phase = 1;
    AState st = A_NONE;
    float t = 0, atkCd = 0, curseCd = 0, fireCd = 0, breathCd = 0, flash = 0, animDist = 0;
    bool struck = false;
    bool alive() const { return st != A_NONE && st != A_DYING && st != A_DEAD; }
};
struct Particle { V3 p, v; float life, maxLife, size; V3 col; bool lit, grav; };
struct Light { V3 p, c; float rad, flicker, life, maxLife; int crypt = -1; };
struct Decor { V3 pos; int layer; float w, h; int crypt = -1; };

enum Mode { M_MENU, M_PLAY, M_PAUSED, M_DEAD, M_WON, M_SHEET };

// playable: implemented. unlock: a catalog id the profile must have before the class can be picked
struct ClassInfo { const char* id; const char* name; bool playable; const char* blurb; const char* unlock; const char* lockText; };
static const ClassInfo CLASSES[4] = {
    {"priest", "PRIEST", true, "A HEALER WHO WIELDS HOLY LIGHT. SCEPTER AND PRAYERS.", nullptr, nullptr},
    {"paladin", "PALADIN", true, "A HOLY WARRIOR. SWORD AND SHIELD, BLOCK AND PARRY. ZEAL BUILDS IN BATTLE.", "oathstone", "(FIND THE OATHSTONE)"},
    {"druid", "DRUID", true, "SHIFT THROUGH FOUR SEASONAL FORMS AND CAST NATURE RITES.", "thornwood_seed", "(FIND THE THORNWOOD SEED)"},
    {"bard", "BARD", false, "A WANDERER WHOSE SONGS ARE SPELLS. NOT YET AVAILABLE.", nullptr, nullptr},
};
static const char* className(const std::string& id) {
    for (auto& c : CLASSES)
        if (id == c.id) return c.name;
    return "UNKNOWN";
}
static std::string fmtTime(float secs) {
    int s = (int)secs;
    char buf[32];
    snprintf(buf, sizeof buf, "%d:%02d", s / 60, s % 60);
    return buf;
}


struct Game {
    SDL_Window* win = nullptr;
    Audio audio;
    Level lvl;
    Player pl;
    std::vector<Gargoyle> gargs;
    std::vector<Proj> projs;
    std::vector<Particle> parts;
    std::vector<Light> staticLights, flashes;
    std::vector<Decor> decor;
    std::vector<int> flow, walkFlow;
    Boss boss;
    Abbess abbess;
    std::vector<Undead> undead;
    std::vector<Cloud> clouds;
    std::vector<Relic> relics;
    std::vector<Moonfire> moonfires;
    std::vector<Drop> drops;      // boss drops, collected by walking over them
    std::vector<Zap> zaps;        // Staff of the Abbess lightning, drawn for a moment
    std::vector<int> weapons{0};  // what the player carries, in cycling order: 0 scepter, 1 staff
    int curWeapon = 0;            // index into weapons
    int curLevel = 1;
    int levelRenown = 0;
    std::vector<int> slots;      // prayer ids in slots 1..4
    int selSlot = 0;
    float prayerCd[PR_COUNT] = {0};
    bool showSheet = false;      // Tab held
    bool debugSprint = false;    // test hook: SPRINT token holds Shift and W
    bool debugBlock = false;     // test hook: BLOCK token holds the Paladin's block
    float flowT = 0;
    float doorY = 0;
    bool portalOpen = false;
    std::vector<bool> cryptCleared;
    std::vector<std::vector<int>> propGrid;
    int killed = 0, total = 0;
    Mode mode = M_PLAY;
    std::string msg;
    float msgT = 0, helpT = 12, time = 0, levelTime = 0, sealedMsgCd = 0;
    bool mouseCaptured = false;
    int sw = 1280, sh = 800;
    uint32_t rng = 12345;

    // feel: hitstop, screen shake, hitmarker, sprint/charge FOV (Phase 0)
    float hitstopT = 0, shakeT = 0, shakeDur = 1, shakeAmp = 0, hitmarkT = 0, curFov = 75.0f;
    void addShake(float amp, float dur) {
        float remaining = (shakeT > 0 && shakeDur > 0) ? shakeAmp * (shakeT / shakeDur) : 0.0f;
        if (shakeT > 0 && amp <= remaining) return;  // never clobber a stronger active shake
        shakeAmp = amp; shakeDur = dur; shakeT = dur;
    }
    void addHitstop(float dur) { hitstopT = std::max(hitstopT, dur); }

    // GL
    GLuint progWorld = 0, progGlow = 0, progHud = 0, progSky = 0, skyVao = 0;
    GLuint progPost = 0, fboPost = 0, texPost = 0, depthPost = 0;
    int postW = 0, postH = 0;
    bool postOk = false;
    GLuint texThornwood = 0, texWolfPaw = 0, texBearPaw = 0;
    GLuint texAlb = 0, texEmi = 0, texGlow = 0, texWand = 0, texWandEm = 0, texWhite = 0, texStaff = 0, texStaffEm = 0;
    GLuint texPalSword = 0, texPalSwordEm = 0, texShield = 0, texShieldEm = 0, texShieldUp = 0, texShieldUpEm = 0;
    Mesh worldMesh, dynMesh, glowMesh, hudMesh;
    std::vector<float> dynV, glowV, hudV;
    V3 camRight, camUp, camFwd, eye;
    V3 lightAtPlayer{1, 1, 1};

    // sounds
    Sound sSpark, sHolyBolt, sSmite, sRadiance, sAegis, sUndeadRise, sUndeadHurt, sUndeadDie, sDarkBolt, sPoison, sRelic, sSparkHit, sHeal, sWake, sHurtG, sDieG, sCrumble, sPlayerHurt, sClaw, sSpit, sFireHit, sRumble, sFizzle, sVictory, sJump, sLand, sAmbience, sChapel, sRoar, sBossHurt, sBossDie, sBigFire, sStomp, sSwing, sFireLight, sLightning, sClank;
    int ambOutVoice = -1, ambInVoice = -1;  // zone ambience beds (voice handles)
    bool ambIndoorCached = false, ambCacheKnown = false;  // updateAmbience gates on zone change

    float frand() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (rng & 0xFFFFFF) / 16777215.0f; }
    float frands() { return frand() * 2 - 1; }

    // -------------------------------------------------------------- world queries
    float ceilAt(const Cell& c) const { return c.door ? doorY : c.ceil; }
    const Cell* cellAt(float x, float z) const { return lvl.get((int)std::floor(x), (int)std::floor(z)); }
    float floorAt(float x, float z) const { const Cell* c = cellAt(x, z); return (c && !c->solid) ? c->floor : 0; }

    // highest prop top overlapping the rectangle (or -1e9)
    float propTop(float ax0, float az0, float ax1, float az1) const {
        float top = -1e9f;
        if (propGrid.empty()) return top;
        for (int cz = (int)std::floor(az0); cz <= (int)std::floor(az1); cz++)
            for (int cx = (int)std::floor(ax0); cx <= (int)std::floor(ax1); cx++) {
                if (cx < 0 || cz < 0 || cx >= lvl.W || cz >= lvl.H) continue;
                for (int i : propGrid[cz * lvl.W + cx]) {
                    const Prop& p = lvl.props[i];
                    if (ax1 > p.x0 && ax0 < p.x1 && az1 > p.z0 && az0 < p.z1) top = std::max(top, p.base + p.h);
                }
            }
        return top;
    }
    float groundAt(float x, float z) const { return std::max(floorAt(x, z), propTop(x, z, x, z)); }

    void span(float x, float z, float r, float& maxF, float& minC) const {
        int x0 = (int)std::floor(x - r), x1 = (int)std::floor(x + r - 1e-4f);
        int z0 = (int)std::floor(z - r), z1 = (int)std::floor(z + r - 1e-4f);
        maxF = -1e9f; minC = 1e9f;
        for (int cz = z0; cz <= z1; cz++)
            for (int cx = x0; cx <= x1; cx++) {
                const Cell* c = lvl.get(cx, cz);
                if (!c || c->solid) { maxF = 1e9f; minC = -1e9f; return; }
                maxF = std::max(maxF, c->floor);
                minC = std::min(minC, ceilAt(*c));
            }
        maxF = std::max(maxF, propTop(x - r, z - r, x + r, z + r));
    }
    bool fits(float x, float z, float feet, float h, float r = PLAYER_R) const {
        float maxF, minC;
        span(x, z, r, maxF, minC);
        if (maxF > feet + STEP_H) return false;
        return minC - std::max(feet, maxF) >= h - 1e-3f;
    }
    bool pointBlocked(V3 p) const {
        const Cell* c = cellAt(p.x, p.z);
        if (!c || c->solid) return true;
        if (p.y < c->floor || p.y > ceilAt(*c)) return true;
        return p.y < propTop(p.x, p.z, p.x, p.z);
    }
    bool los(V3 a, V3 b) const {
        V3 d = b - a;
        float L = len(d);
        int steps = (int)(L / 0.2f) + 1;
        for (int i = 1; i < steps; i++)
            if (pointBlocked(a + d * ((float)i / steps))) return false;
        return true;
    }
    bool flyable(const Cell* c) const { return c && !c->solid && ceilAt(*c) - c->floor >= 1.5f; }
    bool gargFits(V3 p) const {
        const float r = 0.35f;
        const float ox[5] = {0, -r, r, -r, r}, oz[5] = {0, -r, -r, r, r};
        for (int i = 0; i < 5; i++) {
            const Cell* c = cellAt(p.x + ox[i], p.z + oz[i]);
            if (!c || c->solid) return false;
            if (p.y - 0.45f < c->floor || p.y + 0.45f > ceilAt(*c)) return false;
        }
        return p.y - 0.45f >= propTop(p.x - r, p.z - r, p.x + r, p.z + r);
    }
    V3 playerEye() const { return pl.pos + V3(0, pl.height - 0.12f, 0); }

    // -------------------------------------------------------------- setup
    void initGL() {
        progWorld = program(WORLD_VS, WORLD_FS);
        progGlow = program(GLOW_VS, GLOW_FS);
        progHud = program(HUD_VS, HUD_FS);
        progSky = program(SKY_VS, SKY_FS);
        progPost = program(POST_VS, POST_FS);
        glGenVertexArrays(1, &skyVao);

        // world + sprite texture arrays
        std::vector<gen::Img> layers(L_COUNT);
        layers[L_STONE] = gen::stoneBricks(1, 0.25f, 0);
        layers[L_MOSSY] = gen::stoneBricks(2, 0.6f, 0);
        layers[L_VINE] = gen::stoneBricks(3, 0.4f, 6);
        layers[L_GRASS] = gen::grass(4);
        layers[L_FLAG] = gen::flagstone(5, 0.5f);
        layers[L_ROOTS] = gen::roots(6);
        layers[L_BARK] = gen::bark(7);
        layers[L_WATER] = gen::water(8);
        layers[L_GATE] = gen::planks(9, true, true);
        layers[L_GATE_OPEN] = gen::planks(9, true, false);
        layers[L_DIRT] = gen::dirt(10);
        layers[L_EXIT] = gen::exitFloor(11);
        layers[L_ENTRY] = gen::planks(12, false, false);
        layers[L_G_PERCH] = gen::gargoyle(0);
        layers[L_G_UP] = gen::gargoyle(1);
        layers[L_G_DOWN] = gen::gargoyle(2);
        layers[L_G_ATK] = gen::gargoyle(3);
        layers[L_FERN] = gen::fern();
        layers[L_SHROOM] = gen::mushrooms();
        layers[L_BRAZIER] = gen::brazier();
        layers[L_IMP_WALK1] = gen::imp(0);
        layers[L_IMP_WALK2] = gen::imp(1);
        layers[L_IMP_ATK] = gen::imp(2);
        layers[L_IMP_CAST] = gen::imp(3);
        layers[L_TREELINE] = gen::treeline(101);
        layers[L_CHAPEL] = gen::chapelFacade(102);
        layers[L_GREATSTONE] = gen::greatHeadstone(103);
        layers[L_HEADSTONE] = gen::headstone(104);
        layers[L_CROSS] = gen::crossStone(105);
        layers[L_SLAB] = gen::slabTop(106);
        layers[L_CRYPTWALL] = gen::cryptWall(107);
        layers[L_DEADTREE] = gen::deadTree(108);
        layers[L_CANDLES] = gen::candles();
        layers[L_BRAZIER_OFF] = gen::brazierOff();
        for (int t = 0; t < 3; t++)
            for (int p = 0; p < 3; p++) layers[L_ACO_1 + t * 3 + p] = gen::undead(t, p);
        layers[L_RELIQUARY] = gen::reliquary();
        layers[L_CHAPELWALL] = gen::chapelWall(110);
        layers[L_STAINED] = gen::stainedWall(111);
        layers[L_BEAMS] = gen::beams(112);
        layers[L_TILES] = gen::tiles(113);
        layers[L_WOOD] = gen::woodPlanks(114);
        for (int p = 0; p < 4; p++) {
            layers[L_ABB_1 + p] = gen::abbess(p);
            layers[L_ABC_1 + p] = gen::abcess(p);
        }
        std::vector<uint8_t> alb, em;
        for (auto& l : layers) (l.w == 128 ? l : gen::up2(l)).append(alb, em);  // all layers are 128x128
        auto makeArray = [&](const std::vector<uint8_t>& data) {
            GLuint t;
            glGenTextures(1, &t);
            glBindTexture(GL_TEXTURE_2D_ARRAY, t);
            glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, 128, 128, L_COUNT, 0, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
            glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
            return t;
        };
        texAlb = makeArray(alb);
        texEmi = makeArray(em);

        auto make2D = [&](const gen::Img& im, bool emissive, bool linear) {
            std::vector<uint8_t> a, e;
            im.append(a, e);
            GLuint t;
            glGenTextures(1, &t);
            glBindTexture(GL_TEXTURE_2D, t);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, im.w, im.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, emissive ? e.data() : a.data());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, linear ? GL_LINEAR : GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            return t;
        };
        texGlow = make2D(gen::glow(32), false, true);
        gen::Img w = gen::scepter();
        texWand = make2D(w, false, false);
        texWandEm = make2D(w, true, false);
        gen::Img st = gen::abbessStaff();
        texStaff = make2D(st, false, false);
        texStaffEm = make2D(st, true, false);
        texThornwood = make2D(gen::thornwoodStaff(), false, false);
        texWolfPaw = make2D(gen::druidPaw(false), false, false);
        texBearPaw = make2D(gen::druidPaw(true), false, false);
        gen::Img psw = gen::paladinSword();
        texPalSword = make2D(psw, false, false);
        texPalSwordEm = make2D(psw, true, false);
        gen::Img pshd = gen::paladinShield();
        texShield = make2D(pshd, false, false);
        texShieldEm = make2D(pshd, true, false);
        gen::Img pshu = gen::paladinShieldUp();
        texShieldUp = make2D(pshu, false, false);
        texShieldUpEm = make2D(pshu, true, false);
        gen::Img white(1, 1);
        white.set(0, 0, 1, 1, 1);
        texWhite = make2D(white, false, false);

        worldMesh.init({3, 3, 3, 4, 1});
        dynMesh.init({3, 3, 3, 4, 1});
        glowMesh.init({3, 2, 4});
        hudMesh.init({2, 2, 4});
    }

    void initAudio() {
        audio.init();
        sSpark = sfx::spark();
        sSmite = sfx::bell(0.9f, 520);
        sRadiance = sfx::bell(1.2f, 330);
        sAegis = sfx::bell(0.7f, 780);
        sUndeadRise = sfx::screech(0.9f, 160, 51);
        sUndeadHurt = sfx::thud(0.2f, 160, 90, 0.7f, 52);
        sUndeadDie = sfx::crumble();
        sDarkBolt = sfx::whoosh(0.45f, 53);
        sPoison = sfx::whoosh(0.8f, 54);
        sRelic = sfx::bell(1.4f, 660);
        sHolyBolt = sfx::holyBolt();
        sFireLight = sfx::whoosh(0.7f, 44);
        sSparkHit = sfx::sparkHit();
        sHeal = sfx::heal();
        sWake = sfx::screech(0.7f, 750, 3);
        sHurtG = sfx::screech(0.22f, 1100, 4);
        sDieG = sfx::screech(0.5f, 500, 6);
        sCrumble = sfx::crumble();
        sPlayerHurt = sfx::thud(0.3f, 140, 55, 0.5f, 7);
        sClaw = sfx::whoosh(0.18f, 8);
        sSpit = sfx::whoosh(0.4f, 10);
        sFireHit = sfx::thud(0.35f, 90, 40, 0.9f, 11);
        sRumble = sfx::rumble();
        sFizzle = sfx::fizzle();
        sVictory = sfx::victory();
        sJump = sfx::thud(0.1f, 200, 120, 0.3f, 12);
        sLand = sfx::thud(0.14f, 90, 50, 0.6f, 13);
        sAmbience = sfx::ambience();
        sChapel = sfx::chapelPad();
        sRoar = sfx::screech(1.6f, 170, 30);
        sBossHurt = sfx::screech(0.25f, 330, 31);
        sBossDie = sfx::screech(2.2f, 140, 34);
        sBigFire = sfx::whoosh(0.55f, 32);
        sStomp = sfx::thud(0.16f, 70, 38, 0.5f, 33);
        sSwing = sfx::whoosh(0.25f, 35);
        sClank = sfx::thud(0.14f, 420, 300, 0.7f, 61);  // a shield taking a blow
        {  // lightning crackle: noise that starts sharp and falls away
            uint32_t lcg = 77;
            auto nr = [&lcg]() { lcg = lcg * 1664525u + 1013904223u; return (lcg >> 8) / 8388608.0f - 1.0f; };
            int n = (int)(0.4f * Audio::RATE);
            float lp = 0;
            for (int i = 0; i < n; i++) {
                float u = (float)i / n;
                lp += (nr() - lp) * (0.5f - 0.4f * u);
                float crack = nr() > 0.88f ? nr() : 0;
                sLightning.s.push_back((lp * 0.5f + crack * 0.6f) * std::exp(-u * 8));
            }
        }
        updateAmbience();
    }

    // Zone ambience beds: forest birds/wind outdoors (Graveyard), chapel pad
    // indoors (Catacombs/Chapel). Crossfaded via mixer voice gains. This also
    // fixes the old bug where the forest loop played forever, indoors included.
    void updateAmbience() {
        bool indoor = (lvl.number == Z_CHAPEL || lvl.number == Z_CATACOMBS);
        // Zone changes only on level load; don't lock the audio stream every frame.
        if (ambCacheKnown && indoor == ambIndoorCached && ambOutVoice >= 0 && ambInVoice >= 0) return;
        if (ambOutVoice < 0 || !audio.voiceAlive(ambOutVoice))
            ambOutVoice = audio.play(sAmbience, 0.55f, 0, true, indoor ? 0.0f : 1.0f);
        else
            audio.setVoiceGain(ambOutVoice, indoor ? 0.0f : 1.0f);
        if (ambInVoice < 0 || !audio.voiceAlive(ambInVoice))
            ambInVoice = audio.play(sChapel, 0.5f, 0, true, indoor ? 1.0f : 0.0f);
        else
            audio.setVoiceGain(ambInVoice, indoor ? 1.0f : 0.0f);
        if (ambOutVoice >= 0 && ambInVoice >= 0) { ambIndoorCached = indoor; ambCacheKnown = true; }
    }

    void playAt(const Sound& s, V3 p, float vol) {
        V3 d = p - eye;
        float dist = len(d);
        float pan = dist > 0.01f ? dot(d / dist, camRight) * 0.8f : 0;
        audio.play(s, vol / (1 + dist * 0.12f), pan);
    }

    // -------------------------------------------------------------- level mesh
    static void pushV(std::vector<float>& v, V3 p, float u, float t, float layer, V3 n, V3 col, float flash, float sky) {
        float d[14] = {p.x, p.y, p.z, u, t, layer, n.x, n.y, n.z, col.x, col.y, col.z, flash, sky};
        v.insert(v.end(), d, d + 14);
    }
    // quad a,b,c,d with matching uvs; sky = 1 for surfaces under the open sky (moonlit)
    static void quad(std::vector<float>& v, const V3 p[4], const float uv[8], float layer, V3 n, V3 col, float flash = 0, float sky = 0) {
        const int idx[6] = {0, 1, 2, 0, 2, 3};
        for (int i : idx) pushV(v, p[i], uv[i * 2], uv[i * 2 + 1], layer, n, col, flash, sky);
    }
    void wall(std::vector<float>& v, int x, int z, int dir, float y0, float y1, int layer, float sky) {
        if (y1 - y0 < 0.001f) return;
        V3 a, b, n;
        float ua, ub;
        float shade = 1.0f;
        switch (dir) {
        case 0: a = {(float)x, 0, (float)z}; b = {(float)x + 1, 0, (float)z}; n = {0, 0, 1}; ua = x * 0.5f; ub = (x + 1) * 0.5f; break;
        case 1: a = {(float)x + 1, 0, (float)z + 1}; b = {(float)x, 0, (float)z + 1}; n = {0, 0, -1}; ua = -(x + 1) * 0.5f; ub = -x * 0.5f; break;
        case 2: a = {(float)x, 0, (float)z + 1}; b = {(float)x, 0, (float)z}; n = {1, 0, 0}; ua = -(z + 1) * 0.5f; ub = -z * 0.5f; shade = 0.85f; break;
        default: a = {(float)x + 1, 0, (float)z}; b = {(float)x + 1, 0, (float)z + 1}; n = {-1, 0, 0}; ua = z * 0.5f; ub = (z + 1) * 0.5f; shade = 0.85f; break;
        }
        float va0 = -y0 * 0.5f, va1 = -y1 * 0.5f;
        if (const Mural* m = lvl.mural(layer)) {
            if (dir >= 2) layer = L_STONE;  // the ends of a mural are plain stone
            else {
                float sp = m->a1 - m->a0;
                if (dir == 0) { ua = (x - m->a0) / sp; ub = (x + 1 - m->a0) / sp; }
                else { ua = (m->a1 - (x + 1)) / sp; ub = (m->a1 - x) / sp; }
                va0 = (m->y1 - y0) / (m->y1 - m->y0);
                va1 = (m->y1 - y1) / (m->y1 - m->y0);
            }
        } else if (layer == L_TREELINE || layer == L_STAINED) {  // stretched once over the face's height
            float k = layer == L_STAINED ? 0.25f : 0.3f;
            ua *= k * 2; ub *= k * 2;
            if (layer == L_TREELINE) { ua *= 0.5f; ub *= 0.5f; }
            va0 = 1; va1 = 0;
        }
        V3 p[4] = {{a.x, y0, a.z}, {b.x, y0, b.z}, {b.x, y1, b.z}, {a.x, y1, a.z}};
        float uv[8] = {ua, va0, ub, va0, ub, va1, ua, va1};
        quad(v, p, uv, (float)layer, n, V3(shade, shade, shade), 0, sky);
    }

    // axis-aligned prop geometry: gravestones, crosses, slabs, sarcophagi
    void buildProps(std::vector<float>& v) {
        for (const Prop& pr : lvl.props) {
            const Cell* c = cellAt((pr.x0 + pr.x1) * 0.5f, (pr.z0 + pr.z1) * 0.5f);
            float sk = (c && c->sky) ? 1.f : 0.f;
            float x0 = pr.x0, x1 = pr.x1, z0 = pr.z0, z1 = pr.z1, y0 = pr.base, h = pr.h;
            auto card = [&](float z, float nz, int layer, float top) {
                V3 p[4] = {{x0, y0, z}, {x1, y0, z}, {x1, y0 + top, z}, {x0, y0 + top, z}};
                float uv[8] = {0, 1, 1, 1, 1, 0, 0, 0};
                quad(v, p, uv, (float)layer, V3(0, 0, nz), V3(1, 1, 1), 0, sk);
            };
            auto sides = [&](float top, int layer) {  // tiled stone on all four sides
                V3 s0[4] = {{x0, y0, z1}, {x0, y0, z0}, {x0, y0 + top, z0}, {x0, y0 + top, z1}};
                V3 s1[4] = {{x1, y0, z0}, {x1, y0, z1}, {x1, y0 + top, z1}, {x1, y0 + top, z0}};
                float uz[8] = {z1 * 0.5f, 0, z0 * 0.5f, 0, z0 * 0.5f, -top * 0.5f, z1 * 0.5f, -top * 0.5f};
                quad(v, s0, uz, (float)layer, V3(-1, 0, 0), V3(0.85f, 0.85f, 0.85f), 0, sk);
                quad(v, s1, uz, (float)layer, V3(1, 0, 0), V3(0.85f, 0.85f, 0.85f), 0, sk);
            };
            auto ends = [&](float top, int layer) {
                V3 e0[4] = {{x0, y0, z0}, {x1, y0, z0}, {x1, y0 + top, z0}, {x0, y0 + top, z0}};
                V3 e1[4] = {{x1, y0, z1}, {x0, y0, z1}, {x0, y0 + top, z1}, {x1, y0 + top, z1}};
                float ux[8] = {x0 * 0.5f, 0, x1 * 0.5f, 0, x1 * 0.5f, -top * 0.5f, x0 * 0.5f, -top * 0.5f};
                quad(v, e0, ux, (float)layer, V3(0, 0, -1), V3(1, 1, 1), 0, sk);
                quad(v, e1, ux, (float)layer, V3(0, 0, 1), V3(1, 1, 1), 0, sk);
            };
            auto lid = [&](float top, int layer, bool full) {
                V3 p[4] = {{x0, y0 + top, z0}, {x0, y0 + top, z1}, {x1, y0 + top, z1}, {x1, y0 + top, z0}};
                float uvF[8] = {0, 0, 0, 1, 1, 1, 1, 0};
                float uvT[8] = {x0 * 0.5f, z0 * 0.5f, x0 * 0.5f, z1 * 0.5f, x1 * 0.5f, z1 * 0.5f, x1 * 0.5f, z0 * 0.5f};
                quad(v, p, full ? uvF : uvT, (float)layer, V3(0, 1, 0), V3(1, 1, 1), 0, sk);
            };
            switch (pr.kind) {
            case P_HEADSTONE: {
                float shoulder = h * (1 - 20.0f / 64.0f);  // where the rounded top begins in the texture
                card(z1, 1, L_HEADSTONE, h);
                card(z0, -1, L_HEADSTONE, h);
                sides(shoulder, L_STONE);
                lid(shoulder, L_STONE, false);
            } break;
            case P_CROSS:
                card(z1, 1, L_CROSS, h);
                card(z0, -1, L_CROSS, h);
                break;
            case P_SLAB:
            case P_SARCO:
            case P_ALTAR:
                sides(h, L_STONE);
                ends(h, L_STONE);
                lid(h, L_SLAB, true);
                break;
            case P_PEW:
                sides(h, L_WOOD);
                ends(h, L_WOOD);
                lid(h, L_WOOD, false);
                break;
            case P_RUBBLE:
                sides(h, L_STONE);
                ends(h, L_STONE);
                lid(h, L_STONE, false);
                break;
            default: break;
            }
        }
    }
    void buildWorldMesh() {
        std::vector<float> v;
        const int dx[4] = {0, 0, -1, 1}, dz[4] = {-1, 1, 0, 0};
        for (int z = 0; z < lvl.H; z++)
            for (int x = 0; x < lvl.W; x++) {
                const Cell& c = lvl.at(x, z);
                if (c.solid) continue;
                float X = (float)x, Z = (float)z;
                float sk = c.sky ? 1.f : 0.f;
                {
                    V3 p[4] = {{X, c.floor, Z}, {X, c.floor, Z + 1}, {X + 1, c.floor, Z + 1}, {X + 1, c.floor, Z}};
                    float uv[8] = {X * 0.5f, Z * 0.5f, X * 0.5f, (Z + 1) * 0.5f, (X + 1) * 0.5f, (Z + 1) * 0.5f, (X + 1) * 0.5f, Z * 0.5f};
                    quad(v, p, uv, c.ftex, V3(0, 1, 0), V3(1, 1, 1), 0, sk);
                }
                if (!c.sky) {
                    V3 p[4] = {{X, c.ceil, Z}, {X + 1, c.ceil, Z}, {X + 1, c.ceil, Z + 1}, {X, c.ceil, Z + 1}};
                    float uv[8] = {X * 0.5f, Z * 0.5f, (X + 1) * 0.5f, Z * 0.5f, (X + 1) * 0.5f, (Z + 1) * 0.5f, X * 0.5f, (Z + 1) * 0.5f};
                    quad(v, p, uv, c.ctex, V3(0, -1, 0), V3(0.9f, 0.9f, 0.9f));
                }
                for (int d = 0; d < 4; d++) {
                    const Cell* n = lvl.get(x + dx[d], z + dz[d]);
                    if (!n || n->solid) {
                        int t = (n && n->wover != 255) ? n->wover : c.wtex;
                        wall(v, x, z, d, c.floor, c.ceil, t, sk);
                    } else {
                        if (n->floor > c.floor) {
                            int t = c.water ? c.wtex : n->wtex;
                            if (t == L_STAINED) t = L_STONE;  // windows only belong on full-height walls
                            wall(v, x, z, d, c.floor, n->floor, t, sk);
                        }
                        if (n->ceil < c.ceil) {
                            // walls above a doorway stop at the building's roof
                            float topY = std::min(c.ceil, n->top);
                            int t = (c.sky && !n->sky && lvl.rimTex != 255) ? lvl.rimTex : (n->top < 1e8f ? n->wtex : c.wtex);
                            if (topY > n->ceil) wall(v, x, z, d, n->ceil, topY, t, sk);
                        }
                    }
                }
            }
        buildProps(v);
        worldMesh.upload(v, GL_STATIC_DRAW);
    }

    // -------------------------------------------------------------- game state
    void reset() {
        hitstopT = shakeT = hitmarkT = 0;
        curFov = 75.0f;
        lvl = Level();
        propGrid.clear();  // the old level's prop index is invalid for the new level
        int zone = zoneForLevel(curLevel);
        if (zone == Z_CATACOMBS) {
            if (generateCatacombs(lvl, levelSeed())) lvl.number = Z_CATACOMBS;
            else { SDL_Log("Catacombs generation failed for seed %u; using the chapel", levelSeed()); lvl = Level(); lvl.build(Z_CHAPEL); }
        } else {
            lvl.build(zone);
        }
        pl = Player();
        pl.pos = V3(lvl.startX, 0, lvl.startZ);
        pl.yaw = lvl.startYaw;
        gargs.clear();
        for (auto& s : lvl.gargs) {
            Gargoyle g;
            g.spitter = s.spitter;
            g.hp = s.spitter ? 3 : GARG_HP;
            g.crypt = s.crypt;
            g.pos = V3(s.x, 0, s.z);
            g.seed = frand() * 10;
            g.shootCd = 1.0f + frand();
            gargs.push_back(g);
        }
        for (auto& pr : lvl.props) pr.base = floorAt((pr.x0 + pr.x1) * 0.5f, (pr.z0 + pr.z1) * 0.5f);
        abbess = Abbess();
        undead.clear();
        for (auto& u : lvl.undead) {
            Undead d;
            d.type = u.type;
            d.hp = u.type == U_ACOLYTE ? 5 : (u.type == U_DEACON ? 6 : 8);
            d.pos = V3(u.x, floorAt(u.x, u.z), u.z);
            d.seed = frand() * 10;
            d.shotCd = 1.5f + frand();
            undead.push_back(d);
        }
        clouds.clear();
        drops.clear();
        zaps.clear();
        moonfires.clear();
        // reliquaries hold things this profile hasn't unlocked yet
        relics.clear();
        {
            std::vector<std::string> pool;
            const bool calledAsDruid = classOpen(2);
            for (const auto& u : CATALOG) {
                if (u.kind == UK_WEAPON || std::find(prof.unlocks.begin(), prof.unlocks.end(), u.id) != prof.unlocks.end())
                    continue;
                if (!calledAsDruid && std::strcmp(u.cls, "druid") == 0 && std::strcmp(u.id, "thornwood_charm") != 0)
                    continue;
                pool.push_back(u.id);
            }
            for (size_t i = 0; i + 1 < pool.size(); i++) std::swap(pool[i], pool[i + (size_t)(frand() * (pool.size() - i)) % (pool.size() - i)]);
            for (size_t i = 0; i < lvl.relics.size() && i < pool.size(); i++) {
                const RelicSpot& r = lvl.relics[i];
                relics.push_back({V3(r.x, floorAt(r.x, r.z), r.z), pool[i]});
                lvl.props.push_back({r.x - 0.28f, r.z - 0.28f, r.x + 0.28f, r.z + 0.28f, 1.0f, P_TRUNK, floorAt(r.x, r.z)});
            }
        }
        levelRenown = 0;
        propGrid.assign(lvl.W * lvl.H, {});
        for (int i = 0; i < (int)lvl.props.size(); i++) {
            const Prop& p = lvl.props[i];
            for (int z = (int)std::floor(p.z0); z <= (int)std::floor(p.z1); z++)
                for (int x = (int)std::floor(p.x0); x <= (int)std::floor(p.x1); x++)
                    if (x >= 0 && z >= 0 && x < lvl.W && z < lvl.H) propGrid[z * lvl.W + x].push_back(i);
        }
        for (auto& g : gargs) g.pos.y = groundAt(g.pos.x, g.pos.z) + 0.7f;
        applyLoadout();
        cryptCleared.assign(lvl.crypts.size(), false);
        total = (int)gargs.size();
        killed = 0;
        projs.clear();
        parts.clear();
        flashes.clear();
        doorY = 0;
        portalOpen = false;
        mode = M_PLAY;
        levelTime = 0;
        decor.clear();
        staticLights.clear();
        for (auto& d : lvl.decor) {
            float f = floorAt(d.x, d.z);
            decor.push_back({V3(d.x, f + d.h * 0.5f, d.z), d.layer, d.w, d.h, d.crypt});
            if (d.layer == L_BRAZIER || d.layer == L_BRAZIER_OFF)
                staticLights.push_back({V3(d.x, f + 1.3f, d.z), V3(1.0f, 0.55f, 0.22f), 8.5f, 1, -1, -1, d.crypt});
            if (d.layer == L_SHROOM) staticLights.push_back({V3(d.x, f + 0.4f, d.z), V3(0.25f, 0.65f, 0.85f), 4.5f, 0, -1, -1});
            if (d.layer == L_CANDLES) staticLights.push_back({V3(d.x, f + 0.7f, d.z), V3(1.0f, 0.65f, 0.3f), 7.0f, 1, -1, -1});
        }
        setMsg(lvl.name, 4);
        for (auto& f : prayerCd) f = 0;
        flow.assign(lvl.W * lvl.H, 1 << 29);
        walkFlow.assign(lvl.W * lvl.H, 1 << 29);
        boss = Boss();
        flowT = 0;
    }

    void setMsg(const std::string& m, float t) { msg = m; msgT = t; }

    void captureMouse(bool on) {
        mouseCaptured = on;
        SDL_SetWindowRelativeMouseMode(win, on);
    }

    // -------------------------------------------------------------- combat
    void damagePlayer(float dmg, V3 from, bool quiet = false) {
        if (mode != M_PLAY) return;
        pl.zealIdle = 0;
        if (pl.frailtyT > 0) dmg *= 1.5f;
        if (pl.aegisT > 0) dmg *= 0.3f;
        if (pl.form == FORM_BEAR) {
            if (!quiet) growThrive(0.8f);
            dmg *= 1 - 0.24f * formPower();
        }
        if (pl.barkT > 0) dmg *= 1 - pl.barkReduction;
        if (paladin()) dmg *= 0.8f;             // heavy armour
        if (inConsecrate(pl.pos)) dmg *= 0.8f;  // standing in CONSECRATE
        if (!quiet && pl.blocking && inFront(from)) {
            if (pl.blockAge <= 0.25f) {  // parry: the blow is turned aside and its maker stunned
                pl.parryFlash = 1;
                addHitstop(0.05f);
                addShake(0.05f, 0.2f);
                addFlash(playerEye(), V3(1.0f, 0.98f, 0.9f), 9, 0.4f);
                std::vector<Foe> alive;
                foesAlive(alive);
                int best = -1;
                float bd = 3.0f;
                for (int i = 0; i < (int)alive.size(); i++) {
                    float dd = len(alive[i].at - from);
                    if (dd < bd) { bd = dd; best = i; }
                }
                if (best >= 0) stunFoe(alive[best], 1.2f);
                addZeal(25);
                audio.play(sAegis, 0.9f);
                return;
            }
            if (pl.stamina >= 10) {  // the shield takes the blow: most of it is turned aside
                dmg *= 0.2f;
                pl.stamina -= 10;
                pl.staminaDelay = 0.7f;
                addZeal(8);
                audio.play(sClank, 0.9f);
            } else {                 // no stamina left to hold it: the guard breaks
                pl.blocking = false;
                pl.blockBreakT = 1.0f;
                setMsg("YOUR GUARD BREAKS", 1.5f);
            }
        }
        pl.hp -= dmg;
        if (quiet) {
            pl.hurtFlash = std::min(0.5f, pl.hurtFlash + dmg * 0.05f);
        } else {
            pl.hurtFlash = std::min(1.0f, pl.hurtFlash + 0.6f);
            addShake(0.07f, 0.25f);
            V3 push = pl.pos - from;
            push.y = 0;
            pl.vel += norm(push) * 3.0f;
            audio.play(sPlayerHurt, pl.aegisT > 0 ? 0.4f : 0.8f);
        }
        if (pl.hp <= 0) {
            pl.hp = 0;
            finishLevel(SK_DEATH);
        }
    }
    void applyBurn(float dps, float dur) {
        pl.burnDps = std::max(pl.burnDps, dps);
        pl.burnT = std::max(pl.burnT, dur);
    }
    void applyPoison(float dps, float dur) {
        pl.poisonDps = std::max(pl.poisonDps, dps);
        pl.poisonT = std::max(pl.poisonT, dur);
    }
    void applyCurse(int kind, float dur) {
        switch (kind) {
        case CURSE_SILENCE: pl.silenceT = std::max(pl.silenceT, dur); setMsg("YOUR PRAYERS ARE SILENCED", 2.5f); break;
        case CURSE_FRAILTY: pl.frailtyT = std::max(pl.frailtyT, dur); setMsg("A CURSE OF FRAILTY GRIPS YOU", 2.5f); break;
        case CURSE_ROT: pl.rotT = std::max(pl.rotT, dur); setMsg("ROT SEEPS INTO YOUR WOUNDS", 2.5f); break;
        }
    }

    void wake(Gargoyle& g) {
        if (g.st != G_PERCH) return;
        g.st = G_WAKE;
        g.t = 0.7f;
        playAt(sWake, g.pos, 0.8f);
        for (int i = 0; i < 12; i++) spawnDust(g.pos + V3(frands() * 0.4f, frands() * 0.5f, frands() * 0.4f));
        for (auto& o : gargs)
            if (&o != &g && o.st == G_PERCH && o.alertT < 0 && len(o.pos - g.pos) < 9 && los(o.pos, g.pos))
                o.alertT = 0.4f + frand() * 0.8f;
    }

    void hurtGarg(Gargoyle& g, float dmg, V3 dir) {
        if (g.st == G_DYING || g.st == G_DEAD) return;
        g.hp -= dmg;
        g.flash = 1;
        g.pipT = 1.5f;
        if (g.st == G_PERCH) wake(g);
        if (g.hp <= 0) {
            g.st = G_DYING;
            g.t = 0;
            g.vel = dir * 2.5f + V3(0, 1.5f, 0);
            playAt(sDieG, g.pos, 0.9f);
        } else {
            if (g.st != G_WAKE) { g.st = G_HURT; g.t = 0.22f; }
            g.vel += dir * 3.0f;
            playAt(sHurtG, g.pos, 0.7f);
        }
    }

    void crumble(Gargoyle& g) {
        g.st = G_DEAD;
        killed++;
        levelRenown += 3;
        playAt(sCrumble, g.pos, 1.0f);
        for (int i = 0; i < 40; i++) {
            Particle p;
            p.p = g.pos + V3(frands() * 0.4f, frands() * 0.5f, frands() * 0.4f);
            p.v = V3(frands() * 3, frand() * 4 + 1, frands() * 3);
            p.maxLife = p.life = 1.5f + frand() * 1.5f;
            p.size = 0.06f + frand() * 0.12f;
            float s = 0.7f + frand() * 0.4f;
            p.col = V3(s, s, s * 1.05f);
            p.lit = true;
            p.grav = true;
            parts.push_back(p);
        }
        for (int i = 0; i < 16; i++) spawnDust(g.pos + V3(frands() * 0.5f, frands() * 0.5f, frands() * 0.5f));
        checkSlayAll();
        if (g.crypt >= 0 && !cryptCleared[g.crypt]) {
            int left = 0;
            for (auto& o : gargs)
                if (o.crypt == g.crypt && o.st != G_DEAD) left++;
            if (left == 0) cleanseCrypt(g.crypt);
            else setMsg(std::to_string(left) + " MORE IN THE " + lvl.crypts[g.crypt].name + " CRYPT", 2.0f);
        }
    }
    int cryptsCleansed() const { return (int)std::count(cryptCleared.begin(), cryptCleared.end(), true); }
    void cleanseCrypt(int id) {
        cryptCleared[id] = true;
        for (auto& d : decor)
            if (d.crypt == id) {
                d.layer = L_BRAZIER;
                addFlash(d.pos + V3(0, 0.6f, 0), V3(1.0f, 0.6f, 0.2f), 7, 0.8f);
                burst(d.pos + V3(0, 0.4f, 0), V3(1.0f, 0.55f, 0.15f), 14, 2.5f, 0.25f, 0.7f);
            }
        const Crypt& c = lvl.crypts[id];
        playAt(sFireLight, V3(c.doorX, 1, c.doorZ), 1.0f);
        int n = cryptsCleansed();
        if (n < (int)cryptCleared.size())
            setMsg("THE " + c.name + " CRYPT IS CLEANSED  (" + std::to_string(n) + "/" + std::to_string((int)cryptCleared.size()) + ")", 3.5f);
        else
            spawnBoss();
    }
    void openPortal() {
        portalOpen = true;
        for (int x = lvl.portalX0; x <= lvl.portalX1; x++) {
            Cell& c = lvl.at(x, lvl.portalZ);
            c.floor = lvl.portalFloor;
            c.exitPad = true;
            c.ftex = L_EXIT;
        }
        buildWorldMesh();
        V3 pc = portalCenter();
        for (int i = 0; i < 40; i++) {
            Particle p;
            p.p = pc + V3(frands() * 0.8f, frand() * 2.5f, frands() * 0.3f);
            p.v = V3(frands() * 4, frand() * 3, frands() * 4);
            p.maxLife = p.life = 1.5f + frand();
            p.size = 0.1f + frand() * 0.15f;
            p.col = V3(0.5f, 0.5f, 0.55f);
            p.lit = true;
            p.grav = true;
            parts.push_back(p);
        }
        staticLights.push_back({pc + V3(0, 0.3f, 0), V3(0.65f, 0.45f, 1.0f), 9, 1, -1, -1});
        addFlash(pc, V3(0.8f, 0.6f, 1.0f), 12, 1.2f);
        audio.play(sRumble, 1.0f);
        setMsg(lvl.number == Z_GRAVEYARD ? "THE GREAT HEADSTONE SPLITS OPEN... A PORTAL BECKONS"
               : lvl.number == Z_CHAPEL ? "THE FALLEN ARE AT REST. THE ALTAR SCREEN CRUMBLES INTO LIGHT"
                                        : "THE LAST OF THEM FALLS. THE SEALED SHRINE OPENS ONWARD", 5);
    }
    uint32_t levelSeed() const { return prof.runSeed * 2654435761u + (uint32_t)curLevel * 7919u; }
    int livingEnemies() const {
        int n = 0;
        for (auto& u : undead) n += u.alive() ? 1 : 0;
        for (auto& g : gargs) n += g.st != G_DEAD ? 1 : 0;
        return n + (boss.alive() ? 1 : 0) + (abbess.alive() ? 1 : 0);
    }
    void checkSlayAll() {
        if (!lvl.slayAll || portalOpen) return;
        int left = livingEnemies();
        if (left == 0) {
            if (abbess.st != A_NONE) return;  // she is already dying, or her portal waits on her death
            if (lvl.number == Z_CHAPEL) spawnAbbess();
            else openPortal();
        } else if (left <= 3 && abbess.st == A_NONE) {
            setMsg(std::to_string(left) + (left == 1 ? " FOE REMAINS" : " FOES REMAIN"), 2.0f);
        }
    }
    V3 wispPos(size_t i) const {
        const Wisp& w = lvl.wisps[i];
        float t = time + i * 1.7f;
        return V3(w.x + std::sin(t * 0.37f) * 1.4f, w.y + std::sin(t * 1.3f) * 0.25f, w.z + std::cos(t * 0.29f) * 1.4f);
    }
    V3 portalCenter() const { return V3((lvl.portalX0 + lvl.portalX1 + 1) * 0.5f, lvl.portalFloor + 1.4f, lvl.portalZ + 0.5f); }

    void spawnDust(V3 p) {
        Particle d;
        d.p = p;
        d.v = V3(frands() * 0.6f, frand() * 0.8f, frands() * 0.6f);
        d.maxLife = d.life = 0.8f + frand() * 0.6f;
        d.size = 0.25f + frand() * 0.3f;
        d.col = V3(0.25f, 0.24f, 0.22f);
        d.lit = false;
        d.grav = false;
        parts.push_back(d);
    }
    void burst(V3 p, V3 col, int n, float speed, float size, float life) {
        for (int i = 0; i < n; i++) {
            Particle q;
            q.p = p;
            q.v = norm(V3(frands(), frands(), frands())) * (speed * (0.3f + frand() * 0.7f));
            q.maxLife = q.life = life * (0.5f + frand() * 0.5f);
            q.size = size * (0.6f + frand() * 0.6f);
            q.col = col;
            q.lit = false;
            q.grav = true;
            parts.push_back(q);
        }
    }
    void addFlash(V3 p, V3 c, float rad, float life) { flashes.push_back({p, c, rad, 0, life, life}); }

    void fireSpark() {
        V3 e = playerEye();
        V3 start = e + camFwd * 0.45f + camRight * 0.16f - camUp * 0.14f;
        V3 aim = e + camFwd * 40.0f;
        V3 dir = norm(aim - start);
        if (pointBlocked(start)) start = e;
        projs.push_back({start, dir * 28.0f, 2.0f, false, 0.45f, 1, 0});
        audio.play(sHolyBolt, 0.5f, 0.15f);
        pl.kick = 1;
        addFlash(start, HOLY, 5, 0.12f);
    }
    // -------------------------------------------------------------- weapons
    const char* druidAttackName() const {
        if (pl.form == FORM_WOLF) return "WOLF BITE";
        if (pl.form == FORM_BEAR) return "BEAR CLAWS";
        return "THORNWOOD STAFF";
    }
    int scepterTier() const { return std::clamp(prof.scepterTier, 1, 3); }
    std::string scepterName() const { int t = scepterTier(); return t == 1 ? "SCEPTER OF DAWN" : t == 2 ? "SCEPTER OF DAWN II" : "SCEPTER OF DAWN III"; }
    std::string weaponName(int id) const { return id == 1 ? "STAFF OF THE ABBESS" : id == W_LONGSWORD ? "LONGSWORD" : id == W_THORNWOOD ? "THORNWOOD STAFF" : scepterName(); }
    // the scepter's close-range damage (tier 1 is 1.0) and the distance its bolts keep full power to
    float scepterMul() const { static const float M[4] = {1, 1, 1.35f, 1.7f}; return M[scepterTier()]; }
    float scepterFullRange() const { static const float R[4] = {4, 4, 7, 10}; return R[scepterTier()]; }
    float scepterDamage() const { return 1.0f * scepterMul(); }
    // 1 out to fullRange, then a linear fade to 0.25 at 16 m
    static float falloffAt(float dist, float fullRange) {
        if (dist <= fullRange) return 1.0f;
        if (dist >= 16.0f) return 0.25f;
        return 1.0f - 0.75f * (dist - fullRange) / (16.0f - fullRange);
    }
    float boltPower(const Proj& p) const { return (p.enemy || p.kind != 0) ? 1.0f : falloffAt(p.dist, scepterFullRange()); }
    // rebuild the cycling list from the run: the scepter is always owned
    void buildWeapons() {
        if (paladin()) {  // the Paladin fights with the longsword alone
            weapons.assign(1, W_LONGSWORD);
            curWeapon = 0;
            return;
        }
        if (druid()) {
            weapons.assign(1, W_THORNWOOD);
            curWeapon = 0;
            return;
        }
        weapons.assign(1, 0);
        if (std::find(prof.runWeapons.begin(), prof.runWeapons.end(), "abbess_staff") != prof.runWeapons.end()) weapons.push_back(1);
        curWeapon = std::clamp(curWeapon, 0, (int)weapons.size() - 1);
    }
    void cycleWeapon(int d) {
        int n = (int)weapons.size();
        if (n < 2) return;
        curWeapon = ((curWeapon + d) % n + n) % n;
    }
    void fireWeapon() {
        if (weapons[curWeapon] == W_THORNWOOD) { fireThorns(); return; }
        if (weapons[curWeapon] == W_LONGSWORD) { startSwing(); return; }
        if (weapons[curWeapon] == 1) { pl.fireCd = STAFF_DELAY; fireStaff(); }
        else { pl.fireCd = SPARK_DELAY; fireSpark(); }
    }
    void fireThorns() {
        const bool wolf = pl.form == FORM_WOLF;
        const bool bear = pl.form == FORM_BEAR;
        pl.fireCd = wolf ? 0.26f : bear ? 0.56f : 0.42f;
        if (wolf || bear) {
            V3 eye = playerEye();
            std::vector<Foe> alive;
            foesAlive(alive);
            const float reach = bear ? 2.7f : 2.35f;
            for (const Foe& foe : alive) {
                V3 delta = foe.at - eye;
                if (len(delta) > reach || dot(norm(delta), camFwd) < (bear ? 0.48f : 0.68f) || !los(eye, foe.at))
                    continue;
                hurtFoe(foe, (bear ? 2.8f : 1.65f) * formPower(), norm(delta));
                burst(foe.at, THORN_GREEN, 6, 2, 0.1f, 0.25f);
                if (wolf) break;
            }
            pl.kick = 1;
            audio.play(sClank, 0.45f);
            return;
        }
        V3 right(std::cos(pl.yaw), 0, std::sin(pl.yaw));
        for (int i = -1; i <= 1; i++) {
            V3 direction = norm(camFwd + right * (i * 0.10f));
            projs.push_back({playerEye(), direction * 27, 0.52f, false, 0.22f, 0.65f * formPower(), 3});
        }
        pl.kick = 1;
        playAt(sLightning, playerEye(), 0.55f);
    }
    // a jagged bolt from a to b: glow points along it, each pushed a little off the line
    void addArc(V3 a, V3 b, V3 col = ZAP) {
        V3 d = b - a;
        float L = len(d);
        if (L < 0.01f) return;
        d = d / L;
        int n = std::max(2, (int)(L / 0.3f));
        for (int i = 0; i <= n; i++) {
            V3 p = a + (b - a) * ((float)i / n);
            if (i > 0 && i < n) p += norm(cross(d, V3(frands(), frands(), frands()))) * (frands() * 0.12f);
            zaps.push_back({p, 0.15f, col});
        }
    }
    // the first foe on the crosshair within range; if a wall comes first (or nothing is hit), 'end' is where the aim stops
    bool aimFoe(float range, Foe& first, V3& end) {
        V3 e = playerEye();
        end = e + camFwd * range;
        for (float d = 0.1f; d <= range; d += 0.1f) {
            V3 p = e + camFwd * d;
            if (pointBlocked(p)) { end = e + camFwd * (d - 0.1f); return false; }
            if (foeAt(p, 0.1f, first)) return true;
        }
        return false;
    }
    // a chain (lightning or a thrown shield) leaps on from the last foe struck: the nearest other living foe
    // within 7 m of it with a clear line, until there are maxN
    void chainFoes(std::vector<Foe>& struck, size_t maxN) {
        std::vector<Foe> alive;
        while (!struck.empty() && struck.size() < maxN) {
            V3 from = struck.back().at;
            alive.clear();
            foesAlive(alive);
            int best = -1;
            float bd = 7.0f;
            for (int i = 0; i < (int)alive.size(); i++) {
                if (std::any_of(struck.begin(), struck.end(), [&](const Foe& f) { return sameFoe(f, alive[i]); })) continue;
                float dd = len(alive[i].at - from);
                if (dd < bd && los(from, alive[i].at)) { bd = dd; best = i; }
            }
            if (best < 0) break;
            struck.push_back(alive[best]);
        }
    }
    // Staff of the Abbess: hitscan along the crosshair to the first foe (or a wall), then the lightning
    // leaps to up to two more living foes.
    void fireStaff() {
        V3 e = playerEye();
        V3 tip = e + camFwd * 0.45f + camRight * 0.16f + camUp * 0.02f;
        if (pointBlocked(tip)) tip = e;
        Foe first{};
        V3 end;
        bool hit = aimFoe(25.0f, first, end);
        std::vector<Foe> struck;
        if (hit) { struck.push_back(first); chainFoes(struck, 3); }
        std::vector<V3> pts{tip};
        if (hit) {
            for (const Foe& f : struck) pts.push_back(f.at);
        } else {
            pts.push_back(end);
        }
        float dmg = 0.5f * scepterDamage();
        for (const Foe& f : struck) {
            hurtFoe(f, dmg, camFwd);
            addFlash(f.at, ZAP, 6, 0.3f);
            burst(f.at, ZAP, 8, 2.5f, 0.1f, 0.3f);
        }
        for (size_t i = 0; i + 1 < pts.size(); i++) addArc(pts[i], pts[i + 1]);
        addFlash(tip, ZAP, 4, 0.15f);
        playAt(sLightning, pts[1], 0.8f);
        pl.kick = 1;
    }
    V3 dropPos(const Drop& d) const { return d.pos + V3(0, 0.12f * std::sin(time * 2.2f + d.bob), 0); }
    // walking onto a drop: the dawnstone raises the scepter (or turns to renown), the staff joins the run
    void takeDrop(const Drop& d) {
        audio.play(sRelic, 0.9f);
        if (d.id == "dawnstone") {
            if (!druid() && scepterTier() < 3) {
                prof.scepterTier = scepterTier() + 1;
                setMsg(std::string("THE SCEPTER OF DAWN BRIGHTENS (") + (prof.scepterTier == 2 ? "II" : "III") + ")", 4);
            } else {
                levelRenown += 40;
                setMsg("THE DAWNSTONE CRUMBLES INTO RENOWN", 4);
            }
        } else if (d.id == "abbess_staff") {
            if (std::find(prof.unlocks.begin(), prof.unlocks.end(), "abbess_staff") == prof.unlocks.end()) prof.unlocks.push_back("abbess_staff");
            if (paladin() || druid()) {  // store the Priest weapon for a future run
                if (hasProfile) store.save(prof);
                setMsg("THE STAFF OF THE ABBESS IS A PRIEST'S WEAPON. IT WILL KEEP", 4);
                return;
            }
            if (std::find(prof.runWeapons.begin(), prof.runWeapons.end(), "abbess_staff") == prof.runWeapons.end()) prof.runWeapons.push_back("abbess_staff");
            if (hasProfile) store.save(prof);
            buildWeapons();
            curWeapon = (int)(std::find(weapons.begin(), weapons.end(), 1) - weapons.begin());
            setMsg("YOU TAKE UP THE STAFF OF THE ABBESS", 4);
        }
    }

    // -------------------------------------------------------------- prayers
    void castPrayer(int slot) {
        if (slot < 0 || slot >= (int)slots.size()) return;
        int id = slots[slot];
        const PrayerDef& pd = PRAYERS[id];
        if (prayerCd[id] > 0) return;
        if (pl.silenceT > 0 && id != PR_PURIFY) {
            setMsg("YOUR PRAYERS ARE SILENCED", 1.5f);
            audio.play(sFizzle, 0.6f);
            prayerCd[id] = 0.4f;
            return;
        }
        if (resFor(id) < pd.cost) {
            setMsg(spendsZeal(id) ? "NOT ENOUGH ZEAL" : "NOT ENOUGH FAITH", 1.5f);
            audio.play(sFizzle, 0.6f);
            prayerCd[id] = 0.4f;
            return;
        }
        switch (id) {
        case PR_MEND:
            if (pl.rotT > 0) { setMsg("ROT BLOCKS YOUR HEALING", 1.5f); audio.play(sFizzle, 0.6f); prayerCd[id] = 0.4f; return; }
            if (pl.hp >= pl.maxHp) { setMsg("YOU ARE ALREADY AT FULL HEALTH", 1.5f); prayerCd[id] = 0.4f; return; }
            pl.hp = std::min(pl.maxHp, pl.hp + HEAL_AMOUNT);
            pl.healFlash = 1;
            audio.play(sHeal, 0.8f);
            addFlash(playerEye(), V3(0.4f, 1.0f, 0.5f), 7, 0.8f);
            healSwirl(V3(0.4f, 1.0f, 0.5f), 50);
            break;
        case PR_RENEWAL:
            if (pl.rotT > 0) { setMsg("ROT BLOCKS YOUR HEALING", 1.5f); audio.play(sFizzle, 0.6f); prayerCd[id] = 0.4f; return; }
            pl.renewT = 8;
            pl.renewRate = 5;
            audio.play(sHeal, 0.5f);
            healSwirl(V3(0.6f, 1.0f, 0.75f), 25);
            break;
        case PR_SMITE: smite(); break;
        case PR_RADIANCE: radiance(); break;
        case PR_AEGIS:
            pl.aegisT = 6;
            audio.play(sAegis, 0.8f);
            addFlash(playerEye(), HOLY, 6, 0.6f);
            healSwirl(HOLY, 30);
            break;
        case PR_PURIFY: {
            if (pl.burnT <= 0 && pl.poisonT <= 0 && pl.silenceT <= 0 && pl.frailtyT <= 0 && pl.rotT <= 0) {
                setMsg("NOTHING TO PURIFY", 1.5f);
                audio.play(sFizzle, 0.6f);
                prayerCd[id] = 0.4f;
                return;
            }
            pl.burnT = pl.burnDps = pl.poisonT = pl.poisonDps = 0;
            pl.silenceT = pl.frailtyT = pl.rotT = 0;
            healSwirl(V3(1.0f, 0.95f, 0.8f), 40);
            audio.play(sAegis, 0.8f);
            addFlash(playerEye(), V3(1.0f, 0.95f, 0.8f), 7, 0.6f);
            break;
        }
        case PR_SHIELD_BASH: shieldBash(); break;
        case PR_LAY_ON_HANDS:
            if (pl.rotT > 0) { setMsg("ROT BLOCKS YOUR HEALING", 1.5f); audio.play(sFizzle, 0.6f); prayerCd[id] = 0.4f; return; }
            if (pl.hp >= pl.maxHp) { setMsg("YOU ARE ALREADY AT FULL HEALTH", 1.5f); prayerCd[id] = 0.4f; return; }
            pl.hp = std::min(pl.maxHp, pl.hp + 40);
            pl.healFlash = 1;
            audio.play(sHeal, 0.9f);
            addFlash(playerEye(), ZEAL_GOLD, 7, 0.8f);
            healSwirl(ZEAL_GOLD, 50);
            break;
        case PR_CHARGE: startCharge(); break;
        case PR_CONSECRATE: consecrate(); break;
        case PR_AVENGERS_SHIELD: avengersShield(); break;
        case PR_ROOTS: case PR_REGROWTH: case PR_BARKSKIN:
        case PR_SWARM: case PR_MOONFIRE: case PR_CALL_LIGHTNING:
            if (!castRite(id)) return;
            break;
        default: return;
        }
        spendFor(id, pd.cost);
        prayerCd[id] = pd.cooldown;
        pl.castAnim = 1;
    }
    void healSwirl(V3 col, int n) {
        for (int i = 0; i < n; i++) {
            float a = frand() * 6.2831853f, r = 0.5f + frand() * 0.4f;
            Particle q;
            q.p = pl.pos + V3(std::cos(a) * r, frand() * 0.6f, std::sin(a) * r);
            q.v = V3(-std::sin(a) * 1.2f, 1.0f + frand() * 1.5f, std::cos(a) * 1.2f);
            q.maxLife = q.life = 0.8f + frand() * 0.6f;
            q.size = 0.08f + frand() * 0.08f;
            q.col = col;
            q.lit = false;
            q.grav = false;
            parts.push_back(q);
        }
    }
    // every living enemy, with the point we aim at when we pick it
    Foe foeOf(int kind, int idx) const {
        switch (kind) {
        case 0: return {gargs[idx].pos + V3(0, 0.3f, 0), 0, idx};
        case 1: return {boss.pos + V3(0, 1.0f, 0), 1, 0};
        case 2: return {abbess.pos + V3(0, 1.0f, 0), 2, 0};
        default: return {undead[idx].pos + V3(0, 0.9f, 0), 3, idx};
        }
    }
    void foesAlive(std::vector<Foe>& out) const {
        for (int i = 0; i < (int)gargs.size(); i++)
            if (gargs[i].st != G_DYING && gargs[i].st != G_DEAD) out.push_back(foeOf(0, i));
        if (boss.alive()) out.push_back(foeOf(1, 0));
        if (abbess.alive() && abbess.st != A_MORPH) out.push_back(foeOf(2, 0));
        for (int i = 0; i < (int)undead.size(); i++)
            if (undead[i].alive()) out.push_back(foeOf(3, i));
    }
    static bool sameFoe(const Foe& a, const Foe& b) { return a.kind == b.kind && a.idx == b.idx; }
    // the enemy (if any) that point p touches, with the reach the scepter's hit test uses
    bool foeAt(V3 p, float extra, Foe& out) const {
        for (int i = 0; i < (int)gargs.size(); i++) {
            const Gargoyle& g = gargs[i];
            if (g.st != G_DYING && g.st != G_DEAD && len(g.pos - p) < 0.62f + extra) { out = foeOf(0, i); return true; }
        }
        if (boss.alive() && len(V3(p.x - boss.pos.x, 0, p.z - boss.pos.z)) < 0.6f + extra && p.y > boss.pos.y && p.y < boss.pos.y + BOSS_H) {
            out = foeOf(1, 0);
            return true;
        }
        if (abbess.alive() && abbess.st != A_MORPH && len(V3(p.x - abbess.pos.x, 0, p.z - abbess.pos.z)) < 0.5f + extra && p.y > abbess.pos.y && p.y < abbess.pos.y + 2.1f) {
            out = foeOf(2, 0);
            return true;
        }
        for (int i = 0; i < (int)undead.size(); i++) {
            const Undead& u = undead[i];
            if (u.alive() && len(V3(p.x - u.pos.x, 0, p.z - u.pos.z)) < 0.45f + extra && p.y > u.pos.y && p.y < u.pos.y + 1.85f) { out = foeOf(3, i); return true; }
        }
        return false;
    }
    void hurtFoe(const Foe& f, float dmg, V3 dir) {
        pl.zealIdle = 0;  // dealing damage keeps Zeal from fading
        if (pl.form == FORM_WOLF) growThrive(0.2f);
        hitmarkT = 0.12f;
        switch (f.kind) {
        case 0: hurtGarg(gargs[f.idx], dmg, dir); break;
        case 1:
            hurtBoss(dmg);
            if (boss.alive()) boss.vel += V3(dir.x, 0, dir.z) * 0.7f;  // knockback weight, no per-hit shake (spammy at Scepter/Thornwood rates)
            break;
        case 2:
            hurtAbbess(dmg);
            if (abbess.alive() && abbess.st != A_MORPH) abbess.vel += V3(dir.x, 0, dir.z) * 0.5f;
            break;
        default: hurtUndead(undead[f.idx], dmg, dir); break;
        }
    }
    // damage every kind of enemy through one entry point
    bool hitEnemyAt(V3 p, float dmg, V3 dir, float extra = 0) {
        Foe f;
        if (!foeAt(p, extra, f)) return false;
        hurtFoe(f, dmg, dir);
        return true;
    }
    void smite() {
        V3 e = playerEye(), p = e;
        for (float d = 0; d < 30; d += 0.1f) {
            p = e + camFwd * d;
            if (pointBlocked(p)) break;
            if (hitEnemyAt(p, 6, camFwd, 0.1f)) break;
        }
        float f = floorAt(p.x, p.z);
        for (int i = 0; i < 30; i++) {
            Particle q;
            q.p = V3(p.x + frands() * 0.25f, f + frand() * 4.0f, p.z + frands() * 0.25f);
            q.v = V3(frands() * 0.3f, -2.0f - frand() * 2, frands() * 0.3f);
            q.maxLife = q.life = 0.5f + frand() * 0.4f;
            q.size = 0.25f + frand() * 0.2f;
            q.col = HOLY;
            q.lit = false;
            q.grav = false;
            parts.push_back(q);
        }
        burst(p, V3(1, 0.95f, 0.8f), 20, 4, 0.15f, 0.5f);
        addFlash(V3(p.x, f + 1.5f, p.z), HOLY, 9, 0.5f);
        audio.play(sSmite, 0.9f);
    }
    void radiance() {
        V3 c = pl.pos + V3(0, 1, 0);
        const float R = 5.5f;
        auto push = [&](V3 at) { V3 d = at - pl.pos; d.y = 0; return norm(d); };
        for (auto& g : gargs)
            if (g.st != G_DYING && g.st != G_DEAD && len(g.pos - c) < R) { V3 d = push(g.pos); hurtGarg(g, 2, d); g.vel += d * 7; }
        if (boss.alive() && len(boss.pos - pl.pos) < R) { hurtBoss(2); boss.vel += push(boss.pos) * 6; }
        if (abbess.alive() && abbess.st != A_MORPH && len(abbess.pos - pl.pos) < R) { hurtAbbess(2); abbess.vel += push(abbess.pos) * 6; }
        for (auto& u : undead)
            if (u.alive() && len(u.pos - pl.pos) < R) { V3 d = push(u.pos); hurtUndead(u, 2, d); u.vel += d * 8; }
        for (int i = 0; i < 70; i++) {
            float a = i / 70.0f * 6.2831853f;
            Particle q;
            q.p = c;
            q.v = V3(std::cos(a), frands() * 0.1f, std::sin(a)) * (9 + frand() * 2);
            q.maxLife = q.life = 0.55f;
            q.size = 0.3f;
            q.col = HOLY;
            q.lit = false;
            q.grav = false;
            parts.push_back(q);
        }
        addFlash(c, HOLY, 10, 0.5f);
        audio.play(sRadiance, 0.9f);
    }
    // -------------------------------------------------------------- paladin: zeal, melee, block, oaths
    bool druid() const { return prof.runClass == "druid"; }

    float solsticeEnd() const {
        return pl.form == FORM_BEAR && hasRunItem("deep_roots") ? 28 : 22;
    }
    const char* thriveStage() const {
        if (pl.form == FORM_HUMAN) return "HUMAN";
        if (pl.thrive < 8) return "SPROUT";
        if (pl.thrive < 16) return "BLOOM";
        if (pl.thrive < solsticeEnd() || hasRunItem("evergreen")) return "SOLSTICE";
        return "WANE";
    }
    void growThrive(float amount) {
        if (pl.form == FORM_HUMAN) return;
        if (hasRunItem("thornwood_charm")) amount *= 1.2f;
        if (hasRunItem("quickening")) amount *= 1.35f;
        pl.thrive = std::min(60.0f, pl.thrive + amount);
    }
    float formPower() const {
        if (pl.thrive < 16) return 1 + pl.thrive / 64;
        if (hasRunItem("evergreen")) return 1.25f;
        float end = solsticeEnd();
        if (pl.thrive < end) return 1.4f;
        float falloff = pl.form == FORM_WOLF && hasRunItem("endless_summer") ? 0.0275f : 0.055f;
        return std::max(0.65f, 1.4f - (pl.thrive - end) * falloff);
    }
    void ward(float seconds, float reduction) {
        if (pl.barkT > 0 && pl.barkReduction > reduction) return;
        pl.barkT = std::max(pl.barkT, seconds);
        pl.barkReduction = reduction;
    }
    void druidBurst(V3 color) {
        addFlash(playerEye(), color, 7, 0.55f);
        healSwirl(color, 32);
        audio.play(sAegis, 0.65f);
    }
    void shiftForm(DruidForm form) {
        if (!druid() || mode != M_PLAY || form == pl.form || pl.shiftCd > 0) return;
        bool turning = pl.form != FORM_HUMAN && pl.thrive >= 16;
        if (turning) {
            float burstPower = hasRunItem("turning_storm") ? 2.0f : 1.0f;
            switch (pl.form) {
            case FORM_HART:
                if (pl.rotT <= 0) {
                    pl.hp = std::min(pl.maxHp, pl.hp + 24 * burstPower);
                    pl.healFlash = 1;
                }
                break;
            case FORM_WOLF: pl.wolfSurge = 4 * burstPower; break;
            case FORM_RAVEN: {
                V3 center = pl.pos + V3(0, 1, 0);
                std::vector<Foe> alive;
                foesAlive(alive);
                for (const Foe& foe : alive) {
                    V3 away = foe.at - center;
                    if (len(away) > 5 || !los(center, foe.at)) continue;
                    hurtFoe(foe, 2.5f * burstPower, norm(away));
                    knockFoe(foe, norm(away), 7);
                    stunFoe(foe, 1.4f);
                }
                break;
            }
            case FORM_BEAR: ward(5 * burstPower, 0.6f); break;
            case FORM_HUMAN: break;
            }
        }
        pl.form = form;
        pl.thrive = 0;
        pl.shiftCd = 1.5f;
        druidBurst(THORN_GREEN);
        setMsg((turning ? std::string("TURNING: ") : std::string("FORM: ")) + FORM_NAMES[form], 1.8f);
    }
    bool castRite(int id) {
        DruidForm home = FORM_HUMAN;
        switch (id) {
        case PR_REGROWTH: home = FORM_HART; break;
        case PR_BARKSKIN: home = FORM_BEAR; break;
        case PR_SWARM: home = FORM_WOLF; break;
        case PR_MOONFIRE:
        case PR_CALL_LIGHTNING: home = FORM_RAVEN; break;
        }
        float power = pl.form == home ? formPower() : 0.6f;
        if (id == PR_REGROWTH) {
            if (pl.rotT > 0 || pl.hp >= pl.maxHp) {
                setMsg(pl.rotT > 0 ? "ROT BLOCKS YOUR HEALING" : "YOU ARE ALREADY AT FULL HEALTH", 1.5f);
                return false;
            }
            pl.renewT = 5;
            pl.renewRate = 6 * (pl.form == FORM_HUMAN ? 1.0f : power);
        } else if (id == PR_BARKSKIN) {
            ward(6, std::min(0.65f, 0.45f * power));
        } else if (id == PR_SWARM) {
            V3 center = playerEye();
            std::vector<Foe> alive;
            foesAlive(alive);
            for (const Foe& foe : alive) {
                if (len(foe.at - center) > 5 || !los(center, foe.at)) continue;
                hurtFoe(foe, 3.6f * power, norm(foe.at - center));
                addArc(center, foe.at, THORN_GREEN);
            }
        } else {
            Foe first;
            V3 end;
            if (!aimFoe(24, first, end)) {
                setMsg("AIM AT A FOE", 1.2f);
                return false;
            }
            std::vector<Foe> struck{first};
            float damage = id == PR_ROOTS ? 2.0f : 2.5f;
            if (id == PR_MOONFIRE) moonfires.push_back({first, 1, 1.2f * power, 3});
            if (id == PR_CALL_LIGHTNING) {
                const Cell* cell = cellAt(first.at.x, first.at.z);
                damage = cell && cell->sky ? 7.0f : 4.0f;
                chainFoes(struck, 3);
            }
            V3 from = playerEye();
            for (const Foe& foe : struck) {
                hurtFoe(foe, damage * power, norm(foe.at - from));
                if (id == PR_ROOTS) stunFoe(foe, 2.5f * power);
                addArc(from, foe.at, id == PR_CALL_LIGHTNING ? ZAP : THORN_GREEN);
                from = foe.at;
            }
        }
        if (pl.form == FORM_HART) growThrive(1.2f);
        druidBurst(THORN_GREEN);
        return true;
    }

    void updateMoonfire(float dt) {
        if (moonfires.empty()) return;
        std::vector<Foe> alive;
        foesAlive(alive);
        for (auto& fire : moonfires) {
            fire.tick -= dt;
            if (fire.tick > 0) continue;
            auto target = std::find_if(alive.begin(), alive.end(), [&](const Foe& foe) { return sameFoe(foe, fire.target); });
            if (target == alive.end()) {
                fire.remaining = 0;
                continue;
            }
            hurtFoe(*target, fire.damage, V3());
            burst(target->at, V3(0.62f, 0.78f, 1.0f), 7, 2, 0.1f, 0.3f);
            fire.tick += 1;
            fire.remaining--;
        }
        moonfires.erase(std::remove_if(moonfires.begin(), moonfires.end(),
                                      [](const Moonfire& fire) { return fire.remaining <= 0; }),
                        moonfires.end());
    }

    bool paladin() const { return prof.runClass == "paladin"; }
    bool hasRunItem(const char* id) const { return std::find(prof.runItems.begin(), prof.runItems.end(), id) != prof.runItems.end(); }
    bool classOpen(int i) const {  // playable, and its calling relic (if any) is in the profile
        if (!CLASSES[i].playable) return false;
        return !CLASSES[i].unlock || std::find(prof.unlocks.begin(), prof.unlocks.end(), CLASSES[i].unlock) != prof.unlocks.end();
    }
    // Zeal is earned by hitting and blocking; the Zealot's Sigil speeds it up
    void addZeal(float amt) {
        if (!paladin()) return;
        pl.zeal = std::min(ZEAL_MAX, pl.zeal + amt * (hasRunItem("zealot_sigil") ? 1.5f : 1.0f));
    }
    // Abilities spend Zeal (Paladin abilities, and shared ones cast by the Paladin) or Faith
    bool spendsZeal(int id) const { return PRAYERS[id].res == RES_ZEAL || (PRAYERS[id].res == RES_CLASS && paladin()); }
    float resFor(int id) const { return spendsZeal(id) ? pl.zeal : pl.mana; }
    float resMaxFor(int id) const { return spendsZeal(id) ? ZEAL_MAX : pl.maxMana; }
    void spendFor(int id, float c) { if (spendsZeal(id)) pl.zeal -= c; else pl.mana -= c; }
    float barRes() const { return paladin() ? pl.zeal : pl.mana; }
    float barMax() const { return paladin() ? ZEAL_MAX : pl.maxMana; }
    // the horizontal direction we face (what the block, the swing and the shield bash use)
    V3 facing() const { return V3(std::sin(pl.yaw), 0, -std::cos(pl.yaw)); }
    // within 75 degrees of where we face, and not on top of us
    bool inFront(V3 from) const {
        V3 d = from - pl.pos;
        d.y = 0;
        if (len(d) < 0.01f) return false;
        return dot(facing(), norm(d)) >= std::cos(75.0f * 0.0174533f);
    }
    bool inConsecrate(V3 p) const {
        if (pl.consecT <= 0) return false;
        V3 d(p.x - pl.consecC.x, 0, p.z - pl.consecC.z);
        return len(d) < CONSECRATE_R;
    }
    // stun: gargoyles and undead go into their hurt state for s seconds; the Imp and the Abbess have their attacks pushed back
    void stunFoe(const Foe& f, float s) {
        switch (f.kind) {
        case 0: {
            Gargoyle& g = gargs[f.idx];
            if (g.st != G_DYING && g.st != G_DEAD) { g.st = G_HURT; g.t = s; }
        } break;
        case 1: if (boss.alive()) boss.atkCd = std::max(boss.atkCd, 0.0f) + s; break;
        case 2: if (abbess.alive() && abbess.st != A_MORPH) abbess.atkCd = std::max(abbess.atkCd, 0.0f) + s; break;
        default: {
            Undead& u = undead[f.idx];
            if (u.alive() && u.st != U_DORMANT && u.st != U_RISE) { u.st = U_HURT; u.t = s; }
        } break;
        }
        burst(f.at, V3(1.0f, 0.9f, 0.5f), 10, 2.0f, 0.1f, 0.4f);
    }
    void knockFoe(const Foe& f, V3 dir, float s) {
        V3 d = V3(dir.x, 0, dir.z) * s;
        switch (f.kind) {
        case 0: gargs[f.idx].vel += d; break;
        case 1: boss.vel += d; break;
        case 2: abbess.vel += d; break;
        default: undead[f.idx].vel += d; break;
        }
    }
    // Shield Bash: everything in a 90 degree cone 2.5 m in front takes the blow, is knocked back and stunned
    void shieldBash() {
        V3 e = playerEye(), fwd = facing();
        std::vector<Foe> alive;
        foesAlive(alive);
        int hits = 0;
        for (const Foe& f : alive) {
            V3 d(f.at.x - pl.pos.x, 0, f.at.z - pl.pos.z);
            float dist = len(d);
            if (dist < 1e-3f || dist > 2.5f || dot(fwd, d / dist) < std::cos(45.0f * 0.0174533f)) continue;
            if (!los(e, f.at)) continue;
            V3 dir = d / dist;
            hurtFoe(f, 1.5f, dir);
            knockFoe(f, dir, 4.0f);
            stunFoe(f, 1.5f);
            hits++;
        }
        V3 c = pl.pos + fwd * 1.5f + V3(0, 1.0f, 0);
        burst(c, V3(1.0f, 0.9f, 0.6f), 16, 3.0f, 0.12f, 0.35f);
        addFlash(c, ZEAL_GOLD, 5, 0.25f);
        playAt(sSwing, c, hits ? 1.0f : 0.6f);
        pl.kick = 1;
    }
    // Charge: carried forward at CHARGE_SPEED for CHARGE_TIME; the first foe touched takes 2.5 and is stunned
    void startCharge() {
        pl.chargeDir = facing();
        pl.chargeT = CHARGE_TIME;
        addFlash(playerEye(), ZEAL_GOLD, 5, 0.3f);
        audio.play(sSwing, 0.7f, 0.0f);
    }
    void updateCharge(float dt) {
        if (pl.chargeT <= 0) return;
        pl.chargeT -= dt;
        std::vector<Foe> alive;
        foesAlive(alive);
        for (const Foe& f : alive) {
            V3 d(f.at.x - pl.pos.x, 0, f.at.z - pl.pos.z);
            if (len(d) > 1.0f) continue;
            hurtFoe(f, 2.5f, pl.chargeDir);
            stunFoe(f, 1.0f);
            pl.chargeT = 0;
            break;
        }
    }
    // Consecrate: a holy circle at our feet for six seconds; foes inside take 1.5 a second
    void consecrate() {
        pl.consecT = 6.0f;
        pl.consecTick = 0.5f;
        pl.consecC = pl.pos;
        addFlash(pl.consecC + V3(0, 0.2f, 0), ZEAL_GOLD, 8, 0.8f);
        healSwirl(ZEAL_GOLD, 30);
        audio.play(sAegis, 0.6f);
    }
    void updateConsecrate(float dt) {
        if (pl.consecT <= 0) return;
        pl.consecT -= dt;
        pl.consecTick -= dt;
        if (pl.consecTick > 0) return;
        pl.consecTick += 0.5f;
        std::vector<Foe> alive;
        foesAlive(alive);
        for (const Foe& f : alive) {
            V3 d(f.at.x - pl.consecC.x, 0, f.at.z - pl.consecC.z);
            float dist = len(d);
            if (dist < CONSECRATE_R) hurtFoe(f, 0.75f, dist > 1e-3f ? d / dist : V3());
        }
    }
    // Avenger's Shield: a thrown shield to the aimed foe, leaping on to two more (2 damage each)
    void avengersShield() {
        V3 e = playerEye();
        V3 tip = e + camFwd * 0.45f + camRight * 0.2f - camUp * 0.1f;
        if (pointBlocked(tip)) tip = e;
        Foe first{};
        V3 end;
        bool hit = aimFoe(25.0f, first, end);
        std::vector<Foe> struck;
        if (hit) { struck.push_back(first); chainFoes(struck, 3); }
        std::vector<V3> pts{tip};
        if (hit) {
            for (const Foe& f : struck) pts.push_back(f.at);
        } else {
            pts.push_back(end);
        }
        for (const Foe& f : struck) {
            hurtFoe(f, 2.0f, camFwd);
            addFlash(f.at, ZEAL_GOLD, 6, 0.3f);
            burst(f.at, ZEAL_GOLD, 8, 2.5f, 0.1f, 0.3f);
        }
        for (size_t i = 0; i + 1 < pts.size(); i++) addArc(pts[i], pts[i + 1], ZEAL_GOLD);
        addFlash(tip, ZEAL_GOLD, 4, 0.15f);
        playAt(sSwing, tip, 0.8f);
        pl.kick = 1;
    }
    // Melee. A swing starts on left click (not while blocking or already swinging) and costs stamina;
    // after the windup it strikes everything in the arc.
    bool startSwing() {
        const MeleeDef& m = LONGSWORD_DEF;
        if (pl.swingT >= 0 || pl.blocking || pl.stamina < m.staminaCost) return false;
        pl.stamina -= m.staminaCost;
        pl.staminaDelay = std::max(pl.staminaDelay, 0.25f);  // a brief pause in regen, so a steady swinger can keep up
        pl.swingT = 0;
        pl.swingDone = false;
        audio.play(sSwing, 0.6f, 0.15f);
        return true;
    }
    void updateSwing(float dt) {
        if (pl.swingT < 0) return;
        const MeleeDef& m = LONGSWORD_DEF;
        pl.swingT += dt;
        if (!pl.swingDone && pl.swingT >= m.windup) { pl.swingDone = true; meleeStrike(m); }
        if (pl.swingT >= m.windup + m.recovery) pl.swingT = -1;
    }
    void meleeStrike(const MeleeDef& m) {
        V3 fwd = facing();
        float cosArc = std::cos(m.arcDeg * 0.5f * 0.0174533f);
        struct Cand { float d; Foe f; V3 dir; };
        std::vector<Foe> alive;
        foesAlive(alive);
        std::vector<Cand> cands;
        for (const Foe& f : alive) {
            V3 d(f.at.x - pl.pos.x, 0, f.at.z - pl.pos.z);
            float dist = len(d);
            if (dist < 1e-3f || dist > m.reach) continue;
            V3 dir = d / dist;
            if (dot(fwd, dir) < cosArc) continue;
            if (!los(playerEye(), f.at)) continue;
            cands.push_back({dist, f, dir});
        }
        std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.d < b.d; });
        if ((int)cands.size() > m.maxTargets) cands.resize(m.maxTargets);
        for (const Cand& c : cands) {
            hurtFoe(c.f, m.damage, c.dir);
            knockFoe(c.f, c.dir, 2.0f);
            addZeal(6);
            burst(c.f.at, V3(1.0f, 0.85f, 0.5f), 10, 3.0f, 0.1f, 0.3f);
            addFlash(c.f.at, HOLY, 4, 0.2f);
            playAt(sFireHit, c.f.at, 0.8f);
        }
        if (!cands.empty()) pl.kick = 1;
    }
    // the longsword's swing angle (degrees): +25 at rest, sweeping to -70 through the windup and the strike, then easing back
    float swingAng() const {
        if (pl.swingT < 0) return 25.0f;
        const MeleeDef& m = LONGSWORD_DEF;
        auto smooth = [](float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); };
        float strike = m.windup + 0.12f;
        if (pl.swingT < strike) return lerpf(25.0f, -70.0f, smooth(pl.swingT / strike));
        return lerpf(-70.0f, 25.0f, smooth((pl.swingT - strike) / std::max(0.01f, m.windup + m.recovery - strike)));
    }

    void applyLoadout() {
        auto has = [&](const char* id) { return hasRunItem(id); };
        pl.maxHp = (paladin() ? PALADIN_MAXHP : 100.0f) + (has("ember_heart") ? 20 : 0);
        pl.maxMana = 100 + (has("pilgrim_flask") ? 25 : 0);
        pl.manaRegen = 5 * (has("vigil_censer") ? 1.6f : 1.0f);
        pl.hp = pl.maxHp;
        pl.mana = pl.maxMana;
        slots.clear();
        if (paladin()) {
            slots.push_back(PR_SHIELD_BASH);
            slots.push_back(PR_LAY_ON_HANDS);
        } else if (druid()) {
            slots.push_back(PR_ROOTS);
            slots.push_back(PR_REGROWTH);
        } else {
            slots.push_back(PR_MEND);
        }
        for (auto& id : prof.runPrayers) {
            int pi = prayerIndex(id);
            if (pi > 0 && slots.size() < 4) slots.push_back(pi);
        }
        selSlot = std::min(selSlot, (int)slots.size() - 1);
        buildWeapons();
    }

    // -------------------------------------------------------------- boss
    void spawnBoss() {
        V3 at(lvl.bossX, 0, lvl.bossZ);
        boss = Boss();
        for (int i = 0; i < 20; i++) spawnDust(at + V3(frands() * 1.5f, frand() * 0.6f, frands() * 1.0f));
        boss.pos = V3(at.x, floorAt(at.x, at.z), at.z);
        boss.st = B_RISE;
        boss.t = 1.6f;
        boss.shotCd = 1.0f;
        audio.play(sRoar, 1.0f);
        audio.play(sRumble, 0.6f);
        addFlash(boss.pos + V3(0, 1, 0), V3(1.0f, 0.4f, 0.1f), 10, 1.6f);
        setMsg("THE CRYPTS ARE CLEANSED... THE GREAT GRAVE TEARS OPEN!", 5);
    }

    void computeWalkFlow() {
        std::fill(walkFlow.begin(), walkFlow.end(), 1 << 29);
        int px = (int)std::floor(pl.pos.x), pz = (int)std::floor(pl.pos.z);
        if (!lvl.get(px, pz)) return;
        std::deque<int> q;
        walkFlow[pz * lvl.W + px] = 0;
        q.push_back(pz * lvl.W + px);
        const int dx[4] = {1, -1, 0, 0}, dz[4] = {0, 0, 1, -1};
        while (!q.empty()) {
            int i = q.front();
            q.pop_front();
            const Cell& b = lvl.cells[i];
            int x = i % lvl.W, z = i / lvl.W;
            for (int d = 0; d < 4; d++) {
                const Cell* a = lvl.get(x + dx[d], z + dz[d]);
                // the boss can walk from a to b: room to stand, and b is not too high a step up
                if (!a || a->solid || ceilAt(*a) - a->floor < BOSS_H + 0.05f || b.floor - a->floor > STEP_H) continue;
                int j = (z + dz[d]) * lvl.W + x + dx[d];
                if (walkFlow[j] > walkFlow[i] + 1) { walkFlow[j] = walkFlow[i] + 1; q.push_back(j); }
            }
        }
    }

    void moveBoss(float dt) {
        V3 before = boss.pos;
        float nx = boss.pos.x + boss.vel.x * dt;
        if (fits(nx, boss.pos.z, boss.pos.y, BOSS_H, BOSS_R)) boss.pos.x = nx; else boss.vel.x = 0;
        float nz = boss.pos.z + boss.vel.z * dt;
        if (fits(boss.pos.x, nz, boss.pos.y, BOSS_H, BOSS_R)) boss.pos.z = nz; else boss.vel.z = 0;
        float maxF, minC;
        span(boss.pos.x, boss.pos.z, BOSS_R, maxF, minC);
        boss.pos.y = maxF;
        float moved = len(V3(boss.pos.x - before.x, 0, boss.pos.z - before.z));
        boss.animDist += moved;
        boss.stepDist += moved;
        if (boss.stepDist > 1.2f) { boss.stepDist = 0; playAt(sStomp, boss.pos, 0.7f); }
    }

    void fireBossFireball() {
        V3 from = boss.pos + V3(0, 1.6f, 0);
        V3 to = pl.pos - boss.pos;
        float dist = len(V3(to.x, 0, to.z));
        V3 target = playerEye() - V3(0, 0.4f, 0) + V3(pl.vel.x, 0, pl.vel.z) * (dist / 16.0f * 0.5f);
        V3 dir = norm(target - from);
        from += dir * 0.6f;
        if (pointBlocked(from)) from = boss.pos + V3(0, 1.6f, 0);
        projs.push_back({from, dir * 16.0f, 4.0f, true, 1.3f, 15});
        playAt(sBigFire, boss.pos, 1.0f);
        addFlash(from, V3(1.0f, 0.5f, 0.1f), 7, 0.3f);
    }

    void hurtBoss(float dmg) {
        if (!boss.alive()) return;
        boss.hp -= dmg;
        boss.flash = 1;
        if (boss.hp <= 0) {
            boss.hp = 0;
            boss.st = B_DYING;
            boss.t = 1.8f;
            addHitstop(0.09f);
            addShake(0.12f, 0.4f);
            audio.play(sBossDie, 1.0f);
            setMsg("THE IMP CHAMPION BURNS AWAY...", 3);
        } else {
            playAt(sBossHurt, boss.pos, 0.7f);
        }
    }

    void updateBoss(float dt) {
        if (boss.st == B_NONE || boss.st == B_DEAD) return;
        boss.flash = approach(boss.flash, 0, 5 * dt);
        V3 e = playerEye();
        V3 to = pl.pos - boss.pos;
        to.y = 0;
        float dist = len(to);
        bool see = los(boss.pos + V3(0, 1.5f, 0), e);
        boss.atkCd -= dt;
        boss.shotCd -= dt;
        if (boss.restT > 0) boss.restT -= dt;
        auto slow = [&](float k) { boss.vel.x *= (1 - std::min(1.0f, dt * k)); boss.vel.z *= (1 - std::min(1.0f, dt * k)); };
        switch (boss.st) {
        case B_RISE:
            boss.t -= dt;
            if (frand() < 0.8f) burst(boss.pos + V3(frands() * 0.8f, 0.1f, frands() * 0.8f), V3(1.0f, 0.45f, 0.1f), 2, 3, 0.35f, 0.7f);
            if (boss.t <= 0) boss.st = B_CHASE;
            break;
        case B_CHASE: {
            if (see && boss.restT <= 0 && boss.shotCd <= 0 && dist > 3.5f && dist < 25) { boss.st = B_CAST; boss.t = 0.35f; break; }
            if (dist < 1.9f && boss.atkCd <= 0 && std::fabs(pl.pos.y - boss.pos.y) < 1.5f) {
                boss.st = B_ATTACK; boss.t = 0.5f; boss.struck = false; break;
            }
            V3 dir;
            int cx = (int)std::floor(boss.pos.x), cz = (int)std::floor(boss.pos.z);
            int here = lvl.get(cx, cz) ? walkFlow[cz * lvl.W + cx] : (1 << 29);
            if (here <= 1 || (see && dist < 3)) {
                dir = norm(to);
            } else if (here < (1 << 29)) {
                int best = here, bx = cx, bz = cz;
                for (int oz = -1; oz <= 1; oz++)
                    for (int ox = -1; ox <= 1; ox++) {
                        if (!ox && !oz) continue;
                        if (!lvl.get(cx + ox, cz + oz)) continue;
                        int f = walkFlow[(cz + oz) * lvl.W + cx + ox];
                        if (ox && oz && (walkFlow[cz * lvl.W + cx + ox] >= here || walkFlow[(cz + oz) * lvl.W + cx] >= here)) continue;
                        if (f < best) { best = f; bx = cx + ox; bz = cz + oz; }
                    }
                dir = norm(V3(bx + 0.5f - boss.pos.x, 0, bz + 0.5f - boss.pos.z));
            }
            float speed = dist < 1.3f ? 0 : BOSS_SPEED;
            V3 want = dir * speed, hv(boss.vel.x, 0, boss.vel.z), dv = want - hv;
            float dl = len(dv), st = 20 * dt;
            if (dl > st) dv = dv / dl * st;
            boss.vel.x += dv.x;
            boss.vel.z += dv.z;
            moveBoss(dt);
        } break;
        case B_ATTACK:
            slow(6);
            moveBoss(dt);
            boss.t -= dt;
            if (!boss.struck && boss.t <= 0.18f) {
                boss.struck = true;
                playAt(sSwing, boss.pos, 0.9f);
                if (dist < 2.5f && std::fabs(pl.pos.y - boss.pos.y) < 1.5f) damagePlayer(15, boss.pos);
            }
            if (boss.t <= 0) { boss.st = B_CHASE; boss.atkCd = 1.0f; }
            break;
        case B_CAST:
            slow(6);
            moveBoss(dt);
            boss.t -= dt;
            if (boss.t <= 0) {
                fireBossFireball();
                boss.shotCd = 0.55f;
                if (++boss.volley >= BOSS_VOLLEY) { boss.volley = 0; boss.restT = BOSS_REST; }
                boss.st = B_CHASE;
            }
            break;
        case B_DYING:
            boss.t -= dt;
            if (frand() < 0.9f) burst(boss.pos + V3(frands() * 0.6f, frand() * 2, frands() * 0.6f), V3(1.0f, 0.45f, 0.1f), 2, 2.5f, 0.35f, 0.8f);
            if (boss.t <= 0) {
                boss.st = B_DEAD;
                levelRenown += 40;
                burst(boss.pos + V3(0, 0.5f, 0), V3(1.0f, 0.5f, 0.15f), 60, 6, 0.35f, 1.0f);
                addFlash(boss.pos + V3(0, 1, 0), V3(1.0f, 0.5f, 0.15f), 10, 1.0f);
                playAt(sCrumble, boss.pos, 1.0f);
                if (frand() < IMP_DROP_CHANCE) drops.push_back({boss.pos + V3(0, 0.9f, 0), std::string("dawnstone"), frand() * 6.2832f});
                openPortal();
            }
            break;
        default: break;
        }
    }

    // -------------------------------------------------------------- Our Lady Abbess
    void abbessGoo(V3 p, int n, float speed) {
        for (int i = 0; i < n; i++) {
            Particle q;
            q.p = p + V3(frands() * 0.4f, frand() * 0.4f, frands() * 0.4f);
            q.v = V3(frands() * speed, frand() * speed * 0.8f + 0.5f, frands() * speed);
            q.maxLife = q.life = 1.2f + frand() * 1.2f;
            q.size = 0.08f + frand() * 0.12f;
            q.col = V3(0.06f + frand() * 0.05f, 0.14f + frand() * 0.1f, 0.04f);  // dark green-black
            q.lit = true;
            q.grav = true;
            parts.push_back(q);
            if (frand() < 0.5f) {  // a green glow that hangs over the goo
                Particle g = q;
                g.lit = false;
                g.grav = false;
                g.size = 0.2f + frand() * 0.2f;
                g.col = V3(0.3f, 0.9f, 0.2f);
                g.maxLife = g.life = 0.4f + frand() * 0.3f;
                parts.push_back(g);
            }
        }
    }
    void spawnAbbess() {
        abbess = Abbess();
        abbess.pos = V3(20.0f, floorAt(20.0f, 8.5f), 8.5f);
        abbess.st = A_APPEAR;
        abbess.t = 2.0f;
        abbess.curseCd = 3.0f;
        for (int i = 0; i < 20; i++) spawnDust(abbess.pos + V3(frands() * 1.5f, frand() * 0.6f, frands() * 1.0f));
        playAt(sUndeadRise, abbess.pos, 1.0f);
        addFlash(abbess.pos + V3(0, 1, 0), V3(0.7f, 0.35f, 1.0f), 10, 1.6f);
        setMsg("OUR LADY ABBESS WELCOMES YOU, CHILD...", 5);
    }
    void hurtAbbess(float dmg) {
        if (!abbess.alive() || abbess.st == A_MORPH) return;
        abbess.hp -= dmg;
        abbess.flash = 1;
        playAt(sBossHurt, abbess.pos, 0.7f);
        if (abbess.hp > 0) return;
        abbess.hp = 0;
        if (abbess.phase == 1) { startAbbessMorph(); return; }
        abbess.st = A_DYING;
        abbess.t = 2.0f;
        abbess.vel = V3();
        addHitstop(0.09f);
        addShake(0.12f, 0.45f);
        audio.play(sBossDie, 1.0f);
        setMsg("THE ABCESS SHUDDERS AND SINKS INTO THE FLOOR...", 3);
    }
    void startAbbessMorph() {
        addHitstop(0.10f);
        addShake(0.12f, 0.45f);
        abbess.st = A_MORPH;
        abbess.t = 2.4f;
        abbess.hp = 0;
        abbess.vel = V3();
        abbess.struck = false;
        abbess.flash = 1;
        playAt(sDieG, abbess.pos, 1.0f);
        playAt(sWake, abbess.pos, 1.0f);
        addFlash(abbess.pos + V3(0, 1, 0), V3(0.4f, 0.9f, 0.2f), 10, 1.5f);
        abbessGoo(abbess.pos + V3(0, 1.0f, 0), 50, 3.0f);
        setMsg("OUR LADY ABBESS IS NOT WHAT SHE SEEMED... THE ABCESS RISES!", 5);
    }
    void abbessCurse() {
        V3 from = abbess.pos + V3(0, 1.7f, 0);
        V3 dir = norm(playerEye() - from);
        Proj q = {from + dir * 0.4f, dir * 8.0f, 4.0f, true, 0.9f, 5, 2};
        q.curse = std::min(2, (int)(frand() * 3));
        projs.push_back(q);
        playAt(sDarkBolt, abbess.pos, 0.9f);
        addFlash(from, V3(0.65f, 0.3f, 1.0f), 7, 0.3f);
    }
    void abbessFireVolley() {
        V3 from = abbess.pos + V3(0, 1.6f, 0);
        V3 aim = norm(playerEye() - from);
        for (int i = -1; i <= 1; i++) {
            float a = i * 10.0f * 3.14159265f / 180.0f, c = std::cos(a), s = std::sin(a);
            V3 d(aim.x * c - aim.z * s, aim.y, aim.x * s + aim.z * c);
            Proj q = {from + d * 0.6f, d * 13.0f, 4.0f, true, 0.9f, 12, 1};
            q.burn = 6;
            projs.push_back(q);
        }
        playAt(sBigFire, abbess.pos, 1.0f);
        addFlash(from, V3(1.0f, 0.5f, 0.1f), 7, 0.3f);
    }
    void abbessBreathStream() {
        V3 mouth = abbess.pos + V3(0, 1.55f, 0) + abbess.facing * 0.5f;
        for (int i = 0; i < 3; i++) {
            Particle q;
            q.p = mouth + V3(frands(), frands(), frands()) * 0.1f;
            q.v = abbess.facing * 6.0f + V3(frands(), frands(), frands()) * 0.5f;
            q.maxLife = q.life = 0.35f + frand() * 0.2f;
            q.size = 0.25f;
            q.col = V3(0.35f, 0.95f, 0.2f);
            q.lit = false;
            q.grav = false;
            parts.push_back(q);
        }
    }
    void updateAbbess(float dt) {
        if (abbess.st == A_NONE || abbess.st == A_DEAD) return;
        abbess.flash = approach(abbess.flash, 0, 5 * dt);
        abbess.atkCd -= dt;
        abbess.curseCd -= dt;
        abbess.fireCd -= dt;
        abbess.breathCd -= dt;
        V3 e = playerEye();
        V3 head = abbess.pos + V3(0, 1.6f, 0);
        V3 to = pl.pos - abbess.pos;
        to.y = 0;
        float dist = len(to);
        bool see = los(head, e);
        auto slow = [&](float k) { abbess.vel.x *= (1 - std::min(1.0f, dt * k)); abbess.vel.z *= (1 - std::min(1.0f, dt * k)); };
        switch (abbess.st) {
        case A_APPEAR:
            abbess.t -= dt;
            if (frand() < 0.8f) burst(abbess.pos + V3(frands() * 0.8f, 0.1f, frands() * 0.8f), V3(0.65f, 0.3f, 1.0f), 2, 3, 0.35f, 0.7f);
            if (abbess.t <= 0) abbess.st = A_WALK;
            break;
        case A_WALK: {
            if (abbess.phase == 1) {
                if (dist < 2.0f && abbess.atkCd <= 0) { abbess.st = A_STAFF; abbess.t = 0.6f; abbess.struck = false; break; }
                if (see && dist >= 3 && dist <= 20 && abbess.curseCd <= 0) { abbess.st = A_CURSE; abbess.t = 0.7f; break; }
            } else {
                if (dist < 1.8f && abbess.atkCd <= 0) { abbess.st = A_CLAW; abbess.t = 0.5f; abbess.struck = false; break; }
                if (dist < 5 && abbess.breathCd <= 0) { abbess.st = A_BREATH; abbess.t = 1.4f; abbess.facing = norm(to); break; }
                if (see && dist >= 3 && dist <= 18 && abbess.fireCd <= 0) { abbess.st = A_FIRE; abbess.t = 0.6f; break; }
            }
            V3 dir = walkDir(abbess.pos, to, see, dist);
            float speed = abbess.phase == 1 ? 2.6f : 3.2f;
            float sp = dist < 1.1f ? 0 : speed;
            V3 want = dir * sp, hv(abbess.vel.x, 0, abbess.vel.z), dv = want - hv;
            float dl = len(dv), lim = 12 * dt;
            if (dl > lim) dv = dv / dl * lim;
            abbess.vel.x += dv.x;
            abbess.vel.z += dv.z;
            abbess.animDist += moveWalker(abbess.pos, abbess.vel, 0.45f, 2.0f, dt);
        } break;
        case A_STAFF:
            slow(8);
            moveWalker(abbess.pos, abbess.vel, 0.45f, 2.0f, dt);
            abbess.t -= dt;
            if (!abbess.struck && abbess.t <= 0.2f) {
                abbess.struck = true;
                playAt(sSwing, abbess.pos, 0.9f);
                if (dist <= 2.6f) damagePlayer(12, abbess.pos);
            }
            if (abbess.t <= 0) { abbess.st = A_WALK; abbess.atkCd = 1.3f; }
            break;
        case A_CLAW:
            slow(8);
            moveWalker(abbess.pos, abbess.vel, 0.45f, 2.0f, dt);
            abbess.t -= dt;
            if (!abbess.struck && abbess.t <= 0.2f) {
                abbess.struck = true;
                if (dist < 2.2f) { damagePlayer(24, abbess.pos); playAt(sClaw, abbess.pos, 0.8f); }
            }
            if (abbess.t <= 0) { abbess.st = A_WALK; abbess.atkCd = 1.0f; }
            break;
        case A_CURSE:
            slow(8);
            moveWalker(abbess.pos, abbess.vel, 0.45f, 2.0f, dt);
            abbess.t -= dt;
            if (abbess.t <= 0) { abbessCurse(); abbess.curseCd = 5.5f + frand() * 2; abbess.st = A_WALK; }
            break;
        case A_FIRE:
            slow(8);
            moveWalker(abbess.pos, abbess.vel, 0.45f, 2.0f, dt);
            abbess.t -= dt;
            if (abbess.t <= 0) { abbessFireVolley(); abbess.fireCd = 3.0f; abbess.st = A_WALK; }
            break;
        case A_BREATH:
            slow(8);
            moveWalker(abbess.pos, abbess.vel, 0.45f, 2.0f, dt);
            abbess.t -= dt;
            abbessBreathStream();
            if (dist < 5.5f && dist > 0.01f && dot(norm(to), abbess.facing) > 0.8192f) {  // within 35 degrees
                applyPoison(25, 5);
                damagePlayer(10 * dt, abbess.pos, true);
            }
            if (abbess.t <= 0) { abbess.st = A_WALK; abbess.breathCd = 4.5f; }
            break;
        case A_MORPH: {
            slow(8);
            abbess.t -= dt;
            float ms = 2.4f - abbess.t;  // time into the morph
            if (frand() < (ms > 1.2f ? 0.6f : 0.3f)) abbessGoo(abbess.pos + V3(0, 0.3f, 0), 1, 1.5f);
            if (abbess.t <= 0) {
                abbess.phase = 2;
                abbess.hp = abbess.maxHp = 72;
                abbess.st = A_WALK;
                abbess.atkCd = 1.0f;
                abbess.fireCd = 1.5f;
                abbess.breathCd = 2.5f;
                addFlash(abbess.pos + V3(0, 1.2f, 0), V3(0.4f, 0.9f, 0.2f), 9, 1.0f);
            }
        } break;
        case A_DYING:
            abbess.t -= dt;
            if (frand() < 0.9f) abbessGoo(abbess.pos + V3(frands() * 0.6f, frand() * 1.5f, frands() * 0.6f), 2, 2.5f);
            if (abbess.t <= 0) {
                abbess.st = A_DEAD;
                levelRenown += 60;
                burst(abbess.pos + V3(0, 0.5f, 0), V3(0.4f, 0.9f, 0.2f), 60, 6, 0.35f, 1.0f);
                addFlash(abbess.pos + V3(0, 1, 0), V3(0.4f, 0.9f, 0.2f), 10, 1.0f);
                playAt(sCrumble, abbess.pos, 1.0f);
                bool staffNew = std::find(prof.unlocks.begin(), prof.unlocks.end(), "abbess_staff") == prof.unlocks.end();
                if (staffNew) {
                    if (frand() < ABBESS_DROP_CHANCE) drops.push_back({abbess.pos + V3(0, 0.9f, 0), std::string("abbess_staff"), frand() * 6.2832f});
                } else if (frand() < ABBESS_DROP_CHANCE) {
                    drops.push_back({abbess.pos + V3(0, 0.9f, 0), std::string("dawnstone"), frand() * 6.2832f});
                }
                openPortal();
            }
            break;
        default: break;
        }
    }

    // -------------------------------------------------------------- fallen priests
    void wakeUndead(Undead& u) {
        if (u.st != U_DORMANT) return;
        u.st = U_RISE;
        u.t = 0.8f;
        playAt(sUndeadRise, u.pos, 0.7f);
        for (auto& o : undead)
            if (&o != &u && o.st == U_DORMANT && o.alertT < 0 && len(o.pos - u.pos) < 8 && los(o.pos + V3(0, 1.5f, 0), u.pos + V3(0, 1.5f, 0)))
                o.alertT = 0.3f + frand() * 0.9f;
    }
    void hurtUndead(Undead& u, float dmg, V3 dir) {
        if (!u.alive()) return;
        u.hp -= dmg;
        u.flash = 1;
        u.pipT = 1.5f;
        if (u.st == U_DORMANT) wakeUndead(u);
        if (u.hp <= 0) {
            u.st = U_DYING;
            u.t = 1.0f;
            killed++;
            levelRenown += 3;
            playAt(sUndeadDie, u.pos, 0.9f);
            for (int i = 0; i < 18; i++) spawnDust(u.pos + V3(frands() * 0.4f, frand() * 1.6f, frands() * 0.4f));
            checkSlayAll();
        } else {
            if (u.st == U_WALK) { u.st = U_HURT; u.t = 0.2f; }
            u.vel += V3(dir.x, 0, dir.z) * 2.5f;
            playAt(sUndeadHurt, u.pos, 0.6f);
        }
    }
    float moveWalker(V3& pos, V3& vel, float r, float h, float dt) {
        V3 before = pos;
        float nx = pos.x + vel.x * dt;
        if (fits(nx, pos.z, pos.y, h, r)) pos.x = nx; else vel.x = 0;
        float nz = pos.z + vel.z * dt;
        if (fits(pos.x, nz, pos.y, h, r)) pos.z = nz; else vel.z = 0;
        float maxF, minC;
        span(pos.x, pos.z, r, maxF, minC);
        pos.y = maxF;
        return len(V3(pos.x - before.x, 0, pos.z - before.z));
    }
    V3 walkDir(V3 pos, V3 to, bool see, float dist) {
        int cx = (int)std::floor(pos.x), cz = (int)std::floor(pos.z);
        int here = lvl.get(cx, cz) ? walkFlow[cz * lvl.W + cx] : (1 << 29);
        if (here <= 1 || (see && dist < 3)) return norm(to);
        if (here >= (1 << 29)) return see ? norm(to) : V3();
        int best = here, bx = cx, bz = cz;
        for (int oz = -1; oz <= 1; oz++)
            for (int ox = -1; ox <= 1; ox++) {
                if ((!ox && !oz) || !lvl.get(cx + ox, cz + oz)) continue;
                if (ox && oz && (walkFlow[cz * lvl.W + cx + ox] >= here || walkFlow[(cz + oz) * lvl.W + cx] >= here)) continue;
                int f = walkFlow[(cz + oz) * lvl.W + cx + ox];
                if (f < best) { best = f; bx = cx + ox; bz = cz + oz; }
            }
        return norm(V3(bx + 0.5f - pos.x, 0, bz + 0.5f - pos.z));
    }
    void updateUndead(float dt) {
        V3 e = playerEye();
        for (auto& u : undead) {
            if (u.st == U_DEAD) continue;
            u.flash = approach(u.flash, 0, 5 * dt);
            u.pipT -= dt;
            V3 head = u.pos + V3(0, 1.55f, 0);
            V3 to = pl.pos - u.pos;
            to.y = 0;
            float dist = len(to);
            bool see = (u.st != U_DORMANT || dist < 14) && los(head, e);
            u.atkCd -= dt;
            u.shotCd -= dt;
            u.cloudCd -= dt;
            float speed = u.type == U_ACOLYTE ? 2.4f : (u.type == U_DEACON ? 2.0f : 1.9f);
            auto slow = [&](float k) { u.vel.x *= (1 - std::min(1.0f, dt * k)); u.vel.z *= (1 - std::min(1.0f, dt * k)); };
            switch (u.st) {
            case U_DORMANT:
                if (u.alertT > 0) { u.alertT -= dt; if (u.alertT <= 0) wakeUndead(u); }
                else if (see) wakeUndead(u);
                break;
            case U_RISE:
                u.t -= dt;
                if (u.t <= 0) u.st = U_WALK;
                break;
            case U_WALK: {
                if (u.type == U_DEACON && see && u.shotCd <= 0 && dist > 2.5f && dist < 20) { u.st = U_ATTACK; u.t = 0.5f; u.struck = false; break; }
                if (dist < 1.4f && u.atkCd <= 0 && std::fabs(pl.pos.y - u.pos.y) < 1.2f) { u.st = U_ATTACK; u.t = 0.55f; u.struck = false; break; }
                if (u.type == U_CENSER && dist < 9 && u.cloudCd <= 0) {
                    clouds.push_back({u.pos + V3(0, 0.6f, 0), 1.7f, 6, 6});
                    playAt(sPoison, u.pos, 0.7f);
                    u.cloudCd = 3.5f;
                }
                V3 dir = walkDir(u.pos, to, see, dist);
                if (u.type == U_DEACON && see && dist < 5) dir = norm(V3(-to.x, 0, -to.z));  // keep its distance
                float sp = dist < 1.1f ? 0 : speed;
                V3 want = dir * sp, hv(u.vel.x, 0, u.vel.z), dv = want - hv;
                float dl = len(dv), st = 12 * dt;
                if (dl > st) dv = dv / dl * st;
                u.vel.x += dv.x;
                u.vel.z += dv.z;
                u.animDist += moveWalker(u.pos, u.vel, 0.4f, 1.8f, dt);
            } break;
            case U_ATTACK:
                slow(8);
                moveWalker(u.pos, u.vel, 0.4f, 1.8f, dt);
                u.t -= dt;
                if (!u.struck && u.t <= 0.2f) {
                    u.struck = true;
                    if (u.type == U_DEACON && dist > 2.5f) {
                        V3 from = u.pos + V3(0, 1.7f, 0);
                        V3 dir = norm(e - V3(0, 0.3f, 0) - from);
                        projs.push_back({from + dir * 0.4f, dir * 10.0f, 4.0f, true, 0.6f, 10, 2});
                        playAt(sDarkBolt, u.pos, 0.8f);
                        u.shotCd = 2.6f + frand();
                    } else if (dist < 1.9f) {
                        damagePlayer(u.type == U_ACOLYTE ? 8 : 6, u.pos);
                        playAt(sClaw, u.pos, 0.7f);
                    }
                }
                if (u.t <= 0) { u.st = U_WALK; u.atkCd = 1.1f; }
                break;
            case U_HURT:
                slow(6);
                moveWalker(u.pos, u.vel, 0.4f, 1.8f, dt);
                u.t -= dt;
                if (u.t <= 0) u.st = U_WALK;
                break;
            case U_DYING:
                u.t -= dt;
                if (u.t <= 0) u.st = U_DEAD;
                break;
            default: break;
            }
        }
        for (size_t i = 0; i < undead.size(); i++)
            for (size_t j = i + 1; j < undead.size(); j++) {
                Undead &a = undead[i], &b = undead[j];
                if (!a.alive() || !b.alive() || a.st == U_DORMANT || b.st == U_DORMANT) continue;
                V3 d = b.pos - a.pos;
                d.y = 0;
                float l = len(d);
                if (l < 0.85f && l > 0.001f) {
                    V3 push = d / l * ((0.85f - l) * 0.5f);
                    V3 na = -push * 10, nb = push * 10;
                    moveWalker(a.pos, na, 0.4f, 1.8f, 0.1f);
                    moveWalker(b.pos, nb, 0.4f, 1.8f, 0.1f);
                }
            }
        // poison clouds
        for (auto& c : clouds) {
            c.life -= dt;
            V3 d = pl.pos + V3(0, 0.8f, 0) - c.p;
            if (len(V3(d.x, 0, d.z)) < c.r && std::fabs(d.y) < 1.8f) { applyPoison(18, 4); damagePlayer(2 * dt, c.p, true); }
        }
        clouds.erase(std::remove_if(clouds.begin(), clouds.end(), [](const Cloud& c) { return c.life <= 0; }), clouds.end());
    }

    // -------------------------------------------------------------- update
    void computeFlow() {
        std::fill(flow.begin(), flow.end(), 1 << 29);
        int px = (int)std::floor(pl.pos.x), pz = (int)std::floor(pl.pos.z);
        if (!lvl.get(px, pz)) return;
        std::deque<int> q;
        flow[pz * lvl.W + px] = 0;
        q.push_back(pz * lvl.W + px);
        const int dx[4] = {1, -1, 0, 0}, dz[4] = {0, 0, 1, -1};
        while (!q.empty()) {
            int i = q.front();
            q.pop_front();
            int x = i % lvl.W, z = i / lvl.W;
            for (int d = 0; d < 4; d++) {
                int nx = x + dx[d], nz = z + dz[d];
                const Cell* c = lvl.get(nx, nz);
                if (!flyable(c)) continue;
                int j = nz * lvl.W + nx;
                if (flow[j] > flow[i] + 1) { flow[j] = flow[i] + 1; q.push_back(j); }
            }
        }
    }

    void updatePlayer(float dt) {
        const bool* k = SDL_GetKeyboardState(nullptr);
        V3 fwd(std::sin(pl.yaw), 0, -std::cos(pl.yaw)), right(std::cos(pl.yaw), 0, std::sin(pl.yaw));
        V3 wish;
        if (k[SDL_SCANCODE_W] || k[SDL_SCANCODE_UP] || debugSprint) wish += fwd;
        if (k[SDL_SCANCODE_S] || k[SDL_SCANCODE_DOWN]) wish -= fwd;
        if (k[SDL_SCANCODE_D]) wish += right;
        if (k[SDL_SCANCODE_A]) wish -= right;
        if (k[SDL_SCANCODE_LEFT]) pl.yaw -= 2.4f * dt;
        if (k[SDL_SCANCODE_RIGHT]) pl.yaw += 2.4f * dt;
        wish = norm(wish);
        bool sprintKey = k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT] || debugSprint;
        bool walkKey = k[SDL_SCANCODE_LALT] || k[SDL_SCANCODE_RALT];
        bool crouchKey = k[SDL_SCANCODE_LCTRL] || k[SDL_SCANCODE_C];

        // block (Paladin): right click held, or the BLOCK test token. No raising it mid-swing; a broken guard stays down.
        {
            bool wantBlock = paladin() && ((mouseCaptured && (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_RMASK)) || debugBlock);
            bool wasBlocking = pl.blocking;
            pl.blocking = wantBlock && pl.swingT < 0 && pl.blockBreakT <= 0;
            if (pl.blocking && !wasBlocking) pl.blockAge = 0;
            pl.blockAge += dt;
            pl.blockBreakT = std::max(0.0f, pl.blockBreakT - dt);
            pl.blockAmt = approach(pl.blockAmt, pl.blocking ? 1.0f : 0.0f, 8 * dt);
        }

        // crouch / stand (can't stand up under a low ceiling)
        float maxF, minC;
        span(pl.pos.x, pl.pos.z, PLAYER_R, maxF, minC);
        float room = minC - pl.pos.y;
        float targetH = crouchKey ? CROUCH_H : clampf(room, CROUCH_H, STAND_H);
        pl.height = approach(pl.height, targetH, 5.0f * dt);
        pl.height = std::min(pl.height, std::max(CROUCH_H, room));
        bool crouched = pl.height < STAND_H - 0.2f;

        const Cell* here = cellAt(pl.pos.x, pl.pos.z);
        bool inWater = here && here->water && pl.pos.y < here->floor + 0.1f;
        bool moving = len(wish) > 0.5f;
        bool sprinting = sprintKey && !crouched && !walkKey && !pl.exhausted && !pl.blocking;
        pl.sprinting = sprinting;
        float speed = crouched ? 2.4f : (pl.exhausted || walkKey) ? 3.2f : (sprinting ? 7.8f : 5.5f);
        if (druid()) {
            pl.shiftCd = std::max(0.0f, pl.shiftCd - dt);
            pl.barkT = std::max(0.0f, pl.barkT - dt);
            pl.wolfSurge = std::max(0.0f, pl.wolfSurge - dt);
            growThrive(dt);
            if (pl.form == FORM_WOLF) {
                speed *= 1 + 0.22f * formPower();
                if (sprinting && moving) growThrive(0.55f * dt);
            } else if (pl.form == FORM_RAVEN && !pl.onGround) {
                speed *= 1.20f;
                growThrive(0.75f * dt);
            } else if (pl.form == FORM_BEAR) {
                speed *= 0.88f;
            } else if (pl.form == FORM_HART && pl.rotT <= 0 && pl.hp < pl.maxHp) {
                pl.hp = std::min(pl.maxHp, pl.hp + 0.9f * formPower() * dt);
                growThrive(0.25f * dt);
            }
            if (pl.wolfSurge > 0) speed *= 1.28f;
        }
        if (inWater) speed *= 0.6f;
        if (pl.blocking) speed = std::min(speed, 3.2f);  // a raised shield walks
        if (sprinting && moving) {
            pl.stamina = std::max(0.0f, pl.stamina - 22 * dt * (paladin() ? 1.4f : 1.0f));  // heavy armour tires faster
            pl.staminaDelay = 0.7f;
        }

        V3 target = wish * speed;
        V3 hv(pl.vel.x, 0, pl.vel.z);
        V3 dv = target - hv;
        float accel = pl.onGround ? 45.0f : 9.0f;
        float dl = len(dv), stepA = accel * dt;
        if (dl > stepA) dv = dv / dl * stepA;
        pl.vel.x += dv.x;
        pl.vel.z += dv.z;
        if (pl.chargeT > 0) {  // CHARGE carries us forward
            pl.vel.x = pl.chargeDir.x * CHARGE_SPEED;
            pl.vel.z = pl.chargeDir.z * CHARGE_SPEED;
        }

        auto bossBlocks = [&](float x, float z) {
            if (!boss.alive()) return false;
            float d = len(V3(x - boss.pos.x, 0, z - boss.pos.z));
            return d < PLAYER_R + BOSS_R && d < len(V3(pl.pos.x - boss.pos.x, 0, pl.pos.z - boss.pos.z));
        };
        float nx = pl.pos.x + pl.vel.x * dt;
        if (fits(nx, pl.pos.z, pl.pos.y, pl.height) && !bossBlocks(nx, pl.pos.z)) pl.pos.x = nx; else pl.vel.x = 0;
        float nz = pl.pos.z + pl.vel.z * dt;
        if (fits(pl.pos.x, nz, pl.pos.y, pl.height) && !bossBlocks(pl.pos.x, nz)) pl.pos.z = nz; else pl.vel.z = 0;

        span(pl.pos.x, pl.pos.z, PLAYER_R, maxF, minC);
        pl.jumpBuffer -= dt;
        if (pl.jumpBuffer > 0 && pl.onGround && !pl.exhausted && pl.stamina >= 15) {
            pl.vel.y = JUMP_V * (pl.form == FORM_RAVEN ? 1.18f : 1.0f);
            pl.onGround = false;
            pl.jumpBuffer = 0;
            pl.stamina -= 15;
            pl.staminaDelay = 0.7f;
            audio.play(sJump, 0.3f);
        }
        pl.vel.y -= GRAVITY * dt * (pl.form == FORM_RAVEN && pl.vel.y < 0 ? 0.46f : 1.0f);
        float oldY = pl.pos.y;
        pl.pos.y += pl.vel.y * dt;
        if (pl.onGround && pl.vel.y <= 0 && pl.pos.y > maxF && oldY - maxF <= STEP_H + 0.01f) {
            pl.viewOff += oldY - maxF; // smooth step-down
            pl.pos.y = maxF;
        }
        if (pl.pos.y <= maxF) {
            if (!pl.onGround && pl.vel.y < -6.5f) { pl.landDip = std::min(0.25f, -pl.vel.y * 0.025f); audio.play(sLand, 0.4f); }
            if (pl.onGround && maxF > oldY + 0.01f) pl.viewOff -= maxF - oldY; // smooth step-up
            pl.pos.y = maxF;
            pl.vel.y = 0;
            pl.onGround = true;
        } else {
            pl.onGround = false;
        }
        if (pl.pos.y + pl.height > minC) {
            pl.pos.y = std::max(maxF, minC - pl.height);
            if (pl.vel.y > 0) pl.vel.y = 0;
        }

        pl.viewOff = approach(pl.viewOff, 0, (std::fabs(pl.viewOff) * 10 + 0.5f) * dt);
        pl.landDip = approach(pl.landDip, 0, 1.0f * dt);
        float hs = len(V3(pl.vel.x, 0, pl.vel.z));
        if (pl.onGround && hs > 0.5f) pl.bobT += dt * (5 + hs * 1.1f);
        pl.bobAmt = approach(pl.bobAmt, (pl.onGround ? std::min(1.0f, hs / 5.0f) : 0), 4 * dt);

        // weapons & spells
        pl.fireCd -= dt;
        pl.healCd -= dt;
        pl.kick = approach(pl.kick, 0, 6 * dt);
        pl.castAnim = approach(pl.castAnim, 0, 1.5f * dt);
        pl.hurtFlash = approach(pl.hurtFlash, 0, 1.5f * dt);
        pl.healFlash = approach(pl.healFlash, 0, 1.2f * dt);
        pl.mana = std::min(pl.maxMana, pl.mana + pl.manaRegen * dt);
        for (auto& c : prayerCd) c -= dt;
        pl.aegisT = std::max(0.0f, pl.aegisT - dt);
        if (pl.burnT > 0) {
            pl.burnT -= dt;
            damagePlayer(pl.burnDps * dt, pl.pos, true);
            if (pl.burnT <= 0) pl.burnDps = 0;
        }
        if (pl.poisonT > 0) {
            pl.poisonT -= dt;
            pl.stamina = std::max(0.0f, pl.stamina - pl.poisonDps * dt);
            if (pl.poisonT <= 0) pl.poisonDps = 0;
        }
        pl.silenceT = std::max(0.0f, pl.silenceT - dt);
        pl.frailtyT = std::max(0.0f, pl.frailtyT - dt);
        pl.rotT = std::max(0.0f, pl.rotT - dt);
        if (pl.staminaDelay > 0) pl.staminaDelay -= dt;
        else if (pl.poisonT <= 0) pl.stamina = std::min(pl.maxStamina, pl.stamina + 28 * dt);
        if (pl.stamina <= 0) { pl.stamina = 0; pl.exhausted = true; }
        if (pl.exhausted && pl.stamina >= 30) pl.exhausted = false;
        if (pl.renewT > 0) {
            pl.renewT -= dt;
            if (pl.rotT <= 0) pl.hp = std::min(pl.maxHp, pl.hp + pl.renewRate * dt);
        }
        if (paladin()) {  // Zeal fades after four quiet seconds
            pl.zealIdle += dt;
            if (pl.zealIdle > 4.0f) pl.zeal = std::max(0.0f, pl.zeal - 1.5f * dt);
        }
        pl.parryFlash = approach(pl.parryFlash, 0, 2.5f * dt);
        updateSwing(dt);
        updateCharge(dt);
        updateConsecrate(dt);
        if (mouseCaptured && (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK) && pl.fireCd <= 0) fireWeapon();
    }

    void moveGarg(Gargoyle& g, V3 d) {
        V3 p = g.pos;
        p.x += d.x;
        if (gargFits(p)) g.pos.x = p.x; else g.vel.x *= -0.3f;
        p = g.pos;
        p.z += d.z;
        if (gargFits(p)) g.pos.z = p.z; else g.vel.z *= -0.3f;
        p = g.pos;
        p.y += d.y;
        if (gargFits(p)) g.pos.y = p.y; else g.vel.y = 0;
    }

    void updateGargoyles(float dt) {
        V3 e = playerEye();
        V3 tgt = e - V3(0, 0.25f, 0);
        for (auto& g : gargs) {
            if (g.st == G_DEAD) continue;
            g.flash = approach(g.flash, 0, 5 * dt);
            g.pipT -= dt;
            g.spitAnim = approach(g.spitAnim, 0, dt);
            g.animT += dt;
            V3 to = tgt - g.pos;
            float dist = len(to);
            switch (g.st) {
            case G_PERCH:
                if (g.alertT > 0) { g.alertT -= dt; if (g.alertT <= 0) wake(g); }
                else if (dist < 17 && los(g.pos + V3(0, 0.3f, 0), e)) wake(g);
                break;
            case G_WAKE:
                g.t -= dt;
                moveGarg(g, V3(0, 1.4f * dt, 0));
                if (g.t <= 0) g.st = G_FLY;
                break;
            case G_FLY: {
                float speed = g.spitter ? 3.2f : 4.6f;
                bool see = los(g.pos, e);
                V3 desired;
                float wantY;
                if (see) {
                    V3 dir = norm(V3(to.x, 0, to.z));
                    V3 side = norm(cross(dir, V3(0, 1, 0)));
                    if (g.spitter) {
                        float sgn = std::sin(g.animT * 0.6f + g.seed) > 0 ? 1.f : -1.f;
                        if (dist < 6) desired = (dir * -0.8f + side * sgn * 0.6f) * speed;
                        else if (dist > 11) desired = dir * speed;
                        else desired = side * sgn * speed * 0.7f;
                    } else {
                        desired = dir * speed + side * std::sin(g.animT * 2.3f + g.seed) * 1.6f;
                    }
                    wantY = tgt.y + 0.4f + std::sin(g.animT * 2.0f + g.seed) * 0.35f;
                } else {
                    int cx = (int)std::floor(g.pos.x), cz = (int)std::floor(g.pos.z);
                    int best = (lvl.get(cx, cz) ? flow[cz * lvl.W + cx] : (1 << 29));
                    int bx = cx, bz = cz;
                    for (int oz = -1; oz <= 1; oz++)
                        for (int ox = -1; ox <= 1; ox++) {
                            if (!ox && !oz) continue;
                            const Cell* c = lvl.get(cx + ox, cz + oz);
                            if (!flyable(c)) continue;
                            if (ox && oz && (!flyable(lvl.get(cx + ox, cz)) || !flyable(lvl.get(cx, cz + oz)))) continue;
                            int f = flow[(cz + oz) * lvl.W + cx + ox];
                            if (f < best) { best = f; bx = cx + ox; bz = cz + oz; }
                        }
                    V3 cellC(bx + 0.5f, 0, bz + 0.5f);
                    V3 d = cellC - V3(g.pos.x, 0, g.pos.z);
                    desired = norm(d) * speed;
                    const Cell* tc = lvl.get(bx, bz);
                    wantY = tc ? clampf(e.y, tc->floor + 1.0f, ceilAt(*tc) - 0.6f) : g.pos.y;
                }
                desired.y = clampf((wantY - g.pos.y) * 2.0f, -3, 3);
                g.vel += (desired - g.vel) * std::min(1.0f, dt * 2.5f);
                moveGarg(g, g.vel * dt);
                g.atkCd -= dt;
                g.shootCd -= dt;
                if (!g.spitter && dist < 1.6f && g.atkCd <= 0) { g.st = G_ATTACK; g.t = 0.45f; }
                if (g.spitter && see && dist < 18 && g.shootCd <= 0) {
                    V3 from = g.pos + V3(0, 0.1f, 0);
                    V3 dir = norm(tgt - from);
                    projs.push_back({from, dir * 9.0f, 4.0f, true, 0.7f, 10});
                    playAt(sSpit, g.pos, 0.8f);
                    g.shootCd = 2.0f + frand() * 1.5f;
                    g.spitAnim = 0.35f;
                }
            } break;
            case G_ATTACK:
                g.vel *= (1 - std::min(1.0f, dt * 4));
                moveGarg(g, g.vel * dt);
                g.t -= dt;
                if (g.t <= 0) {
                    if (dist < 2.1f) { damagePlayer(9, g.pos); playAt(sClaw, g.pos, 0.8f); }
                    g.atkCd = 1.1f;
                    g.st = G_FLY;
                }
                break;
            case G_HURT:
                g.vel *= (1 - std::min(1.0f, dt * 3));
                moveGarg(g, g.vel * dt);
                g.t -= dt;
                if (g.t <= 0) g.st = G_FLY;
                break;
            case G_DYING: {
                g.t += dt;
                g.vel.y -= 14 * dt;
                g.vel.x *= (1 - dt);
                g.vel.z *= (1 - dt);
                moveGarg(g, g.vel * dt);
                float f = floorAt(g.pos.x, g.pos.z);
                if (g.pos.y - 0.45f <= f + 0.03f || g.t > 3) crumble(g);
            } break;
            default: break;
            }
        }
        // keep them from stacking on top of each other
        for (size_t i = 0; i < gargs.size(); i++)
            for (size_t j = i + 1; j < gargs.size(); j++) {
                Gargoyle &a = gargs[i], &b = gargs[j];
                if (a.st == G_DEAD || b.st == G_DEAD || a.st == G_PERCH || b.st == G_PERCH) continue;
                V3 d = b.pos - a.pos;
                float l = len(d);
                if (l < 1.0f && l > 0.001f) {
                    V3 push = d / l * ((1.0f - l) * 0.5f);
                    moveGarg(a, -push);
                    moveGarg(b, push);
                }
            }
    }

    void updateProjectiles(float dt) {
        for (auto& p : projs) {
            p.life -= dt;
            int sub = (int)(len(p.vel) * dt / 0.1f) + 1;
            for (int s = 0; s < sub && p.life > 0; s++) {
                p.pos += p.vel * (dt / sub);
                p.dist += len(p.vel) * (dt / sub);
                bool hit = false;
                if (!p.enemy && p.kind == 0 && p.dist >= SCEPTER_RANGE) {  // the scepter's bolt fizzles out
                    p.life = 0;
                    burst(p.pos, HOLY, 4, 0.8f, 0.06f, 0.2f);
                    break;
                }
                if (!p.enemy) {
                    float dmg = p.kind == 0 ? scepterDamage() * boltPower(p) : p.dmg;
                    hit = hitEnemyAt(p.pos, dmg, norm(p.vel));
                } else {
                    float y = clampf(p.pos.y, pl.pos.y, pl.pos.y + pl.height);
                    V3 c(pl.pos.x, y, pl.pos.z);
                    if (len(p.pos - c) < 0.35f + p.size * 0.3f) {
                        damagePlayer(p.dmg, p.pos);
                        if (p.kind == 1 && p.size > 1.0f) applyBurn(4, 3);
                        if (p.curse >= 0) applyCurse(p.curse, 8);
                        if (p.burn > 0) applyBurn(p.burn, 3);
                        hit = true;
                    }
                }
                if (hit || pointBlocked(p.pos)) {
                    V3 back = p.pos - norm(p.vel) * 0.15f;
                    if (p.enemy) {
                        burst(back, projColor(p), (int)(26 * p.size), 5.5f * p.size, 0.25f * p.size, 0.5f);
                        addFlash(back, projColor(p), 7 * p.size, 0.3f);
                        playAt(sFireHit, back, 0.8f);
                    } else {
                        burst(back, projColor(p), 14, 3.5f, 0.1f, 0.4f);
                        addFlash(back, projColor(p), 4, 0.2f);
                        playAt(sSparkHit, back, 0.6f);
                    }
                    p.life = 0;
                }
            }
            // trail
            if (p.life > 0 && frand() < 0.7f) {
                Particle t;
                t.p = p.pos + V3(frands(), frands(), frands()) * 0.05f;
                t.v = V3(frands(), frands(), frands()) * 0.3f;
                t.maxLife = t.life = 0.3f;
                t.size = p.enemy ? 0.3f * p.size : 0.1f * (0.4f + 0.6f * boltPower(p));
                t.col = projColor(p) * boltPower(p);
                t.lit = false;
                t.grav = false;
                parts.push_back(t);
            }
        }
        projs.erase(std::remove_if(projs.begin(), projs.end(), [](const Proj& p) { return p.life <= 0; }), projs.end());
    }

    void updateParticles(float dt) {
        for (auto& p : parts) {
            p.life -= dt;
            if (p.grav) p.v.y -= 9.0f * dt;
            p.p += p.v * dt;
            if (p.lit) {
                float f = floorAt(p.p.x, p.p.z);
                if (p.p.y < f + p.size * 0.5f) {
                    p.p.y = f + p.size * 0.5f;
                    p.v.y *= -0.3f;
                    p.v.x *= 0.6f;
                    p.v.z *= 0.6f;
                }
            }
        }
        parts.erase(std::remove_if(parts.begin(), parts.end(), [](const Particle& p) { return p.life <= 0; }), parts.end());
        for (auto& f : flashes) f.life -= dt;
        flashes.erase(std::remove_if(flashes.begin(), flashes.end(), [](const Light& l) { return l.life <= 0; }), flashes.end());
    }

    void update(float dt) {
        updateAmbience();
        {  // sprint/charge FOV kick, frame-rate independent (dt-scaled)
            float fovTarget = pl.chargeT > 0 ? 84.0f : (pl.sprinting && pl.bobAmt > 0.05f ? 81.0f : 75.0f);
            curFov += (fovTarget - curFov) * std::min(1.0f, 8.0f * dt);
        }
        shakeT -= dt;
        hitmarkT -= dt;
        if (hitstopT > 0) {  // brief freeze on parries/kills/boss beats
            hitstopT -= dt;
            dt *= 0.06f;
        }
        time += dt;
        msgT -= dt;
        helpT -= dt;
        sealedMsgCd -= dt;
        if (mode == M_PLAY && pl.bobAmt > 0.05f && helpT < 1e8f) helpT = std::min(helpT, 2.5f);  // fade the help dump once moving (F1 pins it open)
        if (mode == M_MENU) {
            // slow, drifting look across the Gargoyle Court behind the menus
            pl.pos = V3(22.0f, 0, 31.0f);
            pl.height = STAND_H;
            pl.yaw = std::sin(time * 0.08f) * 0.4f;
            pl.pitch = 0.2f + std::sin(time * 0.05f) * 0.05f;
            pl.bobAmt = 0;
            updateParticles(dt);
            return;
        }
        if (mode != M_PLAY) { updateParticles(dt); return; }
        levelTime += dt;
        updatePlayer(dt);
        if (mode != M_PLAY) return;
        updateMoonfire(dt);
        flowT -= dt;
        if (flowT <= 0) { computeFlow(); computeWalkFlow(); flowT = 0.25f; }
        updateGargoyles(dt);
        updateBoss(dt);
        updateAbbess(dt);
        updateUndead(dt);
        for (auto& r : relics) {
            if (r.seen || len(V3(pl.pos.x - r.pos.x, 0, pl.pos.z - r.pos.z)) > 2.6f) continue;
            r.seen = true;
            const Unlockable* u = findUnlock(r.item);
            if (!u) continue;
            const char* kind = u->kind == UK_CALLING ? "CALLING" : u->kind == UK_PRAYER
                ? (std::strcmp(u->cls, "druid") == 0 ? "RITE" : "ABILITY") : "ITEM";
            int have = prof.renown;
            if (u->minRenown > have)
                setMsg("A SEALED RELIQUARY: " + std::string(u->name) + " (" + kind + "). NEEDS " + std::to_string(u->minRenown) + " RENOWN", 4);
            else
                setMsg("A SEALED RELIQUARY: " + std::string(u->name) + " (" + kind + "). IT MAY ANSWER AT LEVEL'S END", 4);
            audio.play(sRelic, 0.6f);
        }
        for (size_t i = 0; i < drops.size();) {  // walk within reach of a drop to take it
            const Drop& d = drops[i];
            if (len(V3(pl.pos.x - d.pos.x, 0, pl.pos.z - d.pos.z)) > 1.2f) { i++; continue; }
            Drop got = d;
            drops.erase(drops.begin() + i);
            takeDrop(got);
        }
        for (auto& z : zaps) z.life -= dt;
        zaps.erase(std::remove_if(zaps.begin(), zaps.end(), [](const Zap& z) { return z.life <= 0; }), zaps.end());
        updateProjectiles(dt);
        updateParticles(dt);

        V3 flat(pl.pos.x, 0, pl.pos.z);
        if (sealedMsgCd <= 0 && len(flat - V3(lvl.chapelDoorX, 0, lvl.chapelDoorZ)) < 2.2f) {
            setMsg("THE CHAPEL DOORS ARE BOARDED SHUT. SOMETHING MOVES INSIDE...", 3);
            sealedMsgCd = 5;
        }
        if (sealedMsgCd <= 0 && lvl.hasBoss && boss.st == B_NONE && len(flat - V3(lvl.bossX, 0, lvl.bossZ)) < 2.2f) {
            setMsg("AN ANCIENT GRAVE, FRESHLY DISTURBED. CLEANSE THE CRYPTS...", 3);
            sealedMsgCd = 5;
        }
        if (portalOpen) {
            V3 pc = portalCenter();
            for (int i = 0; i < 2; i++) {
                float a = frand() * 6.2831853f;
                Particle q;
                q.p = pc + V3(std::cos(a) * 0.9f, -1.2f + frand() * 0.3f, std::sin(a) * 0.3f);
                q.v = V3(-std::cos(a) * 0.3f, 1.2f + frand(), -std::sin(a) * 0.1f);
                q.maxLife = q.life = 1.4f;
                q.size = 0.12f;
                q.col = frand() < 0.5f ? V3(0.7f, 0.5f, 1.0f) : V3(1.0f, 0.85f, 0.5f);
                q.lit = false;
                q.grav = false;
                parts.push_back(q);
            }
        }
        const Cell* c = cellAt(pl.pos.x, pl.pos.z);
        if (c && c->exitPad && portalOpen) {
            audio.play(sVictory, 0.9f);
            finishLevel(SK_LEVEL);
        }
    }


    // -------------------------------------------------------------- profiles, runs & menus
    enum Screen { S_PROFILES, S_NEWNAME, S_PROFILE, S_CLASS, S_CONFIRM, S_DRAFT };
    enum MenuId { MI_NONE, MI_NEWPROFILE, MI_QUIT, MI_CONTINUE, MI_NEWRUN, MI_DELETE, MI_BACK, MI_YES, MI_NO,
                  MI_RESUME, MI_SAVEQUIT, MI_OK, MI_SHEET_OK, MI_PROFILE0 = 1000, MI_CLASS0 = 2000, MI_DRAFT0 = 3000 };
    enum ConfirmAct { CA_NEWRUN, CA_DELETE };
    struct MenuItem { std::string label; int id; bool enabled; };

    ProfileStore store;
    Profile prof;
    bool hasProfile = false;
    std::vector<Profile> profileList;
    Screen screen = S_PROFILES;
    std::vector<MenuItem> items;
    int sel = 0, hoverIdx = -1;
    std::string nameBuf, nameErr, confirmText;
    ConfirmAct confirmAct = CA_NEWRUN;
    Screen confirmBack = S_PROFILE;
    bool quitRequested = false, textInputOn = false;
    int endKills = 0;
    float endTime = 0;
    std::vector<std::string> draftPrayers, draftItems, draftWeapons;
    int draftPrayerPicks = 0, draftItemPicks = 0, draftWeaponPicks = 0;
    SheetKind sheetKind = SK_LEVEL;
    int sheetKills = 0, sheetRenown = 0, sheetRelicsSeen = 0;
    float sheetTime = 0;
    std::string sheetUnlocked;
    std::vector<std::string> sheetSealed;

    float hudPx() const { return std::max(2.0f, std::floor(std::min(sh / 270.0f, sw / 400.0f))); }
    float itemPx() const { return std::round(hudPx() * 1.5f); }

    void buildMenu() {
        items.clear();
        if (mode == M_MENU) {
            switch (screen) {
            case S_PROFILES:
                for (size_t i = 0; i < profileList.size(); i++) items.push_back({profileList[i].name, MI_PROFILE0 + (int)i, true});
                items.push_back({"+ NEW PROFILE", MI_NEWPROFILE, true});
                items.push_back({"QUIT", MI_QUIT, true});
                break;
            case S_PROFILE:
                if (prof.runActive) items.push_back({"CONTINUE RUN", MI_CONTINUE, true});
                items.push_back({"NEW RUN", MI_NEWRUN, true});
                items.push_back({"DELETE PROFILE", MI_DELETE, true});
                items.push_back({"BACK", MI_BACK, true});
                break;
            case S_CLASS:
                for (int i = 0; i < 4; i++) {
                    bool open = classOpen(i);
                    std::string label = CLASSES[i].name;
                    if (!open) label += CLASSES[i].playable ? std::string(" ") + CLASSES[i].lockText : std::string(" (COMING SOON)");
                    items.push_back({label, MI_CLASS0 + i, open});
                }
                items.push_back({"BACK", MI_BACK, true});
                break;
            case S_CONFIRM:
                items.push_back({"YES", MI_YES, true});
                items.push_back({"NO", MI_NO, true});
                break;
            case S_DRAFT: {
                auto& offer = draftOffer(std::max(0, draftStage()));
                for (size_t i = 0; i < offer.size(); i++) {
                    const Unlockable* u = findUnlock(offer[i]);
                    items.push_back({u ? u->name : offer[i], MI_DRAFT0 + (int)i, true});
                }
            } break;
            default: break;
            }
        } else if (mode == M_PAUSED) {
            items.push_back({"RESUME", MI_RESUME, true});
            items.push_back({hasProfile ? "SAVE AND QUIT TO MENU" : "QUIT TO MENU", MI_SAVEQUIT, true});
            items.push_back({"QUIT GAME", MI_QUIT, true});
        } else if (mode == M_DEAD || mode == M_WON) {
            items.push_back({"CONTINUE", MI_OK, true});
        } else if (mode == M_SHEET) {
            items.push_back({sheetKind == SK_LEVEL ? "ONWARD" : "CONTINUE", MI_SHEET_OK, true});
        }
        if (!items.empty() && (sel < 0 || sel >= (int)items.size() || !items[sel].enabled)) { sel = 0; moveSel(1, true); }
    }
    void moveSel(int d, bool fromCurrent = false) {
        int n = (int)items.size();
        if (!n) return;
        int i = fromCurrent ? sel : sel + d;
        for (int k = 0; k < n; k++, i += d) {
            int j = ((i % n) + n) % n;
            if (items[j].enabled) { sel = j; return; }
        }
    }
    float menuTop() const {
        if (mode == M_MENU) return screen == S_CONFIRM ? sh * 0.52f : sh * 0.40f;
        if (mode == M_PAUSED) return sh * 0.45f;
        if (mode == M_SHEET) return sh - itemPx() * 16;
        return sh * 0.72f;
    }
    void itemRect(int i, float& x, float& y, float& w, float& h) {
        float ip = itemPx();
        w = textW(items[i].label, ip) + ip * 8;
        h = ip * 11;
        x = (sw - w) / 2;
        y = menuTop() + i * ip * 12;
    }
    int itemAt(float mx, float my) {
        buildMenu();
        for (int i = 0; i < (int)items.size(); i++) {
            float x, y, w, h;
            itemRect(i, x, y, w, h);
            if (mx >= x && mx <= x + w && my >= y && my <= y + h) return i;
        }
        return -1;
    }
    void setScreen(Screen s) {
        screen = s;
        sel = 0;
        hoverIdx = -1;
        if (s == S_NEWNAME) { nameBuf.clear(); nameErr.clear(); SDL_StartTextInput(win); textInputOn = true; }
        else if (textInputOn) { SDL_StopTextInput(win); textInputOn = false; }
        buildMenu();
        moveSel(1, true);
    }
    void reloadProfile() {
        Profile p;
        if (hasProfile && ProfileStore::load(prof.path, p)) prof = p;
        else hasProfile = false;
    }
    void goToMenu(Screen s) {
        curLevel = 1;
        reset();
        buildWorldMesh();
        mode = M_MENU;
        msg.clear();
        msgT = 0;
        captureMouse(false);
        reloadProfile();
        profileList = store.list();
        if (!hasProfile && s != S_NEWNAME) s = S_PROFILES;
        setScreen(s);
    }
    void pauseGame() {
        if (mode != M_PLAY) return;
        mode = M_PAUSED;
        captureMouse(false);
        sel = 0;
        buildMenu();
    }
    void confirm(const std::string& q, ConfirmAct a) {
        confirmText = q;
        confirmAct = a;
        confirmBack = screen;
        setScreen(S_CONFIRM);
        sel = 1;  // default to NO
    }

    // Start (or restart from its checkpoint) the run's current level.
    void beginLevel() {
        curLevel = std::max(1, std::min(NUM_LEVELS, prof.runLevel));
        reset();
        buildWorldMesh();
        pl.hp = std::min(pl.maxHp, prof.runHp > 0 ? prof.runHp : pl.maxHp);
        if (hasProfile) store.save(prof);  // checkpoint
        mode = M_PLAY;
        if (textInputOn) { SDL_StopTextInput(win); textInputOn = false; }
        captureMouse(true);
        helpT = (hasProfile && prof.runsStarted > 1) ? 6 : 12;
    }
    void startRun(int classIdx) {
        prof.runActive = true;
        prof.runClass = CLASSES[classIdx].id;
        prof.runLevel = 1;
        prof.runHp = 0;  // full
        prof.runKills = 0;
        prof.runTime = 0;
        prof.runPrayers.clear();
        prof.runItems.clear();
        prof.runWeapons.clear();
        prof.scepterTier = 1;
        prof.runSeed = (uint32_t)(SDL_GetPerformanceCounter() ^ (uint64_t)std::time(nullptr) * 2654435761u);
        if (prof.runSeed == 0) prof.runSeed = 1;
        prof.runsStarted++;
        // loadout draft: offered from everything this profile has unlocked
        draftPrayers.clear();
        draftItems.clear();
        draftWeapons.clear();
        for (const auto& id : prof.unlocks) {
            const Unlockable* u = findUnlock(id);
            if (!u || u->kind == UK_CALLING || !usableBy(*u, prof.runClass)) continue;  // callings unlock classes, never draft
            (u->kind == UK_PRAYER ? draftPrayers : u->kind == UK_ITEM ? draftItems : draftWeapons).push_back(id);
        }
        auto shuffle = [&](std::vector<std::string>& v) {
            for (size_t i = 0; i + 1 < v.size(); i++) std::swap(v[i], v[i + (size_t)(frand() * (v.size() - i)) % (v.size() - i)]);
        };
        shuffle(draftPrayers);
        shuffle(draftItems);
        shuffle(draftWeapons);
        if (draftPrayers.size() > 3) draftPrayers.resize(3);
        if (draftItems.size() > 2) draftItems.resize(2);
        if (draftWeapons.size() > 2) draftWeapons.resize(2);
        draftPrayerPicks = std::min(2, (int)draftPrayers.size());
        draftItemPicks = std::min(1, (int)draftItems.size());
        draftWeaponPicks = std::min(1, (int)draftWeapons.size());
        if (draftPrayerPicks + draftItemPicks + draftWeaponPicks == 0) beginLevel();
        else setScreen(S_DRAFT);
    }
    // the offer on screen: 0 prayers, 1 items, 2 weapons; -1 once the loadout is complete
    int draftStage() const {
        if ((int)prof.runPrayers.size() < draftPrayerPicks) return 0;
        if ((int)prof.runItems.size() < draftItemPicks) return 1;
        if ((int)prof.runWeapons.size() < draftWeaponPicks) return 2;
        return -1;
    }
    std::vector<std::string>& draftOffer(int stage) { return stage == 0 ? draftPrayers : stage == 1 ? draftItems : draftWeapons; }
    void draftPick(int idx) {
        int st = draftStage();
        if (st < 0) return;
        auto& offer = draftOffer(st);
        if (idx < 0 || idx >= (int)offer.size()) return;
        (st == 0 ? prof.runPrayers : st == 1 ? prof.runItems : prof.runWeapons).push_back(offer[idx]);
        offer.erase(offer.begin() + idx);
        if (draftStage() < 0) beginLevel();
        else setScreen(S_DRAFT);
    }

    // End of a level (portal), of the run (death), or of the whole game: tally Renown, roll an unlock.
    void finishLevel(SheetKind k) {
        if (k == SK_LEVEL && curLevel >= NUM_LEVELS) k = SK_VICTORY;
        sheetKind = k;
        if (k != SK_DEATH) levelRenown += 30;
        if (k == SK_VICTORY) levelRenown += 50;
        sheetKills = killed;
        sheetTime = levelTime;
        sheetRenown = levelRenown;
        prof.renown += levelRenown;
        sheetUnlocked.clear();
        sheetSealed.clear();
        std::vector<std::string> pool;
        for (auto& r : relics) {
            if (!r.seen) continue;
            const Unlockable* u = findUnlock(r.item);
            if (!u || std::find(prof.unlocks.begin(), prof.unlocks.end(), r.item) != prof.unlocks.end()) continue;
            if (u->minRenown <= prof.renown) pool.push_back(r.item);
            else sheetSealed.push_back(r.item);
        }
        sheetRelicsSeen = (int)std::count_if(relics.begin(), relics.end(), [](const Relic& r) { return r.seen; });
        if (!pool.empty()) {
            sheetUnlocked = pool[(size_t)(frand() * pool.size()) % pool.size()];
            prof.unlocks.push_back(sheetUnlocked);
            audio.play(sRelic, 0.8f);
        }
        prof.runKills += killed;
        prof.runTime += levelTime;
        prof.totalKills += killed;
        prof.bestLevel = std::max(prof.bestLevel, curLevel);
        if (k == SK_LEVEL) {
            prof.runLevel = curLevel + 1;
            prof.runHp = pl.hp;
        } else {
            prof.runActive = false;
            if (k == SK_DEATH) prof.deaths++; else prof.runsWon++;
        }
        if (hasProfile) store.save(prof);
        mode = M_SHEET;
        captureMouse(false);
        setMsg("", 0);
        sel = 0;
        buildMenu();
    }
    void sheetContinue() {
        if (sheetKind == SK_LEVEL) beginLevel();
        else goToMenu(S_PROFILE);
    }
    void confirmName() {
        std::string n = nameBuf;
        while (!n.empty() && n.back() == ' ') n.pop_back();
        if (n.empty()) { nameErr = "PLEASE ENTER A NAME"; return; }
        if (store.nameTaken(n)) { nameErr = "THAT NAME IS ALREADY TAKEN"; return; }
        prof = store.create(n);
        hasProfile = true;
        profileList = store.list();
        setScreen(S_CLASS);
    }

    void activate(int id) {
        if (id >= MI_DRAFT0) { draftPick(id - MI_DRAFT0); return; }
        if (id >= MI_CLASS0) { startRun(id - MI_CLASS0); return; }
        if (id >= MI_PROFILE0) {
            prof = profileList[id - MI_PROFILE0];
            hasProfile = true;
            setScreen(S_PROFILE);
            return;
        }
        switch (id) {
        case MI_NEWPROFILE: setScreen(S_NEWNAME); break;
        case MI_QUIT: quitRequested = true; break;
        case MI_CONTINUE: beginLevel(); break;
        case MI_NEWRUN:
            if (prof.runActive) confirm("ABANDON YOUR CURRENT RUN?", CA_NEWRUN);
            else setScreen(S_CLASS);
            break;
        case MI_DELETE: confirm("DELETE " + prof.name + " FOREVER?", CA_DELETE); break;
        case MI_BACK:
            if (screen == S_PROFILE) { profileList = store.list(); setScreen(S_PROFILES); }
            else setScreen(S_PROFILE);
            break;
        case MI_YES:
            if (confirmAct == CA_NEWRUN) {
                prof.runActive = false;
                prof.deaths++;  // an abandoned run counts as a death
                store.save(prof);
                setScreen(S_CLASS);
            } else {
                store.remove(prof);
                hasProfile = false;
                profileList = store.list();
                setScreen(S_PROFILES);
            }
            break;
        case MI_NO: setScreen(confirmBack); break;
        case MI_RESUME: mode = M_PLAY; captureMouse(true); pl.fireCd = 0.2f; break;
        case MI_SAVEQUIT:
            // The run is checkpointed at each level start, so nothing else to write here.
            goToMenu(S_PROFILE);
            break;
        case MI_OK: goToMenu(S_PROFILE); break;
        case MI_SHEET_OK: sheetContinue(); break;
        default: break;
        }
    }

    void onKey(SDL_Scancode sc, bool repeat) {
        if (sc == SDL_SCANCODE_F11 && !repeat) {
            bool fs = SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN;
            SDL_SetWindowFullscreen(win, !fs);
            return;
        }
        if (mode == M_MENU && screen == S_NEWNAME) {
            if (sc == SDL_SCANCODE_BACKSPACE && !nameBuf.empty()) nameBuf.pop_back();
            else if ((sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) && !repeat) confirmName();
            else if (sc == SDL_SCANCODE_ESCAPE && !repeat) setScreen(S_PROFILES);
            return;
        }
        if (mode != M_PLAY) {
            buildMenu();
            if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_W) moveSel(-1);
            else if (sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_S) moveSel(1);
            else if (repeat) return;
            else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER || sc == SDL_SCANCODE_SPACE) {
                if (sel >= 0 && sel < (int)items.size() && items[sel].enabled) activate(items[sel].id);
            } else if (sc == SDL_SCANCODE_ESCAPE) {
                if (mode == M_PAUSED) activate(MI_RESUME);
                else if (mode == M_MENU && screen == S_CONFIRM) activate(MI_NO);
                else if (mode == M_MENU && screen != S_PROFILES) activate(MI_BACK);
            }
            return;
        }
        if (repeat) return;
        if (sc == SDL_SCANCODE_ESCAPE) pauseGame();
        else if (sc == SDL_SCANCODE_F1) helpT = helpT > 0 ? 0 : 1e9f;
        else if (sc == SDL_SCANCODE_SPACE) pl.jumpBuffer = 0.15f;
        else if (sc == SDL_SCANCODE_F) castPrayer(0);
        else if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_4) { int i = sc - SDL_SCANCODE_1; if (i < (int)slots.size()) { selSlot = i; castPrayer(i); } }
        else if (sc == SDL_SCANCODE_Q) cycleSlot(-1);
        else if (sc == SDL_SCANCODE_E) cycleSlot(1);
        else if (druid() && sc >= SDL_SCANCODE_5 && sc <= SDL_SCANCODE_8)
            shiftForm(static_cast<DruidForm>(FORM_HART + sc - SDL_SCANCODE_5));
        else if (druid() && sc == SDL_SCANCODE_R) shiftForm(FORM_HUMAN);
        else if (sc == SDL_SCANCODE_R) cycleWeapon(1);
    }
    void cycleSlot(int d) {
        if (slots.empty()) return;
        selSlot = ((selSlot + d) % (int)slots.size() + (int)slots.size()) % (int)slots.size();
    }
    void onText(const char* t) {
        if (!(mode == M_MENU && screen == S_NEWNAME)) return;
        for (const char* c = t; *c; c++) {
            char ch = *c;
            if (ch >= 'a' && ch <= 'z') ch = ch - 'a' + 'A';
            bool ok = (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || (ch == ' ' && !nameBuf.empty());
            if (ok && nameBuf.size() < 12) nameBuf += ch;
        }
        nameErr.clear();
    }
    void onMouseMove(float x, float y) {
        if (mode == M_PLAY) return;
        int i = itemAt(x, y);
        hoverIdx = i;
        if (i >= 0 && items[i].enabled) sel = i;
    }
    void onClick(int button, float x, float y) {
        if (mode == M_PLAY) {
            if (!mouseCaptured) captureMouse(true);
            else if (button == SDL_BUTTON_RIGHT && !paladin()) castPrayer(selSlot);  // the Paladin holds right click to block
            return;
        }
        if (button != SDL_BUTTON_LEFT) return;
        int i = itemAt(x, y);
        if (i >= 0 && items[i].enabled) activate(items[i].id);
    }

    void prayerIcon(int id, float cx, float cy, float px, float k) {
        V3 c = id == PR_MEND || id == PR_RENEWAL ? V3(0.3f, 0.95f, 0.4f) : id == PR_PURIFY ? V3(1.0f, 0.95f, 0.8f)
             : id >= PR_ROOTS ? THORN_GREEN : PRAYERS[id].res == RES_ZEAL ? ZEAL_GOLD : HOLY;
        c = c * k;
        auto r = [&](float x, float y, float w, float h) { hudRect(cx + x * px, cy + y * px, w * px, h * px, c.x, c.y, c.z, 1); };
        switch (id) {
        case PR_MEND: r(-1.5f, -5, 3, 10); r(-5, -1.5f, 10, 3); break;
        case PR_RENEWAL: r(-4, -4, 2, 6); r(-6, -2, 6, 2); r(2, -1, 2, 6); r(0, 1, 6, 2); break;
        case PR_SMITE: r(-1, -6, 2, 8); r(-3, 1, 6, 2); r(-2, 3, 4, 2); r(-1, 5, 2, 1); break;
        case PR_RADIANCE: r(-2, -2, 4, 4); r(-0.5f, -6, 1, 3); r(-0.5f, 3, 1, 3); r(-6, -0.5f, 3, 1); r(3, -0.5f, 3, 1); break;
        case PR_AEGIS: r(-4, -5, 8, 6); r(-3, 1, 6, 2); r(-1.5f, 3, 3, 2); break;
        case PR_PURIFY: r(-1, -6, 2, 2); r(-3, -4, 6, 3); r(-4, -1, 8, 4); r(-3, 3, 6, 2); r(-1.5f, 5, 3, 1); break;
        case PR_SHIELD_BASH: r(-4, -5, 8, 7); r(-3, 2, 6, 2); r(-2, 4, 4, 2); r(-1, 6, 2, 1); break;
        case PR_LAY_ON_HANDS: r(-4, -3, 2, 6); r(-2, -5, 2, 8); r(0, -5, 2, 8); r(2, -3, 2, 6); r(-4, 3, 8, 3); break;
        case PR_CHARGE: r(-6, -1, 8, 2); r(2, -5, 2, 10); r(4, -3, 2, 6); break;
        case PR_CONSECRATE: r(-4, -6, 8, 2); r(-4, 4, 8, 2); r(-6, -4, 2, 8); r(4, -4, 2, 8); r(-1, -1, 2, 2); break;
        case PR_ROOTS: r(-1, -5, 2, 10); r(-5, 0, 10, 2); r(-4, 2, 2, 3); r(3, 2, 2, 3); break;
        case PR_REGROWTH: r(-1, -5, 2, 10); r(-5, -1, 10, 2); break;
        case PR_BARKSKIN: r(-4, -5, 8, 7); r(-2, 2, 4, 3); break;
        case PR_SWARM: r(-5, -4, 3, 3); r(2, -2, 3, 3); r(-2, 3, 3, 3); break;
        case PR_MOONFIRE: r(-4, -5, 2, 8); r(-2, 2, 6, 3); r(2, 0, 3, 2); break;
        case PR_CALL_LIGHTNING: r(-1, -6, 3, 6); r(-4, -1, 7, 2); r(-3, 1, 3, 5); break;
        case PR_AVENGERS_SHIELD: r(-4, -5, 8, 6); r(-3, 1, 6, 2); r(-1.5f, 3, 3, 2); r(-7, -6, 2, 2); r(5, -6, 2, 2); break;
        }
    }
    void renderMenu(float px) {
        buildMenu();
        float ip = itemPx();
        float small = std::max(1.0f, px - 1);
        hudRect(0, 0, (float)sw, (float)sh, 0, 0, 0, mode == M_MENU ? 0.4f : 0.62f);
        if (mode == M_MENU) {  // soft dark column behind the menu text
            float cw = std::min((float)sw, px * 230);
            for (int k = 0; k < 6; k++) {
                float w = cw * (1.0f - k * 0.12f);
                hudRect((sw - w) / 2, 0, w, (float)sh, 0, 0, 0, 0.09f);
            }
        }
        if (mode == M_MENU) {
            textC("HERESY", sh * 0.07f, px * 5, 0.95f, 0.78f, 0.38f);
            textC("A DARK FANTASY DUNGEON CRAWL", sh * 0.07f + px * 42, px, 0.6f, 0.68f, 0.55f);
            float below = menuTop() + items.size() * ip * 12 + px * 6;
            switch (screen) {
            case S_PROFILES:
                textC("WHO ARE YOU?", sh * 0.29f, ip, 0.92f, 0.9f, 0.8f);
                if (sel < (int)profileList.size()) {
                    const Profile& p = profileList[sel];
                    std::string d = p.runActive ? std::string(className(p.runClass)) + " RUN IN PROGRESS, LEVEL " + std::to_string(p.runLevel)
                                                : "NO RUN IN PROGRESS";
                    textC(d, below, px, 0.7f, 0.85f, 0.6f);
                    textC("RENOWN " + std::to_string(p.renown) + "   RUNS " + std::to_string(p.runsStarted) + "   DEATHS " +
                              std::to_string(p.deaths) + "   KILLS " + std::to_string(p.totalKills),
                          below + px * 11, px, 0.6f, 0.6f, 0.6f);
                } else if (profileList.empty()) {
                    textC("CREATE A PROFILE TO BEGIN. YOUR PROGRESS IS KEPT UNDER YOUR NAME.", below, px, 0.65f, 0.65f, 0.6f);
                }
                break;
            case S_NEWNAME: {
                textC("WHAT IS YOUR NAME?", sh * 0.29f, ip, 0.92f, 0.9f, 0.8f);
                float bw = ip * 6 * 12 + ip * 6, bh = ip * 12;
                float bx = (sw - bw) / 2, by = sh * 0.42f;
                hudRect(bx, by, bw, bh, 0.02f, 0.02f, 0.02f, 0.85f);
                hudRect(bx, by, bw, px, 0.6f, 0.5f, 0.3f, 1);
                hudRect(bx, by + bh - px, bw, px, 0.6f, 0.5f, 0.3f, 1);
                hudRect(bx, by, px, bh, 0.6f, 0.5f, 0.3f, 1);
                hudRect(bx + bw - px, by, px, bh, 0.6f, 0.5f, 0.3f, 1);
                std::string shown = nameBuf + (((int)(time * 2.5f)) % 2 ? "_" : " ");
                text(shown, bx + ip * 3, by + ip * 2.5f, ip, 1, 0.9f, 0.6f);
                textC("LETTERS AND NUMBERS, UP TO 12", by + bh + px * 8, px, 0.6f, 0.6f, 0.6f);
                textC("ENTER TO CONFIRM   ESC TO CANCEL", by + bh + px * 19, px, 0.6f, 0.6f, 0.6f);
                if (!nameErr.empty()) textC(nameErr, by + bh + px * 32, px, 1, 0.35f, 0.3f);
            } break;
            case S_PROFILE:
                textC(prof.name, sh * 0.25f, ip * 1.4f, 0.95f, 0.85f, 0.55f);
                textC("RENOWN " + std::to_string(prof.renown) + "   RUNS " + std::to_string(prof.runsStarted) + "   WINS " +
                          std::to_string(prof.runsWon) + "   DEATHS " + std::to_string(prof.deaths),
                      sh * 0.25f + ip * 13, px, 0.65f, 0.65f, 0.6f);
                if (prof.runActive)
                    textC(std::string(className(prof.runClass)) + " RUN, LEVEL " + std::to_string(prof.runLevel) +
                              ". CONTINUING RESUMES AT THE START OF THE LEVEL.",
                          below, px, 0.7f, 0.85f, 0.6f);
                break;
            case S_CLASS: {
                textC("CHOOSE YOUR CALLING", sh * 0.29f, ip, 0.92f, 0.9f, 0.8f);
                int bi = (hoverIdx >= 0 && hoverIdx < 4) ? hoverIdx : sel;
                if (bi >= 0 && bi < 4) textC(CLASSES[bi].blurb, below, px, 0.75f, 0.8f, 0.65f);
            } break;
            case S_CONFIRM: textC(confirmText, sh * 0.40f, ip, 1, 0.6f, 0.4f); break;
            case S_DRAFT: {
                int st = std::max(0, draftStage());
                int have = (int)(st == 0 ? prof.runPrayers : st == 1 ? prof.runItems : prof.runWeapons).size();
                int of = st == 0 ? draftPrayerPicks : st == 1 ? draftItemPicks : draftWeaponPicks;
                const char* what = st == 0 ? (druid() ? "CHOOSE A RITE" : paladin() ? "CHOOSE AN OATH" : "CHOOSE A PRAYER") : st == 1 ? "CHOOSE AN ITEM" : "CHOOSE A WEAPON";
                textC(std::string(what) + "  (" + std::to_string(have + 1) + " OF " + std::to_string(of) + ")", sh * 0.29f, ip, 0.92f, 0.9f, 0.8f);
                auto& offer = draftOffer(st);
                if (sel >= 0 && sel < (int)offer.size())
                    if (const Unlockable* u = findUnlock(offer[sel])) textC(u->desc, below, px, 0.75f, 0.85f, 0.65f);
                textC(paladin() ? "ALWAYS CARRIED: LONGSWORD, SHIELD BASH AND LAY ON HANDS" : druid() ? "ALWAYS CARRIED: THORNWOOD STAFF, ROOTS AND REGROWTH" : "ALWAYS CARRIED: SCEPTER OF DAWN AND MEND",
                      below + px * 12, small, 0.55f, 0.55f, 0.55f);
            } break;
            }
        } else if (mode == M_PAUSED) {
            textC("PAUSED", sh * 0.28f, px * 3, 0.9f, 0.85f, 0.6f);
            if (hasProfile) textC("YOUR RUN IS SAVED AT THE START OF EACH LEVEL", sh * 0.28f + px * 30, px, 0.6f, 0.65f, 0.6f);
            textC("SEED " + std::to_string(prof.runSeed), sh * 0.28f + px * 42, std::max(1.0f, px - 1), 0.5f, 0.5f, 0.5f);
        } else if (mode == M_SHEET) {
            renderSheet(px, sheetKind);
        } else if (mode == M_DEAD) {
            textC("YOU HAVE FALLEN", sh * 0.25f, px * 3, 0.9f, 0.2f, 0.15f);
            textC("THE RUN IS OVER", sh * 0.25f + px * 30, ip, 0.8f, 0.7f, 0.6f);
            textC("KILLS " + std::to_string(endKills) + "   TIME " + fmtTime(endTime), sh * 0.5f, px, 0.85f, 0.85f, 0.8f);
        } else if (mode == M_WON) {
            textC("THE GRAVEYARD IS CLEANSED", sh * 0.25f, px * 3, 0.95f, 0.85f, 0.4f);
            textC("KILLS " + std::to_string(endKills) + "   TIME " + fmtTime(endTime), sh * 0.42f, px, 0.85f, 0.9f, 0.8f);
            textC("THE PORTAL LEADS INTO THE BOARDED CHAPEL... COMING NEXT", sh * 0.5f, px, 0.6f, 0.75f, 1.0f);
        }
        for (int i = 0; i < (int)items.size(); i++) {
            float x, y, w, h;
            itemRect(i, x, y, w, h);
            bool s = i == sel;
            if (s) {
                hudRect(x, y, w, h, 0.35f, 0.24f, 0.08f, 0.55f);
                hudRect(x, y, px, h, 0.95f, 0.75f, 0.35f, 1);
                hudRect(x + w - px, y, px, h, 0.95f, 0.75f, 0.35f, 1);
            }
            float r = 0.75f, g = 0.75f, b = 0.72f;
            if (!items[i].enabled) r = g = b = 0.35f;
            else if (s) { r = 1.0f; g = 0.88f; b = 0.55f; }
            text(items[i].label, x + ip * 4, y + ip * 2, ip, r, g, b);
        }
        if (mode == M_MENU)
            textC("ARROWS OR MOUSE TO CHOOSE   ENTER TO SELECT   ESC TO GO BACK", sh - px * 12, small, 0.5f, 0.5f, 0.5f);
    }

    // The character screen: who you are, what you carry, and (between levels) what you earned.
    void renderSheet(float px, SheetKind k) {
        float big = px * 2, small = std::max(1.0f, px - 1);
        float colW = std::min(sw * 0.42f, px * 150);
        float lx = sw * 0.5f - colW - px * 8, rx = sw * 0.5f + px * 8;
        if (k == SK_LIVE) { hudRect(lx - px * 6, sh * 0.14f, colW * 2 + px * 28, sh * 0.62f, 0, 0, 0, 0.75f); }
        std::string title = k == SK_DEATH ? "YOU HAVE FALLEN" : k == SK_VICTORY ? "THE RUN IS COMPLETE"
                          : k == SK_LEVEL ? lvl.name + " IS BEHIND YOU" : "CHARACTER";
        V3 tc = k == SK_DEATH ? V3(0.9f, 0.25f, 0.2f) : V3(0.95f, 0.82f, 0.45f);
        float y = sh * 0.07f;
        if (k == SK_LIVE) y = sh * 0.16f;
        textC(title, y, big, tc.x, tc.y, tc.z);
        if (k == SK_DEATH) textC("THE RUN IS OVER", y + big * 10, px, 0.8f, 0.7f, 0.6f);
        if (k == SK_VICTORY) textC("THE CHAPEL IS AT PEACE. MORE OF THE WILDS AWAIT IN TIME.", y + big * 10, px, 0.6f, 0.8f, 1.0f);
        y += big * 10 + px * 16;
        float yl = y, yr = y;
        auto head = [&](float x, float& yy, const std::string& t) { text(t, x, yy, px, 0.95f, 0.78f, 0.4f); yy += px * 11; };
        auto line = [&](float x, float& yy, const std::string& t, V3 c = V3(0.82f, 0.82f, 0.78f)) { text(t, x, yy, small, c.x, c.y, c.z); yy += small * 10; };
        // left: who you are
        head(lx, yl, hasProfile ? prof.name : std::string("PILGRIM"));
        line(lx, yl, std::string("CALLING  ") + className(prof.runClass));
        line(lx, yl, "LEVEL    " + std::to_string(curLevel) + " OF " + std::to_string(NUM_LEVELS) + "  " + lvl.name);
        line(lx, yl, "SEED     " + std::to_string(prof.runSeed), V3(0.55f, 0.55f, 0.55f));
        line(lx, yl, "HEALTH   " + std::to_string((int)std::ceil(pl.hp)) + " / " + std::to_string((int)pl.maxHp), V3(1, 0.5f, 0.45f));
        if (druid())
            line(lx, yl, std::string(FORM_NAMES[pl.form]) + "   " + thriveStage(), THORN_GREEN);
        else if (paladin())
            line(lx, yl, "ZEAL     " + std::to_string((int)pl.zeal) + " / " + std::to_string((int)ZEAL_MAX), ZEAL_GOLD);
        else
            line(lx, yl, "FAITH    " + std::to_string((int)pl.mana) + " / " + std::to_string((int)pl.maxMana), V3(0.55f, 0.75f, 1));
        line(lx, yl, "STAMINA  " + std::to_string((int)pl.stamina) + " / " + std::to_string((int)pl.maxStamina), V3(0.7f, 0.95f, 0.25f));
        yl += px * 6;
        head(lx, yl, druid() ? "RITES" : paladin() ? "OATHS" : "PRAYERS");
        for (size_t i = 0; i < slots.size(); i++) line(lx, yl, std::to_string(i + 1) + "  " + PRAYERS[slots[i]].name);
        yl += px * 6;
        head(lx, yl, "ITEMS");
        line(lx, yl, druid() ? druidAttackName() : weaponName(weapons[curWeapon]));
        for (auto& id : prof.runItems)
            if (const Unlockable* u = findUnlock(id)) line(lx, yl, std::string(u->name) + "  " + u->desc);
        for (auto& id : prof.runWeapons)
            if (const Unlockable* u = findUnlock(id)) line(lx, yl, std::string(u->name) + "  " + u->desc);
        // right: results
        if (k == SK_LIVE) {
            head(rx, yr, "THIS LEVEL");
            line(rx, yr, "KILLS    " + std::to_string(killed));
            line(rx, yr, "TIME     " + fmtTime(levelTime));
            line(rx, yr, "RENOWN   +" + std::to_string(levelRenown) + " SO FAR");
            int seen = (int)std::count_if(relics.begin(), relics.end(), [](const Relic& r) { return r.seen; });
            line(rx, yr, "RELIQUARIES FOUND  " + std::to_string(seen) + " / " + std::to_string(relics.size()));
            yr += px * 6;
            head(rx, yr, "PROFILE RENOWN  " + std::to_string(prof.renown));
            return;
        }
        head(rx, yr, "RESULTS");
        line(rx, yr, "KILLS    " + std::to_string(sheetKills));
        line(rx, yr, "TIME     " + fmtTime(sheetTime));
        line(rx, yr, "RENOWN   +" + std::to_string(sheetRenown) + "   (TOTAL " + std::to_string(prof.renown) + ")", V3(0.95f, 0.8f, 0.5f));
        line(rx, yr, "RELIQUARIES FOUND  " + std::to_string(sheetRelicsSeen) + " / " + std::to_string(relics.size()));
        yr += px * 6;
        head(rx, yr, "THE RELIQUARIES ANSWER");
        if (const Unlockable* u = findUnlock(sheetUnlocked)) {
            std::string kind = u->kind == UK_PRAYER ? (std::strcmp(u->cls, "druid") == 0 ? "RITE" : "ABILITY") : u->kind == UK_CALLING ? "CALLING"
                             : usableBy(*u, prof.runClass) ? std::string("ITEM") : std::string(className(u->cls)) + " ITEM";
            line(rx, yr, "UNLOCKED: " + std::string(u->name) + "  (" + kind + ")", V3(0.6f, 1.0f, 0.65f));
            line(rx, yr, u->desc, V3(0.7f, 0.85f, 0.7f));
            line(rx, yr, u->kind == UK_CALLING ? (sheetUnlocked == "thornwood_seed" ? "THE DRUID CAN NOW BE CHOSEN" : "THE PALADIN CAN NOW BE CHOSEN") : "IT CAN BE DRAWN INTO FUTURE LOADOUTS", V3(0.55f, 0.6f, 0.55f));
        } else {
            line(rx, yr, sheetRelicsSeen ? "NONE ANSWERED THIS TIME" : "YOU FOUND NO RELIQUARIES", V3(0.6f, 0.6f, 0.6f));
        }
        for (auto& id : sheetSealed)
            if (const Unlockable* u = findUnlock(id))
                line(rx, yr, "SEALED: " + std::string(u->name) + "  NEEDS " + std::to_string(u->minRenown) + " RENOWN", V3(0.5f, 0.5f, 0.55f));
    }

    // -------------------------------------------------------------- rendering
    void billboard(std::vector<float>& v, V3 c, float w, float h, int layer, V3 tint, float flash) {
        const Cell* cell = cellAt(c.x, c.z);
        float sky = (cell && cell->sky) ? 1.f : 0.f;
        V3 r(std::cos(pl.yaw), 0, std::sin(pl.yaw));
        V3 n(-std::sin(pl.yaw), 0, std::cos(pl.yaw));
        V3 up(0, 1, 0);
        V3 p[4] = {c - r * (w / 2) - up * (h / 2), c + r * (w / 2) - up * (h / 2), c + r * (w / 2) + up * (h / 2), c - r * (w / 2) + up * (h / 2)};
        float uv[8] = {0, 1, 1, 1, 1, 0, 0, 0};
        quad(v, p, uv, (float)layer, n, tint, flash, sky);
    }
    void glowQuad(std::vector<float>& v, V3 c, float size, V3 col, float a) {
        V3 r = camRight * (size / 2), u = camUp * (size / 2);
        V3 p[4] = {c - r - u, c + r - u, c + r + u, c - r + u};
        float uv[8] = {0, 1, 1, 1, 1, 0, 0, 0};
        const int idx[6] = {0, 1, 2, 0, 2, 3};
        for (int i : idx) {
            float d[9] = {p[i].x, p[i].y, p[i].z, uv[i * 2], uv[i * 2 + 1], col.x, col.y, col.z, a};
            v.insert(v.end(), d, d + 9);
        }
    }

    void hudRect(float x, float y, float w, float h, float r, float g, float b, float a, float u0 = 0, float v0 = 0, float u1 = 1, float v1 = 1) {
        float d[6][8] = {{x, y, u0, v0, r, g, b, a}, {x + w, y, u1, v0, r, g, b, a}, {x + w, y + h, u1, v1, r, g, b, a},
                         {x, y, u0, v0, r, g, b, a}, {x + w, y + h, u1, v1, r, g, b, a}, {x, y + h, u0, v1, r, g, b, a}};
        for (auto& q : d) hudV.insert(hudV.end(), q, q + 8);
    }
    // a HUD quad w x h with its top-left at (x, y), turned by deg around the point (ox, oy) given in the quad's own units
    void hudRectRot(float x, float y, float w, float h, float ox, float oy, float deg, float r, float g, float b, float a) {
        float c = std::cos(deg * 0.0174533f), s = std::sin(deg * 0.0174533f);
        const float lx[4] = {0, w, w, 0}, ly[4] = {0, 0, h, h}, u[4] = {0, 1, 1, 0}, v[4] = {0, 0, 1, 1};
        float px4[4], py4[4];
        for (int i = 0; i < 4; i++) {
            float dx = lx[i] - ox, dy = ly[i] - oy;
            px4[i] = x + ox + dx * c - dy * s;
            py4[i] = y + oy + dx * s + dy * c;
        }
        const int idx[6] = {0, 1, 2, 0, 2, 3};
        for (int i : idx) {
            float d[8] = {px4[i], py4[i], u[i], v[i], r, g, b, a};
            hudV.insert(hudV.end(), d, d + 8);
        }
    }
    float textW(const std::string& s, float px) { return s.size() * 6 * px - px; }
    void text(const std::string& s, float x, float y, float px, float r, float g, float b, float a = 1, bool shadow = true) {
        if (shadow) text(s, x + px, y + px, px, 0, 0, 0, a * 0.8f, false);
        float cx = x;
        for (char ch : s) {
            const Glyph* gl = findGlyph(ch);
            if (gl)
                for (int row = 0; row < 7; row++)
                    for (int col = 0; col < 5; col++)
                        if (gl->rows[row][col] == '#') hudRect(cx + col * px, y + row * px, px, px, r, g, b, a);
            cx += 6 * px;
        }
    }
    void textC(const std::string& s, float y, float px, float r, float g, float b, float a = 1) {
        text(s, (sw - textW(s, px)) / 2, y, px, r, g, b, a);
    }
    void flushHud(GLuint tex, bool additive = false) {
        if (hudV.empty()) return;
        glBlendFunc(additive ? GL_ONE : GL_SRC_ALPHA, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, tex);
        hudMesh.upload(hudV);
        hudMesh.draw();
        hudV.clear();
    }

    // Resize-aware HDR target for the post pass. On failure the scene renders
    // straight to the default framebuffer (postOk=false) and keeps working.
    void ensurePost(int w, int h) {
        if ((w == postW && h == postH && postW > 0) || w <= 0 || h <= 0) return;  // also guards a failed size (no per-frame retry)
        if (fboPost) glDeleteFramebuffers(1, &fboPost);
        if (texPost) glDeleteTextures(1, &texPost);
        if (depthPost) glDeleteRenderbuffers(1, &depthPost);
        fboPost = texPost = depthPost = 0;
        postOk = false;
        glGenFramebuffers(1, &fboPost);
        glGenTextures(1, &texPost);
        glBindTexture(GL_TEXTURE_2D, texPost);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenRenderbuffers(1, &depthPost);
        glBindRenderbuffer(GL_RENDERBUFFER, depthPost);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
        glBindFramebuffer(GL_FRAMEBUFFER, fboPost);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texPost, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthPost);
        postOk = (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
        if (!postOk) {
            SDL_Log("Post FBO incomplete; rendering without post pass");
            glDeleteFramebuffers(1, &fboPost); fboPost = 0;
            glDeleteTextures(1, &texPost); texPost = 0;
            glDeleteRenderbuffers(1, &depthPost); depthPost = 0;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        postW = w; postH = h;
    }
    void drawPost() {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, sw, sh);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_BLEND);
        glUseProgram(progPost);
        glUniform1i(glGetUniformLocation(progPost, "uScene"), 0);
        glUniform2f(glGetUniformLocation(progPost, "uRes"), (float)sw, (float)sh);
        glUniform1f(glGetUniformLocation(progPost, "uTime"), time);
        glUniform1f(glGetUniformLocation(progPost, "uExposure"), 0.55f);
        glUniform1f(glGetUniformLocation(progPost, "uHurt"), pl.hurtFlash);
        glUniform1f(glGetUniformLocation(progPost, "uHeal"), pl.healFlash);
        float hpFrac = pl.maxHp > 0 ? pl.hp / pl.maxHp : 1.0f;
        glUniform1f(glGetUniformLocation(progPost, "uLowHp"), hpFrac < 0.35f && mode == M_PLAY ? (0.35f - hpFrac) / 0.35f : 0.0f);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texPost);
        glBindVertexArray(skyVao);  // empty VAO; the triangle is generated from gl_VertexID
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glDepthMask(GL_TRUE);
    }

    void render() {
        SDL_GetWindowSizeInPixels(win, &sw, &sh);
        if (sw <= 0 || sh <= 0) return;  // minimized to 0x0: nothing to draw yet
        ensurePost(sw, sh);
        if (postOk) glBindFramebuffer(GL_FRAMEBUFFER, fboPost);
        glViewport(0, 0, sw, sh);
        V3 fog(lvl.fog[0], lvl.fog[1], lvl.fog[2]);
        V3 moonDir = norm(V3(lvl.moonDir[0], lvl.moonDir[1], lvl.moonDir[2]));
        V3 moonCol(lvl.moonCol[0], lvl.moonCol[1], lvl.moonCol[2]);
        glClearColor(fog.x, fog.y, fog.z, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        float bob = std::sin(pl.bobT) * 0.045f * pl.bobAmt;
        eye = playerEye() + V3(0, bob + pl.viewOff - pl.landDip, 0);
        camFwd = V3(std::sin(pl.yaw) * std::cos(pl.pitch), std::sin(pl.pitch), -std::cos(pl.yaw) * std::cos(pl.pitch));
        camRight = norm(cross(camFwd, V3(0, 1, 0)));
        camUp = cross(camRight, camFwd);
        if (mode == M_PLAY && shakeT > 0 && shakeDur > 0) {
            float sm = shakeAmp * (shakeT / shakeDur);
            eye += camRight * (frands() * sm) + camUp * (frands() * sm);
        }
        M4 proj = perspective(curFov * 3.14159f / 180.0f, (float)sw / std::max(1, sh), 0.05f, 100.0f);
        M4 vp = proj * lookAt(eye, eye + camFwd, V3(0, 1, 0));

        // ---- choose lights
        struct LC { V3 p, c; float r, score; };
        std::vector<LC> cand;
        for (size_t i = 0; i < staticLights.size(); i++) {
            const Light& l = staticLights[i];
            if (l.crypt >= 0 && !cryptCleared[l.crypt]) continue;  // brazier not yet lit
            float f = 1.0f;
            if (l.flicker > 0) f = 0.82f + 0.12f * std::sin(time * 13 + i * 1.7f) * std::sin(time * 7.3f + i * 2.9f) + 0.06f * std::sin(time * 23 + i);
            cand.push_back({l.p, l.c * f, l.rad, len(l.p - eye) - l.rad});
        }
        for (size_t i = 0; i < lvl.wisps.size(); i++) {
            V3 wp = wispPos(i);
            cand.push_back({wp, V3(0.35f, 0.6f, 0.75f), 6.5f, len(wp - eye) - 6.5f});
        }
        for (auto& r : relics) cand.push_back({r.pos + V3(0, 1.0f, 0), V3(0.5f, 0.42f, 0.25f), 3.0f, len(r.pos - eye) - 3});
        for (auto& d : drops) {
            V3 dp = dropPos(d), c = d.id == "dawnstone" ? HOLY * 0.5f : V3(0.5f, 0.35f, 0.75f);
            cand.push_back({dp, c, 3.0f, len(dp - eye) - 3});
        }
        for (auto& f : flashes) { float k = f.life / f.maxLife; cand.push_back({f.p, f.c * k * 1.5f, f.rad, len(f.p - eye) - f.rad - 5}); }
        for (auto& p : projs) {
            V3 c = projColor(p) * boltPower(p);
            cand.push_back({p.pos, c, p.enemy ? 4.0f + p.size * 3 : 4.5f, len(p.pos - eye) - 10});
        }
        std::sort(cand.begin(), cand.end(), [](const LC& a, const LC& b) { return a.score < b.score; });
        int nl = std::min((int)cand.size(), MAX_LIGHTS);
        float lp[MAX_LIGHTS * 4], lc[MAX_LIGHTS * 3];
        V3 amb(lvl.amb[0], lvl.amb[1], lvl.amb[2]);
        lightAtPlayer = amb * 2.0f;
        if (const Cell* pc = cellAt(eye.x, eye.z); pc && pc->sky) lightAtPlayer += moonCol * 1.2f;
        for (int i = 0; i < nl; i++) {
            lp[i * 4] = cand[i].p.x; lp[i * 4 + 1] = cand[i].p.y; lp[i * 4 + 2] = cand[i].p.z; lp[i * 4 + 3] = cand[i].r;
            lc[i * 3] = cand[i].c.x; lc[i * 3 + 1] = cand[i].c.y; lc[i * 3 + 2] = cand[i].c.z;
            float att = clampf(1 - len(cand[i].p - eye) / cand[i].r, 0, 1);
            lightAtPlayer += cand[i].c * (att * att);
        }
        lightAtPlayer = V3(clampf(lightAtPlayer.x, 0.25f, 1.3f), clampf(lightAtPlayer.y, 0.25f, 1.3f), clampf(lightAtPlayer.z, 0.25f, 1.3f));

        // ---- sky
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_BLEND);
        glUseProgram(progSky);
        {
            float ty = std::tan(curFov * 3.14159f / 360.0f);
            glUniform3f(glGetUniformLocation(progSky, "uF"), camFwd.x, camFwd.y, camFwd.z);
            glUniform3f(glGetUniformLocation(progSky, "uR"), camRight.x, camRight.y, camRight.z);
            glUniform3f(glGetUniformLocation(progSky, "uU"), camUp.x, camUp.y, camUp.z);
            glUniform2f(glGetUniformLocation(progSky, "uTan"), ty * sw / std::max(1, sh), ty);
            glUniform3f(glGetUniformLocation(progSky, "uMoon"), moonDir.x, moonDir.y, moonDir.z);
            glUniform1f(glGetUniformLocation(progSky, "uTime"), time);
            glUniform3f(glGetUniformLocation(progSky, "uHorizon"), fog.x, fog.y, fog.z);
            glUniform3f(glGetUniformLocation(progSky, "uZenith"), 0.008f, 0.01f, 0.025f);
            glBindVertexArray(skyVao);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }

        // ---- world
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glUseProgram(progWorld);
        glUniformMatrix4fv(glGetUniformLocation(progWorld, "uVP"), 1, GL_FALSE, vp.m);
        glUniform3f(glGetUniformLocation(progWorld, "uEye"), eye.x, eye.y, eye.z);
        glUniform1i(glGetUniformLocation(progWorld, "uNL"), nl);
        if (nl) {
            glUniform4fv(glGetUniformLocation(progWorld, "uLP"), nl, lp);
            glUniform3fv(glGetUniformLocation(progWorld, "uLC"), nl, lc);
        }
        glUniform3f(glGetUniformLocation(progWorld, "uAmb"), amb.x, amb.y, amb.z);
        glUniform3f(glGetUniformLocation(progWorld, "uFog"), fog.x, fog.y, fog.z);
        glUniform1f(glGetUniformLocation(progWorld, "uFogD"), lvl.fogD);
        glUniform3f(glGetUniformLocation(progWorld, "uMoonDir"), moonDir.x, moonDir.y, moonDir.z);
        glUniform3f(glGetUniformLocation(progWorld, "uMoonCol"), moonCol.x, moonCol.y, moonCol.z);
        glUniform1f(glGetUniformLocation(progWorld, "uTime"), time);
        glUniform1f(glGetUniformLocation(progWorld, "uWater"), (float)L_WATER);
        glUniform1i(glGetUniformLocation(progWorld, "uAlb"), 0);
        glUniform1i(glGetUniformLocation(progWorld, "uEmi"), 1);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, texAlb);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D_ARRAY, texEmi);
        worldMesh.draw();

        // ---- dynamic lit geometry: decorations, gargoyles, boss, debris
        dynV.clear();
        for (auto& d : decor) billboard(dynV, d.pos, d.w, d.h, d.layer, V3(1, 1, 1), 0);
        for (auto& g : gargs) {
            if (g.st == G_DEAD) continue;
            int layer = L_G_UP;
            V3 tint = g.spitter ? V3(1.0f, 0.82f, 0.78f) : V3(1, 1, 1);
            switch (g.st) {
            case G_PERCH: layer = L_G_PERCH; break;
            case G_WAKE: layer = (std::sin(g.animT * 18) > 0) ? L_G_UP : L_G_PERCH; break;
            case G_ATTACK: layer = L_G_ATK; break;
            case G_HURT: layer = L_G_DOWN; break;
            case G_DYING: layer = L_G_PERCH; tint = V3(0.7f, 0.7f, 0.7f); break;
            default: layer = std::sin(g.animT * 14 + g.seed) > 0 ? L_G_UP : L_G_DOWN; break;
            }
            if (g.spitAnim > 0) layer = L_G_ATK;
            billboard(dynV, g.pos, 1.5f, 1.5f, layer, tint, g.flash * 0.7f);
        }
        if (boss.st != B_NONE && boss.st != B_DEAD) {
            int layer = (std::sin(boss.animDist * 2.6f) > 0) ? L_IMP_WALK1 : L_IMP_WALK2;
            float sink = 0, flash = boss.flash * 0.7f;
            V3 tint(1, 1, 1);
            if (boss.st == B_RISE) { sink = boss.t / 1.6f * 2.3f; flash = std::max(flash, boss.t / 1.6f); }
            if (boss.st == B_ATTACK) layer = L_IMP_ATK;
            if (boss.st == B_CAST) layer = L_IMP_CAST;
            if (boss.st == B_DYING) { sink = (1 - boss.t / 1.8f) * 2.3f; tint = V3(0.6f, 0.35f, 0.3f); layer = L_IMP_CAST; }
            billboard(dynV, boss.pos + V3(0, 1.1f - sink, 0), 2.2f, 2.2f, layer, tint, flash);
        }
        if (abbess.st != A_NONE && abbess.st != A_DEAD) {
            const bool ph2 = abbess.phase == 2;
            const bool step = std::sin(abbess.animDist * 3.0f) > 0;
            int layer = ph2 ? (step ? L_ABC_1 : L_ABC_2) : (step ? L_ABB_1 : L_ABB_2);
            float sink = 0, flash = abbess.flash * 0.7f;
            V3 tint(1, 1, 1);
            switch (abbess.st) {
            case A_APPEAR: sink = abbess.t / 2.0f * 2.3f; flash = std::max(flash, abbess.t / 2.0f); break;
            case A_STAFF: layer = L_ABB_ATK; break;
            case A_CURSE: layer = L_ABB_CAST; break;
            case A_FIRE: case A_CLAW: layer = L_ABC_FIRE; break;
            case A_BREATH: layer = L_ABC_BREATH; break;
            case A_MORPH: {
                // first half: the Abbess flashes and sinks a little; then The Abcess rises out of her
                float ms = 2.4f - abbess.t;
                if (ms < 1.2f) {
                    layer = L_ABB_1;
                    flash = (std::sin(ms * 28) > 0) ? 0.9f : 0.2f;
                    sink = 0.3f * ms / 1.2f;
                } else {
                    float k = (ms - 1.2f) / 1.2f;
                    layer = L_ABC_1;
                    sink = 1.2f * (1 - k);
                    flash = 0.8f * (1 - k);
                }
            } break;
            case A_DYING: layer = L_ABC_1; sink = (1 - abbess.t / 2.0f) * 2.3f; tint = V3(0.5f, 0.6f, 0.45f); break;
            default: break;
            }
            billboard(dynV, abbess.pos + V3(0, 1.15f - sink, 0), 2.3f, 2.3f, layer, tint, flash);
        }
        for (auto& u : undead) {
            if (u.st == U_DEAD) continue;
            int base = L_ACO_1 + u.type * 3;
            int layer = base + ((std::sin(u.animDist * 3.0f + u.seed) > 0) ? 0 : 1);
            V3 tint(1, 1, 1);
            float sink = 0;
            if (u.st == U_ATTACK) layer = base + 2;
            if (u.st == U_DORMANT) { layer = base; tint = V3(0.7f, 0.7f, 0.7f); sink = 0.25f; }  // bowed in prayer
            if (u.st == U_RISE) sink = 0.25f * (u.t / 0.8f);
            if (u.st == U_DYING) { sink = (1 - u.t) * 1.9f; tint = V3(0.5f, 0.45f, 0.4f); }
            billboard(dynV, u.pos + V3(0, 0.95f - sink, 0), 1.9f, 1.9f, layer, tint, u.flash * 0.7f);
        }
        for (auto& r : relics) billboard(dynV, r.pos + V3(0, 0.65f, 0), 1.0f, 1.3f, L_RELIQUARY, V3(1, 1, 1), 0);
        for (auto& d : drops) billboard(dynV, dropPos(d), 0.6f, 0.8f, L_RELIQUARY, d.id == "dawnstone" ? V3(1.0f, 0.9f, 0.6f) : V3(0.8f, 0.6f, 1.0f), 0);
        for (auto& p : parts)
            if (p.lit) billboard(dynV, p.p, p.size, p.size, L_STONE, p.col, 0);
        dynMesh.upload(dynV);
        dynMesh.draw();

        // ---- additive glows
        glowV.clear();
        for (auto& p : projs) {
            if (p.enemy) { glowQuad(glowV, p.pos, p.size, projColor(p), 1); glowQuad(glowV, p.pos, p.size * 0.45f, projColor(p) * 0.5f + V3(0.5f, 0.45f, 0.4f), 1); }
            else if (p.kind == 3) glowQuad(glowV, p.pos, p.size, THORN_GREEN, 1);
            else {  // a scepter bolt shrinks and dims as its power falls off
                float k = boltPower(p);
                glowQuad(glowV, p.pos, 0.5f * (0.4f + 0.6f * k), HOLY * (0.3f + 0.7f * k), 1);
                glowQuad(glowV, p.pos, 0.2f * (0.4f + 0.6f * k), V3(1, 0.97f, 0.85f) * k, 1);
            }
        }
        for (auto& z : zaps) {  // Staff of the Abbess lightning (purple) and the Avenger's Shield arcs (gold)
            float k = std::max(0.0f, z.life / 0.15f);
            glowQuad(glowV, z.p, 0.22f, z.col, k);
            glowQuad(glowV, z.p, 0.07f, V3(1, 0.95f, 1), k);
        }
        if (pl.consecT > 0) {  // CONSECRATE: a gold ring at our feet, brighter while it lasts
            float k = std::min(1.0f, pl.consecT) * (0.75f + 0.25f * std::sin(time * 4));
            for (int i = 0; i < 24; i++) {
                float a = i / 24.0f * 6.2831853f;
                glowQuad(glowV, pl.consecC + V3(std::cos(a) * CONSECRATE_R, 0.15f, std::sin(a) * CONSECRATE_R), 0.9f, ZEAL_GOLD, k);
            }
            glowQuad(glowV, pl.consecC + V3(0, 0.15f, 0), 1.2f, ZEAL_GOLD, k * 0.3f);
        }
        for (auto& p : parts) {
            if (p.lit) continue;
            float k = p.life / p.maxLife;
            glowQuad(glowV, p.p, p.size * (p.grav ? 1.0f : (1.5f - k * 0.5f)), p.col, k);
        }
        for (auto& d : decor) {
            float f = 0.85f + 0.15f * std::sin(time * 9 + d.pos.x);
            if (d.layer == L_BRAZIER) glowQuad(glowV, d.pos + V3(0, 0.35f, 0), 1.6f, V3(0.5f, 0.25f, 0.08f), f);
            if (d.layer == L_SHROOM) glowQuad(glowV, d.pos, 1.0f, V3(0.08f, 0.22f, 0.3f), 1);
            if (d.layer == L_CANDLES) glowQuad(glowV, d.pos + V3(0, 0.15f, 0), 0.9f, V3(0.35f, 0.2f, 0.06f), f);
        }
        for (auto& r : relics) {
            const Unlockable* u = findUnlock(r.item);
            V3 c = !u ? HOLY : u->kind == UK_PRAYER ? HOLY : (usableBy(*u, "priest") ? V3(0.5f, 0.7f, 1.0f) : V3(0.4f, 1.0f, 0.45f));
            glowQuad(glowV, r.pos + V3(0, 0.95f + 0.05f * std::sin(time * 2), 0), 0.9f, c * 0.6f, 0.8f + 0.2f * std::sin(time * 3));
        }
        for (auto& d : drops) {
            V3 c = d.id == "dawnstone" ? HOLY : ZAP;
            glowQuad(glowV, dropPos(d), 1.1f, c * 0.6f, 0.75f + 0.25f * std::sin(time * 3 + d.bob));
        }
        for (auto& c : clouds) {
            float k = std::min(1.0f, c.life) * std::min(1.0f, (c.maxLife - c.life) * 2);
            for (int i = 0; i < 5; i++) {
                float a = time * 0.4f + i * 1.256f;
                glowQuad(glowV, c.p + V3(std::cos(a) * 0.7f, 0.15f * std::sin(time + i), std::sin(a) * 0.7f), 1.8f, V3(0.12f, 0.3f, 0.06f), k);
            }
        }
        for (size_t i = 0; i < lvl.wisps.size(); i++) {
            V3 wp = wispPos(i);
            glowQuad(glowV, wp, 0.7f, V3(0.25f, 0.5f, 0.65f), 0.9f);
            glowQuad(glowV, wp, 0.22f, V3(0.8f, 0.95f, 1.0f), 1);
        }
        if (portalOpen) {
            V3 pc = portalCenter();
            float pulse = 0.85f + 0.15f * std::sin(time * 3);
            glowQuad(glowV, pc, 3.4f * pulse, V3(0.35f, 0.2f, 0.6f), 1);
            glowQuad(glowV, pc, 2.2f, V3(0.6f, 0.4f, 0.9f), pulse);
            glowQuad(glowV, pc, 1.1f, V3(1.0f, 0.9f, 0.7f), 1);
        }
        for (auto& g : gargs)
            if (g.st == G_FLY || g.st == G_ATTACK || g.st == G_HURT || g.st == G_WAKE)
                glowQuad(glowV, g.pos + V3(0, 0.27f, 0) - camFwd * 0.05f, 0.5f, V3(0.6f, 0.25f, 0.05f), 0.6f);
        // brief HP pips over freshly-hit foes (4 segments; bosses use the HUD bar)
        auto hpPips = [&](V3 base, float frac, float pipT) {
            if (pipT <= 0 || frac <= 0) return;
            float a = std::min(1.0f, pipT) * 0.9f;
            int lit = (int)std::ceil(frac * 4.0f);
            for (int i = 0; i < 4; i++)
                glowQuad(glowV, base + camRight * ((i - 1.5f) * 0.16f), 0.11f,
                         i < lit ? V3(0.85f, 0.30f, 0.18f) : V3(0.25f, 0.22f, 0.20f), a);
        };
        for (auto& g : gargs)
            if (g.st != G_DEAD && g.st != G_DYING && g.st != G_PERCH)
                hpPips(g.pos + V3(0, 1.15f, 0), (float)g.hp / (g.spitter ? 3.0f : (float)GARG_HP), g.pipT);
        for (auto& u : undead)
            if (u.alive() && u.st != U_DORMANT)
                hpPips(u.pos + V3(0, 2.05f, 0), (float)u.hp / (u.type == U_ACOLYTE ? 5.0f : u.type == U_DEACON ? 6.0f : 8.0f), u.pipT);
        if (abbess.st == A_CURSE || abbess.st == A_FIRE || abbess.st == A_CLAW || abbess.st == A_BREATH || abbess.st == A_MORPH) {
            V3 r(std::cos(pl.yaw), 0, std::sin(pl.yaw));
            if (abbess.st == A_CURSE) glowQuad(glowV, abbess.pos + V3(0, 1.9f, 0) - r * 0.55f, 1.2f, V3(0.7f, 0.3f, 1.0f), 0.9f);
            if (abbess.st == A_FIRE || abbess.st == A_CLAW) {
                glowQuad(glowV, abbess.pos + V3(0, 1.5f, 0) - r * 0.6f, 1.0f, V3(1.0f, 0.5f, 0.1f), 0.9f);
                glowQuad(glowV, abbess.pos + V3(0, 1.5f, 0) + r * 0.6f, 1.0f, V3(1.0f, 0.5f, 0.1f), 0.9f);
            }
            if (abbess.st == A_BREATH) glowQuad(glowV, abbess.pos + V3(0, 1.55f, 0) + abbess.facing * 0.5f, 0.9f, V3(0.3f, 1.0f, 0.2f), 0.9f);
            if (abbess.st == A_MORPH) glowQuad(glowV, abbess.pos + V3(0, 1.2f, 0), 2.0f, V3(0.2f, 0.5f, 0.1f), 0.6f);
        }
        if (boss.st == B_CAST || boss.st == B_CHASE || boss.st == B_ATTACK) {
            V3 r(std::cos(pl.yaw), 0, std::sin(pl.yaw));
            if (boss.st == B_CAST) glowQuad(glowV, boss.pos + V3(0, 1.75f, 0) - r * 0.55f, 1.2f, V3(1.0f, 0.5f, 0.1f), 0.9f);
            glowQuad(glowV, boss.pos + V3(0, 1.48f, 0) - camFwd * 0.1f, 0.5f, V3(0.6f, 0.5f, 0.1f), 0.5f);
        }
        if (!glowV.empty()) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE, GL_ONE);
            glDepthMask(GL_FALSE);
            glUseProgram(progGlow);
            glUniformMatrix4fv(glGetUniformLocation(progGlow, "uVP"), 1, GL_FALSE, vp.m);
            glUniform1i(glGetUniformLocation(progGlow, "uTex"), 0);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, texGlow);
            glowMesh.upload(glowV);
            glowMesh.draw();
            glDepthMask(GL_TRUE);
        }

        if (postOk) drawPost();
        renderHud();
    }

    void renderHud() {
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glUseProgram(progHud);
        M4 o = ortho(0, (float)sw, (float)sh, 0);
        glUniformMatrix4fv(glGetUniformLocation(progHud, "uP"), 1, GL_FALSE, o.m);
        glUniform1i(glGetUniformLocation(progHud, "uTex"), 0);
        glUniform1i(glGetUniformLocation(progHud, "uEm"), 1);
        glUniform1i(glGetUniformLocation(progHud, "uUseEm"), 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, texWhite);
        float px = hudPx();
        if (mode == M_MENU) {
            renderMenu(px);
            flushHud(texWhite);
            return;
        }

        // ---- wand
        if (mode != M_DEAD && druid()) {
            bool claw = pl.form == FORM_WOLF || pl.form == FORM_BEAR;
            GLuint texture = pl.form == FORM_WOLF ? texWolfPaw : pl.form == FORM_BEAR ? texBearPaw : texThornwood;
            float size = sh * 0.58f;
            float x = sw * 0.47f + std::sin(pl.bobT * 0.5f) * 10 * pl.bobAmt;
            float y = sh - size * 0.86f + pl.landDip * size * 0.3f;
            if (claw) {
                x -= pl.kick * size * 0.14f;
                y -= pl.kick * size * 0.14f;
            } else {
                y += (pl.kick * 0.05f + pl.castAnim * 0.12f) * size;
            }
            glUniform3f(glGetUniformLocation(progHud, "uTint"), lightAtPlayer.x, lightAtPlayer.y, lightAtPlayer.z);
            hudRect(x, y, size, size, 1, 1, 1, 1);
            flushHud(texture);
            if (!claw) {
                float glow = size * (0.13f + pl.kick * 0.11f);
                hudRect(x + size * 62 / 128 - glow / 2, y + size * 36 / 128 - glow / 2,
                        glow, glow, THORN_GREEN.x, THORN_GREEN.y, THORN_GREEN.z, 0.55f);
                flushHud(texGlow, true);
            }
        }
        if (mode != M_DEAD && !paladin() && !druid()) {
            float S = sh * 0.6f;
            float bx = std::sin(pl.bobT * 0.5f) * 14 * pl.bobAmt * (sh / 800.0f);
            float by = std::fabs(std::cos(pl.bobT * 0.5f)) * 12 * pl.bobAmt * (sh / 800.0f);
            float x = sw * 0.5f - S * 0.06f + bx;
            float y = sh - S * 0.9f + by + pl.kick * S * 0.05f + pl.castAnim * S * 0.12f + pl.landDip * S * 0.3f;
            glUniform1i(glGetUniformLocation(progHud, "uUseEm"), 1);
            glUniform3f(glGetUniformLocation(progHud, "uTint"), lightAtPlayer.x, lightAtPlayer.y, lightAtPlayer.z);
            glActiveTexture(GL_TEXTURE1);
            bool staff = weapons[curWeapon] == 1;
            glBindTexture(GL_TEXTURE_2D, staff ? texStaffEm : texWandEm);
            hudRect(x, y, S, S, 1, 1, 1, 1);
            flushHud(staff ? texStaff : texWand);
            glUniform1i(glGetUniformLocation(progHud, "uUseEm"), 0);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, texWhite);
            float tx = x + S * 62 / 128, ty = y + S * 36 / 128;
            float g = 0.35f + pl.kick * 1.2f + 0.08f * std::sin(time * 4);
            float gs = S * (0.22f + pl.kick * 0.25f);
            V3 gc = staff ? ZAP : HOLY;
            hudRect(tx - gs / 2, ty - gs / 2, gs, gs, gc.x * g, gc.y * g, gc.z * g, 1);
            if (pl.castAnim > 0) {
                float hs = S * (0.5f + (1 - pl.castAnim) * 0.6f);
                hudRect(tx - hs / 2, ty - hs / 2, hs, hs, 0.3f * pl.castAnim, 0.9f * pl.castAnim, 0.4f * pl.castAnim, 1);
            }
            flushHud(texGlow, true);
        }

        // ---- paladin: the shield (bottom left; raised, larger and more central while blocking) and the longsword (bottom right)
        if (mode != M_DEAD && paladin()) {
            float bx = std::sin(pl.bobT * 0.5f) * 14 * pl.bobAmt * (sh / 800.0f);
            float by = std::fabs(std::cos(pl.bobT * 0.5f)) * 12 * pl.bobAmt * (sh / 800.0f);
            glUniform1i(glGetUniformLocation(progHud, "uUseEm"), 1);
            glUniform3f(glGetUniformLocation(progHud, "uTint"), lightAtPlayer.x, lightAtPlayer.y, lightAtPlayer.z);
            float k = pl.blockAmt;
            float SS = lerpf(sh * 0.5f, sh * 0.78f, k);
            float px0 = hudPx();
            float shx = lerpf(px0 * 34, sw * 0.5f - SS * 0.5f, k) + bx, shy = lerpf(sh - SS * 0.92f, sh - SS * 0.85f, k) + by;
            bool up = k > 0.5f;
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, up ? texShieldUpEm : texShieldEm);
            hudRect(shx, shy, SS, SS, 1, 1, 1, 1);
            flushHud(up ? texShieldUp : texShield);
            // the sword: its grip is the pivot at the bottom right, swung by swingAng()
            float SW = sh * 0.62f;
            float gx = sw * 0.86f + bx, gy = sh * 0.99f + by;
            float ox = SW * 0.78f, oy = SW * 0.93f;
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, texPalSwordEm);
            hudRectRot(gx - ox, gy - oy, SW, SW, ox, oy, swingAng(), 1, 1, 1, 1);
            flushHud(texPalSword);
            glUniform1i(glGetUniformLocation(progHud, "uUseEm"), 0);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, texWhite);
        }

        // ---- screen tints (hurt/heal edge tints live in the post pass now;
        // the parry flash stays HUD-space so it snaps against the world).
        // FBO fallback keeps the flat quads so damage feedback survives postOk=false.
        if (!postOk && pl.hurtFlash > 0) hudRect(0, 0, (float)sw, (float)sh, 0.7f, 0.0f, 0.0f, pl.hurtFlash * 0.4f);
        if (!postOk && pl.healFlash > 0) hudRect(0, 0, (float)sw, (float)sh, 0.2f, 0.9f, 0.3f, pl.healFlash * 0.22f);
        if (pl.parryFlash > 0) hudRect(0, 0, (float)sw, (float)sh, 1.0f, 0.97f, 0.8f, pl.parryFlash * 0.3f);
        const Cell* c = cellAt(eye.x, eye.z);
        if (c && c->water && eye.y < c->floor + 0.05f) hudRect(0, 0, (float)sw, (float)sh, 0.05f, 0.25f, 0.3f, 0.35f);

        // ---- crosshair (+ hitmarker ticks on a fresh hit)
        if (mode == M_PLAY) {
            float cx = sw / 2.0f, cy = sh / 2.0f, s = px;
            hudRect(cx - s * 4, cy - s / 2, s * 2.5f, s, 0.8f, 1, 0.8f, 0.8f);
            hudRect(cx + s * 1.5f, cy - s / 2, s * 2.5f, s, 0.8f, 1, 0.8f, 0.8f);
            hudRect(cx - s / 2, cy - s * 4, s, s * 2.5f, 0.8f, 1, 0.8f, 0.8f);
            hudRect(cx - s / 2, cy + s * 1.5f, s, s * 2.5f, 0.8f, 1, 0.8f, 0.8f);
            if (hitmarkT > 0) {
                float a = hitmarkT / 0.12f, o = s * (4.5f + (1.0f - a) * 3.0f), t = s * 2.2f;
                float cr = 1.0f, cg = 0.82f, cb = 0.38f;
                hudRect(cx - o - t, cy - o - s, t, s, cr, cg, cb, a);
                hudRect(cx + o, cy - o - s, t, s, cr, cg, cb, a);
                hudRect(cx - o - t, cy + o, t, s, cr, cg, cb, a);
                hudRect(cx + o, cy + o, t, s, cr, cg, cb, a);
            }
        }

        // ---- status bars (bottom left)
        float m = px * 6;
        float bw = px * 70, bh = px * 6;
        float y0 = sh - m - px * 81;  // three bars stacked, ending above the prayer slots
        {                              // status tags above the HEALTH label
            float tx = m, ty = y0 - px * 12;
            auto tag = [&](const std::string& t, float cr, float cg, float cb) { text(t, tx, ty, px, cr, cg, cb); tx += textW(t, px) + px * 5; };
            if (pl.burnT > 0) tag("BURN " + std::to_string((int)std::ceil(pl.burnT)), 1.0f, 0.55f, 0.15f);
            if (pl.poisonT > 0) tag("POISON " + std::to_string((int)std::ceil(pl.poisonT)), 0.45f, 0.95f, 0.3f);
            if (pl.silenceT > 0) tag("SILENCED", 0.8f, 0.85f, 1.0f);
            if (pl.frailtyT > 0) tag("FRAIL", 0.9f, 0.75f, 0.5f);
            if (pl.rotT > 0) tag("ROT", 0.7f, 0.4f, 0.9f);
            if (pl.barkT > 0) tag("BARK WARD", 0.65f, 0.95f, 0.5f);
            if (pl.wolfSurge > 0) tag("WOLF SURGE", 0.85f, 0.95f, 0.4f);
            if (pl.blockBreakT > 0) tag("GUARD BROKEN", 1.0f, 0.7f, 0.3f);
        }
        hudRect(m - px * 3, y0 - px * 3, bw + px * 30, px * 64, 0, 0, 0, 0.45f);  // backing panel keeps the bars readable over the viewmodel
        text("HEALTH", m, y0, px, 0.9f, 0.85f, 0.75f);
        hudRect(m, y0 + px * 9, bw + px * 2, bh + px * 2, 0.05f, 0.03f, 0.03f, 0.8f);
        hudRect(m + px, y0 + px * 10, bw * pl.hp / pl.maxHp, bh, 0.62f, 0.14f, 0.11f, 1);
        text(std::to_string((int)std::ceil(pl.hp)), m + bw + px * 6, y0 + px * 9, px, 0.85f, 0.45f, 0.38f);
        float y1 = y0 + px * 20;
        bool zealBar = paladin();
        if (druid()) {
            std::string label = pl.form == FORM_HUMAN ? "HUMAN" : std::string(FORM_NAMES[pl.form]) + " " + thriveStage();
            text(label, m, y1, px, THORN_GREEN.x, THORN_GREEN.y, THORN_GREEN.z);
            hudRect(m, y1 + px * 9, bw + px * 2, bh + px * 2, 0.03f, 0.06f, 0.02f, 0.8f);
            hudRect(m + px, y1 + px * 10, bw * std::min(pl.thrive / solsticeEnd(), 1.0f), bh, 0.40f, 0.68f, 0.28f, 1);
            for (float stage : {8.0f, 16.0f})
                hudRect(m + px + bw * stage / solsticeEnd(), y1 + px * 9, px * 0.5f, bh + 2 * px, 1, 1, 1, 0.65f);
        } else if (zealBar) {
            text("ZEAL", m, y1, px, 1.0f, 0.62f, 0.2f);
            hudRect(m, y1 + px * 9, bw + px * 2, bh + px * 2, 0.06f, 0.03f, 0.01f, 0.8f);
            hudRect(m + px, y1 + px * 10, bw * pl.zeal / ZEAL_MAX, bh, 0.85f, 0.55f, 0.18f, 1);
        } else {
            text("FAITH", m, y1, px, 0.62f, 0.70f, 0.78f);
            hudRect(m, y1 + px * 9, bw + px * 2, bh + px * 2, 0.03f, 0.03f, 0.06f, 0.8f);
            hudRect(m + px, y1 + px * 10, bw * pl.mana / pl.maxMana, bh, 0.35f, 0.45f, 0.58f, 1);
        }
        if (!druid()) {
            if (!slots.empty()) hudRect(m + px + bw * PRAYERS[slots[selSlot]].cost / barMax(), y1 + px * 9, px * 0.5f, bh + px * 2, 1, 1, 1, 0.5f);
            text(std::to_string((int)barRes()), m + bw + px * 6, y1 + px * 9, px, zealBar ? 0.9f : 0.55f, 0.68f, zealBar ? 0.4f : 0.75f);
        }
        float y2 = y1 + px * 20;
        float pulse = 0.5f + 0.5f * std::sin(time * 10);
        V3 sc = pl.exhausted ? V3(0.9f, 0.12f + 0.15f * pulse, 0.1f) : V3(0.52f, 0.60f, 0.28f);
        text("STAMINA", m, y2, px, 0.70f, 0.75f, 0.45f);
        hudRect(m, y2 + px * 9, bw + px * 2, bh + px * 2, 0.05f, 0.06f, 0.02f, 0.8f);
        hudRect(m + px, y2 + px * 10, bw * pl.stamina / pl.maxStamina, bh, sc.x, sc.y, sc.z, 1);
        text(std::to_string((int)pl.stamina), m + bw + px * 6, y2 + px * 9, px, 0.65f, 0.72f, 0.45f);

        // ---- prayer slots (bottom center): keys 1-4, Q/E or wheel select, right-click casts selected.
        // Only occupied slots are drawn (no "?" placeholders); width follows the loadout.
        float slot = px * 20, gap = px * 4;
        int nSlots = (int)slots.size();
        float sx = (sw - (slot * nSlots + gap * std::max(0, nSlots - 1))) / 2, sy = sh - m - slot;
        for (int i = 0; i < nSlots; i++) {
            float x = sx + i * (slot + gap);
            bool selected = i == selSlot;
            V3 fr = selected ? V3(0.95f, 0.78f, 0.35f) : V3(0.4f, 0.35f, 0.25f);
            hudRect(x, sy, slot, slot, 0.02f, 0.03f, 0.02f, 0.75f);
            hudRect(x, sy, slot, px, fr.x, fr.y, fr.z, 1);
            hudRect(x, sy + slot - px, slot, px, fr.x, fr.y, fr.z, 1);
            hudRect(x, sy, px, slot, fr.x, fr.y, fr.z, 1);
            hudRect(x + slot - px, sy, px, slot, fr.x, fr.y, fr.z, 1);
            int id = slots[i];
            if (druid() && prayerCd[id] > 0) {
                text(std::to_string((int)std::ceil(prayerCd[id])), x + slot - px * 7, sy + px * 2, px * 0.5f,
                     0.85f, 0.9f, 0.72f, 1, false);
            }
            bool ready = resFor(id) >= PRAYERS[id].cost && prayerCd[id] <= 0;
            float k = ready ? 1.0f : 0.35f;
            float cx = x + slot / 2, cy = sy + slot / 2 - px;
            prayerIcon(id, cx, cy, px, k);
            text(std::to_string(i + 1), x + px * 2, sy + px * 2, px * 0.5f, 1, 1, 0.8f, 1, false);
            std::string nm = PRAYERS[id].name;  // first word, trimmed to fit the slot
            nm = nm.substr(0, nm.find(' '));
            size_t fit = (size_t)std::max(1.0f, (slot - px) / (6 * px * 0.5f));
            if (nm.size() > fit) nm.resize(fit);
            text(nm, x + (slot - textW(nm, px * 0.5f)) / 2, sy + slot - px * 5, px * 0.5f, 0.8f * k + 0.2f, 1 * k, 0.8f * k, 1, false);
        }
        if (!weapons.empty()) {  // the current weapon, above the prayer slots (R or the wheel switches it)
            std::string wn = druid() ? druidAttackName() : weaponName(weapons[curWeapon]);
            text(wn, (sw - textW(wn, px * 0.5f)) / 2, sy - px * 7, px * 0.5f, 1, 0.85f, 0.55f, 0.9f, false);
        }
        if (pl.aegisT > 0) {  // golden border while Aegis holds
            float a = std::min(1.0f, pl.aegisT) * 0.35f;
            hudRect(0, 0, (float)sw, px * 3, HOLY.x, HOLY.y, HOLY.z, a);
            hudRect(0, sh - px * 3, (float)sw, px * 3, HOLY.x, HOLY.y, HOLY.z, a);
            hudRect(0, 0, px * 3, (float)sh, HOLY.x, HOLY.y, HOLY.z, a);
            hudRect(sw - px * 3, 0, px * 3, (float)sh, HOLY.x, HOLY.y, HOLY.z, a);
        }

        {  // status edge tints: flickering orange while burning, green while poisoned
            auto edges = [&](float cr, float cg, float cb, float a) {
                hudRect(0, 0, (float)sw, px * 3, cr, cg, cb, a);
                hudRect(0, sh - px * 3, (float)sw, px * 3, cr, cg, cb, a);
                hudRect(0, 0, px * 3, (float)sh, cr, cg, cb, a);
                hudRect(sw - px * 3, 0, px * 3, (float)sh, cr, cg, cb, a);
            };
            if (pl.burnT > 0) edges(1.0f, 0.45f, 0.1f, 0.22f + 0.13f * (0.5f + 0.5f * std::sin(time * 21.0f)));
            if (pl.poisonT > 0) edges(0.3f, 0.9f, 0.25f, 0.2f + 0.05f * std::sin(time * 3.0f));
        }

        // ---- gargoyle counter (top right)
        {
            int n = cryptsCleansed(), nc = (int)cryptCleared.size();
            int fallen = (int)std::count_if(undead.begin(), undead.end(), [](const Undead& u) { return u.alive(); });
            std::string s = portalOpen ? "ENTER THE PORTAL"
                          : lvl.number == Z_CHAPEL ? "FALLEN PRIESTS: " + std::to_string(fallen)
                          : lvl.slayAll ? "FOES REMAINING: " + std::to_string(livingEnemies())
                          : (n < nc ? "CRYPTS CLEANSED: " + std::to_string(n) + "/" + std::to_string(nc) : "SLAY THE CHAMPION");
            bool good = portalOpen;
            text(s, sw - m - textW(s, px), m, px, good ? 0.6f : 0.95f, good ? 0.8f : 0.6f, good ? 1.0f : 0.4f);
        }
        if (boss.st != B_NONE && boss.st != B_DEAD) {
            float bw2 = px * 110, bh2 = px * 5;
            float bx = (sw - bw2) / 2, by = m + px * 10;
            textC("IMP CHAMPION", m, px, 1.0f, 0.55f, 0.3f);
            hudRect(bx - px, by - px, bw2 + px * 2, bh2 + px * 2, 0.05f, 0.02f, 0.02f, 0.85f);
            float k = (float)boss.hp / BOSS_HP;
            if (boss.st == B_RISE) k = 1 - boss.t / 1.6f;
            hudRect(bx, by, bw2 * k, bh2, 0.85f, 0.25f + 0.2f * boss.flash, 0.05f, 1);
        }
        if (abbess.st != A_NONE && abbess.st != A_DEAD) {
            float bw2 = px * 110, bh2 = px * 5;
            float bx = (sw - bw2) / 2, by = m + px * 10;
            bool ph2 = abbess.phase == 2 || abbess.st == A_MORPH;
            textC(ph2 ? "THE ABCESS" : "OUR LADY ABBESS", m, px, 1.0f, ph2 ? 0.55f : 0.7f, ph2 ? 0.9f : 0.4f, ph2 ? 0.3f : 1.0f);
            hudRect(bx - px, by - px, bw2 + px * 2, bh2 + px * 2, 0.05f, 0.02f, 0.02f, 0.85f);
            float k = (float)abbess.hp / abbess.maxHp;
            if (abbess.st == A_APPEAR) k = 1 - abbess.t / 2.0f;
            if (abbess.st == A_MORPH) k = 1 - abbess.t / 2.4f;
            hudRect(bx, by, bw2 * k, bh2, ph2 ? 0.4f : 0.6f, ph2 ? 0.85f : 0.3f, ph2 ? 0.2f : 0.95f, 1);
            // phase pips: two squares above the bar, filled to the current phase
            for (int i = 0; i < 2; i++) {
                bool on = (abbess.phase > i) || (abbess.st == A_MORPH && i == 0);
                float pr = on ? (i == 0 && ph2 ? 0.4f : 0.9f) : 0.25f;
                float pg = on ? (i == 0 && ph2 ? 0.85f : 0.75f) : 0.22f;
                float pb = on ? (i == 0 && ph2 ? 0.2f : 0.4f) : 0.20f;
                hudRect(bx - px + i * px * 4, by - px * 5, px * 3, px * 3, pr, pg, pb, 1);
            }
        }

        // ---- messages
        if (msgT > 0 && !msg.empty() && !(mode == M_PLAY && showSheet)) {
            float a = std::min(1.0f, msgT);
            textC(msg, sh * 0.2f, px, 1, 0.9f, 0.6f, a);
        }
        if (helpT > 0 && mode == M_PLAY && !showSheet) {
            float a = std::min(1.0f, helpT);
            const char* lines[] = {"WASD MOVE   MOUSE LOOK   SHIFT SPRINT   ALT WALK", "SPACE JUMP   CTRL OR C CROUCH",
                                   druid() ? "5 HART   6 WOLF   7 RAVEN   8 BEAR   R HUMAN" : paladin() ? "LEFT CLICK  SWING   HOLD RIGHT CLICK TO BLOCK" : "LEFT CLICK  FIRE   R OR WHEEL  SWITCH WEAPON",
                                   druid() ? "LEFT CLICK  ATTACK   1-4 RITES   RIGHT CLICK CAST" : paladin() ? "1-4 OATHS   Q/E SELECT" : "1-4 PRAYERS   Q/E SELECT   RIGHT CLICK CAST",
                                   lvl.hint.c_str(), "TAB CHARACTER   F1 HELP   ESC PAUSE"};
            float hy = sh * 0.30f;
            for (int i = 0; i < 6; i++) textC(lines[i], hy + i * px * 11, px * 0.75f, 0.85f, 0.9f, 0.8f, a);
        }

        // ---- character sheet (Tab), pause / end-of-level screens
        if (mode == M_PLAY && showSheet) renderSheet(px, SK_LIVE);
        if (mode != M_PLAY) renderMenu(px);
        flushHud(texWhite);
    }
};

// ------------------------------------------------------------------ main
int main(int argc, char* argv[]) {
    // Debug/test options: --shot file.bmp --frames N --pos x z yawDeg --pitch deg --killall
    const char* shotPath = nullptr;
    int shotFrames = 30;
    bool killAll = false, setPos = false, autoFire = false, killBoss = false, playFlag = false;
    const char* profilesDir = nullptr;
    int startLevel = 1;
    long long seedArg = -1;
    bool showSheetFlag = false;
    const char* unlockArg = nullptr;
    const char* keys = nullptr;
    const char* classArg = nullptr;
    float px = 0, pz = 0, pyaw = 0, ppitch = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--shot") && i + 1 < argc) shotPath = argv[++i];
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) shotFrames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--pos") && i + 3 < argc) { setPos = true; px = atof(argv[++i]); pz = atof(argv[++i]); pyaw = atof(argv[++i]); }
        else if (!strcmp(argv[i], "--pitch") && i + 1 < argc) ppitch = atof(argv[++i]);
        else if (!strcmp(argv[i], "--killall")) killAll = true;
        else if (!strcmp(argv[i], "--autofire")) autoFire = true;
        else if (!strcmp(argv[i], "--killboss")) killBoss = true;
        else if (!strcmp(argv[i], "--sheet")) showSheetFlag = true;
        else if (!strcmp(argv[i], "--seed") && i + 1 < argc) seedArg = atoll(argv[++i]);
        else if (!strcmp(argv[i], "--unlock") && i + 1 < argc) unlockArg = argv[++i];
        else if (!strcmp(argv[i], "--play")) playFlag = true;
        else if (!strcmp(argv[i], "--level") && i + 1 < argc) { startLevel = atoi(argv[++i]); playFlag = true; }
        else if (!strcmp(argv[i], "--profiles") && i + 1 < argc) profilesDir = argv[++i];
        else if (!strcmp(argv[i], "--keys") && i + 1 < argc) keys = argv[++i];
        else if (!strcmp(argv[i], "--class") && i + 1 < argc) classArg = argv[++i];
    }

    if (classArg && std::none_of(std::begin(CLASSES), std::end(CLASSES), [&](const ClassInfo& cls) {
            return cls.playable && std::strcmp(cls.id, classArg) == 0;
        })) {
        SDL_Log("Unknown or unplayable class: %s", classArg);
        return 1;
    }
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    Game* g = new Game();
    g->win = SDL_CreateWindow("Heresy", 1280, 800, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!g->win) { SDL_Log("Window failed: %s", SDL_GetError()); return 1; }
    SDL_GLContext ctx = SDL_GL_CreateContext(g->win);
    if (!ctx) { SDL_Log("GL context failed: %s", SDL_GetError()); return 1; }
    SDL_GL_MakeCurrent(g->win, ctx);
    SDL_GL_SetSwapInterval(1);

    g->initGL();
    g->initAudio();
    {
        char* pref = SDL_GetPrefPath("Heresy", "Heresy");
        g->store.init(profilesDir ? profilesDir : (pref ? pref : "."));
        if (pref) SDL_free(pref);
    }
    g->curLevel = startLevel;
    if (seedArg >= 0) g->prof.runSeed = (uint32_t)seedArg;
    if (unlockArg) {  // test: give the no-profile run these prayers/items
        std::stringstream ss(unlockArg);
        std::string id;
        while (std::getline(ss, id, ',')) {
            const Unlockable* u = findUnlock(id);
            if (u) (u->kind == UK_PRAYER ? g->prof.runPrayers : u->kind == UK_WEAPON ? g->prof.runWeapons : g->prof.runItems).push_back(id);
        }
    }
    g->prof.runLevel = startLevel;
    if (classArg) g->prof.runClass = classArg;  // test: play as this class (e.g. paladin)
    g->reset();
    g->buildWorldMesh();
    bool directPlay = setPos || killAll || killBoss || autoFire || playFlag || classArg;
    if (directPlay) {
        if (setPos) {
            g->pl.pos.x = px; g->pl.pos.z = pz;
            g->pl.pos.y = g->floorAt(px, pz);
            g->pl.yaw = pyaw * 3.14159f / 180.0f;
            g->pl.pitch = ppitch * 3.14159f / 180.0f;
        }
        if (killAll || killBoss) for (auto& ga : g->gargs) g->crumble(ga);
    if (killAll) for (auto& u : g->undead) g->hurtUndead(u, 99, V3(0, 0, 1));
        if (killBoss) { g->boss.st = B_CHASE; g->hurtBoss(BOSS_HP); }
        if (killAll && !killBoss && g->lvl.hasBoss && g->boss.st == B_NONE) g->spawnBoss();
        if (!shotPath) g->captureMouse(true);
        else g->helpT = shotFrames > 200 ? 0 : g->helpT;
    } else {
        g->goToMenu(Game::S_PROFILES);
    }

    // scripted input for automated tests: --keys "DOWN,ENTER,T:NAME,ESC,..."
    std::vector<std::string> script;
    if (keys) {
        std::string k = keys, tok;
        std::stringstream ss(k);
        while (std::getline(ss, tok, ',')) script.push_back(tok);
    }
    size_t scriptPos = 0;

    bool running = true;
    Uint64 last = SDL_GetPerformanceCounter();
    int frame = 0;
    while (running) {
        int winW = 1, winH = 1;
        SDL_GetWindowSize(g->win, &winW, &winH);
        float mscale = (float)g->sw / std::max(1, winW);
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_EVENT_QUIT: running = false; break;
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                if (!shotPath) g->pauseGame();
                break;
            case SDL_EVENT_MOUSE_MOTION:
                if (g->mouseCaptured && g->mode == M_PLAY) {
                    g->pl.yaw += e.motion.xrel * 0.0022f;
                    g->pl.pitch = clampf(g->pl.pitch - e.motion.yrel * 0.0022f, -1.45f, 1.45f);
                } else {
                    g->onMouseMove(e.motion.x * mscale, e.motion.y * mscale);
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN: g->onClick(e.button.button, e.button.x * mscale, e.button.y * mscale); break;
            case SDL_EVENT_KEY_DOWN: g->onKey(e.key.scancode, e.key.repeat); break;
            case SDL_EVENT_TEXT_INPUT: g->onText(e.text.text); break;
            case SDL_EVENT_MOUSE_WHEEL: if (g->mode == M_PLAY) g->cycleWeapon(e.wheel.y > 0 ? -1 : 1); break;
            default: break;
            }
        }
        if (scriptPos < script.size() && frame > 0 && frame % 8 == 0) {
            const std::string& t = script[scriptPos++];
            if (t.rfind("T:", 0) == 0) g->onText(t.c_str() + 2);
            else if (t == "UP") g->onKey(SDL_SCANCODE_UP, false);
            else if (t == "DOWN") g->onKey(SDL_SCANCODE_DOWN, false);
            else if (t == "ENTER") g->onKey(SDL_SCANCODE_RETURN, false);
            else if (t == "ESC") g->onKey(SDL_SCANCODE_ESCAPE, false);
            else if (t == "BACK") g->onKey(SDL_SCANCODE_BACKSPACE, false);
            else if (t == "DIE") { g->pl.hp = 1; g->damagePlayer(5, g->pl.pos); }
            else if (t == "WIN") g->finishLevel(SK_LEVEL);
            else if (t == "TOPORTAL") { V3 pc = g->portalCenter(); g->pl.pos = V3(pc.x, g->floorAt(pc.x, pc.z), pc.z); g->pl.vel = V3(); }
            else if (t == "KILLALL") { for (auto& ga : g->gargs) if (ga.st != G_DEAD) g->crumble(ga); for (auto& u : g->undead) g->hurtUndead(u, 99, V3(0, 0, 1)); }
            else if (t == "HURTA") { if (g->abbess.alive() && g->abbess.st != A_MORPH) g->hurtAbbess(30); }
            else if (t == "SEEALL") for (auto& r : g->relics) r.seen = true;
            else if (t == "GIVESTAFF") {
                if (std::find(g->prof.runWeapons.begin(), g->prof.runWeapons.end(), "abbess_staff") == g->prof.runWeapons.end()) g->prof.runWeapons.push_back("abbess_staff");
                g->buildWeapons();
                auto staff = std::find(g->weapons.begin(), g->weapons.end(), 1);
                if (staff != g->weapons.end()) g->curWeapon = (int)(staff - g->weapons.begin());
            }
            else if (t == "TIER3") g->prof.scepterTier = 3;
            else if (t == "DROPSTONE") g->drops.push_back({g->pl.pos + V3(0, 0.9f, 0), std::string("dawnstone"), 0.0f});
            else if (t == "BURN") g->applyBurn(6, 4);
            else if (t == "POISON") g->applyPoison(20, 5);
            else if (t == "CURSE1") g->applyCurse(0, 8);
            else if (t == "CURSE2") g->applyCurse(1, 8);
            else if (t == "CURSE3") g->applyCurse(2, 8);
            else if (t == "SPRINT") g->debugSprint = true;
            else if (t == "BLOCK") g->debugBlock = true;
            else if (t == "HART") g->onKey(SDL_SCANCODE_5, false);
            else if (t == "WOLF") g->onKey(SDL_SCANCODE_6, false);
            else if (t == "RAVEN") g->onKey(SDL_SCANCODE_7, false);
            else if (t == "BEAR") g->onKey(SDL_SCANCODE_8, false);
            else if (t == "HUMAN") g->onKey(SDL_SCANCODE_R, false);
            else if (t == "SWING") g->startSwing();
            else if (t == "ZEAL") g->pl.zeal = ZEAL_MAX;
            else if (t.size() == 2 && t[0] == 'P') g->castPrayer(t[1] - '1');
        }
        if (g->quitRequested) running = false;
        g->showSheet = SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_TAB] || showSheetFlag;
        Uint64 now = SDL_GetPerformanceCounter();
        float dt = (float)(now - last) / (float)SDL_GetPerformanceFrequency();
        last = now;
        if (shotPath) dt = 1.0f / 60.0f;
        dt = std::min(dt, 1.0f / 30.0f);
        if (g->mode == M_PAUSED) dt = 0;
        if (autoFire && g->pl.fireCd <= 0 && g->mode == M_PLAY) g->fireWeapon();
        g->update(dt);
        g->render();
        frame++;
        if (shotPath && frame >= shotFrames) {
            std::vector<uint8_t> px4(g->sw * g->sh * 4), flip(g->sw * g->sh * 4);
            glReadPixels(0, 0, g->sw, g->sh, GL_RGBA, GL_UNSIGNED_BYTE, px4.data());
            for (int y = 0; y < g->sh; y++) memcpy(&flip[y * g->sw * 4], &px4[(g->sh - 1 - y) * g->sw * 4], g->sw * 4);
            SDL_Surface* s = SDL_CreateSurfaceFrom(g->sw, g->sh, SDL_PIXELFORMAT_RGBA32, flip.data(), g->sw * 4);
            SDL_SaveBMP(s, shotPath);
            SDL_DestroySurface(s);
            if (g->druid()) SDL_Log("DRUID form=%s stage=%s thrive=%.2f ward=%.2f surge=%.2f rootsCd=%.2f regrowthCd=%.2f",
                                    FORM_NAMES[g->pl.form], g->thriveStage(), g->pl.thrive, g->pl.barkT, g->pl.wolfSurge,
                                    g->prayerCd[PR_ROOTS], g->prayerCd[PR_REGROWTH]);
            SDL_Log("TEST hp=%.0f killed=%d/%d mode=%d boss=%d bossHp=%.0f crypts=%d screen=%d profile=%s renown=%d unlocks=%s level=%d zone=%s", g->pl.hp, g->killed, g->total, (int)g->mode, (int)g->boss.st, g->boss.hp, g->cryptsCleansed(), (int)g->screen, g->hasProfile ? g->prof.name.c_str() : "-", g->prof.renown, joinList(g->prof.unlocks).c_str(), g->curLevel, g->lvl.name.c_str());
            running = false;
        }
        SDL_GL_SwapWindow(g->win);
    }
    g->audio.shutdown();
    SDL_GL_DestroyContext(ctx);
    SDL_DestroyWindow(g->win);
    SDL_Quit();
    return 0;
}
