# Upstream Waveshare firmware

This project uses the [Waveshare ESP32-S3-DualEye-Touch-LCD-1.28 factory music application](https://github.com/waveshareteam/ESP32-S3-DualEye-Touch-LCD-1.28/tree/c0eebfcbf7abebdaecfbed360a7e7c696df49440/examples/esp-idf/LCD_06_Music_Player). The build uses the original Waveshare sources and bundled ESP-SR and MP3 playback components and retains their copyright and license notices.

The factory application opens the SD-card music player and onboard diagnostics on the two 240 × 240 displays. Use an SD card containing MP3 files for music playback. The retained source also contains Waveshare's alternate eye animation example, which the factory startup does not activate.
