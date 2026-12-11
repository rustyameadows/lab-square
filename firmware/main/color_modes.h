#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { MODE_CLASSIC, MODE_COLOR_FIELD, MODE_COLOR_BEAT, MODE_DOT_GRID, MODE_LIME_GRID, MODE_LIME_BOUNCE, MODE_COUNT } SealMode;

typedef struct { uint8_t r, g, b; } SealColor;
typedef enum { SURFACE_FLAT, SURFACE_DOTS, SURFACE_LINES } SealPattern;
typedef struct {
    SealColor fill, background, ink;
    SealPattern pattern;
} SealColors;

enum { COLOR_LOOP_US = 12000000, COLOR_BEAT_US = 750000 };

SealColors seal_colors(SealMode mode, uint32_t color_us, bool held_up);
