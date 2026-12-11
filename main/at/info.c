#include "internal.h"

#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>

#include "at.h"
#include "esp_app_desc.h"
#include "esp_chip_info.h"
#include "esp_efuse.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_mac.h"
#include "esp_ota_ops.h"
#include "esp_private/esp_clk.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#if CONFIG_SPIRAM
#include "esp_psram.h"
#endif

static void write_info(const char *format, ...) {
  char line[192];
  va_list args;
  va_start(args, format);
  const int length = vsnprintf(line, sizeof(line), format, args);
  va_end(args);
  if (length > 0)
    at_write_text(line);
}

static void write_mac(const char *label, const uint8_t mac[6]) {
  write_info("%s: %02x:%02x:%02x:%02x:%02x:%02x\r\n", label, mac[0], mac[1],
             mac[2], mac[3], mac[4], mac[5]);
}

static void write_size(const char *label, uint64_t bytes) {
  static const char *const units[] = {"B", "KiB", "MiB", "GiB"};
  uint64_t divisor = 1;
  size_t unit_index = 0;
  while (unit_index + 1 < sizeof(units) / sizeof(units[0]) &&
         bytes / divisor >= 1024) {
    divisor *= 1024;
    ++unit_index;
  }
  const uint64_t whole = bytes / divisor;
  const uint64_t tenth = (bytes % divisor) * 10 / divisor;
  if (tenth == 0)
    write_info("%s: %" PRIu64 " %s\r\n", label, whole, units[unit_index]);
  else
    write_info("%s: %" PRIu64 ".%" PRIu64 " %s\r\n", label, whole, tenth,
               units[unit_index]);
}

static const char *reset_reason_name(esp_reset_reason_t reason) {
  switch (reason) {
  case ESP_RST_POWERON:
    return "power-on";
  case ESP_RST_EXT:
    return "external";
  case ESP_RST_SW:
    return "software";
  case ESP_RST_PANIC:
    return "panic";
  case ESP_RST_INT_WDT:
    return "interrupt-watchdog";
  case ESP_RST_TASK_WDT:
    return "task-watchdog";
  case ESP_RST_WDT:
    return "watchdog";
  case ESP_RST_DEEPSLEEP:
    return "deep-sleep";
  case ESP_RST_BROWNOUT:
    return "brownout";
  case ESP_RST_SDIO:
    return "sdio";
  default:
    return "other";
  }
}

void at_print_module_info(void) {
  esp_chip_info_t chip;
  esp_chip_info(&chip);

  write_info("\r\ntactileOS 0.1.2 | %s | ESP-IDF %s\r\n",
             esp_app_get_description()->version, esp_get_idf_version());
  write_info("Chip: ESP32, %u core(s), silicon revision %u.%u, package %" PRIu32
             "\r\n",
             (unsigned)chip.cores, (unsigned)(chip.revision / 100),
             (unsigned)(chip.revision % 100), esp_efuse_get_pkg_ver());
  write_info("Features: WiFi %s, Bluetooth %s, BLE %s, embedded flash %s\r\n",
             (chip.features & CHIP_FEATURE_WIFI_BGN) ? "yes" : "no",
             (chip.features & CHIP_FEATURE_BT) ? "yes" : "no",
             (chip.features & CHIP_FEATURE_BLE) ? "yes" : "no",
             (chip.features & CHIP_FEATURE_EMB_FLASH) ? "yes" : "no");

  uint8_t mac[6];
  if (esp_efuse_mac_get_default(mac) == ESP_OK)
    write_mac("Base MAC", mac);
  if (esp_base_mac_addr_get(mac) == ESP_OK)
    write_mac("Configured base MAC", mac);
  if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK)
    write_mac("WiFi station MAC", mac);

  uint32_t flash_size = 0;
  if (esp_flash_get_size(NULL, &flash_size) == ESP_OK)
    write_size("Flash", flash_size);
  else
    at_write_text("Flash: unavailable\r\n");

#if CONFIG_SPIRAM
  write_size("PSRAM", esp_psram_get_size());
#else
  at_write_text("PSRAM: not configured\r\n");
#endif

  const esp_app_desc_t *app = esp_app_get_description();
  const esp_partition_t *running = esp_ota_get_running_partition();
  write_info("Firmware: %s (%s)\r\n", app->project_name, app->version);
  write_info("Running partition: %s\r\n",
             running ? running->label : "unavailable");

  const esp_reset_reason_t reset_reason = esp_reset_reason();
  const uint32_t wakeup_causes = esp_sleep_get_wakeup_causes();
  const int64_t uptime_seconds = esp_timer_get_time() / INT64_C(1000000);
  write_info("Reset: %s (%d), wakeup causes 0x%08" PRIx32 ", uptime %02" PRId64
             ":%02" PRId64 " (MM:SS)\r\n",
             reset_reason_name(reset_reason), (int)reset_reason, wakeup_causes,
             uptime_seconds / 60, uptime_seconds % 60);

  write_info("CPU: %" PRIu32 " MHz\r\n",
             (uint32_t)(esp_clk_cpu_freq() / 1000000));
  write_size("Free heap", esp_get_free_heap_size());
  write_size("Minimum free heap", esp_get_minimum_free_heap_size());
  write_size("8-bit heap", heap_caps_get_free_size(MALLOC_CAP_8BIT));
  write_info("Tasks: %u, current task stack high-water mark %u bytes\r\n",
             (unsigned)uxTaskGetNumberOfTasks(),
             (unsigned)uxTaskGetStackHighWaterMark(NULL));
  at_respond_ok();
}
