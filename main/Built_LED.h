#ifndef BUILT_LED_H
#define BUILT_LED_H

#include <stdint.h>
#include "esp_err.h"

// Inicializa el LED integrado (GPIO2, un solo color) de la ESP32 normal
esp_err_t Built_LED_init(void);

// Pide un "color" de estado; en la ESP32 normal se muestra como parpadeo
// (ver la tabla en Built_LED.c)
void Built_LED_set_color(uint8_t r, uint8_t g, uint8_t b);

// Apaga por completo el LED
void Built_LED_apagar(void);

#endif // BUILT_LED_H