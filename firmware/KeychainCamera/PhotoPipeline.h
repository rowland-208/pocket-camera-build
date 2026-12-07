#pragma once

#include <array>
#include <esp_camera.h>

// Controls are offsets from the built-in look. A custom tone table, when
// supplied, maps the output of the built-in contrast curve.
struct PhotoSettings {
  float warmth = 0;
  float tint = 0;
  std::array<float, 3> rgbTrim{};
  float contrast = 0;
  float sharpness = 0;
  const std::array<uint8_t, 256> *toneCurve = nullptr;
};

struct PhotoTimings {
  unsigned long decodeMs = 0;
  unsigned long adjustmentsMs = 0;
  unsigned long encodeMs = 0;
};

// The caller owns the returned JPEG and frees it with free().
bool processPhoto(const camera_fb_t &source, const PhotoSettings &settings,
                  uint8_t *&jpeg, size_t &length, PhotoTimings &timings);
