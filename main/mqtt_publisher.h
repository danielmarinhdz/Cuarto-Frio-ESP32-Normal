#ifndef MQTT_PUBLISHER_H
#define MQTT_PUBLISHER_H

#include "esp_err.h"
#include "sensor_temp.h"
#include "sensor_radar.h"

esp_err_t mqtt_publisher_init(void);
void mqtt_publisher_enviar(const datos_temperatura_t *datos,
                           const datos_radar_t *radar);

#endif // MQTT_PUBLISHER_H