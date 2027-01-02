#pragma once
// Boton del garaje. Solo aparece en el Infernus casi detenido.
// Cada motor usa ManualTransmission/sonidos/motorN/aceleracion.gin y desaceleracion.gin.
#include "EngineSound.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <utility>

namespace garage {
    inline bool g_open = false;
    constexpr int kMotors = 4;
    inline std::unique_ptr<engine::Mixer> g_motor[kMotors];
    inline int g_choice = -1;  // -1 = sonido normal del carro

    inline void Choose(int i) {
        if (i < 0 || i >= kMotors) return;
        if (!g_motor[i]) {
            const char* config = aml->GetConfigPath();
            if (!config) return;
            char a[700], d[700];
            std::snprintf(a, sizeof(a), "%s/ManualTransmission/sonidos/motor%d/aceleracion.gin", config, i + 1);
            std::snprintf(d, sizeof(d), "%s/ManualTransmission/sonidos/motor%d/desaceleracion.gin", config, i + 1);
            std::unique_ptr<engine::Mixer> m(new engine::Mixer());
            if (!m->Load(a, d)) return;
            g_motor[i] = std::move(m);
        }
        g_choice = i;
        enginesound::g_active.store(g_motor[i].get());
    }

    // Restaura el motor elegido después de que main.cpp seleccione el vehículo.
    inline void ApplySelected() {
        if (g_choice >= 0 && g_choice < kMotors && g_motor[g_choice]) {
            enginesound::g_active.store(g_motor[g_choice].get());
        }
    }

    inline void Row(int i, float w, float h, float& x0, float& y0, float& x1, float& y1) {
        x0 = w * 0.32f; x1 = w * 0.68f;
        y0 = h * (0.21f + 0.15f * i); y1 = y0 + h * 0.12f;
    }

    inline bool CanShow() {
        CPlayerPed* p = FindPlayerPed(-1);
        return p && p->bInVehicle && p->m_pVehicle &&
               p->m_pVehicle->m_nModelIndex == 411 &&
               std::fabs(p->m_pVehicle->GetSpeedKmh()) < 3.0f;
    }

    inline void Box(float x0, float y0, float x1, float y1, const CRGBA& c) {
        CSprite2d::DrawRect(CRect(x0, y1, x1, y0), c);
    }

    inline void Draw() {
        CPlayerPed* p = FindPlayerPed(-1);
        if (g_choice >= 0 && g_choice < kMotors && g_motor[g_choice] &&
            p && p->bInVehicle && p->m_pVehicle && p->m_pVehicle->m_nModelIndex == 411) {
            enginesound::g_active.store(g_motor[g_choice].get());
        }
        if (!CanShow()) { g_open = false; return; }
        const float w = static_cast<float>(RsGlobal.maximumWidth);
        const float h = static_cast<float>(RsGlobal.maximumHeight);
        if (w <= 0.0f || h <= 0.0f) return;
        const float x = w * 0.08f, y = h * 0.35f, s = h * 0.05f;

        Box(x - s, y - s, x + s, y + s,
            g_open ? CRGBA(40, 190, 255, 240) : CRGBA(12, 17, 24, 220));
        const CRGBA white(245, 250, 255, 255);
        Box(x - s * 0.25f, y - s * 0.6f, x + s * 0.25f, y - s * 0.35f, white);
        Box(x - s * 0.65f, y - s * 0.35f, x + s * 0.65f, y - s * 0.1f, white);
        Box(x - s * 0.5f, y - s * 0.1f, x - s * 0.3f, y + s * 0.6f, white);
        Box(x + s * 0.3f, y - s * 0.1f, x + s * 0.5f, y + s * 0.6f, white);

        if (!g_open) return;
        Box(w * 0.28f, h * 0.18f, w * 0.72f, h * 0.82f, CRGBA(5, 9, 14, 225));
        for (int i = 0; i < kMotors; ++i) {
            float x0, y0, x1, y1;
            Row(i, w, h, x0, y0, x1, y1);
            Box(x0, y0, x1, y1,
                i == g_choice ? CRGBA(40, 190, 255, 240) : CRGBA(30, 40, 55, 240));
            const float cx = (x0 + x1) * 0.5f, step = w * 0.025f;
            for (int k = 0; k <= i; ++k) {
                const float bx = cx + (k - i * 0.5f) * step;
                Box(bx - step * 0.2f, y0 + h * 0.03f,
                    bx + step * 0.2f, y1 - h * 0.03f, white);
            }
        }
    }

    inline void Touch(int action, int, int tx, int ty) {
        constexpr int kDown = 2;
        if (action != kDown || !CanShow()) return;
        const float w = static_cast<float>(RsGlobal.maximumWidth);
        const float h = static_cast<float>(RsGlobal.maximumHeight);
        const float s = h * 0.05f;
        if (std::fabs(tx - w * 0.08f) <= s && std::fabs(ty - h * 0.35f) <= s) {
            g_open = !g_open;
            return;
        }
        if (!g_open) return;
        for (int i = 0; i < kMotors; ++i) {
            float x0, y0, x1, y1;
            Row(i, w, h, x0, y0, x1, y1);
            if (tx >= x0 && tx <= x1 && ty >= y0 && ty <= y1) {
                Choose(i);
                if (g_choice == i) enginesound::StartPlayer();
                return;
            }
        }
    }

    inline void Install() {
        static bool installed = false;
        if (installed) return;
        Events::drawHudEvent += []() { Draw(); };
        Events::touchScreenEvent += [](int a, int t, int x, int y) { Touch(a, t, x, y); };
        installed = true;
    }
}
