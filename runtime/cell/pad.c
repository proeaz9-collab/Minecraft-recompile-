#include "pad.h"
#include <string.h>

uint32_t hb_cell_pad_poll(HbPadPort *port, const HbPadSample *s, uint8_t *dst, size_t size) {
    if (!port || !dst || size < HB_PAD_RECORD_BYTES) return HB_PAD_INVALID;
    if (!s) { port->reported = false; return HB_PAD_NO_DEVICE; }
    const bool same = port->reported && port->last.digital1 == s->digital1 &&
        port->last.digital2 == s->digital2 && port->last.right_x == s->right_x &&
        port->last.right_y == s->right_y && port->last.left_x == s->left_x &&
        port->last.left_y == s->left_y;
    if (same) { memset(dst, 0, 4); return 0; }
    memset(dst,0,HB_PAD_RECORD_BYTES);
    dst[3] = 8;       /* big-endian signed report length, in button entries */
    dst[7] = 0x74;    /* standard pad ID + 4 pairs */
    dst[9] = s->digital1; dst[11] = s->digital2;
    dst[13] = s->right_x; dst[15] = s->right_y;
    dst[17] = s->left_x; dst[19] = s->left_y;
    port->last = *s; port->reported = true;
    return 0;
}
