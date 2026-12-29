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

    // Ask for vsync when the driver offers the swap-interval extension. Without
    // this the loop free-runs and tears on high-refresh displays.
    typedef BOOL (WINAPI *SwapIntervalProc)(int);
    SwapIntervalProc swapInterval = reinterpret_cast<SwapIntervalProc>(
        reinterpret_cast<void*>(wglGetProcAddress("wglSwapIntervalEXT")));
    if (swapInterval) swapInterval(1);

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

namespace {
// Shared setup for both full-screen and panel 3D views.
void begin3DPixels(Color top, Color bottom, float fov, int px, int py, int pw, int ph,
                   float fogStart, float fogEnd, float horizonY) {
    pw = std::max(1, pw); ph = std::max(1, ph);
    glViewport(px, py, pw, ph);
    glClear(GL_DEPTH_BUFFER_BIT);

    glDisable(GL_FOG);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
    glOrtho(0, 1, 0, 1, -1, 1);
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    // The sky holds the horizon colour through the lower part of the frame and
    // only fades to the zenith near the top. That way the distance fog (which
    // uses the same horizon colour) always melts into the sky, whatever the
    // camera pitch.
    const float HORIZ = horizonY;
    glBegin(GL_QUADS);
    glColor3f(bottom.r, bottom.g, bottom.b);
    glVertex2f(0, 0); glVertex2f(1, 0); glVertex2f(1, HORIZ); glVertex2f(0, HORIZ);
    glColor3f(bottom.r, bottom.g, bottom.b);
    glVertex2f(0, HORIZ); glVertex2f(1, HORIZ);
    glColor3f(top.r, top.g, top.b);
    glVertex2f(1, 1); glVertex2f(0, 1);
    glEnd();
    glEnable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW); glPopMatrix();
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    perspective(fov, (float)pw / (float)ph, 0.3f, 900.0f);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();

    // Distance haze in the sky's horizon colour. It hides the far edge of the
    // ground grid, which used to show up as a hard line across the screen.
    glEnable(GL_FOG);
    glFogi(GL_FOG_MODE, GL_LINEAR);
    float fogCol[4] = {bottom.r, bottom.g, bottom.b, 1.0f};
    glFogfv(GL_FOG_COLOR, fogCol);
    glFogf(GL_FOG_START, fogStart);
    glFogf(GL_FOG_END, fogEnd);
}
}

void Renderer::begin3D(Color top, Color bottom, float fov) {
    curFov = fov;
    glDisable(GL_SCISSOR_TEST);
    begin3DPixels(top, bottom, fov, 0, 0, W, H, fogStart, fogEnd, skyHorizon);
}

void Renderer::begin3DView(Color top, Color bottom, float fov, float x, float y, float w, float h) {
    float s = std::min((float)W / 1280.0f, (float)H / 720.0f);
    if (s < 1e-4f) s = 1e-4f;
    float ox = ((float)W - 1280.0f * s) * 0.5f;
    float oy = ((float)H - 720.0f * s) * 0.5f;
    int px = (int)(ox + x * s), pw = (int)(w * s);
    int pyTop = (int)(oy + y * s), ph = (int)(h * s);
    int py = H - pyTop - ph;                  // OpenGL views are bottom-up
    glEnable(GL_SCISSOR_TEST);
    glScissor(px, py, std::max(1, pw), std::max(1, ph));
    // Clear the whole depth buffer once so earlier 3D in this frame can never
    // bleed into the panel's depth range.
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, W, H);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glScissor(px, py, std::max(1, pw), std::max(1, ph));
    begin3DPixels(top, bottom, fov, px, py, pw, ph, fogStart, fogEnd, skyHorizon);
}

void Renderer::setCamera(float ex, float ey, float ez, float tx, float ty, float tz) {
    float fx = tx - ex, fy = ty - ey, fz = tz - ez;
    float fl = std::sqrt(fx * fx + fy * fy + fz * fz);
    if (fl < 1e-5f) { fx = 0; fy = 0; fz = 1; fl = 1; }
    fx /= fl; fy /= fl; fz /= fl;

    // Screen position of the horizon for the current pitch, so the sky can be
    // painted in the same colour the distance fog fades to.
    {
        float pitch = std::atan2(-fy, std::sqrt(fx * fx + fz * fz) + 1e-6f);
        float halfTan = std::tan(curFov * PI / 360.0f);
        if (halfTan < 1e-4f) halfTan = 1e-4f;
        float ndc = std::tan(pitch) / halfTan;
        skyHorizon = std::min(0.995f, std::max(0.0f, 0.5f + 0.5f * ndc));
    }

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
    glDisable(GL_FOG);
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, W, H);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    // Fixed 1280x720 design space, uniformly scaled and centred so the UI is
    // never stretched when the window aspect differs from 16:9.
    float s = std::min((float)W / 1280.0f, (float)H / 720.0f);
    if (s < 1e-4f) s = 1e-4f;
    float vw = (float)W / s, vh = (float)H / s;
    float vx = (1280.0f - vw) * 0.5f, vy = (720.0f - vh) * 0.5f;
    glOrtho(vx, vx + vw, vy + vh, vy, -1, 1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    // 2D painting never needs depth or fog; make that state explicit so the
    // 3D pass starts from a known state every frame.
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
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
    auto byte = [](float v) {
        return (unsigned char)std::min(255.0f, std::max(0.0f, v * 255.0f));
    };
    for (const GVertex& v : src.v) {
        int hi = std::max({v.c[0], v.c[1], v.c[2]});
        float lum = hi / 255.0f;
        float d = std::max(0.0f, v.n[0] * lx + v.n[1] * ly + v.n[2] * lz);
        // Three cel bands from the vertex normal, so the model keeps its
        // hand-painted look under any paint colour.
        float light = d > 0.62f ? 1.0f : (d > 0.28f ? 0.88f : 0.74f);
        float r, g, b;
        if (lum < 0.24f) {
            // Tyres, wheel wells, glass and grilles. These GLBs store no hue,
            // so the dark band is picked by luminance alone.
            float t = lum / 0.24f;                 // 0 = blackest trim
            float base = 0.11f + 0.17f * t;
            r = base + body.r * 0.07f;
            g = base + body.g * 0.07f;
            b = base * 1.1f + body.b * 0.08f;
        } else {
            // Everything brighter than the trim band is bodywork. The old
            // code sent every unsaturated panel to pure white, which made
            // whole cars render as white blobs whatever you painted them.
            float t = std::min(1.0f, (lum - 0.24f) / 0.68f);
            float shade = (0.74f + 0.28f * t) * light;
            Color c = body;
            if (lum > 0.88f) {
                // Brightest band reads as glass / chrome: pull it to white so
                // windows still sparkle instead of turning into flat paint.
                float k = std::min(1.0f, (lum - 0.88f) / 0.12f) * 0.62f;
                c.r += (1.0f - c.r) * k;
                c.g += (1.0f - c.g) * k;
                c.b += (1.0f - c.b) * k;
            }
            r = c.r * shade;
            g = c.g * shade;
            b = c.b * shade;
        }
        pack(verts, v.p[0], v.p[1], v.p[2], v.n[0], v.n[1], v.n[2],
             byte(r), byte(g), byte(b), 255);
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
        // Soft blob: three stacked fans instead of one hard-edged disc.
        glDisableClientState(GL_COLOR_ARRAY);
        glEnable(GL_BLEND);
        glDepthMask(GL_FALSE);
        for (int ring = 0; ring < 3; ++ring) {
            float k = 1.0f - ring * 0.28f;
            glColor4f(0.04f, 0.04f, 0.07f, 0.14f);
            glBegin(GL_TRIANGLE_FAN);
            glVertex3f(x, 0.03f, z);
            for (int i = 0; i <= 22; ++i) {
                float a = (float)i / 22.0f * 6.2831853f;
                glVertex3f(x + std::cos(a) * 1.85f * k * scale, 0.03f,
                           z + std::sin(a) * 2.45f * k * scale);
            }
            glEnd();
        }
        glDepthMask(GL_TRUE);
    }
    glPushMatrix();
    glTranslatef(x, 0, z);
    glRotatef(heading * 180.0f / PI, 0, 1, 0);
    glScalef(scale, scale, scale);
    glEnable(GL_CULL_FACE);
    drawMesh(m);
    if (outline) {
        glDisableClientState(GL_COLOR_ARRAY);
        glColor4f(0.035f, 0.03f, 0.07f, 1.0f);
        glEnable(GL_CULL_FACE);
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
    glPopMatrix();
}

void Renderer::drawBillboard(float x, float y, float z, float size, Color c, float alpha) {
    if (alpha <= 0.004f) return;
    float rx = camRight[0] * size, ry = camRight[1] * size, rz = camRight[2] * size;
    float ux = camUp[0] * size, uy = camUp[1] * size, uz = camUp[2] * size;
    glDisable(GL_TEXTURE_2D);
    // The vertex-colour array from the last mesh draw must be switched off, or
    // the billboard takes its colour from stale car vertices (opaque slabs
    // covering the player's car) instead of glColor4f.
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDepthMask(false);
    if (alpha > 1.0f) alpha = 1.0f;
    // Soft puff: a fan whose rim fades to fully transparent, so the sprite has
    // no hard square edge.
    glBegin(GL_TRIANGLE_FAN);
    glColor4f(c.r, c.g, c.b, alpha);
    glVertex3f(x, y, z);
    glColor4f(c.r, c.g, c.b, 0.0f);
    for (int i = 0; i <= 12; ++i) {
        float a = (float)i / 12.0f * 6.2831853f;
        float ca = std::cos(a), sa = std::sin(a);
        glVertex3f(x + rx * ca + ux * sa, y + ry * ca + uy * sa, z + rz * ca + uz * sa);
    }
    glEnd();
    glDepthMask(true);
}

void Renderer::rect(float x, float y, float w, float h, Color c, float a) {
    glDisableClientState(GL_COLOR_ARRAY);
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
    stbtt_bakedchar* chars = (stbtt_bakedchar*)fontData;
    if (!chars) return s.size() * px * 0.55f;
    float scale = px / FONT_SIZE, total = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char ch = (unsigned char)s[i];
        // UTF-8 middle dot U+00B7 is drawn as a small square; give it the
        // same advance the drawing path uses.
        if (ch == 0xC2 && i + 1 < s.size() && (unsigned char)s[i + 1] == 0xB7) {
            total += px * 0.5f;
            ++i;
            continue;
        }
        if (ch < 32 || ch >= 128) { total += px * 0.25f; continue; }
        total += chars[ch - 32].xadvance * scale;
    }
    return total;
}

void Renderer::text(float x, float y, const std::string& s, float px, Color c, int align, float a) {
    if (s.empty() || !fontTex || !fontData) return;
    stbtt_bakedchar* chars = (stbtt_bakedchar*)fontData;
    float scale = px / FONT_SIZE;
    float width = textWidth(s, px);
    if (align == 1) x -= width * 0.5f;
    else if (align == 2) x -= width;

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, fontTex);
    glColor4f(c.r, c.g, c.b, a);
    // `y` is the top of the capital letters, matching every UI call site.
    // Place every glyph on one shared baseline (derived from 'H') so x-height
    // and ascenders keep their relative offsets from the baked atlas. The old
    // code subtracted each glyph's own yoff, which top-aligned every glyph and
    // broke lowercase letters and descenders.
    const float capOff = -(float)chars['H' - 32].yoff;
    const float baselineY = y + capOff * scale;
    float penX = x;
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char ch = (unsigned char)s[i];
        if (ch == 0xC2 && i + 1 < s.size() && (unsigned char)s[i + 1] == 0xB7) {
            float r = std::max(1.0f, px * 0.075f);
            float cx = penX + px * 0.25f;
            float cy = y + capOff * scale * 0.5f;
            glDisable(GL_TEXTURE_2D);
            glBegin(GL_QUADS);
            glVertex2f(cx - r, cy - r); glVertex2f(cx + r, cy - r);
            glVertex2f(cx + r, cy + r); glVertex2f(cx - r, cy + r);
            glEnd();
            glEnable(GL_TEXTURE_2D);
            penX += px * 0.5f;
            ++i;
            continue;
        }
        if (ch < 32 || ch >= 128) { penX += px * 0.25f; continue; }
        const stbtt_bakedchar& b = chars[ch - 32];
        // Compute the quad directly in screen pixels. stbtt_GetBakedQuad
        // rounds in baked-font pixels, which snapped small text to a coarse
        // grid once scaled down.
        float x0 = penX + b.xoff * scale;
        float x1 = x0 + (b.x1 - b.x0) * scale;
        float yTop = baselineY + b.yoff * scale;
        float yBot = yTop + (b.y1 - b.y0) * scale;
        if (b.x1 > b.x0 && b.y1 > b.y0) {
            float s0 = b.x0 / (float)ATLAS, s1 = b.x1 / (float)ATLAS;
            float t0 = b.y0 / (float)ATLAS, t1 = b.y1 / (float)ATLAS;
            glBegin(GL_QUADS);
            glTexCoord2f(s0, t0); glVertex2f(x0, yTop);
            glTexCoord2f(s1, t0); glVertex2f(x1, yTop);
            glTexCoord2f(s1, t1); glVertex2f(x1, yBot);
            glTexCoord2f(s0, t1); glVertex2f(x0, yBot);
            glEnd();
        }
        penX += b.xadvance * scale;
    }
    glDisable(GL_TEXTURE_2D);
}
