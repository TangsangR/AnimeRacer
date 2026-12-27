#include "game.h"
#include "json.h"
#include "glb.h"
#include "audio.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

namespace {
constexpr float PI = 3.14159265358979323846f;
constexpr int VW = 1280, VH = 720;
constexpr int LAPS = 3;
constexpr int RACERS = 4;

float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
float lerpf(float a, float b, float t) { return a + (b - a) * t; }

struct V2 {
    float x = 0, z = 0;
    V2 operator+(const V2& o) const { return {x + o.x, z + o.z}; }
    V2 operator-(const V2& o) const { return {x - o.x, z - o.z}; }
    V2 operator*(float s) const { return {x * s, z * s}; }
};
float length(V2 v) { return std::sqrt(v.x * v.x + v.z * v.z); }
V2 normalized(V2 v) { float l = length(v); return l > 1e-6f ? v * (1 / l) : V2{1, 0}; }
V2 perp(V2 v) { return {-v.z, v.x}; }
float wrapAngle(float a) {
    while (a > PI) a -= 2 * PI;
    while (a < -PI) a += 2 * PI;
    return a;
}
std::string formatTime(float t) {
    int mins = (int)t / 60;
    float sec = t - mins * 60;
    char b[32];
    std::snprintf(b, sizeof(b), "%02d:%05.2f", mins, sec);
    return b;
}
V2 catmull(V2 a, V2 b, V2 c, V2 d, float t) {
    float t2 = t * t, t3 = t2 * t;
    return V2{
        0.5f * ((2 * b.x) + (-a.x + c.x) * t + (2 * a.x - 5 * b.x + 4 * c.x - d.x) * t2
                + (-a.x + 3 * b.x - 3 * c.x + d.x) * t3),
        0.5f * ((2 * b.z) + (-a.z + c.z) * t + (2 * a.z - 5 * b.z + 4 * c.z - d.z) * t2
                + (-a.z + 3 * b.z - 3 * c.z + d.z) * t3)
    };
}

// Flat-shaded geometry builder using the same 28-byte vertex layout as Renderer.
struct MB {
    std::vector<unsigned char> v;
    std::vector<unsigned int> idx;

    void vert(float x, float y, float z, float nx, float ny, float nz, Color c) {
        unsigned char b[28];
        std::memcpy(b, &x, 4); std::memcpy(b + 4, &y, 4); std::memcpy(b + 8, &z, 4);
        std::memcpy(b + 12, &nx, 4); std::memcpy(b + 16, &ny, 4); std::memcpy(b + 20, &nz, 4);
        b[24] = (unsigned char)(clampf(c.r, 0, 1) * 255);
        b[25] = (unsigned char)(clampf(c.g, 0, 1) * 255);
        b[26] = (unsigned char)(clampf(c.b, 0, 1) * 255);
        b[27] = 255;
        v.insert(v.end(), b, b + 28);
    }
    void quad(V2 a, V2 b, V2 c, V2 d, float y, Color col) {
        V2 e1 = c - a, e2 = b - a;
        float nx = -e2.z, nz = e2.x;
        float len = std::sqrt(nx * nx + nz * nz) + 1e-6f;
        nx /= len; nz /= len;
        unsigned int base = (unsigned int)v.size() / 28;
        vert(a.x, y, a.z, nx, 0, nz, col); vert(b.x, y, b.z, nx, 0, nz, col);
        vert(c.x, y, c.z, nx, 0, nz, col); vert(d.x, y, d.z, nx, 0, nz, col);
        idx.push_back(base); idx.push_back(base + 1); idx.push_back(base + 2);
        idx.push_back(base); idx.push_back(base + 2); idx.push_back(base + 3);
    }
    void quad3(float ax, float ay, float az, float bx, float by, float bz,
               float cx, float cy, float cz, float dx, float dy, float dz, Color col) {
        float ux = bx - ax, uy = by - ay, uz = bz - az;
        float vx = dx - ax, vy = dy - ay, vz = dz - az;
        float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
        float l = std::sqrt(nx * nx + ny * ny + nz * nz) + 1e-6f;
        nx /= l; ny /= l; nz /= l;
        unsigned int base = (unsigned int)v.size() / 28;
        vert(ax, ay, az, nx, ny, nz, col); vert(bx, by, bz, nx, ny, nz, col);
        vert(cx, cy, cz, nx, ny, nz, col); vert(dx, dy, dz, nx, ny, nz, col);
        idx.push_back(base); idx.push_back(base + 1); idx.push_back(base + 2);
        idx.push_back(base); idx.push_back(base + 2); idx.push_back(base + 3);
    }
    void box(float cx, float cy, float cz, float sx, float sy, float sz, Color col) {
        float x0 = cx - sx / 2, x1 = cx + sx / 2;
        float y0 = cy - sy / 2, y1 = cy + sy / 2;
        float z0 = cz - sz / 2, z1 = cz + sz / 2;
        quad3(x1,y0,z0, x1,y0,z1, x1,y1,z1, x1,y1,z0, col);
        quad3(x0,y0,z1, x0,y0,z0, x0,y1,z0, x0,y1,z1, col);
        quad3(x0,y1,z1, x1,y1,z1, x1,y1,z0, x0,y1,z0, col);
        quad3(x0,y0,z0, x1,y0,z0, x1,y0,z1, x0,y0,z1, col);
        quad3(x1,y0,z1, x0,y0,z1, x0,y1,z1, x1,y1,z1, col);
        quad3(x0,y0,z0, x1,y0,z0, x1,y1,z0, x0,y1,z0, col);
    }
    void cone(float cx, float cy, float cz, float r, float h, int sides, Color col) {
        for (int i = 0; i < sides; ++i) {
            float a0 = (float)i / sides * 2 * PI, a1 = (float)(i + 1) / sides * 2 * PI;
            float x0 = cx + std::cos(a0) * r, z0 = cz + std::sin(a0) * r;
            float x1 = cx + std::cos(a1) * r, z1 = cz + std::sin(a1) * r;
            unsigned int base = (unsigned int)v.size() / 28;
            vert(x0, cy, z0, 0, 0.7f, 0, col);
            vert(x1, cy, z1, 0, 0.7f, 0, col);
            vert(cx, cy + h, cz, 0, 0.7f, 0, col);
            idx.push_back(base); idx.push_back(base + 1); idx.push_back(base + 2);
        }
    }
};

struct CarDef {
    const char* name;
    const char* desc;
    int model;
    int price;
    float top, accel, handling, drift;
    Color color;
};
const CarDef CARS[6] = {
    {"HACHI GT",     "Balanced starter · easy to drift", 0,    0, 178, 7.6f, 1.05f, 1.10f, rgb(0.20f,0.85f,0.95f)},
    {"SAKURA Z",     "Light and nimble in the mountains", 2,  900, 192, 8.6f, 1.22f, 1.35f, rgb(1.00f,0.55f,0.78f)},
    {"NEON VIPER",   "High top speed, stubborn handling", 1, 1600, 226, 7.4f, 0.92f, 0.88f, rgb(1.00f,0.25f,0.75f)},
    {"AZURE FALCON", "Fast and stable on every circuit", 3, 2300, 238, 8.2f, 1.10f, 1.05f, rgb(0.30f,0.45f,1.00f)},
    {"SUNSET BLAZE", "Drift king with explosive accel",   2, 3100, 212, 9.4f, 1.18f, 1.55f, rgb(1.00f,0.62f,0.16f)},
    {"PHANTOM X",    "The ultimate street machine",      1, 4400, 252, 9.2f, 1.16f, 1.28f, rgb(0.65f,0.35f,1.00f)}
};
const Color PAINT[6] = {
    rgb(0.20f,0.85f,0.95f), rgb(1.00f,0.35f,0.45f), rgb(0.35f,1.00f,0.55f),
    rgb(1.00f,0.80f,0.20f), rgb(0.75f,0.40f,1.00f), rgb(1.00f,1.00f,1.00f)
};

struct TrackDef {
    const char* name;
    const char* sub;
    Color skyTop, skyBottom, groundA, groundB, road, curbA, curbB, propA, propB;
    int scenery;
    float aiSkill;
    int reward;
    std::vector<V2> ctrl;
};

void makeTracks(TrackDef* t) {
    t[0] = {"CITY HIGHWAY", "Downtown circuit · easy",
        rgb(0.35,0.70,0.98), rgb(0.82,0.92,1.0), rgb(0.30,0.55,0.36), rgb(0.26,0.50,0.33),
        rgb(0.24,0.26,0.31), rgb(0.95,0.30,0.30), rgb(0.98,0.95,0.95),
        rgb(0.45,0.52,0.62), rgb(0.70,0.76,0.84), 0, 0.95f, 500,
        {{0,-62},{52,-62},{82,-30},{82,30},{52,62},{-52,62},{-82,30},{-82,-30},{-52,-62}}};
    t[1] = {"SAKURA PASS", "Mountain curves · medium",
        rgb(0.55,0.78,1.0), rgb(1.0,0.90,0.90), rgb(0.30,0.58,0.32), rgb(0.26,0.52,0.30),
        rgb(0.30,0.31,0.35), rgb(0.95,0.45,0.55), rgb(1.0,0.95,0.95),
        rgb(0.55,0.32,0.22), rgb(1.0,0.70,0.85), 1, 1.0f, 750,
        {{0,-72},{48,-66},{72,-34},{54,0},{76,36},{40,72},{0,60},{-42,76},{-72,40},{-54,0},{-76,-36},{-42,-72}}};
    t[2] = {"SUNSET BEACH", "Coastal sprint · fast",
        rgb(1.0,0.55,0.32), rgb(1.0,0.85,0.55), rgb(0.92,0.82,0.58), rgb(0.86,0.76,0.52),
        rgb(0.38,0.40,0.46), rgb(1.0,0.55,0.35), rgb(1.0,0.95,0.85),
        rgb(0.65,0.45,0.25), rgb(0.20,0.70,0.38), 2, 1.05f, 1000,
        {{0,-80},{62,-70},{92,-28},{70,20},{86,62},{30,86},{-32,76},{-82,50},{-92,0},{-70,-52},{-34,-82}}};
    t[3] = {"NEON NIGHT", "Glowing midnight loop · hard",
        rgb(0.04,0.03,0.13), rgb(0.12,0.05,0.25), rgb(0.06,0.07,0.13), rgb(0.04,0.05,0.11),
        rgb(0.12,0.13,0.18), rgb(0.10,0.95,0.95), rgb(1.0,0.20,0.80),
        rgb(0.10,0.12,0.25), rgb(0.15,1.0,0.85), 3, 1.12f, 1400,
        {{0,-70},{56,-60},{82,-20},{60,20},{86,56},{34,82},{-26,66},{-72,80},{-86,26},{-60,-16},{-86,-56},{-34,-82}}};
    t[4] = {"STORM RIDGE", "Final technical track · expert",
        rgb(0.34,0.42,0.55), rgb(0.70,0.78,0.86), rgb(0.32,0.40,0.44), rgb(0.28,0.35,0.40),
        rgb(0.22,0.24,0.28), rgb(1.0,0.85,0.20), rgb(0.95,0.98,1.0),
        rgb(0.35,0.40,0.45), rgb(0.18,0.45,0.32), 4, 1.20f, 2000,
        {{0,-62},{42,-72},{72,-40},{50,-10},{76,20},{46,56},{10,46},{-26,72},{-62,46},{-46,10},{-76,-20},{-46,-62}}};
}

struct Track {
    TrackDef def;
    std::vector<V2> wp, dir;
    Mesh ground, road, props;
    int count() const { return (int)wp.size(); }
    void build(Renderer& R) {
        const int SUB = 10, n = (int)def.ctrl.size();
        wp.clear(); dir.clear();
        for (int i = 0; i < n; ++i)
            for (int s = 0; s < SUB; ++s) {
                float t = (float)s / SUB;
                wp.push_back(catmull(def.ctrl[(i - 1 + n) % n], def.ctrl[i],
                                     def.ctrl[(i + 1) % n], def.ctrl[(i + 2) % n], t));
            }
        for (size_t i = 0; i < wp.size(); ++i)
            dir.push_back(normalized(wp[(i + 1) % wp.size()] - wp[(i + wp.size() - 1) % wp.size()]));

        // Ground checker, low cost: a single flat mesh.
        MB g;
        for (int x = -320; x < 320; x += 40)
            for (int z = -320; z < 320; z += 40)
                g.quad({(float)x,(float)z}, {(float)(x+40),(float)z},
                       {(float)(x+40),(float)(z+40)}, {(float)x,(float)(z+40)}, -0.08f,
                       ((x / 40 + z / 40) & 1) ? def.groundA : def.groundB);
        ground = R.uploadMesh(g.v, g.idx);

        MB rd;
        float hw = 8.6f;
        for (size_t i = 0; i < wp.size(); ++i) {
            size_t j = (i + 1) % wp.size();
            V2 pa = perp(dir[i]), pb = perp(dir[j]);
            V2 aL = wp[i] + pa * hw, aR = wp[i] - pa * hw;
            V2 bL = wp[j] + pb * hw, bR = wp[j] - pb * hw;
            Color roadC = def.road;
            if ((i / 6) & 1) { roadC.r *= 1.06f; roadC.g *= 1.06f; roadC.b *= 1.06f; }
            rd.quad(aL, bL, bR, aR, 0.0f, roadC);
            Color curb = ((i / 2) & 1) ? def.curbA : def.curbB;
            rd.quad(aL, bL, bL + pb * 1.8f, aL + pa * 1.8f, 0.02f, curb);
            rd.quad(aR, bR, bR - pb * 1.8f, aR - pa * 1.8f, 0.02f, curb);
            if ((i / 3) % 2 == 0) {
                V2 cL = wp[i] + pa * 0.22f, cR = wp[i] - pa * 0.22f;
                V2 dL = wp[j] + pb * 0.22f, dR = wp[j] - pb * 0.22f;
                rd.quad(cL, dL, dR, cR, 0.03f, rgb(1,1,1));
            }
        }
        // Start/finish banner line.
        V2 p0 = wp[0], pp = perp(dir[0]);
        rd.quad(p0 + pp * hw, p0 + pp * hw + dir[0] * 3, p0 - pp * hw + dir[0] * 3,
                p0 - pp * hw, 0.05f, rgb(1, 1, 1));
        road = R.uploadMesh(rd.v, rd.idx);

        MB pr;
        auto rnd = [](int k) { float x = std::sin((float)k * 12.9898f) * 43758.5453f; return x - std::floor(x); };
        for (size_t i = 0; i < wp.size(); i += 4) {
            V2 side = perp(dir[i]);
            for (int s = -1; s <= 1; s += 2) {
                int seed = (int)i * 7 + (s + 1) * 31;
                float off = hw + 7 + rnd(seed) * 20;
                V2 pos = wp[i] + side * (off * s);
                int type = def.scenery;
                if (type == 0) { // city blocks with window strips
                    float h = 10 + rnd(seed + 1) * 26;
                    Color c = (seed & 1) ? def.propA : def.propB;
                    pr.box(pos.x, h / 2, pos.z, 10, h, 10, c);
                    for (int w = 1; w < 4; ++w)
                        pr.box(pos.x, w * h / 4, pos.z + 5.05f, 8, 0.8f, 0.2f, rgb(1,0.95,0.55));
                } else if (type == 1) { // sakura trees
                    pr.box(pos.x, 2.2f, pos.z, 1.2f, 4.4f, 1.2f, def.propA);
                    pr.cone(pos.x, 3.6f, pos.z, 4.2f, 3.0f, 7, def.propB);
                    pr.cone(pos.x, 5.4f, pos.z, 3.2f, 2.6f, 7, def.propB);
                } else if (type == 2) { // palm trees
                    pr.box(pos.x, 3.5f, pos.z, 0.9f, 7, 0.9f, def.propA);
                    for (int k = 0; k < 6; ++k) {
                        float a = k * PI / 3;
                        pr.box(pos.x + std::cos(a) * 2.2f, 7.2f, pos.z + std::sin(a) * 2.2f,
                               4.2f, 0.25f, 0.9f, def.propB);
                    }
                } else if (type == 3) { // neon pillars
                    float h = 14 + rnd(seed + 2) * 24;
                    pr.box(pos.x, h / 2, pos.z, 8, h, 8, def.propA);
                    Color glow = ((seed & 1) ? rgb(0.1f,1,0.9f) : rgb(1,0.2f,0.8f));
                    for (int w = 1; w < 5; ++w)
                        pr.box(pos.x, w * h / 5, pos.z + 4.05f, 7, 0.5f, 0.2f, glow);
                } else { // pine + rocks
                    pr.box(pos.x, 2, pos.z, 1, 4, 1, def.propA);
                    pr.cone(pos.x, 3, pos.z, 3.5f, 5, 6, def.propB);
                    pr.cone(pos.x, 5, pos.z, 2.6f, 4, 6, def.propB);
                }
            }
        }
        props = R.uploadMesh(pr.v, pr.idx);
    }
};

struct Racer {
    V2 pos;
    float heading = 0, speed = 0, lateral = 0;
    float nitro = 100, driftCharge = 0, miniTurbo = 0;
    bool drifting = false, boosting = false;
    int car = 0, nextCp = 1, lap = 0, place = 1;
    Color color;
    float progress = 0, distCp = 0;
    float raceTime = 0, lapTime = 0, bestLap = 0;
    bool ai = false, finished = false;
    float skill = 1;
    Mesh mesh;
};

struct Particle {
    V2 p;
    float y = 0, vx = 0, vy = 0, vz = 0;
    float life = 0, maxLife = 1, size = 1;
    Color c;
};

struct FloatText {
    std::string s;
    float life = 0;
    Color c;
    float x = 640, y = 400;
};

void saveGame(const SaveData& s) {
    std::ostringstream o;
    o << "{\n  \"coins\": " << s.coins
      << ",\n  \"unlockedLevels\": " << s.unlockedLevels
      << ",\n  \"unlockedCars\": " << s.unlockedCars
      << ",\n  \"selectedCar\": " << s.selectedCar
      << ",\n  \"selectedColor\": " << s.selectedColor
      << ",\n  \"bestLap\": [";
    for (int i = 0; i < 5; ++i) { if (i) o << ", "; o << s.bestLap[i]; }
    o << "],\n  \"masterVolume\": " << s.masterVolume
      << ",\n  \"sfxVolume\": " << s.sfxVolume
      << ",\n  \"fullscreen\": " << s.fullscreen
      << ",\n  \"quality\": " << s.quality
      << "\n}\n";
    std::ofstream f("save_data.json");
    if (f) f << o.str();
}

void loadGame(SaveData& s) {
    std::ifstream f("save_data.json");
    if (!f) return;
    std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    JVal j = jsonParse(text);
    s.coins = j.integer("coins", s.coins);
    s.unlockedLevels = clampf(j.integer("unlockedLevels", s.unlockedLevels), 1, 5);
    s.unlockedCars = j.integer("unlockedCars", s.unlockedCars) | 1;
    s.selectedCar = clampf(j.integer("selectedCar", 0), 0, 5);
    s.selectedColor = clampf(j.integer("selectedColor", 0), 0, 5);
    const JVal* best = j.get("bestLap");
    if (best && best->type == JVal::ARR)
        for (size_t i = 0; i < best->arr.size() && i < 5; ++i) s.bestLap[i] = (float)best->arr[i].num;
    s.masterVolume = clampf(j.integer("masterVolume", 70), 0, 100);
    s.sfxVolume = clampf(j.integer("sfxVolume", 80), 0, 100);
    s.fullscreen = j.integer("fullscreen", 0) ? 1 : 0;
    s.quality = clampf(j.integer("quality", 1), 0, 2);
}
}

struct Game::Impl {
    Game& g;
    Renderer& R;
    Input& inp;
    SaveData& SV;

    TrackDef defs[5];
    Track track;
    Model models[4];
    Mesh showMesh;
    std::vector<Racer> racers;
    Particle pool[160];
    int particleHead = 0;
    std::vector<FloatText> floats;
    int level = 0;
    float raceTime = 0;
    float camX = 0, camZ = -20;
    bool prevKeys[256]{};
    bool prevFullscreen = false;
    int lastPlace = 1;
    int earned = 0;
    float finishTime = 0;

    Impl(Game& game) : g(game), R(game.r), inp(game.in), SV(game.save) {}

    bool pressed(int vk) const { return inp.keys[vk] && !prevKeys[vk]; }

    void init(HWND hwnd) {
        loadGame(SV);
        makeTracks(defs);
        const char* files[4] = {
            "assets/models/quaternius_cc0-suv-1402.glb",
            "assets/models/ergoninane-fast-72.glb",
            "assets/models/ergoninane-fast-74.glb",
            "assets/models/ergoninane-fast-71.glb"
        };
        for (int i = 0; i < 4; ++i) {
            char path[256];
            std::snprintf(path, sizeof(path), "%s", files[i]);
            if (!loadGLB(path, models[i])) models[i] = makeBoxCar();
        }
        track.def = defs[0];
        track.build(R);
        showMesh = R.uploadCar(models[CARS[SV.selectedCar].model], PAINT[SV.selectedColor]);
        audioInit();
        audioSetVolumes(SV.masterVolume / 100.0f, SV.sfxVolume / 100.0f);
        prevFullscreen = SV.fullscreen != 0;
        applyFullscreen(prevFullscreen);
    }

    void shutdown() { audioShutdown(); saveGame(SV); }

    void applyFullscreen(bool on) {
        if (!g.hwnd) return;
        if (on) {
            SetWindowLongPtr(g.hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
            SetWindowPos(g.hwnd, HWND_TOP, 0, 0, GetSystemMetrics(SM_CXSCREEN),
                         GetSystemMetrics(SM_CYSCREEN), SWP_FRAMECHANGED);
        } else {
            SetWindowLongPtr(g.hwnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
            int w = GetSystemMetrics(SM_CXSCREEN) * 4 / 5;
            int h = GetSystemMetrics(SM_CYSCREEN) * 4 / 5;
            SetWindowPos(g.hwnd, HWND_TOP, (GetSystemMetrics(SM_CXSCREEN) - w) / 2,
                         (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h, SWP_FRAMECHANGED);
        }
    }

    void toast(const std::string& s, Color c, float x = 640, float y = 250) {
        floats.push_back({s, 1.6f, c, x, y});
    }

    void spawnSmoke(V2 pos, Color c, float size) {
        Particle& p = pool[particleHead++ % 160];
        p.p = pos; p.y = 0.5f;
        p.vx = (std::sin((float)particleHead) * 1.5f);
        p.vz = (std::cos((float)particleHead * 1.3f) * 1.5f);
        p.vy = 1.4f;
        p.life = p.maxLife = 0.7f;
        p.size = size; p.c = c;
    }

    void startRace(int lvl) {
        level = clampf(lvl, 0, SV.unlockedLevels - 1);
        track.def = defs[level];
        track.build(R);
        raceTime = 0;
        racers.clear();
        floats.clear();
        for (int i = 0; i < RACERS; ++i) {
            Racer c{};
            c.ai = i > 0;
            c.car = i == 0 ? SV.selectedCar : (level + i * 2) % 6;
            c.color = i == 0 ? PAINT[SV.selectedColor]
                             : PAINT[(level + i + 2) % 6];
            c.skill = defs[level].aiSkill * (0.94f + i * 0.025f);
            int startSlot = i;
            V2 base = track.wp[0];
            V2 side = perp(track.dir[0]);
            c.pos = base - track.dir[0] * (3 + (i / 2) * 7) + side * ((startSlot % 2 ? 1 : -1) * 3.6f);
            c.heading = std::atan2(track.dir[0].x, track.dir[0].z);
            c.nextCp = 1;
            c.mesh = R.uploadCar(models[CARS[c.car].model], c.color);
            racers.push_back(std::move(c));
        }
        // The chase camera is rigid: place it immediately behind the car.
        Racer& start = racers[0];
        V2 sf{std::sin(start.heading), std::cos(start.heading)};
        camX = start.pos.x - sf.x * 11.5f;
        camZ = start.pos.z - sf.z * 11.5f;
        g.state = RACE;
        audioEngine(true);
        toast("GO!", rgb(1,0.9,0.2f), 640, 220);
    }

    int nearestWaypoint(V2 p, int hint = -1) const {
        (void)hint;
        // Search the whole loop. The old hinted window could latch onto a
        // distant segment once a car went wide, then clamp it the wrong way.
        int best = 0;
        float bd = 1e9f;
        int n = track.count();
        for (int i = 0; i < n; ++i) {
            V2 d = p - track.wp[i];
            float dd = d.x * d.x + d.z * d.z;
            if (dd < bd) { bd = dd; best = i; }
        }
        return best;
    }

    void drive(Racer& c, float dt) {
        const CarDef& def = CARS[c.car];
        float steer = 0, throttle = 0, brake = 0, hand = false, boost = false;

        if (!c.ai) {
            // In right-handed +Y-up with forward = (sin(h), 0, cos(h)),
            // screen right is (-cos(h), 0, sin(h)), so turning right decreases h.
            steer = (inp.keys['A'] || inp.keys[VK_LEFT] ? 1 : 0) - (inp.keys['D'] || inp.keys[VK_RIGHT] ? 1 : 0);
            throttle = (inp.keys['W'] || inp.keys[VK_UP]) ? 1 : 0;
            brake = (inp.keys['S'] || inp.keys[VK_DOWN]) ? 1 : 0;
            hand = inp.keys[VK_SPACE] != 0;
            boost = (inp.keys[VK_SHIFT]) && c.nitro > 1;
        } else {
            int target = (c.nextCp + 3) % track.count();
            V2 to = track.wp[target] - c.pos;
            float want = std::atan2(to.x, to.z);
            float diff = wrapAngle(want - c.heading);
            steer = clampf(diff * 2.6f, -1, 1);
            throttle = 1;
            brake = (std::fabs(diff) > 1.15f && c.speed > 13) ? 1 : 0;
            hand = (std::fabs(diff) > 0.80f && c.speed > 14 && def.drift > 1.0f);
            boost = c.nitro > 45 && std::fabs(diff) < 0.14f && c.speed > 12;
        }

        float maxSpeed = def.top * 0.092f;
        if (c.ai) maxSpeed *= c.skill;
        // Subtle rubber-banding, capped so it still feels fair.
        if (c.ai && g.state == RACE) {
            float lead = racers[0].progress - c.progress;
            maxSpeed *= clampf(1.0f + lead * 0.004f, 0.94f, 1.08f);
        }
        bool boosting = boost || c.miniTurbo > 0;
        if (boosting) maxSpeed *= 1.22f;

        float accel = def.accel * 1.75f;
        if (throttle) c.speed += accel * dt * (1 - 0.55f * c.speed / maxSpeed);
        if (brake) c.speed -= 24 * dt;
        c.speed -= c.speed * 0.22f * dt;
        if (boost) { c.speed += 16 * dt; c.nitro -= 30 * dt; }
        if (c.miniTurbo > 0) { c.speed += 11 * dt; c.miniTurbo -= dt; }
        c.nitro = clampf(c.nitro, 0, 100);
        c.speed = clampf(c.speed, 0, maxSpeed);
        c.boosting = boost || c.miniTurbo > 0;

        float speedFactor = clampf(c.speed / 8.0f, 0.15f, 1.0f);
        float turn = 2.05f * def.handling * speedFactor * (c.drifting ? 1.35f : 1.0f);
        c.heading += steer * turn * dt;

        if (hand && c.speed > 8) {
            c.drifting = true;
            c.driftCharge += dt * (0.55f + std::fabs(steer) * 0.9f) * def.drift;
            c.lateral += steer * c.speed * dt * 1.7f;
        } else {
            if (c.drifting && c.driftCharge > 0.75f) {
                c.miniTurbo = 1.1f;
                c.nitro = clampf(c.nitro + c.driftCharge * 14, 0, 100);
                if (!c.ai) { toast("MINI-TURBO!", rgb(0.3f,1,0.9f), 640, 300); audioBoost(); }
            }
            c.drifting = false;
            c.driftCharge = 0;
        }
        c.lateral *= std::exp(-dt * 3.2f);

        V2 fwd{std::sin(c.heading), std::cos(c.heading)};
        V2 right{std::cos(c.heading), -std::sin(c.heading)};
        c.pos = c.pos + fwd * (c.speed * dt) + right * (c.lateral * dt);

        // Keep every car inside the racing corridor. Road half-width is 8.6,
        // curbs add 1.8, so 14 leaves room for the car body but no escape.
        int ni = nearestWaypoint(c.pos, c.nextCp);
        V2 delta = c.pos - track.wp[ni];
        float d = length(delta);
        constexpr float ROAD_LIMIT = 14.0f;
        if (d > ROAD_LIMIT) {
            c.pos = track.wp[ni] + delta * (ROAD_LIMIT / d);
            c.speed *= 0.86f;
            c.lateral *= 0.25f;
        }
        V2 cp = track.wp[c.nextCp] - c.pos;
        c.distCp = length(cp);
        if (c.distCp < 22 && !c.finished) {
            c.nextCp = (c.nextCp + 1) % track.count();
            if (c.nextCp == 1) {
                c.lap++;
                if (!c.ai && c.lap < LAPS) { toast("LAP " + std::to_string(c.lap + 1), rgb(1,1,1), 640, 210); audioClick(); }
                if (!c.ai && c.lapTime > 0 && (SV.bestLap[level] <= 0 || c.lapTime < SV.bestLap[level])) {
                    SV.bestLap[level] = c.lapTime;
                }
                c.lapTime = 0;
                if (c.lap >= LAPS) c.finished = true;
            }
        }
        c.progress = c.lap * track.count() + c.nextCp;
        c.lapTime += dt;
        c.raceTime += dt;

        if (!c.ai && c.speed > 5 && SV.quality > 0) {
            static int tick = 0;
            if (++tick % (c.drifting ? 2 : 6) == 0) {
                V2 back = c.pos - fwd * 2.2f;
                spawnSmoke(back, c.drifting ? rgb(0.9f,0.9f,0.95f) : rgb(1,0.95,0.8f),
                           c.drifting ? 1.4f : 0.7f);
            }
        }
    }

    void resolveCollisions() {
        for (size_t i = 0; i < racers.size(); ++i)
            for (size_t j = i + 1; j < racers.size(); ++j) {
                V2 d = racers[j].pos - racers[i].pos;
                float l = length(d);
                if (l > 0.01f && l < 4.6f) {
                    V2 push = d * ((4.6f - l) * 0.5f / l);
                    racers[i].pos = racers[i].pos - push;
                    racers[j].pos = racers[j].pos + push;
                    // Light contact only nudges the line; no harsh per-frame
                    // speed penalty (that made side-by-side racing crawl).
                    if (!racers[i].ai && l < 2.6f) audioCrash();
                }
            }
    }

    void updateRace(float dt) {
        raceTime += dt;
        for (Racer& c : racers) drive(c, dt);
        resolveCollisions();
        std::vector<Racer*> sorted;
        for (Racer& c : racers) sorted.push_back(&c);
        std::sort(sorted.begin(), sorted.end(), [](const Racer* a, const Racer* b) {
            if (a->finished != b->finished) return a->finished > b->finished;
            return a->progress > b->progress;
        });
        for (int i = 0; i < (int)sorted.size(); ++i) sorted[i]->place = i + 1;
        for (Particle& p : pool) {
            if (p.life <= 0) continue;
            p.life -= dt;
            p.p.x += p.vx * dt; p.p.z += p.vz * dt; p.y += p.vy * dt;
            p.vy -= dt * 1.2f;
            p.size += dt * 1.4f;
        }
        for (FloatText& f : floats) f.life -= dt;
        floats.erase(std::remove_if(floats.begin(), floats.end(),
                                    [](const FloatText& f) { return f.life <= 0; }), floats.end());

        Racer& me = racers[0];
        if (me.finished) {
            lastPlace = me.place;
            finishTime = me.raceTime;
            int reward = defs[level].reward;
            earned = reward + (lastPlace == 1 ? 500 : (lastPlace == 2 ? 250 : (lastPlace == 3 ? 100 : 0)));
            SV.coins += earned;
            if (lastPlace <= 3 && SV.unlockedLevels < 5 && level + 1 >= SV.unlockedLevels)
                SV.unlockedLevels = level + 2;
            saveGame(SV);
            g.state = RESULTS;
            audioEngine(false);
            if (lastPlace == 1) audioBoost();
        }
    }

    void update(float dt) {
        if (pressed(VK_F11)) { SV.fullscreen ^= 1; applyFullscreen(SV.fullscreen != 0); saveGame(SV); }
        if (SV.fullscreen != (int)prevFullscreen) {
            prevFullscreen = SV.fullscreen != 0;
            applyFullscreen(prevFullscreen);
        }
        if (g.state == RACE && pressed(VK_ESCAPE)) g.state = PAUSE;
        else if (g.state == PAUSE && pressed(VK_ESCAPE)) g.state = RACE;
        else if ((g.state == LEVELS || g.state == GARAGE || g.state == SETTINGS) && pressed(VK_ESCAPE))
            g.state = MENU;

        if (g.state == RACE) updateRace(dt);
        else if (g.state == PAUSE && pressed('R')) startRace(level);
        else if (g.state == RESULTS && pressed(VK_RETURN)) {
            if (lastPlace <= 3 && level + 1 < SV.unlockedLevels) startRace(level + 1);
            else startRace(level);
        } else if (g.state == MENU && pressed(VK_RETURN)) g.state = LEVELS;

        for (int i = 0; i < 256; ++i) prevKeys[i] = inp.keys[i];
    }

    // ---------- UI helpers ----------
    bool hover(float x, float y, float w, float h) const {
        return inp.mx >= x && inp.mx <= x + w && inp.my >= y && inp.my <= y + h;
    }
    bool btn(float x, float y, float w, float h, const std::string& label, float px = 26) {
        bool hov = hover(x, y, w, h);
        R.rect(x + 4, y + 5, w, h, rgb(0.02f,0.02f,0.06f), 0.55f);
        R.rect(x, y, w, h, hov ? rgb(0.18f,0.32f,0.55f) : rgb(0.09f,0.13f,0.24f), 0.96f);
        R.frame(x, y, w, h, hov ? rgb(1,0.9f,0.35f) : rgb(0.35f,0.75f,1), 3);
        // Renderer::text() treats y as the glyph top, so lift by ~1/3 of the
        // font size to centre the cap-height inside the button.
        R.text(x + w / 2, y + h / 2 - px * 0.33f, label, px, rgb(1,1,1), 1);
        if (hov && inp.click) { inp.click = false; audioClick(); return true; }
        return false;
    }
    void panel(float x, float y, float w, float h, Color c = rgb(0.06f,0.09f,0.18f)) {
        R.rect(x + 6, y + 7, w, h, rgb(0,0,0), 0.45f);
        R.rect(x, y, w, h, c, 0.94f);
        R.frame(x, y, w, h, rgb(0.25f,0.65f,1), 3);
    }
    void statBar(float x, float y, float w, float v, Color c) {
        R.rect(x, y, w, 13, rgb(0.12f,0.14f,0.22f));
        R.rect(x, y, w * clampf(v, 0, 1), 13, c);
        R.frame(x, y, w, 13, rgb(0.6f,0.7f,0.85f), 1);
    }

    // ---------- 3D background ----------
    void drawWorld(float ex, float ey, float ez, float tx, float ty, float tz) {
        const TrackDef& d = track.def;
        R.begin3D(d.skyTop, d.skyBottom);
        R.setCamera(ex, ey, ez, tx, ty, tz);
        R.drawMesh(track.ground);
        R.drawMesh(track.road);
        R.drawMesh(track.props);
    }

    void drawMenuWorld() {
        // Static elevated overview shot of the track map (no spinning camera).
        float loX = 1e9f, hiX = -1e9f, loZ = 1e9f, hiZ = -1e9f;
        for (V2 w : track.wp) {
            loX = std::min(loX, w.x); hiX = std::max(hiX, w.x);
            loZ = std::min(loZ, w.z); hiZ = std::max(hiZ, w.z);
        }
        float cx = (loX + hiX) * 0.5f;
        float cz = (loZ + hiZ) * 0.5f;
        float span = std::max(hiX - loX, hiZ - loZ);
        float dist = std::max(120.0f, span * 0.95f);
        float height = std::max(85.0f, span * 0.68f);
        drawWorld(cx, height, cz - dist, cx, 0.0f, cz);
        V2 p = track.wp[0];
        float h = std::atan2(track.dir[0].x, track.dir[0].z);
        R.drawCar(showMesh, p.x, p.z, h, 1.0f, SV.quality > 0, true);
    }

    void drawRace() {
        Racer& me = racers[0];
        // Rigid arcade chase camera locked directly behind the car.
        V2 fwd{std::sin(me.heading), std::cos(me.heading)};
        float camDist = 11.0f;
        camX = me.pos.x - fwd.x * camDist;
        camZ = me.pos.z - fwd.z * camDist;
        float cy = 4.6f;
        drawWorld(camX, cy, camZ, me.pos.x + fwd.x * 6.0f, 1.5f, me.pos.z + fwd.z * 6.0f);
        for (Racer& c : racers) R.drawCar(c.mesh, c.pos.x, c.pos.z, c.heading, 1.0f, SV.quality > 0, SV.quality > 0);
        for (const Particle& p : pool)
            if (p.life > 0) R.drawBillboard(p.p.x, p.y, p.p.z, p.size, p.c,
                                            clampf(p.life / p.maxLife, 0, 1) * 0.55f);
        R.begin2D();
        drawHUD();
    }

    void drawHUD() {
        Racer& me = racers[0];
        panel(16, 16, 226, 104);
        R.text(30, 24, "LAP " + std::to_string(std::min(LAPS, me.lap + 1)) + "/" + std::to_string(LAPS), 28, rgb(1,1,1));
        const char* ord[4] = {"1st", "2nd", "3rd", "4th"};
        R.text(30, 62, "POS " + std::string(ord[me.place - 1]) + " / 4", 26,
               me.place == 1 ? rgb(1,0.9f,0.3f) : rgb(1,1,1));
        R.text(1040, 22, "TIME " + formatTime(me.raceTime), 22, rgb(1,1,1), 1);

        // Minimap.
        float mx = 1052, my = 62, ms = 190;
        panel(mx - 8, my - 8, ms + 16, ms + 16, rgb(0.04f,0.06f,0.12f));
        float loX = 1e9, hiX = -1e9, loZ = 1e9, hiZ = -1e9;
        for (V2 w : track.wp) { loX = std::min(loX, w.x); hiX = std::max(hiX, w.x); loZ = std::min(loZ, w.z); hiZ = std::max(hiZ, w.z); }
        constexpr float PAD = 10.0f;
        auto map = [&](V2 p) { return V2{mx + PAD + (p.x - loX) / (hiX - loX) * (ms - 2 * PAD),
                                         my + PAD + (p.z - loZ) / (hiZ - loZ) * (ms - 2 * PAD)}; };
        // Marker dots are clamped to the inside of the panel. Even if a car
        // somehow leaves the corridor, its icon can never leave the minimap.
        auto dot = [&](V2 p) {
            V2 q = map(p);
            q.x = clampf(q.x, mx + 5, mx + ms - 5);
            q.z = clampf(q.z, my + 5, my + ms - 5);
            return q;
        };
        for (size_t i = 0; i < track.wp.size(); i += 2) {
            V2 a = map(track.wp[i]), b = map(track.wp[(i + 2) % track.wp.size()]);
            R.line(a.x, a.z, b.x, b.z, rgb(0.45f,0.6f,0.8f), 3);
        }
        for (size_t i = 1; i < racers.size(); ++i) {
            V2 q = dot(racers[i].pos);
            R.rect(q.x - 4, q.z - 4, 8, 8, racers[i].color);
        }
        V2 q = dot(me.pos);
        R.rect(q.x - 5, q.z - 5, 10, 10, rgb(1,0.2f,0.2f));

        // Speedometer + nitro.
        panel(16, 596, 300, 108);
        int kmh = (int)(me.speed / 0.092f);
        R.text(28, 604, std::to_string(kmh), 62, rgb(1,1,1));
        R.text(190, 640, "KM/H", 22, rgb(0.6f,0.85f,1));
        R.text(28, 676, "NITRO", 18, rgb(0.7f,0.85f,1));
        statBar(100, 678, 200, me.nitro / 100,
                me.nitro > 50 ? rgb(0.2f,1,0.8f) : rgb(1,0.55f,0.2f));
        R.text(1160, 676, "ESC  PAUSE", 18, rgb(1,1,1), 2);

        if (me.drifting) {
            R.text(640, 470, "DRIFT!", 42, rgb(1,0.75f,0.2f), 1);
        }
        if (me.boosting || me.miniTurbo > 0) {
            for (int i = 0; i < 18; ++i) {
                float y = (i * 71) % VH;
                float len = 60 + (i % 4) * 35;
                R.line(0, y, len, y + 18, rgb(1,1,1), 2);
                R.line(VW, y + 20, VW - len, y + 36, rgb(0.5f,0.9f,1), 2);
            }
            R.text(640, 520, "BOOST!", 40, rgb(0.3f,1,0.9f), 1);
        }
        for (const FloatText& f : floats)
            R.text(f.x, f.y - (1.6f - f.life) * 34, f.s, 40, f.c, 1, clampf(f.life * 1.4f, 0, 1));
    }

    // ---------- Screens ----------
    void drawTitle(const char* title, const char* sub) {
        R.text(642, 60, title, 62, rgb(0.02f,0.03f,0.08f), 1);
        R.text(640, 56, title, 62, rgb(1,0.92f,0.35f), 1);
        if (sub) R.text(640, 124, sub, 24, rgb(0.85f,0.93f,1), 1);
    }

    void drawMenu() {
        drawMenuWorld();
        R.begin2D();
        R.rect(0, 0, VW, 720, rgb(0,0,0), 0.18f);
        drawTitle("ANIME RACER", "CELL-SHADED STREET RACING · 100% OFFLINE");
        panel(430, 180, 420, 420);
        if (btn(490, 220, 300, 66, "PLAY")) g.state = LEVELS;
        if (btn(490, 300, 300, 66, "GARAGE / SHOP")) g.state = GARAGE;
        if (btn(490, 380, 300, 66, "SETTINGS")) g.state = SETTINGS;
        if (btn(490, 460, 300, 66, "QUIT")) PostQuitMessage(0);
        R.text(640, 548, "WASD / ARROWS  ·  SPACE DRIFT  ·  SHIFT NITRO", 16, rgb(0.8f,0.9f,1), 1);
        R.text(1220, 24, "COINS  " + std::to_string(SV.coins), 26, rgb(1,0.9f,0.4f), 2);
    }

    void drawLevels() {
        drawMenuWorld();
        R.begin2D();
        R.rect(0, 0, VW, 720, rgb(0,0,0), 0.35f);
        drawTitle("SELECT TRACK", "Finish top 3 to unlock the next stage");
        for (int i = 0; i < 5; ++i) {
            float x = 40 + (i % 3) * 410, y = 180 + (i / 3) * 250;
            bool locked = i >= SV.unlockedLevels;
            panel(x, y, 380, 220, locked ? rgb(0.10f,0.10f,0.14f) : rgb(0.07f,0.11f,0.21f));
            R.text(x + 18, y + 16, std::to_string(i + 1).c_str(), 22, rgb(1,0.85f,0.3f));
            R.text(x + 18, y + 46, defs[i].name, 30, locked ? rgb(0.5f,0.5f,0.55f) : rgb(1,1,1));
            R.text(x + 18, y + 88, defs[i].sub, 18, rgb(0.7f,0.8f,0.95f));
            char b[128];
            std::snprintf(b, sizeof(b), "1ST REWARD  %d", defs[i].reward + 500);
            R.text(x + 18, y + 122, b, 18, rgb(1,0.9f,0.5f));
            std::string best = SV.bestLap[i] > 0 ? formatTime(SV.bestLap[i]) : "--:--";
            std::snprintf(b, sizeof(b), "BEST LAP  %s", best.c_str());
            R.text(x + 18, y + 150, b, 18, rgb(0.8f,0.9f,1));
            if (locked) R.text(x + 190, y + 180, "LOCKED", 22, rgb(1,0.4f,0.4f), 1);
            else if (btn(x + 100, y + 176, 180, 36, "RACE", 20)) { audioClick(); startRace(i); return; }
        }
        if (btn(40, 648, 160, 50, "BACK", 22)) g.state = MENU;
        R.text(1220, 24, "COINS  " + std::to_string(SV.coins), 26, rgb(1,0.9f,0.4f), 2);
    }

    void drawGarage() {
        drawMenuWorld();
        R.begin2D();
        R.rect(0, 0, VW, 720, rgb(0,0,0), 0.5f);
        drawTitle("GARAGE / SHOP", "Spend coins on faster machines · paint them your way");
        R.text(1220, 24, "COINS  " + std::to_string(SV.coins), 26, rgb(1,0.9f,0.4f), 2);
        panel(40, 172, 520, 500);
        for (int i = 0; i < 6; ++i) {
            float y = 186 + i * 72;
            bool owned = (SV.unlockedCars >> i) & 1;
            bool sel = i == SV.selectedCar;
            R.rect(52, y, 496, 64, sel ? rgb(0.14f,0.32f,0.55f) : rgb(0.09f,0.12f,0.22f));
            R.frame(52, y, 496, 64, sel ? rgb(1,0.9f,0.4f) : rgb(0.2f,0.4f,0.65f), 2);
            R.rect(62, y + 16, 32, 32, CARS[i].color);
            R.text(108, y + 6, CARS[i].name, 26, rgb(1,1,1));
            R.text(108, y + 36, owned ? (sel ? "EQUIPPED" : "OWNED") : ("PRICE " + std::to_string(CARS[i].price)),
                   18, owned ? rgb(0.4f,1,0.6f) : rgb(1,0.85f,0.4f));
            std::string label = sel ? "SELECTED" : (owned ? "EQUIP" : "BUY");
            if (btn(430, y + 14, 108, 38, label, 18)) {
                if (sel) { /* nothing */ }
                else if (owned) { SV.selectedCar = i; showMesh = R.uploadCar(models[CARS[i].model], PAINT[SV.selectedColor]); }
                else if (SV.coins >= CARS[i].price) {
                    SV.coins -= CARS[i].price;
                    SV.unlockedCars |= (1 << i);
                    SV.selectedCar = i;
                    showMesh = R.uploadCar(models[CARS[i].model], PAINT[SV.selectedColor]);
                    toast("UNLOCKED!", rgb(1,0.9f,0.3f), 640, 560);
                } else toast("NOT ENOUGH COINS", rgb(1,0.4f,0.4f), 640, 560);
                saveGame(SV);
            }
        }
        panel(600, 172, 640, 500);
        const CarDef& cd = CARS[SV.selectedCar];
        R.rect(618, 190, 604, 150, rgb(0.05f,0.08f,0.16f));
        R.text(640, 204, cd.name, 34, rgb(1,0.92f,0.4f));
        R.text(640, 248, cd.desc, 20, rgb(0.8f,0.9f,1));
        R.text(640, 290, "PAINT", 18, rgb(0.7f,0.85f,1));
        for (int i = 0; i < 6; ++i) {
            float x = 718 + i * 78;
            R.rect(x, 288, 64, 28, PAINT[i]);
            if (i == SV.selectedColor) R.frame(x, 288, 64, 28, rgb(1,1,1), 3);
            if (hover(x, 288, 64, 28) && inp.click) {
                inp.click = false;
                SV.selectedColor = i;
                showMesh = R.uploadCar(models[CARS[SV.selectedCar].model], PAINT[i]);
                saveGame(SV);
                audioClick();
            }
        }
        R.text(620, 350, "TOP SPEED", 20, rgb(1,1,1));
        statBar(840, 354, 360, (cd.top - 160) / 100, rgb(0.3f,0.8f,1));
        R.text(620, 396, "ACCELERATION", 20, rgb(1,1,1));
        statBar(840, 400, 360, (cd.accel - 6) / 4.5f, rgb(0.4f,1,0.5f));
        R.text(620, 442, "HANDLING", 20, rgb(1,1,1));
        statBar(840, 446, 360, (cd.handling - 0.8f) / 0.6f, rgb(1,0.85f,0.3f));
        R.text(620, 488, "DRIFT", 20, rgb(1,1,1));
        statBar(840, 492, 360, (cd.drift - 0.8f) / 0.9f, rgb(1,0.45f,0.8f));
        R.text(620, 560, "Tip: drifting fills your nitro meter,", 20, rgb(0.8f,0.9f,1));
        R.text(620, 590, "then release for a mini-turbo burst.", 20, rgb(0.8f,0.9f,1));
        if (btn(40, 24, 150, 48, "BACK", 22)) g.state = MENU;
    }

    void drawSettings() {
        drawMenuWorld();
        R.begin2D();
        R.rect(0, 0, VW, 720, rgb(0,0,0), 0.55f);
        drawTitle("SETTINGS", "Tune the game to your machine");
        panel(340, 180, 600, 440);
        auto slider = [&](float y, const char* label, int& val) {
            R.text(370, y, label, 24, rgb(1,1,1));
            R.rect(370, y + 40, 500, 20, rgb(0.12f,0.14f,0.22f));
            R.rect(370, y + 40, 500 * val / 100.0f, 20, rgb(0.2f,0.8f,1));
            R.frame(370, y + 40, 500, 20, rgb(0.6f,0.8f,1), 2);
            R.text(890, y + 36, std::to_string(val) + "%", 20, rgb(1,1,1));
            if (hover(370, y + 40, 500, 20) && inp.click) {
                inp.click = false;
                val = (int)clampf((inp.mx - 370) / 500 * 100, 0, 100);
                audioSetVolumes(SV.masterVolume / 100.0f, SV.sfxVolume / 100.0f);
                saveGame(SV);
            }
        };
        slider(220, "MASTER VOLUME", SV.masterVolume);
        slider(310, "SFX VOLUME", SV.sfxVolume);
        if (btn(370, 410, 500, 54, std::string("FULLSCREEN: ") + (SV.fullscreen ? "ON" : "OFF"), 24)) {
            SV.fullscreen ^= 1; applyFullscreen(SV.fullscreen != 0); saveGame(SV);
        }
        const char* q[3] = {"LOW", "MEDIUM", "HIGH"};
        if (btn(370, 482, 500, 54, std::string("QUALITY: ") + q[SV.quality], 24)) {
            SV.quality = (SV.quality + 1) % 3; saveGame(SV);
        }
        if (btn(370, 554, 500, 48, "BACK", 22)) g.state = MENU;
    }

    void drawPause() {
        drawRace();
        R.begin2D();
        R.rect(0, 0, VW, 720, rgb(0,0,0), 0.65f);
        drawTitle("PAUSED", "Take a breath, then get back out there");
        panel(430, 200, 420, 330);
        if (btn(490, 240, 300, 60, "RESUME")) g.state = RACE;
        if (btn(490, 316, 300, 60, "RETRY")) startRace(level);
        if (btn(490, 392, 300, 60, "SETTINGS")) { audioEngine(false); g.state = SETTINGS; }
        if (btn(490, 468, 300, 60, "QUIT RACE")) { audioEngine(false); g.state = MENU; }
    }

    void drawResults() {
        drawMenuWorld();
        R.begin2D();
        R.rect(0, 0, VW, 720, rgb(0,0,0), 0.55f);
        const char* ord[4] = {"1ST PLACE!", "2ND PLACE", "3RD PLACE", "4TH PLACE"};
        drawTitle(ord[lastPlace - 1], defs[level].name);
        panel(360, 180, 560, 420);
        char b[128];
        std::snprintf(b, sizeof(b), "RACE TIME   %s", formatTime(finishTime).c_str());
        R.text(640, 230, b, 28, rgb(1,1,1), 1);
        std::snprintf(b, sizeof(b), "COINS EARNED   +%d", earned);
        R.text(640, 276, b, 28, rgb(1,0.9f,0.4f), 1);
        if (lastPlace <= 3 && SV.unlockedLevels < 5)
            R.text(640, 322, "NEXT TRACK UNLOCKED!", 24, rgb(0.4f,1,0.6f), 1);
        if (btn(430, 370, 420, 56, lastPlace <= 3 && level + 1 < SV.unlockedLevels ? "NEXT TRACK" : "RETRY")) {
            if (lastPlace <= 3 && level + 1 < SV.unlockedLevels) startRace(level + 1);
            else startRace(level);
            return;
        }
        if (btn(430, 440, 420, 56, "GARAGE")) g.state = GARAGE;
        if (btn(430, 510, 420, 56, "MAIN MENU")) g.state = MENU;
    }

    void draw() {
        switch (g.state) {
            case MENU: drawMenu(); break;
            case LEVELS: drawLevels(); break;
            case GARAGE: drawGarage(); break;
            case SETTINGS: drawSettings(); break;
            case RACE: drawRace(); break;
            case PAUSE: drawPause(); break;
            case RESULTS: drawResults(); break;
        }
    }
};

void Game::init(HWND h) { hwnd = h; p = new Impl(*this); p->init(h); }
void Game::update(float dt) { if (p) p->update(dt); }
void Game::draw() { if (p) p->draw(); }
void Game::shutdown() { if (p) { p->shutdown(); delete p; p = nullptr; } }
void Game::onKey(int vk, bool down) { if (p) in.keys[vk] = down; }
