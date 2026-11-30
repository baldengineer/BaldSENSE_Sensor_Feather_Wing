#pragma once

#include "esphome/components/i2c/i2c.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/time/real_time_clock.h"

namespace esphome::baldsense_ds3231 {

class DS3231 : public time::RealTimeClock, public i2c::I2CDevice {
 public:
  void setup() override;
  void update() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
  void set_temperature_sensor(sensor::Sensor *sensor) { temperature_ = sensor; }
  void write_time();

 protected:
  bool read_time_();
  sensor::Sensor *temperature_{nullptr};
};

}  // namespace esphome::baldsense_ds3231
