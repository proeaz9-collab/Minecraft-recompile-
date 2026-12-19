#include "spu.h"
#include <string.h>

enum { OUT_MBOX = 28, IN_MBOX = 29, PC_MASK = SPU_LS_SIZE - 4, Q_MASK = SPU_LS_SIZE - 16 };

static uint32_t read_be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static void write_be(uint8_t *p, uint32_t x) {
    p[0] = (uint8_t)(x >> 24); p[1] = (uint8_t)(x >> 16);
    p[2] = (uint8_t)(x >> 8); p[3] = (uint8_t)x;
}
static uint32_t sx(uint32_t i, unsigned bits) {
    uint32_t sign = 1u << (bits - 1);
    return (i ^ sign) - sign;
}
static void scalar(uint32_t dst[4], uint32_t x) {
    dst[0] = x; dst[1] = dst[2] = dst[3] = 0;
}
void spu_reset(Spu *s) { memset(s, 0, sizeof *s); }
bool spu_load(Spu *s, uint32_t addr, const void *p, size_t n) {
    if (addr > SPU_LS_SIZE || n > SPU_LS_SIZE - addr || (n && !p)) return false;
    if (n) memmove(s->ls + addr, p, n);
    return true;
}
bool spu_send(Spu *s, uint32_t x) {
    if (s->in_used == SPU_IN_CAPACITY) return false;
    s->in[(s->in_head + s->in_used) % SPU_IN_CAPACITY] = x;
    s->in_used++;
    return true;
}
bool spu_receive(Spu *s, uint32_t *x) {
    if (!s->out_full || !x) return false;
    *x = s->out;
    s->out_full = false;
    return true;
}
SpuResult spu_step(Spu *s) {
    if (s->stopped) return SPU_STOPPED;
    if ((s->pc & PC_MASK) != s->pc) return SPU_BAD_PC;
    uint32_t w = read_be(s->ls + s->pc), op = w >> 21;
    unsigned t = w & 127, a = (w >> 7) & 127, b = (w >> 14) & 127;
    uint32_t next = (s->pc + 4u) & PC_MASK;
    uint32_t i10 = sx((w >> 14) & 1023u, 10), i16 = (w >> 7) & 65535u;
    unsigned k;
    if ((w & 0xffffc000u) == 0) {
        s->stop_code = (uint16_t)(w & 16383u); s->stopped = true;
        s->pc = next;
        return SPU_STOPPED;
    }
    if ((op & ~3u) == 0x204 || (op & ~3u) == 0x208 || (op & ~3u) == 0x304) {
        for (k = 0; k < 4; k++) {
            if ((op & ~3u) == 0x204) s->reg[t][k] = sx(i16, 16);
            else if ((op & ~3u) == 0x208) s->reg[t][k] = i16 << 16;
            else s->reg[t][k] |= i16;
        }
    } else if ((op & ~7u) == 0xe0) {
        for (k = 0; k < 4; k++) s->reg[t][k] = s->reg[a][k] + i10;
    } else if ((op & ~7u) == 0x1a0 || (op & ~7u) == 0x120) {
        uint32_t address = (s->reg[a][0] + i10 * 16u) & Q_MASK;
        for (k = 0; k < 4; k++) {
            if ((op & ~7u) == 0x1a0) s->reg[t][k] = read_be(s->ls + address + k * 4u);
            else write_be(s->ls + address + k * 4u, s->reg[t][k]);
        }
    } else if ((op & ~3u) == 0x190 || (op & ~3u) == 0x100 || (op & ~3u) == 0x108) {
        bool take = (op & ~3u) == 0x190 ||
                    ((op & ~3u) == 0x100 ? s->reg[t][0] == 0 : s->reg[t][0] != 0);
        if (take) next = (s->pc + (sx(i16, 16) << 2)) & PC_MASK;
    } else if (op == 0xc0 || op == 0x40 || op == 0xc1 ||
               op == 0x41 || op == 0x241 || op == 0x3c0) {
        for (k = 0; k < 4; k++) {
            uint32_t x = s->reg[a][k], y = s->reg[b][k];
            switch (op) {
                case 0xc0: s->reg[t][k] = x + y; break;
                case 0x40: s->reg[t][k] = y - x; break;
                case 0xc1: s->reg[t][k] = x & y; break;
                case 0x41: s->reg[t][k] = x | y; break;
                case 0x241: s->reg[t][k] = x ^ y; break;
                default: s->reg[t][k] = x == y ? UINT32_MAX : 0;
            }
        }
    } else if (op == 0xd && b == 0) {
        if (a != IN_MBOX) return SPU_BAD_CHANNEL;
        if (!s->in_used) return SPU_WAIT_INPUT;
        scalar(s->reg[t], s->in[s->in_head]);
        s->in_head = (s->in_head + 1u) % SPU_IN_CAPACITY;
        s->in_used--;
    } else if (op == 0x10d && b == 0) {
        if (a != OUT_MBOX) return SPU_BAD_CHANNEL;
        if (s->out_full) return SPU_WAIT_OUTPUT;
        s->out = s->reg[t][0]; s->out_full = true;
    } else if (op == 0xf && b == 0) {
        if (a != IN_MBOX && a != OUT_MBOX) return SPU_BAD_CHANNEL;
        scalar(s->reg[t], a == IN_MBOX ? s->in_used : (uint32_t)!s->out_full);
    } else if (w == 0x00200000u || (w & ~127u) == 0x40200000u) {
        /* lnop or nop */
    } else {
        return SPU_BAD_OPCODE;
    }
    s->pc = next;
    return SPU_CONTINUE;
}
SpuResult spu_run(Spu *s, uint32_t max_instructions) {
    if (s->stopped) return SPU_STOPPED;
    while (max_instructions--) {
        SpuResult r = spu_step(s);
        if (r != SPU_CONTINUE) return r;
    }
    return SPU_BUDGET;
}
