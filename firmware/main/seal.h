#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "color_modes.h"

enum { SEAL_SIZE = 720, SEAL_LOOP_US = 48000000 };
enum { SEAL_DMA_ROWS = 24, SEAL_DMA_CHUNKS = SEAL_SIZE / SEAL_DMA_ROWS };
// IDF 5.5.2 resets its alternating buffer index at each vertical sync.
// Finish on a full pair so the software index still agrees with the DMA ring.
_Static_assert(SEAL_SIZE % (2 * SEAL_DMA_ROWS) == 0, "DMA needs whole buffer pairs per frame");

typedef struct {
    int16_t first, solid_first, solid_end, end;
} SealRow;

// Pair each zero-initialized history with its own initially black framebuffer.
typedef struct {
    SealRow row[SEAL_SIZE];
    bool lilac;
} SealHistory;

void seal_render(uint16_t *pixels, SealHistory *history, uint32_t phase_us, bool lilac);

// Two subsamples have four edges. Each edge can introduce two pixel
// boundaries, dividing a full row into at most nine constant-color runs.
typedef struct {
    uint16_t end, shade;
} SealRun;
typedef struct {
    SealRun runs[9];
    uint16_t count, surface;
} SealScanRow;
// Each mode needs at most three distinct background rows. Keep their long
// RGB565 runs ready for DMA, including the half-covered orb silhouette.
typedef struct {
    _Alignas(4) uint16_t background[SEAL_SIZE], half[SEAL_SIZE];
    uint8_t pigment[SEAL_SIZE];
} SealSurfaceRow;
enum { DISC_RADIUS = 36, DISC_SIZE = 2 * DISC_RADIUS };
typedef struct {
    int16_t x, y;
    _Alignas(4) uint16_t pixels[DISC_SIZE][DISC_SIZE];
} SealDiscPatch;

typedef struct {
    SealDiscPatch disc;
    SealScanRow rows[SEAL_SIZE];
    SealSurfaceRow surface[3];
    uint16_t palette[3][33];
    bool black_background;
    _Alignas(4) uint16_t solid[SEAL_SIZE];
} SealScanFrame;

void seal_prepare_scan(SealScanFrame *frame, uint32_t phase_us, SealColors colors);
void seal_scan_rows(const SealScanFrame *frame, int first, int count, uint16_t *out);

void seal_prepare_mode(SealScanFrame *frame, uint32_t phase_us, SealMode mode, uint64_t mode_us, bool held_up);
