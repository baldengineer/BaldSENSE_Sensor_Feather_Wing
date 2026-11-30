#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <vector>

namespace esphome::i2c {
class I2CDevice {
 public:
  uint8_t registers[256]{};
  bool fail_reads{false};
  int fail_write_register{-1};
  std::vector<uint8_t> writes;
  bool read_byte(uint8_t reg, uint8_t *out) { return read_bytes(reg, out, 1); }
  bool read_bytes(uint8_t reg, uint8_t *out, size_t count) {
    if (fail_reads) return false;
    std::memcpy(out, registers + reg, count);
    return true;
  }
  bool write_byte(uint8_t reg, uint8_t value) { return write_bytes(reg, &value, 1); }
  bool write_bytes(uint8_t reg, const uint8_t *data, size_t count) {
    if (fail_write_register == reg) return false;
    for (size_t i = 0; i < count; ++i) writes.push_back(static_cast<uint8_t>(reg + i));
    std::memcpy(registers + reg, data, count);
    return true;
  }
};
}
