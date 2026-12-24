#include <Arduino.h>
#include <WiFi.h>
#include <CamLCD_Drivers.h>
#include "config.h"

extern "C" esp_err_t video_camera_init(void);
extern "C" esp_err_t video_server_start(void);

static bool started;
static bool connected;
static uint32_t lastAttempt;

void setup() {
  Serial.begin(115200);
  if (!WIFI_SSID[0]) {
    Serial.println("Set WIFI_SSID and WIFI_PASSWORD in wifi_local.h");
    return;
  }
  if (!psramFound()) {
    Serial.println("PSRAM unavailable. Enable PSRAM in Tools.");
  } else {
    const esp_err_t result = video_camera_init();
    if (result != ESP_OK) Serial.printf("Camera: %s\n", esp_err_to_name(result));
  }
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  lastAttempt = millis();
  Serial.println("Connecting to Wi-Fi...");
}

void loop() {
  delay(500);
  if (!WIFI_SSID[0]) return;
  if (!WiFi.isConnected()) {
    connected = false;
    if (millis() - lastAttempt >= 20000) {
      lastAttempt = millis();
      WiFi.reconnect();
    }
    return;
  }
  if (connected) return;
  WiFi.setSleep(false);
  if (!started) {
    ESP_ERROR_CHECK(video_server_start());
    started = true;
  }
  connected = true;
  const String ip = WiFi.localIP().toString();
  Serial.printf("Web: http://%s/  http://%s.local/\n", ip.c_str(), CONFIG_EXAMPLE_MDNS_HOST_NAME);
  Serial.printf("MJPEG: http://%s:81/stream\n", ip.c_str());
}
