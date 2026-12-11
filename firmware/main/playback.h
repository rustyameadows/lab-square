#pragma once
#include "seal.h"

enum { KEY_UP = 1u << 5, KEY_DOWN = 1u << 6, HOLD_US = 300000 };
typedef struct {
    int64_t last, changed, up_since;
    uint32_t phase;
    uint64_t mode_us;
    uint8_t candidate, pressed;
    SealMode mode;
    bool paused, held_up;
} Playback;

// The previous stable input governs the interval just elapsed. Shape and color
// clocks freeze together. Entering a mode restarts its colors at the current shape.
static inline bool playback_step(Playback *p, int64_t now, uint8_t raw) {
    uint8_t previous = p->pressed;
    bool was_held = p->held_up;
    if (!p->paused) {
        uint64_t elapsed = (uint64_t)(now - p->last);
        p->phase = (p->phase + elapsed * (was_held ? 4 : 2)) % SEAL_LOOP_US;
        p->mode_us += elapsed;
    }
    p->last = now;
    if (raw != p->candidate) {
        p->candidate = raw;
        p->changed = now;
    } else if (now - p->changed >= 18000) {
        p->pressed = raw;
    }

    if ((p->pressed & KEY_DOWN) && !(previous & KEY_DOWN)) p->paused = !p->paused;
    if ((p->pressed & KEY_UP) && !(previous & KEY_UP)) p->up_since = now;

    if (p->pressed & KEY_UP) {
        // A Down+Up chord can freeze or resume a held color without changing modes.
        if ((p->pressed & KEY_DOWN) || now-p->up_since >= HOLD_US) p->held_up = true;
    } else if (previous & KEY_UP) {
        if (!was_held && !(p->pressed & KEY_DOWN) && now-p->up_since < HOLD_US) {
            p->mode = (SealMode)((p->mode + 1) % MODE_COUNT);
            p->mode_us = 0;
        }
        p->held_up = false;
    }
    return !p->paused || previous != p->pressed || p->held_up != was_held;
}
