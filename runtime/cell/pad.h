#ifndef HOMEBREW_CELL_PAD_H
#define HOMEBREW_CELL_PAD_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define HB_PAD_RECORD_BYTES 132u
#define HB_PAD_INVALID UINT32_C(0x80121102)
#define HB_PAD_NO_DEVICE UINT32_C(0x80121107)
typedef struct { uint8_t digital1, digital2, right_x, right_y, left_x, left_y; } HbPadSample;
typedef struct { bool reported; HbPadSample last; } HbPadPort;
/* Zero-initialize one record per port. Supply a snapshot or NULL when disconnected.
 * Returns a guest-format CellPadData record for the normal 8-halfword mode.
 * Caller supplies a validated host buffer, not a guest address. */
uint32_t hb_cell_pad_poll(HbPadPort *port, const HbPadSample *sample, uint8_t *dest, size_t capacity);
#endif
