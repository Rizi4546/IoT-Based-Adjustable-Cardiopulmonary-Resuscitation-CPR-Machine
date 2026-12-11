ARDUINO IDE SETUP
1. Open cpr_firmware/cpr_firmware.ino (the .ino, config.h and dsp.h must stay in the same folder).
2. Boards Manager: install "esp32 by Espressif Systems" version 2.0.17 (NOT 3.x - the code uses the 2.x API).
3. Tools > Board > ESP32 Arduino > "ESP32 Dev Module".
4. Library Manager, install: HX711 (bogde), VL53L0X (Pololu), SparkFun MAX3010x Pulse and Proximity Sensor Library,
   OneWire, DallasTemperature, Adafruit GFX Library, Adafruit SSD1306, PubSubClient.
5. Edit config.h: WIFI_SSID, WIFI_PASS, MQTT_HOST.
6. Switch the machine's SW1 OFF (USB powers the ESP32 alone), pick the port, click Upload.
7. Serial Monitor at 115200 baud, line ending "Newline".
