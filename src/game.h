#pragma once
#include "render.h"
#include <windows.h>
#include <vector>

struct Input {
    bool keys[256]{};
    float mx = 0, my = 0;   // virtual 1280x720 coordinates
    bool click = false;
};

enum GameState { MENU, LEVELS, GARAGE, SETTINGS, RACE, PAUSE, RESULTS };

struct SaveData {
    int coins = 600;
    int unlockedLevels = 1;
    int unlockedCars = 1;   // bitmask
    int selectedCar = 0;
    int selectedColor = 0;
    float bestLap[5]{};
    int masterVolume = 70;
    int sfxVolume = 80;
    int fullscreen = 0;
    int quality = 1;         // 0 low, 1 medium, 2 high
};

class Game {
public:
    Renderer r;
    Input in;
    SaveData save;
    HWND hwnd = nullptr;
    GameState state = MENU;

    void init(HWND h);
    void update(float dt);
    void draw();
    void shutdown();
    void onKey(int vk, bool down);

    // Dev-only automation hook (used by the AR_SHOT screenshot harness).
    void debugSetScreen(const std::string& screen, int level = 0);

private:
    struct Impl;
    Impl* p = nullptr;
};
