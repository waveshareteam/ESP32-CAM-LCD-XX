#include "../config.h"
#include "preview_camera.h"

#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#if CONFIG_LCD_MODULE_185
#define XCLK_TIMER   LEDC_TIMER_0
#define XCLK_CHANNEL LEDC_CHANNEL_0
#define XCLK_HZ      CONFIG_EXAMPLE_CAMERA_XCLK_FREQ_HZ
#else
#define XCLK_TIMER   LEDC_TIMER_1
#define XCLK_CHANNEL LEDC_CHANNEL_1
#define XCLK_HZ      20000000
#endif

static const char *TAG = "preview_camera";
static bool clock_running;
static bool camera_running;

esp_err_t preview_camera_start_clock(void)
{
    if (clock_running) return ESP_OK;
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_1_BIT,
        .timer_num = XCLK_TIMER,
        .freq_hz = XCLK_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    const ledc_channel_config_t channel = {
        .gpio_num = 2,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = XCLK_CHANNEL,
        .timer_sel = XCLK_TIMER,
        .duty = 1,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "XCLK timer failed");
    ESP_RETURN_ON_ERROR(ledc_channel_config(&channel), TAG, "XCLK output failed");
    clock_running = true;
    return ESP_OK;
}

void preview_camera_deinit(void)
{
    if (camera_running) {
        esp_camera_deinit();
        camera_running = false;
    }
    if (clock_running) {
        ledc_stop(LEDC_LOW_SPEED_MODE, XCLK_CHANNEL, 0);
        clock_running = false;
    }
}

/* Both sensors answer at 0x3c. Read the product ID before allocating I2S
 * buffers, since JPEG and raw RGB565 require different DMA configurations. */
static esp_err_t probe_sensor(int port, uint16_t *pid)
{
    i2c_master_bus_handle_t bus;
    ESP_RETURN_ON_ERROR(i2c_master_get_bus_handle(port, &bus), TAG, "shared I2C bus unavailable");
    const i2c_device_config_t device = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = OV3660_SCCB_ADDR,
        .scl_speed_hz = CONFIG_SCCB_CLK_FREQ,
    };
    i2c_master_dev_handle_t handle;
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &device, &handle), TAG, "add PID probe failed");
    esp_err_t ret = ESP_ERR_NOT_FOUND;
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (attempt) vTaskDelay(pdMS_TO_TICKS(40));
        ret = i2c_master_probe(bus, device.device_address, 50);
        if (ret != ESP_OK) continue;
        uint8_t id[2];
        for (int i = 0; i < 2; ++i) {
            const uint8_t reg[] = {0x30, 0x0a + i};
            ret = i2c_master_transmit_receive(handle, reg, sizeof(reg), &id[i], 1, 50);
            if (ret != ESP_OK) break;
        }
        if (ret != ESP_OK) continue;
        const uint16_t raw = (id[0] << 8) | id[1];
        if (raw == 0 || raw == 0xffff) {
            ret = ESP_ERR_INVALID_RESPONSE;
            continue;
        }
        ESP_LOGI(TAG, "SCCB 0x3c raw PID=0x%04X", raw);
        *pid = (raw & 0xfff0) == OV3640_PID ? OV3640_PID : raw;
        break;
    }
    ESP_RETURN_ON_ERROR(i2c_master_bus_rm_device(handle), TAG, "remove PID probe failed");
#if CONFIG_LCD_MODULE_185
    /* Keep the original JPEG driver probe for modules at other addresses. */
    if (ret == ESP_ERR_NOT_FOUND && i2c_master_probe(bus, OV2640_SCCB_ADDR, 50) == ESP_OK) {
        *pid = 0;
        return ESP_OK;
    }
#else
    if (ret == ESP_OK && *pid != OV3660_PID && *pid != OV3640_PID) {
        ESP_LOGE(TAG, "unsupported camera PID=0x%04X", *pid);
        return ESP_ERR_NOT_SUPPORTED;
    }
#endif
    return ret;
}

static esp_err_t configure_ov3660(sensor_t *sensor)
{
    int result = sensor->set_framesize(sensor, FRAMESIZE_QVGA);
    result |= sensor->set_quality(sensor, 6);
    result |= sensor->set_special_effect(sensor, 0);
    result |= sensor->set_wb_mode(sensor, 0);
    result |= sensor->set_whitebal(sensor, 1);
    result |= sensor->set_awb_gain(sensor, 1);
    result |= sensor->set_gain_ctrl(sensor, 1);
    result |= sensor->set_exposure_ctrl(sensor, 1);
    result |= sensor->set_aec2(sensor, 0);
    result |= sensor->set_brightness(sensor, 0);
#if !CONFIG_LCD_MODULE_146 && !CONFIG_LCD_MODULE_185
    result |= sensor->set_ae_level(sensor, -1);
#endif
#if CONFIG_LCD_MODULE_35
    result |= sensor->set_contrast(sensor, 1);
    result |= sensor->set_saturation(sensor, 1);
    result |= sensor->set_sharpness(sensor, 2);
#else
    result |= sensor->set_contrast(sensor, 2);
    result |= sensor->set_saturation(sensor, 4);
#endif
    ESP_RETURN_ON_FALSE(result == 0, ESP_FAIL, TAG, "OV3660 image configuration failed");
    return ESP_OK;
}

static esp_err_t configure_sensor(sensor_t *sensor)
{
    const bool rgb = sensor->id.PID == OV3640_PID;
#if CONFIG_LCD_MODULE_35
    const bool rotated = true;
#else
    const bool rotated = false;
#endif
    if (sensor->id.PID == OV3660_PID) {
        ESP_RETURN_ON_ERROR(configure_ov3660(sensor), TAG, "OV3660 tuning failed");
    } else if (rgb) {
        ESP_RETURN_ON_ERROR(sensor->set_wb_mode(sensor, 0), TAG, "OV3640 auto white balance failed");
    }
#if CONFIG_LCD_MODULE_185
    else if (sensor->id.PID == OV2640_PID) {
        if (sensor->set_bpc) ESP_RETURN_ON_ERROR(sensor->set_bpc(sensor, 1), TAG, "OV2640 BPC failed");
        if (sensor->set_saturation) ESP_RETURN_ON_ERROR(sensor->set_saturation(sensor, 0), TAG, "OV2640 saturation failed");
    } else if (sensor->id.PID == OV5640_PID) {
        ESP_RETURN_ON_FALSE(sensor->set_xclk, ESP_ERR_NOT_SUPPORTED, TAG, "no OV5640 XCLK control");
        ESP_RETURN_ON_ERROR(sensor->set_xclk(sensor, XCLK_TIMER, 16), TAG, "OV5640 XCLK failed");
        ESP_RETURN_ON_ERROR(sensor->set_framesize(sensor, FRAMESIZE_QVGA), TAG, "OV5640 timing failed");
    }
#endif
    if (sensor->set_vflip) {
        ESP_RETURN_ON_ERROR(sensor->set_vflip(sensor, !rotated), TAG, "vertical flip failed");
    }
    /* The OV3640 module has the opposite native horizontal orientation. */
    if (rgb || sensor->id.PID == OV3660_PID) {
        ESP_RETURN_ON_ERROR(sensor->set_hmirror(sensor, rgb != rotated), TAG, "horizontal mirror failed");
    }
    return ESP_OK;
}

static bool set_flicker_reg(sensor_t *sensor, int reg, int mask, int value)
{
    if (sensor->set_reg(sensor, reg, mask, value) == 0 &&
        sensor->get_reg(sensor, reg, mask) == value) {
        return true;
    }
    ESP_LOGW(TAG, "OV%04X 50 Hz anti-flicker failed at 0x%04X", sensor->id.PID, reg);
    return false;
}

static void configure_50hz(sensor_t *sensor)
{
    const bool ov3640 = sensor->id.PID == OV3640_PID;
    if (!ov3640 && sensor->id.PID != OV3660_PID) return;

    const unsigned xclk = ledc_get_freq(LEDC_LOW_SPEED_MODE, XCLK_TIMER);
    if (!sensor->get_reg || !sensor->set_reg || !xclk) {
        ESP_LOGW(TAG, "OV%04X 50 Hz anti-flicker unavailable", sensor->id.PID);
        return;
    }
    const int hts = sensor->get_reg(sensor, ov3640 ? 0x3028 : 0x380c, 0xffff);
    const int vts = sensor->get_reg(sensor, ov3640 ? 0x302a : 0x380e, 0xffff);
    const int extra = ov3640 ? sensor->get_reg(sensor, 0x302c, 0xff) : 0;
    if (hts < 2048 || hts > 4095 || extra < 0 || vts < (ov3640 ? 1536 : 768) || vts > 4095) {
        ESP_LOGW(TAG, "OV%04X invalid 50 Hz timing: HTS=%d+%d VTS=%d", sensor->id.PID, hts, extra, vts);
        return;
    }

    /* One 10 ms illumination cycle in rows. Match the QVGA PLL presets in
     * esp32-camera 2.1.8, including the separate OV3660 16 MHz preset. */
    const unsigned mult = ov3640 ? 7 : (sensor->xclk_freq_hz == 16000000 ? 24 : 30);
    const unsigned divisor = (ov3640 ? 3 : 12) * (hts + extra) * 100;
    const unsigned step = (xclk * mult + divisor / 2) / divisor;
    if (!step || step > (ov3640 ? 0xffffU : 0x03ffU) || step > (unsigned)(vts - 4)) {
        ESP_LOGW(TAG, "OV%04X invalid 50 Hz exposure step %u", sensor->id.PID, step);
        return;
    }
    unsigned bands = (vts - 4) / step;
    const unsigned limit = ov3640 ? 64 : 63;
    if (bands > limit) bands = limit;
    /* OV3640 counts from zero. Change frequency selection only after the
     * exposure step and maximum band count have both been read back. */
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
    ESP_LOGI(TAG, "OV%04X 50 Hz anti-flicker: step=%u lines, bands=%u, XCLK=%u Hz",
             sensor->id.PID, step, bands, xclk);
}

static esp_err_t start_capture(int port, uint16_t pid, int hz)
{
    const bool rgb = pid == OV3640_PID;
    const camera_config_t config = {
        .pin_pwdn = -1, .pin_reset = -1,
        .pin_xclk = -1,  /* Keep the probe clock running across driver restarts. */
        .pin_sccb_sda = -1, .pin_sccb_scl = -1, .sccb_i2c_port = port,
        .pin_d0 = 32, .pin_d1 = 35, .pin_d2 = 34, .pin_d3 = 5,
        .pin_d4 = 39, .pin_d5 = 18, .pin_d6 = 36, .pin_d7 = 19,
        .pin_vsync = 22, .pin_href = 26, .pin_pclk = 21,
        .xclk_freq_hz = hz, .ledc_timer = XCLK_TIMER, .ledc_channel = XCLK_CHANNEL,
        .pixel_format = rgb ? PIXFORMAT_RGB565 : PIXFORMAT_JPEG,
        .frame_size = FRAMESIZE_QVGA, .jpeg_quality = 6,
        .fb_count = 2, .fb_location = CAMERA_FB_IN_PSRAM, .grab_mode = CAMERA_GRAB_LATEST,
    };
    ESP_RETURN_ON_ERROR(esp_camera_init(&config), TAG, "camera initialization failed");
    camera_running = true;
    sensor_t *sensor = esp_camera_sensor_get();
    ESP_RETURN_ON_FALSE(sensor && (!pid || (sensor->id.PID == pid && sensor->slv_addr == OV3660_SCCB_ADDR)) &&
                        (sensor->id.PID == OV3640_PID) == rgb && sensor->pixformat == config.pixel_format,
                        ESP_ERR_INVALID_RESPONSE, TAG, "camera PID or format mismatch");
    ESP_RETURN_ON_ERROR(configure_sensor(sensor), TAG, "sensor setup failed");
    if (rgb) {
        const TickType_t start = xTaskGetTickCount();
        while (!esp_camera_available_frames()) {
            if (xTaskGetTickCount() - start >= pdMS_TO_TICKS(1500)) return ESP_ERR_TIMEOUT;
            vTaskDelay(1);
        }
        camera_fb_t *first = esp_camera_fb_get();
        const bool valid = preview_valid_rgb565(first);
        if (first) esp_camera_fb_return(first);
        if (!valid) return ESP_ERR_INVALID_SIZE;
    }
    configure_50hz(sensor);
    const camera_sensor_info_t *info = esp_camera_sensor_get_info(&sensor->id);
    ESP_LOGI(TAG, "%s ready: PID=0x%04X, %s %dx%d, XCLK=%u Hz", info ? info->name : "camera",
             sensor->id.PID, rgb ? "RGB565" : "JPEG", PREVIEW_WIDTH, PREVIEW_HEIGHT,
             (unsigned)ledc_get_freq(LEDC_LOW_SPEED_MODE, XCLK_TIMER));
    return ESP_OK;
}

static esp_err_t wake_and_probe(int port, esp_err_t (*set_power)(bool), uint16_t *pid)
{
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_RETURN_ON_ERROR(set_power(true), TAG, "release camera PWDN failed");
    vTaskDelay(pdMS_TO_TICKS(40));
    esp_err_t ret = probe_sensor(port, pid);
    if (ret == ESP_OK || ret == ESP_ERR_NOT_SUPPORTED) return ret;

    ESP_LOGW(TAG, "PID read failed (%s), retrying with PWDN pulse", esp_err_to_name(ret));
    ESP_RETURN_ON_ERROR(set_power(false), TAG, "assert camera PWDN failed");
    vTaskDelay(pdMS_TO_TICKS(30));
    ESP_RETURN_ON_ERROR(set_power(true), TAG, "release camera PWDN failed");
    vTaskDelay(pdMS_TO_TICKS(100));
    return probe_sensor(port, pid);
}

esp_err_t preview_camera_init(int i2c_port, esp_err_t (*set_power)(bool))
{
    ESP_RETURN_ON_ERROR(preview_camera_start_clock(), TAG, "start XCLK failed");
    uint16_t pid = 0;
    esp_err_t ret = wake_and_probe(i2c_port, set_power, &pid);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "camera PID probe failed on I2C%d: %s", i2c_port, esp_err_to_name(ret));
    } else if (pid == OV3640_PID) {
        /* Lower the DVP rate only when the ESP32 cannot receive a complete frame. */
        for (int mhz = 14; mhz >= 10; mhz -= 2) {
            ret = ledc_set_freq(LEDC_LOW_SPEED_MODE, XCLK_TIMER, mhz * 1000000);
            if (ret != ESP_OK) break;
            vTaskDelay(pdMS_TO_TICKS(20));
            ret = start_capture(i2c_port, pid, mhz * 1000000);
            if ((ret != ESP_ERR_INVALID_SIZE && ret != ESP_ERR_TIMEOUT) || !camera_running) break;
            ESP_LOGW(TAG, "OV3640 missing or incomplete frame at %d MHz", mhz);
            if (mhz == 10) break;
            ret = esp_camera_deinit();
            camera_running = false;
            if (ret != ESP_OK) break;
        }
    } else {
        ret = start_capture(i2c_port, pid, XCLK_HZ);
    }
    if (ret != ESP_OK) {
        set_power(false);
        preview_camera_deinit();
    }
    return ret;
}
