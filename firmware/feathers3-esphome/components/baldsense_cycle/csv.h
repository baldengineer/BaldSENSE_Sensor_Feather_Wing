#pragma once
#include <cmath>
#include <cstdio>
#include <string>

namespace baldsense {
inline std::string csv_number(float value) {
  if (!std::isfinite(value)) return "";
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.6g", static_cast<double>(value));
  return buf;
}
inline std::string csv_string(const std::string &value) {
  std::string out = "\"";
  for (char c : value) {
    if (c == '"') out += '"';
    out += c;
  }
  return out + '"';
}

// Refuse an incompatible header or a previous incomplete row. Never truncate.
// The caller must sync, close and unmount even when this returns false.
inline bool append_csv(FILE *file, const std::string &header, const std::string &row) {
  if (std::fseek(file, 0, SEEK_END) != 0) return false;
  const long length = std::ftell(file);
  if (length < 0) return false;
  if (length > 0) {
    if (std::fseek(file, 0, SEEK_SET) != 0) return false;
    std::string existing(header.size(), '\0');
    if (std::fread(&existing[0], 1, existing.size(), file) != existing.size() || existing != header) return false;
    if (std::fseek(file, -1, SEEK_END) != 0 || std::fgetc(file) != '\n') return false;
    if (std::fseek(file, 0, SEEK_END) != 0) return false;
  } else if (std::fwrite(header.data(), 1, header.size(), file) != header.size()) return false;
  return std::fwrite(row.data(), 1, row.size(), file) == row.size();
}
}  // namespace baldsense
