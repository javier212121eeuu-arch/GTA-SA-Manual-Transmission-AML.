#pragma once
// Motor a partir de archivos GIN (Gnsu20) que aporta el usuario. Sin dependencias de Android.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace engine {

constexpr int kRate = 44100;
constexpr int kHop = 1024, kFade = 384, kSeek = 320;

struct Sweep {
    std::vector<int16_t> pcm;      // remuestreado a 44100 Hz
    std::vector<float> table;      // posicion en pcm para RPM equidistantes
    float lo = 0.0f, hi = 0.0f;

    float Position(float rpm) const {
        const float t = std::max(0.0f, std::min(1.0f, (rpm - lo) / (hi - lo)));
        const float x = t * static_cast<float>(table.size() - 1);
        const size_t i = std::min(static_cast<size_t>(x), table.size() - 2);
        return table[i] + (table[i + 1] - table[i]) * (x - static_cast<float>(i));
    }

    bool Load(const char* path) {
        pcm.clear();
        table.clear();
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
        if (n1 < 1 || n1 > 1000 || n2 > 1000 || rate < 8000 || rate > 48000 ||
            count < 8192 || count > 2000000 || !(hi > lo) || !(lo > 0.0f)) return false;
        size_t p = 32 + (static_cast<size_t>(n1) + 1 + n2 + 1) * 4;
        if (p > d.size()) return false;

        // EA-XAS v0: bloques de 19 bytes = 32 muestras.
        static const int c1[4] = {0, 240, 460, 392}, c2[4] = {0, 0, -208, -220};
        std::vector<int16_t> raw;
        raw.reserve(count + 32);
        for (; raw.size() < count && p + 19 <= d.size(); p += 19) {
            const uint16_t a = static_cast<uint16_t>(d[p] | (d[p + 1] << 8));
            const uint16_t b = static_cast<uint16_t>(d[p + 2] | (d[p + 3] << 8));
            const int k = a & 3, shift = (b & 15) + 8;
            int h2 = static_cast<int16_t>(a & 0xFFF0), h1 = static_cast<int16_t>(b & 0xFFF0);
            raw.push_back(static_cast<int16_t>(h2));
            raw.push_back(static_cast<int16_t>(h1));
            for (int i = 0; i < 30; ++i) {
                const uint8_t byte = d[p + 4 + i / 2];
                const uint32_t nib = (i & 1) ? (byte & 15u) : (byte >> 4u);
                const int32_t v = static_cast<int32_t>(nib << 28) >> shift;
                const int s = std::max(-32768,
                    std::min(32767, (v + c1[k] * h1 + c2[k] * h2 + 128) >> 8));
                raw.push_back(static_cast<int16_t>(s));
                h2 = h1;
                h1 = s;
            }
        }
        if (raw.size() < count) return false;
        raw.resize(count);

        const double step = static_cast<double>(rate) / kRate;
        const size_t out = static_cast<size_t>((count - 1) / step);
        pcm.resize(out);
        for (size_t i = 0; i < out; ++i) {
            const double x = i * step;
            const size_t j = static_cast<size_t>(x);
            pcm[i] = static_cast<int16_t>(raw[j] + (raw[j + 1] - raw[j]) * (x - j));
        }
        for (uint32_t i = 0; i <= n1; ++i) {
            int32_t v;
            std::memcpy(&v, &d[32 + i * 4], 4);
            table.push_back(static_cast<float>(std::max(0.0, std::min<double>(v / step, out - 1.0))));
        }
        return true;
    }
};

// Granos solapados, alineados por correlacion para evitar chasquidos.
struct Voice {
    const Sweep* sweep = nullptr;
    double pos = -1.0;
    float out[kHop] = {};
    uint32_t seed = 1;

    void Render(float rpm) {
        const std::vector<int16_t>& s = sweep->pcm;
        const double rate = std::max(0.25f, std::min(1.6f,
            rpm / std::max(sweep->lo, std::min(sweep->hi, rpm))));
        const double need = (kHop + kFade + 2) * rate;
        const double last = std::max(0.0, s.size() - need - kSeek);
        seed = seed * 1103515245u + 12345u;
        const double jitter = static_cast<int>((seed >> 16) % 1201) - 600;
        const double target = std::max<double>(kSeek,
            std::min(last, sweep->Position(rpm) - need * 0.5 + jitter));
        auto at = [&s](double x) {
            const size_t j = std::min(static_cast<size_t>(std::max(0.0, x)), s.size() - 2);
            const float f = static_cast<float>(x - j);
            return s[j] + (s[j + 1] - s[j]) * f;
        };
        double best = target;
        if (pos >= 0.0) {
            float bestScore = -1e30f;
            for (int k = -kSeek; k <= kSeek; k += 4) {
                float dot = 0.0f, energy = 1.0f;
                for (int i = 0; i < kFade; i += 4) {
                    const float a = at(pos + i * rate), b = at(target + k + i * rate);
                    dot += a * b;
                    energy += b * b;
                }
                const float score = dot / std::sqrt(energy);
                if (score > bestScore) { bestScore = score; best = target + k; }
            }
        }
        for (int i = 0; i < kHop; ++i) {
            float v = at(best + i * rate);
            if (pos >= 0.0 && i < kFade) {
                const float t = static_cast<float>(i) / kFade;
                v = v * t + at(pos + i * rate) * (1.0f - t);
            }
            out[i] = v;
        }
        pos = best + kHop * rate;
    }
};

struct Mixer {
    Sweep accel, decel;
    Voice on, off;
    float rpm = 0.0f, load = 0.0f, gain = 0.0f;

    bool Load(const char* accelPath, const char* decelPath) {
        if (!accel.Load(accelPath) || !decel.Load(decelPath)) return false;
        on.sweep = &accel;
        off.sweep = &decel;
        return true;
    }

    // fraction: 0 ralenti .. 1 corte; throttle: 0..1.
    void Render(float fraction, float throttle, bool active, int16_t* dest) {
        const float idle = accel.lo, top = accel.hi * 0.97f;
        const float wanted = idle + std::max(0.0f, std::min(1.0f, fraction)) * (top - idle);
        if (rpm <= 0.0f) rpm = wanted;
        rpm += (wanted - rpm) * 0.3f;
        const float previousLoad = load, previousGain = gain;
        // Cerca del ralenti se usa siempre la grabacion de aceleracion.
        const float wantedLoad = (fraction < 0.08f) ? 1.0f : std::min(1.0f, throttle * 2.0f);
        load += (wantedLoad - load) * 0.3f;
        const float level = active ? 0.35f + 0.45f * std::max(0.0f, std::min(1.0f, throttle)) : 0.0f;
        gain += (level - gain) * 0.25f;
        on.Render(rpm);
        off.Render(rpm);
        for (int i = 0; i < kHop; ++i) {
            const float t = static_cast<float>(i) / kHop;
            const float mix = previousLoad + (load - previousLoad) * t;
            const float g = previousGain + (gain - previousGain) * t;
            const float v = (on.out[i] * mix + off.out[i] * (1.0f - mix)) * g;
            dest[i] = static_cast<int16_t>(std::max(-32768.0f, std::min(32767.0f, v)));
        }
    }
};

} // namespace engine
