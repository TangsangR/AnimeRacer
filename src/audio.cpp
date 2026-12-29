#include "audio.h"
#include <windows.h>
#include <mmsystem.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>
#include <vector>

namespace {
constexpr int RATE = 44100;
constexpr int CH = 2;
constexpr int BLOCK = 1024;
constexpr int NBUF = 4;
constexpr float PI = 3.14159265358979323846f;

// ---------------------------------------------------------------- shared state
// The game thread only writes these; the mixer thread reads them.
std::atomic<float> gMaster{0.7f};
std::atomic<float> gSfx{0.8f};
std::atomic<float> gMusicGain{0.42f};
std::atomic<float> gEngineGain{0.0f};
std::atomic<float> gEngineRpm{0.0f};
std::atomic<float> gEngineLoad{0.0f};
std::atomic<int> gTheme{-1};

HWAVEOUT hwo = nullptr;
HANDLE evDone = nullptr;
WAVEHDR hdr[NBUF];
short pcm[NBUF][BLOCK * CH];
bool prepared[NBUF]{};
std::thread worker;
std::atomic<bool> running{false};

// --------------------------------------------------------------------- music
struct Theme {
    float bpm;
    int root;        // midi note of the tonic
    int third;       // 3 = minor, 4 = major
    int chord[4];    // semitone offset of each bar's chord
    float lead, bass, drums;
    int style;       // how busy the arpeggio is
};

Theme themeFor(int idx) {
    switch (idx) {
        case 0: return {128.f, 45, 4, {0, 7, 5, 7}, 0.20f, 0.30f, 0.22f, 0};  // CITY HIGHWAY  bright synth pop
        case 1: return {104.f, 50, 4, {0, 5, 7, 5}, 0.19f, 0.24f, 0.13f, 1};  // SAKURA PASS   airy pentatonic
        case 2: return {112.f, 52, 4, {0, 5, 9, 7}, 0.20f, 0.26f, 0.15f, 2};  // SUNSET BEACH  laid back
        case 3: return {134.f, 41, 3, {0, 8, 5, 7}, 0.23f, 0.30f, 0.24f, 3};  // NEON NIGHT    synthwave
        default: return {142.f, 43, 3, {0, 3, 8, 7}, 0.25f, 0.31f, 0.28f, 4}; // STORM RIDGE   driving
    }
}
Theme menuTheme() { return {98.f, 48, 4, {0, 5, 7, 5}, 0.17f, 0.22f, 0.10f, 1}; }

std::vector<std::vector<float>> musicLoops;

float midiFreq(float note) { return 440.0f * std::pow(2.0f, (note - 69.0f) / 12.0f); }

std::vector<float> renderMusic(const Theme& th) {
    const float stepDur = 60.0f / th.bpm / 4.0f;      // one 16th note
    const int stepsPerBar = 16;
    const int bars = 4;
    const int totalSteps = stepsPerBar * bars;
    const float loopDur = totalSteps * stepDur;
    const int total = std::max(1, (int)(loopDur * RATE));
    std::vector<float> buf((size_t)total, 0.0f);

    auto addTone = [&](float startSec, float freq, float dur, float amp, int wave, float decay) {
        int s0 = (int)(startSec * RATE);
        int n = (int)(dur * RATE);
        float ph = 0.0f;
        for (int i = 0; i < n; ++i) {
            int p = (s0 + i) % total;
            if (p < 0) p += total;
            float t = (float)i / RATE;
            float env = std::min(1.0f, t * 900.0f) * std::exp(-t * decay);
            float v;
            switch (wave) {
                case 0: v = ph * 2.0f - 1.0f; break;                          // saw
                case 1: v = ph < 0.42f ? 1.0f : -1.0f; break;                 // pulse
                default: v = std::sin(ph * 2.0f * PI); break;                 // sine
            }
            buf[(size_t)p] += v * env * amp;
            ph += freq / RATE;
            if (ph >= 1.0f) ph -= 1.0f;
        }
    };
    auto addNoise = [&](float startSec, float dur, float amp, float decay) {
        int s0 = (int)(startSec * RATE);
        int n = (int)(dur * RATE);
        unsigned int seed = 22222u + (unsigned int)(startSec * 1000.0f);
        for (int i = 0; i < n; ++i) {
            int p = (s0 + i) % total;
            float t = (float)i / RATE;
            seed = seed * 1664525u + 1013904223u;
            float noise = ((float)(seed >> 8) / 8388608.0f) - 1.0f;
            buf[(size_t)p] += noise * std::exp(-t * decay) * amp;
        }
    };
    auto addKick = [&](float startSec, float amp) {
        int s0 = (int)(startSec * RATE);
        int n = (int)(0.17f * RATE);
        float ph = 0.0f;
        for (int i = 0; i < n; ++i) {
            int p = (s0 + i) % total;
            float t = (float)i / RATE;
            float f = 128.0f * std::exp(-t * 24.0f) + 44.0f;
            ph += f / RATE;
            if (ph >= 1.0f) ph -= 1.0f;
            buf[(size_t)p] += std::sin(ph * 2.0f * PI) * std::exp(-t * 17.0f) * amp;
        }
    };

    // Lead patterns: which 16ths carry an arpeggio note.
    static const char* patterns[5] = {
        "x.xxx.xxx.xxx.xx",
        "x...x.x.x...x.x.",
        "x.x.x.x.x.x.x.xx",
        "xx.x.xxx.xx.x.xx",
        "xxxx.xxxxxxxx.xx"
    };
    const char* pat = patterns[std::min(4, std::max(0, th.style))];

    for (int bar = 0; bar < bars; ++bar) {
        int chordRoot = th.root + th.chord[bar];
        float barStart = bar * stepsPerBar * stepDur;
        int tones[4] = {0, th.third, 7, 12};

        for (int step = 0; step < stepsPerBar; ++step) {
            float at = barStart + step * stepDur;
            // bass: driving 8ths with an accent on the bar start
            if (step % 2 == 0) {
                float f = midiFreq((float)(chordRoot - 12 + (step % 8 == 6 ? 7 : 0)));
                addTone(at, f, stepDur * 1.7f, th.bass * (step % 4 == 0 ? 1.0f : 0.72f), 0, 9.0f);
            }
            // arpeggio
            if (pat[step] == 'x') {
                int tone = tones[(step * 3 + bar) % 4];
                float f = midiFreq((float)(chordRoot + 12 + tone));
                addTone(at, f, stepDur * 1.15f, th.lead * 0.8f, 1, 15.0f);
                // gentle octave shimmer on top
                addTone(at, f * 2.0f, stepDur * 0.8f, th.lead * 0.22f, 2, 24.0f);
            }
            // drums
            if (step == 0 || step == 8) addKick(at, th.drums * 1.15f);
            if (step == 4 || step == 12) addNoise(at, 0.13f, th.drums * 0.55f, 26.0f);
            if (step % 2 == 1) addNoise(at, 0.035f, th.drums * 0.16f, 90.0f);
        }
    }

    // Normalise so every loop sits at a similar loudness.
    float peak = 0.0f;
    for (float v : buf) peak = std::max(peak, std::fabs(v));
    if (peak > 0.0001f) {
        float k = 0.82f / peak;
        for (float& v : buf) v *= k;
    }
    return buf;
}

void buildMusic() {
    musicLoops.clear();
    musicLoops.push_back(renderMusic(menuTheme()));   // index 0 == menu
    for (int i = 0; i < 5; ++i) musicLoops.push_back(renderMusic(themeFor(i)));
}
const std::vector<float>* currentMusic() {
    int t = gTheme.load();
    int idx = t < 0 ? 0 : std::min((int)musicLoops.size() - 1, t + 1);
    if (idx < 0 || idx >= (int)musicLoops.size()) return nullptr;
    return &musicLoops[(size_t)idx];
}

// --------------------------------------------------------------------- engine
float engPhaseA = 0.0f, engPhaseB = 0.0f, engLP = 0.0f;
float engineSample(float vol) {
    float rpm = gEngineRpm.load();
    float load = gEngineLoad.load();
    float gain = gEngineGain.load();
    if (gain <= 0.0001f) { engLP *= 0.9f; return 0.0f; }
    // Firing frequency climbs with speed; a touch of detune gives it growl.
    float f = 46.0f + rpm * 172.0f + load * 8.0f;
    engPhaseA += f / RATE;
    if (engPhaseA >= 1.0f) engPhaseA -= 1.0f;
    engPhaseB += (f * 1.507f) / RATE;
    if (engPhaseB >= 1.0f) engPhaseB -= 1.0f;
    float saw = engPhaseA * 2.0f - 1.0f;
    float saw2 = engPhaseB * 2.0f - 1.0f;
    float sub = std::sin(engPhaseA * 2.0f * PI * 0.5f);
    float raw = saw * 0.34f + saw2 * 0.18f + sub * 0.48f;
    engLP += (raw - engLP) * 0.28f;                  // one-pole low pass
    return engLP * vol * gain * (0.35f + 0.65f * load);
}

// ---------------------------------------------------------------- one-shots
struct Shot {
    bool active = false;
    float phase = 0, freq = 440, freqEnd = 440;
    float env = 0, decay = 12, amp = 0.4f;
    int wave = 2;
};
Shot shots[8];

void triggerShot(float freq, float freqEnd, float decay, float amp, int wave) {
    int slot = 0;
    for (int i = 0; i < 8; ++i)
        if (!shots[i].active) { slot = i; break; }
    if (shots[slot].active) {   // all busy: steal the quietest
        float lowest = 1e9f;
        for (int i = 0; i < 8; ++i)
            if (shots[i].env < lowest) { lowest = shots[i].env; slot = i; }
    }
    Shot& s = shots[slot];
    s.active = true;
    s.phase = 0; s.freq = freq; s.freqEnd = freqEnd;
    s.env = 1.0f; s.decay = decay; s.amp = amp; s.wave = wave;
}

float shotSample(float vol) {
    float sum = 0.0f;
    for (Shot& s : shots) {
        if (!s.active) continue;
        float v;
        if (s.wave == 3) {
            // filtered noise for crashes
            static unsigned int seed = 99173u;
            seed = seed * 1664525u + 1013904223u;
            v = ((float)(seed >> 8) / 8388608.0f) - 1.0f;
        } else if (s.wave == 1) {
            v = s.phase < 0.42f ? 1.0f : -1.0f;
        } else {
            v = std::sin(s.phase * 2.0f * PI);
        }
        sum += v * s.env * s.amp;
        s.phase += s.freq / RATE;
        if (s.phase >= 1.0f) s.phase -= 1.0f;
        s.freq += (s.freqEnd - s.freq) * 0.004f;
        s.env -= s.env * s.decay / RATE * 60.0f;
        if (s.env < 0.001f) { s.env = 0.0f; s.active = false; }
    }
    return sum * vol;
}

// -------------------------------------------------------------------- mixing
size_t musicPos = 0;
int lastTheme = -2;
void fillBlock(int b) {
    short* out = pcm[b];
    const std::vector<float>* mus = currentMusic();
    if (gTheme.load() != lastTheme) { musicPos = 0; lastTheme = gTheme.load(); }
    float master = gMaster.load();
    float sfxVol = master * gSfx.load();
    for (int i = 0; i < BLOCK; ++i) {
        float l = 0.0f;
        if (mus && !mus->empty()) {
            l += (*mus)[musicPos] * master * gMusicGain.load();
            if (++musicPos >= mus->size()) musicPos = 0;
        }
        l += engineSample(sfxVol);
        l += shotSample(sfxVol);
        if (l > 1.0f) l = 1.0f;
        else if (l < -1.0f) l = -1.0f;
        short v = (short)(l * 29000.0f);
        out[i * 2] = v;
        out[i * 2 + 1] = v;
    }
}

void audioThread() {
    while (running.load()) {
        WaitForSingleObject(evDone, 40);
        if (!running.load()) break;
        for (int b = 0; b < NBUF; ++b) {
            if (!prepared[b]) continue;
            if ((hdr[b].dwFlags & WHDR_DONE) == 0) continue;
            waveOutUnprepareHeader(hwo, &hdr[b], sizeof(WAVEHDR));
            fillBlock(b);
            hdr[b] = WAVEHDR{};
            hdr[b].lpData = (LPSTR)pcm[b];
            hdr[b].dwBufferLength = BLOCK * CH * (int)sizeof(short);
            waveOutPrepareHeader(hwo, &hdr[b], sizeof(WAVEHDR));
            waveOutWrite(hwo, &hdr[b], sizeof(WAVEHDR));
        }
    }
}
} // namespace

void audioInit() {
    buildMusic();
    evDone = CreateEventA(nullptr, FALSE, FALSE, nullptr);

    WAVEFORMATEX wf{};
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = CH;
    wf.nSamplesPerSec = RATE;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = CH * 2;
    wf.nAvgBytesPerSec = RATE * CH * 2;
    wf.cbSize = 0;

    if (waveOutOpen(&hwo, WAVE_MAPPER, &wf, (DWORD_PTR)evDone, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        hwo = nullptr;
        return;
    }
    for (int b = 0; b < NBUF; ++b) {
        fillBlock(b);
        hdr[b] = WAVEHDR{};
        hdr[b].lpData = (LPSTR)pcm[b];
        hdr[b].dwBufferLength = BLOCK * CH * (int)sizeof(short);
        waveOutPrepareHeader(hwo, &hdr[b], sizeof(WAVEHDR));
        waveOutWrite(hwo, &hdr[b], sizeof(WAVEHDR));
        prepared[b] = true;
    }
    running.store(true);
    worker = std::thread(audioThread);
}

void audioShutdown() {
    running.store(false);
    if (evDone) SetEvent(evDone);
    if (worker.joinable()) worker.join();
    if (hwo) {
        waveOutReset(hwo);
        for (int b = 0; b < NBUF; ++b)
            if (prepared[b]) waveOutUnprepareHeader(hwo, &hdr[b], sizeof(WAVEHDR));
        waveOutClose(hwo);
        hwo = nullptr;
    }
    if (evDone) { CloseHandle(evDone); evDone = nullptr; }
    for (int b = 0; b < NBUF; ++b) prepared[b] = false;
}

void audioSetVolumes(float master, float sfx) {
    gMaster.store(master < 0 ? 0 : master);
    gSfx.store(sfx < 0 ? 0 : sfx);
}

void audioClick() { triggerShot(1180.0f, 900.0f, 55.0f, 0.22f, 2); }
void audioBoost() { triggerShot(190.0f, 1250.0f, 10.0f, 0.30f, 0); }
void audioCrash() { triggerShot(120.0f, 60.0f, 26.0f, 0.34f, 3); }

void audioSetEngine(bool on, float rpm, float load) {
    gEngineGain.store(on ? 1.0f : 0.0f);
    gEngineRpm.store(rpm < 0 ? 0 : (rpm > 1 ? 1 : rpm));
    gEngineLoad.store(load < 0 ? 0 : (load > 1 ? 1 : load));
}

void audioSetMusic(int theme) {
    if (gTheme.load() == theme) return;
    gTheme.store(theme);
}
