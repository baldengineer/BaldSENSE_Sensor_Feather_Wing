#pragma once
#include "cycle_policy.h"
#include "esphome/core/component.h"
#include "esphome/core/gpio.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/deep_sleep/deep_sleep_component.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/time/real_time_clock.h"
#include <string>
#include <vector>

namespace esphome::baldsense_cycle {
class BaldSenseCycle : public Component {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  void on_powerdown() override;
  float get_setup_priority() const override { return 1100.0f; }
  void set_sleep_id(deep_sleep::DeepSleepComponent *v) { sleep_ = v; }
  void set_clock_id(time::RealTimeClock *v) { clock_ = v; }
  void set_wing_power_pin(InternalGPIOPin *v) { wing_ = v; }
  void set_battery_enable_pin(InternalGPIOPin *v) { battery_enable_ = v; }
  void set_card_detect_id(binary_sensor::BinarySensor *v) { card_detect_ = v; }
  void set_usb_voltage_id(sensor::Sensor *v) { usb_voltage_ = v; }
  void set_battery_adc_id(PollingComponent *v) { battery_adc_ = v; }
  void set_usb_adc_id(PollingComponent *v) { usb_adc_ = v; }
  void add_poller(PollingComponent *v) { pollers_.push_back(v); }
  void add_reading(sensor::Sensor *v, const std::string &column) { readings_.push_back({v, column}); }
  void set_awake_timeout(uint32_t v) { awake_timeout_ = v; }
  void set_sample_timeout(uint32_t v) { sample_timeout_ = v; }
  void set_report_grace(uint32_t v) { report_grace_ = v; }
  void set_usb_interval(uint32_t v) { usb_interval_ = v; }
  void set_stay_awake_on_usb(bool v) { stay_awake_on_usb_ = v; }
  void set_ota_active(bool v) { ota_active_ = v; }

 protected:
  struct Reading {
    sensor::Sensor *sensor;
    std::string column;
    float value{NAN};
    bool fresh{false};
  };
  void start_cycle_();
  void poll_sensors_();
  bool ha_ready_() const;
  bool usb_present_() const;
  void freeze_sample_();
  void finish_cycle_(bool reported);
  bool append_sd_();
  bool write_sd_();
  deep_sleep::DeepSleepComponent *sleep_{};
  time::RealTimeClock *clock_{};
  InternalGPIOPin *wing_{}, *battery_enable_{};
  binary_sensor::BinarySensor *card_detect_{};
  sensor::Sensor *usb_voltage_{};
  PollingComponent *battery_adc_{}, *usb_adc_{};
  std::vector<PollingComponent *> pollers_;
  std::vector<Reading> readings_;
  baldsense::ReportWindow report_;
  uint32_t awake_timeout_{60000}, sample_timeout_{10000}, report_grace_{3000}, usb_interval_{60000};
  uint32_t started_{0}, last_poll_{0}, last_usb_check_{0};
  uint32_t sample_uptime_{0}, sample_epoch_{0};
  bool stay_awake_on_usb_{false}, ota_active_{false};
  bool started_once_{false}, sampling_{false}, frozen_{false}, idle_{false}, sleeping_{false};
  bool usb_present_latched_{false};
};
}  // namespace esphome::baldsense_cycle
