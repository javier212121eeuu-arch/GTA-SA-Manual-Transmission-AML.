#pragma once
// Etapa 1: arranque y apagado del Infernus (411).
// Requiere ManualTransmission/sonidos/infernus/arranque.wav y apagado.wav
// en PCM 16 bits, mono, 44100 Hz.
#include "ShiftSound.h"
#include <cstdint>
#include <cstdio>
#include <vector>

namespace startstop {
    struct OneShot {
        std::vector<uint8_t> pcm;
        SLPlayItf play = nullptr;
        SLAndroidSimpleBufferQueueItf queue = nullptr;

        void Load(const char* path) {
            // LoadWav escribe en g_pcm: se aparta el sonido de cambio y se repone.
            std::vector<uint8_t> shift;
            shift.swap(shiftsound::g_pcm);
            const bool ok = shiftsound::LoadWav(path);
            pcm.swap(shiftsound::g_pcm);
            shiftsound::g_pcm.swap(shift);
            if (!ok || !shiftsound::EnsureEngine() ||
                !shiftsound::CreatePlayer(1, &play, &queue)) {
                play = nullptr;
                queue = nullptr;
                pcm.clear();
                return;
            }
            (*play)->SetPlayState(play, SL_PLAYSTATE_PLAYING);
        }

        void Stop() {
            if (queue) (*queue)->Clear(queue);
        }

        void Play() {
            if (!queue || pcm.empty()) return;
            Stop();
            (*queue)->Enqueue(queue, pcm.data(), static_cast<SLuint32>(pcm.size()));
        }
    };

    inline OneShot g_start, g_stop;
    inline bool g_inside = false;

    inline void Update() {
        CPlayerPed* p = FindPlayerPed(-1);
        const bool inside = p && p->bInVehicle && p->m_pVehicle &&
                            p->m_pVehicle->m_nModelIndex == 411;
        if (inside == g_inside) return;
        g_inside = inside;
        if (inside) {
            g_stop.Stop();
            g_start.Play();
        } else {
            g_start.Stop();
            g_stop.Play();
        }
    }

    inline void Install() {
        static bool installed = false;
        if (installed || !aml) return;
        const char* config = aml->GetConfigPath();
        if (!config || !*config) return;

        char path[700] = {};
        std::snprintf(path, sizeof(path),
            "%s/ManualTransmission/sonidos/infernus/arranque.wav", config);
        g_start.Load(path);
        std::snprintf(path, sizeof(path),
            "%s/ManualTransmission/sonidos/infernus/apagado.wav", config);
        g_stop.Load(path);

        Events::gameProcessEvent += []() { Update(); };
        installed = true;
    }
}
