#ifndef CONFIG_PINS_H
#define CONFIG_PINS_H

#include "driver/gpio.h"

// --- Cantidad de sensores en el sistema ---
#define NUM_SENSORES_TEMP   4
#define NUM_RADARES         2

// --- Bus RS485 para sensores XY-MD03 ---
// Los 4 sensores comparten estos dos pines; cada uno se distingue por su
// dirección Modbus (DIRECCIONES_TEMP en sensor_temp.c).
// Cableado: GPIO18 va al pin RX del modulo y GPIO17 a su pin TX. Por eso el
// TX del ESP32 es GPIO18 y el RX del ESP32 es GPIO17. Con esta asignacion el
// equipo confirmo lecturas correctas en el hardware (25 nov 2026).
#define PIN_RS485_TX        GPIO_NUM_18
#define PIN_RS485_RX        GPIO_NUM_17

// NOTA (version ESP32 normal): GPIO17 y GPIO18 sirven en modulos
// ESP32-WROOM-32. En modulos ESP32-WROVER el GPIO17 lo usa la PSRAM y NO se
// puede usar; en ese caso cambia PIN_RS485_RX a otro pin libre (ej. GPIO16
// tampoco sirve en WROVER; usa GPIO19 o GPIO21).

// --- Pines de los radares HLK-LD2410C (salida OUT) ---
// No usar GPIO5 (ni otros pines de arranque/strapping): en algunas placas
// tiene una pull-up externa, LED o CS de SD que le gana a la pull-down
// interna y marca presencia sin sensor conectado (visto el 28 nov 2026).
// Tampoco GPIO34-39: no tienen pull-down interna y quedarian flotando.
#define PIN_RADAR_1         GPIO_NUM_4
#define PIN_RADAR_2         GPIO_NUM_27

// --- Indicador de estado en placa ---
// La ESP32 normal no tiene GPIO48 ni LED RGB integrado. Se usa GPIO2, que en
// la mayoria de las placas DevKit (ej. DOIT ESP32 DevKit V1) es el LED azul
// integrado. Si tu placa no tiene LED en GPIO2, conecta un LED con una
// resistencia de 330 ohms entre GPIO2 y GND.
// Como el LED es de un solo color, el estado se muestra con parpadeos
// (ver Built_LED.c).
#define PIN_LED_SISTEMA     GPIO_NUM_2

#endif // CONFIG_PINS_H