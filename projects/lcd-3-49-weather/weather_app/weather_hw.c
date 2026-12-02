// SPDX-License-Identifier: MIT
#include "weather_hw.h"
#include "weather_model.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_io_expander_tca9554.h"
#include "esp_lcd_axs15231b.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"

static const char *TAG = "weather_hw";

/* Waveshare ESP32-S3-Touch-LCD-3.49 (V2 PCB) pin map */
#define LCD_HOST          SPI3_HOST
#define PIN_LCD_CS        GPIO_NUM_9
#define PIN_LCD_PCLK      GPIO_NUM_10
#define PIN_LCD_D0        GPIO_NUM_11
#define PIN_LCD_D1        GPIO_NUM_12
#define PIN_LCD_D2        GPIO_NUM_13
#define PIN_LCD_D3        GPIO_NUM_14
#define PIN_BK_LIGHT      GPIO_NUM_42
#define PIN_BOOT_BTN      GPIO_NUM_0

#define PIN_SYS_I2C_SCL   GPIO_NUM_48
#define PIN_SYS_I2C_SDA   GPIO_NUM_47
#define PIN_TOUCH_I2C_SCL GPIO_NUM_18
#define PIN_TOUCH_I2C_SDA GPIO_NUM_17

#define EXIO_TOUCH_INT    IO_EXPANDER_PIN_NUM_0
#define EXIO_BL_EN        IO_EXPANDER_PIN_NUM_1
#define EXIO_LCD_RST      IO_EXPANDER_PIN_NUM_5
#define EXIO_SYS_EN       IO_EXPANDER_PIN_NUM_6

#define TOUCH_I2C_ADDR    0x3B
#define QMI8658_ADDR_PRI  0x6B
#define QMI8658_ADDR_ALT  0x6A

#define QMI_REG_WHOAMI    0x00
#define QMI_REG_CTRL1     0x02
#define QMI_REG_CTRL2     0x03
#define QMI_REG_CTRL5     0x06
#define QMI_REG_CTRL7     0x08
#define QMI_REG_AX_L      0x35
#define QMI_REG_RESET     0x60

#define DMA_STRIP_LINES   64
#define DMA_STRIP_BYTES   (WEATHER_PANEL_W * DMA_STRIP_LINES * 2)

static i2c_master_bus_handle_t s_sys_i2c = NULL;
static i2c_master_bus_handle_t s_touch_i2c = NULL;
static i2c_master_dev_handle_t s_imu_dev = NULL;
static i2c_master_dev_handle_t s_touch_dev = NULL;
static esp_io_expander_handle_t s_exio = NULL;
static esp_lcd_panel_handle_t s_panel = NULL;
static uint16_t *s_dma_strip = NULL;
static SemaphoreHandle_t s_flush_sem = NULL;
static bool s_imu_ok = false;
static bool s_bl_enabled = false;

static const axs15231b_lcd_init_cmd_t s_lcd_init_cmds[] = {
    {0x11, (uint8_t[]){0x00}, 0, 100},
    {0x29, (uint8_t[]){0x00}, 0, 100},
};

static bool IRAM_ATTR flush_done_cb(esp_lcd_panel_io_handle_t io,
                                    esp_lcd_panel_io_event_data_t *edata,
                                    void *user_ctx)
{
    (void)io;
    (void)edata;
    (void)user_ctx;
    BaseType_t woken = pdFALSE;
    if (s_flush_sem) {
        xSemaphoreGiveFromISR(s_flush_sem, &woken);
    }
    return woken == pdTRUE;
}

static esp_err_t qmi_write_reg(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = {reg, val};
    return i2c_master_transmit(s_imu_dev, buf, sizeof(buf), pdMS_TO_TICKS(100));
}

static esp_err_t qmi_read_regs(uint8_t reg, uint8_t *out, size_t len)
{
    return i2c_master_transmit_receive(s_imu_dev, &reg, 1, out, len, pdMS_TO_TICKS(100));
}

static void init_qmi8658(void)
{
    const uint8_t addrs[2] = {QMI8658_ADDR_PRI, QMI8658_ADDR_ALT};
    for (int i = 0; i < 2; i++) {
        i2c_device_config_t cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = addrs[i],
            .scl_speed_hz = 300000,
        };
        if (i2c_master_bus_add_device(s_sys_i2c, &cfg, &s_imu_dev) != ESP_OK) {
            continue;
        }
        uint8_t whoami = 0;
        if (qmi_read_regs(QMI_REG_WHOAMI, &whoami, 1) == ESP_OK && whoami == 0x05) {
            ESP_LOGI(TAG, "QMI8658 detected at 0x%02X (WHO_AM_I=0x%02X)", addrs[i], whoami);
            qmi_write_reg(QMI_REG_RESET, 0xB0);
            vTaskDelay(pdMS_TO_TICKS(20));
            /* CTRL1: ADDR_AI=1 (bit 6), little-endian (bit 5 = 0) */
            qmi_write_reg(QMI_REG_CTRL1, 0x40);
            /* CTRL2: Accel +/-4g (0x10), ODR 125 Hz (0x06) */
            qmi_write_reg(QMI_REG_CTRL2, 0x16);
            /* CTRL5: Accel LPF enabled (bit 0) + LPF mode 3 (0x06) */
            qmi_write_reg(QMI_REG_CTRL5, 0x07);
            /* CTRL7: Enable accelerometer (bit 0) */
            qmi_write_reg(QMI_REG_CTRL7, 0x01);
            s_imu_ok = true;
            return;
        }
        i2c_master_bus_rm_device(s_imu_dev);
        s_imu_dev = NULL;
    }
    ESP_LOGW(TAG, "QMI8658 IMU not found on I2C0");
}

static void init_backlight_pwm(void)
{
    ledc_timer_config_t tcfg = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_8_BIT,
        .timer_num = LEDC_TIMER_3,
        .freq_hz = 50000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK_WITHOUT_ABORT(ledc_timer_config(&tcfg));

    /* Backlight PWM on Waveshare 3.49 V2 is inverted: duty 0 = max brightness, 255 = off */
    ledc_channel_config_t ccfg = {
        .gpio_num = PIN_BK_LIGHT,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_1,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = LEDC_TIMER_3,
        .duty = 25,
        .hpoint = 0,
    };
    ESP_ERROR_CHECK_WITHOUT_ABORT(ledc_channel_config(&ccfg));
}

esp_err_t weather_hw_init(void)
{
    /* Keep backlight PWM pin low initially while TCA9554 BL_EN holds backlight off */
    gpio_config_t bl_pre = {
        .pin_bit_mask = (1ULL << PIN_BK_LIGHT),
        .mode = GPIO_MODE_OUTPUT,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
    };
    gpio_config(&bl_pre);
    gpio_set_level(PIN_BK_LIGHT, 0);

    /* BOOT button (active-low) */
    gpio_config_t btn_cfg = {
        .pin_bit_mask = (1ULL << PIN_BOOT_BTN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&btn_cfg);

    /* System I2C0: TCA9554 + QMI8658 */
    i2c_master_bus_config_t sys_i2c_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_SYS_I2C_SDA,
        .scl_io_num = PIN_SYS_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&sys_i2c_cfg, &s_sys_i2c));

    /* TCA9554 IO Expander (0x20) */
    ESP_ERROR_CHECK(esp_io_expander_new_i2c_tca9554(
        s_sys_i2c, ESP_IO_EXPANDER_I2C_TCA9554_ADDRESS_000, &s_exio));
    ESP_ERROR_CHECK(esp_io_expander_set_dir(s_exio, EXIO_TOUCH_INT, IO_EXPANDER_INPUT));
    ESP_ERROR_CHECK(esp_io_expander_set_dir(
        s_exio, EXIO_BL_EN | EXIO_LCD_RST | EXIO_SYS_EN, IO_EXPANDER_OUTPUT));
    ESP_ERROR_CHECK(esp_io_expander_set_level(s_exio, EXIO_BL_EN, 0));
    ESP_ERROR_CHECK(esp_io_expander_set_level(s_exio, EXIO_LCD_RST | EXIO_SYS_EN, 1));

    /* QMI8658 IMU */
    init_qmi8658();

    /* Touch I2C1: AXS15231B touch controller (0x3B) */
    i2c_master_bus_config_t touch_i2c_cfg = {
        .i2c_port = I2C_NUM_1,
        .sda_io_num = PIN_TOUCH_I2C_SDA,
        .scl_io_num = PIN_TOUCH_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    if (i2c_new_master_bus(&touch_i2c_cfg, &s_touch_i2c) == ESP_OK) {
        i2c_device_config_t tdev = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = TOUCH_I2C_ADDR,
            .scl_speed_hz = 300000,
        };
        if (i2c_master_bus_add_device(s_touch_i2c, &tdev, &s_touch_dev) != ESP_OK) {
            ESP_LOGW(TAG, "Failed to add touch I2C device");
        }
    }

    /* QSPI LCD bus */
    s_flush_sem = xSemaphoreCreateBinary();
    s_dma_strip = (uint16_t *)heap_caps_malloc(DMA_STRIP_BYTES, MALLOC_CAP_DMA);
    if (!s_flush_sem || !s_dma_strip) {
        return ESP_ERR_NO_MEM;
    }

    spi_bus_config_t buscfg = {
        .data0_io_num = PIN_LCD_D0,
        .data1_io_num = PIN_LCD_D1,
        .sclk_io_num = PIN_LCD_PCLK,
        .data2_io_num = PIN_LCD_D2,
        .data3_io_num = PIN_LCD_D3,
        .max_transfer_sz = DMA_STRIP_BYTES,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(LCD_HOST, &buscfg, SPI_DMA_CH_AUTO));

    esp_lcd_panel_io_handle_t panel_io = NULL;
    esp_lcd_panel_io_spi_config_t io_cfg = {
        .cs_gpio_num = PIN_LCD_CS,
        .dc_gpio_num = -1,
        .spi_mode = 3,
        .pclk_hz = 40 * 1000 * 1000,
        .trans_queue_depth = 10,
        .on_color_trans_done = flush_done_cb,
        .lcd_cmd_bits = 32,
        .lcd_param_bits = 8,
        .flags.quad_mode = true,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(LCD_HOST, &io_cfg, &panel_io));

    axs15231b_vendor_config_t vendor_cfg = {
        .init_cmds = s_lcd_init_cmds,
        .init_cmds_size = sizeof(s_lcd_init_cmds) / sizeof(s_lcd_init_cmds[0]),
        .flags.use_qspi_interface = 1,
    };
    esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num = -1,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
        .vendor_config = &vendor_cfg,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_axs15231b(panel_io, &panel_cfg, &s_panel));

    /* Hardware reset pulse via TCA9554 EXIO5 */
    esp_io_expander_set_level(s_exio, EXIO_LCD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(30));
    esp_io_expander_set_level(s_exio, EXIO_LCD_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(250));
    esp_io_expander_set_level(s_exio, EXIO_LCD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(30));

    ESP_ERROR_CHECK(esp_lcd_panel_init(s_panel));
    init_backlight_pwm();
    weather_hw_set_brightness(90);

    ESP_LOGI(TAG, "Hardware initialized (AXS15231B 172x640 QSPI, TCA9554, QMI8658=%s)",
             s_imu_ok ? "ok" : "absent");
    return ESP_OK;
}

bool weather_hw_imu_ready(void)
{
    return s_imu_ok;
}

bool weather_hw_read_imu(float *ax, float *ay, float *az)
{
    if (!s_imu_ok || !s_imu_dev) return false;
    uint8_t raw[6] = {0};
    if (qmi_read_regs(QMI_REG_AX_L, raw, sizeof(raw)) != ESP_OK) {
        return false;
    }
    int16_t rx = (int16_t)((uint16_t)raw[0] | ((uint16_t)raw[1] << 8));
    int16_t ry = (int16_t)((uint16_t)raw[2] | ((uint16_t)raw[3] << 8));
    int16_t rz = (int16_t)((uint16_t)raw[4] | ((uint16_t)raw[5] << 8));
    const float scale = 4.0f / 32768.0f;
    *ax = (float)rx * scale;
    *ay = (float)ry * scale;
    *az = (float)rz * scale;
    return true;
}

bool weather_hw_read_touch(uint16_t *px, uint16_t *py)
{
    if (!s_touch_dev) return false;
    static const uint8_t cmd[11] = {0xB5, 0xAB, 0xA5, 0x5A, 0x00, 0x00, 0x00, 0x0E, 0x00, 0x00, 0x00};
    uint8_t buf[32] = {0};
    if (i2c_master_transmit_receive(s_touch_dev, cmd, sizeof(cmd), buf, sizeof(buf),
                                    pdMS_TO_TICKS(50)) != ESP_OK) {
        return false;
    }
    if (buf[1] > 0 && buf[1] < 5) {
        uint16_t x = (uint16_t)(((buf[2] & 0x0F) << 8) | buf[3]);
        uint16_t y = (uint16_t)(((buf[4] & 0x0F) << 8) | buf[5]);
        if (x >= WEATHER_PANEL_W) x = WEATHER_PANEL_W - 1;
        if (y >= WEATHER_PANEL_H) y = WEATHER_PANEL_H - 1;
        *px = x;
        *py = y;
        return true;
    }
    return false;
}

bool weather_hw_boot_pressed(void)
{
    return gpio_get_level(PIN_BOOT_BTN) == 0;
}

void weather_hw_set_brightness(uint8_t pct)
{
    if (pct > 100) pct = 100;
    uint32_t duty = 255u - ((uint32_t)pct * 255u / 100u);
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1);
}

void weather_hw_flush(const uint16_t *panel_fb)
{
    if (!s_panel || !panel_fb || !s_dma_strip) return;

    const int strips = WEATHER_PANEL_H / DMA_STRIP_LINES; /* 10 strips */
    const int pixels_per_strip = WEATHER_PANEL_W * DMA_STRIP_LINES;
    int y1 = 0;
    const uint16_t *src = panel_fb;

    xSemaphoreGive(s_flush_sem);
    for (int i = 0; i < strips; i++) {
        xSemaphoreTake(s_flush_sem, portMAX_DELAY);
        memcpy(s_dma_strip, src, DMA_STRIP_BYTES);
        esp_lcd_panel_draw_bitmap(s_panel, 0, y1, WEATHER_PANEL_W, y1 + DMA_STRIP_LINES, s_dma_strip);
        y1 += DMA_STRIP_LINES;
        src += pixels_per_strip;
    }
    xSemaphoreTake(s_flush_sem, portMAX_DELAY);

    if (!s_bl_enabled && s_exio) {
        s_bl_enabled = true;
        esp_io_expander_set_level(s_exio, EXIO_BL_EN, 1);
    }
}
