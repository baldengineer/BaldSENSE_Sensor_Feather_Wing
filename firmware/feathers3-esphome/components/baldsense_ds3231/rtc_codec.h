#pragma once
#include <cstdint>

namespace baldsense {

struct Calendar {
  uint16_t year;
  uint8_t month, day, weekday, hour, minute, second;
};

inline uint8_t bcd(uint8_t value) { return (value / 10) * 16 + value % 10; }
inline bool from_bcd(uint8_t raw, uint8_t &value) {
  if ((raw & 15) > 9 || (raw >> 4) > 9) return false;
  value = (raw >> 4) * 10 + (raw & 15);
  return true;
}

inline bool decode_calendar(const uint8_t *raw, Calendar &out) {
  uint8_t year, hour;
  if (!from_bcd(raw[0], out.second) || !from_bcd(raw[1], out.minute) ||
      !from_bcd(raw[2] & ((raw[2] & 0x40) ? 0x1f : 0x3f), hour) ||
      !from_bcd(raw[4], out.day) || !from_bcd(raw[5] & 0x1f, out.month) ||
      !from_bcd(raw[6], year)) return false;
  out.year = 2000 + year + ((raw[5] & 0x80) ? 100 : 0);
  out.weekday = raw[3];
  if (raw[2] & 0x40) {
    if (hour < 1 || hour > 12) return false;
    out.hour = hour % 12 + ((raw[2] & 0x20) ? 12 : 0);
  } else {
    out.hour = hour;
  }
  if (out.second > 59 || out.minute > 59 || out.hour > 23 ||
      out.weekday < 1 || out.weekday > 7 || out.month < 1 || out.month > 12) return false;
  const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  const bool leap = out.year % 4 == 0 && (out.year % 100 != 0 || out.year % 400 == 0);
  const uint8_t limit = days[out.month - 1] + (out.month == 2 && leap ? 1 : 0);
  return out.day >= 1 && out.day <= limit;
}

inline void encode_calendar(const Calendar &in, uint8_t *raw) {
  raw[0] = bcd(in.second);
  raw[1] = bcd(in.minute);
  raw[2] = bcd(in.hour);  // Always write 24-hour mode.
  raw[3] = in.weekday;
  raw[4] = bcd(in.day);
  raw[5] = bcd(in.month) | (in.year >= 2100 ? 0x80 : 0);
  raw[6] = bcd(in.year % 100);
}

inline float rtc_temperature(uint8_t msb, uint8_t lsb) {
  const int whole = msb < 128 ? msb : int(msb) - 256;
  return whole + (lsb >> 6) * 0.25f;
}

}  // namespace baldsense
