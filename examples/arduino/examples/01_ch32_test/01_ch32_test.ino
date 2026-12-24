#include <Arduino.h>
#include <CamLCD_Drivers.h>

static constexpr uint32_t allPins = 0xff;
static esp_io_expander_handle_t expander;
static i2c_master_bus_handle_t bus;

static bool checkResult(esp_err_t result, const char *operation) {
  if (result == ESP_OK) return true;
  Serial.printf("%s failed: %s\n", operation, esp_err_to_name(result));
  return false;
}

void setup() {
  Serial.begin(115200);
  i2c_master_bus_config_t config = {};
  config.i2c_port = I2C_NUM_0;
  config.sda_io_num = GPIO_NUM_25;
  config.scl_io_num = GPIO_NUM_23;
  config.clk_source = I2C_CLK_SRC_DEFAULT;
  if (!checkResult(i2c_new_master_bus(&config, &bus), "I2C init")) return;
  if (!checkResult(custom_io_expander_new_i2c_ch32v003(
          bus, CUSTOM_IO_EXPANDER_I2C_CH32V003_ADDRESS, &expander), "CH32 init")) return;

  Serial.println("CH32V003: EXIO0-7 output test");
  if (!checkResult(esp_io_expander_set_dir(expander, allPins, IO_EXPANDER_OUTPUT), "Output mode")) return;
  checkResult(esp_io_expander_print_state(expander), "Read outputs");
  for (int i = 1; i <= 10; ++i) {
    for (int level = 0; level <= 1; ++level) {
      Serial.printf("%d/10: EXIO0-7 = %d\n", i, level);
      checkResult(esp_io_expander_set_level(expander, allPins, level), "Set level");
      delay(250);
    }
  }

  if (!checkResult(esp_io_expander_set_dir(expander, allPins, IO_EXPANDER_INPUT), "Input mode")) return;
  checkResult(esp_io_expander_print_state(expander), "Read inputs");
  for (int i = 1; i <= 10; ++i) {
    uint32_t mask = 0;
    if (checkResult(esp_io_expander_get_level(expander, allPins, &mask), "Read level")) {
      Serial.printf("%d/10: input mask = 0x%02X\n", i, (unsigned)mask);
    }
    delay(500);
  }
  Serial.println("CH32V003 test completed");
}

void loop() {
  delay(1000);
}
