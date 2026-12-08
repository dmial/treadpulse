// The onboard speaker (I2S amplifier): tunes play from a task of their own, so
// neither a beep nor a celebration holds up loop(), the screen or Bluetooth,
// and a tune keeps its pace while loop() waits on a Bluetooth connect.
#pragma once

#include "synth.h"

class Sound {
   public:
    // The speaker and the task. After touch::begin(): both use one pin (board.h).
    bool begin();
    // Starts `tune` now, ending whatever plays (a celebration).
    void play(const synth::Tune& tune);
    // Adds `tune` over whatever plays (a beep during a celebration).
    void add(const synth::Tune& tune);
    // Ends whatever plays.
    void stop();

   private:
    static void task(void* self);
    void run();
};
