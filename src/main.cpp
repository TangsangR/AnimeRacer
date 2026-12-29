#include "game.h"
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {
void writeBMP(const char* path, int w, int h, const std::vector<unsigned char>& rgb) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return;
    int rowSize = w * 3;
    int pad = (4 - rowSize % 4) % 4;
    int dataSize = (rowSize + pad) * h;
    unsigned char hdr[54] = {'B', 'M'};
    int total = 54 + dataSize;
    std::memcpy(hdr + 2, &total, 4);
    hdr[10] = 54; hdr[14] = 40;
    std::memcpy(hdr + 18, &w, 4); std::memcpy(hdr + 22, &h, 4);
    hdr[26] = 1; hdr[28] = 24;
    std::memcpy(hdr + 34, &dataSize, 4);
    f.write((const char*)hdr, 54);
    std::vector<unsigned char> row(rowSize + pad, 0);
    for (int y = 0; y < h; ++y) {
        const unsigned char* src = rgb.data() + (size_t)y * w * 3;
        for (int x = 0; x < w; ++x) {
            row[x * 3 + 0] = src[x * 3 + 2];
            row[x * 3 + 1] = src[x * 3 + 1];
            row[x * 3 + 2] = src[x * 3 + 0];
        }
        f.write((const char*)row.data(), rowSize + pad);
    }
}

int keyFromName(const std::string& n) {
    if (n == "W") return 'W';
    if (n == "A") return 'A';
    if (n == "S") return 'S';
    if (n == "D") return 'D';
    if (n == "SHIFT") return VK_SHIFT;
    if (n == "SPACE") return VK_SPACE;
    if (n == "UP") return VK_UP;
    if (n == "DOWN") return VK_DOWN;
    if (n == "LEFT") return VK_LEFT;
    if (n == "RIGHT") return VK_RIGHT;
    if (n == "ENTER") return VK_RETURN;
    if (n == "ESC") return VK_ESCAPE;
    return 0;
}
}

namespace {
Game game;

LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            game.in.keys[(int)wParam] = true;
            game.onKey((int)wParam, true);
            if (wParam == VK_SPACE || wParam == VK_UP || wParam == VK_DOWN ||
                wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_F11) return 0;
            break;
        case WM_KEYUP:
        case WM_SYSKEYUP:
            game.in.keys[(int)wParam] = false;
            game.onKey((int)wParam, false);
            return 0;
        case WM_MOUSEMOVE:
            game.in.mx = (float)(short)LOWORD(lParam) * 1280.0f / std::max(1, game.r.W);
            game.in.my = (float)(short)HIWORD(lParam) * 720.0f / std::max(1, game.r.H);
            return 0;
        case WM_LBUTTONDOWN:
            game.in.click = true;
            game.in.mx = (float)(short)LOWORD(lParam) * 1280.0f / std::max(1, game.r.W);
            game.in.my = (float)(short)HIWORD(lParam) * 720.0f / std::max(1, game.r.H);
            return 0;
        case WM_SIZE:
            game.r.resize(LOWORD(lParam), HIWORD(lParam));
            return 0;
        case WM_CLOSE:
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProc(h, msg, wParam, lParam);
}
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int cmdShow) {
    WNDCLASSA wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = "AnimeRacerWindow";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    if (!RegisterClassA(&wc)) return 1;

    int w = 1280, h = 760;
    HWND hwnd = CreateWindowExA(0, "AnimeRacerWindow", "ANIME RACER - Cel-Shaded Street Racing",
                                WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                                CW_USEDEFAULT, CW_USEDEFAULT, w, h,
                                nullptr, nullptr, hInst, nullptr);
    if (!hwnd) return 1;
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);

    if (!game.r.init(hwnd)) {
        MessageBoxA(hwnd, "OpenGL could not be initialised.", "Anime Racer", MB_ICONERROR);
        return 1;
    }
    game.r.resize(w, h - 40);
    game.init(hwnd);

    // Dev-only deterministic screenshot harness. Enabled only when AR_SHOT is set.
    if (const char* shotPath = std::getenv("AR_SHOT")) {
        std::string screen = std::getenv("AR_SCREEN") ? std::getenv("AR_SCREEN") : "menu";
        int level = std::getenv("AR_LEVEL") ? std::atoi(std::getenv("AR_LEVEL")) : 0;
        int frames = std::getenv("AR_FRAMES") ? std::atoi(std::getenv("AR_FRAMES")) : 20;
        game.debugSetScreen(screen, level);
        if (const char* keys = std::getenv("AR_KEYS")) {
            std::stringstream ss(keys);
            std::string k;
            while (std::getline(ss, k, ',')) {
                int vk = keyFromName(k);
                if (vk) game.in.keys[vk] = true;
            }
        }
        for (int i = 0; i < frames; ++i) {
            game.update(1.0f / 60.0f);
            game.draw();
        }
        int vw = game.r.W, vh = game.r.H;
        std::vector<unsigned char> pix((size_t)vw * vh * 3);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadBuffer(GL_BACK);
        glReadPixels(0, 0, vw, vh, GL_RGB, GL_UNSIGNED_BYTE, pix.data());
        writeBMP(shotPath, vw, vh, pix);
        game.r.swap();
        game.shutdown();
        game.r.shutdown();
        DestroyWindow(hwnd);
        return 0;
    }

    LARGE_INTEGER freq, prev, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev);
    MSG msg{};
    bool running = true;
    while (running) {
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { running = false; break; }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (!running) break;
        QueryPerformanceCounter(&now);
        double dt = (double)(now.QuadPart - prev.QuadPart) / freq.QuadPart;
        prev = now;
        // Drive the simulation with the real frame time (clamped) instead of a
        // fixed 1/60 accumulator. On a 75/144 Hz display that removes the
        // stutter you get from rendering between fixed steps, and it keeps the
        // controls feeling attached to the screen.
        if (dt > 0.05) dt = 0.05;      // never step more than 50 ms at once
        if (dt < 0.0001) dt = 0.0001;
        game.update((float)dt);
        game.draw();
        game.r.swap();
        game.in.click = false;
    }
    game.shutdown();
    game.r.shutdown();
    DestroyWindow(hwnd);
    return 0;
}
