# Upstream sources

Factory Test software and assets are from Waveshare and the original component authors.
Their copyright and license notices remain in the downloaded source archives.

- [ESP32-S3-Touch-LCD-1.46 Factory Test](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.46/tree/119d787ed8361a0d4764fce58e34b74e658adc66/examples/esp-idf/ESP32-S3-Touch-LCD-1.46-Test)
- [ESP32-S3-Touch-LCD-1.85 Factory Test](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.85/tree/de5f0ac66b850a23e52ec59fd404289e35be8efb/examples/esp-idf/ESP32-S3-Touch-LCD-1.85-Test)
- [ESP32-S3-Touch-LCD-1.85C Factory Test](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.85C/tree/27314d3f9f169bc42864fd93433636ec404ab097/ESP-IDF/ESP32-S3-Touch-LCD-1.85C-Test)

The original `flash_test` FAT partition is unused by these factory builds. The diagnostic
reads the physical flash size and the music application uses the SD card. The OTA
layout carries the original ESP-SR `model` image and retains a 116 KiB LittleFS `data` partition.
