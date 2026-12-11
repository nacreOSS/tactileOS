#include "http.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "at.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "internal.h"
#include "wifi.h"

#define HTTP_URL_CAPACITY 120
#define HTTP_TASK_STACK_SIZE 12288

typedef struct {
  tactile_http_data_cb_t on_data;
  void *context;
} http_callback_context_t;

typedef struct {
  const char *url;
  tactile_http_data_cb_t on_data;
  void *context;
  int *status_code;
  esp_err_t result;
  SemaphoreHandle_t done;
} http_request_t;

static SemaphoreHandle_t request_mutex;

static bool starts_with_ignore_case(const char *value, const char *prefix) {
  while (*prefix != '\0') {
    if (toupper((unsigned char)*value) != toupper((unsigned char)*prefix))
      return false;
    ++value;
    ++prefix;
  }
  return true;
}

static esp_err_t http_event_handler(esp_http_client_event_t *event) {
  if (event->event_id == HTTP_EVENT_ON_DATA && event->data != NULL &&
      event->data_len > 0) {
    http_callback_context_t *context = event->user_data;
    if (context != NULL && context->on_data != NULL)
      context->on_data((const char *)event->data, (size_t)event->data_len,
                       context->context);
  }
  return ESP_OK;
}

static esp_err_t perform_http_get(const char *url,
                                  tactile_http_data_cb_t on_data,
                                  void *context, int *status_code) {
  if (url == NULL || url[0] == '\0')
    return ESP_ERR_INVALID_ARG;
  const bool secure = starts_with_ignore_case(url, "https://");
  if (!secure && !starts_with_ignore_case(url, "http://"))
    return ESP_ERR_INVALID_ARG;
  if (!tactile_wifi_is_connected())
    return ESP_ERR_WIFI_NOT_CONNECT;
  if (secure) {
    const esp_err_t time_result = tactile_network_ensure_time();
    if (time_result != ESP_OK)
      return time_result;
  }

  http_callback_context_t callback_context = {
      .on_data = on_data,
      .context = context,
  };
  const esp_http_client_config_t config = {
      .url = url,
      .event_handler = http_event_handler,
      .user_data = &callback_context,
      .timeout_ms = 15000,
      .crt_bundle_attach = secure ? esp_crt_bundle_attach : NULL,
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

static void http_request_task(void *argument) {
  http_request_t *request = argument;
  request->result = perform_http_get(request->url, request->on_data,
                                     request->context, request->status_code);
  xSemaphoreGive(request->done);
  vTaskDelete(NULL);
}

esp_err_t tactile_http_get(const char *url, tactile_http_data_cb_t on_data,
                           void *context, int *status_code) {
  if (url == NULL || url[0] == '\0')
    return ESP_ERR_INVALID_ARG;
  if (request_mutex == NULL)
    return ESP_ERR_INVALID_STATE;

  if (xSemaphoreTake(request_mutex, portMAX_DELAY) != pdTRUE)
    return ESP_FAIL;

  http_request_t request = {
      .url = url,
      .on_data = on_data,
      .context = context,
      .status_code = status_code,
      .result = ESP_FAIL,
      .done = xSemaphoreCreateBinary(),
  };
  if (request.done == NULL) {
    xSemaphoreGive(request_mutex);
    return ESP_ERR_NO_MEM;
  }

  if (xTaskCreate(http_request_task, "http_request", HTTP_TASK_STACK_SIZE,
                  &request, 5, NULL) != pdPASS) {
    vSemaphoreDelete(request.done);
    xSemaphoreGive(request_mutex);
    return ESP_ERR_NO_MEM;
  }

  xSemaphoreTake(request.done, portMAX_DELAY);
  vSemaphoreDelete(request.done);
  xSemaphoreGive(request_mutex);
  return request.result;
}

static void write_http_body(const char *data, size_t length, void *context) {
  (void)context;
  char chunk[128];
  size_t output_length = 0;
  for (size_t i = 0; i < length; ++i) {
    const unsigned char ch = (unsigned char)data[i];
    chunk[output_length++] =
        (ch >= 0x20 && ch <= 0x7e) || ch == '\r' || ch == '\n' || ch == '\t'
            ? (char)ch
            : '?';
    if (output_length == sizeof(chunk) - 1) {
      chunk[output_length] = '\0';
      at_write_unsolicited(chunk);
      output_length = 0;
    }
  }
  if (output_length != 0) {
    chunk[output_length] = '\0';
    at_write_unsolicited(chunk);
  }
}

static void handle_http_get_command(const char *arguments) {
  if (arguments[0] == '\0' || strlen(arguments) >= HTTP_URL_CAPACITY) {
    at_respond_error("INVALID_HTTP_URL");
    return;
  }

  char url[HTTP_URL_CAPACITY];
  strcpy(url, arguments);
  int status_code = 0;
  at_write_unsolicited("\r\n+HTTPBODY:\r\n");
  const esp_err_t result =
      tactile_http_get(url, write_http_body, NULL, &status_code);
  if (result != ESP_OK) {
    at_respond_error(result == ESP_ERR_INVALID_ARG ? "INVALID_HTTP_URL"
                                                   : "HTTP_GET_FAILED");
    return;
  }

  char response[48];
  snprintf(response, sizeof(response), "\r\n+HTTPSTATUS:%d\r\n", status_code);
  at_write_unsolicited(response);
  at_respond_ok();
}

esp_err_t tactile_http_init(void) {
  if (request_mutex == NULL) {
    request_mutex = xSemaphoreCreateMutex();
    if (request_mutex == NULL)
      return ESP_ERR_NO_MEM;
  }
  return at_register_command("HTTPCGET", handle_http_get_command);
}
