#pragma once
#include <cstdint>
#include <cmath>

namespace esphome {
namespace setup_priority { constexpr float DATA = 600; }
struct ESPTime {
  uint16_t year{0};
  uint8_t month{0}, day_of_month{0}, day_of_week{0}, hour{0}, minute{0}, second{0};
  uint16_t day_of_year{0};
  int64_t timestamp{0};
  bool is_valid(bool check_weekday = true, bool check_yearday = true) const {
    return year >= 2019 && month >= 1 && month <= 12 && day_of_month >= 1 &&
           day_of_month <= 31 && hour < 24 && minute < 60 && second < 60 &&
           (!check_weekday || (day_of_week >= 1 && day_of_week <= 7)) &&
           (!check_yearday || (day_of_year >= 1 && day_of_year <= 366));
  }
  void recalc_timestamp_utc(bool) { timestamp = 123456789; }
};
namespace time {
class RealTimeClock {
 public:
  virtual ~RealTimeClock() = default;
  virtual void setup() {}
  virtual void update() {}
  virtual void dump_config() {}
  virtual float get_setup_priority() const { return 0; }
  ESPTime utcnow() const { return system_time; }
  void synchronize_epoch_(int64_t value) { ++sync_count; synced_epoch = value; }
  void status_set_warning() { warning = true; }
  void status_clear_warning() { warning = false; }
  ESPTime system_time{};
  unsigned sync_count{0};
  int64_t synced_epoch{0};
  bool warning{false};
};
}
}
