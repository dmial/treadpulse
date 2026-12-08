#include "sound.h"

#include <Arduino.h>
#include <ESP_I2S.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <cstring>

#include "board.h"
#include "board_log.h"

namespace {

I2SClass i2s;
synth::Synth synthesizer;  // shared with the task: under `lock`
SemaphoreHandle_t lock = nullptr;
TaskHandle_t player = nullptr;

constexpr size_t kChunk = 256;  // 16 ms of sound a write
// Silence written after a tune, through every DMA buffer: otherwise the last
// of the tune repeats.
constexpr int kSilenceChunks = 8;
// On loop()'s core, just above it: a chunk takes well under a millisecond to
// mix, and the task sleeps on the speaker's DMA the rest of the time.
constexpr UBaseType_t kPriority = 2;
constexpr BaseType_t kCore = 1;
constexpr uint32_t kStackBytes = 4096;

}  // namespace

bool Sound::begin() {
    i2s.setPins(board::kI2sBclk, board::kI2sLrclk, board::kI2sData);
    if (!i2s.begin(I2S_MODE_STD, synth::kSampleRate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO)) {
        boardlog::println("[sound] I2S init failed");
        return false;
    }
    lock = xSemaphoreCreateMutex();
    if (!lock || xTaskCreatePinnedToCore(task, "sound", kStackBytes, this, kPriority, &player, kCore) != pdPASS) {
        boardlog::println("[sound] no task");
        player = nullptr;
        return false;
    }
    return true;
}

void Sound::play(const synth::Tune& tune) {
    if (!player) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    synthesizer.play(tune);
    xSemaphoreGive(lock);
    xTaskNotifyGive(player);
}

void Sound::add(const synth::Tune& tune) {
    if (!player) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    synthesizer.add(tune);
    xSemaphoreGive(lock);
    xTaskNotifyGive(player);
}

void Sound::stop() {
    if (!player) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    synthesizer.stop();
    xSemaphoreGive(lock);
}

void Sound::task(void* self) { static_cast<Sound*>(self)->run(); }

void Sound::run() {
    static int16_t buf[kChunk];
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        for (;;) {
            xSemaphoreTake(lock, portMAX_DELAY);
            const bool more = synthesizer.playing();
            if (more) synthesizer.render(buf, kChunk);
            xSemaphoreGive(lock);
            if (!more) break;
            i2s.write(reinterpret_cast<const uint8_t*>(buf), sizeof(buf));
        }
        std::memset(buf, 0, sizeof(buf));
        for (int i = 0; i < kSilenceChunks; ++i) i2s.write(reinterpret_cast<const uint8_t*>(buf), sizeof(buf));
    }
}
