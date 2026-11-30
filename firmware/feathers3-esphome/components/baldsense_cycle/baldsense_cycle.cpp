#include "baldsense_cycle.h"
#include "csv.h"
#include "esphome/core/application.h"
#include "esphome/core/log.h"
#include "esphome/components/api/api_server.h"
#include "esphome/components/api/api_connection.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "driver/sdspi_host.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <unistd.h>

namespace esphome::baldsense_cycle {
static const char *const TAG = "baldsense.cycle";
// Header I2C, SD CS/SCK/MOSI/MISO, and card detect. No external pullups are driven
// from the MCU while the wing supply is off. This component owns the SD SPI host.
static constexpr gpio_num_t BUS_PINS[] = {GPIO_NUM_8, GPIO_NUM_9, GPIO_NUM_5,
                                        GPIO_NUM_36, GPIO_NUM_35, GPIO_NUM_37, GPIO_NUM_6};

void BaldSenseCycle::setup() {
  gpio_deep_sleep_hold_dis();
  for (auto pin : BUS_PINS) gpio_hold_dis(pin);
  wing_->setup();
  battery_enable_->setup();
  battery_enable_->digital_write(false);
  wing_->digital_write(true);
  gpio_hold_dis(static_cast<gpio_num_t>(battery_enable_->get_pin()));
  gpio_hold_dis(static_cast<gpio_num_t>(wing_->get_pin()));
  // Repeat after releasing holds retained across deep sleep.
  battery_enable_->digital_write(false);
  wing_->digital_write(true);
  delay(10);  // Must finish BEFORE I2C setup (priority 1000).
  for (size_t i = 0; i < readings_.size(); ++i) {
    readings_[i].sensor->add_on_state_callback([this, i](float value) {
      if (sampling_) {
        readings_[i].value = value;
        readings_[i].fresh = true;
      }
    });
  }
}

void BaldSenseCycle::dump_config() {
  ESP_LOGCONFIG(TAG, "Battery reporting: HA timeout %ums, sample timeout %ums, USB awake %s",
                awake_timeout_, sample_timeout_, YESNO(stay_awake_on_usb_));
  ESP_LOGCONFIG(TAG, "SD fallback: /fallback.csv; CS=5 CLK=36 MOSI=35 MISO=37 (SPI2)");
}

void BaldSenseCycle::start_cycle_() {
  started_once_ = true;
  idle_ = frozen_ = false;
  sampling_ = true;
  started_ = millis();
  report_.start(started_);
  for (auto &r : readings_) { r.fresh = false; r.value = NAN; }
  battery_enable_->digital_write(true);
  delay(10);
  if (!battery_adc_->is_failed()) battery_adc_->update();
  battery_enable_->digital_write(false);
  poll_sensors_();
  ESP_LOGI(TAG, "Sampling; waiting up to %ums for Home Assistant", awake_timeout_);
}

void BaldSenseCycle::poll_sensors_() {
  for (auto *p : pollers_) if (!p->is_failed()) p->update();
  last_poll_ = millis();
}

bool BaldSenseCycle::usb_present_() const {
  return usb_present_latched_;
}

bool BaldSenseCycle::ha_ready_() const {
  auto *server = api::global_api_server;
  if (server == nullptr || !server->is_connected_with_state_subscription()) return false;
  for (const auto &client : server->active_clients()) {
    if (!client->is_marked_for_removal() && client->is_connection_setup() &&
        baldsense::is_home_assistant(client->get_name())) return true;
  }
  return false;
}

void BaldSenseCycle::freeze_sample_() {
  sampling_ = false;
  frozen_ = true;
  sample_uptime_ = millis();
  const auto now = clock_->utcnow();
  sample_epoch_ = now.is_valid() ? now.timestamp : 0;
  for (const auto &r : readings_) {
    if (!r.fresh || !std::isfinite(r.value)) ESP_LOGW(TAG, "Sample unavailable: %s", r.column.c_str());
  }
}

void BaldSenseCycle::loop() {
  if (sleeping_ || ota_active_) return;
  uint32_t now = millis();
  if (!started_once_ || baldsense::elapsed(now, last_usb_check_, 1000)) {
    if (!usb_adc_->is_failed()) usb_adc_->update();
    last_usb_check_ = now;
    if (usb_voltage_->has_state() && std::isfinite(usb_voltage_->state)) {
      if (usb_voltage_->state >= 4.0f) usb_present_latched_ = true;
      else if (usb_voltage_->state <= 3.5f) usb_present_latched_ = false;
    }
  }
  if (!started_once_) start_cycle_();
  if (idle_) {
    // Removing USB starts a fresh report before sleeping; no stale SD row.
    if (!usb_present_() || baldsense::elapsed(now, started_, usb_interval_)) start_cycle_();
    else return;
  }
  now = millis();  // start_cycle_ includes ADC settling; never subtract an older timestamp.
  if (sampling_) {
    const bool complete = std::all_of(readings_.begin(), readings_.end(), [](const Reading &r) { return r.fresh; });
    if (complete || baldsense::elapsed(now, started_, sample_timeout_)) freeze_sample_();
    else if (baldsense::elapsed(now, last_poll_, 1000)) poll_sensors_();
  }
  switch (report_.step(now, frozen_, ha_ready_(), awake_timeout_, report_grace_)) {
    case baldsense::ReportDecision::PUBLISH:
      // Re-publish the frozen snapshot, including NaN for failed channels, after
      // HA connects. Normal API batching sends it; keep the connection up for grace.
      for (auto &r : readings_) r.sensor->publish_state(r.value);
      ESP_LOGI(TAG, "Published sample; allowing %ums for API delivery", report_grace_);
      break;
    case baldsense::ReportDecision::DELIVERED: finish_cycle_(true); break;
    case baldsense::ReportDecision::FALLBACK:
      if (!frozen_) freeze_sample_();
      finish_cycle_(false);
      break;
    default: break;
  }
}

void BaldSenseCycle::finish_cycle_(bool reported) {
  if (reported) ESP_LOGI(TAG, "Home Assistant remained connected through report window");
  else {
    ESP_LOGW(TAG, "Home Assistant report timed out; attempting SD fallback");
    if (!append_sd_()) {
      status_set_warning();
      ESP_LOGE(TAG, "Sample NOT saved: SD unavailable or write failed");
    } else status_clear_warning();
  }
  // Recheck USB after potentially slow card I/O.
  if (!usb_adc_->is_failed()) usb_adc_->update();
  if (usb_voltage_->has_state() && std::isfinite(usb_voltage_->state)) {
    if (usb_voltage_->state >= 4.0f) usb_present_latched_ = true;
    else if (usb_voltage_->state <= 3.5f) usb_present_latched_ = false;
  }
  if (stay_awake_on_usb_ && usb_present_()) { idle_ = true; return; }
  sleeping_ = true;
  // ESPHome drains API/tears down components before on_powerdown cuts wing power.
  sleep_->begin_sleep(true);
}

bool BaldSenseCycle::append_sd_() {
  if (!card_detect_->has_state() || !card_detect_->state) {
    ESP_LOGW(TAG, "No SD card inserted");
    return false;
  }
  // Card initialization may involve several bounded commands. Run it on a worker
  // while feeding the main task's watchdog. Do not return/power down or process
  // an OTA reboot until the worker has closed/unmounted and released the bus.
  struct Work {
    BaldSenseCycle *owner;
    std::atomic<bool> done{false};
    bool ok{false};
  } work{this};
  const auto worker = [](void *arg) {
    auto *w = static_cast<Work *>(arg);
    w->ok = w->owner->write_sd_();
    w->done.store(true, std::memory_order_release);
    vTaskDelete(nullptr);
  };
  if (xTaskCreate(worker, "baldsense_sd", 6144, &work, 1, nullptr) != pdPASS) {
    ESP_LOGE(TAG, "Unable to allocate SD worker");
    return false;
  }
  while (!work.done.load(std::memory_order_acquire)) {
    App.feed_wdt();
    delay(10);
  }
  return work.ok;
}

bool BaldSenseCycle::write_sd_() {
  spi_bus_config_t bus{};
  bus.mosi_io_num = 35;
  bus.miso_io_num = 37;
  bus.sclk_io_num = 36;
  bus.quadwp_io_num = bus.quadhd_io_num = -1;
  bus.max_transfer_sz = 4096;
  esp_err_t err = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "SD SPI init: %s", esp_err_to_name(err));
    return false;
  }
  sdmmc_host_t host = SDSPI_HOST_DEFAULT();
  host.slot = SPI2_HOST;
  host.max_freq_khz = 4000;
  host.command_timeout_ms = 1000;
  sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
  slot.host_id = SPI2_HOST;
  slot.gpio_cs = GPIO_NUM_5;
  esp_vfs_fat_mount_config_t mount{};
  mount.format_if_mount_failed = false;  // Never format or erase an inserted card.
  mount.max_files = 1;
  sdmmc_card_t *card = nullptr;
  err = esp_vfs_fat_sdspi_mount("/sdcard", &host, &slot, &mount, &card);
  bool ok = false;
  if (err == ESP_OK) {
    FILE *file = std::fopen("/sdcard/fallback.csv", "a+");
    if (file != nullptr) {
      std::string header = "schema,node,utc_epoch,time_valid,uptime_ms,reason";
      std::string row = "1," + baldsense::csv_string(App.get_name()) + ",";
      row += sample_epoch_ ? std::to_string(sample_epoch_) : "";
      row += std::string(",") + (sample_epoch_ ? "1" : "0") + "," + std::to_string(sample_uptime_) + ",ha_timeout";
      for (const auto &r : readings_) { header += "," + r.column; row += "," + baldsense::csv_number(r.value); }
      header += "\n";
      row += "\n";
      ok = baldsense::append_csv(file, header, row);
      // Always try all cleanup steps, even on a partial write/full card.
      if (std::fflush(file) != 0) ok = false;
      if (fsync(fileno(file)) != 0) ok = false;
      if (std::fclose(file) != 0) ok = false;
    }
    if (esp_vfs_fat_sdcard_unmount("/sdcard", card) != ESP_OK) ok = false;
  } else ESP_LOGE(TAG, "SD mount: %s (card was not formatted)", esp_err_to_name(err));
  if (spi_bus_free(SPI2_HOST) != ESP_OK) ok = false;
  if (ok) ESP_LOGI(TAG, "Appended and synced /fallback.csv");
  return ok;
}

void BaldSenseCycle::on_powerdown() {
  // SD is already closed/unmounted. Float bus pins before removing sensor power
  // to avoid back-powering the wing through I2C/SPI or the card-detect pullup.
  for (auto pin : BUS_PINS) {
    gpio_reset_pin(pin);
    gpio_set_direction(pin, GPIO_MODE_INPUT);
    gpio_set_pull_mode(pin, GPIO_FLOATING);
    gpio_hold_en(pin);
  }
  battery_enable_->digital_write(false);
  wing_->digital_write(false);
  gpio_hold_en(static_cast<gpio_num_t>(battery_enable_->get_pin()));
  gpio_hold_en(static_cast<gpio_num_t>(wing_->get_pin()));
  gpio_deep_sleep_hold_en();
}
}  // namespace esphome::baldsense_cycle
