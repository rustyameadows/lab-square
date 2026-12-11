#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdatomic.h>
#include "esp_attr.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "playback.h"

#define TAG "LAB seal"
enum { LCD_RESET = 1u << 2, BACKLIGHT = 1u << 4 };
enum { EXP_INPUT = 0, EXP_OUTPUT, EXP_POLARITY, EXP_DIRECTION };
static const uint8_t panel_idle = (1u << 7) | (1u << 1); // MOSI and /CS high
static SealScanFrame frames[2];
static _Atomic unsigned next_frame;
static unsigned scanning_frame;
static _Atomic unsigned strips_filled, syncs_seen, uneven_frames;
static i2c_master_dev_handle_t expander;

static void write_reg(uint8_t reg, uint8_t value) {
    uint8_t cmd[] = {reg, value};
    ESP_ERROR_CHECK(i2c_master_transmit(expander,cmd,sizeof(cmd),100));
}

static esp_err_t setup_expander(void) {
    i2c_master_bus_handle_t bus;
    const i2c_master_bus_config_t i2c = {
        .i2c_port=I2C_NUM_0, .sda_io_num=8, .scl_io_num=18,
        .clk_source=I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt=7,
        .flags.enable_internal_pullup=true
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&i2c,&bus),TAG,"I2C");
    // Stock Qualia revisions use 0x3f or 0x38.
    const uint8_t addresses[]={0x3f,0x38};
    for (unsigned i=0; i<sizeof(addresses); ++i) {
        if (i2c_master_probe(bus,addresses[i],50)!=ESP_OK) continue;
        const i2c_device_config_t dev = {
            .dev_addr_length=I2C_ADDR_BIT_LEN_7,.device_address=addresses[i],.scl_speed_hz=400000
        };
        ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus,&dev,&expander),TAG,"PCA9554");
        ESP_LOGI(TAG,"Qualia I/O expander at 0x%02x",addresses[i]);
        write_reg(EXP_OUTPUT,panel_idle);      // keep display in reset and backlight off
        write_reg(EXP_POLARITY,0);
        write_reg(EXP_DIRECTION,KEY_UP|KEY_DOWN|(1u<<3)); // touch IRQ and the two keys are inputs
        vTaskDelay(pdMS_TO_TICKS(20));
        write_reg(EXP_OUTPUT,panel_idle|LCD_RESET);
        vTaskDelay(pdMS_TO_TICKS(120));
        return ESP_OK;
    }
    ESP_LOGE(TAG,"Qualia I/O expander did not acknowledge at 0x3f or 0x38");
    return ESP_ERR_NOT_FOUND;
}

static bool IRAM_ATTR fill_scanout(esp_lcd_panel_handle_t panel, void *buffer,
                                   int position, int bytes, void *task) {
    BaseType_t woken = pdFALSE;
    if (position == 0) {
        unsigned next = atomic_load_explicit(&next_frame, memory_order_acquire);
        if (next != scanning_frame) {
            scanning_frame = next;
            vTaskNotifyGiveFromISR((TaskHandle_t)task, &woken);
        }
    }
    seal_scan_rows(&frames[scanning_frame], position / SEAL_SIZE,
                   bytes / (SEAL_SIZE * sizeof(uint16_t)), buffer);
    atomic_fetch_add_explicit(&strips_filled,1,memory_order_relaxed);
    return woken==pdTRUE;
}

static bool IRAM_ATTR count_vsync(esp_lcd_panel_handle_t panel,
                                  const esp_lcd_rgb_panel_event_data_t *event, void *task) {
    static unsigned previous;
    unsigned total = atomic_load_explicit(&strips_filled,memory_order_relaxed);
    if (previous && total - previous != SEAL_DMA_CHUNKS)
        atomic_fetch_add_explicit(&uneven_frames,1,memory_order_relaxed);
    previous = total;
    atomic_fetch_add_explicit(&syncs_seen,1,memory_order_relaxed);
    return false;
}

static esp_lcd_panel_handle_t setup_panel(void) {
    // PID 5795 uses its factory RGB configuration and needs no serial init table.
    const esp_lcd_rgb_panel_config_t config = {
        .clk_src=LCD_CLK_SRC_DEFAULT,
        .timings={
            .pclk_hz=35000000,.h_res=SEAL_SIZE,.v_res=SEAL_SIZE,
            .hsync_pulse_width=2,.hsync_front_porch=44,.hsync_back_porch=46,
            .vsync_pulse_width=2,.vsync_front_porch=16,.vsync_back_porch=18,
            .flags.pclk_active_neg=1
        },
        .data_width=16,.bits_per_pixel=16,
        .bounce_buffer_size_px=SEAL_SIZE*SEAL_DMA_ROWS,.dma_burst_size=64,
        .hsync_gpio_num=41,.vsync_gpio_num=42,.de_gpio_num=2,.pclk_gpio_num=1,
        .disp_gpio_num=-1,
        // RGB565 bus in bit order B0..4, G0..5, R0..4.
        .data_gpio_nums={40,39,38,0,45,48,47,21,14,13,12,11,10,9,46,3},
        .flags.no_fb=1
    };
    esp_lcd_panel_handle_t panel;
    ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&config,&panel));
    esp_lcd_rgb_panel_event_callbacks_t cb={.on_bounce_empty=fill_scanout,.on_vsync=count_vsync};
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_register_event_callbacks(panel,&cb,xTaskGetCurrentTaskHandle()));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
    return panel;
}

static uint8_t read_keys(uint8_t previous) {
    uint8_t reg=EXP_INPUT, raw;
    if (i2c_master_transmit_receive(expander,&reg,1,&raw,1,20)!=ESP_OK) return previous;
    return (uint8_t)~raw & (KEY_UP|KEY_DOWN);
}

void app_main(void) {
    ESP_ERROR_CHECK(setup_expander());
    seal_prepare_mode(&frames[0], 0, MODE_CLASSIC, 0, false);
    setup_panel();
    write_reg(EXP_OUTPUT,panel_idle|LCD_RESET|BACKLIGHT);
    unsigned back=1;
    Playback state={.last=esp_timer_get_time()};
    int64_t report_at=state.last;
    unsigned last_sync=0, last_uneven=0;
    for (;;) {
        uint8_t raw=read_keys(state.pressed);
        int64_t now=esp_timer_get_time();
        bool repaint=playback_step(&state,now,raw);
        if (now-report_at >= 5000000) {
            unsigned sync=atomic_load_explicit(&syncs_seen,memory_order_relaxed);
            unsigned uneven=atomic_load_explicit(&uneven_frames,memory_order_relaxed);
            ESP_LOGI(TAG,"Refresh %.1f Hz, %u of %u frames with uneven DMA counts (%s)",
                     (sync-last_sync)*1e6/(now-report_at),uneven-last_uneven,
                     sync-last_sync,state.paused ? "paused" : "playing");
            report_at=now;
            last_sync=sync;
            last_uneven=uneven;
        }
        if (repaint) {
            seal_prepare_mode(&frames[back],state.phase,state.mode,state.mode_us,state.held_up);
            atomic_store_explicit(&next_frame,back,memory_order_release);
            // The scan interrupt acknowledges exactly once per submitted frame.
            if (!ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(500))) {
                ESP_LOGE(TAG,"RGB scanout stopped");
                abort();
            }
            back^=1;
        } else {
            vTaskDelay(pdMS_TO_TICKS(8));
        }
    }
}
