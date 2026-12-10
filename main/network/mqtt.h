#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

typedef void (*tactile_mqtt_message_cb_t)(const char *topic,
                                          size_t topic_length,
                                          const char *payload,
                                          size_t payload_length,
                                          size_t offset,
                                          size_t total_length,
                                          void *context);

esp_err_t tactile_mqtt_init(void);
esp_err_t tactile_mqtt_connect(const char *uri);
void tactile_mqtt_set_message_handler(tactile_mqtt_message_cb_t callback,
                                      void *context);
bool tactile_mqtt_is_connected(void);
int tactile_mqtt_publish(const char *topic, const char *payload, int qos,
                         bool retain);
int tactile_mqtt_subscribe(const char *topic, int qos);
int tactile_mqtt_unsubscribe(const char *topic);
esp_err_t tactile_mqtt_disconnect(void);
