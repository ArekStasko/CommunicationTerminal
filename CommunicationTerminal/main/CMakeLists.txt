idf_component_register(SRCS "CommunicationTerminal.c"
                    INCLUDE_DIRS "."
                    PRIV_REQUIRES
        esp_driver_spi
        esp_driver_gpio
        esp_lcd
        esp_psram
        esp_timer
        freertos
)
