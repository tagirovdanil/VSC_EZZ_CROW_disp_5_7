idf_component_register(
    SRCS "bsp_display.c"
    INCLUDE_DIRS "include"
    REQUIRES
        lvgl
        esp_mm
        esp_lcd
        esp_lcd_touch
        esp_lcd_touch_gt911
        driver
        esp_driver_gpio
        esp_driver_i2c
        esp_timer
        esp_rom
        heap
)
