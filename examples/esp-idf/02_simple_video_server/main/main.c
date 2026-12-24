/*
 * ESP32-CAM-LCD-XX camera web server
 *
 * This board uses a classic ESP32-WROVER and a parallel DVP camera.  The
 * original esp_video implementation only supports newer LCD_CAM hardware;
 * this implementation uses esp32-camera (the ESP32 I2S camera driver).
 */

#include <errno.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "custom_io_expander_ch32v003.h"
#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "esp_camera.h"
#include "esp_check.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_io_expander.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "img_converters.h"
#include "mdns.h"
#include "nvs_flash.h"
#include "protocol_examples_common.h"
#include "sdkconfig.h"
#include "lwip/apps/netbiosns.h"
#include "lwip/sockets.h"

#define CAMERA_SCCB_SCL_GPIO        23
#define CAMERA_SCCB_SDA_GPIO        25
#define CAMERA_XCLK_GPIO            2
#define CAMERA_PCLK_GPIO            21
#define CAMERA_VSYNC_GPIO           22
#define CAMERA_HREF_GPIO            26
#define CAMERA_D0_GPIO              32
#define CAMERA_D1_GPIO              35
#define CAMERA_D2_GPIO              34
#define CAMERA_D3_GPIO              5
#define CAMERA_D4_GPIO              39
#define CAMERA_D5_GPIO              18
#define CAMERA_D6_GPIO              36
#define CAMERA_D7_GPIO              19

/* CH32V003 IO expander shares the camera SCCB bus, per the schematic. */
#define EXIO_I2C_PORT                I2C_NUM_1
#define EXIO_I2C_ADDRESS             0x24
#define EXIO_CAMERA_PWDN             IO_EXPANDER_PIN_NUM_2
#define EXIO_BAT_ADC_ENABLE          IO_EXPANDER_PIN_NUM_4

#define CAMERA_FRAME_BUFFER_COUNT   CONFIG_EXAMPLE_CAMERA_FRAME_BUFFER_COUNT
#define CAMERA_STREAM_FRAME_RATE    CONFIG_EXAMPLE_CAMERA_STREAM_FRAME_RATE
#define JPEG_QUALITY_PERCENT        CONFIG_EXAMPLE_JPEG_COMPRESSION_QUALITY
#define CAMERA_XCLK_TIMER          LEDC_TIMER_1
#define CAMERA_XCLK_CHANNEL        LEDC_CHANNEL_1
#define STREAM_STATS_PERIOD_US     2000000LL
#define STREAM_FRAME_PERIOD_US     (1000000LL / CAMERA_STREAM_FRAME_RATE)
#define STREAM_HEADER_SPACE        128
#define CAMERA_XCLK_FREQ_HZ         CONFIG_EXAMPLE_CAMERA_XCLK_FREQ_HZ
#define HTTP_PART_BOUNDARY          CONFIG_EXAMPLE_HTTP_PART_BOUNDARY
#define MDNS_INSTANCE               CONFIG_EXAMPLE_MDNS_INSTANCE
#define MDNS_HOST_NAME              CONFIG_EXAMPLE_MDNS_HOST_NAME

static const char *TAG = "camera_web";
static const char *STREAM_CONTENT_TYPE = "multipart/x-mixed-replace;boundary=" HTTP_PART_BOUNDARY;
static const char *STREAM_BOUNDARY = "\r\n--" HTTP_PART_BOUNDARY "\r\n";
static const char *STREAM_PART = "%sContent-Type: image/jpeg\r\nContent-Length: %zu\r\n\r\n";

extern const uint8_t index_html_gz_start[] asm("_binary_index_html_gz_start");
extern const uint8_t index_html_gz_end[] asm("_binary_index_html_gz_end");
extern const uint8_t loading_jpg_gz_start[] asm("_binary_loading_jpg_gz_start");
extern const uint8_t loading_jpg_gz_end[] asm("_binary_loading_jpg_gz_end");
extern const uint8_t favicon_ico_gz_start[] asm("_binary_favicon_ico_gz_start");
extern const uint8_t favicon_ico_gz_end[] asm("_binary_favicon_ico_gz_end");
extern const uint8_t assets_index_js_gz_start[] asm("_binary_index_js_gz_start");
extern const uint8_t assets_index_js_gz_end[] asm("_binary_index_js_gz_end");
extern const uint8_t assets_index_css_gz_start[] asm("_binary_index_css_gz_start");
extern const uint8_t assets_index_css_gz_end[] asm("_binary_index_css_gz_end");

static atomic_int s_jpeg_quality_percent = JPEG_QUALITY_PERCENT;
static int s_quality_limit = JPEG_QUALITY_PERCENT;
static SemaphoreHandle_t s_encoder_mutex;
static atomic_uint s_stream_fps_x100;
static i2c_master_bus_handle_t s_camera_i2c_bus;
static esp_io_expander_handle_t s_io_expander;

static framesize_t get_frame_size(void)
{
#if CONFIG_EXAMPLE_CAMERA_FRAME_SIZE_VGA
    return FRAMESIZE_VGA;
#elif CONFIG_EXAMPLE_CAMERA_FRAME_SIZE_SVGA
    return FRAMESIZE_SVGA;
#else
    return FRAMESIZE_QVGA;
#endif
}

/* esp32-camera uses 0 (best) through 63 (most compressed). */
static int percent_to_sensor_quality(int percent)
{
    if (percent < 1) {
        percent = 1;
    } else if (percent > 100) {
        percent = 100;
    }
    return ((100 - percent) * 63 + 49) / 99;
}

static const char *frame_size_name(framesize_t size)
{
    switch (size) {
    case FRAMESIZE_QVGA:
        return "QVGA 320x240";
    case FRAMESIZE_SVGA:
        return "SVGA 800x600";
    case FRAMESIZE_VGA:
    default:
        return "VGA 640x480";
    }
}

static esp_err_t init_camera_i2c_bus(void)
{
    const i2c_master_bus_config_t config = {
        .i2c_port = EXIO_I2C_PORT,
        .sda_io_num = CAMERA_SCCB_SDA_GPIO,
        .scl_io_num = CAMERA_SCCB_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    return i2c_new_master_bus(&config, &s_camera_i2c_bus);
}

static void init_io_expander(void)
{
    esp_err_t ret = custom_io_expander_new_i2c_ch32v003(s_camera_i2c_bus,
                                                          EXIO_I2C_ADDRESS,
                                                          &s_io_expander);
    if (ret != ESP_OK) {
        /* The camera must remain usable if the CH32 has no firmware or is absent. */
        ESP_LOGW(TAG, "CH32V003 IO expander (0x%02X) is unavailable: %s",
                 EXIO_I2C_ADDRESS, esp_err_to_name(ret));
        s_io_expander = NULL;
        return;
    }

    const uint32_t output_mask = EXIO_CAMERA_PWDN | EXIO_BAT_ADC_ENABLE;
    ret = esp_io_expander_set_dir(s_io_expander, output_mask, IO_EXPANDER_OUTPUT);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "configure CH32V003 output pins failed: %s", esp_err_to_name(ret));
        return;
    }

    /* Both OV modules use an active-high PWDN signal. */
    ret = esp_io_expander_set_level(s_io_expander, EXIO_CAMERA_PWDN, 0);
    if (ret == ESP_OK) {
        ret = esp_io_expander_set_level(s_io_expander, EXIO_BAT_ADC_ENABLE, 0);
    }
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "set CH32V003 default levels failed: %s", esp_err_to_name(ret));
        return;
    }

    ESP_LOGI(TAG, "CH32V003 IO expander is ready on I2C 0x%02X", EXIO_I2C_ADDRESS);
}

static esp_err_t start_camera_clock(void)
{
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_1_BIT,
        .timer_num = CAMERA_XCLK_TIMER,
        .freq_hz = CAMERA_XCLK_FREQ_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    const ledc_channel_config_t channel = {
        .gpio_num = CAMERA_XCLK_GPIO,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = CAMERA_XCLK_CHANNEL,
        .timer_sel = CAMERA_XCLK_TIMER,
        .duty = 1,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "configure XCLK timer failed");
    return ledc_channel_config(&channel);
}

/* Both modules answer at 0x3c. Select the capture format before I2S starts. */
static esp_err_t probe_camera(uint16_t *pid)
{
    const i2c_device_config_t dev = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = OV3660_SCCB_ADDR,
        .scl_speed_hz = CONFIG_SCCB_CLK_FREQ,
    };
    i2c_master_dev_handle_t handle;
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(s_camera_i2c_bus, &dev, &handle), TAG, "add camera probe failed");
    uint8_t id[2];
    esp_err_t ret = ESP_OK;
    for (unsigned i = 0; i < sizeof(id); ++i) {
        const uint8_t reg[] = {0x30, 0x0a + i};
        ret = i2c_master_transmit_receive(handle, reg, sizeof(reg), &id[i], 1, 50);
        if (ret != ESP_OK) break;
    }
    ESP_RETURN_ON_ERROR(i2c_master_bus_rm_device(handle), TAG, "remove camera probe failed");
    if (ret != ESP_OK) return ret;

    *pid = (id[0] << 8) | id[1];
    ESP_LOGI(TAG, "Camera raw PID=0x%04x", *pid);
    if ((*pid & 0xfff0) == OV3640_PID) *pid = OV3640_PID;
    if (*pid == 0 || *pid == 0xffff) return ESP_ERR_INVALID_RESPONSE;
    return (*pid == OV3640_PID || *pid == OV3660_PID) ? ESP_OK : ESP_ERR_NOT_SUPPORTED;
}

static bool valid_ov3640_frame(const camera_fb_t *fb)
{
    return fb && fb->buf && fb->format == PIXFORMAT_RGB565 && fb->width == 320 &&
           fb->height == 240 && fb->len == fb->width * fb->height * 2;
}

static bool set_flicker_reg(sensor_t *sensor, int reg, int mask, int value)
{
    if (sensor->set_reg(sensor, reg, mask, value) == 0 &&
        sensor->get_reg(sensor, reg, mask) == value) {
        return true;
    }
    ESP_LOGW(TAG, "OV%04x 50 Hz anti-flicker failed at register 0x%04x", sensor->id.PID, reg);
    return false;
}

static void configure_50hz(sensor_t *sensor)
{
    const bool ov3640 = sensor->id.PID == OV3640_PID;
    const uint32_t xclk = ledc_get_freq(LEDC_LOW_SPEED_MODE, CAMERA_XCLK_TIMER);
    if (!sensor->get_reg || !sensor->set_reg || !xclk) {
        ESP_LOGW(TAG, "OV%04x 50 Hz anti-flicker unavailable", sensor->id.PID);
        return;
    }

    const int hts = sensor->get_reg(sensor, ov3640 ? 0x3028 : 0x380c, 0xffff);
    const int vts = sensor->get_reg(sensor, ov3640 ? 0x302a : 0x380e, 0xffff);
    const int extra = ov3640 ? sensor->get_reg(sensor, 0x302c, 0xff) : 0;
    if (hts < 2048 || hts > 4095 || extra < 0 || vts < (ov3640 ? 1536 : 768) || vts > 4095) {
        ESP_LOGW(TAG, "OV%04x 50 Hz anti-flicker: invalid timing %d+%d x %d", sensor->id.PID, hts, extra, vts);
        return;
    }

    /* One 50 Hz half-cycle is 10 ms. Use the factory OV3640 clock ratio and
     * esp32-camera 2.1.8's OV3660 JPEG PLL preset (24x at 16 MHz, else 30x). */
    const int multiplier = ov3640 ? 7 : (sensor->xclk_freq_hz == 16000000 ? 24 : 30);
    const int divisor = (ov3640 ? 3 : 12) * (hts + extra) * 100;
    const int step = (xclk * multiplier + divisor / 2) / divisor;
    if (step < 1 || step > (ov3640 ? 0xffff : 0x03ff)) {
        ESP_LOGW(TAG, "OV%04x 50 Hz anti-flicker: invalid step %d", sensor->id.PID, step);
        return;
    }
    /* The six-bit limit is zero-based on OV3640 and direct on OV3660. */
    const int max_bands = ov3640 ? 64 : 63;
    int bands = (vts - 4) / step;
    if (bands < 1) {
        ESP_LOGW(TAG, "OV%04x 50 Hz anti-flicker: invalid band count %d", sensor->id.PID, bands);
        return;
    }
    if (bands > max_bands) bands = max_bands;

    /* Program the step and exposure limit before forcing manual 50 Hz selection. */
    if (ov3640) {
        if (!set_flicker_reg(sensor, 0x3070, 0xffff, step) ||
            !set_flicker_reg(sensor, 0x301c, 0x3f, bands - 1) ||
            !set_flicker_reg(sensor, 0x3014, 0xc1, 0x81) ||
            !set_flicker_reg(sensor, 0x3013, 0x20, 0x20)) return;
    } else {
        if (!set_flicker_reg(sensor, 0x3a08, 0x03ff, step) ||
            !set_flicker_reg(sensor, 0x3a0e, 0x3f, bands) ||
            !set_flicker_reg(sensor, 0x3c00, 0x04, 0x04) ||
            !set_flicker_reg(sensor, 0x3c01, 0x80, 0x80) ||
            !set_flicker_reg(sensor, 0x3a00, 0x20, 0x20)) return;
    }
    ESP_LOGI(TAG, "OV%04x 50 Hz anti-flicker: step=%d lines, bands=%d, XCLK=%" PRIu32 " Hz",
             sensor->id.PID, step, bands, xclk);
}

static void tune_ov3640(sensor_t *sensor)
{
#ifdef CONFIG_EXAMPLE_OV3640_INDOOR_WB
    /* Match the OV3660 ceiling samples relative to green. The driver's Home
     * gains (82/64/88) gave a cyan cast under the test room lighting. */
    const int red = 94, green = 64, blue = 80;
    if (sensor->set_whitebal(sensor, 0) == 0 &&
        sensor->set_reg(sensor, 0x33a7, 0xff, red) == 0 &&
        sensor->set_reg(sensor, 0x33a8, 0xff, green) == 0 &&
        sensor->set_reg(sensor, 0x33a9, 0xff, blue) == 0 &&
        sensor->get_reg(sensor, 0x332b, 0x08) == 0x08 &&
        sensor->get_reg(sensor, 0x33a7, 0xff) == red &&
        sensor->get_reg(sensor, 0x33a8, 0xff) == green &&
        sensor->get_reg(sensor, 0x33a9, 0xff) == blue) {
        ESP_LOGI(TAG, "OV3640 white balance: fixed indoor RGB=%d/%d/%d", red, green, blue);
        return;
    }
    ESP_LOGW(TAG, "OV3640 indoor white balance failed, restoring auto mode");
#endif
    if (sensor->set_wb_mode(sensor, 0) == 0 && sensor->get_reg(sensor, 0x332b, 0x08) == 0) {
        ESP_LOGI(TAG, "OV3640 white balance: auto (Simple AWB)");
    } else {
        ESP_LOGW(TAG, "OV3640 auto white balance could not be verified");
    }
}

static void tune_ov3660(sensor_t *sensor)
{
    /* Start from the 1.46-3640 factory profile and lower AE and contrast one step. */
    int result = sensor->set_special_effect(sensor, 0);
    result |= sensor->set_wb_mode(sensor, 0);
    result |= sensor->set_whitebal(sensor, 1);
    result |= sensor->set_awb_gain(sensor, 1);
    result |= sensor->set_gain_ctrl(sensor, 1);
    result |= sensor->set_exposure_ctrl(sensor, 1);
    result |= sensor->set_aec2(sensor, 0);
    result |= sensor->set_ae_level(sensor, -1);
    result |= sensor->set_brightness(sensor, 0);
    result |= sensor->set_contrast(sensor, 1);
    result |= sensor->set_saturation(sensor, 4);
    if (result != 0) {
        ESP_LOGW(TAG, "Some OV3660 image settings failed");
    } else {
        ESP_LOGI(TAG, "OV3660 white balance: auto, AE=-1, contrast=1, saturation=4");
    }
}

static esp_err_t init_sensor(uint16_t pid, int xclk_hz)
{
    const bool rgb565 = pid == OV3640_PID;
    const camera_config_t config = {
        .pin_pwdn = -1,
        .pin_reset = -1,
        .pin_xclk = -1, // Keep XCLK running from the PID probe through capture.
        .pin_sccb_sda = -1,
        .pin_sccb_scl = -1,
        .pin_d7 = CAMERA_D7_GPIO,
        .pin_d6 = CAMERA_D6_GPIO,
        .pin_d5 = CAMERA_D5_GPIO,
        .pin_d4 = CAMERA_D4_GPIO,
        .pin_d3 = CAMERA_D3_GPIO,
        .pin_d2 = CAMERA_D2_GPIO,
        .pin_d1 = CAMERA_D1_GPIO,
        .pin_d0 = CAMERA_D0_GPIO,
        .pin_vsync = CAMERA_VSYNC_GPIO,
        .pin_href = CAMERA_HREF_GPIO,
        .pin_pclk = CAMERA_PCLK_GPIO,
        .xclk_freq_hz = xclk_hz,
        .ledc_timer = CAMERA_XCLK_TIMER,
        .ledc_channel = CAMERA_XCLK_CHANNEL,
        .pixel_format = rgb565 ? PIXFORMAT_RGB565 : PIXFORMAT_JPEG,
        .frame_size = rgb565 ? FRAMESIZE_QVGA : get_frame_size(),
        .jpeg_quality = percent_to_sensor_quality(JPEG_QUALITY_PERCENT),
        .fb_count = CAMERA_FRAME_BUFFER_COUNT,
        .fb_location = CAMERA_FB_IN_PSRAM,
        .grab_mode = CAMERA_FRAME_BUFFER_COUNT > 1 ? CAMERA_GRAB_LATEST : CAMERA_GRAB_WHEN_EMPTY,
        .sccb_i2c_port = EXIO_I2C_PORT,
    };

    ESP_RETURN_ON_ERROR(esp_camera_init(&config), TAG, "camera initialization failed");

    sensor_t *sensor = esp_camera_sensor_get();
    if (!sensor || sensor->id.PID != pid || sensor->pixformat != config.pixel_format) {
        esp_camera_deinit();
        return ESP_ERR_NOT_SUPPORTED;
    }
    if (sensor->set_vflip(sensor, 1) != 0 || sensor->set_hmirror(sensor, rgb565) != 0) {
        esp_camera_deinit();
        return ESP_FAIL;
    }

    if (rgb565) {
        camera_fb_t *first = esp_camera_fb_get();
        const bool valid = valid_ov3640_frame(first);
        if (first) esp_camera_fb_return(first);
        if (!valid) {
            ESP_RETURN_ON_ERROR(esp_camera_deinit(), TAG, "camera shutdown failed");
            return ESP_ERR_TIMEOUT;
        }
        tune_ov3640(sensor);
    } else {
        tune_ov3660(sensor);
    }
    s_encoder_mutex = xSemaphoreCreateMutex();
    if (!s_encoder_mutex) {
        esp_camera_deinit();
        return ESP_ERR_NO_MEM;
    }
    configure_50hz(sensor);
    ESP_LOGI(TAG, "%s initialized: %s, %s, XCLK=%d Hz",
             rgb565 ? "OV3640" : "OV3660", frame_size_name(config.frame_size),
             rgb565 ? "RGB565 to JPEG" : "hardware JPEG", xclk_hz);
    return ESP_OK;
}

static esp_err_t init_camera(void)
{
    ESP_RETURN_ON_ERROR(start_camera_clock(), TAG, "start XCLK failed");
    vTaskDelay(pdMS_TO_TICKS(40));
    uint16_t pid = 0;
    esp_err_t ret = probe_camera(&pid);
    if (ret != ESP_OK && ret != ESP_ERR_NOT_SUPPORTED && s_io_expander) {
        ESP_LOGW(TAG, "Camera PID read failed, retrying with a PWDN pulse");
        ret = esp_io_expander_set_level(s_io_expander, EXIO_CAMERA_PWDN, 1);
        if (ret == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(30));
            ret = esp_io_expander_set_level(s_io_expander, EXIO_CAMERA_PWDN, 0);
        }
        if (ret == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(100));
            ret = probe_camera(&pid);
        }
    }
    if (ret == ESP_OK && pid == OV3660_PID) {
        ret = init_sensor(pid, CAMERA_XCLK_FREQ_HZ);
    } else if (ret == ESP_OK) {
        /* The ESP32 can drop RGB565 lines at higher pixel clocks. */
        for (int mhz = 14; mhz >= 10; mhz -= 2) {
            ret = ledc_set_freq(LEDC_LOW_SPEED_MODE, CAMERA_XCLK_TIMER, mhz * 1000000);
            if (ret != ESP_OK) break;
            vTaskDelay(pdMS_TO_TICKS(20));
            ret = init_sensor(pid, mhz * 1000000);
            if (ret != ESP_ERR_TIMEOUT) break;
            ESP_LOGW(TAG, "OV3640 first frame missing or incomplete at %d MHz", mhz);
        }
    }
    if (ret != ESP_OK) ledc_stop(LEDC_LOW_SPEED_MODE, CAMERA_XCLK_CHANNEL, 0);
    return ret;
}

static esp_err_t static_file_handler(httpd_req_t *req)
{
    if (strcmp(req->uri, "/") == 0) {
        httpd_resp_set_type(req, "text/html");
        httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
        return httpd_resp_send(req, (const char *)index_html_gz_start, index_html_gz_end - index_html_gz_start);
    }
    if (strcmp(req->uri, "/loading.jpg") == 0) {
        httpd_resp_set_type(req, "image/jpeg");
        httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
        return httpd_resp_send(req, (const char *)loading_jpg_gz_start, loading_jpg_gz_end - loading_jpg_gz_start);
    }
    if (strcmp(req->uri, "/favicon.ico") == 0) {
        httpd_resp_set_type(req, "image/x-icon");
        httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
        return httpd_resp_send(req, (const char *)favicon_ico_gz_start, favicon_ico_gz_end - favicon_ico_gz_start);
    }
    if (strcmp(req->uri, "/assets/index.js") == 0) {
        httpd_resp_set_type(req, "application/javascript");
        httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
        return httpd_resp_send(req, (const char *)assets_index_js_gz_start, assets_index_js_gz_end - assets_index_js_gz_start);
    }
    if (strcmp(req->uri, "/assets/index.css") == 0) {
        httpd_resp_set_type(req, "text/css");
        httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
        return httpd_resp_send(req, (const char *)assets_index_css_gz_start, assets_index_css_gz_end - assets_index_css_gz_start);
    }

    httpd_resp_send_404(req);
    return ESP_FAIL;
}

static esp_err_t camera_info_handler(httpd_req_t *req)
{
    sensor_t *sensor = esp_camera_sensor_get();
    ESP_RETURN_ON_FALSE(sensor, ESP_FAIL, TAG, "camera is not initialized");

    cJSON *root = cJSON_CreateObject();
    cJSON *cameras = cJSON_CreateArray();
    cJSON *camera = cJSON_CreateObject();
    cJSON *resolution_json = cJSON_CreateObject();
    cJSON *formats = cJSON_CreateArray();
    cJSON *format = cJSON_CreateObject();
    cJSON *quality = cJSON_CreateObject();
    ESP_RETURN_ON_FALSE(root && cameras && camera && resolution_json && formats && format && quality,
                        ESP_ERR_NO_MEM, TAG, "allocate camera information failed");

    cJSON_AddNumberToObject(camera, "index", 0);
    cJSON_AddStringToObject(camera, "src", ":81/stream");
    cJSON_AddNumberToObject(camera, "currentFrameRate", atomic_load(&s_stream_fps_x100) / 100.0);
    cJSON_AddNumberToObject(camera, "currentImageFormat", 0);
    cJSON_AddStringToObject(camera, "currentImageFormatDescription", frame_size_name(sensor->status.framesize));
    cJSON_AddNumberToObject(resolution_json, "width", resolution[sensor->status.framesize].width);
    cJSON_AddNumberToObject(resolution_json, "height", resolution[sensor->status.framesize].height);
    cJSON_AddItemToObject(camera, "currentResolution", resolution_json);
    cJSON_AddNumberToObject(camera, "currentQuality", atomic_load(&s_jpeg_quality_percent));

    cJSON_AddNumberToObject(format, "id", 0);
    cJSON_AddStringToObject(format, "description", frame_size_name(sensor->status.framesize));
    cJSON_AddNumberToObject(quality, "min", 1);
    cJSON_AddNumberToObject(quality, "max", 100);
    cJSON_AddNumberToObject(quality, "step", 1);
    cJSON_AddNumberToObject(quality, "default", JPEG_QUALITY_PERCENT);
    cJSON_AddItemToObject(format, "quality", quality);
    cJSON_AddItemToArray(formats, format);
    cJSON_AddItemToObject(camera, "imageFormats", formats);
    cJSON_AddItemToArray(cameras, camera);
    cJSON_AddItemToObject(root, "cameras", cameras);

    char *output = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    ESP_RETURN_ON_FALSE(output, ESP_ERR_NO_MEM, TAG, "serialize camera information failed");

    httpd_resp_set_type(req, "application/json");
    esp_err_t ret = httpd_resp_sendstr(req, output);
    free(output);
    return ret;
}

/* Serialize sensor writes from the settings and MJPEG server tasks. */
static esp_err_t update_quality(sensor_t *sensor, int requested, int adjustment)
{
    xSemaphoreTake(s_encoder_mutex, portMAX_DELAY);
    const int current = atomic_load(&s_jpeg_quality_percent);
    const int limit = requested > 0 ? requested : s_quality_limit;
    int quality = limit;
    if (adjustment && limit > 65) {
        const int floor = limit > 85 ? limit - 20 : 65;
        quality = current + adjustment;
        if (quality < floor) quality = floor;
        if (quality > limit) quality = limit;
    }
    esp_err_t ret = ESP_OK;
    if (quality != current && sensor->pixformat == PIXFORMAT_JPEG &&
        sensor->set_quality(sensor, percent_to_sensor_quality(quality)) != 0) {
        ret = ESP_FAIL;
    }
    if (ret == ESP_OK) {
        s_quality_limit = limit;
        atomic_store(&s_jpeg_quality_percent, quality);
    }
    xSemaphoreGive(s_encoder_mutex);
    return ret;
}

static esp_err_t camera_settings_handler(httpd_req_t *req)
{
    ESP_RETURN_ON_FALSE(req->content_len > 0 && req->content_len <= 256,
                        ESP_ERR_INVALID_SIZE, TAG, "invalid settings payload size");

    char *body = calloc(1, req->content_len + 1);
    ESP_RETURN_ON_FALSE(body, ESP_ERR_NO_MEM, TAG, "allocate settings payload failed");
    int received = httpd_req_recv(req, body, req->content_len);
    if (received <= 0) {
        free(body);
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Unable to read JSON body");
    }

    cJSON *root = cJSON_Parse(body);
    free(body);
    if (!root) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid JSON body");
    }

    cJSON *index = cJSON_GetObjectItem(root, "index");
    cJSON *format = cJSON_GetObjectItem(root, "image_format");
    cJSON *quality = cJSON_GetObjectItem(root, "jpeg_quality");
    if (!cJSON_IsNumber(index) || index->valueint != 0 || !cJSON_IsNumber(format) || format->valueint != 0 ||
        !cJSON_IsNumber(quality)) {
        cJSON_Delete(root);
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Unsupported camera settings");
    }

    int quality_percent = quality->valueint;
    cJSON_Delete(root);
    if (quality_percent < 1 || quality_percent > 100) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "JPEG quality must be from 1 to 100");
    }

    sensor_t *sensor = esp_camera_sensor_get();
    ESP_RETURN_ON_FALSE(sensor, ESP_FAIL, TAG, "camera is not initialized");
    ESP_RETURN_ON_ERROR(update_quality(sensor, quality_percent, 0), TAG, "set JPEG quality failed");
    return httpd_resp_sendstr(req, "OK");
}

typedef struct {
    uint8_t *data; // Leave space before the JPEG for the multipart header.
    size_t capacity, len;
    int64_t capture_us, wait_us, encode_us;
    esp_err_t error;
} jpeg_frame_t;

static size_t append_jpeg(void *arg, size_t index, const void *data, size_t len)
{
    jpeg_frame_t *frame = arg;
    if (!len || frame->error != ESP_OK) return 0;
    /* The encoder ignores short writes, so latch any failure until it returns. */
    if (!data || index != frame->len || len > SIZE_MAX - STREAM_HEADER_SPACE - index) {
        frame->error = ESP_ERR_INVALID_SIZE;
        return 0;
    }
    const size_t needed = STREAM_HEADER_SPACE + index + len;
    if (needed > frame->capacity) {
        size_t capacity = frame->capacity ? frame->capacity * 2 : 16384;
        if (capacity < needed) capacity = needed;
        uint8_t *buf = heap_caps_realloc(frame->data, capacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!buf) {
            frame->error = ESP_ERR_NO_MEM;
            return 0;
        }
        frame->data = buf;
        frame->capacity = capacity;
    }
    memcpy(frame->data + STREAM_HEADER_SPACE + index, data, len);
    frame->len += len;
    return len;
}

static esp_err_t acquire_jpeg(jpeg_frame_t *frame)
{
    const int64_t start_us = esp_timer_get_time();
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) return ESP_ERR_TIMEOUT;
    frame->wait_us = esp_timer_get_time() - start_us;
    frame->capture_us = (int64_t)fb->timestamp.tv_sec * 1000000LL + fb->timestamp.tv_usec;
    frame->len = 0;
    frame->encode_us = 0;
    frame->error = ESP_OK;
    if (fb->format == PIXFORMAT_JPEG) {
        append_jpeg(frame, 0, fb->buf, fb->len);
    } else if (s_encoder_mutex && valid_ov3640_frame(fb)) {
        /* The software encoder shares quantization tables between HTTP tasks. */
        xSemaphoreTake(s_encoder_mutex, portMAX_DELAY);
        const int64_t encode_start_us = esp_timer_get_time();
        bool ok = frame2jpg_cb(fb, atomic_load(&s_jpeg_quality_percent), append_jpeg, frame);
        frame->encode_us = esp_timer_get_time() - encode_start_us;
        xSemaphoreGive(s_encoder_mutex);
        if (!ok && frame->error == ESP_OK) frame->error = ESP_FAIL;
    } else {
        frame->error = ESP_ERR_INVALID_SIZE;
    }
    esp_camera_fb_return(fb);
    if (frame->error != ESP_OK) return frame->error;
    const size_t end = STREAM_HEADER_SPACE + frame->len;
    if (frame->len < 2 || frame->data[end - 2] != 0xff || frame->data[end - 1] != 0xd9) return ESP_FAIL;
    return ESP_OK;
}

static esp_err_t capture_handler(httpd_req_t *req)
{
    jpeg_frame_t frame = {0};
    if (acquire_jpeg(&frame) != ESP_OK) {
        heap_caps_free(frame.data);
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Camera capture failed");
    }

    httpd_resp_set_type(req, "image/jpeg");
    esp_err_t ret = httpd_resp_send(req, (const char *)frame.data + STREAM_HEADER_SPACE, frame.len);
    heap_caps_free(frame.data);
    return ret;
}

typedef struct {
    int64_t start_us;
    int64_t last_sent_us, max_gap_us;
    uint32_t frames;
    uint32_t capture_failures;
    size_t bytes;
    size_t max_bytes;
    int64_t wait_us, max_wait_us;
    int64_t encode_us, max_encode_us;
    int64_t send_us, max_send_us;
    int64_t age_us, max_age_us;
} stream_stats_t;

static void report_stream_stats(stream_stats_t *stats, int64_t now_us)
{
    const int64_t elapsed_us = now_us - stats->start_us;
    if (elapsed_us < STREAM_STATS_PERIOD_US) {
        return;
    }

    const double fps = stats->frames * 1000000.0 / elapsed_us;
    atomic_store(&s_stream_fps_x100, (unsigned int)(fps * 100.0 + 0.5));
    const double count = stats->frames ? stats->frames : 1;
    /* Age is measured from the driver's capture timestamp to send return;
     * it does not include the remaining TCP delivery or browser display. */
    ESP_LOGI(TAG, "MJPEG %.2f fps, JPEG avg/max %.1f/%u KiB, "
             "wait %.1f/%.1f ms, encode %.1f/%.1f ms, send %.1f/%.1f ms, age %.1f/%.1f ms, failures=%" PRIu32
             ", quality=%d, max gap=%.1f ms",
             fps, stats->bytes / count / 1024.0, (unsigned int)((stats->max_bytes + 1023) / 1024),
             stats->wait_us / count / 1000.0, stats->max_wait_us / 1000.0,
             stats->encode_us / count / 1000.0, stats->max_encode_us / 1000.0,
             stats->send_us / count / 1000.0, stats->max_send_us / 1000.0,
             stats->age_us / count / 1000.0, stats->max_age_us / 1000.0,
             stats->capture_failures, atomic_load(&s_jpeg_quality_percent), stats->max_gap_us / 1000.0);
    *stats = (stream_stats_t) { .start_us = now_us, .last_sent_us = stats->last_sent_us };
}

typedef struct {
    int64_t send_us;
    unsigned frames;
    unsigned fast_windows;
} stream_rate_t;

static void adapt_stream_quality(sensor_t *sensor, stream_rate_t *rate, int64_t send_us)
{
    /* Ignore isolated stalls. Reduce load quickly, but recover detail slowly. */
    rate->send_us += send_us;
    if (++rate->frames < 6) return;
    const int64_t mean = rate->send_us / rate->frames;
    rate->send_us = 0;
    rate->frames = 0;
    int adjustment = 0;
    /* The factory OV3640 RGB565 profile produces about 8 fps at 14 MHz. */
    int64_t budget_us = STREAM_FRAME_PERIOD_US;
    if (sensor->id.PID == OV3640_PID && budget_us < 125000) budget_us = 125000;
    if (mean > budget_us * 9 / 10) {
        adjustment = mean > budget_us * 3 / 2 ? -5 : -3;
    } else if (mean < budget_us * 3 / 5) {
        if (++rate->fast_windows < 4) return;
        adjustment = 2;
    }
    rate->fast_windows = 0;
    if (adjustment && update_quality(sensor, 0, adjustment) != ESP_OK) {
        ESP_LOGW(TAG, "Unable to adjust JPEG quality");
    }
}

static esp_err_t send_stream_frame(httpd_req_t *req, jpeg_frame_t *frame)
{
    char part[STREAM_HEADER_SPACE];
    int header_len = snprintf(part, sizeof(part), STREAM_PART, STREAM_BOUNDARY, frame->len);
    if (header_len < 0 || (size_t)header_len >= sizeof(part)) {
        return ESP_ERR_INVALID_SIZE;
    }
    char *start = (char *)frame->data + STREAM_HEADER_SPACE - header_len;
    memcpy(start, part, header_len);
    return httpd_resp_send_chunk(req, start, header_len + frame->len);
}

/* One slot each for encoding, the latest complete JPEG and the blocking send. */
#define STREAM_SLOTS 3
typedef struct {
    jpeg_frame_t frames[STREAM_SLOTS];
    QueueHandle_t available, ready;
    SemaphoreHandle_t stopped;
    atomic_bool stop;
} stream_pipe_t;

static void encode_stream_task(void *arg)
{
    stream_pipe_t *pipe = arg;
    while (!atomic_load(&pipe->stop)) {
        jpeg_frame_t *frame, *stale;
        /* At most one frame is in ready and one is held by the sender. */
        xQueueReceive(pipe->available, &frame, portMAX_DELAY);
        frame->error = acquire_jpeg(frame);
        if (xQueueReceive(pipe->ready, &stale, 0) == pdTRUE) {
            xQueueSend(pipe->available, &stale, 0);
        }
        xQueueSend(pipe->ready, &frame, 0);
    }
    xSemaphoreGive(pipe->stopped);
    vTaskDelete(NULL);
}

static bool start_stream_encoder(stream_pipe_t *pipe)
{
    pipe->available = xQueueCreate(STREAM_SLOTS, sizeof(jpeg_frame_t *));
    pipe->ready = xQueueCreate(1, sizeof(jpeg_frame_t *));
    pipe->stopped = xSemaphoreCreateBinary();
    if (!pipe->available || !pipe->ready || !pipe->stopped) return false;
    for (unsigned i = 0; i < STREAM_SLOTS; ++i) {
        jpeg_frame_t *frame = &pipe->frames[i];
        xQueueSend(pipe->available, &frame, 0);
    }
    return xTaskCreate(encode_stream_task, "mjpeg_encode", 8192, pipe, 4, NULL) == pdPASS;
}

static void free_stream_pipe(stream_pipe_t *pipe, bool running)
{
    if (running) {
        atomic_store(&pipe->stop, true);
        xSemaphoreTake(pipe->stopped, portMAX_DELAY);
    }
    if (pipe->stopped) vSemaphoreDelete(pipe->stopped);
    if (pipe->ready) vQueueDelete(pipe->ready);
    if (pipe->available) vQueueDelete(pipe->available);
    for (unsigned i = 0; i < STREAM_SLOTS; ++i) heap_caps_free(pipe->frames[i].data);
}

static esp_err_t stream_handler(httpd_req_t *req)
{
    sensor_t *sensor = esp_camera_sensor_get();
    if (!sensor) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Camera unavailable");
    }
    /* Chunk lengths, MIME headers and JPEG tails are small TCP writes.
     * Send them promptly instead of waiting for Nagle/delayed ACK batching. */
    const int nodelay = 1;
    if (setsockopt(httpd_req_to_sockfd(req), IPPROTO_TCP, TCP_NODELAY,
                   &nodelay, sizeof(nodelay)) < 0) {
        ESP_LOGW(TAG, "enable MJPEG TCP_NODELAY failed: errno=%d", errno);
    }
    ESP_RETURN_ON_ERROR(httpd_resp_set_type(req, STREAM_CONTENT_TYPE), TAG, "set stream type failed");
    ESP_RETURN_ON_ERROR(httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*"), TAG, "set CORS header failed");

    atomic_store(&s_stream_fps_x100, 0);
    stream_stats_t stats = { .start_us = esp_timer_get_time() };
    stream_pipe_t pipe = {0};
    stream_rate_t rate = {0};
    const bool software = sensor->id.PID == OV3640_PID;
    const bool async = software && start_stream_encoder(&pipe);
    if (software && !async) ESP_LOGW(TAG, "Low memory, using synchronous JPEG encoding");
    esp_err_t ret;
    unsigned consecutive_failures = 0;
    unsigned tick_remainder = 0;
    while (true) {
        TickType_t start_tick = xTaskGetTickCount();
        jpeg_frame_t *frame = &pipe.frames[0];
        if (async) {
            xQueueReceive(pipe.ready, &frame, portMAX_DELAY);
            ret = frame->error;
        } else {
            ret = acquire_jpeg(frame);
        }
        if (ret != ESP_OK) {
            if (async) xQueueSend(pipe.available, &frame, 0);
            ESP_LOGW(TAG, "capture frame failed: %s", esp_err_to_name(ret));
            stats.capture_failures++;
            report_stream_stats(&stats, esp_timer_get_time());
            if (++consecutive_failures >= 3) break;
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        consecutive_failures = 0;
        const int64_t send_start_us = esp_timer_get_time();
        ret = send_stream_frame(req, frame);
        const int64_t sent_us = esp_timer_get_time();
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "MJPEG send stopped: %s", esp_err_to_name(ret));
            break;
        }

        const int64_t send_us = sent_us - send_start_us;
        const int64_t age_us = sent_us - frame->capture_us;
        if (stats.last_sent_us && sent_us - stats.last_sent_us > stats.max_gap_us) {
            stats.max_gap_us = sent_us - stats.last_sent_us;
        }
        stats.last_sent_us = sent_us;
        stats.frames++;
        stats.bytes += frame->len;
        if (frame->len > stats.max_bytes) stats.max_bytes = frame->len;
        stats.wait_us += frame->wait_us;
        if (frame->wait_us > stats.max_wait_us) stats.max_wait_us = frame->wait_us;
        stats.encode_us += frame->encode_us;
        if (frame->encode_us > stats.max_encode_us) stats.max_encode_us = frame->encode_us;
        if (async) xQueueSend(pipe.available, &frame, 0);
        stats.send_us += send_us;
        if (send_us > stats.max_send_us) stats.max_send_us = send_us;
        stats.age_us += age_us;
        if (age_us > stats.max_age_us) stats.max_age_us = age_us;
        report_stream_stats(&stats, sent_us);
        adapt_stream_quality(sensor, &rate, send_us);

        /* Pace from this frame's start tick. Never burst to catch up after a stall. */
        tick_remainder += configTICK_RATE_HZ;
        const TickType_t ticks = tick_remainder / CAMERA_STREAM_FRAME_RATE;
        tick_remainder %= CAMERA_STREAM_FRAME_RATE;
        if (ticks) xTaskDelayUntil(&start_tick, ticks);
    }
    free_stream_pipe(&pipe, async);
    atomic_store(&s_stream_fps_x100, 0);
    if (update_quality(sensor, 0, 0) != ESP_OK) {
        ESP_LOGW(TAG, "Unable to restore JPEG quality");
    }
    return ret;
}

static esp_err_t start_web_server(void)
{
    httpd_handle_t httpd = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;
    config.uri_match_fn = httpd_uri_match_wildcard;

    const httpd_uri_t static_files = {
        .uri = "/*", .method = HTTP_GET, .handler = static_file_handler,
    };
    const httpd_uri_t capture = {
        .uri = "/api/capture_image", .method = HTTP_GET, .handler = capture_handler,
    };
    const httpd_uri_t capture_binary = {
        .uri = "/api/capture_binary", .method = HTTP_GET, .handler = capture_handler,
    };
    const httpd_uri_t camera_info = {
        .uri = "/api/get_camera_info", .method = HTTP_GET, .handler = camera_info_handler,
    };
    const httpd_uri_t camera_settings = {
        .uri = "/api/set_camera_config", .method = HTTP_POST, .handler = camera_settings_handler,
    };

    ESP_RETURN_ON_ERROR(httpd_start(&httpd, &config), TAG, "start HTTP server failed");
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(httpd, &capture), TAG, "register capture endpoint failed");
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(httpd, &capture_binary), TAG, "register binary endpoint failed");
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(httpd, &camera_info), TAG, "register camera info endpoint failed");
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(httpd, &camera_settings), TAG, "register camera settings endpoint failed");
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(httpd, &static_files), TAG, "register static-file endpoint failed");

    httpd_handle_t stream_httpd = NULL;
    httpd_config_t stream_config = HTTPD_DEFAULT_CONFIG();
    stream_config.server_port += 1;
    stream_config.ctrl_port += 1;
    stream_config.stack_size = 8192;
    const httpd_uri_t stream = {
        .uri = "/stream", .method = HTTP_GET, .handler = stream_handler,
    };

    ESP_RETURN_ON_ERROR(httpd_start(&stream_httpd, &stream_config), TAG, "start MJPEG server failed");
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(stream_httpd, &stream), TAG, "register stream endpoint failed");
    ESP_LOGI(TAG, "web server started: HTTP %d, MJPEG %d", config.server_port, stream_config.server_port);
    return ESP_OK;
}

static void initialise_mdns(void)
{
    ESP_ERROR_CHECK(mdns_init());
    ESP_ERROR_CHECK(mdns_hostname_set(MDNS_HOST_NAME));
    ESP_ERROR_CHECK(mdns_instance_name_set(MDNS_INSTANCE));
    ESP_ERROR_CHECK(mdns_service_add("ESP32-Camera", "_http", "_tcp", 80, NULL, 0));
}

static void configure_wifi_for_streaming(void)
{
    /* Modem sleep adds variable receive latency that makes an MJPEG feed jitter. */
    esp_err_t ret = esp_wifi_set_ps(WIFI_PS_NONE);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "disable Wi-Fi power save failed: %s", esp_err_to_name(ret));
        return;
    }
    ESP_LOGI(TAG, "Wi-Fi power save disabled for low-latency streaming");
}

void app_main(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }

    ret = init_camera_i2c_bus();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "shared camera/IO-expander I2C bus init failed: %s", esp_err_to_name(ret));
    } else {
        init_io_expander();
        ret = init_camera();
    }

    if (ret != ESP_OK) {
        /*
         * Keep the serial console and HTTP server alive for diagnosis.  A
         * camera wiring/power issue must not turn into an abort/reboot loop.
         */
        ESP_LOGE(TAG, "camera initialization failed: %s", esp_err_to_name(ret));
    }
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    initialise_mdns();
    netbiosns_init();
    netbiosns_set_name(MDNS_HOST_NAME);
    ret = example_connect();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Network connection failed (%s), web server not started", esp_err_to_name(ret));
        return;
    }
    configure_wifi_for_streaming();
    ESP_ERROR_CHECK(start_web_server());

    ESP_LOGI(TAG, "camera web server is ready");
}
