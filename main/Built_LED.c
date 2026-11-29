#include "Built_LED.h"
#include "config_pins.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "esp_log.h"

// Version para ESP32 normal: el LED integrado (GPIO2) es de un solo color,
// no RGB. main.c sigue pidiendo colores igual que en la ESP32-S3, y aqui
// cada color se traduce a un patron de parpadeo:
//   verde    (todos los sensores responden)   -> encendido fijo
//   amarillo (algunos sensores responden)     -> parpadeo lento (1 vez por segundo)
//   rojo     (ningun sensor responde / error) -> parpadeo rapido (4 veces por segundo)
//   azul     (fallo al iniciar)               -> parpadeo muy rapido (10 veces por segundo)
//   apagado                                   -> apagado

static const char *TAG = "BUILT_LED";

static esp_timer_handle_t timer_parpadeo = NULL;
static bool led_inicializado = false;
static int nivel_led = 0;
static int64_t medio_periodo_actual_us = -1;  // -1 = sin patron todavia

// El timer llama a esta funcion cada medio periodo: enciende/apaga el LED.
static void cambiar_nivel(void *arg)
{
    (void)arg;
    nivel_led = !nivel_led;
    gpio_set_level(PIN_LED_SISTEMA, nivel_led);
}

// medio_periodo_us = 0 significa "sin parpadeo" (el LED queda fijo en 'fijo').
static void aplicar_patron(int64_t medio_periodo_us, int fijo)
{
    if (!led_inicializado) {
        return;
    }
    if (medio_periodo_us == medio_periodo_actual_us &&
        (medio_periodo_us != 0 || fijo == nivel_led)) {
        return;  // ya esta en ese patron; no reiniciar el parpadeo
    }

    esp_timer_stop(timer_parpadeo);  // da error si no estaba corriendo; se ignora
    medio_periodo_actual_us = medio_periodo_us;

    if (medio_periodo_us == 0) {
        nivel_led = fijo;
        gpio_set_level(PIN_LED_SISTEMA, nivel_led);
        return;
    }

    nivel_led = 1;
    gpio_set_level(PIN_LED_SISTEMA, nivel_led);
    esp_err_t err = esp_timer_start_periodic(timer_parpadeo, medio_periodo_us);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo iniciar el parpadeo: %s", esp_err_to_name(err));
    }
}

esp_err_t Built_LED_init(void) {
    ESP_LOGI(TAG, "Inicializando LED en GPIO%d...", PIN_LED_SISTEMA);

    gpio_config_t io_conf = {
        .pin_bit_mask = 1ULL << PIN_LED_SISTEMA,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&io_conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo configurar el GPIO del LED: %s", esp_err_to_name(err));
        return err;
    }

    const esp_timer_create_args_t args = {
        .callback = cambiar_nivel,
        .name = "led_parpadeo",
    };
    err = esp_timer_create(&args, &timer_parpadeo);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo crear el timer del LED: %s", esp_err_to_name(err));
        return err;
    }

    led_inicializado = true;
    Built_LED_apagar();
    return ESP_OK;
}

void Built_LED_set_color(uint8_t r, uint8_t g, uint8_t b) {
    if (r == 0 && g == 0 && b == 0) {
        aplicar_patron(0, 0);              // apagado
    } else if (r > 0 && g > 0) {
        aplicar_patron(500 * 1000, 0);     // amarillo -> parpadeo lento
    } else if (g > 0) {
        aplicar_patron(0, 1);              // verde -> fijo
    } else if (r > 0) {
        aplicar_patron(125 * 1000, 0);     // rojo -> parpadeo rapido
    } else {
        aplicar_patron(50 * 1000, 0);      // azul -> parpadeo muy rapido
    }
}

void Built_LED_apagar(void) {
    aplicar_patron(0, 0);
}
