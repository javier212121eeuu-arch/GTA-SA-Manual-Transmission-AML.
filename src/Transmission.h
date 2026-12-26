#pragma once

#include <cstdint>

namespace mt {

enum class Gear : std::int8_t {
    Reverse = -1,
    Neutral = 0,
    First = 1,
    Second = 2,
    Third = 3,
    Fourth = 4,
    Fifth = 5
};

enum class ShiftResult : std::uint8_t {
    Changed,
    AlreadyAtLimit,
    ReverseBlocked
};

struct TransmissionConfig {
    // La reversa solo se permite prácticamente detenido.
    float reverseMaxSpeedKmh = 1.0f;
};

class Transmission {
public:
    explicit Transmission(const TransmissionConfig& config = {});

    Gear CurrentGear() const;
    ShiftResult ShiftUp();
    ShiftResult ShiftDown(float speedKmh);

    // Permite restablecer la caja al entrar/salir de un vehículo.
    void Reset();
    void SetMaxForwardGears(std::uint8_t count);

    static const char* GearLabel(Gear gear);

private:
    TransmissionConfig config_;
    Gear gear_ = Gear::Neutral;
    std::uint8_t maxForwardGears_ = 5;
};

} // namespace mt
