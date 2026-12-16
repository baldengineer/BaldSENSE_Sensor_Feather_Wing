#pragma once
#include <cstdint>
#include <cstring>

namespace baldsense {
inline bool is_home_assistant(const char *name) {
  return std::strcmp(name, "Home Assistant") == 0 || std::strncmp(name, "Home Assistant ", 15) == 0;
}

// Unsigned subtraction deliberately handles millis() rollover.
inline bool elapsed(uint32_t now, uint32_t since, uint32_t duration) { return now - since >= duration; }

template<typename Readings> void republish_snapshot(const Readings &readings) {
  // add_on_state_callback captured filtered values. publish_state() would run
  // the filters again, doubling both divider voltages on every HA report.
  for (const auto &r : readings) r.sensor->internal_send_state_to_frontend(r.value);
}

enum class ReportDecision { WAIT, PUBLISH, DELIVERED, FALLBACK };
class ReportWindow {
 public:
  void start(uint32_t now) { started_ = now; draining_ = false; }
  ReportDecision step(uint32_t now, bool ready, bool ha, uint32_t timeout, uint32_t grace) {
    if (!ha) draining_ = false;
    if (ready && ha && draining_ && elapsed(now, published_, grace)) return ReportDecision::DELIVERED;
    if (elapsed(now, started_, timeout)) return ReportDecision::FALLBACK;
    if (ready && ha && !draining_) {
      draining_ = true;
      published_ = now;
      return ReportDecision::PUBLISH;
    }
    return ReportDecision::WAIT;
  }
 private:
  uint32_t started_{0}, published_{0};
  bool draining_{false};
};
}  // namespace baldsense
