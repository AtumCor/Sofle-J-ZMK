#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "config.h"
#include "frames.h"

enum scene { KL_WAKE, TOILET, BLINK, HAT, SCRATCH, TAIL, KL_TYPE, KL_LOST, PARTY,
             KL_SLEEPING, POET, AMON, AUDREY, FOOL, KL_FAST, KL_EMBLEM };
struct player {
    uint32_t due;
    enum scene scene;
    uint8_t frame;
    bool booted, usb, pending, celebrating, started, first_idle;
};

static enum scene idle_scene(unsigned roll) {
    static const uint8_t weights[] = K_IDLE_WEIGHTS;
    for (unsigned i = 0; i < sizeof(weights); i++) {
        if (roll < weights[i]) return TOILET + i;
        roll -= weights[i];
    }
    return TOILET;
}

// All deadlines are relative to uptime, including across a 32-bit wrap.
static int play(struct player *p, uint32_t now, uint32_t word, bool linked,
                bool low, unsigned roll) {
    bool usb = linked && (word & K_USB);
    if (usb && !p->usb) p->pending = true;
    if (!usb) p->pending = p->celebrating = false;
    p->usb = usb;
    bool elapsed = !p->started || (int32_t)(now - p->due) >= 0;
    bool end = elapsed && p->started && p->scene != KL_EMBLEM &&
               p->frame + 1 >= clips[p->scene].count;
    if (end && p->scene == KL_WAKE) p->booted = true;
    if (end && p->scene == PARTY) p->celebrating = false;
    unsigned layer = word & 15;
    enum scene next;
    if (word & K_EMBLEM) {
        p->booted = true;
        p->pending = p->celebrating = false;
        next = KL_EMBLEM;
    } else if (!p->booted) {
        next = KL_WAKE;
    } else if (!linked || !(word & K_HOST)) {
        next = KL_LOST;
    } else if (p->pending || p->celebrating) {
        p->pending = false;
        p->celebrating = true;
        next = PARTY;
    } else if (word & K_ASLEEP) {
        next = KL_SLEEPING;
    } else if (layer >= 1 && layer <= 4) {
        next = POET + layer - 1;
    } else if (word & K_TYPING) {
        next = (word >> K_WPM_SHIFT) >= K_FAST_WPM ? KL_FAST : KL_TYPE;
    } else if (!p->first_idle) {
        p->first_idle = true;
        next = TOILET;
    } else if (p->scene >= TOILET && p->scene <= TAIL && !end) {
        next = p->scene;
    } else {
        next = idle_scene(roll % 100);
    }
    if (!p->started || next != p->scene) {
        p->scene = next;
        p->started = true;
        p->frame = 0;
    } else if (!elapsed || next == KL_EMBLEM) {
        return -1;
    } else {
        p->frame = end ? 0 : p->frame + 1;
    }
    if (next == KL_EMBLEM) return -2;
    uint32_t delay = clips[next].ms[p->frame];
    if (low && next != KL_WAKE && next != PARTY && delay < 1500) delay = 1500;
    p->due = now + delay;
    return clips[next].ids[p->frame];
}
