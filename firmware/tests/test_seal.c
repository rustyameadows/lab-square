#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "playback.h"

// Commit a physical transition after the 18 ms debounce window.
static void key(Playback *p, int64_t t, uint8_t down) {
    playback_step(p,t,down);
    playback_step(p,t+18000,down);
}

static void test_controls(void) {
    Playback p={0};
    playback_step(&p,100000,0); assert(p.phase==200000);
    playback_step(&p,110000,KEY_UP);
    playback_step(&p,120000,0);
    playback_step(&p,145000,0);
    assert(!p.pressed && p.mode==MODE_CLASSIC);
    key(&p,150000,KEY_UP);
    playback_step(&p,468000,KEY_UP);
    assert(p.held_up && p.phase==936000);
    playback_step(&p,568000,KEY_UP);
    assert(p.phase==1336000 && p.mode_us==568000);
    key(&p,600000,0);
    assert(!p.held_up && p.mode==MODE_CLASSIC);
    key(&p,700000,KEY_DOWN);
    uint32_t frozen=p.phase;
    uint64_t color=p.mode_us;
    key(&p,800000,0);
    assert(!playback_step(&p,1400000,0) && p.paused && p.phase==frozen && p.mode_us==color);
    for (unsigned mode=1; mode<=MODE_COUNT; ++mode) {
        int64_t t=1500000+mode*200000;
        key(&p,t,KEY_UP);
        key(&p,t+65000,0);
        assert(p.mode==mode%MODE_COUNT && p.phase==frozen && p.mode_us==0 && p.paused);
    }
    int64_t resume=1700000+MODE_COUNT*200000;
    key(&p,resume,KEY_DOWN);
    key(&p,resume+50000,0);
    assert(!p.paused && p.phase==frozen+100000 && p.mode_us==50000);
    key(&p,resume+100000,KEY_UP|KEY_DOWN);
    key(&p,resume+160000,0);
    assert(p.mode==MODE_CLASSIC && !p.held_up && p.paused);
    Playback cycle={0};
    playback_step(&cycle,24000000,0); assert(cycle.phase==0 && cycle.mode_us==24000000);
}

static bool equal_color(SealColor a, SealColor b) {
    return a.r==b.r && a.g==b.g && a.b==b.b;
}

static void test_tempo(void) {
    for (unsigned i=0; i<8; ++i) {
        uint32_t t=i*COLOR_BEAT_US;
        SealColor start=seal_colors(MODE_COLOR_BEAT,t,false).fill;
        assert(equal_color(start,seal_colors(MODE_COLOR_BEAT,t+COLOR_BEAT_US-1,true).fill));
        assert(!equal_color(start,seal_colors(MODE_COLOR_BEAT,t+COLOR_BEAT_US,false).fill));
        assert(equal_color(start,seal_colors(MODE_COLOR_BEAT,t+COLOR_LOOP_US,false).fill));
    }
    SealColor last=seal_colors(MODE_COLOR_FIELD,0,false).background;
    for (uint32_t t=20000;t<=COLOR_LOOP_US;t+=20000) {
        SealColors c=seal_colors(MODE_COLOR_FIELD,t,true);
        assert(equal_color(c.fill,seal_colors(MODE_CLASSIC,0,false).fill));
        assert(abs(c.background.r-last.r)<5 && abs(c.background.g-last.g)<5 && abs(c.background.b-last.b)<5);
        last=c.background;
    }
    assert(equal_color(last,seal_colors(MODE_COLOR_FIELD,0,false).background));
}

static uint16_t blend_565(SealColors c, int amount) {
    int empty=32-amount;
    int r=(c.fill.r*amount+c.background.r*empty)/32;
    int g=(c.fill.g*amount+c.background.g*empty)/32;
    int b=(c.fill.b*amount+c.background.b*empty)/32;
    return (uint16_t)(((r/8)<<11)|((g/4)<<5)|(b/8));
}

static void read_screen(SealScanFrame *frame,uint16_t *pixels) {
    for (int y=0;y<SEAL_SIZE;y+=SEAL_DMA_ROWS)
        seal_scan_rows(frame,y,SEAL_DMA_ROWS,pixels+y*SEAL_SIZE);
}

static int reference_position(double seconds, double offset, double crossing) {
    double t=fmod((seconds+offset)/crossing,2.0);
    return (int)lround((1.0-fabs(t-1.0))*(SEAL_SIZE-DISC_SIZE));
}

static void test_bounce(SealScanFrame *frame,uint16_t *grid,uint16_t *bounce,uint16_t *shape,const int *coverage) {
    static SealHistory history;
    bool saw_hidden=false, saw_front=false, saw_partial_behind=false;
    for (unsigned i=0;i<132;++i) {
        // Include the two layer swaps, clock rollover past 32 bits, long
        // uptime, and a variety of independent orb poses at mode entry.
        uint64_t t=(uint64_t)i*230003;
        if (i>=120) t=(i%2 ? 5590000ULL : 11340000ULL) + i%3 - 1;
        if (i>=126) t+=UINT64_C(4321000000000);
        uint32_t phase=(t*2+i*531271)%SEAL_LOOP_US;
        seal_prepare_mode(frame,phase,MODE_LIME_GRID,t,false);
        read_screen(frame,grid);
        seal_prepare_mode(frame,phase,MODE_LIME_BOUNCE,t,false);
        read_screen(frame,bounce);
        seal_render(shape,&history,phase,false);
        double seconds=t*0.000001;
        int left=reference_position(seconds,.40,4.30), top=reference_position(seconds,.16,5.75);
        bool behind=(t+160000)%11500000>=5750000;
        unsigned visible=0, occluded=0;
        for (int y=0;y<SEAL_SIZE;++y) {
            if (y<top || y>=top+DISC_SIZE) {
                assert(!memcmp(bounce+y*SEAL_SIZE,grid+y*SEAL_SIZE,SEAL_SIZE*sizeof(*grid)));
                continue;
            }
            for (int x=0;x<SEAL_SIZE;++x) {
                int j=y*SEAL_SIZE+x;
                if (x<left || x>=left+DISC_SIZE) {
                    assert(bounce[j]==grid[j]);
                    continue;
                }
                // Subsample in full-disc coordinates, independently of the
                // quadrant mask used by the device.
                unsigned hits=0;
                for (int n=0;n<64;++n) {
                    int xx=(x-left-DISC_RADIUS)*16 + 2*(n%8)+1;
                    int yy=(y-top-DISC_RADIUS)*16 + 2*(n/8)+1;
                    hits+= xx*xx+yy*yy <= DISC_RADIUS*DISC_RADIUS*256;
                }
                int alpha=(hits+1)/2, shade=coverage[(shape[j]>>5)&63];
                assert(shade>=0);
                uint16_t covered=behind ? blend_565((SealColors){.fill={203,180,246}},shade) : 0;
                uint16_t expected=0;
                const int bits[]={5,6,5}, shifts[]={0,5,11};
                for (unsigned k=0;k<3;++k) {
                    int mask=(1<<bits[k])-1;
                    int a=(grid[j]>>shifts[k])&mask, b=(covered>>shifts[k])&mask;
                    expected|=(uint16_t)(((a*(32-alpha)+b*alpha+16)/32)<<shifts[k]);
                }
                assert(bounce[j]==expected);
                if (alpha && bounce[j]!=grid[j]) ++visible;
                if (alpha && shade==32) {
                    ++occluded;
                    if (!behind && alpha==32) saw_front=true;
                }
            }
        }
        if (behind && !visible) saw_hidden=true;
        if (behind && visible && occluded) saw_partial_behind=true;
    }
    assert(saw_hidden && saw_front && saw_partial_behind);
}

int main(void) {
    test_controls();
    test_tempo();
    const size_t size=SEAL_SIZE*SEAL_SIZE*sizeof(uint16_t);
    uint16_t *buf[2]={calloc(1,size),calloc(1,size)}, *full=calloc(1,size);
    static SealHistory history[2], fresh;
    static SealScanFrame scan;
    uint16_t *scanout = malloc(size);
    for (int i=0;i<1200;++i) {
        unsigned phase=(uint64_t)i*41973 % SEAL_LOOP_US;
        bool lilac=(i/37)%2;
        seal_render(buf[i%2],&history[i%2],phase,lilac);
        memset(full,0,size); memset(&fresh,0,sizeof(fresh));
        seal_render(full,&fresh,phase,lilac);
        assert(memcmp(full,buf[i%2],size)==0);
        seal_prepare_scan(&scan,phase,seal_colors(MODE_CLASSIC,0,lilac));
        for (int y = 0; y < SEAL_SIZE; y += SEAL_DMA_ROWS) {
            seal_scan_rows(&scan,y,SEAL_DMA_ROWS,scanout+y*SEAL_SIZE);
        }
        assert(memcmp(full,scanout,size)==0);
        assert(full[0]==0 && full[360*720+360]!=0);
    }
    // Recover exact coverage from the independent classic renderer. Its green
    // channel separates all 33 shades, so every colored edge can be checked.
    int coverage[64];
    for (int g=0;g<64;++g) coverage[g]=-1;
    SealColors white=seal_colors(MODE_CLASSIC,0,false);
    for (int i=0;i<=32;++i) {
        int g=(blend_565(white,i)>>5)&63;
        assert(coverage[g]<0);
        coverage[g]=i;
    }
    for (unsigned i=0;i<240;++i) {
        uint32_t us=i*106987, phase=(2*us)%SEAL_LOOP_US;
        SealColors c=seal_colors(i%2 ? MODE_COLOR_BEAT : MODE_COLOR_FIELD,us,false);
        memset(full,0,size); memset(&fresh,0,sizeof(fresh));
        seal_render(full,&fresh,phase,false);
        seal_prepare_scan(&scan,phase,c);
        for (int y=0;y<SEAL_SIZE;y+=SEAL_DMA_ROWS)
            seal_scan_rows(&scan,y,SEAL_DMA_ROWS,scanout+y*SEAL_SIZE);
        uint16_t expected[33];
        for (int j=0;j<=32;++j) expected[j]=blend_565(c,j);
        for (int j=0;j<SEAL_SIZE*SEAL_SIZE;++j) {
            int shade=coverage[(full[j]>>5)&63];
            assert(shade>=0 && scanout[j]==expected[shade]);
        }
    }
    const SealColor paper={255,255,255};
    for (unsigned i=0;i<240;++i) {
        bool dots=(i%2)==0;
        unsigned phase=(uint64_t)i*413357 % SEAL_LOOP_US;
        SealColors c=seal_colors(dots ? MODE_DOT_GRID : MODE_LIME_GRID,i*91657,i%3==0);
        SealColor ink=dots ? (SealColor){150,154,159} : (SealColor){195,229,27};
        SealColor fill=dots ? (SealColor){0,0,0} : (SealColor){203,180,246};
        SealColor grounds[]={paper, ink, {202,204,207}};
        uint16_t blends[3][33];
        for (int g=0;g<3;++g)
            for (int k=0;k<=32;++k)
                blends[g][k]=blend_565((SealColors){.fill=fill,.background=grounds[g]},k);
        memset(full,0,size); memset(&fresh,0,sizeof(fresh));
        seal_render(full,&fresh,phase,false);
        seal_prepare_scan(&scan,phase,c);
        for (int y=0;y<SEAL_SIZE;y+=SEAL_DMA_ROWS)
            seal_scan_rows(&scan,y,SEAL_DMA_ROWS,scanout+y*SEAL_SIZE);
        for (int y=0;y<SEAL_SIZE;++y) {
            for (int x=0;x<SEAL_SIZE;++x) {
                int pigment=0;
                if (dots) {
                    int dx=abs(x%18-9), dy=abs(y%18-9);
                    if (dx<=1 && dy<=1) pigment=(dx==1 && dy==1) ? 2 : 1;
                } else if ((x%40>=19 && x%40<=20) || (y%40>=19 && y%40<=20)) {
                    pigment=1;
                }
                int j=y*SEAL_SIZE+x, shade=coverage[(full[j]>>5)&63];
                assert(shade>=0 && scanout[j]==blends[pigment][shade]);
            }
        }
    }
    memset(buf[0],0,size);
    test_bounce(&scan,full,scanout,buf[0],coverage);
    free(scanout); free(full); free(buf[0]); free(buf[1]);
    puts("Passed controls, tempo, 1200 classic and 240 color, 240 grid and 132 layered bounce frames");
}
