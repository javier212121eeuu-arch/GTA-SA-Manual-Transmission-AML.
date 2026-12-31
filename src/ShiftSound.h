#pragma once
// Sonido de cambio: WAV PCM 16 bits, mono, 44100 Hz (maximo 2 MB).
// OpenSL ES se carga con dlopen para evitar enlazarlo directamente.
#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>
#include <dlfcn.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace shiftsound {
    inline std::vector<uint8_t> g_pcm;
    inline SLPlayItf g_play = nullptr;
    inline SLAndroidSimpleBufferQueueItf g_queue = nullptr;
    inline void* g_openSles = nullptr;

    inline bool LoadWav(const char* path) {
        g_pcm.clear();
        FILE* file = std::fopen(path, "rb");
        if (!file) return false;

        uint8_t head[12];
        bool formatOk = false;
        if (std::fread(head, 1, 12, file) == 12 &&
            !std::memcmp(head, "RIFF", 4) && !std::memcmp(head + 8, "WAVE", 4)) {
            uint8_t chunk[8];
            while (std::fread(chunk, 1, 8, file) == 8) {
                uint32_t size;
                std::memcpy(&size, chunk + 4, 4);
                if (size > 2u * 1024u * 1024u) break;

                if (!std::memcmp(chunk, "fmt ", 4) && size >= 16) {
                    uint8_t f[16];
                    if (std::fread(f, 1, 16, file) != 16) break;
                    uint16_t format, channels, bits;
                    uint32_t rate;
                    std::memcpy(&format, f, 2);
                    std::memcpy(&channels, f + 2, 2);
                    std::memcpy(&rate, f + 4, 4);
                    std::memcpy(&bits, f + 14, 2);
                    formatOk = format == 1 && channels == 1 && rate == 44100 && bits == 16;
                    if (std::fseek(file, static_cast<long>(size - 16 + (size & 1)), SEEK_CUR) != 0)
                        break;
                } else if (!std::memcmp(chunk, "data", 4)) {
                    if (!formatOk || size < 2) break;
                    g_pcm.resize(size);
                    const size_t read = std::fread(g_pcm.data(), 1, size, file);
                    g_pcm.resize(read & ~size_t(1));
                    break;
                } else {
                    if (std::fseek(file, static_cast<long>(size + (size & 1)), SEEK_CUR) != 0)
                        break;
                }
            }
        }
        std::fclose(file);
        return !g_pcm.empty();
    }

    inline SLEngineItf g_engine = nullptr;
    inline SLObjectItf g_mix = nullptr;
    inline const SLInterfaceID* g_idPlay = nullptr;
    inline const SLInterfaceID* g_idQueue = nullptr;

    // Un solo motor OpenSL para el cambio y para el sonido del carro.
    inline bool EnsureEngine() {
        if (g_engine && g_mix) return true;
        g_openSles = dlopen("libOpenSLES.so", RTLD_NOW);
        if (!g_openSles) return false;

        auto create = reinterpret_cast<decltype(&slCreateEngine)>(
            dlsym(g_openSles, "slCreateEngine"));
        auto idEngine = static_cast<const SLInterfaceID*>(
            dlsym(g_openSles, "SL_IID_ENGINE"));
        g_idPlay = static_cast<const SLInterfaceID*>(
            dlsym(g_openSles, "SL_IID_PLAY"));
        g_idQueue = static_cast<const SLInterfaceID*>(
            dlsym(g_openSles, "SL_IID_ANDROIDSIMPLEBUFFERQUEUE"));
        if (!create || !idEngine || !g_idPlay || !g_idQueue) return false;

        SLObjectItf engineObject = nullptr;
        SLObjectItf mixObject = nullptr;
        SLEngineItf engine = nullptr;
        if (create(&engineObject, 0, nullptr, 0, nullptr, nullptr) != SL_RESULT_SUCCESS ||
            !engineObject ||
            (*engineObject)->Realize(engineObject, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS ||
            (*engineObject)->GetInterface(engineObject, *idEngine, &engine) != SL_RESULT_SUCCESS ||
            (*engine)->CreateOutputMix(engine, &mixObject, 0, nullptr, nullptr) != SL_RESULT_SUCCESS ||
            !mixObject ||
            (*mixObject)->Realize(mixObject, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) {
            return false;
        }
        g_engine = engine;
        g_mix = mixObject;
        return true;
    }

    // Reproductor PCM 16 bits mono 44100 Hz.
    inline bool CreatePlayer(SLuint32 buffers, SLPlayItf* play,
                             SLAndroidSimpleBufferQueueItf* queue) {
        SLDataLocator_AndroidSimpleBufferQueue input = {
            SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE, buffers};
        SLDataFormat_PCM format = {SL_DATAFORMAT_PCM, 1, SL_SAMPLINGRATE_44_1,
            SL_PCMSAMPLEFORMAT_FIXED_16, SL_PCMSAMPLEFORMAT_FIXED_16,
            SL_SPEAKER_FRONT_CENTER, SL_BYTEORDER_LITTLEENDIAN};
        SLDataSource source = {&input, &format};
        SLDataLocator_OutputMix output = {SL_DATALOCATOR_OUTPUTMIX, g_mix};
        SLDataSink sink = {&output, nullptr};
        const SLInterfaceID ids[] = {*g_idQueue};
        const SLboolean required[] = {SL_BOOLEAN_TRUE};
        SLObjectItf object = nullptr;
        return (*g_engine)->CreateAudioPlayer(g_engine, &object, &source, &sink, 1, ids,
                   required) == SL_RESULT_SUCCESS && object &&
               (*object)->Realize(object, SL_BOOLEAN_FALSE) == SL_RESULT_SUCCESS &&
               (*object)->GetInterface(object, *g_idPlay, play) == SL_RESULT_SUCCESS &&
               (*object)->GetInterface(object, *g_idQueue, queue) == SL_RESULT_SUCCESS;
    }

    inline bool Init(const char* wavPath) {
        if (g_play && g_queue) return true;
        if (!wavPath || !*wavPath || !LoadWav(wavPath)) return false;
        if (!EnsureEngine()) return false;

        SLPlayItf play = nullptr;
        SLAndroidSimpleBufferQueueItf queue = nullptr;
        if (!CreatePlayer(1, &play, &queue)) return false;

        g_play = play;
        g_queue = queue;
        (*g_play)->SetPlayState(g_play, SL_PLAYSTATE_PLAYING);
        return true;
    }

    inline void Play() {
        if (!g_play || !g_queue || g_pcm.empty()) return;
        (*g_queue)->Clear(g_queue);
        (*g_queue)->Enqueue(g_queue, g_pcm.data(), static_cast<SLuint32>(g_pcm.size()));
    }
}
