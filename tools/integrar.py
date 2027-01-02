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

# Motor propio en todos los automoviles que tengan sus .gin
patch(M, "g_engineReady = vehicle && vehicle->m_nModelIndex == 411 &&", "g_engineReady = vehicle &&")
patch(M, "vp.pVehicle->m_nModelIndex == 411) {", "vp.pVehicle->IsAutomobile()) {")
# El motor elegido en el garaje sigue siendo solo del Infernus
patch(M, "garage::ApplySelected();", "if (vehicle && vehicle->m_nModelIndex == 411) garage::ApplySelected();")
print("Motores para otros carros aplicados")

# Mismos efectos que el Infernus para deportivos, Solair, Phoenix, tuneables y lowriders
import re
S_PATH = Path("src") / "ShiftSound.h"
S_PATH.write_text(S_PATH.read_text(encoding="utf-8") + '''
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
''', encoding="utf-8")
for name in ("main.cpp", "GarageButton.h", "EngineStartStop.h"):
    p = Path("src") / name
    text, n = re.subn(r"((?:\w+(?:\.|->))*\w+)->m_nModelIndex == 411",
                      r"EsCarroMod(\1->m_nModelIndex)", p.read_text(encoding="utf-8"))
    if n == 0:
        raise SystemExit(f"{name}: no se encontro la condicion del Infernus")
    p.write_text(text, encoding="utf-8")
    print(f"{name}: {n} condiciones ampliadas")

# Cambios y turbo propios de cada carro: sonidos/<carro>/ (si falta, usa los generales)
Path("src/PorCarro.h").write_text('''#pragma once
#include <cstdio>
#include <vector>

namespace porcarro {
inline void Update(CVehicle* car, const char* configDir) {
    static int last = 0;
    static std::vector<uint8_t> base[4];
    static bool saved = false;
    const int model = car ? car->m_nModelIndex : 0;
    if (!car || model == last) return;
    last = model;
    std::vector<uint8_t>* clips[4] = {&shiftfx::g_up.pcm, &shiftfx::g_down.pcm,
                                      &shiftfx::g_fast.pcm, &effects::g_turbo.pcm};
    static const char* files[4] = {"sube.wav", "baja.wav", "rapido.wav", "turbo.wav"};
    if (!saved) {
        for (int i = 0; i < 4; ++i) base[i] = *clips[i];
        saved = true;
    }
    shiftfx::g_up.Stop();
    shiftfx::g_down.Stop();
    shiftfx::g_fast.Stop();
    if (effects::g_turbo.play) effects::g_turbo.Stop();
    const char* name = enginesound::ModelName(model);
    for (int i = 0; i < 4; ++i) {
        std::vector<uint8_t> keep;
        keep.swap(shiftsound::g_pcm);
        char path[700];
        std::snprintf(path, sizeof(path), "%s/sonidos/%s/%s", configDir, name ? name : "", files[i]);
        const bool ok = model != 411 && name && shiftsound::LoadWav(path);
        *clips[i] = ok ? shiftsound::g_pcm : base[i];
        shiftsound::g_pcm.swap(keep);
    }
}
}
''', encoding="utf-8")
patch(M, '#include "Extras.h"', '#include "Extras.h"\n#include "PorCarro.h"')
patch(M, "extras::Update(effectVehicle);", "porcarro::Update(effectVehicle, g_configDirectory);\n        extras::Update(effectVehicle);")
print("Sonidos por carro aplicados")

# Dinamica de revoluciones: sube con inercia, cae al cambiar y rebota en el corte
patch(M, "enginesound::Update(g_rpm, std::min(1.0f, throttle));", '''static float soundRpm = 0.12f;
            static auto lastTick = std::chrono::steady_clock::now();
            const auto tick = std::chrono::steady_clock::now();
            const float dt = std::min(0.05f, std::chrono::duration<float>(tick - lastTick).count());
            lastTick = tick;
            const bool shifting = tick < g_shiftCutUntil;
            const float load = shifting ? 0.0f : std::min(1.0f, throttle);
            const bool neutral = g_transmission.CurrentGear() == mt::Gear::Neutral;
            // Patinaje al salir: en marcha corta el motor sube antes que el carro
            float target = std::max(0.12f, std::min(1.0f,
                g_rpm + (neutral ? 0.0f : load * 0.18f * (1.0f - g_rpm))));
            if (shifting) target = std::max(0.12f, soundRpm - 0.30f);
            const float rate = target > soundRpm ? (neutral ? 6.0f : 4.0f) : (shifting ? 12.0f : 2.5f);
            soundRpm += (target - soundRpm) * std::min(1.0f, rate * dt);
            float heard = soundRpm;
            // Corte de inyeccion: rebote rapido a tope de revoluciones
            if (load > 0.8f && heard > 0.95f) {
                const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                    tick.time_since_epoch()).count();
                if ((ms / 55) % 2) heard -= 0.07f;
            }
            enginesound::Update(heard, load);''')
print("Dinamica de revoluciones aplicada")
