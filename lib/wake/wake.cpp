#include "wake.h"

namespace wake {

void WakeStart::tap(std::optional<int> mode, uint32_t nowMs, Actions& a) {
    mode_ = mode;
    if (active_) return;  // waking already: only the choice changes
    active_ = true;
    tapMs_ = nowMs;
    radioStartMs_.reset();
    a.radioPlay(false);
}

void WakeStart::cancel(bool linkReady, Actions& a) {
    if (!active_) return;
    active_ = false;
    if (radioStartMs_ && !linkReady) a.radioStop();
}

void WakeStart::loop(uint32_t nowMs, bool linkReady, bool beltMoving, Actions& a) {
    if (!active_) return;
    if (!linkReady) {
        if (nowMs - tapMs_ >= kGiveUpMs) {
            active_ = false;
            a.gaveUp();
            return;
        }
        if (!radioStartMs_ && nowMs - tapMs_ >= kRadioStartAfterMs) {
            radioStartMs_ = nowMs;
            a.radioPlay(true);
        }
        return;
    }
    // A radio start may still be counting down: a start over Bluetooth waits.
    if (!beltMoving && radioStartMs_ && nowMs - *radioStartMs_ < kRadioStartTakesMs) return;
    active_ = false;
    a.overBluetooth(mode_, beltMoving);
}

}  // namespace wake
