#include "ds3231.h"
#include "rtc_codec.h"
#include "esphome/core/log.h"

namespace esphome::baldsense_ds3231 {
static const char *const TAG = "baldsense.ds3231";

void DS3231::setup() { this->update(); }

void DS3231::dump_config() {
  ESP_LOGCONFIG(TAG, "BaldSense DS3231/DS3231M (UTC storage)");
  LOG_I2C_DEVICE(this);
  LOG_SENSOR("  ", "Temperature", this->temperature_);
  RealTimeClock::dump_config();
}

bool DS3231::read_time_() {
  uint8_t status, raw[7];
  if (!this->read_byte(0x0f, &status) || !this->read_bytes(0x00, raw, sizeof(raw))) {
    ESP_LOGW(TAG, "RTC read failed; will retry");
    return false;
  }
  if (status & 0x80) {
    ESP_LOGW(TAG, "RTC oscillator stopped; waiting for network time");
    return false;
  }
  baldsense::Calendar calendar{};
  if (!baldsense::decode_calendar(raw, calendar)) {
    ESP_LOGW(TAG, "Invalid RTC calendar; waiting for network time");
    return false;
  }
  // Bootstrap the system only. Never overwrite a running network-synced clock.
  if (this->utcnow().is_valid()) return true;
  ESPTime rtc{};
  rtc.year = calendar.year;
  rtc.month = calendar.month;
  rtc.day_of_month = calendar.day;
  rtc.day_of_week = calendar.weekday;
  rtc.hour = calendar.hour;
  rtc.minute = calendar.minute;
  rtc.second = calendar.second;
  rtc.recalc_timestamp_utc(false);
  if (!rtc.is_valid(true, false)) return false;
  this->synchronize_epoch_(rtc.timestamp);
  return true;
}

void DS3231::update() {
  bool ok = this->read_time_();
  if (this->temperature_ != nullptr) {
    uint8_t raw[2];
    if (this->read_bytes(0x11, raw, sizeof(raw))) {
      this->temperature_->publish_state(baldsense::rtc_temperature(raw[0], raw[1]));
    } else {
      this->temperature_->publish_state(NAN);
      ok = false;
    }
  }
  if (ok) this->status_clear_warning();
  else this->status_set_warning();
}

void DS3231::write_time() {
  const auto now = this->utcnow();
  if (!now.is_valid() || now.year < 2000 || now.year > 2199) return;
  const baldsense::Calendar calendar{now.year, now.month, now.day_of_month,
                                   now.day_of_week, now.hour, now.minute, now.second};
  uint8_t raw[7], control, status;
  baldsense::encode_calendar(calendar, raw);
  // Only the seven calendar registers; preserve alarms and output configuration.
  if (!this->read_byte(0x0e, &control) || !this->read_byte(0x0f, &status) ||
      !this->write_bytes(0x00, raw, sizeof(raw)) ||
      !this->write_byte(0x0e, control & ~0x80) ||  // Enable oscillator on backup power.
      !this->write_byte(0x0f, status & ~0x80)) {  // Clear OSF only after a good write.
    ESP_LOGW(TAG, "RTC synchronization failed");
    this->status_set_warning();
    return;
  }
  this->status_clear_warning();
  ESP_LOGI(TAG, "Stored network time in RTC (UTC)");
}
}  // namespace esphome::baldsense_ds3231
