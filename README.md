# control_UART_led

Proyecto **ESP-IDF** para **ESP32-C6** que controla un LED RGB (cátodo común)
mediante comandos enviados por un puerto **UART**.

## Hardware

| Señal       | GPIO | Notas                                      |
|-------------|------|--------------------------------------------|
| LED Rojo    | 13   | Sale por PWM (LEDC canal 0).               |
| LED Verde   | 19   | Sale por PWM (LEDC canal 1).               |
| LED Azul    | 5    | Sale por PWM (LEDC canal 2).               |
| UART1 TX    | 16   | Conectar al RX del CH343 (COM10).          |
| UART1 RX    | 17   | Conectar al TX del CH343 (COM10).          |
| GND         | GND  | Común entre placa, LED y adaptador USB-TTL.|

> **Nota:** En el ESP32-C6-DevKitC-1, el conector USB usa USB-Serial-JTAG.
> Por eso `printf()` (debug) sale por ese puerto y los comandos se envían por
> UART1 a través de un adaptador USB-TTL externo.

## Comandos UART

Velocidad: **115200 8N1**, terminador de línea `\n` o `\r\n`.

| Comando           | Descripción                                       |
|-------------------|---------------------------------------------------|
| `SETR <0-100>`    | Establece el brillo (en %) del LED rojo.          |
| `SETG <0-100>`    | Establece el brillo (en %) del LED verde.         |
| `SETB <0-100>`    | Establece el brillo (en %) del LED azul.          |
| `STATUS`          | Devuelve brillo y estado on/off de los 3 LEDs.    |
| `LEDR ON \| OFF`  | Enciende o apaga el LED rojo (no pierde brillo).  |
| `LEDG ON \| OFF`  | Enciende o apaga el LED verde.                    |
| `LEDB ON \| OFF`  | Enciende o apaga el LED azul.                     |
| `ALL  ON \| OFF`  | Enciende o apaga los tres LEDs a la vez.          |
| `RESET`           | Apaga todo y deja brillos en 0%.                  |
| `HELP`            | Muestra el listado de comandos.                   |

Los comandos **no son excluyentes**: se puede ajustar el brillo aunque el LED
esté apagado (queda guardado para cuando se encienda de nuevo) y encender o
apagar un LED no modifica el brillo configurado.

### Ejemplo de sesión

```
HELP
SETR 60
SETG 30
LEDR ON
LEDG ON
STATUS    -> R:  60% [ON ] | G:  30% [ON ] | B:   0% [OFF]
ALL OFF
STATUS    -> R:  60% [OFF] | G:  30% [OFF] | B:   0% [OFF]
ALL ON
```

## Compilación y carga

```bash
idf.py set-target esp32c6
idf.py build
idf.py -p <PUERTO> flash monitor
```

## Estructura

```
control_UART_led/
├── CMakeLists.txt
├── sdkconfig.defaults
├── sdkconfig.defaults.esp32c6
├── README.md
└── main/
    ├── CMakeLists.txt
    ├── main.c
    ├── library_led_c.h
    └── library_led_c.c
```

---

## Autor

**Yeison Dénnir Termal Cuastumal**  
Ingeniería Electrónica — Universidad Nacional de Colombia  2026
[GitHub](https://github.com/DENCODE31)


---

## Estado del proyecto

**COMPLETADO** — Semestre 2026-1 cerrado.

- Fecha cierre: 2026-06-18
- Materia: STR (Sistemas Tiempo Real)
- Entrega: aprobada
- Estado código: funcional, archivado