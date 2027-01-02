#pragma once
// Freno, frenazo, freno de mano y escape (Infernus). golpe.wav queda desactivado
// hasta disponer de una deteccion real de colision.
#include <chrono>
#include <cstdio>

namespace extras {
inline startstop::OneShot g_brake, g_hard, g_hand, g_exhaust;

inline void Install() {
    const char* config = aml->GetConfigPath();
    if (!config) return;
    auto load = [config](startstop::OneShot& s, const char* name) {
        char path[700];
        std::snprintf(path, sizeof(path), "%s/ManualTransmission/sonidos/infernus/%s", config, name);
        s.Load(path);
    };
    load(g_brake, "freno.wav");
    load(g_hard, "frenazo.wav");
    load(g_hand, "frenomano.wav");
    load(g_exhaust, "escape.wav");
}

// Llamar en cada frame; car = nullptr fuera del Infernus.
inline void Update(CVehicle* car) {
    using Clock = std::chrono::steady_clock;
    static CVehicle* last = nullptr;
    static Clock::time_point sample, cooldown;
    static float speed = 0.0f, gas = 0.0f;
    static bool hand = false;
    const auto now = Clock::now();
    if (!car || car != last) {
        last = car;
        sample = now;
        speed = car ? car->GetSpeedKmh() : 0.0f;
        gas = 0.0f;
        hand = false;
        return;
    }
    const bool handNow = car->bIsHandbrakeOn;
    if (handNow && !hand) g_hand.Play();
    hand = handNow;
    const float gasNow = car->m_fGasPedal;
    if (gas > 0.8f && gasNow < 0.2f && speed > 60.0f) g_exhaust.Play();
    gas = gasNow;

    const float seconds = std::chrono::duration<float>(now - sample).count();
    if (seconds < 0.1f) return;
    const float current = car->GetSpeedKmh();
    const float drop = (speed - current) / seconds;  // km/h perdidos por segundo
    if (now >= cooldown && !handNow && speed > 20.0f) {
        startstop::OneShot* s = drop > 55.0f ? &g_hard
            : (drop > 22.0f && gasNow <= 0.0f) ? &g_brake : nullptr;
        if (s) {
            s->Play();
            cooldown = now + std::chrono::milliseconds(900);
        }
    }
    speed = current;
    sample = now;
}
}
