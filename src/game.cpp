#include "game.h"
#include "json.h"
#include "glb.h"
#include "audio.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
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
    float bx0 = 0, bx1 = 0, bz0 = 0, bz1 = 0;   // waypoint bounds, for map framing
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
        bx0 = bz0 = 1e9f; bx1 = bz1 = -1e9f;
        for (const V2& w : wp) {
            bx0 = std::min(bx0, w.x); bx1 = std::max(bx1, w.x);
            bz0 = std::min(bz0, w.z); bz1 = std::max(bz1, w.z);
        }

        // Ground checker, low cost: a single flat mesh.
        MB g;
        // One huge far plane under the checker so the horizon never shows a
        // hard edge of the tile grid � the fog swallows it.
        g.quad({-1600, -1600}, {1600, -1600}, {1600, 1600}, {-1600, 1600}, -0.14f, def.groundB);
        for (int x = -440; x < 440; x += 40)
            for (int z = -440; z < 440; z += 40)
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
    int builtLevel = -1;
    Model models[4];
    Mesh carMeshes[4][6];          // uploadCar results, cached per model+paint
    bool carMeshDone[4][6]{};
    Mesh showMesh;
    std::vector<Racer> racers;
    Particle pool[160];
    int particleHead = 0;
    std::vector<FloatText> floats;
    int level = 0;
    float raceTime = 0;
    float camX = 0, camZ = -20;
    float camFov = 64.0f, camShake = 0.0f, camPull = 0.0f;
    float lastDt = 1.0f / 60.0f;
    bool prevKeys[256]{};
    int focus = 0;             // keyboard-focused control on the current screen
    bool kbActivate = false;   // Enter/Space was pressed this frame
    bool prevFullscreen = false;
    int lastPlace = 1;
    int earned = 0;
    float finishTime = 0;

    Impl(Game& game) : g(game), R(game.r), inp(game.in), SV(game.save) {}

    bool pressed(int vk) const { return inp.keys[vk] && !prevKeys[vk]; }

    void setState(GameState s) { g.state = s; focus = 0; kbActivate = false; }

    // Recolouring a 10k-triangle model every time the paint changed was slow
    // enough to hitch the garage; the result only depends on model + paint.
    const Mesh& carMesh(int model, int paint) {
        if (!carMeshDone[model][paint]) {
            carMeshes[model][paint] = R.uploadCar(models[model], PAINT[paint]);
            carMeshDone[model][paint] = true;
        }
        return carMeshes[model][paint];
    }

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
        builtLevel = 0;
        showMesh = carMesh(CARS[SV.selectedCar].model, SV.selectedColor);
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
        p.p = pos; p.y = 0.35f;
        p.vx = (std::sin((float)particleHead) * 1.1f);
        p.vz = (std::cos((float)particleHead * 1.3f) * 1.1f);
        p.vy = 1.1f;
        p.life = p.maxLife = 0.55f;
        p.size = size; p.c = c;
    }

    void startRace(int lvl) {
        level = clampf(lvl, 0, SV.unlockedLevels - 1);
        if (builtLevel != level) {
            track.def = defs[level];
            track.build(R);          // geometry only depends on the track
            builtLevel = level;
        }
        raceTime = 0;
        racers.clear();
        floats.clear();
        for (int i = 0; i < RACERS; ++i) {
            Racer c{};
            c.ai = i > 0;
            c.car = i == 0 ? SV.selectedCar : (level + i * 2) % 6;
            int paintIdx = i == 0 ? SV.selectedColor : (level + i + 2) % 6;
            c.color = PAINT[paintIdx];
            c.skill = defs[level].aiSkill * (0.94f + i * 0.025f);
            // Two-by-two grid: the two fastest slots on the front row, the player
            // and one rival behind them. Everything stays in front of the chase
            // camera, which used to sit inside the back row.
            bool frontRow = (i == 1 || i == 2);
            bool leftCol = (i == 0 || i == 1);
            V2 base = track.wp[0];
            V2 side = perp(track.dir[0]);
            c.pos = base - track.dir[0] * (frontRow ? 4.0f : 11.5f)
                    + side * (leftCol ? -3.4f : 3.4f);
            c.heading = std::atan2(track.dir[0].x, track.dir[0].z);
            c.nextCp = 1;
            c.mesh = carMesh(CARS[c.car].model, paintIdx);
            racers.push_back(std::move(c));
        }
        // Dev/attract hook: let the AI drive the player's car so a full race can
        // be exercised headlessly by the AR_SHOT harness.
        if (std::getenv("AR_AUTO")) racers[0].ai = true;
        // The chase camera is rigid: place it immediately behind the car.
        Racer& start = racers[0];
        V2 sf{std::sin(start.heading), std::cos(start.heading)};
        camX = start.pos.x - sf.x * 11.5f;
        camZ = start.pos.z - sf.z * 11.5f;
        setState(RACE);
        audioSetEngine(true, 0.0f, 0.3f);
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
            boost = (inp.keys[VK_SHIFT] || inp.keys[VK_LSHIFT] || inp.keys[VK_RSHIFT]) && c.nitro > 1;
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

        // A slide needs speed *and* steering input � just tapping the handbrake
        // at cruising speed should not light up the drift readout.
        if (hand && c.speed > 11.5f && std::fabs(steer) > 0.15f) {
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
            p.size += dt * 0.9f;
        }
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
            setState(RESULTS);
            audioSetEngine(false, 0.0f, 0.0f);
            if (lastPlace == 1) audioBoost();
        }
    }

    void update(float dt) {
        animT += dt;
        lastDt = dt;
        for (FloatText& f : floats) f.life -= dt;
        floats.erase(std::remove_if(floats.begin(), floats.end(),
                                    [](const FloatText& f) { return f.life <= 0; }), floats.end());
        if (pressed(VK_F11)) { SV.fullscreen ^= 1; applyFullscreen(SV.fullscreen != 0); saveGame(SV); }
        if (SV.fullscreen != (int)prevFullscreen) {
            prevFullscreen = SV.fullscreen != 0;
            applyFullscreen(prevFullscreen);
        }
        if (g.state == RACE && pressed(VK_ESCAPE)) setState(PAUSE);
        else if (g.state == PAUSE && pressed(VK_ESCAPE)) setState(RACE);
        else if ((g.state == LEVELS || g.state == GARAGE || g.state == SETTINGS) && pressed(VK_ESCAPE))
            setState(MENU);

        // Arrow keys / Enter drive every menu, just like the mouse does.
        auto navVertical = [&](int count) {
            if (count < 1) return;
            if (pressed(VK_DOWN) || pressed('S')) { focus = (focus + 1) % count; audioClick(); }
            if (pressed(VK_UP) || pressed('W')) { focus = (focus + count - 1) % count; audioClick(); }
            if (pressed(VK_RETURN) || pressed(VK_SPACE)) kbActivate = true;
        };
        switch (g.state) {
            case MENU: navVertical(4); break;
            case LEVELS: {
                if (pressed(VK_LEFT) || pressed('A')) { focus = (focus + 4) % 5; audioClick(); }
                if (pressed(VK_RIGHT) || pressed('D')) { focus = (focus + 1) % 5; audioClick(); }
                if (pressed(VK_UP) || pressed('W')) { focus = (focus + 2) % 5; audioClick(); }
                if (pressed(VK_DOWN) || pressed('S')) { focus = (focus + 3) % 5; audioClick(); }
                if (pressed(VK_RETURN) || pressed(VK_SPACE)) kbActivate = true;
                break;
            }
            case GARAGE: navVertical(6); break;
            case SETTINGS: {
                navVertical(5);
                int dir = (pressed(VK_RIGHT) || pressed('D')) ? 1 : ((pressed(VK_LEFT) || pressed('A')) ? -1 : 0);
                if (dir) {
                    if (focus == 0) SV.masterVolume = (int)clampf(SV.masterVolume + dir * 5, 0, 100);
                    else if (focus == 1) SV.sfxVolume = (int)clampf(SV.sfxVolume + dir * 5, 0, 100);
                    if (focus <= 1) {
                        audioSetVolumes(SV.masterVolume / 100.0f, SV.sfxVolume / 100.0f);
                        saveGame(SV);
                        audioClick();
                    }
                }
                break;
            }
            case PAUSE: navVertical(4); break;
            case RESULTS: navVertical(3); break;
            default: break;
        }

        // Music follows the screen; the engine tone follows the revs.
        int wantTheme = -1;
        if (g.state == RACE || g.state == PAUSE || g.state == RESULTS) wantTheme = level;
        audioSetMusic(wantTheme);
        if (g.state == RACE && !racers.empty()) {
            const Racer& me = racers[0];
            bool throttle = inp.keys['W'] || inp.keys[VK_UP];
            bool boost = me.boosting || me.miniTurbo > 0;
            audioSetEngine(true, clampf(me.speed / 22.0f, 0, 1),
                           boost ? 1.0f : (throttle ? 0.85f : 0.35f));
        } else if (g.state != RACE) {
            audioSetEngine(false, 0, 0);
        }

        if (g.state == RACE) { updateRace(dt); }
        else if (g.state == PAUSE && pressed('R')) startRace(level);
        else if (g.state == RESULTS && pressed(VK_RETURN)) {
            if (lastPlace <= 3 && level + 1 < SV.unlockedLevels) startRace(level + 1);
            else startRace(level);
        } else if (g.state == MENU && pressed(VK_RETURN)) setState(LEVELS);

        for (int i = 0; i < 256; ++i) prevKeys[i] = inp.keys[i];
    }

    // ---------- UI helpers ----------
    float animT = 0;                       // free-running clock for menu motion
    static constexpr Color C_TEXT = rgb(0.95f, 0.97f, 1.00f);
    static constexpr Color C_DIM  = rgb(0.60f, 0.71f, 0.87f);
    static constexpr Color C_GOLD = rgb(1.00f, 0.86f, 0.32f);
    static constexpr Color C_ACC  = rgb(0.32f, 0.84f, 1.00f);
    static constexpr Color C_GOOD = rgb(0.42f, 1.00f, 0.62f);
    static constexpr Color C_BAD  = rgb(1.00f, 0.42f, 0.42f);

    bool hover(float x, float y, float w, float h) const {
        return inp.mx >= x && inp.mx <= x + w && inp.my >= y && inp.my <= y + h;
    }

    // Vertical gradient quad. The 2D pass has vertex arrays switched off, so
    // plain immediate-mode colours work here.
    void vgrad(float x, float y, float w, float h, Color top, Color bot, float a = 1.0f) {
        glDisable(GL_TEXTURE_2D);
        glBegin(GL_QUADS);
        glColor4f(top.r, top.g, top.b, a); glVertex2f(x, y); glVertex2f(x + w, y);
        glColor4f(bot.r, bot.g, bot.b, a); glVertex2f(x + w, y + h); glVertex2f(x, y + h);
        glEnd();
    }

    // Horizontal fade: same colour, alpha from aLeft to aRight.
    void hgrad(float x, float y, float w, float h, Color c, Color, float aLeft, float aRight) {
        glDisable(GL_TEXTURE_2D);
        glBegin(GL_QUADS);
        glColor4f(c.r, c.g, c.b, aLeft);  glVertex2f(x, y); glVertex2f(x, y + h);
        glColor4f(c.r, c.g, c.b, aRight); glVertex2f(x + w, y + h); glVertex2f(x + w, y);
        glEnd();
    }

    void shadowText(float x, float y, const std::string& s, float px, Color c, int align = 0, float a = 1.0f) {
        R.text(x + 2, y + 3, s, px, rgb(0.01f, 0.02f, 0.05f), align, 0.55f * a);
        R.text(x, y, s, px, c, align, a);
    }

    // Fills the whole window, including the letterbox bars that appear when the
    // window is not exactly 16:9 (otherwise stale pixels stay on screen).
    void fillScreen(Color c, float a = 1.0f) {
        R.rect(-400, -400, 2080, 1520, c, a);
    }

    // A 2D line with its own alpha (Renderer::line is opaque).
    void speedLine(float x1, float y1, float x2, float y2, Color c, float thick, float a) {
        float dx = x2 - x1, dy = y2 - y1;
        float len = std::sqrt(dx * dx + dy * dy) + 1e-4f;
        float px = -dy / len * thick * 0.5f, py = dx / len * thick * 0.5f;
        glDisable(GL_TEXTURE_2D);
        glColor4f(c.r, c.g, c.b, a);
        glBegin(GL_QUADS);
        glVertex2f(x1 + px, y1 + py); glVertex2f(x2 + px, y2 + py);
        glVertex2f(x2 - px, y2 - py); glVertex2f(x1 - px, y1 - py);
        glEnd();
    }

    // Screen background for the menu screens that are not showing a full 3D view.
    void backdrop() {
        vgrad(-400, -400, 2080, 1520, rgb(0.07f, 0.09f, 0.19f), rgb(0.02f, 0.03f, 0.07f));
        // soft coloured glow in the top-left corner (many thin rings = no banding)
        glDisable(GL_TEXTURE_2D);
        for (int i = 0; i < 40; ++i) {
            float k = (float)(i + 1) / 40.0f;
            glColor4f(0.16f, 0.38f, 0.78f, 0.012f);
            glBegin(GL_TRIANGLE_FAN);
            glVertex2f(120, 40);
            for (int a = 0; a <= 32; ++a) {
                float ang = (float)a / 32.0f * 6.2831853f;
                glVertex2f(120 + std::cos(ang) * 760.0f * k, 40 + std::sin(ang) * 520.0f * k);
            }
            glEnd();
        }
    }

    void panel(float x, float y, float w, float h, Color c = rgb(0.09f, 0.13f, 0.24f), float a = 0.95f) {
        R.rect(x + 5, y + 6, w, h, rgb(0, 0, 0), 0.35f * a);
        vgrad(x, y, w, h, c, Color{c.r * 0.58f, c.g * 0.58f, c.b * 0.66f}, a);
        vgrad(x + 1, y + 1, w - 2, 2, rgb(1, 1, 1), rgb(1, 1, 1), 0.16f * a);
        R.frame(x, y, w, h, rgb(0.22f, 0.47f, 0.80f), 2);
    }

    bool btn(float x, float y, float w, float h, const std::string& label, float px = 26,
             bool primary = true, int idx = -1) {
        bool mouseIn = hover(x, y, w, h);
        if (idx >= 0 && mouseIn) focus = idx;          // hovering moves the keyboard focus too
        bool focused = (idx >= 0 && focus == idx);
        bool hov = mouseIn || focused;
        Color top = primary ? (hov ? rgb(0.24f, 0.52f, 0.92f) : rgb(0.14f, 0.24f, 0.45f))
                            : (hov ? rgb(0.17f, 0.27f, 0.45f) : rgb(0.09f, 0.12f, 0.22f));
        Color bot = primary ? (hov ? rgb(0.11f, 0.31f, 0.70f) : rgb(0.07f, 0.13f, 0.29f))
                            : (hov ? rgb(0.10f, 0.17f, 0.31f) : rgb(0.05f, 0.07f, 0.15f));
        R.rect(x + 2, y + 3, w, h, rgb(0, 0, 0), 0.32f);
        vgrad(x, y, w, h, top, bot);
        vgrad(x + 1, y + 1, w - 2, h * 0.44f, rgb(1, 1, 1), rgb(1, 1, 1), hov ? 0.13f : 0.06f);
        R.frame(x, y, w, h, hov ? C_GOLD : rgb(0.28f, 0.52f, 0.86f), 2);
        float ty = y + h / 2 - px * 0.36f;
        R.text(x + w / 2 + 1, ty + 2, label, px, rgb(0, 0, 0), 1, 0.40f);
        R.text(x + w / 2, ty, label, px, hov ? rgb(1.0f, 0.98f, 0.92f) : rgb(0.90f, 0.95f, 1.0f), 1);
        if (focused && kbActivate) { kbActivate = false; audioClick(); return true; }
        if (mouseIn && inp.click) { inp.click = false; audioClick(); return true; }
        return false;
    }

    void statBar(float x, float y, float w, float h, float v, Color c) {
        v = clampf(v, 0.0f, 1.0f);
        R.rect(x, y, w, h, rgb(0.11f, 0.14f, 0.23f));
        float fw = w * v;
        if (fw > 1.0f) {
            vgrad(x, y, fw, h, Color{c.r * 1.1f, c.g * 1.1f, c.b * 1.1f}, Color{c.r * 0.75f, c.g * 0.75f, c.b * 0.8f});
            vgrad(x, y, fw, h * 0.45f, rgb(1, 1, 1), rgb(1, 1, 1), 0.16f);
        }
        R.frame(x, y, w, h, rgb(0.32f, 0.44f, 0.62f), 1);
    }

    // Small coin indicator used in the corners of the menu screens.
    void coinChip(float rightX, float y, int coins) {
        std::string s = std::to_string(coins);
        float w = 96 + R.textWidth(s, 22);
        float x = rightX - w;
        panel(x, y, w, 40, rgb(0.11f, 0.14f, 0.24f), 0.90f);
        R.rect(x + 12, y + 12, 16, 16, C_GOLD);
        R.frame(x + 12, y + 12, 16, 16, rgb(0.6f, 0.45f, 0.05f), 1);
        R.text(x + 40, y + 9, s, 22, C_GOLD);
    }

    void drawTitle(const char* title, const char* sub) {
        shadowText(640, 34, title, 52, C_GOLD, 1);
        if (sub) R.text(640, 96, sub, 20, C_DIM, 1);
        // underline
        float tw = R.textWidth(title, 52);
        vgrad(640 - tw * 0.5f, 88, tw, 3, C_ACC, rgb(0.1f, 0.4f, 0.8f), 0.9f);
    }

    void drawFloats() {
        for (const FloatText& f : floats)
            shadowText(f.x, f.y - (1.6f - f.life) * 34, f.s, 40, f.c, 1, clampf(f.life * 1.4f, 0, 1));
    }

    // ---------- 3D scenes ----------
    void drawWorld(float ex, float ey, float ez, float tx, float ty, float tz, float fov = 68.0f) {
        const TrackDef& d = track.def;
        R.begin3D(d.skyTop, d.skyBottom, fov);
        R.setCamera(ex, ey, ez, tx, ty, tz);
        R.drawMesh(track.ground);
        R.drawMesh(track.road);
        R.drawMesh(track.props);
    }

    // Slow orbit around the whole circuit, framed so the loop sits in the right
    // two thirds of the screen (the menu column owns the left third).
    void drawOverview(float shiftRight) {
        float cx = (track.bx0 + track.bx1) * 0.5f;
        float cz = (track.bz0 + track.bz1) * 0.5f;
        float span = std::max(track.bx1 - track.bx0, track.bz1 - track.bz0) + 24.0f;
        float radius = span * 0.5f;
        float yaw = 0.55f + std::sin(animT * 0.22f) * 0.42f;
        float dist = radius * 2.45f, height = radius * 1.62f;
        float ex = cx + std::sin(yaw) * dist;
        float ez = cz + std::cos(yaw) * dist;
        // Slide camera and target along the camera's right vector so the track
        // ends up off-centre without distorting the perspective.
        float fx = cx - ex, fy = -height, fz = cz - ez;
        float fl = std::sqrt(fx * fx + fy * fy + fz * fz) + 1e-5f;
        fx /= fl; fz /= fl;
        float rx = -fz, rz = fx;
        ex += rx * shiftRight; ez += rz * shiftRight;
        cx += rx * shiftRight; cz += rz * shiftRight;
        // The overview camera sits far from the circuit, so the default racing
        // haze would wash the whole map out. Push the fog band back for it.
        R.setFog(radius * 3.4f, radius * 8.0f);
        drawWorld(ex, height, ez, cx, 0.0f, cz);
        R.setFog(150.0f, 420.0f);
        V2 p = track.wp[0];
        R.drawCar(showMesh, p.x, p.z, std::atan2(track.dir[0].x, track.dir[0].z),
                  1.0f, SV.quality > 0, true);
    }

    // Live 3D preview inside a UI rectangle: the selected car on the grid.
    void drawGarageView(float vx, float vy, float vw, float vh) {
        const TrackDef& d = track.def;
        R.begin3DView(d.skyTop, d.skyBottom, 34.0f, vx, vy, vw, vh);
        V2 p = track.wp[track.count() / 5];
        float camAng = std::atan2(track.dir[track.count() / 5].x, track.dir[track.count() / 5].z) + 0.95f;
        float ex = p.x + std::sin(camAng) * 7.4f, ez = p.z + std::cos(camAng) * 7.4f;
        R.setCamera(ex, 2.3f, ez, p.x, 1.0f, p.z);
        R.drawMesh(track.ground);
        R.drawMesh(track.road);
        R.drawMesh(track.props);
        R.drawCar(showMesh, p.x, p.z, animT * 0.45f, 1.0f, SV.quality > 0, true);
        R.begin2D();
        R.frame(vx - 3, vy - 3, vw + 6, vh + 6, rgb(0.24f, 0.50f, 0.85f), 3);
        R.frame(vx - 6, vy - 6, vw + 12, vh + 12, rgb(0.10f, 0.18f, 0.34f), 3);
    }

    void drawRace() {
        Racer& me = racers[0];
        V2 fwd{std::sin(me.heading), std::cos(me.heading)};
        // --- speed feel: the lens opens up and the camera drops back ---
        float sp = clampf(me.speed / 24.0f, 0.0f, 1.0f);
        float boosting = (me.boosting || me.miniTurbo > 0) ? 1.0f : 0.0f;
        float k = 1.0f - std::exp(-lastDt * 5.0f);
        camFov += ((62.0f + 15.0f * sp + 9.0f * boosting) - camFov) * k;
        camPull += ((sp * 1.7f + boosting * 1.1f) - camPull) * k;
        camShake += (boosting - camShake) * k;

        float camDist = 11.0f + camPull;
        camX = me.pos.x - fwd.x * camDist;
        camZ = me.pos.z - fwd.z * camDist;
        float cy = 4.6f - camPull * 0.25f;
        float shake = camShake * 0.09f + sp * 0.02f;
        float sx = std::sin(animT * 61.0f) * shake, sy2 = std::cos(animT * 47.0f) * shake;
        drawWorld(camX + sx, cy + sy2, camZ + sy2, me.pos.x + fwd.x * (6.0f + sp * 4.0f),
                  1.5f, me.pos.z + fwd.z * (6.0f + sp * 4.0f), camFov);
        for (Racer& c : racers) R.drawCar(c.mesh, c.pos.x, c.pos.z, c.heading, 1.0f, SV.quality > 0, SV.quality > 0);
        for (const Particle& p : pool)
            if (p.life > 0) R.drawBillboard(p.p.x, p.y, p.p.z, p.size, p.c,
                                            clampf(p.life / p.maxLife, 0, 1) * 0.34f);
        R.begin2D();
        drawHUD();
    }

    // ---------- HUD ----------
    void drawMinimap(float x, float y, float size) {
        panel(x, y, size, size, rgb(0.05f, 0.07f, 0.14f), 0.92f);
        float loX = 1e9f, hiX = -1e9f, loZ = 1e9f, hiZ = -1e9f;
        for (V2 w : track.wp) {
            loX = std::min(loX, w.x); hiX = std::max(hiX, w.x);
            loZ = std::min(loZ, w.z); hiZ = std::max(hiZ, w.z);
        }
        const float PAD = 14.0f;
        float sx = (size - 2 * PAD) / std::max(1.0f, hiX - loX);
        float sz = (size - 2 * PAD) / std::max(1.0f, hiZ - loZ);
        float s = std::min(sx, sz);
        float ox = x + (size - (hiX - loX) * s) * 0.5f;
        float oy = y + (size - (hiZ - loZ) * s) * 0.5f;
        auto map = [&](V2 p) { return V2{ox + (p.x - loX) * s, oy + (p.z - loZ) * s}; };
        // Track ribbon: dark casing first, then the bright line on top.
        for (int pass = 0; pass < 2; ++pass) {
            Color c = pass == 0 ? rgb(0.10f, 0.14f, 0.22f) : rgb(0.42f, 0.66f, 0.92f);
            float th = pass == 0 ? 6.0f : 3.0f;
            for (size_t i = 0; i < track.wp.size(); i += 2) {
                V2 a = map(track.wp[i]), b = map(track.wp[(i + 2) % track.wp.size()]);
                R.line(a.x, a.z, b.x, b.z, c, th);
            }
        }
        // Start / finish tick.
        V2 s0 = map(track.wp[0]);
        R.rect(s0.x - 5, s0.z - 5, 10, 10, rgb(1, 1, 1));
        auto dot = [&](V2 p) {
            V2 q = map(p);
            q.x = clampf(q.x, x + 6, x + size - 6);
            q.z = clampf(q.z, y + 6, y + size - 6);
            return q;
        };
        for (size_t i = 1; i < racers.size(); ++i) {
            V2 q = dot(racers[i].pos);
            R.rect(q.x - 4, q.z - 4, 8, 8, rgb(0.05f, 0.05f, 0.10f));
            R.rect(q.x - 3, q.z - 3, 6, 6, racers[i].color);
        }
        V2 q = dot(racers[0].pos);
        R.rect(q.x - 6, q.z - 6, 12, 12, rgb(0.04f, 0.04f, 0.08f));
        R.rect(q.x - 4, q.z - 4, 8, 8, rgb(1.0f, 0.30f, 0.30f));
    }

    void drawHUD() {
        Racer& me = racers[0];
        const char* ord[4] = {"1st", "2nd", "3rd", "4th"};

        // --- top-left: lap + position ---
        panel(20, 16, 236, 108);
        R.text(36, 26, "LAP", 16, C_DIM);
        R.text(36, 46, std::to_string(std::min(LAPS, me.lap + 1)) + "/" + std::to_string(LAPS), 34, C_TEXT);
        R.text(126, 26, "POS", 16, C_DIM);
        R.text(126, 44, std::string(ord[me.place - 1]) + " / 4", 30,
               me.place == 1 ? C_GOLD : C_TEXT);
        R.text(36, 92, "BEST " + (SV.bestLap[level] > 0 ? formatTime(SV.bestLap[level]) : std::string("--:--")),
               15, C_DIM);

        // --- top-right: clock + minimap ---
        panel(1002, 16, 258, 46, rgb(0.08f, 0.11f, 0.20f), 0.90f);
        R.text(1020, 26, "TIME", 15, C_DIM);
        R.text(1082, 20, formatTime(me.raceTime), 26, C_TEXT);
        drawMinimap(1002, 70, 210);

        // --- bottom-left: speed + nitro ---
        panel(20, 560, 320, 140);
        int kmh = (int)(me.speed / 0.092f);
        R.text(38, 572, std::to_string(kmh), 64, C_TEXT);
        R.text(38 + R.textWidth(std::to_string(kmh), 64) + 10, 604, "KM/H", 20, C_ACC);
        statBar(38, 646, 216, 16, me.speed / 24.0f, rgb(0.35f, 0.80f, 1.0f));
        R.text(38, 672, "NITRO", 14, C_DIM);
        statBar(96, 672, 158, 14, me.nitro / 100.0f,
                me.nitro > 50 ? rgb(0.25f, 0.95f, 0.80f) : rgb(1.0f, 0.55f, 0.20f));

        // --- bottom-right hint ---
        panel(1128, 664, 132, 40, rgb(0.08f, 0.11f, 0.20f), 0.88f);
        R.text(1194, 675, "ESC PAUSE", 15, C_DIM, 1);

        // Small drift chip at the top centre with its charge meter (it used to
        // be a big word right over the car, triggered by any handbrake tap).
        if (me.drifting && me.driftCharge > 0.05f) {
            float cw = 164, chh = 40;
            float cx = 640 - cw * 0.5f, cy = 20;
            panel(cx, cy, cw, chh, rgb(0.10f, 0.13f, 0.22f), 0.88f);
            bool ready = me.driftCharge >= 0.75f;
            R.text(640, cy + 6, ready ? "TURBO READY" : "DRIFTING", 15,
                   ready ? rgb(0.35f, 1.0f, 0.85f) : rgb(1.0f, 0.82f, 0.30f), 1);
            statBar(cx + 14, cy + 27, cw - 28, 7, clampf(me.driftCharge / 0.75f, 0, 1),
                    ready ? rgb(0.35f, 1.0f, 0.85f) : rgb(1.0f, 0.80f, 0.30f));
        }
        // Radial speed streaks. They ramp in with speed (not only on boost) so
        // the last third of the speed range really reads as "fast".
        float sp = clampf(me.speed / 24.0f, 0.0f, 1.0f);
        float boostNow = (me.boosting || me.miniTurbo > 0) ? 1.0f : 0.0f;
        float streak = clampf((sp - 0.55f) / 0.45f, 0.0f, 1.0f) * 0.45f + boostNow * 0.45f;
        if (streak > 0.02f) {
            for (int i = 0; i < 44; ++i) {
                float ang = (float)i * 2.39996f;                 // golden angle spread
                float ph = std::fmod(animT * (1.1f + sp) + i * 0.137f, 1.0f);
                float r = 760.0f - ph * 380.0f;
                float len = 34.0f + 70.0f * ph;
                float cx0 = std::cos(ang), sy0 = std::sin(ang) * 0.72f;
                float x1 = 640.0f + cx0 * r, y1 = 360.0f + sy0 * r;
                float x2 = 640.0f + cx0 * (r - len), y2 = 360.0f + sy0 * (r - len);
                if (x1 < -60 || x1 > 1340 || y1 < -60 || y1 > 780) continue;
                if (r < 300.0f) continue;                       // keep the middle clean
                float a = streak * (0.14f + 0.42f * ph);
                Color c = boostNow > 0.5f ? rgb(0.65f, 0.95f, 1.0f) : rgb(1, 1, 1);
                speedLine(x1, y1, x2, y2, c, 2.0f + 2.0f * ph, a);
            }
        }
        if (boostNow > 0.5f) shadowText(640, 372, "BOOST!", 40, rgb(0.3f, 1, 0.9f), 1);
        drawFloats();
    }

    // ---------- Screens ----------
    void drawMenu() {
        drawOverview(-118.0f);
        R.begin2D();
        // Left scrim so the menu column reads over the 3D world. One quad with
        // per-vertex alpha gives a smooth fade (stacked strips showed seams).
        hgrad(-400, -400, 580, 1520, rgb(0.03f, 0.05f, 0.11f), rgb(0.03f, 0.05f, 0.11f), 0.96f, 0.96f);
        hgrad(180, -400, 520, 1520, rgb(0.03f, 0.05f, 0.11f), rgb(0.03f, 0.05f, 0.11f), 0.96f, 0.0f);

        shadowText(56, 62, "ANIME RACER", 68, C_GOLD);
        vgrad(58, 146, 330, 4, C_GOLD, rgb(0.7f, 0.35f, 0.1f), 0.9f);
        R.text(58, 162, "CELL-SHADED STREET RACING", 19, C_DIM);
        R.text(58, 188, "100% OFFLINE  ·  NO ENGINE, NO DLLS", 17, rgb(0.45f, 0.55f, 0.72f));

        if (btn(56, 244, 330, 64, "PLAY", 26, true, 0)) setState(LEVELS);
        if (btn(56, 320, 330, 64, "GARAGE / SHOP", 24, true, 1)) setState(GARAGE);
        if (btn(56, 396, 330, 64, "SETTINGS", 24, true, 2)) setState(SETTINGS);
        if (btn(56, 472, 330, 64, "QUIT", 24, false, 3)) PostQuitMessage(0);

        R.text(58, 566, "WASD / ARROWS   DRIVE", 16, C_DIM);
        R.text(58, 590, "SPACE   HANDBRAKE DRIFT", 16, C_DIM);
        R.text(58, 614, "SHIFT   NITRO BOOST", 16, C_DIM);
        coinChip(1244, 24, SV.coins);
        R.text(1244, 676, "v1.0", 16, rgb(0.35f, 0.42f, 0.55f), 2);
    }

    // Little smoothed track outline used on the level cards.
    void trackPreview(int idx, float x, float y, float w, float h, Color c) {
        const std::vector<V2>& ctrl = defs[idx].ctrl;
        int n = (int)ctrl.size();
        if (n < 3) return;
        float loX = 1e9f, hiX = -1e9f, loZ = 1e9f, hiZ = -1e9f;
        for (const V2& p : ctrl) {
            loX = std::min(loX, p.x); hiX = std::max(hiX, p.x);
            loZ = std::min(loZ, p.z); hiZ = std::max(hiZ, p.z);
        }
        float s = std::min(w / std::max(1.0f, hiX - loX), h / std::max(1.0f, hiZ - loZ));
        float ox = x + (w - (hiX - loX) * s) * 0.5f;
        float oy = y + (h - (hiZ - loZ) * s) * 0.5f;
        auto m = [&](V2 p) { return V2{ox + (p.x - loX) * s, oy + (p.z - loZ) * s}; };
        V2 prev = m(ctrl[0]);
        for (int i = 0; i < n; ++i) {
            V2 a = ctrl[(i - 1 + n) % n], b = ctrl[i], cc = ctrl[(i + 1) % n], d = ctrl[(i + 2) % n];
            for (int k = 1; k <= 6; ++k) {
                V2 p = m(catmull(a, b, cc, d, (float)k / 6.0f));
                R.line(prev.x, prev.z, p.x, p.z, c, 3);
                prev = p;
            }
        }
        V2 st = m(ctrl[0]);
        R.rect(st.x - 3, st.z - 3, 6, 6, rgb(1, 1, 1));
    }

    void drawLevels() {
        R.begin2D();
        backdrop();
        drawTitle("SELECT TRACK", "Finish in the top 3 to unlock the next circuit");
        coinChip(1244, 24, SV.coins);

        for (int i = 0; i < 5; ++i) {
            bool locked = i >= SV.unlockedLevels;
            float x, y;
            if (i < 3) { x = 62.0f + i * 392.0f; y = 152.0f; }
            else { x = 258.0f + (i - 3) * 392.0f; y = 398.0f; }
            const float w = 372, h = 226;
            if (hover(x, y, w, h)) focus = i;
            bool hov = !locked && focus == i;
            panel(x, y, w, h, locked ? rgb(0.10f, 0.11f, 0.16f) : rgb(0.09f, 0.13f, 0.24f),
                  locked ? 0.88f : 0.95f);
            if (hov) R.frame(x, y, w, h, C_GOLD, 2);

            // stage badge
            R.rect(x + 16, y + 14, 30, 26, locked ? rgb(0.2f, 0.2f, 0.25f) : C_GOLD);
            R.text(x + 31, y + 18, std::to_string(i + 1), 19, rgb(0.05f, 0.06f, 0.12f), 1);

            R.text(x + 58, y + 14, defs[i].name, 25, locked ? rgb(0.45f, 0.46f, 0.52f) : C_TEXT);
            R.text(x + 18, y + 52, defs[i].sub, 15, locked ? rgb(0.38f, 0.4f, 0.46f) : C_DIM);

            trackPreview(i, x + w - 100, y + 12, 86, 86,
                         locked ? rgb(0.28f, 0.30f, 0.36f) : trackAccent(i));

            char b[160];
            std::snprintf(b, sizeof(b), "1ST PRIZE   %d", defs[i].reward + 500);
            R.text(x + 18, y + 84, b, 16, locked ? rgb(0.4f, 0.4f, 0.46f) : rgb(1.0f, 0.88f, 0.45f));
            std::string best = SV.bestLap[i] > 0 ? formatTime(SV.bestLap[i]) : std::string("--:--");
            R.text(x + 18, y + 108, "BEST LAP   " + best, 16, locked ? rgb(0.4f, 0.4f, 0.46f) : rgb(0.75f, 0.86f, 1.0f));

            if (locked) {
                // Simple padlock
                R.rect(x + 18, y + 150, 22, 18, rgb(0.5f, 0.5f, 0.58f));
                R.frame(x + 22, y + 140, 14, 14, rgb(0.5f, 0.5f, 0.58f), 3);
                R.text(x + 48, y + 150, "LOCKED", 18, rgb(0.62f, 0.45f, 0.45f));
            } else if (btn(x + 18, y + 168, w - 36, 44, "RACE", 21, true, i)) {
                startRace(i);
                return;
            }
        }
        if (btn(48, 646, 150, 48, "BACK", 20, false, -2)) setState(MENU);
    }

    Color trackAccent(int i) const {
        switch (i) {
            case 0: return rgb(0.55f, 0.78f, 1.0f);
            case 1: return rgb(1.0f, 0.62f, 0.82f);
            case 2: return rgb(1.0f, 0.78f, 0.36f);
            case 3: return rgb(0.35f, 0.98f, 0.95f);
            default: return rgb(0.72f, 0.86f, 0.96f);
        }
    }

    void drawGarage() {
        R.begin2D();
        backdrop();
        drawTitle("GARAGE / SHOP", "Spend coins on faster machines and repaint them");
        coinChip(1244, 24, SV.coins);

        // --- car list ---
        panel(36, 148, 470, 546);
        for (int i = 0; i < 6; ++i) {
            float y = 164.0f + i * 86.0f;
            bool owned = (SV.unlockedCars >> i) & 1;
            bool sel = i == SV.selectedCar;
            bool hov = hover(48, y, 446, 76);
            vgrad(48, y, 446, 76,
                  sel ? rgb(0.16f, 0.34f, 0.60f) : (hov ? rgb(0.12f, 0.18f, 0.30f) : rgb(0.08f, 0.11f, 0.20f)),
                  sel ? rgb(0.09f, 0.20f, 0.40f) : rgb(0.05f, 0.07f, 0.14f));
            R.frame(48, y, 446, 76, sel ? C_GOLD : (focus == i ? C_ACC : rgb(0.18f, 0.32f, 0.52f)),
                    sel ? 2 : (focus == i ? 2 : 1));
            // paint swatch
            R.rect(60, y + 18, 40, 40, rgb(0.04f, 0.05f, 0.10f));
            R.rect(64, y + 22, 32, 32, CARS[i].color);
            R.frame(60, y + 18, 40, 40, rgb(0.5f, 0.6f, 0.75f), 1);
            R.text(112, y + 10, CARS[i].name, 22, sel ? rgb(1.0f, 0.96f, 0.82f) : C_TEXT);
            R.text(112, y + 42, owned ? (sel ? "EQUIPPED" : "OWNED") : ("PRICE " + std::to_string(CARS[i].price)),
                   15, owned ? C_GOOD : rgb(1.0f, 0.85f, 0.42f));
            std::string label = sel ? "IN USE" : (owned ? "EQUIP" : "BUY");
            if (btn(340, y + 20, 140, 38, label, 16, !sel, i)) {
                if (!sel) {
                    if (owned) {
                        SV.selectedCar = i;
                        showMesh = carMesh(CARS[i].model, SV.selectedColor);
                    } else if (SV.coins >= CARS[i].price) {
                        SV.coins -= CARS[i].price;
                        SV.unlockedCars |= (1 << i);
                        SV.selectedCar = i;
                        showMesh = carMesh(CARS[i].model, SV.selectedColor);
                        toast("UNLOCKED!", C_GOLD, 900, 250);
                    } else {
                        toast("NOT ENOUGH COINS", C_BAD, 900, 250);
                    }
                    saveGame(SV);
                }
            }
        }

        // --- 3D preview + stats ---
        drawGarageView(536, 148, 700, 320);
        panel(536, 484, 700, 210);

        const CarDef& cd = CARS[SV.selectedCar];
        R.text(560, 496, cd.name, 30, C_GOLD);
        R.text(560, 536, cd.desc, 16, C_DIM);
        // paint swatches live in the header row, clear of the stat bars
        R.text(896, 506, "PAINT", 14, C_DIM);
        for (int i = 0; i < 6; ++i) {
            float px2 = 962.0f + i * 44.0f;
            bool hov = hover(px2, 496, 36, 22);
            R.rect(px2, 496, 36, 22, PAINT[i]);
            R.frame(px2, 496, 36, 22, i == SV.selectedColor ? rgb(1, 1, 1) : (hov ? C_ACC : rgb(0.35f, 0.45f, 0.6f)),
                    i == SV.selectedColor ? 3 : 1);
            if (hov && inp.click) {
                inp.click = false;
                SV.selectedColor = i;
                showMesh = carMesh(CARS[SV.selectedCar].model, i);
                saveGame(SV);
                audioClick();
            }
        }

        struct StatRow { const char* label; float v; Color c; };
        StatRow rows[4] = {
            {"SPEED",   (cd.top - 160) / 100.0f,      rgb(0.35f, 0.80f, 1.0f)},
            {"ACCEL",   (cd.accel - 6.0f) / 4.5f,     rgb(0.42f, 1.0f, 0.55f)},
            {"HANDLING",(cd.handling - 0.8f) / 0.6f,  rgb(1.0f, 0.85f, 0.30f)},
            {"DRIFT",   (cd.drift - 0.8f) / 0.9f,     rgb(1.0f, 0.45f, 0.80f)}
        };
        for (int i = 0; i < 4; ++i) {
            float y = 574.0f + i * 28.0f;
            R.text(560, y, rows[i].label, 16, C_TEXT);
            statBar(700, y + 2, 420, 14, rows[i].v, rows[i].c);
            R.text(1140, y, std::to_string((int)(clampf(rows[i].v, 0, 1) * 100)), 16, C_DIM);
        }

        drawFloats();
        if (btn(36, 24, 150, 46, "BACK", 20, false, 6)) { setState(MENU); floats.clear(); }
    }

    void drawSettings() {
        R.begin2D();
        backdrop();
        drawTitle("SETTINGS", "Tune the game to your machine");
        panel(340, 156, 600, 470);
        int sliderIdx = 0;
        auto slider = [&](float y, const char* label, int& val) {
            int idx = sliderIdx++;
            if (hover(372, y + 28, 536, 34)) focus = idx;
            bool hot = (focus == idx);
            R.text(372, y, label, 20, hot ? C_GOLD : C_TEXT);
            R.text(908, y, std::to_string(val) + "%", 20, C_GOLD, 2);
            if (hot) R.frame(366, y - 6, 548, 74, C_ACC, 2);
            statBar(372, y + 34, 536, 22, val / 100.0f, rgb(0.25f, 0.75f, 1.0f));
            // draggable knob
            float kx = 372 + 536 * val / 100.0f;
            R.rect(kx - 5, y + 28, 10, 34, rgb(1, 1, 1));
            R.frame(kx - 5, y + 28, 10, 34, rgb(0.15f, 0.25f, 0.4f), 1);
            if (hover(372, y + 28, 536, 34) && inp.click) {
                inp.click = false;
                val = (int)clampf((inp.mx - 372) / 536.0f * 100.0f, 0, 100);
                audioSetVolumes(SV.masterVolume / 100.0f, SV.sfxVolume / 100.0f);
                saveGame(SV);
            }
        };
        slider(188, "MASTER VOLUME", SV.masterVolume);
        slider(272, "SFX VOLUME", SV.sfxVolume);

        if (btn(372, 372, 536, 56, std::string("FULLSCREEN: ") + (SV.fullscreen ? "ON" : "OFF"), 22, false, 2)) {
            SV.fullscreen ^= 1; applyFullscreen(SV.fullscreen != 0); saveGame(SV);
        }
        static const char* q[3] = {"LOW", "MEDIUM", "HIGH"};
        if (btn(372, 444, 536, 56, std::string("QUALITY: ") + q[SV.quality], 22, false, 3)) {
            SV.quality = (SV.quality + 1) % 3; saveGame(SV);
        }
        if (btn(372, 516, 536, 56, "BACK", 22, true, 4)) setState(MENU);
        R.text(640, 644, "F11 toggles fullscreen at any time", 16, rgb(0.45f, 0.55f, 0.72f), 1);
    }

    void drawPause() {
        drawRace();
        R.begin2D();
        fillScreen(rgb(0.02f, 0.03f, 0.07f), 0.68f);
        drawTitle("PAUSED", "Take a breath, then get back out there");
        panel(430, 190, 420, 340);
        if (btn(490, 220, 300, 60, "RESUME", 24, true, 0)) setState(RACE);
        if (btn(490, 292, 300, 60, "RETRY", 24, false, 1)) startRace(level);
        if (btn(490, 364, 300, 60, "SETTINGS", 24, false, 2)) { audioSetEngine(false, 0, 0); setState(SETTINGS); }
        if (btn(490, 436, 300, 60, "QUIT RACE", 24, false, 3)) { audioSetEngine(false, 0, 0); setState(MENU); }
    }

    void drawResults() {
        R.begin2D();
        backdrop();
        const char* ord[4] = {"1ST PLACE!", "2ND PLACE", "3RD PLACE", "4TH PLACE"};
        drawTitle(ord[lastPlace - 1], defs[level].name);
        panel(380, 160, 520, 460);

        // big placement medallion
        Color medal = lastPlace == 1 ? C_GOLD : (lastPlace == 2 ? rgb(0.80f, 0.84f, 0.92f)
                                                        : (lastPlace == 3 ? rgb(0.90f, 0.62f, 0.35f)
                                                                          : rgb(0.45f, 0.50f, 0.62f)));
        R.rect(614, 186, 52, 52, medal);
        R.frame(608, 180, 64, 64, rgb(0.10f, 0.14f, 0.24f), 3);
        R.text(640, 200, std::to_string(lastPlace), 28, rgb(0.06f, 0.08f, 0.14f), 1);

        char b[128];
        std::snprintf(b, sizeof(b), "RACE TIME   %s", formatTime(finishTime).c_str());
        R.text(640, 264, b, 24, C_TEXT, 1);
        std::snprintf(b, sizeof(b), "COINS EARNED   +%d", earned);
        R.text(640, 306, b, 24, C_GOLD, 1);
        if (lastPlace <= 3 && SV.unlockedLevels < 5)
            R.text(640, 352, "NEXT TRACK UNLOCKED", 20, C_GOOD, 1);
        R.text(640, 386, "TOTAL COINS   " + std::to_string(SV.coins), 18, C_DIM, 1);

        bool hasNext = lastPlace <= 3 && level + 1 < SV.unlockedLevels;
        if (btn(430, 428, 420, 56, hasNext ? "NEXT TRACK" : "RETRY", 24, true, 0)) {
            if (hasNext) startRace(level + 1);
            else startRace(level);
            return;
        }
        if (btn(430, 492, 420, 52, "GARAGE", 22, false, 1)) setState(GARAGE);
        if (btn(430, 552, 420, 52, "MAIN MENU", 22, false, 2)) setState(MENU);
    }

    // Dev: jump straight to a finished race so the results screen can be
    // screenshotted without driving three laps.
    void debugFinish(int place, bool unlock) {
        lastPlace = place;
        finishTime = 84.36f;
        earned = 750;
        if (unlock) {
            if (SV.unlockedLevels < 5) SV.unlockedLevels = level + 2;
            SV.coins += earned;
        }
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
void Game::debugSetScreen(const std::string& screen, int level) {
    if (!p) return;
    if (screen == "garage") state = GARAGE;
    else if (screen == "levels") state = LEVELS;
    else if (screen == "settings") state = SETTINGS;
    else if (screen == "race") p->startRace(level);
    else if (screen == "pause") { p->startRace(level); p->debugFinish(2, false); state = PAUSE; }
    else if (screen == "results") { p->startRace(level); p->debugFinish(1, true); state = RESULTS; }
    else state = MENU;
}
