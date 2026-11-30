// Compile the real driver against small fake ESPHome/I2C interfaces. This tests
// register transactions and clock-sync decisions, not ESPHome or real hardware.
#include "../components/baldsense_ds3231/ds3231.cpp"
#include <cassert>
#include <iostream>

int main() {
  esphome::baldsense_ds3231::DS3231 rtc;
  esphome::sensor::Sensor temperature;
  rtc.set_temperature_sensor(&temperature);
  const baldsense::Calendar calendar{2026, 11, 29, 1, 18, 42, 3};
  baldsense::encode_calendar(calendar, rtc.registers);
  rtc.registers[0x11] = 0xff;
  rtc.registers[0x12] = 0xc0;
  rtc.registers[0x0f] = 0x80;
  rtc.setup();
  assert(rtc.sync_count == 0 && rtc.warning);  // OSF blocks stale clock sync.
  assert(temperature.state == -0.25f);  // Temperature is independent of OSF.
  rtc.registers[0x0f] = 0;
  rtc.update();
  assert(rtc.sync_count == 1 && !rtc.warning);
  assert(rtc.synced_epoch == 123456789);  // Fake epoch from the test interface.

  rtc.system_time = {2026, 11, 29, 1, 18, 42, 3, 333, 123456789};
  rtc.update();
  assert(rtc.sync_count == 1);  // RTC never overwrites an already-valid clock.

  rtc.registers[0x0e] = 0xff;
  rtc.registers[0x0f] = 0x8b;
  rtc.registers[0x07] = 0xaa;  // Alarm 1 register sentinel.
  rtc.registers[0x0d] = 0xbb;  // Alarm 2 register sentinel.
  rtc.write_time();
  assert(!rtc.warning && rtc.registers[0x0e] == 0x7f && rtc.registers[0x0f] == 0x0b);
  assert(rtc.registers[0x07] == 0xaa && rtc.registers[0x0d] == 0xbb);
  assert(rtc.writes.size() == 9);
  for (uint8_t reg : rtc.writes) assert(reg <= 6 || reg == 0x0e || reg == 0x0f);
  baldsense::Calendar decoded{};
  assert(baldsense::decode_calendar(rtc.registers, decoded));
  assert(decoded.hour == 18 && decoded.minute == 42 && decoded.second == 3);

  rtc.writes.clear();
  rtc.registers[0x0f] = 0x80;
  rtc.fail_write_register = 0;
  rtc.write_time();
  assert(rtc.warning && rtc.writes.empty() && rtc.registers[0x0f] == 0x80);
  rtc.fail_write_register = -1;
  rtc.fail_reads = true;
  rtc.update();
  assert(rtc.warning && std::isnan(temperature.state));
  rtc.fail_reads = false;
  rtc.write_time();
  rtc.update();
  assert(!rtc.warning && temperature.state == -0.25f);  // Recovery without reboot.
  rtc.system_time = {};
  rtc.writes.clear();
  rtc.write_time();
  assert(rtc.writes.empty());  // Never write invalid system time.
  rtc.registers[0x05] = 0x13;
  rtc.update();
  assert(rtc.warning && rtc.sync_count == 1);  // Invalid calendar rejected.
  std::cout << "RTC I2C, oscillator-stop, recovery and sync tests passed\n";
}
