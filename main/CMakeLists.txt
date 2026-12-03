idf_component_register(SRCS "sensor_radar.c" "main.c" "Built_LED.c" "sensor_temp.c" "mqtt_publisher.c"
                    INCLUDE_DIRS "."
                    PRIV_REQUIRES esp_driver_gpio esp_timer esp_driver_uart nvs_flash esp_netif esp_event esp_wifi protocol_examples_common mqtt)