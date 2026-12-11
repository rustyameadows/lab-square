#include "seal.h"
#include <limits.h>
#include <math.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#else
#define IRAM_ATTR
#endif

typedef struct { float x, y; } Point;
#include "seal_keys.h"

// The website's seal has a single filled interval per horizontal sample.
// Two vertical samples and 1/16-pixel horizontal coverage soften the edge.
enum { SUBROWS = SEAL_SIZE * 2, Q = 16, BEZIER_STEPS = 8 };
typedef struct { int16_t left, right; } Span;
static Span sample[SUBROWS];

static int smaller(int a, int b) { return a < b ? a : b; }
static int larger(int a, int b) { return a > b ? a : b; }

static void edge(Point a, Point b) {
    if (a.y > b.y) { Point temp = a; a = b; b = temp; }
    int begin = larger(0, (int)ceilf(2 * a.y - 0.5f));
    int end = smaller(SUBROWS, (int)ceilf(2 * b.y - 0.5f));
    if (end <= begin) return;
    float slope = (b.x - a.x) / (b.y - a.y);
    float x = a.x + ((begin + 0.5f) * 0.5f - a.y) * slope;
    for (int i = begin; i < end; ++i, x += slope * 0.5f) {
        int q = smaller(SEAL_SIZE * Q, larger(0, (int)(x * Q + 0.5f)));
        sample[i].left = smaller(sample[i].left, q);
        sample[i].right = larger(sample[i].right, q);
    }
}

static Point morph(int key, int next, int index, float t) {
    Point a = keys[key][index], b = keys[next][index];
    return (Point){(a.x + (b.x-a.x)*t) * 0.72f, (a.y + (b.y-a.y)*t) * 0.72f};
}

static void outline(uint32_t phase_us) {
    phase_us %= SEAL_LOOP_US;
    int key = phase_us / 1000000;
    int next = (key+1) % SEAL_KEYS;
    float fraction = (phase_us % 1000000) * 0.000001f;
    for (int i=0; i<SUBROWS; ++i) sample[i] = (Span){INT16_MAX, 0};
    Point start = morph(key, next, 0, fraction);
    for (int j=0; j<SEAL_SEGMENTS; ++j) {
        Point c1 = morph(key,next,j*3+1,fraction), c2 = morph(key,next,j*3+2,fraction);
        Point end = morph(key,next,j*3+3,fraction), previous = start;
        for (int step=1; step<=BEZIER_STEPS; ++step) {
            float t = (float)step / BEZIER_STEPS, u = 1-t;
            float a=u*u*u, b=3*u*u*t, c=3*u*t*t, d=t*t*t;
            Point p = {a*start.x+b*c1.x+c*c2.x+d*end.x, a*start.y+b*c1.y+c*c2.y+d*end.y};
            edge(previous,p);
            previous=p;
        }
        start=end;
    }
}

static uint16_t rgb565(int r, int g, int b) {
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

static int coverage(Span s, int x) {
    return larger(0, smaller((x+1)*Q,s.right) - larger(x*Q,s.left));
}

static void make_palette(uint16_t *palette, SealColor fg, SealColor bg) {
    for (int i=0; i<=2*Q; ++i) {
        int j = 2*Q-i;
        palette[i] = rgb565((bg.r*j+fg.r*i)/(2*Q), (bg.g*j+fg.g*i)/(2*Q),
                            (bg.b*j+fg.b*i)/(2*Q));
    }
}

// Dots have a solid center and lighter corners. Lines span two pixels
// with equal margins at opposite ends of the 720-pixel panel.
enum { DOT_PITCH = 18, LINE_PITCH = 40, PAPER = 0, INK, SOFT_INK };

static int surface_row(SealPattern pattern, int y) {
    if (pattern == SURFACE_DOTS) {
        int offset = y % DOT_PITCH - DOT_PITCH/2;
        if (offset == 0) return 1;
        if (offset == -1 || offset == 1) return 2;
    } else if (pattern == SURFACE_LINES) {
        int offset = y % LINE_PITCH;
        return offset == LINE_PITCH/2-1 || offset == LINE_PITCH/2;
    }
    return 0;
}

static int surface_pigment(SealPattern pattern, int row, int x) {
    if (pattern == SURFACE_DOTS && row != 0) {
        int offset = x % DOT_PITCH - DOT_PITCH/2;
        if (offset == 0) return INK;
        if (offset == -1 || offset == 1) return row == 1 ? INK : SOFT_INK;
    } else if (pattern == SURFACE_LINES) {
        int offset = x % LINE_PITCH;
        if (row == 1 || offset == LINE_PITCH/2-1 || offset == LINE_PITCH/2) return INK;
    }
    return PAPER;
}

static void prepare_surface(SealScanFrame *frame, SealColors colors) {
    make_palette(frame->palette[PAPER], colors.fill, colors.background);
    int rows = 1;
    if (colors.pattern != SURFACE_FLAT) {
        rows = 2;
        make_palette(frame->palette[INK], colors.fill, colors.ink);
        if (colors.pattern == SURFACE_DOTS) {
            rows = 3;
            SealColor bg=colors.background, ink=colors.ink;
            SealColor corner = {(bg.r+ink.r)/2, (bg.g+ink.g)/2, (bg.b+ink.b)/2};
            make_palette(frame->palette[SOFT_INK], colors.fill, corner);
        }
    }
    for (int x=0; x<SEAL_SIZE; ++x) frame->solid[x] = frame->palette[PAPER][2*Q];
    for (int r=0; r<rows; ++r) {
        SealSurfaceRow *line = &frame->surface[r];
        for (int x=0; x<SEAL_SIZE; ++x) {
            int pigment = surface_pigment(colors.pattern,r,x);
            line->pigment[x] = pigment;
            line->background[x] = frame->palette[pigment][0];
            line->half[x] = frame->palette[pigment][Q];
        }
    }
}

static void add_boundary(int *cuts, int *count, int value) {
    int at = 0;
    while (at < *count && cuts[at] < value) ++at;
    if (at < *count && cuts[at] == value) return;
    for (int i = *count; i > at; --i) cuts[i] = cuts[i-1];
    cuts[at] = value;
    ++*count;
}

void seal_prepare_scan(SealScanFrame *frame, uint32_t phase_us, SealColors colors) {
    frame->disc.y = -DISC_SIZE;
    outline(phase_us);
    prepare_surface(frame, colors);
    frame->black_background = colors.pattern == SURFACE_FLAT && frame->palette[PAPER][0] == 0;
    for (int y = 0; y < SEAL_SIZE; ++y) {
        int cuts[10] = {0, SEAL_SIZE};
        int count = 2;
        Span *samples = &sample[y*2];
        for (int i = 0; i < 2; ++i) {
            Span s = samples[i];
            if (s.right <= s.left) continue;
            add_boundary(cuts, &count, s.left / Q);
            add_boundary(cuts, &count, (s.left + Q-1) / Q);
            add_boundary(cuts, &count, s.right / Q);
            add_boundary(cuts, &count, (s.right + Q-1) / Q);
        }
        SealScanRow *row = &frame->rows[y];
        row->count = count-1;
        row->surface = surface_row(colors.pattern,y);
        for (int i = 0; i + 1 < count; ++i) {
            int shade = coverage(samples[0],cuts[i]) + coverage(samples[1],cuts[i]);
            row->runs[i] = (SealRun){cuts[i+1], shade};
        }
    }
}

// Sample a quarter of the circular silhouette once. Reflection supplies the
// other three quadrants. Only pixels intersecting the rim need supersampling.
static uint8_t disc_quadrant[DISC_RADIUS][DISC_RADIUS];
static bool disc_mask_ready;

static void prepare_disc_mask(void) {
    if (disc_mask_ready) return;
    const int r2 = DISC_RADIUS * DISC_RADIUS;
    for (int y=0; y<DISC_RADIUS; ++y) {
        for (int x=0; x<DISC_RADIUS; ++x) {
            if (x*x + y*y >= r2) continue;
            if ((x+1)*(x+1) + (y+1)*(y+1) <= r2) {
                disc_quadrant[y][x] = 2*Q;
                continue;
            }
            unsigned hits = 0;
            for (int sy=1; sy<16; sy+=2) {
                for (int sx=1; sx<16; sx+=2) {
                    int px=16*x+sx, py=16*y+sy;
                    hits += px*px + py*py <= 256*r2;
                }
            }
            disc_quadrant[y][x] = (hits+1)/2;
        }
    }
    disc_mask_ready = true;
}

static int reflected_position(uint64_t us, uint32_t offset, uint32_t crossing_us, bool *returning) {
    uint32_t period = 2*crossing_us;
    uint32_t along = ((uint32_t)(us % period) + offset) % period;
    bool reverse = along >= crossing_us;
    if (returning) *returning = reverse;
    if (reverse) along = period-along;
    return ((uint64_t)along*(SEAL_SIZE-DISC_SIZE) + crossing_us/2)/crossing_us;
}

static uint16_t mix565(uint16_t from, uint16_t to, unsigned amount) {
    unsigned left = 2*Q-amount;
    unsigned r = ((from>>11)*left + (to>>11)*amount + Q)/(2*Q);
    unsigned g = (((from>>5)&63)*left + ((to>>5)&63)*amount + Q)/(2*Q);
    unsigned b = ((from&31)*left + (to&31)*amount + Q)/(2*Q);
    return (uint16_t)((r<<11)|(g<<5)|b);
}

static int quadrant_coordinate(int coordinate) {
    return coordinate < DISC_RADIUS ? DISC_RADIUS-1-coordinate : coordinate-DISC_RADIUS;
}

static void prepare_disc(SealScanFrame *frame, uint64_t us, SealColor lilac) {
    prepare_disc_mask();
    SealDiscPatch *disc = &frame->disc;
    bool behind;
    disc->x = reflected_position(us, 400000, 4300000, NULL);
    // At the top and bottom walls the complete disc clears every seal pose.
    // Swap depth there so no intersection can change layers mid-pass.
    disc->y = reflected_position(us, 160000, 5750000, &behind);
    uint16_t over_black[2*Q+1];
    make_palette(over_black, lilac, (SealColor){0,0,0});
    for (int dy=0; dy<DISC_SIZE; ++dy) {
        const SealScanRow *row = &frame->rows[disc->y+dy];
        const SealSurfaceRow *line = &frame->surface[row->surface];
        const uint8_t *mask = disc_quadrant[quadrant_coordinate(dy)];
        unsigned run = 0;
        for (int dx=0; dx<DISC_SIZE; ++dx) {
            int x = disc->x+dx;
            while (x >= row->runs[run].end) ++run;
            unsigned shade = row->runs[run].shade;
            uint16_t base = frame->palette[line->pigment[x]][shade];
            unsigned alpha = mask[quadrant_coordinate(dx)];
            uint16_t covered = behind ? over_black[shade] : 0;
            uint16_t pixel = base;
            if (alpha == 2*Q) pixel = covered;
            else if (alpha) pixel = mix565(base,covered,alpha);
            disc->pixels[dy][dx] = pixel;
        }
    }
}

void seal_prepare_mode(SealScanFrame *frame, uint32_t phase_us, SealMode mode, uint64_t mode_us, bool held_up) {
    SealColors colors = seal_colors(mode, mode_us % COLOR_LOOP_US, held_up);
    seal_prepare_scan(frame,phase_us,colors);
    if (mode == MODE_LIME_BOUNCE) prepare_disc(frame,mode_us,colors.fill);
}

// The interrupt expands complete rows from internal RAM into a DMA buffer.
// Long spans are always background, half covered, or fully covered. Other shades
// occur only in the pixel containing a subpixel edge.
void IRAM_ATTR seal_scan_rows(const SealScanFrame *frame, int first, int count, uint16_t *out) {
    for (int y = first; y < first + count; ++y) {
        const SealScanRow *row = &frame->rows[y];
        const SealSurfaceRow *line = &frame->surface[row->surface];
        int x = 0;
        for (int i = 0; i < row->count; ++i) {
            SealRun run = row->runs[i];
            int length = run.end - x;
            if (length == 1) {
                out[x] = frame->palette[line->pigment[x]][run.shade];
            } else if (run.shade == 0 && frame->black_background) {
                memset(out+x, 0, length*sizeof(*out));
            } else {
                const uint16_t *color = frame->solid;
                if (run.shade == 0) color = line->background;
                else if (run.shade == Q) color = line->half;
                // Match source and destination alignment for the bulk copy.
                memcpy(out+x, color+x, length*sizeof(*out));
            }
            x = run.end;
        }
        unsigned dy = (unsigned)(y-frame->disc.y);
        if (dy < DISC_SIZE) memcpy(out+frame->disc.x,frame->disc.pixels[dy],DISC_SIZE*sizeof(*out));
        out += SEAL_SIZE;
    }
}

static void fill(uint16_t *pixels, int begin, int end, uint16_t value) {
    for (int x=begin; x<end; ++x) pixels[x]=value;
}

static SealRow bounds(Span a, Span b) {
    int left=smaller(a.left,b.left), right=larger(a.right,b.right);
    if (right<=left) return (SealRow){0};
    int first=left/Q, end=(right+Q-1)/Q;
    int solid_first=smaller(end,(larger(a.left,b.left)+Q-1)/Q);
    int solid_end=larger(solid_first,smaller(a.right,b.right)/Q);
    return (SealRow){first,solid_first,solid_end,end};
}

void seal_render(uint16_t *pixels, SealHistory *history, uint32_t phase_us, bool lilac) {
    outline(phase_us);
    uint16_t palette[2*Q+1];
    SealColors classic = seal_colors(MODE_CLASSIC,0,lilac);
    make_palette(palette,classic.fill,classic.background);
    for (int y=0; y<SEAL_SIZE; ++y) {
        uint16_t *line=pixels+y*SEAL_SIZE;
        Span a=sample[y*2], btm=sample[y*2+1];
        SealRow now=bounds(a,btm), old=history->row[y];
        fill(line,old.first,smaller(old.end,now.first),0);
        fill(line,larger(old.first,now.end),old.end,0);

        // A framebuffer may be two presentations old. Repaint its changed
        // interior intervals and the two antialiased fringes.
        if (lilac!=history->lilac) {
            fill(line,now.solid_first,now.solid_end,palette[2*Q]);
        } else {
            fill(line,now.solid_first,smaller(now.solid_end,old.solid_first),palette[2*Q]);
            fill(line,larger(now.solid_first,old.solid_end),now.solid_end,palette[2*Q]);
        }
        for (int x=now.first; x<now.solid_first; ++x)
            line[x]=palette[coverage(a,x)+coverage(btm,x)];
        for (int x=now.solid_end; x<now.end; ++x)
            line[x]=palette[coverage(a,x)+coverage(btm,x)];
        history->row[y]=now;
    }
    history->lilac=lilac;
}
