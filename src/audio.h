#pragma once

// Tiny procedural sound: generated PCM buffers played through winmm.
// No audio files, no codecs, no extra memory footprint.
void audioInit();
void audioShutdown();
void audioClick();
void audioBoost();
void audioCrash();
void audioEngine(bool on);
void audioSetVolumes(float master, float sfx);
