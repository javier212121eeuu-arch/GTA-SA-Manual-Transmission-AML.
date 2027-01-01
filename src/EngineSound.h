#pragma once
// Reproduccion continua por OpenSL ES. Un juego de sonidos por carro:
// sonidos/<nombre o numero de modelo>/aceleracion.gin y desaceleracion.gin
#include "EngineMixer.h"
#include "ShiftSound.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <map>
#include <memory>
#include <sys/stat.h>

namespace enginesound {
    // Los mezcladores no se liberan: el hilo de audio puede estar usandolos.
    inline std::map<int, std::unique_ptr<engine::Mixer>> g_cars;
    inline std::atomic<engine::Mixer*> g_active{nullptr};
    inline SLAndroidSimpleBufferQueueItf g_queue = nullptr;
    inline int16_t g_buffers[2][engine::kHop];
    inline int g_next = 0;
    inline std::atomic<float> g_rpm{0.0f}, g_throttle{0.0f};
    inline std::atomic<long long> g_lastUpdate{0};

    inline long long NowMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    inline void Feed(SLAndroidSimpleBufferQueueItf queue, void*) {
        int16_t* buffer = g_buffers[g_next];
        g_next ^= 1;
        engine::Mixer* mixer = g_active.load();
        const bool active = NowMs() - g_lastUpdate.load() < 200;
        if (mixer && (active || mixer->gain > 0.002f)) {
            mixer->Render(g_rpm.load(), g_throttle.load(), active, buffer);
        } else {
            std::memset(buffer, 0, sizeof(g_buffers[0]));
        }
        (*queue)->Enqueue(queue, buffer, sizeof(g_buffers[0]));
    }

    inline bool StartPlayer() {
        if (g_queue) return true;
        if (!shiftsound::EnsureEngine()) return false;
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

    // Nombres de modelo de vehicles.ide, del 400 al 611. nullptr: no es un carro.
    inline const char* const kNames[212] = {
        "landstal", "bravura", "buffalo", "linerun", "peren", "sentinel", "dumper", "firetruk",
        "trash", "stretch", "manana", "infernus", "voodoo", "pony", "mule", "cheetah",
        "ambulan", nullptr, "moonbeam", "esperant", "taxi", "washing", "bobcat", "mrwhoop",
        "bfinject", nullptr, "premier", "enforcer", "securica", "banshee", nullptr, "bus",
        "rhino", "barracks", "hotknife", nullptr, "previon", "coach", "cabbie", "stallion",
        "rumpo", nullptr, "romero", "packer", "monster", "admiral", nullptr, nullptr,
        nullptr, nullptr, nullptr, "turismo", nullptr, nullptr, nullptr, "flatbed",
        "yankee", "caddy", "solair", "topfun", nullptr, nullptr, nullptr, nullptr,
        nullptr, nullptr, "glendale", "oceanic", nullptr, nullptr, "patriot", "quad",
        nullptr, nullptr, "hermes", "sabre", nullptr, "zr350", "walton", "regina",
        "comet", nullptr, "burrito", "camper", nullptr, "baggage", "dozer", nullptr,
        nullptr, "rancher", "fbiranch", "virgo", "greenwoo", nullptr, "hotring", "sandking",
        "blistac", nullptr, "boxville", "benson", "mesa", nullptr, "hotrina", "hotrinb",
        "bloodra", "rnchlure", "supergt", "elegant", "journey", nullptr, nullptr, nullptr,
        nullptr, nullptr, "petro", "rdtrain", "nebula", "majestic", "buccanee", nullptr,
        nullptr, nullptr, nullptr, nullptr, "cement", "towtruck", "fortune", "cadrona",
        "fbitruck", "willard", "forklift", "tractor", "combine", "feltzer", "remingtn", "slamvan",
        "blade", nullptr, nullptr, nullptr, "vincent", "bullet", "clover", "sadler",
        "firela", "hustler", "intruder", "primo", nullptr, "tampa", "sunrise", "merit",
        "utility", nullptr, "yosemite", "windsor", "monstera", "monsterb", "uranus", "jester",
        "sultan", "stratum", "elegy", nullptr, nullptr, "flash", "tahoma", "savanna",
        "bandito", nullptr, nullptr, "kart", "mower", "duneride", "sweeper", "broadway",
        "tornado", nullptr, "dft30", "huntley", "stafford", nullptr, "newsvan", "tug",
        nullptr, "emperor", nullptr, "euros", "hotdog", "club", nullptr, nullptr,
        nullptr, nullptr, nullptr, nullptr, "copcarla", "copcarsf", "copcarvg", "copcarru",
        "picador", "swatvan", "alpha", "phoenix", "glenshit", "sadlshit", nullptr, nullptr,
        nullptr, "boxburg", nullptr, nullptr,
    };

    inline const char* ModelName(int model) {
        return (model >= 400 && model <= 611) ? kNames[model - 400] : nullptr;
    }

    // Crea sonidos/<carro> para todos los carros. Lo que ya existe no se toca.
    inline void CreateFolders(const char* configDir) {
        char path[700] = {};
        std::snprintf(path, sizeof(path), "%s/sonidos", configDir);
        mkdir(path, 0775);
        for (const char* name : kNames) {
            if (!name) continue;
            std::snprintf(path, sizeof(path), "%s/sonidos/%s", configDir, name);
            mkdir(path, 0775);
        }
    }

    // Llamar al cambiar de vehiculo. false: ese carro no tiene sonidos.
    inline bool Select(int model, const char* configDir) {
        g_lastUpdate.store(0);
        auto found = g_cars.find(model);
        if (found == g_cars.end()) {
            char number[16] = {};
            std::snprintf(number, sizeof(number), "%d", model);
            const char* folders[2] = {ModelName(model), number};
            for (const char* folder : folders) {
                if (!folder) continue;
                char accel[700] = {}, decel[700] = {};
                std::snprintf(accel, sizeof(accel), "%s/sonidos/%s/aceleracion.gin", configDir, folder);
                std::snprintf(decel, sizeof(decel), "%s/sonidos/%s/desaceleracion.gin", configDir, folder);
                std::unique_ptr<engine::Mixer> mixer(new engine::Mixer());
                if (!mixer->Load(accel, decel)) continue;
                found = g_cars.emplace(model, std::move(mixer)).first;
                break;
            }
            if (found == g_cars.end()) return false;
        }
        g_active.store(found->second.get());
        return StartPlayer();
    }

    inline void Update(float rpm, float throttle) {
        g_rpm.store(rpm);
        g_throttle.store(throttle);
        g_lastUpdate.store(NowMs());
    }
}
