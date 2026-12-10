#include "wifi.h"

#include <stdio.h>
#include <string.h>

#include "at.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_ip_addr.h"
#include "nvs.h"
#include "esp_wifi.h"

#define TAG "tactile_wifi"
#define SSID_CAPACITY 33
#define PASSWORD_CAPACITY 64
#define URL_CAPACITY 120
#define WIFI_NVS_NAMESPACE "wifi"
#define WIFI_NVS_SSID_KEY "ssid"
#define WIFI_NVS_PASSWORD_KEY "password"

static bool initialized;
static volatile bool connected;

static void wifi_event_handler(void *argument, esp_event_base_t event_base,
                               int32_t event_id, void *event_data) {
  (void)argument;
  if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_CONNECTED) {
    at_write_unsolicited("\r\n+WIFI:ASSOCIATED\r\n");
  } else if (event_base == WIFI_EVENT &&
             event_id == WIFI_EVENT_STA_DISCONNECTED) {
    connected = false;
    const wifi_event_sta_disconnected_t *event = event_data;
    char message[64];
    snprintf(message, sizeof(message), "\r\n+WIFI:DISCONNECTED,REASON:%u\r\n",
             (unsigned)(event != NULL ? event->reason : 0));
    at_write_unsolicited(message);
  } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
    connected = true;
    const ip_event_got_ip_t *event = event_data;
    if (event != NULL) {
      char message[64];
      snprintf(message, sizeof(message), "\r\n+WIFI:CONNECTED," IPSTR "\r\n",
               IP2STR(&event->ip_info.ip));
      at_write_unsolicited(message);
    }
  }
}

esp_err_t tactile_wifi_connect(const char *ssid, const char *password) {
  if (!initialized || ssid == NULL || password == NULL || ssid[0] == '\0')
    return ESP_ERR_INVALID_ARG;

  wifi_config_t config = {0};
  const size_t ssid_length = strnlen(ssid, sizeof(config.sta.ssid) + 1);
  const size_t password_length = strnlen(password, sizeof(config.sta.password));
  if (ssid_length > sizeof(config.sta.ssid) ||
      password_length >= sizeof(config.sta.password))
    return ESP_ERR_INVALID_SIZE;

  memcpy(config.sta.ssid, ssid, ssid_length);
  memcpy(config.sta.password, password, password_length + 1);
  config.sta.threshold.authmode = password_length == 0
                                      ? WIFI_AUTH_OPEN
                                      : WIFI_AUTH_WPA2_PSK;
  esp_err_t result = esp_wifi_set_config(WIFI_IF_STA, &config);
  if (result != ESP_OK)
    return result;

  connected = false;
  return esp_wifi_connect();
}

esp_err_t tactile_wifi_save_credentials(const char *ssid,
                                         const char *password) {
  if (ssid == NULL || password == NULL || ssid[0] == '\0')
    return ESP_ERR_INVALID_ARG;
  const size_t ssid_length = strnlen(ssid, SSID_CAPACITY);
  const size_t password_length = strnlen(password, PASSWORD_CAPACITY);
  if (ssid_length >= SSID_CAPACITY || password_length >= PASSWORD_CAPACITY)
    return ESP_ERR_INVALID_SIZE;

  nvs_handle_t handle;
  esp_err_t result = nvs_open(WIFI_NVS_NAMESPACE, NVS_READWRITE, &handle);
  if (result != ESP_OK)
    return result;
  result = nvs_set_str(handle, WIFI_NVS_SSID_KEY, ssid);
  if (result == ESP_OK)
    result = nvs_set_str(handle, WIFI_NVS_PASSWORD_KEY, password);
  if (result == ESP_OK)
    result = nvs_commit(handle);
  nvs_close(handle);
  return result;
}

esp_err_t tactile_wifi_reconnect(void) {
  nvs_handle_t handle;
  esp_err_t result = nvs_open(WIFI_NVS_NAMESPACE, NVS_READONLY, &handle);
  if (result != ESP_OK)
    return result;

  char ssid[SSID_CAPACITY];
  char password[PASSWORD_CAPACITY];
  size_t ssid_length = sizeof(ssid);
  size_t password_length = sizeof(password);
  result = nvs_get_str(handle, WIFI_NVS_SSID_KEY, ssid, &ssid_length);
  if (result == ESP_OK)
    result = nvs_get_str(handle, WIFI_NVS_PASSWORD_KEY, password,
                         &password_length);
  nvs_close(handle);
  if (result != ESP_OK)
    return result;
  return tactile_wifi_connect(ssid, password);
}

bool tactile_wifi_is_connected(void) { return connected; }

static void format_ssid(const uint8_t *raw_ssid, size_t ssid_length,
                        char *formatted, size_t capacity) {
  size_t output_length = 0;
  for (size_t i = 0; i < ssid_length && raw_ssid[i] != '\0'; ++i) {
    const unsigned char character = raw_ssid[i];
    if (character >= 0x20 && character <= 0x7e && character != '"' &&
        character != '\\') {
      if (output_length + 1 >= capacity)
        break;
      formatted[output_length++] = (char)character;
    } else if (character == '"' || character == '\\') {
      if (output_length + 2 >= capacity)
        break;
      formatted[output_length++] = '\\';
      formatted[output_length++] = (char)character;
    } else {
      if (output_length + 1 >= capacity)
        break;
      formatted[output_length++] = '?';
    }
  }
  formatted[output_length] = '\0';
}

typedef struct {
  tactile_wifi_http_data_cb_t callback;
  void *context;
} http_callback_context_t;

static esp_err_t http_event_adapter(esp_http_client_event_t *event) {
  if (event->event_id == HTTP_EVENT_ON_DATA && event->data != NULL &&
      event->data_len > 0) {
    http_callback_context_t *context = event->user_data;
    if (context != NULL && context->callback != NULL)
      context->callback((const char *)event->data, (size_t)event->data_len,
                        context->context);
  }
  return ESP_OK;
}

esp_err_t tactile_wifi_http_get(const char *url,
                                tactile_wifi_http_data_cb_t on_data,
                                void *context, int *status_code) {
  if (url == NULL || url[0] == '\0')
    return ESP_ERR_INVALID_ARG;
  if (!tactile_wifi_is_connected())
    return ESP_ERR_WIFI_NOT_CONNECT;

  http_callback_context_t callback_context = {
      .callback = on_data,
      .context = context,
  };
  const esp_http_client_config_t config = {
      .url = url,
      .event_handler = http_event_adapter,
      .user_data = &callback_context,
      .timeout_ms = 15000,
  };
  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (client == NULL)
    return ESP_ERR_NO_MEM;

  const esp_err_t result = esp_http_client_perform(client);
  if (result == ESP_OK && status_code != NULL)
    *status_code = esp_http_client_get_status_code(client);
  esp_http_client_cleanup(client);
  return result;
}

static void handle_join_command(const char *arguments) {
  if (strcmp(arguments, "?") == 0) {
    if (!initialized) {
      at_respond_error("WIFI_NOT_INITIALIZED");
      return;
    }

    wifi_config_t config = {0};
    uint8_t mac[6];
    if (esp_wifi_get_config(WIFI_IF_STA, &config) != ESP_OK ||
        esp_wifi_get_mac(WIFI_IF_STA, mac) != ESP_OK) {
      at_respond_error("WIFI_INFO_UNAVAILABLE");
      return;
    }

    char formatted_ssid[sizeof(config.sta.ssid) * 2 + 1];
    format_ssid(config.sta.ssid, sizeof(config.sta.ssid), formatted_ssid,
                sizeof(formatted_ssid));
    char response[160];
    snprintf(response, sizeof(response),
             "\r\n+CWJAP:\"%s\",STA_MAC:%02X:%02X:%02X:%02X:%02X:%02X,%s\r\n",
             formatted_ssid, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
             connected ? "CONNECTED" : "DISCONNECTED");
    at_write_unsolicited(response);
    at_respond_ok();
    return;
  }

  if (arguments[0] == '\0') {
    const esp_err_t result = tactile_wifi_reconnect();
    if (result == ESP_OK) {
      at_write_unsolicited("\r\n+WIFI:RECONNECTING\r\n");
      at_respond_ok();
    } else {
      at_respond_error(result == ESP_ERR_NVS_NOT_FOUND
                           ? "NO_SAVED_WIFI_CREDENTIALS"
                           : "WIFI_RECONNECT_FAILED");
    }
    return;
  }

  const char *separator = strchr(arguments, ',');
  if (separator == NULL) {
    at_respond_error("INVALID_WIFI_CREDENTIALS");
    return;
  }

  const size_t ssid_length = (size_t)(separator - arguments);
  const size_t password_length = strlen(separator + 1);
  if (ssid_length == 0 || ssid_length >= SSID_CAPACITY ||
      password_length >= PASSWORD_CAPACITY) {
    at_respond_error("INVALID_WIFI_CREDENTIALS");
    return;
  }

  char ssid[SSID_CAPACITY];
  char password[PASSWORD_CAPACITY];
  memcpy(ssid, arguments, ssid_length);
  ssid[ssid_length] = '\0';
  memcpy(password, separator + 1, password_length + 1);

  esp_err_t result = tactile_wifi_save_credentials(ssid, password);
  if (result != ESP_OK) {
    at_respond_error("WIFI_CREDENTIAL_SAVE_FAILED");
    return;
  }

  result = tactile_wifi_connect(ssid, password);
  if (result == ESP_OK) {
    at_write_unsolicited("\r\n+WIFI:CONNECTING\r\n");
    at_respond_ok();
  } else {
    char message[64];
    snprintf(message, sizeof(message), "\r\n+WIFI:CONNECT_REQUEST_FAILED:%s\r\n",
             esp_err_to_name(result));
    at_write_unsolicited(message);
    at_respond_error("WIFI_CONNECT_FAILED");
  }
}

static void handle_reconnect_command(const char *arguments) {
  if (arguments[0] != '\0') {
    at_respond_error("INVALID_WIFI_RECONNECT_ARGUMENTS");
    return;
  }
  handle_join_command("");
}

static void write_http_body(const char *data, size_t length, void *context) {
  (void)context;
  // The UART AT protocol is text based; preserve all printable response text.
  char chunk[128];
  while (length > 0) {
    size_t count = length < sizeof(chunk) - 1 ? length : sizeof(chunk) - 1;
    memcpy(chunk, data, count);
    chunk[count] = '\0';
    at_write_unsolicited(chunk);
    data += count;
    length -= count;
  }
}

static void handle_http_get_command(const char *arguments) {
  if (arguments[0] == '\0' || strlen(arguments) >= URL_CAPACITY) {
    at_respond_error("INVALID_HTTP_URL");
    return;
  }

  char url[URL_CAPACITY];
  strcpy(url, arguments);
  int status_code = 0;
  at_write_unsolicited("\r\n+HTTPBODY:\r\n");
  const esp_err_t result =
      tactile_wifi_http_get(url, write_http_body, NULL, &status_code);
  if (result != ESP_OK) {
    at_respond_error("HTTP_GET_FAILED");
    return;
  }

  char response[48];
  snprintf(response, sizeof(response), "\r\n+HTTPSTATUS:%d\r\n", status_code);
  at_write_unsolicited(response);
  at_respond_ok();
}

esp_err_t tactile_wifi_init(void) {
  esp_err_t result = at_register_command("CWJAP", handle_join_command);
  if (result != ESP_OK)
    return result;
  result = at_register_command("HTTPGET", handle_http_get_command);
  if (result != ESP_OK)
    return result;
  result = at_register_command("CWRECONN", handle_reconnect_command);
  if (result != ESP_OK)
    return result;

  result = esp_netif_init();
  if (result != ESP_OK && result != ESP_ERR_INVALID_STATE)
    return result;

  result = esp_event_loop_create_default();
  if (result != ESP_OK && result != ESP_ERR_INVALID_STATE)
    return result;
  if (esp_netif_create_default_wifi_sta() == NULL)
    return ESP_FAIL;

  const wifi_init_config_t wifi_config = WIFI_INIT_CONFIG_DEFAULT();
  result = esp_wifi_init(&wifi_config);
  if (result != ESP_OK)
    return result;
  result = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                      wifi_event_handler, NULL);
  if (result != ESP_OK)
    return result;
  result = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                      wifi_event_handler, NULL);
  if (result != ESP_OK)
    return result;
  result = esp_wifi_set_mode(WIFI_MODE_STA);
  if (result != ESP_OK)
    return result;
  result = esp_wifi_start();
  if (result != ESP_OK)
    return result;

  initialized = true;
  ESP_LOGI(TAG, "Wi-Fi station ready");
  return ESP_OK;
}
