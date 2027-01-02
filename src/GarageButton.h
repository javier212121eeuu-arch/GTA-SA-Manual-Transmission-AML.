#pragma once
// Selector de cuatro motores para el Infernus. Los mixers permanecen vivos
// durante toda la ejecucion porque el hilo OpenSL ES puede estar leyendolos.
#include <aml-psdk/game_sa/Events.h>
#include <aml-psdk/game_sa/entity/PlayerPed.h>
#include <aml-psdk/game_sa/entity/Vehicle.h>
#include <aml-psdk/game_sa/engine/RsGlobal.h>
#include <aml-psdk/gta_base/Rect.h>
#include <aml-psdk/gta_base/RGBA.h>
#include "EngineSound.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

namespace garage {
    constexpr int kMotorCount = 4;
    constexpr int kTouchDown = 2;

    inline std::unique_ptr<engine::Mixer> g_motors[kMotorCount];
    inline bool g_motorLoaded[kMotorCount] = {};
    inline int g_selected = -1;
    inline bool g_open = false;
    inline bool g_installed = false;
    inline char g_configDir[512] = {};

    inline bool LoadMotor(int index) {
        if (index < 0 || index >= kMotorCount || !g_configDir[0]) return false;
        if (g_motorLoaded[index]) return true;

        char accel[700] = {};
        char decel[700] = {};
        std::snprintf(accel, sizeof(accel), "%s/sonidos/motor%d/aceleracion.gin",
                      g_configDir, index + 1);
        std::snprintf(decel, sizeof(decel), "%s/sonidos/motor%d/desaceleracion.gin",
                      g_configDir, index + 1);

        std::unique_ptr<engine::Mixer> mixer(new engine::Mixer());
        if (!mixer->Load(accel, decel)) return false;

        g_motors[index] = std::move(mixer);
        g_motorLoaded[index] = true;
        return true;
    }

    inline bool Choose(int index) {
        if (!LoadMotor(index)) return false;
        if (!enginesound::StartPlayer()) return false;

        g_selected = index;
        enginesound::g_active.store(g_motors[index].get());
        g_open = false;
        return true;
    }

    // Se vuelve a aplicar despues de que main.cpp seleccione el sonido base
    // del Infernus al entrar nuevamente al vehiculo.
    inline void ApplySelected() {
        if (g_selected >= 0 && g_selected < kMotorCount &&
            g_motorLoaded[g_selected] && g_motors[g_selected]) {
            enginesound::g_active.store(g_motors[g_selected].get());
        }
    }

    inline bool CanShow() {
        CPlayerPed* player = FindPlayerPed(-1);
        if (!player || !player->bInVehicle || !player->m_pVehicle) return false;
        CVehicle* vehicle = player->m_pVehicle;
        return vehicle->m_nModelIndex == 411 &&
               std::fabs(vehicle->GetSpeedKmh()) < 3.0f;
    }

    inline void DrawBox(float x0, float y0, float x1, float y1, const CRGBA& color) {
        CSprite2d::DrawRect(CRect(x0, y1, x1, y0), color);
    }

    inline void DrawDigit(int digit, float cx, float cy, float size, const CRGBA& color) {
        static const unsigned char segments[4] = {0x06, 0x5B, 0x4F, 0x66};
        if (digit < 1 || digit > 4) return;
        const unsigned char mask = segments[digit - 1];
        const float w = size * 0.22f;
        const float h = size * 0.34f;
        const float t = size * 0.075f;
        if (mask & 0x01) DrawBox(cx - w, cy - h, cx + w, cy - h + t, color);
        if (mask & 0x02) DrawBox(cx + w - t, cy - h, cx + w, cy, color);
        if (mask & 0x04) DrawBox(cx + w - t, cy, cx + w, cy + h, color);
        if (mask & 0x08) DrawBox(cx - w, cy + h - t, cx + w, cy + h, color);
        if (mask & 0x10) DrawBox(cx - w, cy, cx - w + t, cy + h, color);
        if (mask & 0x20) DrawBox(cx - w, cy - h, cx - w + t, cy, color);
        if (mask & 0x40) DrawBox(cx - w, cy - t * 0.5f, cx + w, cy + t * 0.5f, color);
    }

    inline void Draw() {
        if (!CanShow()) {
            g_open = false;
            return;
        }

        const float sw = static_cast<float>(RsGlobal.maximumWidth);
        const float sh = static_cast<float>(RsGlobal.maximumHeight);
        if (sw <= 0.0f || sh <= 0.0f) return;

        const float button = std::max(34.0f, sh * 0.075f);
        const float bx = sw * 0.78f;
        const float by = sh * 0.88f;
        DrawBox(bx - button * 0.5f, by - button * 0.5f,
                bx + button * 0.5f, by + button * 0.5f,
                g_open ? CRGBA(30, 125, 185, 245) : CRGBA(12, 24, 36, 225));

        // Icono simple de motor, sin usar CFont en el HUD.
        const float t = button * 0.09f;
        DrawBox(bx - button * 0.25f, by - button * 0.17f,
                bx + button * 0.25f, by + button * 0.17f, CRGBA(235, 245, 255, 255));
        DrawBox(bx - button * 0.36f, by - button * 0.07f,
                bx - button * 0.25f, by + button * 0.07f, CRGBA(235, 245, 255, 255));
        DrawBox(bx + button * 0.25f, by - button * 0.07f,
                bx + button * 0.36f, by + button * 0.07f, CRGBA(235, 245, 255, 255));
        DrawBox(bx - button * 0.12f, by - button * 0.30f,
                bx - button * 0.02f, by - button * 0.17f, CRGBA(235, 245, 255, 255));
        DrawBox(bx + button * 0.08f, by - button * 0.30f,
                bx + button * 0.18f, by - button * 0.17f, CRGBA(235, 245, 255, 255));
        (void)t;

        if (!g_open) return;

        const float item = std::max(42.0f, sh * 0.105f);
        const float gap = item * 0.12f;
        const float total = item * kMotorCount + gap * (kMotorCount - 1);
        const float startX = (sw - total) * 0.5f;
        const float cy = sh * 0.73f;
        for (int i = 0; i < kMotorCount; ++i) {
            const float cx = startX + item * 0.5f + i * (item + gap);
            const bool selected = (g_selected == i);
            const CRGBA bg = selected ? CRGBA(35, 145, 85, 245)
                : (g_motorLoaded[i] ? CRGBA(18, 35, 52, 240)
                                    : CRGBA(45, 45, 50, 225));
            DrawBox(cx - item * 0.5f, cy - item * 0.5f,
                    cx + item * 0.5f, cy + item * 0.5f, bg);
            DrawDigit(i + 1, cx, cy, item * 0.62f, CRGBA(245, 250, 255, 255));
            DrawBox(cx - item * 0.28f, cy + item * 0.34f,
                    cx + item * 0.28f, cy + item * 0.39f,
                    g_motorLoaded[i] ? CRGBA(70, 220, 130, 255)
                                     : CRGBA(220, 165, 55, 255));
        }
    }

    inline void Touch(int actionType, int, int x, int y) {
        if (actionType != kTouchDown || !CanShow()) return;
        const float sw = static_cast<float>(RsGlobal.maximumWidth);
        const float sh = static_cast<float>(RsGlobal.maximumHeight);
        if (sw <= 0.0f || sh <= 0.0f) return;

        const float button = std::max(34.0f, sh * 0.075f);
        const float bx = sw * 0.78f;
        const float by = sh * 0.88f;
        const float half = button * 0.5f;
        const float fx = static_cast<float>(x);
        const float fy = static_cast<float>(y);

        if (fx >= bx - half && fx <= bx + half &&
            fy >= by - half && fy <= by + half) {
            g_open = !g_open;
            return;
        }
        if (!g_open) return;

        const float item = std::max(42.0f, sh * 0.105f);
        const float gap = item * 0.12f;
        const float total = item * kMotorCount + gap * (kMotorCount - 1);
        const float startX = (sw - total) * 0.5f;
        const float cy = sh * 0.73f;
        for (int i = 0; i < kMotorCount; ++i) {
            const float cx = startX + item * 0.5f + i * (item + gap);
            if (fx >= cx - item * 0.5f && fx <= cx + item * 0.5f &&
                fy >= cy - item * 0.5f && fy <= cy + item * 0.5f) {
                if (!Choose(i)) {
                    // Se mantiene abierto para que el usuario pueda probar otro motor.
                    g_open = true;
                }
                return;
            }
        }
    }

    inline void Install(const char* configDir) {
        if (g_installed) return;
        if (configDir && *configDir)
            std::snprintf(g_configDir, sizeof(g_configDir), "%s", configDir);

        Events::drawHudEvent += []() { Draw(); };
        Events::touchScreenEvent += [](int actionType, int trackNum, int x, int y) {
            Touch(actionType, trackNum, x, y);
        };
        g_installed = true;
    }
}
