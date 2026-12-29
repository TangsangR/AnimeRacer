#pragma once
#include <windows.h>
#include <GL/gl.h>
#include <string>
#include <vector>
#include "glb.h"

struct Color { float r = 1, g = 1, b = 1; };
constexpr Color rgb(float r, float g, float b) { return Color{ r, g, b }; }

// Plain client-side vertex arrays: OpenGL 1.1 only, no VBO extension loading,
// no extra DLLs, and small enough that memory stays tiny.
struct Mesh {
    std::vector<unsigned char> verts; // 28-byte stride: pos3, normal3, rgba4
    std::vector<unsigned int> idx;
    bool ok() const { return !verts.empty() && !idx.empty(); }
};

class Renderer {
public:
    HWND hwnd = nullptr;
    HDC hdc = nullptr;
    HGLRC ctx = nullptr;
    int W = 1280, H = 720;
    GLuint fontTex = 0;
    void* fontData = nullptr; // stbtt baked chars
    float fogStart = 150.0f, fogEnd = 420.0f;
    float curFov = 68.0f;      // vertical fov of the active 3D view
    float skyHorizon = 0.55f;  // where the sky starts fading to the zenith (0=bottom,1=top)
    void setFog(float start, float end) { fogStart = start; fogEnd = end; }
    float camRight[3] = {1, 0, 0};
    float camUp[3] = {0, 1, 0};

    bool init(HWND h);
    void shutdown();
    void resize(int w, int h);
    void swap();

    void begin3D(Color skyTop, Color skyBottom, float fov = 68.0f);
    // Same as begin3D but confined to a rectangle given in 1280x720 UI space
    // (top-left origin). Lets a menu show a live 3D preview inside a panel.
    void begin3DView(Color skyTop, Color skyBottom, float fov, float x, float y, float w, float h);
    void setCamera(float ex, float ey, float ez, float tx, float ty, float tz);
    void begin2D();

    // GPU resources. Raw meshes carry their own flat/cel vertex colours.
    Mesh uploadMesh(const std::vector<unsigned char>& verts, const std::vector<unsigned int>& idx);
    Mesh uploadCar(const Model& m, Color body);
    void drawMesh(const Mesh& m);
    void drawCar(const Mesh& m, float x, float z, float heading, float scale, bool outline, bool shadow);
    void drawBillboard(float x, float y, float z, float size, Color c, float alpha);

    // 2D UI (pixel coordinates, origin top-left).
    void rect(float x, float y, float w, float h, Color c, float a = 1.0f);
    void frame(float x, float y, float w, float h, Color c, float thick = 3.0f);
    void line(float x1, float y1, float x2, float y2, Color c, float thick = 2.0f);
    void text(float x, float y, const std::string& s, float px, Color c, int align = 0, float a = 1.0f);
    float textWidth(const std::string& s, float px) const;
};
