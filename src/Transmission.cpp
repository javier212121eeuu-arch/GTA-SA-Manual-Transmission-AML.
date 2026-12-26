#include "Transmission.h"

#include <cmath>

namespace mt {

Transmission::Transmission(const TransmissionConfig& config)
    : config_(config) {
    if (!std::isfinite(config_.reverseMaxSpeedKmh) ||
        config_.reverseMaxSpeedKmh < 0.0f) {
        config_.reverseMaxSpeedKmh = 1.0f;
    }
}

Gear Transmission::CurrentGear() const {
    return gear_;
}

ShiftResult Transmission::ShiftUp() {
    if (static_cast<int>(gear_) >= static_cast<int>(maxForwardGears_)) {
        return ShiftResult::AlreadyAtLimit;
    }

    if (gear_ == Gear::Reverse) {
        gear_ = Gear::Neutral;
    } else if (gear_ == Gear::Neutral) {
        gear_ = Gear::First;
    } else {
        gear_ = static_cast<Gear>(static_cast<int>(gear_) + 1);
    }

    return ShiftResult::Changed;
}

ShiftResult Transmission::ShiftDown(float speedKmh) {
    if (gear_ == Gear::Reverse) {
        return ShiftResult::AlreadyAtLimit;
    }

    if (gear_ == Gear::Neutral) {
        if (!std::isfinite(speedKmh) ||
            std::fabs(speedKmh) > config_.reverseMaxSpeedKmh) {
            return ShiftResult::ReverseBlocked;
        }
        gear_ = Gear::Reverse;
        return ShiftResult::Changed;
    }

    if (gear_ == Gear::First) {
        gear_ = Gear::Neutral;
    } else {
        gear_ = static_cast<Gear>(static_cast<int>(gear_) - 1);
    }

    return ShiftResult::Changed;
}

void Transmission::Reset() {
    gear_ = Gear::Neutral;
}

void Transmission::SetMaxForwardGears(std::uint8_t count) {
    if (count < 1) count = 1;
    if (count > 5) count = 5;
    maxForwardGears_ = count;
    if (static_cast<int>(gear_) > static_cast<int>(maxForwardGears_)) {
        gear_ = static_cast<Gear>(maxForwardGears_);
    }
}

const char* Transmission::GearLabel(Gear gear) {
    switch (gear) {
        case Gear::Reverse: return "R";
        case Gear::Neutral: return "N";
        case Gear::First: return "1";
        case Gear::Second: return "2";
        case Gear::Third: return "3";
        case Gear::Fourth: return "4";
        case Gear::Fifth: return "5";
        default: return "?";
    }
}

} // namespace mt
