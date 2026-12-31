#pragma once
// Reproduccion continua por OpenSL ES. Reutiliza el motor de audio de ShiftSound.
#include "EngineMixer.h"
#include "ShiftSound.h"
#include <atomic>
#include <chrono>

namespace enginesound {
    inline engine::Mixer g_mixer;
    inline SLAndroidSimpleBufferQueueItf g_queue = nullptr;
    inline int16_t g_buffers[2][engine::kHop];
    inline int g_next = 0;
    inline std::atomic<float> g_rpm{0.0f}, g_throttle{0.0f};
    inline std::atomic<long long> g_lastUpdate{0};

    inline long long NowMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    // Si el juego deja de actualizar (pausa, menu, fuera del carro) se apaga solo.
    inline void Feed(SLAndroidSimpleBufferQueueItf queue, void*) {
        int16_t* buffer = g_buffers[g_next];
        g_next ^= 1;
        const bool active = NowMs() - g_lastUpdate.load() < 200;
        if (active || g_mixer.gain > 0.002f) {
            g_mixer.Render(g_rpm.load(), g_throttle.load(), active, buffer);
        } else {
            std::memset(buffer, 0, sizeof(g_buffers[0]));
        }
        (*queue)->Enqueue(queue, buffer, sizeof(g_buffers[0]));
    }

    inline bool Init(const char* accelPath, const char* decelPath) {
        if (g_queue) return true;
        if (!g_mixer.Load(accelPath, decelPath) || !shiftsound::EnsureEngine()) return false;
        SLPlayItf play = nullptr;
        SLAndroidSimpleBufferQueueItf queue = nullptr;
        if (!shiftsound::CreatePlayer(2, &play, &queue)) return false;
        if ((*queue)->RegisterCallback(queue, Feed, nullptr) != SL_RESULT_SUCCESS) return false;
        g_queue = queue;
        Feed(queue, nullptr);
        Feed(queue, nullptr);
        (*play)->SetPlayState(play, SL_PLAYSTATE_PLAYING);
        return true;
    }

    inline void Update(float rpm, float throttle) {
        g_rpm.store(rpm);
        g_throttle.store(throttle);
        g_lastUpdate.store(NowMs());
    }
}
