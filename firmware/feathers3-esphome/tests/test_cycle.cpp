#include "../components/baldsense_cycle/cycle_policy.h"
#include "../components/baldsense_cycle/csv.h"
#include <cassert>
#include <iostream>
#include <limits>

// Model ESPHome's raw and post-filter entry points for a 2:1 voltage divider.
struct DividerSensor {
  float state{NAN};
  void publish_state(float pin_volts) { internal_send_state_to_frontend(pin_volts * 2); }
  void internal_send_state_to_frontend(float volts) { state = volts; }
};

void test_snapshot_replay() {
  DividerSensor battery, usb, missing;
  battery.publish_state(2.05f);
  usb.publish_state(2.42f);
  struct Reading { DividerSensor *sensor; float value; };
  const Reading snapshot[] = {{&battery, battery.state}, {&usb, usb.state}, {&missing, NAN}};
  for (int attempt = 0; attempt < 2; ++attempt) {  // First connection and reconnect.
    usb.publish_state(0);  // A live poll must not replace the frozen value.
    missing.publish_state(1);
    baldsense::republish_snapshot(snapshot);
    assert(battery.state == 4.10f);
    assert(usb.state == 4.84f);
    assert(std::isnan(missing.state));
  }
}

int main() {
  using namespace baldsense;
  test_snapshot_replay();
  assert(is_home_assistant("Home Assistant 2026.11.3"));
  assert(is_home_assistant("Home Assistant"));
  assert(!is_home_assistant("ESPHome Logs 2026.6.5"));
  assert(!is_home_assistant("aioesphomeapi"));
  assert(!is_home_assistant("Home AssistantX"));
  ReportWindow w;
  w.start(100);
  assert(w.step(500, false, true, 60000, 3000) == ReportDecision::WAIT);
  assert(w.step(1000, true, true, 60000, 3000) == ReportDecision::PUBLISH);
  assert(w.step(3999, true, true, 60000, 3000) == ReportDecision::WAIT);
  assert(w.step(4000, true, true, 60000, 3000) == ReportDecision::DELIVERED);
  w.start(0);
  assert(w.step(1000, true, true, 60000, 3000) == ReportDecision::PUBLISH);
  assert(w.step(2000, true, false, 60000, 3000) == ReportDecision::WAIT);
  assert(w.step(59000, true, true, 60000, 3000) == ReportDecision::PUBLISH);
  assert(w.step(60000, true, true, 60000, 3000) == ReportDecision::FALLBACK);
  w.start(0);
  assert(w.step(60000, false, false, 60000, 3000) == ReportDecision::FALLBACK);
  w.start(0xfffffff0U);
  assert(w.step(20, true, false, 60, 3) == ReportDecision::WAIT);
  assert(w.step(44, true, false, 60, 3) == ReportDecision::FALLBACK);
  assert(csv_number(std::numeric_limits<float>::quiet_NaN()).empty());
  assert(csv_number(std::numeric_limits<float>::infinity()).empty());
  assert(csv_number(0.0f) == "0");
  assert(csv_number(-12.5f) == "-12.5");
  assert(csv_string("node,\"one\"") == "\"node,\"\"one\"\"\"");
  FILE *file = std::tmpfile();
  assert(file);
  assert(append_csv(file, "a,b\n", "1,2\n"));
  assert(append_csv(file, "a,b\n", "3,4\n"));
  assert(!append_csv(file, "a,c\n", "5,6\n"));
  std::rewind(file);
  char contents[32]{};
  assert(std::fread(contents, 1, sizeof(contents), file) == 12);
  assert(std::string(contents) == "a,b\n1,2\n3,4\n");
  assert(std::fseek(file, 0, SEEK_END) == 0);
  assert(std::fputs("partial", file) >= 0);
  assert(!append_csv(file, "a,b\n", "5,6\n"));
  std::fclose(file);
  std::cout << "Cycle timeout, reconnect, rollover and CSV tests passed\n";
}
