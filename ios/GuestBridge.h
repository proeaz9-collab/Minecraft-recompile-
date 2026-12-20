#ifndef HB_GUEST_BRIDGE_H
#define HB_GUEST_BRIDGE_H
#include <stdbool.h>
#include <stdint.h>
#include "ppu.h"
#include "rofs.h"
#include "ppu_pad.h"
#include "RSXScene.h"
#include "RSXQueue.h"
#include "GuestAudio.h"

/* Project-local homebrew ABI; never PlayStation LV2 or a Cell library ABI. */
enum { HB_SC_INPUT=0x4840, HB_SC_CLEAR=0x4841, HB_SC_TONE=0x4842, HB_SC_MENU=0x4843, HB_SC_SCENE=0x4844, HB_SC_PRESENT=0x4845, HB_SC_RSX_FIFO=0x4846, HB_SC_QUEUE_BIND=0x4847, HB_SC_SPU_JOB=0x4848 };
typedef struct {
    uint32_t argb;
    bool has_clear;
    bool wants_tone;
    HbAudioBlock pcm;
    bool has_menu;
    uint8_t menu_row;
    bool menu_activated;
    bool has_scene;
    HBScene scene;
    HBScanout scanout;
} HBGuestEffects;

/* Unified touch/controller snapshot, unsigned 8-bit X/Y and press edge. */
uint32_t hb_guest_input(float x, float y, bool activated);
/* Host axes are [-1,1], Y upward. Produce normal PS3 axes, Y downward. */
HbPadSample hb_guest_gamepad(uint8_t digital1,uint8_t digital2,float lx,float ly,float rx,float ry);
/* App uses one bounded machine per view, initially {0}. A present syscall
 * publishes a finished frame and suspends at the next instruction. A normal
 * subroutine return restarts legacy one-shot guests on their next input.
 * Faults / exhausted frame budgets publish nothing and latch until reset. */
typedef struct { PpuSession guest; CellFs files; HbPadService pad; HbAudioService audio; HBRSXQueue queue; int failure; } HBGuestMachine;
int hb_machine_frame(HBGuestMachine *machine,uint64_t budget,uint32_t input,uint64_t *result,HBGuestEffects *effects);
void hb_machine_reset(HBGuestMachine *machine);
/* Explicitly connected (sample) or disconnected (NULL) port 0. The legacy
 * pointer/activation snapshot remains independent of public sys_io data. */
int hb_machine_frame_with_pad(HBGuestMachine *machine,uint64_t budget,uint32_t input,
                              const HbPadSample *sample,uint64_t *result,HBGuestEffects *effects);
/* Calls the AOT guest with fresh memory. Effects and result update only on success. */
int hb_guest_tick(uint64_t budget, uint32_t input, uint64_t *result, HBGuestEffects *effects);
#endif
