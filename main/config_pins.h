#ifndef CONFIG_PINS_H
#define CONFIG_PINS_H

#include "driver/gpio.h"

// --- Cantidad de sensores en el sistema ---
#define NUM_SENSORES_TEMP   4
#define NUM_RADARES         1

// --- Bus RS485 para sensores XY-MD03 ---
// Los 4 sensores comparten estos dos pines; cada uno se distingue por su
// dirección Modbus (DIRECCIONES_TEMP en sensor_temp.c).
// Todos los pines usados estan en la fila IZQUIERDA del DevKit (lado de
// D34...D13), para cablear todo de un solo lado.
// Cableado: el TX del ESP32 (GPIO33) va al pin RX del modulo y el RX del
// ESP32 (GPIO32) a su pin TX. Es la misma logica que se confirmo con
// GPIO18/GPIO17 el 25 nov 2026; solo cambiaron los numeros de pin.
// GPIO32 y GPIO33 tambien sirven en modulos WROVER (no los usa la PSRAM).
#define PIN_RS485_TX        GPIO_NUM_33
#define PIN_RS485_RX        GPIO_NUM_32

// --- Pin del radar HLK-LD2410C (salida OUT) ---
// Solo hay un radar de presencia (el segundo se descarto el 1 dic 2026).
// No usar GPIO5 (ni otros pines de arranque/strapping): en algunas placas
// tiene una pull-up externa, LED o CS de SD que le gana a la pull-down
// interna y marca presencia sin sensor conectado (visto el 28 nov 2026).
// Tampoco GPIO34-39: no tienen pull-down interna y quedarian flotando.
// Tampoco GPIO12 (strapping: si esta en alto al arrancar la placa no bootea).
#define PIN_RADAR_1         GPIO_NUM_26

// --- Indicador de estado en placa ---
// La ESP32 normal no tiene GPIO48 ni LED RGB integrado. Se usa GPIO2, que en
// la mayoria de las placas DevKit (ej. DOIT ESP32 DevKit V1) es el LED azul
// integrado. Si tu placa no tiene LED en GPIO2, conecta un LED con una
// resistencia de 330 ohms entre GPIO2 y GND.
// Se deja en GPIO2 porque el LED ya viene en la placa (no requiere cable).
// Como el LED es de un solo color, el estado se muestra con parpadeos
// (ver Built_LED.c).
#define PIN_LED_SISTEMA     GPIO_NUM_2

#endif // CONFIG_PINS_H