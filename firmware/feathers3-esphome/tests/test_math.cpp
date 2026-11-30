#include "../color_math.h"
#include "../components/baldsense_ds3231/rtc_codec.h"
#include <cassert>
#include <cmath>
#include <iostream>

int main() {
  using namespace baldsense;
  Calendar time{};
  uint8_t raw[] = {0x59, 0x58, 0x23, 0x04, 0x29, 0x02, 0x24};
  assert(decode_calendar(raw, time));
  assert(time.year == 2024 && time.day == 29 && time.hour == 23);
  raw[6] = 0x23;
  assert(!decode_calendar(raw, time));  // Non-leap February 29.
  raw[6] = 0x00;
  raw[5] = 0x82;
  assert(!decode_calendar(raw, time));  // 2100 is not a leap year.
  raw[4] = 0x28;
  assert(decode_calendar(raw, time) && time.year == 2100);
  raw[2] = 0x52;
  assert(decode_calendar(raw, time) && time.hour == 0);  // 12 AM.
  raw[2] = 0x72;
  assert(decode_calendar(raw, time) && time.hour == 12);  // 12 PM.
  raw[2] = 0x61;
  assert(decode_calendar(raw, time) && time.hour == 13);  // 1 PM.
  raw[0] = 0x6a;
  assert(!decode_calendar(raw, time));  // Invalid BCD.
  const Calendar source{2026, 11, 29, 1, 18, 42, 3};
  encode_calendar(source, raw);
  assert(decode_calendar(raw, time));
  assert(time.year == source.year && time.month == 11 && time.day == 29 &&
         time.weekday == 1 && time.hour == 18 && time.minute == 42 && time.second == 3);
  assert(rtc_temperature(0x19, 0x40) == 25.25f);
  assert(rtc_temperature(0xff, 0xc0) == -0.25f);
  assert(rtc_temperature(0xf5, 0x00) == -11.0f);

  auto color = color_reading(0, 0, 0, 0);
  assert(color.lux == 0 && std::isnan(color.kelvin));
  color = color_reading(NAN, 1, 1, 1);
  assert(std::isnan(color.lux) && std::isnan(color.kelvin));
  color = color_reading(60, 1, 1, 60);
  assert(std::isnan(color.lux) && std::isnan(color.kelvin));  // Saturation.
  color = color_reading(1, 1, 1, 3);
  assert(std::fabs(color.lux - 341.96f) < 0.1f);
  assert(std::isfinite(color.kelvin) && color.kelvin > 8000 && color.kelvin < 10000);
  std::cout << "RTC calendar, temperature and color math tests passed\n";
}
