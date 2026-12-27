#pragma once
#include <string>
#include <vector>

// One interleaved, already-centered, already-toon-shaded car mesh.
struct GVertex {
    float p[3];
    float n[3];
    unsigned char c[4];
};

struct Model {
    std::vector<GVertex> v;
    std::vector<unsigned int> idx;
    float radius = 3.0f;
    bool ok = false;
};

// Loads a .glb with a tiny built-in parser (positions, normals, indices, vertex
// colors / base color). Textures are intentionally skipped: we want flat toon
// colors and near-zero VRAM use. Returns false if the file is not a valid GLB.
bool loadGLB(const std::string& path, Model& out);

// Simple low-poly fallback car used when a .glb is missing.
Model makeBoxCar();
