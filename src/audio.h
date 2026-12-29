#pragma once

// Tiny procedural audio engine: a software mixer feeding winmm waveOut.
// Everything (music loops per track, engine tone, one-shot effects) is
// synthesised in code, so the game still ships without a single sound file.
void audioInit();
void audioShutdown();

void audioSetVolumes(float master, float sfx);

void audioClick();
void audioBoost();
void audioCrash();

// Continuous engine tone. rpm and load are 0..1; `on` false silences it.
void audioSetEngine(bool on, float rpm, float load);

// Background music: -1 = menu theme, 0..4 = the five track themes.
void audioSetMusic(int theme);
