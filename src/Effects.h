#pragma once
// Efectos cortos: turbo, nitro y derrape. Incluir en main.cpp despues de los headers de AML.
#include "ShiftSound.h"
#include <chrono>
#include <cstdio>
#include <utility>

namespace effects {
    struct Clip {
        std::vector<uint8_t> pcm;
        SLPlayItf play = nullptr;
        SLAndroidSimpleBufferQueueItf queue = nullptr;

        bool Load(const char* dir, const char* name) {
            char path[700];
            std::snprintf(path, sizeof(path), "%s/%s", dir, name);
            // LoadWav usa el buffer del sonido de cambio: se guarda y se restaura.
            std::vector<uint8_t> shift = std::move(shiftsound::g_pcm);
            const bool ok = shiftsound::LoadWav(path);
            if (ok) pcm = std::move(shiftsound::g_pcm);
            shiftsound::g_pcm = std::move(shift);
            if (!ok || !shiftsound::EnsureEngine() ||
                !shiftsound::CreatePlayer(1, &play, &queue)) { play = nullptr; return false; }
            (*play)->SetPlayState(play, SL_PLAYSTATE_PLAYING);
            return true;
        }
        void Stop() { if (play) (*queue)->Clear(queue); }
        void Play() {
            if (!play || pcm.empty()) return;
            (*queue)->Clear(queue);
            (*queue)->Enqueue(queue, pcm.data(), static_cast<SLuint32>(pcm.size()));
        }
        long long Ms() const { return static_cast<long long>(pcm.size()) * 1000 / 88200; }
    };

    inline Clip g_turbo, g_nitro;
    inline Clip g_skids[5];
    inline bool g_skidNow = false;

    inline void StopSkidClips() {
        for (auto& clip : g_skids) clip.Stop();
    }

    inline bool IsDirtSurface(int surface) {
        return surface == 6 ||
            (surface >= 9 && surface <= 17) ||
            (surface >= 19 && surface <= 33) ||
            (surface >= 74 && surface <= 88) ||
            (surface >= 109 && surface <= 126) ||
            (surface >= 128 && surface <= 133) ||
            (surface >= 146 && surface <= 157);
    }
    inline long long NowMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    // ---- Nitro: se detecta cuando el juego dibuja el efecto de nitro del carro. ----
    using NitroFn = void (*)(void*, float);
    inline NitroFn g_originalNitro = nullptr;
    inline void* g_playerCar = nullptr;
    inline long long g_nitroSeen = 0;

    inline void HookNitro(void* car, float state) {
        if (car == g_playerCar) g_nitroSeen = NowMs();
        g_originalNitro(car, state);
    }

    inline bool InstallNitroHook() {
        void* address = GetMainLibrarySymbol("_ZN11CAutomobile13DoNitroEffectEf");
        void* trampoline = nullptr;
        if (!address || !aml->Hook(address, reinterpret_cast<void*>(HookNitro), &trampoline))
            return false;
        g_originalNitro = reinterpret_cast<NitroFn>(trampoline);
        return g_originalNitro != nullptr;
    }

    // Devuelve cuantos de los 7 sonidos se cargaron.
    inline int Init(const char* dir) {
        int n = 0;
        n += g_turbo.Load(dir, "turbo.wav");
        n += g_nitro.Load(dir, "nitro.wav");
        for (int i = 0; i < 5; ++i) {
            char name[24];
            std::snprintf(name, sizeof(name), "derrape%d.wav", i + 1);
            n += g_skids[i].Load(dir, name);
        }
        return n;
    }

    // Llamar una vez por frame. car = nullptr si el jugador no va en un automovil.
    inline void Update(void* car, bool sporty, float rpm, float throttle, int gear,
                       float speedKmh, bool handbrake, int surfaceType) {
        static float lastThrottle = 0.0f;
        static int lastGear = 0;
        static long long nitroEnd = 0, skidEnd = 0, lastFrame = 0;
        static bool nitro = false, skid = false, skidWasDirt = false;
        static int nextSkidClip = 0, activeSkidClip = -1;
        const long long now = NowMs();
        const bool resumed = now - lastFrame > 300;   // pausa o menu
        lastFrame = now;

        if (car != g_playerCar || resumed) {
            g_playerCar = car;
            lastThrottle = throttle;
            lastGear = gear;
            g_nitroSeen = 0;
            nitro = skid = false;
            g_skidNow = false;
            g_nitro.Stop();
            StopSkidClips();
            activeSkidClip = -1;
            skidWasDirt = false;
            return;
        }
        if (!car) {
            skid = false;
            g_skidNow = false;
            StopSkidClips();
            activeSkidClip = -1;
            skidWasDirt = false;
            return;
        }

        if (sporty) {
            const bool lifted = lastThrottle > 0.6f && throttle < 0.2f && rpm > 0.45f;
            const bool shiftedUp = gear > lastGear && lastGear > 0;
            if (lifted || shiftedUp) g_turbo.Play();
        }

        const bool nitroNow = g_nitroSeen && now - g_nitroSeen < 150;
        if (nitroNow && (!nitro || now >= nitroEnd)) {
            g_nitro.Play();
            nitroEnd = now + g_nitro.Ms();
        } else if (!nitroNow && nitro) {
            g_nitro.Stop();
        }
        nitro = nitroNow;

        // Aproximacion: arranque en primera a fondo y a poca velocidad.
        const bool skidNow = (gear == 1 && throttle > 0.9f &&
            speedKmh < 45.0f) || (handbrake && speedKmh > 20.0f);
        const bool dirt = IsDirtSurface(surfaceType);
        if (!skidNow) {
            if (skid || activeSkidClip != -1) StopSkidClips();
            activeSkidClip = -1;
            skidWasDirt = false;
        } else {
            const bool surfaceChanged = skid && dirt != skidWasDirt;
            if (!skid || surfaceChanged) {
                StopSkidClips();
                activeSkidClip = dirt ? 4 : nextSkidClip;
                if (!dirt) nextSkidClip = (nextSkidClip + 1) % 4;
                g_skids[activeSkidClip].Play();
                skidEnd = now + (g_skids[activeSkidClip].Ms() > 0 ? g_skids[activeSkidClip].Ms() : 1LL);
            } else if (now >= skidEnd) {
                StopSkidClips();
                if (dirt) {
                    activeSkidClip = 4;
                } else {
                    activeSkidClip = nextSkidClip;
                    nextSkidClip = (nextSkidClip + 1) % 4;
                }
                g_skids[activeSkidClip].Play();
                skidEnd = now + std::max(1LL, g_skids[activeSkidClip].Ms());
            }
            skidWasDirt = dirt;
        }
        skid = skidNow;
        g_skidNow = skidNow;

        lastThrottle = throttle;
        lastGear = gear;
    }
}
