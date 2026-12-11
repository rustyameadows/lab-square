#include "color_modes.h"

static const SealColor black = {0, 0, 0};
static const SealColor white = {244, 242, 237};
static const SealColor paper = {255, 255, 255};
static const SealColor lilac = {203, 180, 246};

static const SealColor field[] = {
    {164, 54, 78}, {163, 94, 48}, {48, 119, 79},
    {23, 112, 131}, {56, 78, 163}, {127, 59, 142}
};
static const SealColor beats[] = {
    {255, 120, 94}, {255, 173, 105}, {244, 216, 109}, {165, 222, 130},
    {103, 215, 191}, {116, 188, 243}, {171, 155, 244}, {239, 148, 195}
};

enum { FIELD_COUNT = sizeof(field)/sizeof(field[0]), BEAT_COUNT = sizeof(beats)/sizeof(beats[0]) };
_Static_assert(COLOR_LOOP_US % (BEAT_COUNT * COLOR_BEAT_US) == 0, "whole beat cycles per clock wrap");

// A periodic Catmull-Rom curve carries the color through each stop with a
// continuous slope, including the transition from the last stop to the first.
static uint8_t curve(int a, int b, int c, int d, float t) {
    float value = b + 0.5f*t*((c-a) + t*((2*a-5*b+4*c-d) + t*(3*(b-c)+d-a)));
    if (value <= 0) return 0;
    if (value >= 255) return 255;
    return (uint8_t)(value + 0.5f);
}

static SealColor field_color(uint32_t us) {
    const uint32_t step = COLOR_LOOP_US / FIELD_COUNT;
    unsigned i = (us % COLOR_LOOP_US) / step;
    float t = (float)(us % step) / step;
    SealColor a = field[(i+FIELD_COUNT-1)%FIELD_COUNT], b = field[i];
    SealColor c = field[(i+1)%FIELD_COUNT], d = field[(i+2)%FIELD_COUNT];
    return (SealColor){curve(a.r,b.r,c.r,d.r,t), curve(a.g,b.g,c.g,d.g,t), curve(a.b,b.b,c.b,d.b,t)};
}

SealColors seal_colors(SealMode mode, uint32_t color_us, bool held_up) {
    if (mode == MODE_COLOR_FIELD) return (SealColors){.fill=white, .background=field_color(color_us)};
    if (mode == MODE_COLOR_BEAT) return (SealColors){.fill=beats[(color_us/COLOR_BEAT_US)%BEAT_COUNT], .background=black};
    if (mode == MODE_DOT_GRID)
        return (SealColors){.fill=black, .background=paper, .ink={150,154,159}, .pattern=SURFACE_DOTS};
    if (mode == MODE_LIME_GRID || mode == MODE_LIME_BOUNCE)
        return (SealColors){.fill=lilac, .background=paper, .ink={195,229,27}, .pattern=SURFACE_LINES};
    return (SealColors){.fill=held_up ? lilac : white, .background=black};
}
