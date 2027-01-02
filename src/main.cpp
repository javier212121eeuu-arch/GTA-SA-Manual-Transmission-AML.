#include <mod/amlmod.h>
#include <android/log.h>
#include <aml-psdk/game_sa/Events.h>
#include <aml-psdk/game_sa/audio/AEAudioEntity.h>
#include <aml-psdk/game_sa/entity/PlayerPed.h>
#include <aml-psdk/game_sa/entity/Automobile.h>
#include <aml-psdk/game_sa/entity/Vehicle.h>
#include <aml-psdk/game_sa/other/HandlingData.h>
#include <aml-psdk/game_sa/engine/Font.h>
#include <aml-psdk/game_sa/engine/RsGlobal.h>
#include <aml-psdk/gta_base/Rect.h>
#include <aml-psdk/gta_base/RGBA.h>

#include "Transmission.h"
#include "ShiftSound.h"
#include "EngineSound.h"
#include "Rpm.h"
#include "Effects.h"
#include "GarageButton.h"
#include "EngineStartStop.h"
#include "ShiftFx.h"

#include <algorithm>
#include <chrono>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <sys/types.h>

#define MT_VERSION "0.2.0"
MYMOD(net.jhonny.manualtransmission, Manual Transmission, 0.2.0, Jhonny)

namespace {
    bool g_engineReady = false;
    constexpr int kTouchUp = 1;
    constexpr int kTouchDown = 2;
    constexpr int kTouchMove = 3;

    enum TouchControl { CONTROL_NONE = 0, CONTROL_UP = 1, CONTROL_GEAR = 2, CONTROL_DOWN = 3 };

    mt::Transmission g_transmission;
    CVehicle* g_lastVehicle = nullptr;
    using TransmissionAccelerationFn = float (*)(cTransmission*, const float&,
        unsigned char&, float&, const float&, float*, float*, unsigned char, unsigned char);
    TransmissionAccelerationFn g_originalCalculateDriveAcceleration = nullptr;
    using VehicleEngineFn = void (*)(CAEVehicleAudioEntity*, cVehicleParams&);
    using CancelVehicleEngineSoundFn = void (*)(CAEVehicleAudioEntity*, i16);
    VehicleEngineFn g_originalProcessPlayerVehicleEngine = nullptr;
    CancelVehicleEngineSoundFn g_cancelVehicleEngineSound = nullptr;
    std::chrono::steady_clock::time_point g_shiftCutUntil;
    std::chrono::steady_clock::time_point g_boostUntil;
    float g_boost = 1.0f;
    float g_rpm = 0.0f;

    // Posicion y tamano normalizados para adaptarse a distintas resoluciones.
    float g_centerX = 0.88f;
    float g_topY = 0.53f;
    float g_buttonSize = 0.075f;
    bool g_layoutLoaded = false;
    bool g_editMode = false;

    char g_configDirectory[512] = {};
    char g_configFile[640] = {};

    int g_pressedFinger = -1;
    int g_pressedControl = CONTROL_NONE;
    bool g_dragMoved = false;
    float g_pressX = 0.0f;
    float g_pressY = 0.0f;
    float g_startCenterX = 0.0f;
    float g_startTopY = 0.0f;
    std::chrono::steady_clock::time_point g_pressStarted;

    bool EnsureDirectory(const char* path) {
        if (!path || !*path) return false;
        char current[512] = {};
        const size_t length = std::strlen(path);
        if (length >= sizeof(current)) return false;
        std::snprintf(current, sizeof(current), "%s", path);

        for (size_t i = 1; i <= length; ++i) {
            if (current[i] != '/' && current[i] != '\0') continue;
            const char saved = current[i];
            current[i] = '\0';
            if (current[0]) {
                struct stat st {};
                if (stat(current, &st) != 0) {
                    if (mkdir(current, 0775) != 0) {
                        current[i] = saved;
                        return false;
                    }
                } else if (!S_ISDIR(st.st_mode)) {
                    current[i] = saved;
                    return false;
                }
            }
            current[i] = saved;
        }
        return true;
    }

    void PrepareConfigPath() {
        if (g_configFile[0]) return;
        const char* config = (aml != nullptr) ? aml->GetConfigPath() : nullptr;
        if (!config || !*config) return;

        std::snprintf(g_configDirectory, sizeof(g_configDirectory), "%s", config);
        size_t length = std::strlen(g_configDirectory);
        while (length > 1 && g_configDirectory[length - 1] == '/') {
            g_configDirectory[--length] = '\0';
        }
        char directory[512];
        std::snprintf(directory, sizeof(directory), "%s/ManualTransmission", g_configDirectory);
        std::snprintf(g_configDirectory, sizeof(g_configDirectory), "%s", directory);
        if (!EnsureDirectory(g_configDirectory)) return;
        std::snprintf(g_configFile, sizeof(g_configFile), "%s/config.ini", g_configDirectory);
    }

    void WriteDiagnostic(const char* message) {
        PrepareConfigPath();
        if (g_configDirectory[0]) {
            char logPath[700] = {};
            std::snprintf(logPath, sizeof(logPath), "%s/ManualTransmission.log",
                g_configDirectory);
            FILE* file = std::fopen(logPath, "a");
            if (file) {
                std::fprintf(file, "[ManualTransmission] %s\n", message);
                std::fflush(file);
                std::fclose(file);
            }
        }
        __android_log_print(ANDROID_LOG_INFO, "ManualTransmission", "%s", message);
    }

    void LoadLayout(float screenWidth, float screenHeight) {
        if (g_layoutLoaded) return;
        g_layoutLoaded = true;
        PrepareConfigPath();
        if (!g_configFile[0]) return;

        FILE* file = std::fopen(g_configFile, "r");
        if (!file) return;

        float centerX = g_centerX;
        float topY = g_topY;
        float buttonSize = g_buttonSize;
        if (std::fscanf(file, "%f %f %f", &centerX, &topY, &buttonSize) == 3 &&
            std::isfinite(centerX) && std::isfinite(topY) && std::isfinite(buttonSize)) {
            g_centerX = std::max(0.12f, std::min(0.96f, centerX));
            g_topY = std::max(0.05f, std::min(0.78f, topY));
            g_buttonSize = std::max(0.055f, std::min(0.12f, buttonSize));
        }
        std::fclose(file);
        (void)screenWidth;
        (void)screenHeight;
    }

    void SaveLayout() {
        PrepareConfigPath();
        if (!g_configFile[0]) return;
        FILE* file = std::fopen(g_configFile, "w");
        if (!file) return;
        std::fprintf(file, "%.5f %.5f %.5f\n", g_centerX, g_topY, g_buttonSize);
        std::fclose(file);
    }

    struct HudGeometry {
        float x;
        float plusY;
        float gearY;
        float minusY;
        float button;
        float gear;
    };

    HudGeometry GetGeometry(float screenWidth, float screenHeight) {
        const float unit = screenHeight * g_buttonSize;
        const float gap = unit * 0.16f;
        const float gearSize = unit * 0.76f;
        HudGeometry g {};
        g.x = screenWidth * g_centerX;
        g.plusY = screenHeight * g_topY + unit * 0.5f;
        g.gearY = g.plusY + unit * 0.5f + gap + gearSize * 0.5f;
        g.minusY = g.gearY + gearSize * 0.5f + gap + unit * 0.5f;
        g.button = unit;
        g.gear = gearSize;
        return g;
    }

    bool Hit(float x, float y, float centerX, float centerY, float size) {
        const float half = size * 0.5f;
        return x >= centerX - half && x <= centerX + half &&
               y >= centerY - half && y <= centerY + half;
    }

    void DrawPanel(float x, float y, float size, const CRGBA& color) {
        const float half = size * 0.5f;
        CSprite2d::DrawRect(CRect(x - half, y + half, x + half, y - half), color);
    }

    CPlayerPed* GetPlayerDrivingCar();

    void DrawBox(float x0, float y0, float x1, float y1, const CRGBA& color) {
        CSprite2d::DrawRect(CRect(x0, y1, x1, y0), color);
    }

    // Marcha estilo tablero de 7 segmentos (bits: a b c d e f g).
    void DrawGear(float cx, float cy, float size, mt::Gear gear, const CRGBA& color) {
        static const unsigned char digits[] = {0x06, 0x5B, 0x4F, 0x66, 0x6D};
        unsigned char m = 0x54;                        // n
        if (gear == mt::Gear::Reverse) m = 0x50;       // r
        else if (gear != mt::Gear::Neutral) m = digits[static_cast<int>(gear) - 1];
        const float w = size * 0.22f, h = size * 0.34f, t = size * 0.08f;
        if (m & 0x01) DrawBox(cx - w, cy - h, cx + w, cy - h + t, color);
        if (m & 0x02) DrawBox(cx + w - t, cy - h, cx + w, cy, color);
        if (m & 0x04) DrawBox(cx + w - t, cy, cx + w, cy + h, color);
        if (m & 0x08) DrawBox(cx - w, cy + h - t, cx + w, cy + h, color);
        if (m & 0x10) DrawBox(cx - w, cy, cx - w + t, cy + h, color);
        if (m & 0x20) DrawBox(cx - w, cy - h, cx - w + t, cy, color);
        if (m & 0x40) DrawBox(cx - w, cy - t * 0.5f, cx + w, cy + t * 0.5f, color);
    }

    void DrawRpmBar(const HudGeometry& g) {
        const float top = g.plusY - g.button * 0.5f;
        const float step = (g.minusY + g.button * 0.5f - top) / 12.0f;
        const float right = g.x - g.button * 0.65f;
        const float left = right - g.button * 0.35f;
        for (int i = 0; i < 12; ++i) {
            const float level = (i + 1) / 12.0f;
            CRGBA color(40, 45, 55, 180);
            if (g_rpm >= level - 0.04f) {
                color = level > 0.84f ? CRGBA(255, 60, 50, 255)
                    : (level > 0.6f ? CRGBA(255, 200, 50, 255) : CRGBA(70, 220, 120, 255));
            }
            const float y = top + (11 - i) * step;
            DrawBox(left, y + step * 0.15f, right, y + step, color);
        }
    }

    // Prueba visual por etapas: dibuja solo los tres paneles, sin llamar a CFont.
    void DrawTransmissionHudPanels() {
        CPlayerPed* player = GetPlayerDrivingCar();
        if (!player) return;

        const float screenWidth = static_cast<float>(RsGlobal.maximumWidth);
        const float screenHeight = static_cast<float>(RsGlobal.maximumHeight);
        if (screenWidth <= 0.0f || screenHeight <= 0.0f) return;

        LoadLayout(screenWidth, screenHeight);
        const HudGeometry g = GetGeometry(screenWidth, screenHeight);
        DrawPanel(g.x, g.plusY, g.button, CRGBA(12, 17, 24, 220));
        const bool shiftLight = g_rpm >= 0.92f &&
            static_cast<int>(g_transmission.CurrentGear()) > 0;
        DrawPanel(g.x, g.gearY, g.gear,
            shiftLight ? CRGBA(170, 20, 20, 245) : CRGBA(5, 9, 14, 235));
        DrawPanel(g.x, g.minusY, g.button, CRGBA(12, 17, 24, 220));

        const CRGBA white(245, 250, 255, 255);
        DrawGear(g.x, g.gearY, g.gear, g_transmission.CurrentGear(), white);
        const float a = g.button * 0.22f, b = g.button * 0.05f;
        DrawBox(g.x - a, g.plusY - b, g.x + a, g.plusY + b, white);
        DrawBox(g.x - b, g.plusY - a, g.x + b, g.plusY + a, white);
        DrawBox(g.x - a, g.minusY - b, g.x + a, g.minusY + b, white);
        DrawRpmBar(g);
    }

    void DrawLabel(float x, float y, const char* label, float scale, const CRGBA& color) {
        CFont::SetOrientation(ALIGN_CENTER);
        CFont::SetColor(color);
        CFont::SetBackground(false, false);
        CFont::SetProportional(true);
        CFont::SetScale(0.72f * scale, 0.72f * scale);
        CFont::SetWrapx(static_cast<float>(RsGlobal.maximumWidth));
        CFont::PrintString(x, y, label);
    }

    CPlayerPed* GetPlayerDrivingCar() {
        CPlayerPed* player = FindPlayerPed(-1);
        if (!player || !player->bInVehicle || !player->m_pVehicle) return nullptr;
        if (!player->m_pVehicle->IsAutomobile()) return nullptr;
        return player;
    }

    void DrawTransmissionHud() {
        CPlayerPed* player = GetPlayerDrivingCar();
        if (!player) return;

        const float screenWidth = static_cast<float>(RsGlobal.maximumWidth);
        const float screenHeight = static_cast<float>(RsGlobal.maximumHeight);
        if (screenWidth <= 0.0f || screenHeight <= 0.0f) return;

        LoadLayout(screenWidth, screenHeight);
        const HudGeometry g = GetGeometry(screenWidth, screenHeight);
        const float fontScale = screenHeight / 448.0f;

        const CRGBA panel(12, 17, 24, 220);
        const CRGBA accent(40, 190, 255, 245);
        const CRGBA gearColor = g_transmission.CurrentGear() == mt::Gear::Reverse
            ? CRGBA(255, 85, 70, 255)
            : (g_transmission.CurrentGear() == mt::Gear::Neutral
                ? CRGBA(245, 205, 75, 255) : CRGBA(245, 250, 255, 255));

        DrawPanel(g.x, g.plusY, g.button, panel);
        DrawPanel(g.x, g.gearY, g.gear, CRGBA(5, 9, 14, 235));
        DrawPanel(g.x, g.minusY, g.button, panel);

        DrawLabel(g.x, g.plusY - 0.34f * g.button, "+", fontScale, accent);
        DrawLabel(g.x, g.gearY - 0.27f * g.gear,
                  mt::Transmission::GearLabel(g_transmission.CurrentGear()),
                  fontScale * 1.12f, gearColor);
        DrawLabel(g.x, g.minusY - 0.34f * g.button, "-", fontScale, accent);

        if (g_editMode) {
            DrawLabel(g.x, g.minusY + g.button * 0.62f, "EDIT", fontScale * 0.62f,
                      CRGBA(255, 190, 55, 255));
        }
    }

    void StartShiftCut() {
        CPlayerPed* player = GetPlayerDrivingCar();
        if (player && player->m_pVehicle &&
            player->m_pVehicle->m_nModelIndex == 411) {
            shiftsound::Play();
        }
        g_shiftCutUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(110);
        __android_log_print(ANDROID_LOG_DEBUG, "ManualTransmission", "Cambio solicitado: %s",
            mt::Transmission::GearLabel(g_transmission.CurrentGear()));
    }

    void ShiftUp() {
        const mt::Gear before = g_transmission.CurrentGear();
        if (g_transmission.ShiftUp() != mt::ShiftResult::Changed) return;
        g_boost = 1.0f;
        if (before == mt::Gear::Neutral) g_boost = mt::LaunchMultiplier(g_rpm);
        else if (static_cast<int>(before) > 0) g_boost = mt::ShiftMultiplier(g_rpm);
        g_boostUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(1200);
        StartShiftCut();
    }

    void ShiftDown() {
        CPlayerPed* player = GetPlayerDrivingCar();
        if (!player) return;
        const float speedKmh = player->m_pVehicle->GetSpeedKmh();
        const mt::ShiftResult result = g_transmission.ShiftDown(speedKmh);
        if (result == mt::ShiftResult::Changed) {
            g_boost = 1.0f;
            StartShiftCut();
        }
        else if (result == mt::ShiftResult::ReverseBlocked) {
            __android_log_print(ANDROID_LOG_INFO, "ManualTransmission",
                "Reversa bloqueada: velocidad %.1f km/h", speedKmh);
        }
    }

    float HookCalculateDriveAcceleration(cTransmission* transmission, const float& gasPedal,
        unsigned char& currentGear, float& gearChangeCount, const float& velocity,
        float* engineRevs, float* engineForce, unsigned char wheelsOnGround,
        unsigned char handlingCheat) {
        if (!g_originalCalculateDriveAcceleration) return 0.0f;

        CPlayerPed* player = GetPlayerDrivingCar();
        CVehicle* vehicle = player ? player->m_pVehicle : nullptr;
        if (!vehicle || !vehicle->m_pHandlingData ||
            transmission != &vehicle->m_pHandlingData->m_transmissionData ||
            &gasPedal != &vehicle->m_fGasPedal) {
            return g_originalCalculateDriveAcceleration(transmission, gasPedal, currentGear,
                gearChangeCount, velocity, engineRevs, engineForce, wheelsOnGround, handlingCheat);
        }

        const mt::Gear selected = g_transmission.CurrentGear();
        unsigned char forcedGear = 1;
        if (selected == mt::Gear::Reverse) {
            forcedGear = 0;
        } else if (selected != mt::Gear::Neutral) {
            forcedGear = static_cast<unsigned char>(selected);
        }

        if (selected != mt::Gear::Reverse && forcedGear > transmission->m_nNumberOfGears) {
            forcedGear = transmission->m_nNumberOfGears;
        }
        if (forcedGear > transmission->m_nNumberOfGears) forcedGear = 1;

        currentGear = forcedGear;
        tTransmissionGear& ratio = transmission->m_aGears[forcedGear];
        const float savedChangeUp = ratio.m_fChangeUpVelocity;
        const float savedChangeDown = ratio.m_fChangeDownVelocity;

        // Bloquea temporalmente el cambio automatico solo durante el calculo
        // del vehiculo del jugador; los demas vehiculos conservan su transmision.
        ratio.m_fChangeUpVelocity = FLT_MAX;
        ratio.m_fChangeDownVelocity = -FLT_MAX;

        const bool neutral = selected == mt::Gear::Neutral;
        const float manualThrottle = selected == mt::Gear::Reverse
            ? -std::fabs(gasPedal) : gasPedal;
        const float acceleration = g_originalCalculateDriveAcceleration(
            transmission, manualThrottle, currentGear, gearChangeCount, velocity,
            engineRevs, engineForce, neutral ? 0 : wheelsOnGround, handlingCheat);

        ratio.m_fChangeUpVelocity = savedChangeUp;
        ratio.m_fChangeDownVelocity = savedChangeDown;

        if (neutral) {
            g_rpm += (std::min(1.0f, std::fabs(gasPedal)) - g_rpm) * 0.08f;
            return 0.0f;
        }
        g_rpm = mt::RpmFraction(velocity, savedChangeUp);
        const auto now = std::chrono::steady_clock::now();
        if (now < g_shiftCutUntil) return 0.0f;
        // Corte: la marcha no empuja mas hasta que el jugador suba.
        if (selected != mt::Gear::Reverse && forcedGear < transmission->m_nNumberOfGears &&
            velocity >= savedChangeUp) return 0.0f;
        return now < g_boostUntil ? acceleration * g_boost : acceleration;
    }

    bool InstallTransmissionHook() {
        const char* symbol =
            "_ZN13cTransmission26CalculateDriveAccelerationERKfRhRfS1_PfS4_hh";
        void* address = GetMainLibrarySymbol(symbol);
        void* trampoline = nullptr;
        if (!address || !aml->Hook(address,
            reinterpret_cast<void*>(HookCalculateDriveAcceleration), &trampoline)) {
            WriteDiagnostic("ERROR: no se pudo instalar CalculateDriveAcceleration");
            return false;
        }
        g_originalCalculateDriveAcceleration =
            reinterpret_cast<TransmissionAccelerationFn>(trampoline);
        const bool installed = g_originalCalculateDriveAcceleration != nullptr;
        WriteDiagnostic(installed
            ? "Hook CalculateDriveAcceleration instalado"
            : "ERROR: hook sin trampoline");
        return installed;
    }


    void HookProcessPlayerVehicleEngine(CAEVehicleAudioEntity* self, cVehicleParams& vp) {
        CPlayerPed* player = FindPlayerPed(-1);
        if (g_engineReady && vp.pVehicle && player &&
            player->m_pVehicle == vp.pVehicle &&
            vp.pVehicle->m_nModelIndex == 411) {
            if (g_cancelVehicleEngineSound) {
                for (i16 i = 0; i < 12; ++i)
                    g_cancelVehicleEngineSound(self, i);
            }
            return;
        }
        if (g_originalProcessPlayerVehicleEngine)
            g_originalProcessPlayerVehicleEngine(self, vp);
    }

    bool InstallPlayerVehicleEngineHook() {
        constexpr const char* processSymbol =
            "_ZN21CAEVehicleAudioEntity26ProcessPlayerVehicleEngineER14cVehicleParams";
        constexpr const char* cancelSymbol =
            "_ZN21CAEVehicleAudioEntity24CancelVehicleEngineSoundEs";
        void* processAddress = GetMainLibrarySymbol(processSymbol);
        void* cancelAddress = GetMainLibrarySymbol(cancelSymbol);
        if (!processAddress || !cancelAddress) {
            WriteDiagnostic(!processAddress && !cancelAddress
                ? "ERROR: faltan simbolos ProcessPlayerVehicleEngine y CancelVehicleEngineSound; hook no instalado"
                : (!processAddress
                    ? "ERROR: falta simbolo ProcessPlayerVehicleEngine; hook no instalado"
                    : "ERROR: falta simbolo CancelVehicleEngineSound; hook no instalado"));
            return false;
        }

        g_cancelVehicleEngineSound =
            reinterpret_cast<CancelVehicleEngineSoundFn>(cancelAddress);
        void* trampoline = nullptr;
        if (!aml->Hook(processAddress,
            reinterpret_cast<void*>(HookProcessPlayerVehicleEngine), &trampoline) ||
            !trampoline) {
            g_cancelVehicleEngineSound = nullptr;
            WriteDiagnostic("ERROR: no se pudo instalar ProcessPlayerVehicleEngine; hook no instalado");
            return false;
        }
        g_originalProcessPlayerVehicleEngine =
            reinterpret_cast<VehicleEngineFn>(trampoline);
        WriteDiagnostic("Hook ProcessPlayerVehicleEngine instalado; motor original silenciado solo para Infernus 411 con motor propio activo");
        return true;
    }

    using VehicleSkiddingFn = void (*)(CAEVehicleAudioEntity*, cVehicleParams&);
    VehicleSkiddingFn g_originalProcessVehicleSkidding = nullptr;

    void HookProcessVehicleSkidding(CAEVehicleAudioEntity* self, cVehicleParams& vp) {
        CPlayerPed* player = FindPlayerPed(-1);
        if (vp.pVehicle && player &&
            player->m_pVehicle == vp.pVehicle &&
            vp.pVehicle->m_nModelIndex == 411 &&
            effects::g_skidNow) {
            self->m_skidSound.StopSound();
            return;
        }
        if (g_originalProcessVehicleSkidding)
            g_originalProcessVehicleSkidding(self, vp);
    }

    bool InstallVehicleSkiddingHook() {
        constexpr const char* symbol =
            "_ZN21CAEVehicleAudioEntity22ProcessVehicleSkiddingER14cVehicleParams";
        void* address = GetMainLibrarySymbol(symbol);
        void* trampoline = nullptr;
        if (!address || !aml->Hook(address,
            reinterpret_cast<void*>(HookProcessVehicleSkidding), &trampoline) ||
            !trampoline) {
            WriteDiagnostic("ERROR: no se pudo instalar ProcessVehicleSkidding");
            return false;
        }
        g_originalProcessVehicleSkidding =
            reinterpret_cast<VehicleSkiddingFn>(trampoline);
        WriteDiagnostic("Hook ProcessVehicleSkidding instalado");
        return true;
    }

    void HandleTouch(int actionType, int trackNum, int x, int y) {
        CPlayerPed* player = GetPlayerDrivingCar();
        if (!player) {
            g_pressedFinger = -1;
            g_pressedControl = CONTROL_NONE;
            return;
        }

        const float screenWidth = static_cast<float>(RsGlobal.maximumWidth);
        const float screenHeight = static_cast<float>(RsGlobal.maximumHeight);
        if (screenWidth <= 0.0f || screenHeight <= 0.0f) return;

        LoadLayout(screenWidth, screenHeight);
        const HudGeometry g = GetGeometry(screenWidth, screenHeight);
        const float tx = static_cast<float>(x);
        const float ty = static_cast<float>(y);

        if (actionType == kTouchDown) {
            if (g_pressedFinger != -1) return;

            int control = CONTROL_NONE;
            if (Hit(tx, ty, g.x, g.plusY, g.button)) control = CONTROL_UP;
            else if (Hit(tx, ty, g.x, g.gearY, g.gear)) control = CONTROL_GEAR;
            else if (Hit(tx, ty, g.x, g.minusY, g.button)) control = CONTROL_DOWN;
            if (control == CONTROL_NONE) return;

            g_pressedFinger = trackNum;
            g_pressedControl = control;
            WriteDiagnostic("Control tactil del HUD detectado");
            g_pressX = tx;
            g_pressY = ty;
            g_startCenterX = g_centerX;
            g_startTopY = g_topY;
            g_pressStarted = std::chrono::steady_clock::now();
            g_dragMoved = false;

            if (!g_editMode && control == CONTROL_UP) ShiftUp();
            if (!g_editMode && control == CONTROL_DOWN) ShiftDown();
            return;
        }

        if (g_pressedFinger != trackNum || g_pressedControl == CONTROL_NONE) return;

        if (actionType == kTouchMove) {
            const float dx = tx - g_pressX;
            const float dy = ty - g_pressY;
            if (dx * dx + dy * dy > 100.0f) g_dragMoved = true;

            if (g_editMode && g_dragMoved) {
                g_centerX = std::max(0.12f, std::min(0.96f,
                    g_startCenterX + dx / screenWidth));
                g_topY = std::max(0.05f, std::min(0.78f,
                    g_startTopY + dy / screenHeight));
            }
            return;
        }

        if (actionType == kTouchUp) {
            const auto held = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - g_pressStarted).count();

            if (g_editMode) {
                if (g_dragMoved) {
                    SaveLayout();
                } else if (g_pressedControl == CONTROL_UP) {
                    g_buttonSize = std::min(0.12f, g_buttonSize + 0.005f);
                    SaveLayout();
                } else if (g_pressedControl == CONTROL_DOWN) {
                    g_buttonSize = std::max(0.055f, g_buttonSize - 0.005f);
                    SaveLayout();
                } else if (g_pressedControl == CONTROL_GEAR) {
                    g_editMode = false;
                    SaveLayout();
                }
            } else if (g_pressedControl == CONTROL_GEAR && held >= 500) {
                g_editMode = true;
            }

            g_pressedFinger = -1;
            g_pressedControl = CONTROL_NONE;
            g_dragMoved = false;
        }
    }
}

ON_MOD_LOAD() {
    // Prueba escalonada: recuperar paneles, manteniendo CFont fuera del dibujo.
    WriteDiagnostic("Inicio de ON_MOD_LOAD; prueba de paneles sin CFont");

    Events::drawHudEvent += []() {
        DrawTransmissionHudPanels();
    };
    WriteDiagnostic("Evento HUD registrado; dibujo de paneles sin texto");

    Events::touchScreenEvent += [](int actionType, int trackNum, int x, int y) {
        HandleTouch(actionType, trackNum, x, y);
    };

    WriteDiagnostic("Evento tactil registrado");
    InstallTransmissionHook();
    InstallPlayerVehicleEngineHook();
    InstallVehicleSkiddingHook();

    PrepareConfigPath();
    garage::Install();
    startstop::Install();
    shiftfx::Install();
    if (g_configDirectory[0]) {
        char wav[700] = {};
        std::snprintf(wav, sizeof(wav), "%s/cambio.wav", g_configDirectory);
        if (shiftsound::Init(wav)) {
            int16_t* samples = reinterpret_cast<int16_t*>(shiftsound::g_pcm.data());
            const size_t sampleCount = shiftsound::g_pcm.size() / sizeof(int16_t);
            for (size_t i = 0; i < sampleCount; ++i) samples[i] /= 2;
            WriteDiagnostic("Sonido de cambio cargado");
        } else {
            WriteDiagnostic("Sin sonido: revisar cambio.wav (WAV PCM 16-bit mono 44100 Hz)");
        }
    } else {
        WriteDiagnostic("Sin sonido: no se pudo preparar la carpeta de configuracion");
    }

    if (g_configDirectory[0]) {
        enginesound::CreateFolders(g_configDirectory);
        WriteDiagnostic("Carpetas de sonidos por carro preparadas");
    }

    WriteDiagnostic(effects::InstallNitroHook()
        ? "Hook de nitro instalado" : "ERROR: sin hook de nitro");
    if (g_configDirectory[0]) {
        char msg[64];
        std::snprintf(msg, sizeof(msg), "Efectos cargados: %d de 3",
            effects::Init(g_configDirectory));
        WriteDiagnostic(msg);
    }

    Events::gameProcessEvent += []() {
        CPlayerPed* player = GetPlayerDrivingCar();
        CVehicle* vehicle = player ? player->m_pVehicle : nullptr;
        if (vehicle != g_lastVehicle) {
            WriteDiagnostic(vehicle
                ? "Cambio de vehiculo: jugador dentro de un automovil"
                : "Cambio de vehiculo: jugador fuera de un automovil");
            g_lastVehicle = vehicle;
            g_transmission.Reset();
            g_rpm = 0.0f;
            g_boost = 1.0f;
            const unsigned char availableGears =
                (vehicle && vehicle->m_pHandlingData)
                    ? vehicle->m_pHandlingData->m_transmissionData.m_nNumberOfGears : 5;
            g_transmission.SetMaxForwardGears(availableGears);
            g_pressedFinger = -1;
            g_pressedControl = CONTROL_NONE;
            g_engineReady = vehicle && vehicle->m_nModelIndex == 411 &&
                g_configDirectory[0] &&
                enginesound::Select(vehicle->m_nModelIndex, g_configDirectory);
            garage::ApplySelected();
            if (vehicle) {
                WriteDiagnostic(g_engineReady ? "Motor propio cargado para este carro"
                                              : "Este carro no tiene archivos .gin validos");
            }
        }
        if (g_engineReady && vehicle) {
            const float pedal = vehicle->m_fGasPedal;
            const float throttle = g_transmission.CurrentGear() == mt::Gear::Reverse
                ? std::fabs(pedal) : std::max(0.0f, pedal);
            enginesound::Update(g_rpm, std::min(1.0f, throttle));
        }
        CVehicle* effectVehicle = vehicle && vehicle->m_nModelIndex == 411
            ? vehicle : nullptr;
        const float gas = effectVehicle ? std::fabs(effectVehicle->m_fGasPedal) : 0.0f;
        const bool handbrake = effectVehicle ? effectVehicle->bIsHandbrakeOn : false;
        int surfaceType = -1;
        if (effectVehicle) {
            surfaceType = static_cast<CAutomobile*>(effectVehicle)
                ->m_wheelColPoint[1].m_nSurfaceTypeB;
        }
        effects::Update(effectVehicle, true, g_rpm, std::min(1.0f, gas),
            static_cast<int>(g_transmission.CurrentGear()),
            effectVehicle ? effectVehicle->GetSpeedKmh() : 0.0f,
            handbrake, surfaceType);
        // Efectos de cambio sincronizados con la marcha actual.
        shiftfx::Update(effectVehicle != nullptr, static_cast<int>(g_transmission.CurrentGear()));
        static bool skidWasActive = false;
        if (effects::g_skidNow && !skidWasActive)
            WriteDiagnostic("Derrape disparado");
        skidWasActive = effects::g_skidNow;
    };
}
