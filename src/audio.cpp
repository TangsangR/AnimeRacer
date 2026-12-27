#include "audio.h"
#include <windows.h>
#include <mmsystem.h>
#include <cmath>
#include <functional>
#include <vector>

namespace {
constexpr int RATE = 22050;
std::vector<char> clickBuf, boostBuf, crashBuf, engineBuf;
bool engineOn = false;
float gMaster = 0.7f, gSfx = 0.8f;

std::vector<char> makeWav(float dur, const std::function<float(float)>& wave, float amp) {
    int n = (int)(RATE * dur);
    std::vector<char> out(44 + n * 2, 0);
    auto put16 = [&](size_t at, int v) {
        out[at] = (char)(v & 0xFF); out[at + 1] = (char)((v >> 8) & 0xFF);
    };
    auto put32 = [&](size_t at, int v) {
        for (int i = 0; i < 4; ++i) out[at + i] = (char)((v >> (i * 8)) & 0xFF);
    };
    const char* d = "RIFF"; for (int i = 0; i < 4; ++i) out[i] = d[i];
    put32(4, 36 + n * 2);
    const char* w = "WAVEfmt "; for (int i = 0; i < 8; ++i) out[8 + i] = w[i];
    put32(16, 16); put16(20, 1); put16(22, 1);
    put32(24, RATE); put32(28, RATE * 2); put16(32, 2); put16(34, 16);
    const char* dd = "data"; for (int i = 0; i < 4; ++i) out[36 + i] = dd[i];
    put32(40, n * 2);
    for (int i = 0; i < n; ++i) {
        float t = (float)i / RATE;
        float s = wave(t) * amp;
        if (s > 1) s = 1; if (s < -1) s = -1;
        short v = (short)(s * 32000);
        put16(44 + i * 2, v);
    }
    return out;
}

void rebuild() {
    float a = gMaster * gSfx;
    clickBuf = makeWav(0.08f, [](float t) {
        float env = std::exp(-t * 45.0f);
        return std::sin(6.28318f * 880.0f * t) * env;
    }, a * 0.6f);
    boostBuf = makeWav(0.40f, [](float t) {
        float f = 180.0f + 900.0f * t;
        float env = std::sin(3.14159f * std::min(1.0f, t / 0.40f));
        return (std::sin(6.28318f * f * t) * 0.6f + std::sin(12.566f * f * t) * 0.25f) * env;
    }, a * 0.75f);
    crashBuf = makeWav(0.28f, [](float t) {
        float env = std::exp(-t * 14.0f);
        float noise = std::sin(t * 12345.6f) * std::sin(t * 5432.1f);
        return noise * env;
    }, a * 0.6f);
    engineBuf = makeWav(0.50f, [](float t) {
        float p = t / 0.50f * 6.28318f;
        return std::sin(p * 4.0f) * 0.5f + std::sin(p * 8.0f) * 0.25f + std::sin(p * 16.0f) * 0.12f;
    }, gMaster * 0.16f);
}

void play(const std::vector<char>& b, DWORD flags = 0) {
    if (!b.empty()) PlaySoundA(b.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT | flags);
}
}

void audioInit() { rebuild(); }
void audioShutdown() { PlaySound(nullptr, nullptr, SND_ASYNC | SND_NODEFAULT); engineOn = false; }

void audioSetVolumes(float master, float sfx) {
    gMaster = master; gSfx = sfx;
    bool was = engineOn;
    if (was) audioEngine(false);
    rebuild();
    if (was) audioEngine(true);
}

void audioClick() { play(clickBuf); }
void audioBoost() { play(boostBuf); }
void audioCrash() { play(crashBuf); }

void audioEngine(bool on) {
    if (on == engineOn) return;
    engineOn = on;
    if (on) play(engineBuf, SND_LOOP);
    else PlaySound(nullptr, nullptr, SND_ASYNC | SND_NODEFAULT);
}
