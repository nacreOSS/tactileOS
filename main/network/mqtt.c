#include "mqtt.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "at.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "internal.h"
#include "mqtt_client.h"
#include "wifi.h"

#define MQTT_URI_CAPACITY 128
#define MQTT_TOPIC_CAPACITY 96

static esp_mqtt_client_handle_t client;
static char broker_uri[MQTT_URI_CAPACITY];
static volatile bool connected;
static tactile_mqtt_message_cb_t message_callback;
static void *message_callback_context;

static void handle_connect_command(const char *arguments);
static void handle_publish_command(const char *arguments);
static void handle_subscribe_command(const char *arguments);
static void handle_unsubscribe_command(const char *arguments);
static void handle_disconnect_command(const char *arguments);
static void handle_status_command(const char *arguments);

static void emit_quoted(const char *data, size_t length) {
  char chunk[64];
  size_t used = 0;
  for (size_t i = 0; i < length; ++i) {
    const unsigned char value = (unsigned char)data[i];
    if (value == '"' || value == '\\') {
      chunk[used++] = '\\';
      chunk[used++] = (char)value;
    } else {
      chunk[used++] = value >= 0x20 && value <= 0x7e ? (char)value : '?';
    }
    if (used >= sizeof(chunk) - 2) {
      chunk[used] = '\0';
      at_write_unsolicited(chunk);
      used = 0;
    }
  }
  if (used != 0) {
    chunk[used] = '\0';
    at_write_unsolicited(chunk);
  }
}

static void mqtt_event_handler(void *handler_args, esp_event_base_t event_base,
                               int32_t event_id, void *event_data) {
  (void)handler_args;
  (void)event_base;
  esp_mqtt_event_handle_t event = event_data;
  char response[64];

  switch ((esp_mqtt_event_id_t)event_id) {
  case MQTT_EVENT_CONNECTED:
    connected = true;
    at_write_unsolicited("\r\n+MQTT:CONNECTED\r\n");
    break;
  case MQTT_EVENT_DISCONNECTED:
    connected = false;
    at_write_unsolicited("\r\n+MQTT:DISCONNECTED\r\n");
    break;
  case MQTT_EVENT_SUBSCRIBED:
    snprintf(response, sizeof(response), "\r\n+MQTT:SUBSCRIBED:%d\r\n",
             event != NULL ? event->msg_id : -1);
    at_write_unsolicited(response);
    break;
  case MQTT_EVENT_UNSUBSCRIBED:
    snprintf(response, sizeof(response), "\r\n+MQTT:UNSUBSCRIBED:%d\r\n",
             event != NULL ? event->msg_id : -1);
    at_write_unsolicited(response);
    break;
  case MQTT_EVENT_PUBLISHED:
    snprintf(response, sizeof(response), "\r\n+MQTT:PUBLISHED:%d\r\n",
             event != NULL ? event->msg_id : -1);
    at_write_unsolicited(response);
    break;
  case MQTT_EVENT_DATA:
    if (event != NULL) {
      char header[64];
      snprintf(header, sizeof(header), "\r\n+MQTT:DATA:%d,%d/%d,\"",
               event->msg_id, event->current_data_offset,
               event->total_data_len);
      at_write_unsolicited(header);
      if (event->topic != NULL && event->topic_len > 0)
        emit_quoted(event->topic, (size_t)event->topic_len);
      at_write_unsolicited("\",\"");
      if (event->data != NULL && event->data_len > 0)
        emit_quoted(event->data, (size_t)event->data_len);
      at_write_unsolicited("\"\r\n");
      if (message_callback != NULL)
        message_callback(event->topic, event->topic_len > 0
                                            ? (size_t)event->topic_len
                                            : 0,
                         event->data, event->data_len > 0
                                          ? (size_t)event->data_len
                                          : 0,
                         event->current_data_offset > 0
                             ? (size_t)event->current_data_offset
                             : 0,
                         event->total_data_len > 0
                             ? (size_t)event->total_data_len
                             : 0,
                         message_callback_context);
    }
    break;
  case MQTT_EVENT_ERROR:
    connected = false;
    if (event != NULL && event->error_handle != NULL) {
      snprintf(response, sizeof(response), "\r\n+MQTT:ERROR:%d\r\n",
               (int)event->error_handle->error_type);
      at_write_unsolicited(response);
    } else {
      at_write_unsolicited("\r\n+MQTT:ERROR\r\n");
    }
    break;
  default:
    break;
  }
}

bool tactile_mqtt_is_connected(void) { return connected; }

int tactile_mqtt_publish(const char *topic, const char *payload, int qos,
                         bool retain) {
  if (client == NULL || !connected || topic == NULL || payload == NULL ||
      qos < 0 || qos > 2)
    return -1;
  return esp_mqtt_client_publish(client, topic, payload, 0, qos, retain);
}

int tactile_mqtt_subscribe(const char *topic, int qos) {
  if (client == NULL || !connected || topic == NULL || qos < 0 || qos > 2)
    return -1;
  return esp_mqtt_client_subscribe(client, topic, qos);
}

int tactile_mqtt_unsubscribe(const char *topic) {
  if (client == NULL || !connected || topic == NULL)
    return -1;
  return esp_mqtt_client_unsubscribe(client, topic);
}

esp_err_t tactile_mqtt_disconnect(void) {
  if (client == NULL)
    return ESP_ERR_INVALID_STATE;
  const esp_err_t result = esp_mqtt_client_stop(client);
  if (result != ESP_OK)
    return result;
  const esp_err_t destroy_result = esp_mqtt_client_destroy(client);
  if (destroy_result == ESP_OK) {
    client = NULL;
    connected = false;
  }
  return destroy_result;
}

static bool has_uri_scheme(const char *uri, const char *scheme) {
  while (*scheme != '\0') {
    if (toupper((unsigned char)*uri) != toupper((unsigned char)*scheme))
      return false;
    ++uri;
    ++scheme;
  }
  return true;
}

esp_err_t tactile_mqtt_connect(const char *uri) {
  if (uri == NULL || uri[0] == '\0' || strlen(uri) >= sizeof(broker_uri))
    return ESP_ERR_INVALID_ARG;
  if (!tactile_wifi_is_connected()) {
    return ESP_ERR_WIFI_NOT_CONNECT;
  }
  if (client != NULL) {
    return ESP_ERR_INVALID_STATE;
  }

  const bool secure = has_uri_scheme(uri, "mqtts://");
  if (!secure && !has_uri_scheme(uri, "mqtt://"))
    return ESP_ERR_INVALID_ARG;
  if (secure && tactile_network_ensure_time() != ESP_OK) {
    return ESP_ERR_TIMEOUT;
  }

  strcpy(broker_uri, uri);
  const esp_mqtt_client_config_t config = {
      .broker.address.uri = broker_uri,
      .broker.verification.crt_bundle_attach =
          secure ? esp_crt_bundle_attach : NULL,
  };
  client = esp_mqtt_client_init(&config);
  if (client == NULL)
    return ESP_ERR_NO_MEM;

  esp_err_t result = esp_mqtt_client_register_event(
      client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
  if (result == ESP_OK)
    result = esp_mqtt_client_start(client);
  if (result != ESP_OK) {
    (void)esp_mqtt_client_destroy(client);
    client = NULL;
    return result;
  }
  return ESP_OK;
}

void tactile_mqtt_set_message_handler(tactile_mqtt_message_cb_t callback,
                                      void *context) {
  message_callback = callback;
  message_callback_context = context;
}

static void handle_connect_command(const char *arguments) {
  const esp_err_t result = tactile_mqtt_connect(arguments);
  if (result == ESP_OK) {
    at_write_unsolicited("\r\n+MQTT:CONNECTING\r\n");
    at_respond_ok();
  } else if (result == ESP_ERR_WIFI_NOT_CONNECT) {
    at_respond_error("WIFI_NOT_CONNECTED");
  } else if (result == ESP_ERR_INVALID_STATE) {
    at_respond_error("MQTT_CLIENT_ALREADY_STARTED");
  } else if (result == ESP_ERR_TIMEOUT) {
    at_respond_error("TLS_TIME_SYNC_FAILED");
  } else if (result == ESP_ERR_INVALID_ARG) {
    at_respond_error("INVALID_MQTT_URI");
  } else {
    at_respond_error("MQTT_START_FAILED");
  }
}

static void handle_publish_command(const char *arguments) {
  const char *separator = strchr(arguments, ',');
  if (separator == NULL) {
    at_respond_error("INVALID_MQTT_PUBLISH_ARGUMENTS");
    return;
  }
  const size_t topic_length = (size_t)(separator - arguments);
  if (topic_length == 0 || topic_length >= MQTT_TOPIC_CAPACITY) {
    at_respond_error("INVALID_MQTT_TOPIC");
    return;
  }
  char topic[MQTT_TOPIC_CAPACITY];
  memcpy(topic, arguments, topic_length);
  topic[topic_length] = '\0';
  const int message_id = tactile_mqtt_publish(topic, separator + 1, 0, false);
  if (message_id < 0)
    at_respond_error("MQTT_PUBLISH_FAILED");
  else
    at_respond_ok();
}

static bool parse_qos(const char *text, int *qos) {
  if (text == NULL || text[0] < '0' || text[0] > '2' || text[1] != '\0')
    return false;
  *qos = text[0] - '0';
  return true;
}

static void handle_subscribe_command(const char *arguments) {
  const char *separator = strchr(arguments, ',');
  const size_t topic_length = separator != NULL
                                  ? (size_t)(separator - arguments)
                                  : strlen(arguments);
  if (topic_length == 0 || topic_length >= MQTT_TOPIC_CAPACITY) {
    at_respond_error("INVALID_MQTT_TOPIC");
    return;
  }
  int qos = 0;
  if (separator != NULL && !parse_qos(separator + 1, &qos)) {
    at_respond_error("INVALID_MQTT_QOS");
    return;
  }
  char topic[MQTT_TOPIC_CAPACITY];
  memcpy(topic, arguments, topic_length);
  topic[topic_length] = '\0';
  if (tactile_mqtt_subscribe(topic, qos) < 0)
    at_respond_error("MQTT_SUBSCRIBE_FAILED");
  else
    at_respond_ok();
}

static void handle_unsubscribe_command(const char *arguments) {
  if (arguments[0] == '\0' || strchr(arguments, ',') != NULL) {
    at_respond_error("INVALID_MQTT_TOPIC");
    return;
  }
  if (tactile_mqtt_unsubscribe(arguments) < 0)
    at_respond_error("MQTT_UNSUBSCRIBE_FAILED");
  else
    at_respond_ok();
}

static void handle_disconnect_command(const char *arguments) {
  if (arguments[0] != '\0') {
    at_respond_error("INVALID_MQTT_DISCONNECT_ARGUMENTS");
    return;
  }
  const esp_err_t result = tactile_mqtt_disconnect();
  if (result == ESP_OK) {
    at_write_unsolicited("\r\n+MQTT:STOPPED\r\n");
    at_respond_ok();
  } else {
    at_respond_error("MQTT_DISCONNECT_FAILED");
  }
}

static void handle_status_command(const char *arguments) {
  if (strcmp(arguments, "?") != 0) {
    at_respond_error("INVALID_MQTT_STATUS_ARGUMENTS");
    return;
  }
  at_write_unsolicited(connected ? "\r\n+MQTT:STATE=CONNECTED\r\n"
                                 : (client != NULL
                                        ? "\r\n+MQTT:STATE=CONNECTING\r\n"
                                        : "\r\n+MQTT:STATE=STOPPED\r\n"));
  at_respond_ok();
}

esp_err_t tactile_mqtt_init(void) {
  esp_err_t result = at_register_command("MQTTCONNECT", handle_connect_command);
  if (result != ESP_OK)
    return result;
  result = at_register_command("MQTTPUB", handle_publish_command);
  if (result != ESP_OK)
    return result;
  result = at_register_command("MQTTSUB", handle_subscribe_command);
  if (result != ESP_OK)
    return result;
  result = at_register_command("MQTTUNSUB", handle_unsubscribe_command);
  if (result != ESP_OK)
    return result;
  result = at_register_command("MQTTDISCONNECT", handle_disconnect_command);
  if (result != ESP_OK)
    return result;
  return at_register_command("MQTT", handle_status_command);
}
