#pragma once
// Pestana "Sonidos del mod" con SAUtils. Guarda en ManualTransmission/sonidos.ini
#include <mod/amlmod.h>
#include <isautils.h>
#include <cstdint>
#include <cstdio>
#include "ShiftSound.h"

namespace soundmenu {
inline char g_ini[700] = {};

inline void Save() {
    FILE* f = g_ini[0] ? std::fopen(g_ini, "w") : nullptr;
    if (!f) return;
    for (int v : shiftsound::g_volume) std::fprintf(f, "%d\n", v);
    std::fclose(f);
}

inline void Load() {
    FILE* f = std::fopen(g_ini, "r");
    if (!f) return;
    for (int i = 0; i < shiftsound::kGroups; ++i) {
        int v = 100;
        if (std::fscanf(f, "%d", &v) != 1) break;
        shiftsound::SetVolume(i, v);
    }
    std::fclose(f);
}

inline void Changed(int, int value, void* data) {
    shiftsound::SetVolume(static_cast<int>(reinterpret_cast<intptr_t>(data)), value);
    Save();
}

inline void Install() {
    const char* config = aml->GetConfigPath();
    if (!config) return;
    std::snprintf(g_ini, sizeof(g_ini), "%s/ManualTransmission/sonidos.ini", config);
    Load();
    ISAUtils* sa = static_cast<ISAUtils*>(GetInterface("SAUtils"));
    if (!sa) return;  // sin SAUtils el mod funciona igual, sin menu
    static const char* names[shiftsound::kGroups] = {
        "Motor", "Cambios", "Turbo", "Nitro", "Derrape", "Arranque y apagado", "Frenos, golpes y escape"};
    const eTypeOfSettings tab = sa->AddSettingsTab("Sonidos del mod");
    for (int i = 0; i < shiftsound::kGroups; ++i)
        sa->AddSliderItem(tab, names[i], shiftsound::g_volume[i], 0, 100, Changed, nullptr,
                          reinterpret_cast<void*>(static_cast<intptr_t>(i)));
}
}
