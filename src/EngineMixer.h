#pragma once
// Motor a partir de archivos GIN (Gnsu20) que aporta el usuario. Sin dependencias de Android.
// Reproduce ciclos completos del motor (marcados en el propio GIN) para no cortar el sonido.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace engine {

constexpr int kRate = 44100;
constexpr int kHop = 1024;

struct Sweep {
    std::vector<int16_t> pcm;
    std::vector<double> mark;      // inicio de cada ciclo, en muestras del GIN
    std::vector<float> cycleRpm;   // RPM a las que se grabo cada ciclo
    float lo = 0.0f, hi = 0.0f;

    bool Load(const char* path) {
        pcm.clear();
        mark.clear();
        cycleRpm.clear();
        FILE* f = std::fopen(path, "rb");
        if (!f) return false;
        std::vector<uint8_t> d;
        uint8_t buf[4096];
        size_t got;
        while (d.size() < 1024u * 1024u && (got = std::fread(buf, 1, sizeof(buf), f)) > 0)
            d.insert(d.end(), buf, buf + got);
        std::fclose(f);
        if (d.size() < 32 || std::memcmp(d.data(), "Gnsu20", 6) != 0) return false;
        uint32_t n1, n2, count, rate;
        std::memcpy(&lo, &d[8], 4);
        std::memcpy(&hi, &d[12], 4);
        std::memcpy(&n1, &d[16], 4);
        std::memcpy(&n2, &d[20], 4);
        std::memcpy(&count, &d[24], 4);
        std::memcpy(&rate, &d[28], 4);
        if (n1 < 1 || n1 > 1000 || n2 < 8 || n2 > 1000 || rate < 8000 || rate > 48000 ||
            count < 8192 || count > 2000000 || !(hi > lo) || !(lo > 0.0f)) return false;
        const size_t marks = 32 + (static_cast<size_t>(n1) + 1) * 4;
        size_t p = marks + (static_cast<size_t>(n2) + 1) * 4;
        if (p > d.size()) return false;

        // EA-XAS v0: bloques de 19 bytes = 32 muestras.
        static const int c1[4] = {0, 240, 460, 392}, c2[4] = {0, 0, -208, -220};
        pcm.reserve(count + 32);
        for (; pcm.size() < count && p + 19 <= d.size(); p += 19) {
            const uint16_t a = static_cast<uint16_t>(d[p] | (d[p + 1] << 8));
            const uint16_t b = static_cast<uint16_t>(d[p + 2] | (d[p + 3] << 8));
            const int k = a & 3, shift = (b & 15) + 8;
            int h2 = static_cast<int16_t>(a & 0xFFF0), h1 = static_cast<int16_t>(b & 0xFFF0);
            pcm.push_back(static_cast<int16_t>(h2));
            pcm.push_back(static_cast<int16_t>(h1));
            for (int i = 0; i < 30; ++i) {
                const uint8_t byte = d[p + 4 + i / 2];
                const uint32_t nib = (i & 1) ? (byte & 15u) : (byte >> 4u);
                const int32_t v = static_cast<int32_t>(nib << 28) >> shift;
                const int s = std::max(-32768,
                    std::min(32767, (v + c1[k] * h1 + c2[k] * h2 + 128) >> 8));
                pcm.push_back(static_cast<int16_t>(s));
                h2 = h1;
                h1 = s;
            }
        }
        if (pcm.size() < count) return false;
        pcm.resize(count);

        for (uint32_t i = 0; i <= n2; ++i) {
            int32_t v;
            std::memcpy(&v, &d[marks + i * 4], 4);
            if (v < 0 || v > static_cast<int32_t>(count) ||
                (!mark.empty() && v <= mark.back())) return false;
            mark.push_back(v);
        }
        for (uint32_t i = 0; i < n2; ++i)   // un ciclo = 2 vueltas del ciguenal
            cycleRpm.push_back(static_cast<float>(120.0 * rate / (mark[i + 1] - mark[i])));
        return true;
    }

    float At(double x) const {
        x = std::max(0.0, std::min(x, static_cast<double>(pcm.size() - 2)));
        const size_t j = static_cast<size_t>(x);
        return pcm[j] + (pcm[j + 1] - pcm[j]) * static_cast<float>(x - j);
    }
};

struct Voice {
    const Sweep* sweep = nullptr;
    int cur = -1, next = -1;
    uint32_t seed = 1;

    // Ciclo grabado mas cercano a las RPM pedidas, variando un poco para que no suene a bucle.
    int Pick(float rpm, int avoid) {
        const int n = static_cast<int>(sweep->cycleRpm.size());
        int best = 1;
        for (int i = 2; i < n; ++i)
            if (std::fabs(sweep->cycleRpm[i] - rpm) < std::fabs(sweep->cycleRpm[best] - rpm)) best = i;
        seed = seed * 1103515245u + 12345u;
        // Arriba se varia mas entre ciclos para que una marcha larga no suene fija.
        const int spread = rpm > sweep->hi * 0.8f ? 5 : 2;
        int i = std::max(1, std::min(n - 1, best + static_cast<int>((seed >> 16) % (2 * spread + 1)) - spread));
        if (i == avoid) i = i > 1 ? i - 1 : i + 1;
        return i;
    }

    void Advance(float rpm) {
        cur = next < 0 ? Pick(rpm, -1) : next;
        next = Pick(rpm, cur);
    }

    // phase 0..1 dentro del ciclo; el ultimo 20 % se funde con el siguiente.
    float Sample(double phase) const {
        const std::vector<double>& m = sweep->mark;
        float v = sweep->At(m[cur] + phase * (m[cur + 1] - m[cur]));
        if (phase > 0.8) {
            const float t = static_cast<float>((phase - 0.8) / 0.2);
            const float w = sweep->At(m[next] - (1.0 - phase) * (m[next + 1] - m[next]));
            v += (w - v) * t;
        }
        return v;
    }
};

struct Mixer {
    Sweep accel, decel;
    Voice on, off;
    float rpm = 0.0f, load = 1.0f, gain = 0.0f;
    float cut = 1.0f;          // suaviza el limitador
    double phase = 0.0;
    int limiterClock = 0;
    double wobble = 0.0;
    float push = 0.0f;         // empuje a fondo: sigue subiendo sin cortar

    bool Load(const char* accelPath, const char* decelPath) {
        if (!accel.Load(accelPath) || !decel.Load(decelPath)) return false;
        on.sweep = &accel;
        off.sweep = &decel;
        return true;
    }

    // fraction: 0 ralenti .. 1 corte; throttle: 0..1.
    // El limitador actua con fraction >= 0.98 (en la ultima marcha main.cpp envia menos).
    void Render(float fraction, float throttle, bool active, int16_t* dest) {
        const float idle = accel.lo, top = accel.hi * 0.97f;
        fraction = std::max(0.0f, std::min(1.0f, fraction));
        throttle = std::max(0.0f, std::min(1.0f, throttle));
        const float wanted = idle + fraction * (top - idle);
        if (rpm <= 0.0f) rpm = wanted;
        const float previousRpm = rpm;
        rpm += (wanted - rpm) * (wanted > rpm ? 0.25f : 0.12f);

        const bool limiting = active && fraction >= 0.98f && throttle > 0.5f;
        if (!limiting) limiterClock = 0;

        // Sin acelerador y por encima del rango bajo se usa la grabacion de desaceleracion.
        const float low = std::max(0.0f, std::min(1.0f, 1.0f - (rpm - decel.lo) / 600.0f));
        const float previousLoad = load, previousGain = gain;
        load += (std::max(low, std::min(1.0f, throttle * 2.0f)) - load) * 0.2f;
        const bool pushing = active && !limiting && fraction > 0.85f && throttle > 0.5f;
        push += ((pushing ? 1.0f : 0.0f) - push) * (pushing ? 0.008f : 0.15f);
        gain += ((active ? 0.40f + 0.40f * throttle + 0.12f * push : 0.0f) - gain) * 0.25f;

        for (int i = 0; i < kHop; ++i) {
            const float t = static_cast<float>(i) / kHop;
            float r = previousRpm + (rpm - previousRpm) * t;
            float target = 1.0f;
            if (limiting) {    // unos 12 cortes por segundo
                if (limiterClock >= kRate * 50 / 1000) target = 0.3f;
                if (++limiterClock >= kRate * 85 / 1000) limiterClock = 0;
            }
            cut += (target - cut) * 0.006f;
            r *= (0.94f + 0.06f * cut) * (1.0f + 0.08f * push);
            // Ligera vibracion de RPM a tope (ultima marcha).
            wobble += 6.283185307 * 7.0 / kRate;
            if (wobble > 6.283185307) wobble -= 6.283185307;
            if (!limiting && fraction > 0.9f) r *= 1.0f + 0.006f * static_cast<float>(std::sin(wobble));

            if (on.cur < 0) { on.Advance(r); off.Advance(r); }
            const float mix = previousLoad + (load - previousLoad) * t;
            const float g = (previousGain + (gain - previousGain) * t) * cut;
            const float v = (on.Sample(phase) * mix + off.Sample(phase) * (1.0f - mix)) * g;
            dest[i] = static_cast<int16_t>(std::max(-32768.0f, std::min(32767.0f, v)));

            phase += r / (120.0 * kRate);
            if (phase >= 1.0) {
                phase -= 1.0;
                on.Advance(r);
                off.Advance(r);
            }
        }
    }
};

} // namespace engine
