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
