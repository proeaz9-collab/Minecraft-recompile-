#ifndef HB_GUEST_BRIDGE_H
#define HB_GUEST_BRIDGE_H
#include <stdbool.h>
#include <stdint.h>
#include "ppu.h"
#include "RSXScene.h"

/* Project-local homebrew ABI; never PlayStation LV2 or a Cell library ABI. */
enum { HB_SC_INPUT=0x4840, HB_SC_CLEAR=0x4841, HB_SC_TONE=0x4842, HB_SC_MENU=0x4843, HB_SC_SCENE=0x4844 };
typedef struct {
    uint32_t argb;
    bool has_clear;
    bool wants_tone;
    bool has_menu;
    uint8_t menu_row;
    bool menu_activated;
    bool has_scene;
    HBScene scene;
} HBGuestEffects;

/* Unified touch/controller snapshot, unsigned 8-bit X/Y and press edge. */
uint32_t hb_guest_input(float x, float y, bool activated);
/* Calls the AOT guest with fresh memory. Effects and result update only on success. */
int hb_guest_tick(uint64_t budget, uint32_t input, uint64_t *result, HBGuestEffects *effects);
#endif
