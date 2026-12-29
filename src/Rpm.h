#pragma once
#include <algorithm>
#include <cmath>

namespace mt {

// 0 = ralenti, 1 = corte. limit = velocidad de cambio de la marcha actual.
inline float RpmFraction(float velocity, float limit) {
    if (!(limit > 0.0f) || !std::isfinite(velocity)) return 0.0f;
    return std::min(1.0f, std::fabs(velocity) / limit);
}

// Arranque desde N: zona ideal 0.60-0.80; pasado de 0.92 patina.
inline float LaunchMultiplier(float rpm) {
    if (rpm >= 0.60f && rpm <= 0.80f) return 1.35f;
    if (rpm > 0.92f) return 0.70f;
    return 1.0f;
}

// Cambio perfecto al subir justo antes del corte.
inline float ShiftMultiplier(float rpm) {
    return rpm >= 0.85f ? 1.18f : 1.0f;
}

} // namespace mt
