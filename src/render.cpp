#define STB_TRUETYPE_IMPLEMENTATION
#include "../deps/stb_truetype.h"
#include "render.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <vector>

namespace {
constexpr float PI = 3.14159265358979323846f;
constexpr int FONT_SIZE = 48;
constexpr int ATLAS = 512;

void perspective(float fovy, float aspect, float nearZ, float farZ) {
    float f = 1.0f / std::tan(fovy * PI / 360.0f);
    float m[16] = {0};
    m[0] = f / aspect;
    m[5] = f;
    m[10] = (farZ + nearZ) / (nearZ - farZ);
    m[11] = -1.0f;
    m[14] = 2.0f * farZ * nearZ / (nearZ - farZ);
    glLoadMatrixf(m);
}

void pack(std::vector<unsigned char>& out, float x, float y, float z,
          float nx, float ny, float nz, unsigned char r, unsigned char g,
          unsigned char b, unsigned char a) {
    unsigned char buf[28];
    std::memcpy(buf, &x, 4); std::memcpy(buf + 4, &y, 4); std::memcpy(buf + 8, &z, 4);
    std::memcpy(buf + 12, &nx, 4); std::memcpy(buf + 16, &ny, 4); std::memcpy(buf + 20, &nz, 4);
    buf[24] = r; buf[25] = g; buf[26] = b; buf[27] = a;
    out.insert(out.end(), buf, buf + 28);
}

void bindMesh(const Mesh& m) {
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(3, GL_FLOAT, 28, m.verts.data());
    glNormalPointer(GL_FLOAT, 28, m.verts.data() + 12);
    glColorPointer(4, GL_UNSIGNED_BYTE, 28, m.verts.data() + 24);
}
}

bool Renderer::init(HWND h) {
    hwnd = h;
    hdc = GetDC(h);
    if (!hdc) return false;
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.cStencilBits = 8;
    pfd.iLayerType = PFD_MAIN_PLANE;
    int pf = ChoosePixelFormat(hdc, &pfd);
    if (!pf || !SetPixelFormat(hdc, pf, &pfd)) return false;
    ctx = wglCreateContext(hdc);
    if (!ctx || !wglMakeCurrent(hdc, ctx)) return false;

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glClearColor(0.4f, 0.7f, 0.95f, 1.0f);

    // Bold arcade font, baked once into a tiny RGBA-less (alpha only) atlas.
    std::ifstream f("C:\\Windows\\Fonts\\arialbd.ttf", std::ios::binary);
    if (!f) f.open("C:\\Windows\\Fonts\\segoeui.ttf", std::ios::binary);
    if (!f) f.open("C:\\Windows\\Fonts\\calibrib.ttf", std::ios::binary);
    if (f) {
        std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        std::vector<unsigned char> bitmap((size_t)ATLAS * ATLAS, 0);
        stbtt_bakedchar* chars = new stbtt_bakedchar[96];
        int baked = stbtt_BakeFontBitmap(bytes.data(), 0, (float)FONT_SIZE,
                                         bitmap.data(), ATLAS, ATLAS, 32, 96, chars);
        if (baked > 0) {
            fontData = chars;
            glGenTextures(1, &fontTex);
            glBindTexture(GL_TEXTURE_2D, fontTex);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, ATLAS, ATLAS, 0,
                         GL_ALPHA, GL_UNSIGNED_BYTE, bitmap.data());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
        } else {
            delete[] chars;
        }
    }
    return true;
}

void Renderer::shutdown() {
    if (fontTex) glDeleteTextures(1, &fontTex);
    fontTex = 0;
    if (fontData) { delete[] (stbtt_bakedchar*)fontData; fontData = nullptr; }
    if (ctx) { wglMakeCurrent(nullptr, nullptr); wglDeleteContext(ctx); ctx = nullptr; }
    if (hdc && hwnd) { ReleaseDC(hwnd, hdc); hdc = nullptr; }
}

void Renderer::resize(int w, int h) {
    W = std::max(1, w); H = std::max(1, h);
    glViewport(0, 0, W, H);
}

void Renderer::swap() { SwapBuffers(hdc); }

void Renderer::begin3D(Color top, Color bottom, float fov) {
    glViewport(0, 0, W, H);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_TEXTURE_2D);
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
    glOrtho(0, 1, 0, 1, -1, 1);
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glBegin(GL_QUADS);
    glColor3f(top.r, top.g, top.b); glVertex2f(0, 1); glVertex2f(1, 1);
    glColor3f(bottom.r, bottom.g, bottom.b); glVertex2f(1, 0); glVertex2f(0, 0);
    glEnd();
    glEnable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW); glPopMatrix();
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    perspective(fov, (float)W / H, 0.3f, 900.0f);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
}

void Renderer::setCamera(float ex, float ey, float ez, float tx, float ty, float tz) {
    float fx = tx - ex, fy = ty - ey, fz = tz - ez;
    float fl = std::sqrt(fx * fx + fy * fy + fz * fz);
    if (fl < 1e-5f) { fx = 0; fy = 0; fz = 1; fl = 1; }
    fx /= fl; fy /= fl; fz /= fl;

    // Standard look-at basis: right = cross(forward, worldUp), up = cross(right, forward).
    // The old basis used cross(worldUp, forward), which mirrored X and flipped Y.
    float sx = -fz, sy = 0, sz = fx;
    float sl = std::sqrt(sx * sx + sz * sz) + 1e-6f;
    sx /= sl; sz /= sl;
    float ux = sy * fz - sz * fy;
    float uy = sz * fx - sx * fz;
    float uz = sx * fy - sy * fx;

    // Column-major view matrix (glLoadMatrixf stores each column contiguously):
    // row 0 = s (right), row 1 = u (up), row 2 = -f (back).
    float m[16] = {
        sx, ux, -fx, 0,
        sy, uy, -fy, 0,
        sz, uz, -fz, 0,
        -(sx * ex + sy * ey + sz * ez),
        -(ux * ex + uy * ey + uz * ez),
        fx * ex + fy * ey + fz * ez, 1
    };
    glLoadMatrixf(m);
    camRight[0] = sx; camRight[1] = sy; camRight[2] = sz;
    camUp[0] = ux; camUp[1] = uy; camUp[2] = uz;
}

void Renderer::begin2D() {
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    glOrtho(0, 1280, 720, 0, -1, 1); // fixed virtual UI resolution
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
}

Mesh Renderer::uploadMesh(const std::vector<unsigned char>& verts, const std::vector<unsigned int>& idx) {
    Mesh m;
    if (verts.empty() || idx.empty()) return m;
    m.verts = verts;
    m.idx = idx;
    return m;
}

Mesh Renderer::uploadCar(const Model& src, Color body) {
    std::vector<unsigned char> verts;
    verts.reserve(src.v.size() * 28);
    const float lx = 0.33f, ly = 0.90f, lz = 0.28f;
    for (const GVertex& v : src.v) {
        int hi = std::max({v.c[0], v.c[1], v.c[2]});
        int lo = std::min({v.c[0], v.c[1], v.c[2]});
        float lum = hi / 255.0f;
        float sat = hi > 0 ? (float)(hi - lo) / hi : 0.0f;
        float d = std::max(0.0f, v.n[0] * lx + v.n[1] * ly + v.n[2] * lz);
        float light = d > 0.55f ? 1.0f : (d > 0.20f ? 0.94f : 0.88f);
        unsigned char r, g, b;
        if (lum < 0.16f) {
            // Tyres, trim and dark glass: keep them dark, but never pure black.
            r = (unsigned char)std::min(72, 22 + v.c[0] / 3);
            g = (unsigned char)std::min(72, 22 + v.c[1] / 3);
            b = (unsigned char)std::min(78, 28 + v.c[2] / 3);
        } else if (sat < 0.12f && lum > 0.55f) {
            // Bright achromatic panels are windows/highlights, not bodywork.
            unsigned char w = (unsigned char)std::min(255, (int)(lum * 255 * light));
            r = g = b = w;
        } else {
            // Recolour the bodywork. Many GLBs store body panels at only
            // 0.2-0.4 brightness; the old 0.45 cutoff rendered them almost
            // black. Lift the ambient floor and keep the baked cel bands.
            float t = std::min(1.0f, std::max(0.0f, (lum - 0.16f) / 0.64f));
            float shade = (0.78f + 0.22f * t) * light;
            r = (unsigned char)std::min(255, (int)(body.r * shade * 255));
            g = (unsigned char)std::min(255, (int)(body.g * shade * 255));
            b = (unsigned char)std::min(255, (int)(body.b * shade * 255));
        }
        pack(verts, v.p[0], v.p[1], v.p[2], v.n[0], v.n[1], v.n[2], r, g, b, 255);
    }
    return uploadMesh(verts, src.idx);
}

void Renderer::drawMesh(const Mesh& m) {
    if (!m.ok()) return;
    // Track geometry is authored as flat quads with mixed winding. Draw it
    // double-sided so no road or scenery disappears from the corrected camera.
    GLboolean wasCulling = glIsEnabled(GL_CULL_FACE);
    glDisable(GL_CULL_FACE);
    bindMesh(m);
    glDrawElements(GL_TRIANGLES, (GLsizei)m.idx.size(), GL_UNSIGNED_INT, m.idx.data());
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    if (wasCulling) glEnable(GL_CULL_FACE);
}

void Renderer::drawCar(const Mesh& m, float x, float z, float heading, float scale, bool outline, bool shadow) {
    if (!m.ok()) return;
    if (shadow) {
        glDisableClientState(GL_COLOR_ARRAY);
        glColor4f(0.05f, 0.05f, 0.08f, 0.30f);
        glBegin(GL_TRIANGLE_FAN);
        glVertex3f(x, 0.03f, z);
        for (int i = 0; i <= 20; ++i) {
            float a = (float)i / 20.0f * 6.2831853f;
            glVertex3f(x + std::cos(a) * 2.0f * scale, 0.03f, z + std::sin(a) * 2.6f * scale);
        }
        glEnd();
    }
    glPushMatrix();
    glTranslatef(x, 0, z);
    glRotatef(heading * 180.0f / PI, 0, 1, 0);
    glScalef(scale, scale, scale);
    if (outline) {
        glDisableClientState(GL_COLOR_ARRAY);
        glColor4f(0.035f, 0.03f, 0.07f, 1.0f);
        glCullFace(GL_FRONT);
        glPushMatrix();
        glScalef(1.045f, 1.045f, 1.045f);
        glEnableClientState(GL_VERTEX_ARRAY);
        glVertexPointer(3, GL_FLOAT, 28, m.verts.data());
        glDrawElements(GL_TRIANGLES, (GLsizei)m.idx.size(), GL_UNSIGNED_INT, m.idx.data());
        glDisableClientState(GL_VERTEX_ARRAY);
        glPopMatrix();
        glCullFace(GL_BACK);
    }
    glEnable(GL_CULL_FACE);
    drawMesh(m);
    glPopMatrix();
}

void Renderer::drawBillboard(float x, float y, float z, float size, Color c, float alpha) {
    float rx = camRight[0] * size, ry = camRight[1] * size, rz = camRight[2] * size;
    float ux = camUp[0] * size, uy = camUp[1] * size, uz = camUp[2] * size;
    glDisable(GL_TEXTURE_2D);
    glDepthMask(false);
    glColor4f(c.r, c.g, c.b, alpha);
    glBegin(GL_QUADS);
    glVertex3f(x - rx - ux, y - ry - uy, z - rz - uz);
    glVertex3f(x + rx - ux, y + ry - uy, z + rz - uz);
    glVertex3f(x + rx + ux, y + ry + uy, z + rz + uz);
    glVertex3f(x - rx + ux, y - ry + uy, z - rz + uz);
    glEnd();
    glDepthMask(true);
}

void Renderer::rect(float x, float y, float w, float h, Color c, float a) {
    glDisable(GL_TEXTURE_2D);
    glColor4f(c.r, c.g, c.b, a);
    glBegin(GL_QUADS);
    glVertex2f(x, y); glVertex2f(x + w, y); glVertex2f(x + w, y + h); glVertex2f(x, y + h);
    glEnd();
}

void Renderer::frame(float x, float y, float w, float h, Color c, float t) {
    rect(x, y, w, t, c); rect(x, y + h - t, w, t, c);
    rect(x, y, t, h, c); rect(x + w - t, y, t, h, c);
}

void Renderer::line(float x1, float y1, float x2, float y2, Color c, float thick) {
    float dx = x2 - x1, dy = y2 - y1;
    float len = std::sqrt(dx * dx + dy * dy) + 1e-5f;
    float px = -dy / len * thick * 0.5f, py = dx / len * thick * 0.5f;
    glDisable(GL_TEXTURE_2D);
    glColor3f(c.r, c.g, c.b);
    glBegin(GL_QUADS);
    glVertex2f(x1 + px, y1 + py); glVertex2f(x2 + px, y2 + py);
    glVertex2f(x2 - px, y2 - py); glVertex2f(x1 - px, y1 - py);
    glEnd();
}

float Renderer::textWidth(const std::string& s, float px) const {
    if (!fontData) return s.size() * px * 0.55f;
    stbtt_bakedchar* chars = (stbtt_bakedchar*)fontData;
    float scale = px / FONT_SIZE, total = 0;
    for (unsigned char ch : s) {
        int i = ch - 32;
        total += (i >= 0 && i < 96) ? chars[i].xadvance * scale : px * 0.5f;
    }
    return total;
}

void Renderer::text(float x, float y, const std::string& s, float px, Color c, int align, float a) {
    if (s.empty() || !fontTex) return;
    stbtt_bakedchar* chars = (stbtt_bakedchar*)fontData;
    float scale = px / FONT_SIZE;
    float width = textWidth(s, px);
    if (align == 1) x -= width * 0.5f;
    else if (align == 2) x -= width;

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, fontTex);
    glColor4f(c.r, c.g, c.b, a);
    // Treat `y` as the top of the glyph, matching every UI call site.
    // stbtt_GetBakedQuad expects a baseline; yoff is negative for glyphs that
    // sit above the baseline, so subtract it to put the glyph top exactly at y.
    float bx = x / scale, top = y / scale, pen = bx;
    for (unsigned char ch : s) {
        int idx = ch - 32;
        if (idx < 0 || idx >= 96) { pen += 0.5f; continue; }
        stbtt_aligned_quad q{};
        float baseline = top - chars[idx].yoff;
        stbtt_GetBakedQuad(chars, ATLAS, ATLAS, idx, &pen, &baseline, &q, 1);
        float x0 = q.x0 * scale, x1 = q.x1 * scale;
        float yTop = q.y0 * scale, yBot = q.y1 * scale;
        glBegin(GL_QUADS);
        glTexCoord2f(q.s0, q.t0); glVertex2f(x0, yTop);
        glTexCoord2f(q.s1, q.t0); glVertex2f(x1, yTop);
        glTexCoord2f(q.s1, q.t1); glVertex2f(x1, yBot);
        glTexCoord2f(q.s0, q.t1); glVertex2f(x0, yBot);
        glEnd();
    }
    glDisable(GL_TEXTURE_2D);
}
