/* ============================================================================
 *  Control de un LED RGB por UART en ESP32-C6
 *  ----------------------------------------------------------------------------
 *  Comandos disponibles (terminados en '\n' o '\r'):
 *
 *    SETR <0-100>   -> Establece el brillo inicial del LED rojo  (porcentaje).
 *    SETG <0-100>   -> Establece el brillo inicial del LED verde (porcentaje).
 *    SETB <0-100>   -> Establece el brillo inicial del LED azul  (porcentaje).
 *    STATUS         -> Devuelve el brillo y estado on/off de los 3 LEDs.
 *    LEDR <ON|OFF>  -> Enciende o apaga el LED rojo.
 *    LEDG <ON|OFF>  -> Enciende o apaga el LED verde.
 *    LEDB <ON|OFF>  -> Enciende o apaga el LED azul.
 *    ALL  <ON|OFF>  -> Enciende o apaga los tres LEDs simultaneamente.
 *    HELP           -> Muestra el listado de comandos.
 *    RESET          -> Reinicia los brillos a 0% y apaga todos los LEDs.
 *
 *  Los comandos no son excluyentes: se puede establecer el brillo aunque el
 *  LED este apagado (queda guardado para cuando se encienda) y se puede
 *  encender/apagar sin perder el brillo previamente configurado.
 * ========================================================================== */

#include <stdio.h>                 /* printf y snprintf para mensajes. */
#include <stdarg.h>                /* va_list, va_start, va_end. */
#include <string.h>                /* strcmp, strncmp, strtok, strlen. */
#include <stdlib.h>                /* atoi para convertir el numero recibido. */
#include <ctype.h>                 /* toupper para normalizar la cadena. */
#include <stdbool.h>               /* Tipo bool con true y false. */

#include "freertos/FreeRTOS.h"     /* Funciones base de FreeRTOS. */
#include "freertos/task.h"         /* Tareas y vTaskDelay. */

#include "driver/uart.h"           /* Driver UART de ESP-IDF. */
#include "driver/gpio.h"           /* Configuracion de GPIO. */
#include "esp_err.h"               /* ESP_ERROR_CHECK para validar llamadas. */

#include "library_led_c.h"         /* Librería propia del LED RGB. */

/* ========================================================================== */
/*                              Pines del LED RGB                             */
/* ========================================================================== */

#define LED_RGB_RED_GPIO          (13)  /* GPIO conectado al canal rojo. */
#define LED_RGB_GREEN_GPIO        (19)  /* GPIO conectado al canal verde. */
#define LED_RGB_BLUE_GPIO         (5)   /* GPIO conectado al canal azul. */

/* ========================================================================== */
/*                             Configuracion del UART                          */
/* ========================================================================== */

#define UART_PORT_NUM             (UART_NUM_1)   /* Puerto UART usado. */
#define UART_TX_GPIO              (16)           /* TX del UART hacia el PC (CH343). */
#define UART_RX_GPIO              (17)           /* RX del UART desde el PC (CH343). */
#define UART_BAUD_RATE            (115200)       /* Velocidad estandar 115200. */
#define UART_RX_BUFFER_SIZE       (256)          /* Buffer del driver UART. */
#define UART_TX_BUFFER_SIZE       (256)          /* Buffer TX del driver. */
#define CMD_LINE_MAX_LEN          (128)          /* Largo maximo de un comando. */

/* ========================================================================== */
/*                       Estado lógico del LED RGB                             */
/* ========================================================================== */

/* Guarda el brillo objetivo (0-100%) y si cada color esta on/off.
 * Asi se separa "cuanto brilla" de "esta encendido o apagado".
 */
typedef struct {
    int red_percentage;     /* Brillo configurado para el rojo en %. */
    int green_percentage;   /* Brillo configurado para el verde en %. */
    int blue_percentage;    /* Brillo configurado para el azul en %. */
    bool red_on;            /* true si el LED rojo esta encendido. */
    bool green_on;          /* true si el LED verde esta encendido. */
    bool blue_on;           /* true si el LED azul esta encendido. */
} rgb_state_t;

/* ========================================================================== */
/*                       Aplicacion del estado al hardware                     */
/* ========================================================================== */

static void apply_rgb_state(led_rgb_t *led_rgb, const rgb_state_t *state)
{
    /* Si esta encendido se usa el brillo configurado, si no se manda 0%. */
    int red_out   = state->red_on   ? state->red_percentage   : 0;
    int green_out = state->green_on ? state->green_percentage : 0;
    int blue_out  = state->blue_on  ? state->blue_percentage  : 0;

    set_led_rgb_percentage_given_values(led_rgb, red_out, green_out, blue_out);
}

/* ========================================================================== */
/*                       Inicializacion del puerto UART                        */
/* ========================================================================== */

static void uart_init(void)
{
    /* Estructura con todos los parametros del UART. */
    uart_config_t uart_config = {
        .baud_rate  = UART_BAUD_RATE,           /* Velocidad de 115200 bps. */
        .data_bits  = UART_DATA_8_BITS,         /* 8 bits de datos. */
        .parity     = UART_PARITY_DISABLE,      /* Sin bit de paridad. */
        .stop_bits  = UART_STOP_BITS_1,         /* 1 bit de parada. */
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE, /* Sin control de flujo HW. */
        .source_clk = UART_SCLK_DEFAULT         /* Reloj fuente por defecto. */
    };

    /* Instala el driver con buffer RX y TX, sin cola de eventos. */
    ESP_ERROR_CHECK(uart_driver_install(
        UART_PORT_NUM,
        UART_RX_BUFFER_SIZE,
        UART_TX_BUFFER_SIZE,
        0,
        NULL,
        0
    ));

    /* Aplica los parametros de configuracion al puerto. */
    ESP_ERROR_CHECK(uart_param_config(UART_PORT_NUM, &uart_config));

    /* Asigna los pines fisicos al UART seleccionado. */
    ESP_ERROR_CHECK(uart_set_pin(
        UART_PORT_NUM,
        UART_TX_GPIO,
        UART_RX_GPIO,
        UART_PIN_NO_CHANGE,
        UART_PIN_NO_CHANGE
    ));
}

/* ========================================================================== */
/*                     Envio de cadenas formateadas por UART                   */
/* ========================================================================== */

static void uart_print(const char *text)
{
    /* Envia la cadena tal cual al UART. */
    uart_write_bytes(UART_PORT_NUM, text, strlen(text));
}

static void uart_printf(const char *fmt, ...)
{
    char buffer[160];                 /* Buffer temporal de salida. */
    va_list args;                     /* Lista de argumentos variables. */

    va_start(args, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, args);   /* Formatea el texto. */
    va_end(args);

    uart_print(buffer);                              /* Lo envia por UART. */
}

/* ========================================================================== */
/*                           Mensajes de ayuda y status                        */
/* ========================================================================== */

static void send_help(void)
{
    uart_print(
        "\r\n=== Comandos disponibles ===\r\n"
        " SETR <0-100>   Establece brillo del LED rojo\r\n"
        " SETG <0-100>   Establece brillo del LED verde\r\n"
        " SETB <0-100>   Establece brillo del LED azul\r\n"
        " STATUS         Consulta el brillo y estado on/off\r\n"
        " LEDR ON|OFF    Enciende/apaga el LED rojo\r\n"
        " LEDG ON|OFF    Enciende/apaga el LED verde\r\n"
        " LEDB ON|OFF    Enciende/apaga el LED azul\r\n"
        " ALL  ON|OFF    Enciende/apaga los tres LEDs\r\n"
        " RESET          Apaga todo y deja brillos en 0%%\r\n"
        " HELP           Muestra esta ayuda\r\n"
        "============================\r\n"
    );
}

static void send_status(const rgb_state_t *state)
{
    uart_printf(
        "STATUS -> R: %3d%% [%s] | G: %3d%% [%s] | B: %3d%% [%s]\r\n",
        state->red_percentage,   state->red_on   ? "ON " : "OFF",
        state->green_percentage, state->green_on ? "ON " : "OFF",
        state->blue_percentage,  state->blue_on  ? "ON " : "OFF"
    );
}

/* ========================================================================== */
/*                      Utilidades de tratamiento de cadenas                   */
/* ========================================================================== */

/* Convierte la cadena a mayusculas in-place para comparar comandos sin importar
 * si el usuario escribio "setr", "SETR" o "Setr".
 */
static void str_to_upper(char *s)
{
    for (; *s != '\0'; s++) {
        *s = (char)toupper((unsigned char)*s);
    }
}

/* Quita espacios y caracteres de control al inicio y al final de la cadena. */
static void str_trim(char *s)
{
    /* Recorta al inicio: avanza el puntero hasta el primer caracter visible. */
    char *start = s;
    while (*start != '\0' && (*start == ' ' || *start == '\t' ||
                              *start == '\r' || *start == '\n')) {
        start++;
    }
    if (start != s) {
        memmove(s, start, strlen(start) + 1);
    }

    /* Recorta al final: pone '\0' sobre los espacios o saltos del final. */
    int len = (int)strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' ||
                       s[len - 1] == '\r' || s[len - 1] == '\n')) {
        s[--len] = '\0';
    }
}

/* Parsea un argumento de tipo "ON" / "OFF" y lo guarda en *out_on.
 * Devuelve true si el argumento es valido, false si no.
 */
static bool parse_on_off(const char *arg, bool *out_on)
{
    if (arg == NULL) {
        return false;
    }
    if (strcmp(arg, "ON") == 0) {
        *out_on = true;
        return true;
    }
    if (strcmp(arg, "OFF") == 0) {
        *out_on = false;
        return true;
    }
    return false;
}

/* Parsea un argumento numerico y lo limita al rango [0, 100].
 * Devuelve true si el argumento es valido, false si esta vacio o no es numero.
 */
static bool parse_percentage(const char *arg, int *out_value)
{
    if (arg == NULL || *arg == '\0') {
        return false;
    }
    /* Verifica que todos los caracteres sean digitos. */
    for (const char *p = arg; *p != '\0'; p++) {
        if (*p < '0' || *p > '9') {
            return false;
        }
    }
    int value = atoi(arg);
    if (value < 0)   value = 0;
    if (value > 100) value = 100;
    *out_value = value;
    return true;
}

/* ========================================================================== */
/*                            Procesador de comandos                           */
/* ========================================================================== */

static void process_command(char *line, led_rgb_t *led_rgb, rgb_state_t *state)
{
    str_trim(line);                  /* Limpia espacios y CR/LF. */

    if (line[0] == '\0') {
        return;                      /* Linea vacia: no hace nada. */
    }

    str_to_upper(line);              /* Pasa todo a mayusculas. */

    /* Separa el comando del argumento usando espacio como delimitador. */
    char *cmd = strtok(line, " ");
    char *arg = strtok(NULL, " ");

    if (cmd == NULL) {
        return;
    }

    /* ----------------- Comandos sin argumento ----------------- */
    if (strcmp(cmd, "HELP") == 0) {
        send_help();
        return;
    }
    if (strcmp(cmd, "STATUS") == 0) {
        send_status(state);
        return;
    }
    if (strcmp(cmd, "RESET") == 0) {
        state->red_percentage   = 0;
        state->green_percentage = 0;
        state->blue_percentage  = 0;
        state->red_on   = false;
        state->green_on = false;
        state->blue_on  = false;
        apply_rgb_state(led_rgb, state);
        uart_print("OK RESET\r\n");
        return;
    }

    /* ----------------- Comandos SETR/SETG/SETB ---------------- */
    if (strcmp(cmd, "SETR") == 0 || strcmp(cmd, "SETG") == 0 ||
        strcmp(cmd, "SETB") == 0) {

        int value;
        if (!parse_percentage(arg, &value)) {
            uart_print("ERR: argumento debe ser numero entre 0 y 100\r\n");
            return;
        }

        if (strcmp(cmd, "SETR") == 0) state->red_percentage   = value;
        if (strcmp(cmd, "SETG") == 0) state->green_percentage = value;
        if (strcmp(cmd, "SETB") == 0) state->blue_percentage  = value;

        apply_rgb_state(led_rgb, state);
        uart_printf("OK %s = %d%%\r\n", cmd, value);
        return;
    }

    /* --------------- Comandos LEDR/LEDG/LEDB ------------------ */
    if (strcmp(cmd, "LEDR") == 0 || strcmp(cmd, "LEDG") == 0 ||
        strcmp(cmd, "LEDB") == 0) {

        bool on;
        if (!parse_on_off(arg, &on)) {
            uart_print("ERR: argumento debe ser ON u OFF\r\n");
            return;
        }

        if (strcmp(cmd, "LEDR") == 0) state->red_on   = on;
        if (strcmp(cmd, "LEDG") == 0) state->green_on = on;
        if (strcmp(cmd, "LEDB") == 0) state->blue_on  = on;

        apply_rgb_state(led_rgb, state);
        uart_printf("OK %s %s\r\n", cmd, on ? "ON" : "OFF");
        return;
    }

    /* ---------------------- Comando ALL ----------------------- */
    if (strcmp(cmd, "ALL") == 0) {
        bool on;
        if (!parse_on_off(arg, &on)) {
            uart_print("ERR: argumento debe ser ON u OFF\r\n");
            return;
        }
        state->red_on = state->green_on = state->blue_on = on;
        apply_rgb_state(led_rgb, state);
        uart_printf("OK ALL %s\r\n", on ? "ON" : "OFF");
        return;
    }

    /* --------------------- Comando desconocido ---------------- */
    uart_printf("ERR: comando desconocido '%s'. Escriba HELP\r\n", cmd);
}

/* ========================================================================== */
/*                       Tarea de lectura del puerto UART                      */
/* ========================================================================== */

/* Estructura agrupada que recibe la tarea, para no usar variables globales. */
typedef struct {
    led_rgb_t   *led_rgb;     /* LED RGB ya configurado. */
    rgb_state_t *state;       /* Estado lógico del LED. */
} uart_task_args_t;

static void uart_command_task(void *pvParameters)
{
    uart_task_args_t *args = (uart_task_args_t *)pvParameters;

    char line[CMD_LINE_MAX_LEN];   /* Buffer donde se arma cada comando. */
    int  line_len = 0;             /* Largo actual del buffer. */
    uint8_t byte;                  /* Byte recibido en cada lectura. */

    /* Mensaje de bienvenida en cuanto arranca la tarea. */
    uart_print("\r\n*** Control RGB por UART listo. Escriba HELP ***\r\n");

    while (1) {
        /* Lee 1 byte con espera maxima de 100 ms. */
        int bytes_read = uart_read_bytes(
            UART_PORT_NUM,
            &byte,
            1,
            pdMS_TO_TICKS(100)
        );

        if (bytes_read <= 0) {
            continue;              /* Sin datos: vuelve a intentar. */
        }

        /* '\n' o '\r' marcan el final del comando. */
        if (byte == '\n' || byte == '\r') {
            if (line_len == 0) {
                continue;          /* Linea vacia: ignora. */
            }
            line[line_len] = '\0';
            process_command(line, args->led_rgb, args->state);
            line_len = 0;          /* Reinicia para el siguiente comando. */
            continue;
        }

        /* Backspace: borra el ultimo caracter (utilidad opcional). */
        if (byte == 0x08 || byte == 0x7F) {
            if (line_len > 0) {
                line_len--;
            }
            continue;
        }

        /* Solo se aceptan caracteres imprimibles dentro del buffer. */
        if (byte >= 0x20 && byte < 0x7F) {
            if (line_len < (CMD_LINE_MAX_LEN - 1)) {
                line[line_len++] = (char)byte;
            } else {
                /* Buffer lleno: descarta y avisa. */
                line_len = 0;
                uart_print("ERR: comando demasiado largo\r\n");
            }
        }
    }
}

/* ========================================================================== */
/*                              Programa principal                             */
/* ========================================================================== */

void app_main(void)
{
    /* Configuracion del LED RGB con duty inicial en 0 (apagado). */
    static led_rgb_t led_rgb = {
        .led_red = {
            .duty     = 0,
            .gpio_num = LED_RGB_RED_GPIO,
            .channel  = LEDC_CHANNEL_0
        },
        .led_green = {
            .duty     = 0,
            .gpio_num = LED_RGB_GREEN_GPIO,
            .channel  = LEDC_CHANNEL_1
        },
        .led_blue = {
            .duty     = 0,
            .gpio_num = LED_RGB_BLUE_GPIO,
            .channel  = LEDC_CHANNEL_2
        },
        .timer           = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_13_BIT,    /* 0 a 8191. */
        .frequency       = 4000,                  /* 4 kHz. */
        .speed_mode      = LEDC_LOW_SPEED_MODE
    };

    /* Estado logico inicial: brillos en 0% y todos los LEDs apagados. */
    static rgb_state_t state = {
        .red_percentage   = 0,
        .green_percentage = 0,
        .blue_percentage  = 0,
        .red_on   = false,
        .green_on = false,
        .blue_on  = false
    };

    /* Inicializa el periferico LEDC con la configuracion del LED RGB. */
    config_led_rgb(&led_rgb);

    /* Aplica el estado inicial: todo apagado. */
    apply_rgb_state(&led_rgb, &state);

    /* Inicializa el UART para los comandos. */
    uart_init();

    /* Mensaje en consola para debug (USB Serial JTAG en ESP32-C6). */
    printf("Control_UART_led iniciado. UART%d en TX=%d RX=%d @ %d bps\n",
           UART_PORT_NUM, UART_TX_GPIO, UART_RX_GPIO, UART_BAUD_RATE);

    /* Crea la tarea que se queda escuchando comandos por UART. */
    static uart_task_args_t task_args;
    task_args.led_rgb = &led_rgb;
    task_args.state   = &state;

    xTaskCreate(
        uart_command_task,    /* Funcion de la tarea. */
        "uart_cmd_task",      /* Nombre legible de la tarea. */
        4096,                 /* Tamaño de stack en bytes. */
        &task_args,           /* Parametro pasado a la tarea. */
        5,                    /* Prioridad media. */
        NULL                  /* No se guarda el handle de la tarea. */
    );
}
