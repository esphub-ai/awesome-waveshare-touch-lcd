// SPDX-License-Identifier: MIT
#include "round_hw.h"
#include "round_model.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_heap_caps.h"
#include "esp_lcd_gc9a01.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"

static const char *TAG = "round_hw";

/* Waveshare ESP32-S3-Touch-LCD-1.28 pin map */
#define LCD_SPI_HOST      SPI2_HOST
#define PIN_LCD_DC        GPIO_NUM_8
#define PIN_LCD_CS        GPIO_NUM_9
#define PIN_LCD_SCLK      GPIO_NUM_10
#define PIN_LCD_MOSI      GPIO_NUM_11
#define PIN_LCD_MISO      GPIO_NUM_12
#define PIN_LCD_RST       GPIO_NUM_14
#define PIN_LCD_BL        GPIO_NUM_2

#define PIN_I2C_SDA       GPIO_NUM_6
#define PIN_I2C_SCL       GPIO_NUM_7

#define PIN_TOUCH_INT     GPIO_NUM_5
#define PIN_TOUCH_RST     GPIO_NUM_13
#define CST816S_ADDR      0x15

#define QMI8658_ADDR_PRI  0x6B
#define QMI8658_ADDR_ALT  0x6A
#define QMI_REG_WHOAMI    0x00
#define QMI_REG_CTRL1     0x02
#define QMI_REG_CTRL2     0x03
#define QMI_REG_CTRL3     0x04
#define QMI_REG_CTRL5     0x06
#define QMI_REG_CTRL7     0x08
#define QMI_REG_TEMP_L    0x33
#define QMI_REG_RESET     0x60

#define BAT_ADC_UNIT      ADC_UNIT_1
#define BAT_ADC_CHAN      ADC_CHANNEL_0 /* GPIO1 */

#define PIN_BOOT_BTN      GPIO_NUM_0

#define DMA_STRIP_LINES   40 /* 240 / 40 = 6 strips */
#define DMA_STRIP_PIXELS  (ROUND_LCD_W * DMA_STRIP_LINES)
#define DMA_STRIP_BYTES   (DMA_STRIP_PIXELS * 2)

/* Waveshare GC9A01 panel initialization sequence matching official LVGL_Arduino (0xB6=0x00,0x20). */
static const gc9a01_lcd_init_cmd_t s_gc9a01_init_cmds[] = {
    {0xFE, NULL, 0, 0},
    {0xEF, NULL, 0, 0},
    {0xEB, (uint8_t[]){0x14}, 1, 0},
    {0x84, (uint8_t[]){0x40}, 1, 0},
    {0x85, (uint8_t[]){0xFF}, 1, 0},
    {0x86, (uint8_t[]){0xFF}, 1, 0},
    {0x87, (uint8_t[]){0xFF}, 1, 0},
    {0x88, (uint8_t[]){0x0A}, 1, 0},
    {0x89, (uint8_t[]){0x21}, 1, 0},
    {0x8A, (uint8_t[]){0x00}, 1, 0},
    {0x8B, (uint8_t[]){0x80}, 1, 0},
    {0x8C, (uint8_t[]){0x01}, 1, 0},
    {0x8D, (uint8_t[]){0x01}, 1, 0},
    {0x8E, (uint8_t[]){0xFF}, 1, 0},
    {0x8F, (uint8_t[]){0xFF}, 1, 0},
    {0xB6, (uint8_t[]){0x00, 0x20}, 2, 0},
    {0x90, (uint8_t[]){0x08, 0x08, 0x08, 0x08}, 4, 0},
    {0xBD, (uint8_t[]){0x06}, 1, 0},
    {0xBC, (uint8_t[]){0x00}, 1, 0},
    {0xFF, (uint8_t[]){0x60, 0x01, 0x04}, 3, 0},
    {0xC3, (uint8_t[]){0x13}, 1, 0},
    {0xC4, (uint8_t[]){0x13}, 1, 0},
    {0xC9, (uint8_t[]){0x22}, 1, 0},
    {0xBE, (uint8_t[]){0x11}, 1, 0},
    {0xE1, (uint8_t[]){0x10, 0x0E}, 2, 0},
    {0xDF, (uint8_t[]){0x21, 0x0C, 0x02}, 3, 0},
    {0xF0, (uint8_t[]){0x45, 0x09, 0x08, 0x08, 0x26, 0x2A}, 6, 0},
    {0xF1, (uint8_t[]){0x43, 0x70, 0x72, 0x36, 0x37, 0x6F}, 6, 0},
    {0xF2, (uint8_t[]){0x45, 0x09, 0x08, 0x08, 0x26, 0x2A}, 6, 0},
    {0xF3, (uint8_t[]){0x43, 0x70, 0x72, 0x36, 0x37, 0x6F}, 6, 0},
    {0xED, (uint8_t[]){0x1B, 0x0B}, 2, 0},
    {0xAE, (uint8_t[]){0x77}, 1, 0},
    {0xCD, (uint8_t[]){0x63}, 1, 0},
    {0x70, (uint8_t[]){0x07, 0x07, 0x04, 0x0E, 0x0F, 0x09, 0x07, 0x08, 0x03}, 9, 0},
    {0xE8, (uint8_t[]){0x34}, 1, 0},
    {0x62, (uint8_t[]){0x18, 0x0D, 0x71, 0xED, 0x70, 0x70, 0x18, 0x0F, 0x71, 0xEF, 0x70, 0x70}, 12, 0},
    {0x63, (uint8_t[]){0x18, 0x11, 0x71, 0xF1, 0x70, 0x70, 0x18, 0x13, 0x71, 0xF3, 0x70, 0x70}, 12, 0},
    {0x64, (uint8_t[]){0x28, 0x29, 0xF1, 0x01, 0xF1, 0x00, 0x07}, 7, 0},
    {0x66, (uint8_t[]){0x3C, 0x00, 0xCD, 0x67, 0x45, 0x45, 0x10, 0x00, 0x00, 0x00}, 10, 0},
    {0x67, (uint8_t[]){0x00, 0x3C, 0x00, 0x00, 0x00, 0x01, 0x54, 0x10, 0x32, 0x98}, 10, 0},
    {0x74, (uint8_t[]){0x10, 0x85, 0x80, 0x00, 0x00, 0x4E, 0x00}, 7, 0},
    {0x98, (uint8_t[]){0x3E, 0x07}, 2, 0},
    {0x35, NULL, 0, 0},
};

static i2c_master_bus_handle_t s_i2c_bus = NULL;
static i2c_master_dev_handle_t s_imu_dev = NULL;
static i2c_master_dev_handle_t s_touch_dev = NULL;
static esp_lcd_panel_handle_t  s_panel = NULL;
static uint16_t               *s_dma_strip = NULL;
static SemaphoreHandle_t       s_flush_sem = NULL;
static adc_oneshot_unit_handle_t s_adc = NULL;
static adc_cali_handle_t       s_adc_cali = NULL;

static bool s_imu_ok = false;
static bool s_touch_ok = false;
static bool s_touch_awake_mode = false;
static volatile bool s_touch_irq_flag = false;

static bool IRAM_ATTR lcd_flush_done_cb(esp_lcd_panel_io_handle_t io,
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

static void IRAM_ATTR touch_int_isr(void *arg)
{
    (void)arg;
    s_touch_irq_flag = true;
}

static esp_err_t qmi_write_reg(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = {reg, val};
    return i2c_master_transmit(s_imu_dev, buf, sizeof(buf), pdMS_TO_TICKS(50));
}

static esp_err_t qmi_read_regs(uint8_t reg, uint8_t *out, size_t len)
{
    return i2c_master_transmit_receive(s_imu_dev, &reg, 1, out, len, pdMS_TO_TICKS(50));
}

static void init_qmi8658(void)
{
    const uint8_t addrs[2] = {QMI8658_ADDR_PRI, QMI8658_ADDR_ALT};
    for (int i = 0; i < 2; i++) {
        i2c_device_config_t cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = addrs[i],
            .scl_speed_hz = 400000,
        };
        if (i2c_master_bus_add_device(s_i2c_bus, &cfg, &s_imu_dev) != ESP_OK) {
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
            /* CTRL3: Gyro +/-512 dps (0x50), ODR 125 Hz (0x06) */
            qmi_write_reg(QMI_REG_CTRL3, 0x56);
            /* CTRL5: Accel + Gyro LPF enable */
            qmi_write_reg(QMI_REG_CTRL5, 0x11);
            /* CTRL7: Enable Accel (bit 0) + Gyro (bit 1) */
            qmi_write_reg(QMI_REG_CTRL7, 0x03);
            s_imu_ok = true;
            return;
        }
        i2c_master_bus_rm_device(s_imu_dev);
        s_imu_dev = NULL;
    }
    ESP_LOGW(TAG, "QMI8658 IMU not detected on I2C0");
}

static void init_cst816s(void)
{
    /* Hardware reset pulse on GPIO13 */
    gpio_config_t rst_cfg = {
        .pin_bit_mask = (1ULL << PIN_TOUCH_RST),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&rst_cfg);
    gpio_set_level(PIN_TOUCH_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(PIN_TOUCH_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(PIN_TOUCH_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(60));

    /* Interrupt pin on GPIO5 */
    gpio_config_t int_cfg = {
        .pin_bit_mask = (1ULL << PIN_TOUCH_INT),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_NEGEDGE,
    };
    gpio_config(&int_cfg);
    esp_err_t isr_err = gpio_install_isr_service(0);
    if (isr_err == ESP_OK || isr_err == ESP_ERR_INVALID_STATE) {
        gpio_isr_handler_add(PIN_TOUCH_INT, touch_int_isr, NULL);
    }

    i2c_device_config_t tcfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CST816S_ADDR,
        .scl_speed_hz = 400000,
    };
    if (i2c_master_bus_add_device(s_i2c_bus, &tcfg, &s_touch_dev) != ESP_OK) {
        ESP_LOGW(TAG, "Failed to add CST816S device to I2C0");
        return;
    }

    /* Probe chip ID right after reset while controller is awake */
    uint8_t reg_id = 0xA7;
    uint8_t chip_id = 0;
    if (i2c_master_transmit_receive(s_touch_dev, &reg_id, 1, &chip_id, 1, pdMS_TO_TICKS(50)) == ESP_OK) {
        s_touch_ok = true;
        ESP_LOGI(TAG, "CST816S detected at 0x%02X (chip_id=0x%02X)", CST816S_ADDR, chip_id);
        /* Disable auto-sleep (reg 0xFE = 0x01) so touch release polling never NACKs */
        uint8_t dis_sleep[2] = {0xFE, 0x01};
        if (i2c_master_transmit(s_touch_dev, dis_sleep, sizeof(dis_sleep), pdMS_TO_TICKS(50)) == ESP_OK) {
            s_touch_awake_mode = true;
        }
    } else {
        /* Some CST816S revisions sleep immediately after boot and wake on touch INT */
        ESP_LOGW(TAG, "CST816S did not ACK idle probe (will wake on GPIO5 touch INT)");
    }
}

static void init_backlight_pwm(void)
{
    ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_8_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = 5000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ledc_timer_config(&timer);

    ledc_channel_config_t ch = {
        .gpio_num = PIN_LCD_BL,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
        .hpoint = 0,
    };
    ledc_channel_config(&ch);
}

static void init_battery_adc(void)
{
    adc_oneshot_unit_init_cfg_t unit_cfg = {
        .unit_id = BAT_ADC_UNIT,
    };
    if (adc_oneshot_new_unit(&unit_cfg, &s_adc) != ESP_OK) {
        ESP_LOGW(TAG, "ADC1 init failed");
        return;
    }
    adc_oneshot_chan_cfg_t ch_cfg = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    adc_oneshot_config_channel(s_adc, BAT_ADC_CHAN, &ch_cfg);

#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id = BAT_ADC_UNIT,
        .chan = BAT_ADC_CHAN,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    if (adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_adc_cali) != ESP_OK) {
        s_adc_cali = NULL;
    }
#endif
}

esp_err_t round_hw_init(void)
{
    /* BOOT button (GPIO0, active low) */
    gpio_config_t boot_cfg = {
        .pin_bit_mask = (1ULL << PIN_BOOT_BTN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&boot_cfg);

    /* Shared I2C0 bus (SDA=6, SCL=7) for QMI8658 IMU and CST816S touch */
    i2c_master_bus_config_t i2c_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_I2C_SDA,
        .scl_io_num = PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&i2c_cfg, &s_i2c_bus));

    init_qmi8658();
    init_cst816s();
    init_battery_adc();
    init_backlight_pwm();

    /* SPI2 bus + GC9A01 240x240 round IPS LCD */
    s_flush_sem = xSemaphoreCreateBinary();
    if (!s_flush_sem) return ESP_ERR_NO_MEM;

    s_dma_strip = heap_caps_malloc(DMA_STRIP_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!s_dma_strip) return ESP_ERR_NO_MEM;

    spi_bus_config_t bus_cfg = {
        .sclk_io_num = PIN_LCD_SCLK,
        .mosi_io_num = PIN_LCD_MOSI,
        .miso_io_num = PIN_LCD_MISO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = DMA_STRIP_BYTES + 64,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(LCD_SPI_HOST, &bus_cfg, SPI_DMA_CH_AUTO));

    esp_lcd_panel_io_handle_t panel_io = NULL;
    esp_lcd_panel_io_spi_config_t io_cfg = {
        .cs_gpio_num = PIN_LCD_CS,
        .dc_gpio_num = PIN_LCD_DC,
        .spi_mode = 0,
        .pclk_hz = 40 * 1000 * 1000,
        .trans_queue_depth = 6,
        .on_color_trans_done = lcd_flush_done_cb,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_SPI_HOST, &io_cfg, &panel_io));

    gc9a01_vendor_config_t vendor_cfg = {
        .init_cmds = s_gc9a01_init_cmds,
        .init_cmds_size = sizeof(s_gc9a01_init_cmds) / sizeof(s_gc9a01_init_cmds[0]),
    };
    esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num = PIN_LCD_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR,
        .bits_per_pixel = 16,
        .vendor_config = &vendor_cfg,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_gc9a01(panel_io, &panel_cfg, &s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(s_panel, true));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(s_panel, false, false));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(s_panel, true));

    ESP_LOGI(TAG, "Hardware ready (GC9A01 240x240 SPI, QMI8658=%s, CST816S=%s)",
             s_imu_ok ? "ok" : "absent", s_touch_ok ? "ok" : "wake-on-int");
    return ESP_OK;
}

void round_hw_set_brightness(uint8_t pct)
{
    if (pct > 100) pct = 100;
    uint32_t duty = ((uint32_t)pct * 255u) / 100u;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

void round_hw_flush(const uint16_t *fb)
{
    if (!s_panel || !fb || !s_dma_strip) return;

    const int strips = ROUND_LCD_H / DMA_STRIP_LINES;
    xSemaphoreGive(s_flush_sem);
    for (int s = 0; s < strips; s++) {
        xSemaphoreTake(s_flush_sem, portMAX_DELAY);
        const uint16_t *src = fb + s * DMA_STRIP_PIXELS;
        for (int i = 0; i < DMA_STRIP_PIXELS; i++) {
            uint16_t px = src[i];
            s_dma_strip[i] = (uint16_t)((px >> 8) | (px << 8));
        }
        int y0 = s * DMA_STRIP_LINES;
        esp_lcd_panel_draw_bitmap(s_panel, 0, y0, ROUND_LCD_W, y0 + DMA_STRIP_LINES, s_dma_strip);
    }
    xSemaphoreTake(s_flush_sem, portMAX_DELAY);
}

bool round_hw_imu_ready(void)
{
    return s_imu_ok;
}

bool round_hw_read_imu(round_imu_sample_t *out)
{
    if (!s_imu_ok || !s_imu_dev || !out) return false;
    uint8_t raw[14] = {0};
    if (qmi_read_regs(QMI_REG_TEMP_L, raw, sizeof(raw)) != ESP_OK) {
        return false;
    }
    int16_t rt = (int16_t)((uint16_t)raw[0]  | ((uint16_t)raw[1]  << 8));
    int16_t ax = (int16_t)((uint16_t)raw[2]  | ((uint16_t)raw[3]  << 8));
    int16_t ay = (int16_t)((uint16_t)raw[4]  | ((uint16_t)raw[5]  << 8));
    int16_t az = (int16_t)((uint16_t)raw[6]  | ((uint16_t)raw[7]  << 8));
    int16_t gx = (int16_t)((uint16_t)raw[8]  | ((uint16_t)raw[9]  << 8));
    int16_t gy = (int16_t)((uint16_t)raw[10] | ((uint16_t)raw[11] << 8));
    int16_t gz = (int16_t)((uint16_t)raw[12] | ((uint16_t)raw[13] << 8));

    out->temp_c = (float)rt / 256.0f;
    out->ax = (float)ax / 8192.0f;
    out->ay = (float)ay / 8192.0f;
    out->az = (float)az / 8192.0f;
    out->gx = (float)gx / 64.0f;
    out->gy = (float)gy / 64.0f;
    out->gz = (float)gz / 64.0f;
    return true;
}

bool round_hw_touch_ready(void)
{
    return s_touch_ok;
}

bool round_hw_read_touch(round_touch_sample_t *out)
{
    if (!s_touch_dev || !out) return false;
    memset(out, 0, sizeof(*out));

    bool irq_seen = s_touch_irq_flag;
    s_touch_irq_flag = false;

    /* If controller auto-sleeps, only query I2C when INT has fired or pin is active low */
    if (!s_touch_awake_mode && !irq_seen && gpio_get_level(PIN_TOUCH_INT) != 0) {
        return false;
    }

    uint8_t reg = 0x01;
    uint8_t data[6] = {0};
    if (i2c_master_transmit_receive(s_touch_dev, &reg, 1, data, sizeof(data), pdMS_TO_TICKS(20)) != ESP_OK) {
        return false;
    }
    s_touch_ok = true;

    out->gesture = data[0];
    uint8_t points = data[1];
    uint16_t x = (uint16_t)(((data[2] & 0x0Fu) << 8) | data[3]);
    uint16_t y = (uint16_t)(((data[4] & 0x0Fu) << 8) | data[5]);
    if (x >= ROUND_LCD_W) x = ROUND_LCD_W - 1;
    if (y >= ROUND_LCD_H) y = ROUND_LCD_H - 1;

    out->pressed = (points > 0);
    out->x = x;
    out->y = y;
    return true;
}

float round_hw_read_battery_v(void)
{
    if (!s_adc) return 0.0f;
    int sum = 0;
    const int samples = 4;
    for (int i = 0; i < samples; i++) {
        int raw = 0;
        if (adc_oneshot_read(s_adc, BAT_ADC_CHAN, &raw) == ESP_OK) {
            sum += raw;
        }
    }
    int avg_raw = sum / samples;
    if (s_adc_cali) {
        int mv = 0;
        if (adc_cali_raw_to_voltage(s_adc_cali, avg_raw, &mv) == ESP_OK) {
            /* 200k / 100k resistor divider -> Vbat = 3.0 * Vadc */
            return ((float)mv / 1000.0f) * 3.0f;
        }
    }
    return ((float)avg_raw / 4095.0f) * 3.3f * 3.0f;
}

bool round_hw_boot_pressed(void)
{
    return gpio_get_level(PIN_BOOT_BTN) == 0;
}
