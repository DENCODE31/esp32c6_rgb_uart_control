# CMakeLists del componente main.
# Registra los archivos fuente y declara las dependencias necesarias.
idf_component_register(
    SRCS
        "main.c"
        "library_led_c.c"
    INCLUDE_DIRS
        "."
    REQUIRES
        driver       # Para LEDC y GPIO.
        esp_driver_uart  # Driver UART nuevo de ESP-IDF v5.
)
