#include "../src/Transmission.h"

#include <cassert>
#include <cmath>

int main() {
    mt::Transmission box;

    assert(box.CurrentGear() == mt::Gear::Neutral);
    assert(box.ShiftUp() == mt::ShiftResult::Changed);
    assert(box.CurrentGear() == mt::Gear::First);

    box.ShiftUp();
    box.ShiftUp();
    box.ShiftUp();
    box.ShiftUp();
    assert(box.CurrentGear() == mt::Gear::Fifth);
    assert(box.ShiftUp() == mt::ShiftResult::AlreadyAtLimit);

    assert(box.ShiftDown(30.0f) == mt::ShiftResult::Changed);
    assert(box.CurrentGear() == mt::Gear::Fourth);

    box.Reset();
    assert(box.ShiftDown(4.0f) == mt::ShiftResult::ReverseBlocked);
    assert(box.CurrentGear() == mt::Gear::Neutral);

    assert(box.ShiftDown(0.0f) == mt::ShiftResult::Changed);
    assert(box.CurrentGear() == mt::Gear::Reverse);
    assert(box.ShiftUp() == mt::ShiftResult::Changed);
    assert(box.CurrentGear() == mt::Gear::Neutral);

    box.Reset();
    assert(box.ShiftDown(std::nanf("")) == mt::ShiftResult::ReverseBlocked);
    return 0;
}
