// LVGL's memory on the board, in PSRAM (include/lv_conf.h picks this file).
//
// With plain malloc every block under 4 KB (CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL)
// lands in internal RAM, and each widget, style and label text is such a
// block: building the pages took 64 KB of it. Internal RAM is what Wi-Fi and
// Bluetooth need: with Bluetooth running, Wi-Fi left under 18 KB, and every
// upload broke off a few KB into the file ("send payload failed"). The panel's
// stripe buffers stay in internal RAM (display.cpp).
#include "lvgl.h"

#if LV_USE_STDLIB_MALLOC == LV_STDLIB_CUSTOM

#include <esp_heap_caps.h>
#include <stdlib.h>

#define LV_PSRAM_CAPS (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

void lv_mem_init(void) {}

void lv_mem_deinit(void) {}

lv_mem_pool_t lv_mem_add_pool(void* mem, size_t bytes) {
    LV_UNUSED(mem);
    LV_UNUSED(bytes);
    return NULL;
}

void lv_mem_remove_pool(lv_mem_pool_t pool) { LV_UNUSED(pool); }

// Internal RAM only when PSRAM is out: better a slow widget than none.
void* lv_malloc_core(size_t size) {
    void* p = heap_caps_malloc(size, LV_PSRAM_CAPS);
    return p ? p : malloc(size);
}

void* lv_realloc_core(void* p, size_t new_size) {
    void* q = heap_caps_realloc(p, new_size, LV_PSRAM_CAPS);
    return q ? q : realloc(p, new_size);
}

// free() takes a block from any heap.
void lv_free_core(void* p) { free(p); }

void lv_mem_monitor_core(lv_mem_monitor_t* mon_p) { LV_UNUSED(mon_p); }

lv_result_t lv_mem_test_core(void) { return LV_RESULT_OK; }

#endif
