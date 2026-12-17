#include <stdint.h>
#include <stdbool.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "driver/gpio.h"
#include "driver/spi_master.h"

#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"

#include "esp_attr.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_lcd_ili9341.h"

#define LCD_HEIGHT 320
#define LCD_WIDTH 240
#define LCD_HOST SPI2_HOST

#define PIN_MOSI 9
#define PIN_MISO 8
#define PIN_SCLK 7

#define PIN_CS   1
#define PIN_DC   2
#define PIN_RST  4

#define LORA_CS  41

#define BUFFER_LINES 10

#define COLOR_RED    0xF800
#define COLOR_GREEN  0x07E0
#define COLOR_BLUE   0x001F
#define COLOR_WHITE  0xFFFF
#define COLOR_BLACK  0x0000

static const char *TAG = "LCD";

static esp_lcd_panel_handle_t panel = NULL;
static SemaphoreHandle_t transfer_done;

DMA_ATTR static uint16_t pixel_buffer[
    LCD_WIDTH * BUFFER_LINES
];

static bool on_transfer_done(
    esp_lcd_panel_io_handle_t io,
    esp_lcd_panel_io_event_data_t *event,
    void *user_ctx)
{
    BaseType_t task_woken = pdFALSE;

    xSemaphoreGiveFromISR(
        transfer_done,
        &task_woken
    );

    return task_woken == pdTRUE;
}

static void configure_bus(void)
{
    ESP_ERROR_CHECK(gpio_set_level(LORA_CS, 1));
    ESP_ERROR_CHECK(
        gpio_set_direction(LORA_CS, GPIO_MODE_OUTPUT)
    );

    spi_bus_config_t bus_config = {
        .mosi_io_num = PIN_MOSI,
        .miso_io_num = PIN_MISO,
        .sclk_io_num = PIN_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = sizeof(pixel_buffer)
    };

    ESP_ERROR_CHECK(spi_bus_initialize(
        LCD_HOST,
        &bus_config,
        SPI_DMA_CH_AUTO
    ));
}

static esp_lcd_panel_io_handle_t configure_lcd_io(void)
{
    esp_lcd_panel_io_handle_t io_handle = NULL;

    esp_lcd_panel_io_spi_config_t io_config = {
        .dc_gpio_num = PIN_DC,
        .cs_gpio_num = PIN_CS,
        .pclk_hz = 10 * 1000 * 1000,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .spi_mode = 0,
        .trans_queue_depth = 1,
        .on_color_trans_done = on_transfer_done
    };

    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(
        (esp_lcd_spi_bus_handle_t)LCD_HOST,
        &io_config,
        &io_handle
    ));

    return io_handle;
}

static void lcd_init(void)
{
    transfer_done = xSemaphoreCreateBinary();

    ESP_ERROR_CHECK(
        transfer_done ? ESP_OK : ESP_ERR_NO_MEM
    );

    configure_bus();
    esp_lcd_panel_io_handle_t io_handle = configure_lcd_io();

    esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = PIN_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR,
        .bits_per_pixel = 16
    };

    ESP_ERROR_CHECK(esp_lcd_new_panel_ili9341(
        io_handle,
        &panel_config,
        &panel
    ));

    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));

    ESP_ERROR_CHECK(
        esp_lcd_panel_invert_color(panel, false)
    );

    ESP_ERROR_CHECK(
        esp_lcd_panel_disp_on_off(panel, true)
    );
}

static void lcd_fill_screen(uint16_t color)
{
    uint16_t pixel = __builtin_bswap16(color);

    for (int i = 0; i < LCD_WIDTH * BUFFER_LINES; i++) {
        pixel_buffer[i] = pixel;
    }

    for (int y = 0; y < LCD_HEIGHT; y += BUFFER_LINES) {

        int y_end = y + BUFFER_LINES;

        if (y_end > LCD_HEIGHT) {
            y_end = LCD_HEIGHT;
        }

        ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(
            panel,
            0,
            y,
            LCD_WIDTH,
            y_end,
            pixel_buffer
        ));

        ESP_ERROR_CHECK(
            xSemaphoreTake(
                transfer_done,
                pdMS_TO_TICKS(1000)
            ) == pdTRUE
                ? ESP_OK
                : ESP_ERR_TIMEOUT
        );
    }
}

void app_main(void)
{
    lcd_init();

    while (true) {
            lcd_fill_screen(COLOR_BLUE);
            vTaskDelay(pdMS_TO_TICKS(1000));
    }
}