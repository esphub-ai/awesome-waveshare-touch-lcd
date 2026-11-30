# Upstream Waveshare firmware

This project uses the [Waveshare ESP32-S3-Touch-LCD-2 native OV5640 camera preview](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-2/tree/20fe5d7ca263321e005d36e4bec72b9c793df6f4/examples/esp-idf/05_lvgl_camera). The upstream repository at this commit has no license file. The build fetches the original source directly and retains its notices.

The simulator injects the [LVGL v9.5.0 JPEG example's flower photograph](https://github.com/lvgl/lvgl/blob/v9.5.0/examples/libs/libjpeg_turbo/flower.jpg) as a mock camera frame. The preview is rendered by Waveshare's original LVGL v8 code.
