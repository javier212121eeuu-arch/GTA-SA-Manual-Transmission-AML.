# Aplica el menu de sonidos y los extras sobre el codigo de garaje antes de compilar.
from pathlib import Path

def patch(name, old, new):
    p = Path("src") / name
    text = p.read_text(encoding="utf-8")
    if text.count(old) != 1:
        raise SystemExit(f"{name}: se esperaba 1 vez, hay {text.count(old)}: {old}")
    p.write_text(text.replace(old, new), encoding="utf-8")

S = "ShiftSound.h"
patch(S, "inline void* g_openSles = nullptr;", r'''inline void* g_openSles = nullptr;

    constexpr int kGroups = 7;
    inline int g_group = 0;
    inline int g_volume[kGroups] = {100, 100, 100, 100, 100, 100, 100};
    struct Player { int group; SLVolumeItf volume; };
    inline std::vector<Player> g_players;

    inline const SLInterfaceID* IdVolume() {
        return static_cast<const SLInterfaceID*>(dlsym(g_openSles, "SL_IID_VOLUME"));
    }
    inline void Apply(const Player& p) {
        const int v = g_volume[p.group];
        const SLmillibel level = v <= 0 ? SL_MILLIBEL_MIN
            : static_cast<SLmillibel>(2000.0f * __builtin_log10f(v / 100.0f));
        (*p.volume)->SetVolumeLevel(p.volume, level);
    }
    inline void SetVolume(int group, int value) {
        if (group < 0 || group >= kGroups) return;
        g_volume[group] = value < 0 ? 0 : (value > 100 ? 100 : value);
        for (const Player& p : g_players) if (p.group == group) Apply(p);
    }
    inline bool Register(SLObjectItf object) {
        SLVolumeItf volume = nullptr;
        if ((*object)->GetInterface(object, *IdVolume(), &volume) == SL_RESULT_SUCCESS) {
            g_players.push_back({g_group, volume});
            Apply(g_players.back());
        }
        return true;
    }''')
patch(S, "ids[] = {*g_idQueue};", "ids[] = {*g_idQueue, *IdVolume()};")
patch(S, "required[] = {SL_BOOLEAN_TRUE};", "required[] = {SL_BOOLEAN_TRUE, SL_BOOLEAN_TRUE};")
patch(S, "sink, 1, ids,", "sink, 2, ids,")
patch(S, "(*object)->GetInterface(object, *g_idQueue, queue) == SL_RESULT_SUCCESS;",
         "(*object)->GetInterface(object, *g_idQueue, queue) == SL_RESULT_SUCCESS &&\n            Register(object);")

patch("EngineSound.h", "if (!shiftsound::CreatePlayer(2, &play, &queue)) return false;",
      "shiftsound::g_group = 0;\n    if (!shiftsound::CreatePlayer(2, &play, &queue)) return false;")
patch("Effects.h", "n += g_turbo.Load", "shiftsound::g_group = 2; n += g_turbo.Load")
patch("Effects.h", "n += g_nitro.Load", "shiftsound::g_group = 3; n += g_nitro.Load")
patch("Effects.h", "for (int i = 0; i < 5; ++i)", "shiftsound::g_group = 4;\n        for (int i = 0; i < 5; ++i)")

M = "main.cpp"
patch(M, '#include "ShiftFx.h"', '#include "ShiftFx.h"\n#include "Extras.h"\n#include "SoundMenu.h"')
# Evita cambio.wav encima de sube.wav
patch(M, "shiftsound::Play();", "if (shiftfx::g_up.pcm.empty()) shiftsound::Play();")
patch(M, "startstop::Install();", "shiftsound::g_group = 5; startstop::Install();")
patch(M, "shiftfx::Install();", "shiftsound::g_group = 1; shiftfx::Install();\n    shiftsound::g_group = 6; extras::Install();")
patch(M, "if (shiftsound::Init(wav)) {", "shiftsound::g_group = 1;\n        if (shiftsound::Init(wav)) {")
patch(M, "shiftfx::Update(effectVehicle != nullptr", "extras::Update(effectVehicle);\n        shiftfx::Update(effectVehicle != nullptr")
p = Path("src") / M
p.write_text(p.read_text(encoding="utf-8") + "\nON_ALL_MODS_LOAD() {\n    soundmenu::Install();\n}\n", encoding="utf-8")
print("Integracion aplicada")


# Compatibilidad ampliada sin cambiar el selector del garaje ni EngineStartStop.h.
def patch_count(name, old, new, expected):
    p = Path("src") / name
    content = p.read_text(encoding="utf-8")
    count = content.count(old)
    if count != expected:
        raise SystemExit(f"{name}: se esperaban {expected} coincidencias, hay {count}: {old}")
    p.write_text(content.replace(old, new), encoding="utf-8")

# Evita desreferenciar SL_IID_VOLUME si OpenSL no expone el simbolo.
patch("ShiftSound.h", "SLDataLocator_AndroidSimpleBufferQueue input = {",
      "if (!IdVolume()) return false;\n        SLDataLocator_AndroidSimpleBufferQueue input = {")

# Lista de vehiculos compatibles con motor propio y efectos.
with (Path("src") / "ShiftSound.h").open("a", encoding="utf-8") as f:
    f.write(r'''
inline bool EsCarroMod(int model) {
    switch (model) {
        case 411: case 415: case 451: case 541: case 506: case 429: case 480: case 477:
        case 402: case 494: case 502: case 503: case 602: case 587: case 603: case 458:
        case 562: case 565: case 559: case 561: case 560: case 558:
        case 536: case 575: case 534: case 567: case 535: case 576: case 412:
            return true;
        default:
            return false;
    }
}
''')

# Cambia solo las condiciones de motor/efectos; el selector del garaje sigue siendo 411.
patch_count("main.cpp", "player->m_pVehicle->m_nModelIndex == 411",
            "EsCarroMod(player->m_pVehicle->m_nModelIndex)", 1)
patch_count("main.cpp", "vp.pVehicle->m_nModelIndex == 411",
            "EsCarroMod(vp.pVehicle->m_nModelIndex)", 2)
patch_count("main.cpp", "g_engineReady = vehicle && vehicle->m_nModelIndex == 411 &&",
            "g_engineReady = vehicle && EsCarroMod(vehicle->m_nModelIndex) &&", 1)
patch_count("main.cpp", "garage::ApplySelected();",
            "if (vehicle && vehicle->m_nModelIndex == 411) garage::ApplySelected();", 1)
patch_count("main.cpp", "CVehicle* effectVehicle = vehicle && vehicle->m_nModelIndex == 411",
            "CVehicle* effectVehicle = vehicle && EsCarroMod(vehicle->m_nModelIndex)", 1)

# Sonidos de cambios/turbo personalizados por modelo; si no existen, conserva los generales.
(Path("src") / "PorCarro.h").write_text(r'''#pragma once
#include "ShiftFx.h"
#include "Effects.h"
#include "EngineSound.h"
#include <cstdio>
#include <vector>

namespace porcarro {
inline int g_lastModel = -1;
inline std::vector<uint8_t> g_base[4];
inline bool g_baseSaved = false;

inline void Update(CVehicle* car, const char* configDir) {
    const int model = car ? car->m_nModelIndex : 0;
    if (model == g_lastModel) return;
    g_lastModel = model;
    std::vector<uint8_t>* clips[4] = {
        &shiftfx::g_up.pcm, &shiftfx::g_down.pcm,
        &shiftfx::g_fast.pcm, &effects::g_turbo.pcm
    };
    static const char* files[4] = {"sube.wav", "baja.wav", "rapido.wav", "turbo.wav"};
    if (!g_baseSaved) {
        for (int i = 0; i < 4; ++i) g_base[i] = *clips[i];
        g_baseSaved = true;
    }
    for (int i = 0; i < 4; ++i) {
        *clips[i] = g_base[i];
        if (!car || model == 411 || !configDir || !*configDir) continue;
        const char* name = enginesound::ModelName(model);
        if (!name) continue;
        char path[700];
        std::snprintf(path, sizeof(path), "%s/sonidos/%s/%s", configDir, name, files[i]);
        std::vector<uint8_t> saved = std::move(shiftsound::g_pcm);
        const bool ok = shiftsound::LoadWav(path);
        if (ok) *clips[i] = shiftsound::g_pcm;
        shiftsound::g_pcm = std::move(saved);
    }
}
}
''', encoding="utf-8")

patch(M, '#include "SoundMenu.h"', '#include "SoundMenu.h"\n#include "PorCarro.h"')
patch(M, "g_lastVehicle = vehicle;",
      "g_lastVehicle = vehicle;\n            porcarro::Update(vehicle, g_configDirectory);")
print("Compatibilidad por vehiculo integrada; garaje y EngineStartStop conservados")
