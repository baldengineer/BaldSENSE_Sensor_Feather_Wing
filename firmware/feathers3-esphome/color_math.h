#pragma once
#include <cmath>

namespace baldsense {
struct ColorReading { float lux, kelvin; };

// RGB-to-XYZ coefficients and McCamy CCT approximation also used by the
// CircuitPython colorutility. Lux is an estimate, not a calibrated luxmeter.
inline ColorReading color_reading(float red, float green, float blue, float clear) {
  const float scale = 65535.0f / 100.0f;
  const float r = red * scale, g = green * scale, b = blue * scale, c = clear * scale;
  // ESPHome APDS9960 uses ATIME=0xDB: saturation is 37 * 1024 counts.
  if (!std::isfinite(r) || !std::isfinite(g) || !std::isfinite(b) || !std::isfinite(c) ||
      r < 0 || g < 0 || b < 0 || c < 0 ||
      r >= 37888 || g >= 37888 || b >= 37888 || c >= 37888) return {NAN, NAN};
  const float x = -0.14282f * r + 1.54924f * g - 0.95641f * b;
  const float y = -0.32466f * r + 1.57837f * g - 0.73191f * b;
  const float z = -0.68202f * r + 0.77073f * g + 0.56332f * b;
  const float lux = y > 0 ? y : 0;
  const float sum = x + y + z;
  if (c < 1 || sum <= 0 || std::fabs(0.1858f - y / sum) < 0.000001f) return {lux, NAN};
  const float n = (x / sum - 0.3320f) / (0.1858f - y / sum);
  const float kelvin = ((449.0f * n + 3525.0f) * n + 6823.3f) * n + 5520.33f;
  return {lux, std::isfinite(kelvin) && kelvin >= 1000 && kelvin <= 40000 ? kelvin : NAN};
}
}  // namespace baldsense
