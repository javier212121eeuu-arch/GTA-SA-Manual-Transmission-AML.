#pragma once
// Etapa 2: sube, baja, cambio rapido, embrague y reversa (Infernus).
// Incluir DESPUES de "EngineStartStop.h" (reutiliza startstop::OneShot).
// WAV PCM 16 bits mono 44100 Hz en ManualTransmission/sonidos/infernus/:
// sube.wav, baja.wav, rapido.wav, embrague.wav, reversa.wav (se repite)
#include <chrono>
#include <cstdio>

namespace shiftfx {
    inline startstop::OneShot g_up, g_down, g_fast, g_clutch, g_reverse;
    inline int g_gear = 0;  // -1 reversa, 0 neutro, 1..5
    inline std::chrono::steady_clock::time_point g_last;

    inline void Install() {
        const char* config = aml->GetConfigPath();
        if (!config) return;
        auto load = [config](startstop::OneShot& s, const char* name) {
            char path[700];
            std::snprintf(path, sizeof(path), "%s/ManualTransmission/sonidos/infernus/%s", config, name);
            s.Load(path);
        };
        load(g_up, "sube.wav");
        load(g_down, "baja.wav");
        load(g_fast, "rapido.wav");
        load(g_clutch, "embrague.wav");
        load(g_reverse, "reversa.wav");
    }

    // Llamar en cada frame. inCar=false al estar fuera del Infernus.
    inline void Update(bool inCar, int gear) {
        if (!inCar) {
            g_gear = 0;
            g_reverse.Stop();
            return;
        }
        if (gear != g_gear) {
            const auto now = std::chrono::steady_clock::now();
            const bool fast = now - g_last < std::chrono::milliseconds(700);
            g_last = now;
            g_clutch.Play();
            if (fast && !g_fast.pcm.empty()) g_fast.Play();
            else if (gear > g_gear) g_up.Play();
            else g_down.Play();
            if (g_gear == -1) g_reverse.Stop();
            g_gear = gear;
        }
        // Reversa: volver a encolar cuando termina
        if (g_gear == -1 && g_reverse.queue) {
            SLAndroidSimpleBufferQueueState state {};
            (*g_reverse.queue)->GetState(g_reverse.queue, &state);
            if (state.count == 0) g_reverse.Play();
        }
    }
}
