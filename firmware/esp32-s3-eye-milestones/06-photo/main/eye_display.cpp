#include "eye_display.hpp"

#include <cstring>
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_rom_gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "sdkconfig.h"
#include "soc/gpio_pins.h"
#include "soc/gpio_sig_map.h"

namespace {
constexpr gpio_num_t lcd_clock = GPIO_NUM_21;
constexpr gpio_num_t lcd_mosi = GPIO_NUM_47;
constexpr gpio_num_t lcd_dc = GPIO_NUM_43;
constexpr gpio_num_t lcd_cs = GPIO_NUM_44;
constexpr gpio_num_t lcd_backlight = GPIO_NUM_48;
constexpr int rows_per_transfer = 16;
constexpr size_t stripe_pixels = eye_width * rows_per_transfer;
constexpr size_t stripe_bytes = stripe_pixels * sizeof(uint16_t);
static_assert(eye_height % rows_per_transfer == 0);

esp_lcd_panel_handle_t panel = nullptr;
uint8_t *dma_stripe = nullptr;
StaticSemaphore_t done_storage;
SemaphoreHandle_t done = nullptr;

bool IRAM_ATTR color_sent(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *, void *context) {
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(static_cast<SemaphoreHandle_t>(context), &woken);
    return woken == pdTRUE;
}
}

esp_err_t eye_display_init() {
    dma_stripe = static_cast<uint8_t *>(heap_caps_malloc(stripe_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA));
    if (!dma_stripe) {
        return ESP_ERR_NO_MEM;
    }
    done = xSemaphoreCreateBinaryStatic(&done_storage);

#if CONFIG_ESP_CONSOLE_UART_DEFAULT
    // Keep UART0's FIFO for Velxio Serial. Release the physical pads for the panel.
    esp_rom_gpio_connect_in_signal(GPIO_MATRIX_CONST_ONE_INPUT, U0RXD_IN_IDX, false);
    gpio_reset_pin(lcd_dc);
    gpio_reset_pin(lcd_cs);
#endif

    gpio_set_direction(lcd_backlight, GPIO_MODE_OUTPUT);
    gpio_set_level(lcd_backlight, 0);

    spi_bus_config_t bus{};
    bus.sclk_io_num = lcd_clock;
    bus.mosi_io_num = lcd_mosi;
    bus.miso_io_num = -1;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    bus.max_transfer_sz = stripe_bytes;

    esp_err_t err = spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO);
    if (err != ESP_OK) {
        heap_caps_free(dma_stripe);
        dma_stripe = nullptr;
        return err;
    }

    esp_lcd_panel_io_handle_t io = nullptr;
    esp_lcd_panel_io_spi_config_t io_cfg{};
    io_cfg.dc_gpio_num = lcd_dc;
    io_cfg.cs_gpio_num = lcd_cs;
    io_cfg.pclk_hz = 40'000'000;
    io_cfg.lcd_cmd_bits = 8;
    io_cfg.lcd_param_bits = 8;
    io_cfg.trans_queue_depth = 1;
    io_cfg.on_color_trans_done = color_sent;
    io_cfg.user_ctx = done;
    err = esp_lcd_new_panel_io_spi(SPI3_HOST, &io_cfg, &io);

    esp_lcd_panel_dev_config_t panel_cfg{};
    panel_cfg.reset_gpio_num = -1;
    panel_cfg.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
    panel_cfg.data_endian = LCD_RGB_DATA_ENDIAN_BIG;
    panel_cfg.bits_per_pixel = 16;
    if (err == ESP_OK) err = esp_lcd_new_panel_st7789(io, &panel_cfg, &panel);
    if (err == ESP_OK) err = esp_lcd_panel_reset(panel);
    if (err == ESP_OK) err = esp_lcd_panel_init(panel);
    if (err == ESP_OK) err = esp_lcd_panel_invert_color(panel, true);
    if (err == ESP_OK) err = esp_lcd_panel_disp_on_off(panel, true);
    if (err == ESP_OK) {
        gpio_set_level(lcd_backlight, 1);
        return ESP_OK;
    }

    if (panel) esp_lcd_panel_del(panel);
    if (io) esp_lcd_panel_io_del(io);
    spi_bus_free(SPI3_HOST);
    heap_caps_free(dma_stripe);
    dma_stripe = nullptr;
    panel = nullptr;
    return err;
}

esp_err_t eye_display_draw(const uint8_t *rgb565_be, unsigned width, unsigned height) {
    // Fit the full 4:3 camera view to the square LCD.
    const int preview_height = height * eye_width / width;
    const int top = (eye_height - preview_height) / 2;
    for (int y = 0; y < eye_height; y += rows_per_transfer) {
        for (int row = 0; row < rows_per_transfer; ++row) {
            const int preview_y = y + row - top;
            uint8_t *dst = dma_stripe + 2 * row * eye_width;
            if (preview_y < 0 || preview_y >= preview_height) {
                std::memset(dst, 0, 2 * eye_width);
                continue;
            }
            const unsigned source_y = (2 * preview_y + 1) * height / (2 * preview_height);
            const uint8_t *src = rgb565_be + size_t(source_y) * width * 2;
            for (unsigned x = 0; x < eye_width; ++x) {
                const unsigned source_x = (2 * x + 1) * width / (2 * eye_width);
                dst[2 * x] = src[2 * source_x];
                dst[2 * x + 1] = src[2 * source_x + 1];
            }
        }

        const esp_err_t err = esp_lcd_panel_draw_bitmap(panel, 0, y, eye_width, y + rows_per_transfer, dma_stripe);
        if (err != ESP_OK) {
            return err;
        }
        if (xSemaphoreTake(done, pdMS_TO_TICKS(150)) != pdTRUE) {
            // The caller disables preview. Retain the buffer while a transfer may still own it.
            return ESP_ERR_TIMEOUT;
        }
    }
    return ESP_OK;
}
