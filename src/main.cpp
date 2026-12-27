#include "game.h"
#include <windows.h>
#include <algorithm>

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

    LARGE_INTEGER freq, prev, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev);
    double acc = 0;
    const double step = 1.0 / 60.0;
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
        if (dt > 0.25) dt = 0.25;
        acc += dt;
        int n = 0;
        while (acc >= step && n++ < 5) { game.update((float)step); acc -= step; }
        game.draw();
        game.r.swap();
        game.in.click = false;
    }
    game.shutdown();
    game.r.shutdown();
    DestroyWindow(hwnd);
    return 0;
}
