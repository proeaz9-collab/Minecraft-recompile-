#include "spu.h"
#include <stdlib.h>
#include <string.h>

enum { OUT_MBOX = 28, IN_MBOX = 29, PC_MASK = SPU_LS_SIZE - 4, Q_MASK = SPU_LS_SIZE - 16 };
enum { EVENT_STATUS = 0, EVENT_WR_MASK = 1, EVENT_ACK = 2, EVENT_RD_MASK = 11,
       EVENT_DMA_TAG = 0x01, EVENT_LIST_STALL = 0x02, EVENT_IN_MBOX = 0x10 };
enum {
    MFC_RD_TAG_MASK = 12, MFC_LSA = 16, MFC_EAH, MFC_EAL, MFC_SIZE, MFC_TAG_ID,
    MFC_CMD, MFC_WR_TAG_MASK, MFC_WR_TAG_UPDATE, MFC_RD_TAG_STAT,
    MFC_RD_LIST_STALL, MFC_WR_LIST_ACK
};
enum {
    MFC_PUT = 0x20, MFC_PUTB, MFC_PUTF, MFC_GET = 0x40, MFC_GETB, MFC_GETF,
    MFC_PUTL = 0x24, MFC_PUTLB, MFC_PUTLF,
    MFC_GETL = 0x44, MFC_GETLB, MFC_GETLF,
    MFC_BARRIER = 0xc0, MFC_EIEIO = 0xc8, MFC_SYNC = 0xcc, MFC_MAX_SIZE = 16 * 1024
};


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
static void local_quad(Spu *s,unsigned reg,uint32_t address,bool load) {
    const uint32_t aligned = address & Q_MASK;
    for (unsigned word = 0; word < 4; word++) {
        uint8_t *bytes = s->ls + aligned + word * 4u;
        if (load) s->reg[reg][word] = read_be(bytes);
        else write_be(bytes,s->reg[reg][word]);
    }
}
static uint32_t reg_byte(const uint32_t reg[4], unsigned index) {
    return (reg[index / 4u] >> (24u - 8u * (index % 4u))) & 255u;
}
static void shuffle_bytes(uint32_t dst[4], const uint32_t left[4],
                          const uint32_t right[4], const uint32_t select[4]) {
    uint32_t result[4] = {0,0,0,0};
    for (unsigned index = 0; index < 16; index++) {
        const uint32_t op = reg_byte(select,index);
        uint32_t value;
        switch (op >> 5) {
            case 4: case 5: value = 0; break;
            case 6: value = 255; break;
            case 7: value = 128; break;
            default: value = reg_byte(op & 16u ? right : left,op & 15u); break;
        }
        result[index / 4u] = (result[index / 4u] << 8) | value;
    }
    /* Unlike selb, an output byte can need input from any other word. */
    memcpy(dst,result,sizeof result);
}
static void insertion_control(uint32_t dst[4], uint32_t address, unsigned width) {
    const unsigned first = address & (16u - width);
    const unsigned value_first = width < 4u ? 4u - width : 0u;
    for (unsigned k = 0; k < 4; k++) {
        uint32_t word = 0;
        for (unsigned j = 0; j < 4; j++) {
            const unsigned index = 4u * k + j;
            const unsigned control = index >= first && index < first + width
                ? value_first + index - first : 16u + index;
            word = (word << 8) | control;
        }
        dst[k] = word;
    }
}
static bool mfc_transfer_shape(uint32_t lsa, uint64_t ea, uint32_t len) {
    if (!len || len > MFC_MAX_SIZE || lsa >= SPU_LS_SIZE || len > SPU_LS_SIZE - lsa)
        return false;
    const uint32_t alignment = len < 16 ? len : 16;
    if (len < 16 ? (len & (len - 1)) : (len & 15)) return false;
    return !((ea | lsa) & (alignment - 1)) && !((ea ^ lsa) & 15) &&
           ea <= UINT64_MAX - (len - 1);
}

typedef struct { uint64_t ea; uint32_t lsa, len, next; bool stall; } MfcListItem;
static SpuResult mfc_list_item(const uint8_t *descriptor,uint32_t eah,uint32_t cursor,MfcListItem *entry) {
    const uint32_t header = read_be(descriptor);
    if (header & UINT32_C(0x7fff8000)) return SPU_BAD_DMA;
    entry->stall = (header >> 31) != 0;
    entry->len = header & 0x7fffu;
    entry->ea = ((uint64_t)eah << 32) | read_be(descriptor + 4);
    entry->lsa = cursor + (entry->len < 16 ? (uint32_t)(entry->ea & 15u) : 0);
    if (!mfc_transfer_shape(entry->lsa,entry->ea,entry->len)) return SPU_BAD_DMA;
    entry->next = (entry->lsa + entry->len + 15u) & ~15u;
    return SPU_CONTINUE;
}

static SpuResult mfc_validate_list(const Spu *s,uint32_t *end_cursor,bool *stalls) {
    const SpuMfc *m = &s->mfc;
    if (m->tag >= 32 || (m->lsa & 15u) || m->lsa >= SPU_LS_SIZE ||
        !m->size || m->size > SPU_DMA_LIST_BYTES || (m->size & 7u) ||
        (m->eal & 7u) || m->eal >= SPU_LS_SIZE || m->size > SPU_LS_SIZE - m->eal)
        return SPU_BAD_DMA;
    const uint32_t end = m->eal + m->size;
    uint32_t cursor = m->lsa;
    MfcListItem entry;
    if (stalls) *stalls = false;
    for (uint32_t at = m->eal; at < end; at += 8) {
        const SpuResult result = mfc_list_item(s->ls + at,m->eah,cursor,&entry);
        if (result != SPU_CONTINUE) return result;
        if (entry.stall && at + 8u < end) {
            if (!stalls || !m->allow_read_resume) return SPU_UNSUPPORTED_DMA;
            *stalls = true;
        }
        cursor = entry.next;
    }
    /* Keep the descriptor table separate from the local data window. */
    if (m->lsa < end && m->eal < cursor) return SPU_BAD_DMA;
    if (end_cursor) *end_cursor = cursor;
    return SPU_CONTINUE;
}

static void post_event(Spu *s,uint32_t bit);
static void mfc_check_tag_query(Spu *s);
static SpuResult mfc_resume_read_list(Spu *s) {
    SpuMfc *m = &s->mfc;
    SpuDmaReadResume *list = &m->read_resume;
    while (list->at < list->size) {
        MfcListItem entry;
        const SpuResult result=mfc_list_item(list->items + list->at,list->eah,list->cursor,&entry);
        if (result != SPU_CONTINUE) { list->active=false; return result; }
        uint8_t *src=m->resolve(m->context,entry.ea,entry.len,false);
        if (!src) { list->active=false; return SPU_BAD_DMA; }
        memmove(s->ls + entry.lsa,src,entry.len);
        list->cursor=entry.next;
        list->at+=8;
        if (entry.stall && list->at < list->size) {
            if (!m->list_notify) post_event(s,EVENT_LIST_STALL);
            m->list_notify |= UINT32_C(1) << list->tag;
            return SPU_CONTINUE;
        }
    }
    list->active=false;
    mfc_check_tag_query(s);
    return SPU_CONTINUE;
}

static SpuResult mfc_get_list(Spu *s) {
    SpuMfc *m = &s->mfc;
    if (!m->resolve) return SPU_BAD_DMA;
    uint32_t end_cursor;
    bool stalls;
    SpuResult result = mfc_validate_list(s,&end_cursor,&stalls);
    if (result != SPU_CONTINUE) return result;
    if (stalls) {
        SpuDmaReadResume *list=&m->read_resume;
        memcpy(list->items,s->ls+m->eal,m->size);
        list->at=0;list->size=m->size;list->cursor=m->lsa;
        list->eah=m->eah;list->tag=m->tag;list->active=true;
        return mfc_resume_read_list(s);
    }
    const uint32_t span = end_cursor - m->lsa;
    uint8_t *stage = malloc(span);
    if (!stage) return SPU_BAD_DMA;
    memcpy(stage,s->ls + m->lsa,span);
    uint32_t cursor = m->lsa;
    MfcListItem entry;
    for (uint32_t at = m->eal; at < m->eal + m->size; at += 8) {
        result = mfc_list_item(s->ls + at,m->eah,cursor,&entry);
        if (result != SPU_CONTINUE) break;
        uint8_t *main_mem = m->resolve(m->context,entry.ea,entry.len,false);
        if (!main_mem) { result = SPU_BAD_DMA; break; }
        /* A cooperative host may return the same read scratch each time. */
        memcpy(stage + (entry.lsa - m->lsa),main_mem,entry.len);
        cursor = entry.next;
    }
    if (result == SPU_CONTINUE) memcpy(s->ls + m->lsa,stage,span);
    free(stage);
    return result;
}

static SpuResult mfc_put_list(Spu *s) {
    const SpuMfc *m = &s->mfc;
    if (!m->write_list) return SPU_UNSUPPORTED_DMA;
    SpuResult result = mfc_validate_list(s,NULL,NULL);
    if (result != SPU_CONTINUE) return result;
    const uint32_t count = m->size / 8u;
    SpuDmaWrite *writes = malloc(count * sizeof *writes);
    if (!writes) return SPU_BAD_DMA;
    uint32_t cursor = m->lsa;
    for (uint32_t i = 0; i < count; i++) {
        MfcListItem entry;
        result = mfc_list_item(s->ls + m->eal + i * 8u,m->eah,cursor,&entry);
        if (result != SPU_CONTINUE) break;
        writes[i] = (SpuDmaWrite){entry.ea,s->ls + entry.lsa,entry.len};
        cursor = entry.next;
    }
    if (result == SPU_CONTINUE && !m->write_list(m->context,writes,count)) result = SPU_BAD_DMA;
    free(writes);
    return result;
}

static SpuResult mfc_execute(Spu *s, uint32_t cmd) {
    SpuMfc *m = &s->mfc;
    if (m->read_resume.active) return SPU_UNSUPPORTED_DMA; /* no parallel commands in this profile */
    bool put;
    switch (cmd) {
        case MFC_PUT: case MFC_PUTB: case MFC_PUTF: put = true; break;
        case MFC_GET: case MFC_GETB: case MFC_GETF: put = false; break;
        case MFC_PUTL: case MFC_PUTLB: case MFC_PUTLF: return mfc_put_list(s);
        case MFC_GETL: case MFC_GETLB: case MFC_GETLF: return mfc_get_list(s);
        case MFC_BARRIER: case MFC_EIEIO: case MFC_SYNC:
            /* The cooperative queue is already drained. These are ordering
             * commands, not memory transfers or tag-status requests. */
            return m->tag < 32 ? SPU_CONTINUE : SPU_BAD_DMA;
        default: return SPU_UNSUPPORTED_DMA;
    }
    const uint64_t ea = ((uint64_t)m->eah << 32) | m->eal;
    const uint32_t len = m->size;
    if (m->tag >= 32 || !m->resolve || !mfc_transfer_shape(m->lsa,ea,len)) return SPU_BAD_DMA;
    uint8_t *main_mem = m->resolve(m->context, ea, len, put);
    if (!main_mem) return SPU_BAD_DMA;
    uint8_t *local = s->ls + m->lsa;
    if (put) memmove(main_mem, local, len);
    else memmove(local, main_mem, len);
    return SPU_CONTINUE;
}

static void post_event(Spu *s,uint32_t bit) {
    if (!(s->events_pending & bit) && (s->event_mask & bit)) s->event_ready = true;
    s->events_pending |= bit;
}

static uint32_t mfc_complete_tags(const SpuMfc *m) {
    return m->mask & ~(m->read_resume.active ? (UINT32_C(1) << m->read_resume.tag) : 0);
}
static void mfc_report(Spu *s,uint32_t complete) {
    SpuMfc *m = &s->mfc;
    /* Read-tag-status holds one snapshot until read or a newer reply arrives. */
    m->tag_status = complete;
    if (!m->tag_ready) post_event(s,EVENT_DMA_TAG);
    m->tag_ready = true;
    m->wait_any = false;
    m->wait_all = false;
}
static void mfc_check_tag_query(Spu *s) {
    SpuMfc *m = &s->mfc;
    const uint32_t complete=mfc_complete_tags(m);
    if ((m->wait_any && complete) || (m->wait_all && complete==m->mask)) mfc_report(s,complete);
}
static SpuResult mfc_write(Spu *s, unsigned ch, uint32_t v) {
    SpuMfc *m = &s->mfc;
    switch (ch) {
        case MFC_LSA: m->lsa = v; break;
        case MFC_EAH: m->eah = v; break;
        case MFC_EAL: m->eal = v; break;
        case MFC_SIZE: m->size = v; break;
        case MFC_TAG_ID: m->tag = v; break;
        case MFC_CMD: return mfc_execute(s, v);
        case MFC_WR_TAG_MASK:
            m->mask = v;
            mfc_check_tag_query(s);
            break;
        case MFC_WR_TAG_UPDATE:
            if (v > 2) return SPU_BAD_DMA;
            if (m->wait_any || m->wait_all) return SPU_WAIT_TAG;
            if (!v) mfc_report(s,mfc_complete_tags(m));
            else {
                m->wait_any=v==1;
                m->wait_all=v==2;
                mfc_check_tag_query(s);
            }
            break;
        case MFC_WR_LIST_ACK:
            if (v >= 32) return SPU_BAD_DMA;
            if (m->read_resume.active && v == m->read_resume.tag) return mfc_resume_read_list(s);
            break;
        default: return SPU_BAD_CHANNEL;
    }
    return SPU_CONTINUE;
}
static SpuResult channel_read(Spu *s, unsigned ch, uint32_t *out) {
    switch (ch) {
        case EVENT_STATUS:
            if (!s->event_ready) return SPU_WAIT_EVENT;
            *out = s->events_pending & s->event_mask;
            s->event_ready = false;
            return SPU_CONTINUE;
        case EVENT_RD_MASK:
            *out = s->event_mask;
            return SPU_CONTINUE;
        case IN_MBOX:
            if (!s->in_used) return SPU_WAIT_INPUT;
            *out = s->in[s->in_head];
            s->in_head = (s->in_head + 1) % SPU_IN_CAPACITY;
            s->in_used--;
            return SPU_CONTINUE;
        case MFC_RD_TAG_STAT:
            if (!s->mfc.tag_ready) return SPU_WAIT_TAG;
            *out = s->mfc.tag_status;
            s->mfc.tag_ready = false;
            return SPU_CONTINUE;
        case MFC_RD_TAG_MASK:
            *out = s->mfc.mask;
            return SPU_CONTINUE;
        case MFC_RD_LIST_STALL:
            if (!s->mfc.list_notify) return SPU_WAIT_LIST;
            *out = s->mfc.list_notify;
            s->mfc.list_notify=0;
            return SPU_CONTINUE;
        default: return SPU_BAD_CHANNEL;
    }
}
static SpuResult channel_write(Spu *s,unsigned ch,uint32_t value) {
    switch (ch) {
        case EVENT_WR_MASK:
            s->event_mask = value;
            if (s->events_pending & s->event_mask) s->event_ready = true;
            return SPU_CONTINUE;
        case EVENT_ACK:
            s->events_pending &= ~value;
            if (s->events_pending & s->event_mask) s->event_ready = true;
            return SPU_CONTINUE;
        case OUT_MBOX:
            if (s->out_full) return SPU_WAIT_OUTPUT;
            s->out = value; s->out_full = true;
            return SPU_CONTINUE;
        default:
            return mfc_write(s,ch,value);
    }
}
static SpuResult channel_count(const Spu *s, unsigned ch, uint32_t *out) {
    switch (ch) {
        case EVENT_STATUS: *out = s->event_ready; break;
        case EVENT_WR_MASK: case EVENT_ACK: case EVENT_RD_MASK: *out = 1; break;
        case IN_MBOX: *out = s->in_used; break;
        case OUT_MBOX: *out = !s->out_full; break;
        case MFC_RD_TAG_STAT: *out = s->mfc.tag_ready; break;
        case MFC_CMD: *out = s->mfc.read_resume.active ? 0 : 16; break;
        case MFC_RD_LIST_STALL: *out = s->mfc.list_notify != 0; break;
        case MFC_WR_TAG_UPDATE: *out = !s->mfc.wait_any && !s->mfc.wait_all; break;
        case MFC_RD_TAG_MASK: case MFC_LSA: case MFC_EAH: case MFC_EAL:
        case MFC_SIZE: case MFC_TAG_ID: case MFC_WR_TAG_MASK:
        case MFC_WR_LIST_ACK: *out = 1; break;
        default: return SPU_BAD_CHANNEL;
    }
    return SPU_CONTINUE;
}
void spu_reset(Spu *s) { memset(s, 0, sizeof *s); }
void spu_attach_dma(Spu *s, SpuDmaResolve resolve, void *context) {
    spu_attach_dma_with_list(s,resolve,NULL,context);
}
void spu_attach_dma_with_list(Spu *s, SpuDmaResolve resolve, SpuDmaWriteList write_list, void *context) {
    s->mfc.resolve = resolve;
    s->mfc.write_list = write_list;
    s->mfc.context = context;
}
void spu_enable_cooperative_list_resume(Spu *s) { s->mfc.allow_read_resume=true; }
bool spu_has_pending_dma(const Spu *s) { return s->mfc.read_resume.active; }
bool spu_load(Spu *s, uint32_t addr, const void *p, size_t n) {
    if (addr > SPU_LS_SIZE || n > SPU_LS_SIZE - addr || (n && !p)) return false;
    if (n) memmove(s->ls + addr, p, n);
    return true;
}
bool spu_send(Spu *s, uint32_t x) {
    if (s->in_used == SPU_IN_CAPACITY) return false;
    if (!s->in_used) post_event(s,EVENT_IN_MBOX);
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
    } else if ((op & ~3u) == 0x194) {
        /* fsmbi: immediate bit 15 controls byte 0 of the preferred word. */
        for (k = 0; k < 4; k++) {
            uint32_t word = 0;
            for (unsigned j = 0; j < 4; j++) {
                word = (word << 8) | ((i16 >> (15u - 4u * k - j)) & 1u ? 255u : 0u);
            }
            s->reg[t][k] = word;
        }
    } else if ((w >> 28) == 8) {
        /* selb has a distinct four-register format, with RT above RB. */
        const unsigned dst = (w >> 21) & 127u;
        for (k = 0; k < 4; k++) {
            const uint32_t select = s->reg[t][k];
            s->reg[dst][k] = (s->reg[a][k] & ~select) | (s->reg[b][k] & select);
        }
    } else if ((w >> 28) == 11) {
        /* shufb: four registers, with the destination above RB. */
        const unsigned dst = (w >> 21) & 127u;
        shuffle_bytes(s->reg[dst],s->reg[a],s->reg[b],s->reg[t]);
    } else if ((op & ~3u) == 0x1d4 || (op & ~3u) == 0x1f4) {
        /* cbx/chx/cwx/cdx and cbd/chd/cwd/cdd form shufb controls only. */
        const uint32_t addr = s->reg[a][0] +
            ((op & 0x20u) ? sx(b,7) : s->reg[b][0]);
        insertion_control(s->reg[t],addr,1u << (op & 3u));
    } else if ((op & ~7u) == 0xe0) {
        for (k = 0; k < 4; k++) s->reg[t][k] = s->reg[a][k] + i10;
    } else if ((op & ~7u) == 0x1a0 || (op & ~7u) == 0x120) {
        local_quad(s,t,s->reg[a][0] + i10 * 16u,(op & ~7u) == 0x1a0);
    } else if (op == 0x1c4 || op == 0x144) {
        /* lqx/stqx: read both address registers before a possibly aliased load. */
        local_quad(s,t,s->reg[a][0] + s->reg[b][0],op == 0x1c4);
    } else if ((op & ~3u) == 0x184 || (op & ~3u) == 0x104 ||
               (op & ~3u) == 0x19c || (op & ~3u) == 0x11c) {
        /* lqa/stqa/lqr/stqr: signed word displacement from zero or current PC. */
        const unsigned kind = op & ~3u;
        const uint32_t base = kind == 0x19c || kind == 0x11c ? s->pc : 0;
        local_quad(s,t,base + (sx(i16,16) << 2),kind == 0x184 || kind == 0x19c);
    } else if ((op & ~3u) == 0x198 || (op & ~3u) == 0x188) {
        /* brsl / brasl: links hold the following PC in the preferred word. */
        const uint32_t target = ((op & ~3u) == 0x198 ? s->pc : 0) + (sx(i16,16) << 2);
        scalar(s->reg[t],next);
        next = target & PC_MASK;
    } else if ((op == 0x1a8 || op == 0x1a9) && b == 0 && (op == 0x1a9 || t == 0)) {
        /* Canonical no-interrupt bi / bisl. Read RA before overwriting RT. */
        const uint32_t target = s->reg[a][0] & PC_MASK;
        if (op == 0x1a9) scalar(s->reg[t],next);
        next = target;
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
        uint32_t value;
        SpuResult result = channel_read(s, a, &value);
        if (result != SPU_CONTINUE) return result;
        scalar(s->reg[t], value);
    } else if (op == 0x10d && b == 0) {
        SpuResult result = channel_write(s,a,s->reg[t][0]);
        if (result != SPU_CONTINUE) return result;
    } else if (op == 0xf && b == 0) {
        uint32_t value;
        SpuResult result = channel_count(s, a, &value);
        if (result != SPU_CONTINUE) return result;
        scalar(s->reg[t], value);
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
