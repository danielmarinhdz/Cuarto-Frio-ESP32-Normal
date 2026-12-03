#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include "Built_LED.h"
#include "sensor_radar.h"
#include "sensor_temp.h"
#include "mqtt_publisher.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#define MODO_CAMBIAR_DIRECCION 0
#define DIRECCION_ACTUAL 1
#define DIRECCION_NUEVA  4

// Periodos de muestreo. La temperatura se lee en su propia tarea porque leer
// los 4 sensores tarda ~1.4 s (300 ms de espera por sensor) y no debe frenar
// a los radares.
#define PERIODO_RADAR_MS   500
#define PERIODO_TEMP_MS    10000
// Se publica por MQTT al cambiar la presencia, al llegar una lectura nueva de
// temperatura y, si nada cambia, cada PERIODO_LATIDO_MS (el dashboard marca
// "sin comunicacion" si pasan mas de 10 s sin mensajes).
#define PERIODO_LATIDO_MS  2000
// Red de seguridad: si pasa este tiempo sin conexion MQTT (WiFi caido que no
// se recupera, fallo al arrancar el WiFi, etc.) se reinicia la ESP32, que es
// lo mismo que desconectar y conectar la power bank.
#define MAX_SIN_MQTT_MS    (5 * 60 * 1000)

static const char *TAG = "APP";

// Ultima lectura de temperatura, compartida entre la tarea de temperatura
// (escribe) y el ciclo principal (lee y publica).
static SemaphoreHandle_t mutex_temp;
static datos_temperatura_t ultima_temp;
static esp_err_t ultimo_err_temp = ESP_FAIL;
static uint32_t lecturas_temp;   // sube en 1 con cada lectura nueva

static void tarea_temperatura(void *arg)
{
    (void)arg;

    while (1) {
        datos_temperatura_t datos = {0};
        esp_err_t err = temp_leer_todos(&datos);

        xSemaphoreTake(mutex_temp, portMAX_DELAY);
        ultima_temp = datos;
        ultimo_err_temp = err;
        lecturas_temp++;
        xSemaphoreGive(mutex_temp);

        vTaskDelay(pdMS_TO_TICKS(PERIODO_TEMP_MS));
    }
}

static void imprimir_temperaturas(esp_err_t err, const datos_temperatura_t *datos)
{
    printf("----------------------------\n");
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Fallo al leer el sensor de temperatura: %s",
                 esp_err_to_name(err));
        return;
    }
    for (int i = 0; i < NUM_SENSORES_TEMP; i++) {
        const lectura_temperatura_t *sensor = &datos->sensores[i];
        if (sensor->disponible) {
            printf("Sensor Temperatura %u: %.1f C, %.1f %%\n", sensor->direccion,
                   sensor->grados_c, sensor->humedad);
        } else {
            printf("Sensor Temperatura %u: no responde\n", sensor->direccion);
        }
    }
}

static void imprimir_presencia(const datos_radar_t *radar)
{
    printf("Sensor Presencia %d: %s\n", PIN_RADAR_1,
           radar->presencia_detectada[0] ? "detectada" : "no detectada");
}

static void actualizar_led(esp_err_t err, const datos_temperatura_t *datos)
{
    int sensores_disponibles = 0;
    if (err == ESP_OK) {
        for (int i = 0; i < NUM_SENSORES_TEMP; i++) {
            if (datos->sensores[i].disponible) {
                sensores_disponibles++;
            }
        }
    }
    if (sensores_disponibles == NUM_SENSORES_TEMP) {
        Built_LED_set_color(0, 25, 0);
    } else if (sensores_disponibles == 0) {
        Built_LED_set_color(25, 0, 0);
    } else {
        Built_LED_set_color(25, 25, 0);
    }
}

static void tarea_conexion_mqtt(void *arg)
{
    (void)arg;

    ESP_LOGI(TAG, "Iniciando WiFi/MQTT en segundo plano");
    esp_err_t err = mqtt_publisher_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo iniciar WiFi/MQTT: %s", esp_err_to_name(err));
    }

    vTaskDelete(NULL);
}

static bool inicializar_modulos(bool *led_disponible)
{
    esp_err_t err = Built_LED_init();
    *led_disponible = err == ESP_OK;
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Fallo al inicializar el LED integrado: %s",
                 esp_err_to_name(err));
    }

    err = temp_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Fallo al inicializar el sensor de temperatura: %s",
                 esp_err_to_name(err));
        if (*led_disponible) {
            Built_LED_set_color(0, 0, 25);
        }
        return false;
    }

    err = radar_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Fallo al inicializar el radar: %s", esp_err_to_name(err));
        if (*led_disponible) {
            Built_LED_set_color(0, 0, 25);
        }
        return false;
    }

    return true;
}

void app_main(void)
{
    bool led_disponible = false;
    if (!inicializar_modulos(&led_disponible)) {
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(1000));

#if MODO_CAMBIAR_DIRECCION
    printf("Cambiando direccion %d -> %d ...\n", DIRECCION_ACTUAL, DIRECCION_NUEVA);
    if (temp_cambiar_direccion(DIRECCION_ACTUAL, DIRECCION_NUEVA)) {
        printf("Listo. El sensor ahora tiene la direccion %d.\n", DIRECCION_NUEVA);
    } else {
        printf("El sensor no respondio. Revisa conexiones y que solo haya uno conectado.\n");
    }
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
#else
    if (xTaskCreate(tarea_conexion_mqtt, "mqtt_init", 4096, NULL, 5, NULL) != pdPASS) {
        ESP_LOGE(TAG, "No se pudo crear la tarea WiFi/MQTT; los sensores seguiran activos");
    }

    mutex_temp = xSemaphoreCreateMutex();
    if (mutex_temp == NULL ||
        xTaskCreate(tarea_temperatura, "temperatura", 4096, NULL, 4, NULL) != pdPASS) {
        ESP_LOGE(TAG, "No se pudo crear la tarea de temperatura");
        if (led_disponible) {
            Built_LED_set_color(0, 0, 25);
        }
        return;
    }

    uint32_t lecturas_vistas = 0;
    datos_radar_t radar_anterior = {0};
    bool primera_vuelta = true;
    TickType_t ultimo_envio = xTaskGetTickCount();
    TickType_t ultima_vez_conectado = xTaskGetTickCount();

    while (1) {
        datos_radar_t datos_radar = {0};
        radar_actualizar_estado(&datos_radar);

        datos_temperatura_t datos_temp;
        esp_err_t err;
        uint32_t lecturas;
        xSemaphoreTake(mutex_temp, portMAX_DELAY);
        datos_temp = ultima_temp;
        err = ultimo_err_temp;
        lecturas = lecturas_temp;
        xSemaphoreGive(mutex_temp);

        bool temp_nueva = lecturas != lecturas_vistas;
        lecturas_vistas = lecturas;
        bool cambio_presencia = primera_vuelta;
        for (int i = 0; i < NUM_RADARES; i++) {
            if (datos_radar.presencia_detectada[i] != radar_anterior.presencia_detectada[i]) {
                cambio_presencia = true;
            }
        }
        radar_anterior = datos_radar;
        primera_vuelta = false;

        if (temp_nueva) {
            imprimir_temperaturas(err, &datos_temp);
            if (led_disponible) {
                actualizar_led(err, &datos_temp);
            }
        }
        if (temp_nueva || cambio_presencia) {
            imprimir_presencia(&datos_radar);
        }

        // Sin ninguna lectura de temperatura todavia no se publica (el
        // mensaje llevaria temperaturas vacias de arranque).
        TickType_t ahora = xTaskGetTickCount();
        bool toca_latido = (ahora - ultimo_envio) >= pdMS_TO_TICKS(PERIODO_LATIDO_MS);
        if (lecturas > 0 && err == ESP_OK &&
            (temp_nueva || cambio_presencia || toca_latido)) {
            mqtt_publisher_enviar(&datos_temp, &datos_radar);
            ultimo_envio = ahora;
        }

        if (mqtt_publisher_conectado()) {
            ultima_vez_conectado = ahora;
        } else if ((ahora - ultima_vez_conectado) >= pdMS_TO_TICKS(MAX_SIN_MQTT_MS)) {
            ESP_LOGE(TAG, "%d min sin conexion MQTT; reiniciando la ESP32",
                     MAX_SIN_MQTT_MS / 60000);
            esp_restart();
        }

        vTaskDelay(pdMS_TO_TICKS(PERIODO_RADAR_MS));
    }
#endif
}