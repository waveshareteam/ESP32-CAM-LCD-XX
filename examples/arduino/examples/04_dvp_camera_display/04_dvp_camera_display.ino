#include <Arduino.h>
#include <CamLCD_Drivers.h>
#include "config.h"

extern "C" {
#include "src/camera_preview.h"
}

void setup() {
  Serial.begin(115200);
  Serial.printf("DVP preview: %s\n", CONFIG_LCD_MODULE_NAME);
  if (!psramFound()) {
    Serial.println("PSRAM unavailable. Enable PSRAM in Tools.");
    return;
  }
  camera_preview_start();
}

void loop() {
  // Capture and display run on the original FreeRTOS tasks.
  delay(1000);
}
