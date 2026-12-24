#include "../config.h"
#include "preview_display.h"
#include "preview_camera.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "jpeg_decoder.h"
#include "sdkconfig.h"
#if CONFIG_PREVIEW_QSPI_TE
#include "driver/gpio.h"
#endif

#define FRAME_WIDTH  PREVIEW_WIDTH
#define FRAME_HEIGHT PREVIEW_HEIGHT
#define FRAME_BYTES  PREVIEW_BYTES
#if CONFIG_LCD_MODULE_35
/* Keep QVGA frames in PSRAM and expand directly into the ST7796S DMA strips. */
#define SCALE_ON_FLUSH true
#else
#define SCALE_ON_FLUSH false
#endif
#if CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2
/* 40 native rows use the same DMA space as 30 landscape rows. */
#define NATIVE_ROWS  true
#define DMA_ROWS     40
#else
#define NATIVE_ROWS  false
#define DMA_ROWS     16
#endif

static const char *TAG = "preview_display";
static struct {
    esp_lcd_panel_handle_t panel;
    esp_err_t (*wait_for_flush)(void);
    int width, height;
    int x0, y0;
    uint16_t *decoded;
#if CONFIG_LCD_MODULE_35 && CONFIG_JD_USE_ROM
    uint8_t *jpeg_work;
#endif
    uint16_t *front;
    uint16_t *back;
    uint16_t *dma[2];
    TaskHandle_t worker;
    SemaphoreHandle_t idle;
    esp_err_t result;
    bool first_frame_sent;
    uint16_t *x_map;
    uint16_t *round_map;
} display;

/* Nearest neighbour with both endpoints fixed, even on narrow panels. */
static int map_axis(int pos, int src_size, int dst_size)
{
    return (pos * (src_size - 1) + (dst_size - 1) / 2) / (dst_size - 1);
}

/* Mirror a single quadrant. The centre has equal X/Y scale. Towards the rim,
 * each ray gradually stretches to the edge of the full source rectangle.
 * Extend the edge by one pixel so the four corners fall inside the glass. */
static void build_round_map(void)
{
    const int half = display.width / 2;
    const float radius = half - 1.0f;
    for (int y = 0; y < half; ++y) {
        for (int x = 0; x < half; ++x) {
            const float dx = (x + 0.5f) / radius;
            const float dy = (y + 0.5f) / radius;
            const float blend = fminf(dx * dx + dy * dy, 1.0f);
            const float edge = sqrtf(blend) / fmaxf(dx, dy);
            const float centre = (1.0f - blend) * (FRAME_HEIGHT / 2);
            int sx = (int)(dx * (centre + blend * edge * (FRAME_WIDTH / 2)));
            int sy = (int)(dy * (centre + blend * edge * (FRAME_HEIGHT / 2)));
            if (sx >= FRAME_WIDTH / 2) sx = FRAME_WIDTH / 2 - 1;
            if (sy >= FRAME_HEIGHT / 2) sy = FRAME_HEIGHT / 2 - 1;
            display.round_map[y * half + x] = (sy << 8) | sx;
        }
    }
}

static void scale_row(uint16_t *dst, const uint16_t *pixels, int y)
{
    if (display.round_map) {
        const int half = display.width / 2;
        const int row = y < half ? half - 1 - y : y - half;
        const uint16_t *map = display.round_map + row * half;
        for (int x = 0; x < half; ++x) {
            const int sx = map[x] & 0xff;
            const int sy = map[x] >> 8;
            const int src_y = y < half ? FRAME_HEIGHT / 2 - 1 - sy : FRAME_HEIGHT / 2 + sy;
            const uint16_t *src = pixels + src_y * FRAME_WIDTH;
            dst[half - 1 - x] = src[FRAME_WIDTH / 2 - 1 - sx];
            dst[half + x] = src[FRAME_WIDTH / 2 + sx];
        }
        return;
    }

    const int src_y = map_axis(y, FRAME_HEIGHT, display.height);
    const uint16_t *src = pixels + src_y * FRAME_WIDTH;
    if (display.width == FRAME_WIDTH) {
        memcpy(dst, src, FRAME_WIDTH * sizeof(*dst));
    } else {
        for (int x = 0; x < display.width; ++x) {
            dst[x] = src[display.x_map[x]];
        }
    }
}

/* Reuse repeated source rows only within the strip we own. The other strip
 * may still be on the wire. Pixels are already in LCD byte order. */
static void scale_strip(uint16_t *strip, const uint16_t *pixels, int y, int rows)
{
    const int width = display.width;
    const uint16_t *x_map = display.x_map;
    int previous = -1;
    for (int row = 0; row < rows; ++row) {
        const int sy = map_axis(y + row, FRAME_HEIGHT, display.height);
        uint16_t *dst = strip + row * width;
        if (sy == previous) {
            memcpy(dst, dst - width, width * sizeof(*dst));
        } else {
            const uint16_t *src = pixels + sy * FRAME_WIDTH;
            for (int x = 0; x < width; ++x) {
                dst[x] = src[x_map[x]];
            }
            previous = sy;
        }
    }
}

#if CONFIG_PREVIEW_QSPI_TE
static SemaphoreHandle_t te_edge;

static void IRAM_ATTR on_te(void *arg)
{
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR((SemaphoreHandle_t)arg, &woken);
    if (woken) {
        portYIELD_FROM_ISR();
    }
}

/* The camera installs the GPIO ISR service, so wait until the first frame. */
static void init_te(void)
{
    const gpio_config_t input = {
        .pin_bit_mask = 1ULL << GPIO_NUM_12,
        .mode = GPIO_MODE_INPUT,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_POSEDGE,
    };
    te_edge = xSemaphoreCreateBinary();
    if (!te_edge || gpio_config(&input) != ESP_OK ||
        gpio_isr_handler_add(GPIO_NUM_12, on_te, te_edge) != ESP_OK) {
        if (te_edge) {
            vSemaphoreDelete(te_edge);
            te_edge = NULL;
        }
        ESP_LOGW(TAG, "QSPI_TE not available, continuing without sync");
    }
}

static void wait_for_te(void)
{
    if (te_edge) {
        xSemaphoreTake(te_edge, 0);
        if (xSemaphoreTake(te_edge, pdMS_TO_TICKS(60)) != pdTRUE) {
            gpio_isr_handler_remove(GPIO_NUM_12);
            vSemaphoreDelete(te_edge);
            te_edge = NULL;
            ESP_LOGW(TAG, "no QSPI_TE edge on GPIO12, continuing without sync");
        }
    }
}
#endif

/* The 2.8-inch ST7789 scans along landscape X. Transpose in the producer,
 * before handing the frame to DMA. The controller still handles MX. Group
 * 16 source rows to write one contiguous 32-byte run at a time in PSRAM. */
static void pack_native_rows(uint16_t *dst, const uint16_t *pixels, int width, int height,
                             const uint16_t *x_map)
{
    enum { TILE = 16 };
    const uint16_t *src[TILE];
    for (int y = 0; y < height; y += TILE) {
        const int count = height - y < TILE ? height - y : TILE;
        for (int i = 0; i < count; ++i) {
            src[i] = pixels + map_axis(y + i, FRAME_HEIGHT, height) * FRAME_WIDTH;
        }
        for (int x = 0; x < width; ++x) {
            const int sx = x_map[x];
            uint16_t *out = dst + x * height + y;
            for (int i = 0; i < count; ++i) {
                out[i] = src[i][sx];
            }
        }
    }
}

static esp_err_t flush_screen(const uint16_t *pixels)
{
    /* The initial black fill and subsequent frames use the same RAM axes. */
    const int width = NATIVE_ROWS ? display.height : display.width;
    const int height = NATIVE_ROWS ? display.width : display.height;
    const int x0 = NATIVE_ROWS ? display.y0 : display.x0;
    const int y0 = NATIVE_ROWS ? display.x0 : display.y0;
    /* Prepare the next strip while the previous one is on the wire. Both
     * camera paths already supply LCD-order RGB565, so copy bytes verbatim. */
    for (int y = 0; y < height; y += DMA_ROWS) {
        int rows = height - y;
        if (rows > DMA_ROWS) rows = DMA_ROWS;
        uint16_t *strip = display.dma[(y / DMA_ROWS) & 1];
        const size_t bytes = rows * width * sizeof(*strip);
        if (!pixels) {
            memset(strip, 0, bytes);
        } else if (SCALE_ON_FLUSH) {
            scale_strip(strip, pixels, y, rows);
        } else {
            memcpy(strip, pixels + y * width, bytes);
        }
        if (y != 0) {
            ESP_RETURN_ON_ERROR(display.wait_for_flush(), TAG, "LCD strip wait failed");
        }
        ESP_RETURN_ON_ERROR(esp_lcd_panel_draw_bitmap(display.panel, x0, y0 + y,
                                                      x0 + width, y0 + y + rows,
                                                      strip), TAG, "LCD draw failed");
    }
    return display.wait_for_flush();
}

static void lcd_task(void *arg)
{
    (void)arg;
    int64_t start = 0, last = 0, max_gap = 0, max_write = 0, total_write = 0;
    unsigned frames = 0;
    while (true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
#if CONFIG_PREVIEW_QSPI_TE
        wait_for_te();
#endif
        const int64_t write_start = esp_timer_get_time();
        display.result = flush_screen(display.front);
        if (display.result == ESP_OK) {
            const int64_t now = esp_timer_get_time();
            if (!start) {
                start = now;
            } else {
                ++frames;
                const int64_t write_us = now - write_start;
                total_write += write_us;
                if (write_us > max_write) max_write = write_us;
                if (now - last > max_gap) {
                    max_gap = now - last;
                }
            }
            last = now;
            if (now - start >= 2000000) {
                const unsigned fps10 = (unsigned)(frames * 10000000LL / (now - start));
                ESP_LOGI(TAG, "preview: %u.%u FPS, max frame interval %u ms, avg LCD write %u us, max LCD write %u us",
                         fps10 / 10, fps10 % 10, (unsigned)(max_gap / 1000),
                         (unsigned)(total_write / frames), (unsigned)max_write);
                start = now;
                frames = 0;
                max_gap = 0;
                max_write = 0;
                total_write = 0;
            }
        } else {
            ESP_LOGE(TAG, "LCD frame failed: %s", esp_err_to_name(display.result));
        }
        xSemaphoreGive(display.idle);
    }
}

void preview_display_deinit(void)
{
    if (display.worker) {
        vTaskDelete(display.worker);
    }
    if (display.idle) {
        vSemaphoreDelete(display.idle);
    }
    free(display.front);
    free(display.back);
    free(display.dma[0]);
    free(display.dma[1]);
    free(display.decoded);
#if CONFIG_LCD_MODULE_35 && CONFIG_JD_USE_ROM
    free(display.jpeg_work);
#endif
    free(display.x_map);
    free(display.round_map);
    memset(&display, 0, sizeof(display));
}

esp_err_t preview_display_init(esp_lcd_panel_handle_t panel, int width, int height,
                               bool round_panel, esp_err_t (*wait_for_flush)(void))
{
    ESP_RETURN_ON_FALSE(panel && wait_for_flush && width >= 4 && height >= 3 &&
                        (!round_panel || (width >= 8 && width == height && width % 2 == 0)),
                        ESP_ERR_INVALID_ARG, TAG, "invalid LCD configuration");
    ESP_RETURN_ON_FALSE(!display.panel, ESP_ERR_INVALID_STATE, TAG, "already initialized");
    ESP_RETURN_ON_FALSE(!(NATIVE_ROWS || SCALE_ON_FLUSH) || !round_panel,
                        ESP_ERR_INVALID_ARG, TAG, "invalid panel layout");
    display.panel = panel;
    display.wait_for_flush = wait_for_flush;
    display.width = width;
    display.height = height;
    int view_width = width, view_height = height;
#if CONFIG_PREVIEW_KEEP_ASPECT
    /* Drivers expose the long edge as X. A 4:3 view has a 5-unit diagonal. */
    int unit = width / 4;
    if (unit > height / 3) unit = height / 3;
#if CONFIG_PREVIEW_28_SCAN_FIT
    /* 62 * 3 RGB565 pixels / 40 MHz = 74.4 us per native scan line. */
    if (unit > 62) unit = 62;
#endif
    if (round_panel && unit > (width - 2) / 5) unit = (width - 2) / 5;
#if CONFIG_LCD_MODULE_146
    /* Keep the centred SPD2010 start column aligned without clipping corners. */
    if (((width - 4 * unit) / 2) % 4 != 0) --unit;
#endif
    view_width = 4 * unit;
    view_height = 3 * unit;
    round_panel = false;
#endif
    const uint32_t psram_caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    display.idle = xSemaphoreCreateBinary();
    const size_t buffer_bytes = SCALE_ON_FLUSH ? FRAME_BYTES : view_width * view_height * sizeof(uint16_t);
    display.front = heap_caps_malloc(buffer_bytes, psram_caps);
    display.back = heap_caps_malloc(buffer_bytes, psram_caps);
    const size_t strip_bytes = (NATIVE_ROWS ? height : width) * DMA_ROWS * sizeof(uint16_t);
    display.dma[0] = heap_caps_malloc(strip_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    display.dma[1] = heap_caps_malloc(strip_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    if (round_panel) {
        display.round_map = heap_caps_malloc((width / 2) * (height / 2) * sizeof(uint16_t), psram_caps);
    } else {
        display.x_map = malloc(view_width * sizeof(uint16_t));
    }
    if (!display.front || !display.back || !display.idle || !display.dma[0] || !display.dma[1] ||
        (!display.x_map && !display.round_map)) {
        preview_display_deinit();
        ESP_LOGE(TAG, "cannot allocate preview buffers");
        return ESP_ERR_NO_MEM;
    }
    /* Clear the whole panel once. Subsequent transfers cover just the view. */
    esp_err_t err = flush_screen(NULL);
    if (err != ESP_OK) {
        preview_display_deinit();
        return err;
    }
    display.x0 = (width - view_width) / 2;
    display.y0 = (height - view_height) / 2;
    display.width = view_width;
    display.height = view_height;
    if (round_panel) {
        build_round_map();
    } else {
        for (int x = 0; x < view_width; ++x) {
            display.x_map[x] = map_axis(x, FRAME_WIDTH, view_width);
        }
    }
    ESP_LOGI(TAG, "full frame %dx%d -> %dx%d at (%d,%d), LCD %dx%d", FRAME_WIDTH, FRAME_HEIGHT,
             view_width, view_height, display.x0, display.y0, width, height);
    if (NATIVE_ROWS) {
        ESP_LOGI(TAG, "native scan order: %d pixels x %d rows, %d rows per DMA strip",
                 view_height, view_width, DMA_ROWS);
    } else if (SCALE_ON_FLUSH) {
        ESP_LOGI(TAG, "ST7796S: QVGA double buffer, scale into %d-row DMA strips", DMA_ROWS);
    }
    xSemaphoreGive(display.idle);
    if (xTaskCreatePinnedToCore(lcd_task, "lcd_flush", 4096, NULL, 5, &display.worker, 0) != pdPASS) {
        preview_display_deinit();
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

static esp_err_t decode_jpeg(const camera_fb_t *frame, const uint16_t **pixels)
{
    if (!SCALE_ON_FLUSH && !display.decoded) {
        const uint32_t internal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
        if (heap_caps_get_free_size(internal) >= FRAME_BYTES + 96 * 1024) {
            display.decoded = heap_caps_malloc(FRAME_BYTES, internal);
        }
        if (!display.decoded) {
            display.decoded = heap_caps_malloc(FRAME_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        }
        ESP_RETURN_ON_FALSE(display.decoded, ESP_ERR_NO_MEM, TAG, "JPEG output allocation failed");
    }
    uint16_t *output = SCALE_ON_FLUSH ? display.back : display.decoded;
    esp_jpeg_image_cfg_t config = {
        .indata = frame->buf,
        .indata_size = frame->len,
        .outbuf = (uint8_t *)output,
        .outbuf_size = FRAME_BYTES,
        .out_format = JPEG_IMAGE_FORMAT_RGB565,
        .out_scale = JPEG_IMAGE_SCALE_0,
        .flags.swap_color_bytes = 1,
    };
#if CONFIG_LCD_MODULE_35 && CONFIG_JD_USE_ROM
    /* Reuse the ROM TJpgDec workspace instead of allocating it per frame. */
    const size_t work_bytes = 3100;
    if (!display.jpeg_work) {
        display.jpeg_work = heap_caps_malloc(work_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        ESP_RETURN_ON_FALSE(display.jpeg_work, ESP_ERR_NO_MEM, TAG, "JPEG workspace allocation failed");
    }
    config.advanced.working_buffer = display.jpeg_work;
    config.advanced.working_buffer_size = work_bytes;
#endif
    esp_jpeg_image_output_t image = {0};
    ESP_RETURN_ON_ERROR(esp_jpeg_decode(&config, &image), TAG, "JPEG decode failed");
    ESP_RETURN_ON_FALSE(image.width == FRAME_WIDTH && image.height == FRAME_HEIGHT &&
                        image.output_len == FRAME_BYTES,
                        ESP_ERR_INVALID_SIZE, TAG, "expected a QVGA frame");
    *pixels = output;
    return ESP_OK;
}

esp_err_t preview_display_draw(const camera_fb_t *frame)
{
    ESP_RETURN_ON_FALSE(frame && frame->buf && frame->len, ESP_ERR_INVALID_ARG, TAG, "empty frame");
    const uint16_t *pixels;
    if (frame->format == PIXFORMAT_JPEG) {
        ESP_RETURN_ON_ERROR(decode_jpeg(frame, &pixels), TAG, "invalid JPEG frame");
    } else {
        ESP_RETURN_ON_FALSE(preview_valid_rgb565(frame), ESP_ERR_INVALID_SIZE, TAG, "invalid RGB565 frame");
        /* OV3640 is already in LCD byte order. The camera owns this buffer
         * until the entire view has been copied into the back buffer. */
        pixels = (const uint16_t *)frame->buf;
    }
    if (SCALE_ON_FLUSH) {
        /* JPEG already decoded into back. Copy raw data before returning the camera buffer. */
        if (pixels != display.back) memcpy(display.back, pixels, FRAME_BYTES);
    } else if (NATIVE_ROWS) {
        pack_native_rows(display.back, pixels, display.width, display.height, display.x_map);
    } else {
        for (int y = 0; y < display.height; ++y) {
            scale_row(display.back + y * display.width, pixels, y);
        }
    }

    /* Only exchange complete frames. The worker never reads the back buffer. */
    xSemaphoreTake(display.idle, portMAX_DELAY);
    uint16_t *old = display.front;
    display.front = display.back;
    display.back = old;
#if CONFIG_PREVIEW_QSPI_TE
    static bool te_initialized;
    if (!te_initialized) {
        init_te();
        te_initialized = true;
    }
#endif
    xTaskNotifyGive(display.worker);
    if (!display.first_frame_sent) {
        xSemaphoreTake(display.idle, portMAX_DELAY);
        const esp_err_t result = display.result;
        display.first_frame_sent = result == ESP_OK;
        xSemaphoreGive(display.idle);
        return result;
    }
    return ESP_OK;
}
