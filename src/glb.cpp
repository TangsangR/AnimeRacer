#include "glb.h"
#include "json.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>

namespace {

struct M4 { float m[16]; };

M4 identity() {
    M4 r{};
    r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
    return r;
}

M4 multiply(const M4& a, const M4& b) {
    M4 r{};
    for (int c = 0; c < 4; ++c)
        for (int row = 0; row < 4; ++row) {
            float sum = 0;
            for (int k = 0; k < 4; ++k) sum += a.m[k * 4 + row] * b.m[c * 4 + k];
            r.m[c * 4 + row] = sum;
        }
    return r;
}

M4 nodeMatrix(const JVal& n) {
    const JVal* mat = n.get("matrix");
    if (mat && mat->arr.size() == 16) {
        M4 r{};
        for (int i = 0; i < 16; ++i) r.m[i] = (float)mat->arr[i].num;
        return r;
    }
    M4 r = identity();
    const JVal* q = n.get("rotation");
    if (q && q->arr.size() == 4) {
        float x = (float)q->arr[0].num, y = (float)q->arr[1].num;
        float z = (float)q->arr[2].num, w = (float)q->arr[3].num;
        r.m[0] = 1 - 2 * (y * y + z * z); r.m[1] = 2 * (x * y + w * z); r.m[2] = 2 * (x * z - w * y);
        r.m[4] = 2 * (x * y - w * z); r.m[5] = 1 - 2 * (x * x + z * z); r.m[6] = 2 * (y * z + w * x);
        r.m[8] = 2 * (x * z + w * y); r.m[9] = 2 * (y * z - w * x); r.m[10] = 1 - 2 * (x * x + y * y);
    }
    const JVal* s = n.get("scale");
    if (s && s->arr.size() >= 3) {
        r.m[0] *= (float)s->arr[0].num; r.m[1] *= (float)s->arr[0].num; r.m[2] *= (float)s->arr[0].num;
        r.m[4] *= (float)s->arr[1].num; r.m[5] *= (float)s->arr[1].num; r.m[6] *= (float)s->arr[1].num;
        r.m[8] *= (float)s->arr[2].num; r.m[9] *= (float)s->arr[2].num; r.m[10] *= (float)s->arr[2].num;
    }
    const JVal* t = n.get("translation");
    if (t && t->arr.size() >= 3) {
        r.m[12] = (float)t->arr[0].num;
        r.m[13] = (float)t->arr[1].num;
        r.m[14] = (float)t->arr[2].num;
    }
    return r;
}

void xformPoint(const M4& m, float& x, float& y, float& z) {
    float nx = m.m[0] * x + m.m[4] * y + m.m[8] * z + m.m[12];
    float ny = m.m[1] * x + m.m[5] * y + m.m[9] * z + m.m[13];
    float nz = m.m[2] * x + m.m[6] * y + m.m[10] * z + m.m[14];
    x = nx; y = ny; z = nz;
}

void xformDir(const M4& m, float& x, float& y, float& z) {
    float nx = m.m[0] * x + m.m[4] * y + m.m[8] * z;
    float ny = m.m[1] * x + m.m[5] * y + m.m[9] * z;
    float nz = m.m[2] * x + m.m[6] * y + m.m[10] * z;
    float len = std::sqrt(nx * nx + ny * ny + nz * nz);
    if (len > 1e-8f) { x = nx / len; y = ny / len; z = nz / len; }
}

template <typename T>
T readLE(const std::vector<unsigned char>& b, size_t at) {
    T v{};
    if (at + sizeof(T) <= b.size()) std::memcpy(&v, b.data() + at, sizeof(T));
    return v;
}

bool readAccessor(const JVal& j, const std::vector<unsigned char>& bin, int ai,
                  std::vector<float>& out, int& comps) {
    const JVal* accs = j.get("accessors");
    const JVal* views = j.get("bufferViews");
    if (!accs || !views || ai < 0 || (size_t)ai >= accs->arr.size()) return false;
    const JVal& a = accs->arr[ai];
    int bv = a.integer("bufferView", -1);
    if (bv < 0 || (size_t)bv >= views->arr.size()) return false;
    const JVal& view = views->arr[bv];

    int ctype = a.integer("componentType", 5126);
    std::string type = a.text("type", "SCALAR");
    comps = (type == "VEC2") ? 2 : (type == "VEC3") ? 3 : (type == "VEC4") ? 4 : 1;
    int count = a.integer("count", 0);
    int csize = (ctype == 5126 || ctype == 5125) ? 4 : (ctype == 5123 || ctype == 5122) ? 2 : 1;
    int stride = view.integer("byteStride", 0);
    if (!stride) stride = csize * comps;
    size_t base = (size_t)view.integer("byteOffset", 0) + (size_t)a.integer("byteOffset", 0);

    out.assign((size_t)count * comps, 0.0f);
    bool normalized = a.integer("normalized", 0) != 0;
    for (int i = 0; i < count; ++i) {
        size_t at = base + (size_t)i * stride;
        for (int c = 0; c < comps; ++c) {
            size_t p = at + (size_t)c * csize;
            float f = 0;
            switch (ctype) {
                case 5126: f = readLE<float>(bin, p); break;
                case 5125: f = (float)readLE<uint32_t>(bin, p); break;
                case 5123: f = (float)readLE<uint16_t>(bin, p); break;
                case 5122: f = (float)readLE<int16_t>(bin, p); break;
                case 5121: f = (float)readLE<uint8_t>(bin, p); break;
                default: f = 0; break;
            }
            if (normalized && ctype == 5121) f /= 255.0f;
            if (normalized && ctype == 5123) f /= 65535.0f;
            out[(size_t)i * comps + c] = f;
        }
    }
    return true;
}

float materialBrightness(const JVal& j, int mi) {
    const JVal* mats = j.get("materials");
    if (!mats || mi < 0 || (size_t)mi >= mats->arr.size()) return 0.75f;
    const JVal& m = mats->arr[mi];
    const JVal* pbr = m.get("pbrMetallicRoughness");
    if (pbr) {
        const JVal* bc = pbr->get("baseColorFactor");
        if (bc && bc->arr.size() >= 3)
            return std::min(1.0f, ((float)bc->arr[0].num + (float)bc->arr[1].num + (float)bc->arr[2].num) / 3.0f);
    }
    return 0.75f;
}

struct Loader {
    const JVal& j;
    const std::vector<unsigned char>& bin;
    Model& out;
    int largestPrim = 0;

    Loader(const JVal& jj, const std::vector<unsigned char>& bb, Model& oo) : j(jj), bin(bb), out(oo) {}

    void findLargest() {
        const JVal* meshes = j.get("meshes");
        if (!meshes) return;
        for (const JVal& m : meshes->arr) {
            const JVal* prims = m.get("primitives");
            if (!prims) continue;
            for (const JVal& p : prims->arr) {
                int ia = p.integer("indices", -1);
                const JVal* accs = j.get("accessors");
                if (ia >= 0 && accs && (size_t)ia < accs->arr.size())
                    largestPrim = std::max(largestPrim, accs->arr[ia].integer("count", 0));
            }
        }
    }

    void node(int ni, const M4& parent) {
        const JVal* nodes = j.get("nodes");
        if (!nodes || ni < 0 || (size_t)ni >= nodes->arr.size()) return;
        const JVal& n = nodes->arr[ni];
        M4 world = multiply(parent, nodeMatrix(n));

        int mi = n.integer("mesh", -1);
        const JVal* meshes = j.get("meshes");
        if (mi >= 0 && meshes && (size_t)mi < meshes->arr.size()) {
            const JVal* prims = meshes->arr[mi].get("primitives");
            if (prims) {
                for (const JVal& p : prims->arr) {
                    int mode = p.integer("mode", 4);
                    if (mode != 4) continue;
                    int posAcc = -1, nrmAcc = -1, idxAcc = -1, colAcc = -1;
                    const JVal* attrs = p.get("attributes");
                    if (attrs) {
                        posAcc = attrs->integer("POSITION", -1);
                        nrmAcc = attrs->integer("NORMAL", -1);
                        colAcc = attrs->integer("COLOR_0", -1);
                    }
                    idxAcc = p.integer("indices", -1);
                    if (posAcc < 0 || idxAcc < 0) continue;

                    std::vector<float> pos, nrm, idx, col;
                    int cp = 0, cn = 0, ci = 0, cc = 0;
                    if (!readAccessor(j, bin, posAcc, pos, cp)) continue;
                    readAccessor(j, bin, nrmAcc, nrm, cn);
                    readAccessor(j, bin, idxAcc, idx, ci);
                    bool hasCol = readAccessor(j, bin, colAcc, col, cc) && !col.empty();
                    size_t nverts = pos.size() / 3;
                    if (!nverts) continue;

                    float bright = materialBrightness(j, p.integer("material", -1));
                    int icount = idx.size();
                    bool detail = !hasCol && largestPrim > 0 && icount < largestPrim * 3 / 10;
                    unsigned int base = (unsigned int)out.v.size();

                    for (size_t k = 0; k < nverts; ++k) {
                        GVertex v{};
                        float x = pos[k * 3], y = pos[k * 3 + 1], z = pos[k * 3 + 2];
                        xformPoint(world, x, y, z);
                        v.p[0] = x; v.p[1] = y; v.p[2] = z;
                        float nx = cn >= 3 ? nrm[k * 3] : 0;
                        float ny = cn >= 3 ? nrm[k * 3 + 1] : 1;
                        float nz = cn >= 3 ? nrm[k * 3 + 2] : 0;
                        xformDir(world, nx, ny, nz);
                        v.n[0] = nx; v.n[1] = ny; v.n[2] = nz;

                        float r = bright, g = bright, b = bright;
                        if (hasCol) {
                            r *= col[k * cc];
                            g *= col[k * cc + (cc >= 3 ? 1 : 0)];
                            b *= col[k * cc + (cc >= 3 ? 2 : 0)];
                        }
                        if (detail) { r *= 0.22f; g *= 0.22f; b *= 0.24f; }
                        v.c[0] = (unsigned char)std::min(255, (int)(std::max(0.0f, r) * 255));
                        v.c[1] = (unsigned char)std::min(255, (int)(std::max(0.0f, g) * 255));
                        v.c[2] = (unsigned char)std::min(255, (int)(std::max(0.0f, b) * 255));
                        v.c[3] = 255;
                        out.v.push_back(v);
                    }
                    for (size_t k = 0; k < idx.size(); ++k) out.idx.push_back(base + (unsigned int)idx[k]);
                }
            }
        }
        const JVal* children = n.get("children");
        if (children)
            for (const JVal& c : children->arr) node((int)c.num, world);
    }
};

void toonShade(Model& m) {
    if (m.v.empty()) return;
    float mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f};
    for (const GVertex& v : m.v)
        for (int k = 0; k < 3; ++k) { mn[k] = std::min(mn[k], v.p[k]); mx[k] = std::max(mx[k], v.p[k]); }

    float lx = mx[0] - mn[0], lz = mx[2] - mn[2];
    bool rotate = lx > lz * 1.12f;
    for (GVertex& v : m.v) {
        v.p[0] -= (mx[0] + mn[0]) * 0.5f;
        v.p[2] -= (mx[2] + mn[2]) * 0.5f;
        v.p[1] -= mn[1];
        if (rotate) {
            float x = v.p[0], z = v.p[2];
            v.p[0] = z; v.p[2] = -x;
            float nx = v.n[0], nz = v.n[2];
            v.n[0] = nz; v.n[2] = -nx;
        }
    }

    mn[0] = mn[1] = mn[2] = 1e9f; mx[0] = mx[1] = mx[2] = -1e9f;
    for (const GVertex& v : m.v)
        for (int k = 0; k < 3; ++k) { mn[k] = std::min(mn[k], v.p[k]); mx[k] = std::max(mx[k], v.p[k]); }
    float span = std::max({mx[0] - mn[0], mx[2] - mn[2]});
    float scale = span > 0.001f ? 4.5f / span : 1.0f;
    float cx = (mx[0] + mn[0]) * 0.5f, cz = (mx[2] + mn[2]) * 0.5f;

    const float l[3] = {0.33f, 0.90f, 0.28f};
    for (GVertex& v : m.v) {
        v.p[0] = (v.p[0] - cx) * scale;
        v.p[1] = (v.p[1] - mn[1]) * scale;
        v.p[2] = (v.p[2] - cz) * scale;
        float d = std::max(0.0f, v.n[0] * l[0] + v.n[1] * l[1] + v.n[2] * l[2]);
        float shade = d > 0.62f ? 1.0f : (d > 0.25f ? 0.82f : 0.60f);
        v.c[0] = (unsigned char)std::min(255, (int)(v.c[0] * shade));
        v.c[1] = (unsigned char)std::min(255, (int)(v.c[1] * shade));
        v.c[2] = (unsigned char)std::min(255, (int)(v.c[2] * shade));
    }
    m.radius = 2.6f;
}

} // namespace

bool loadGLB(const std::string& path, Model& out) {
    out = Model();
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::vector<unsigned char> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (file.size() < 20) return false;
    uint32_t magic = readLE<uint32_t>(file, 0), version = readLE<uint32_t>(file, 4);
    if (magic != 0x46546C67 || version != 2) return false;

    std::string jsonText;
    std::vector<unsigned char> bin;
    size_t at = 12;
    while (at + 8 <= file.size()) {
        uint32_t len = readLE<uint32_t>(file, at);
        uint32_t type = readLE<uint32_t>(file, at + 4);
        at += 8;
        if (len > file.size() - at) break;
        if (type == 0x4E4F534A) jsonText.assign((const char*)file.data() + at, len);
        else if (type == 0x004E4942) bin.assign(file.begin() + at, file.begin() + at + len);
        at += len;
    }
    if (jsonText.empty() || bin.empty()) return false;

    JVal j = jsonParse(jsonText);
    Loader loader(j, bin, out);
    loader.findLargest();
    const JVal* scenes = j.get("scenes");
    const JVal* nodes = j.get("nodes");
    if (scenes && !scenes->arr.empty()) {
        const JVal* roots = scenes->arr[0].get("nodes");
        if (roots) for (const JVal& r : roots->arr) loader.node((int)r.num, identity());
    } else if (nodes) {
        for (size_t i = 0; i < nodes->arr.size(); ++i) {
            const JVal* parents = nodes->arr[i].get("children");
            bool child = false;
            if (parents) for (const JVal& c : parents->arr) if ((int)c.num >= 0) child = true;
            if (!child) loader.node((int)i, identity());
        }
    }
    if (out.v.empty() || out.idx.empty()) return false;
    toonShade(out);
    out.ok = true;
    return true;
}

Model makeBoxCar() {
    Model m;
    auto box = [&](float cx, float cy, float cz, float sx, float sy, float sz, unsigned char shade) {
        struct Face { float n[3]; int v[4]; } faces[6] = {
            {{ 1, 0, 0}, {1, 3, 7, 5}},
            {{-1, 0, 0}, {0, 4, 6, 2}},
            {{0,  1, 0}, {2, 6, 7, 3}},
            {{0, -1, 0}, {0, 1, 5, 4}},
            {{0, 0,  1}, {4, 5, 7, 6}},
            {{0, 0, -1}, {0, 2, 3, 1}}
        };
        for (const Face& fa : faces) {
            unsigned int base = (unsigned int)m.v.size();
            for (int k = 0; k < 4; ++k) {
                GVertex v{};
                int q = fa.v[k];
                v.p[0] = cx + ((q & 1) ? 0.5f : -0.5f) * sx;
                v.p[1] = cy + ((q & 2) ? 0.5f : -0.5f) * sy;
                v.p[2] = cz + ((q & 4) ? 0.5f : -0.5f) * sz;
                v.n[0] = fa.n[0]; v.n[1] = fa.n[1]; v.n[2] = fa.n[2];
                float s = shade * (0.6f + 0.4f * std::max(0.0f, fa.n[0] * 0.33f + fa.n[1] * 0.9f + fa.n[2] * 0.28f));
                v.c[0] = v.c[1] = v.c[2] = (unsigned char)(s * 255); v.c[3] = 255;
                m.v.push_back(v);
            }
            m.idx.push_back(base); m.idx.push_back(base + 1); m.idx.push_back(base + 2);
            m.idx.push_back(base); m.idx.push_back(base + 2); m.idx.push_back(base + 3);
        }
    };
    box(0, 0.75f, 0, 2.0f, 0.7f, 4.4f, 255);
    box(0, 1.35f, -0.25f, 1.7f, 0.7f, 2.2f, 230);
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2)
            box(sx * 1.0f, 0.45f, sz * 1.45f, 0.45f, 0.9f, 0.9f, 55);
    m.radius = 2.6f; m.ok = true;
    return m;
}
