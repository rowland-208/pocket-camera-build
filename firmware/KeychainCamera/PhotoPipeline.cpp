#include "PhotoPipeline.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <img_converters.h>
#include <memory>

namespace {
constexpr size_t kJpegCapacity = 768 * 1024;
using Buffer = std::unique_ptr<uint8_t, decltype(&free)>;

Buffer allocate(size_t bytes) {
  return Buffer(static_cast<uint8_t *>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)), free);
}

float toLinear(float value) {
  return value <= 0.04045f ? value / 12.92f : powf((value + 0.055f) / 1.055f, 2.4f);
}

float toSrgb(float value) {
  return value <= 0.0031308f ? 12.92f * value : 1.055f * powf(value, 1.0f / 2.4f) - 0.055f;
}

float sigmoid(float value, float strength) {
  return 1.0f / (1.0f + expf(-strength * (value - 0.45f)));
}

void buildColorTables(const PhotoSettings &settings, uint8_t (&tables)[3][256]) {
  // The ESP32 camera converters use BGR byte order for RGB888.
  const float gain[3] = {
      0.98f * exp2f(settings.rgbTrim[2] - settings.warmth),
      0.85f * exp2f(settings.rgbTrim[1] - settings.tint),
      1.015f * exp2f(settings.rgbTrim[0] + settings.warmth),
  };
  const float strength = std::max(0.0f, 3.0f + settings.contrast);
  const float black = sigmoid(0, strength);
  const float range = sigmoid(1, strength) - black;
  for (unsigned channel = 0; channel < 3; ++channel) {
    for (unsigned value = 0; value < 256; ++value) {
      const float linear = std::min(1.0f, toLinear(value / 255.0f) * gain[channel]);
      const float srgb = toSrgb(linear);
      const float tone = range > 0.00001f ? (sigmoid(srgb, strength) - black) / range : srgb;
      const auto entry = static_cast<uint8_t>(std::clamp(lroundf(tone * 255), 0L, 255L));
      tables[channel][value] = settings.toneCurve ? (*settings.toneCurve)[entry] : entry;
    }
  }
}

int luma(const uint8_t *pixel) {
  return (19 * pixel[0] + 183 * pixel[1] + 54 * pixel[2] + 128) >> 8;
}

void horizontalBlur(const uint8_t *row, size_t width, uint8_t *blur) {
  int center = luma(row);
  int left = center;
  for (size_t x = 0; x < width; ++x) {
    const int right = x + 1 < width ? luma(row + (x + 1) * 3) : center;
    blur[x] = (60 * (left + right) + 136 * center + 128) >> 8;
    left = center;
    center = right;
  }
}

bool sharpen(uint8_t *pixels, size_t width, size_t height, float amount) {
  if (amount <= 0) {
    return true;
  }
  auto rows = allocate(width * 3);
  if (!rows) {
    return false;
  }
  uint8_t *above = rows.get();
  uint8_t *center = above + width;
  uint8_t *below = center + width;
  horizontalBlur(pixels, width, center);
  memcpy(above, center, width);
  const int strength = lroundf(amount * 256);
  for (size_t y = 0; y < height; ++y) {
    uint8_t *row = pixels + y * width * 3;
    if (y + 1 < height) {
      horizontalBlur(row + width * 3, width, below);
    } else {
      memcpy(below, center, width);
    }
    for (size_t x = 0; x < width; ++x) {
      uint8_t *pixel = row + x * 3;
      const int blurred = (60 * (above[x] + below[x]) + 136 * center[x] + 128) >> 8;
      const int detail = luma(pixel) - blurred;
      if (abs(detail) >= 7) {
        const int correction = (detail * strength) / 256;
        for (unsigned channel = 0; channel < 3; ++channel) {
          pixel[channel] = std::clamp(pixel[channel] + correction, 0, 255);
        }
      }
    }
    std::swap(above, center);
    std::swap(center, below);
  }
  return true;
}

struct JpegOutput {
  uint8_t *data;
  size_t length = 0;
  bool overflow = false;
};

size_t writeJpeg(void *context, size_t index, const void *data, size_t length) {
  auto &output = *static_cast<JpegOutput *>(context);
  if (index > kJpegCapacity || length > kJpegCapacity - index) {
    output.overflow = true;
    return 0;
  }
  if (length) {
    memcpy(output.data + index, data, length);
    output.length = index + length;
  }
  return length;
}
}  // namespace

bool processPhoto(const camera_fb_t &source, const PhotoSettings &settings,
                  uint8_t *&jpeg, size_t &length, PhotoTimings &timings) {
  jpeg = nullptr;
  length = 0;
  if (source.format != PIXFORMAT_JPEG || !source.width || !source.height ||
      source.width > 1600 || source.height > 1200) {
    return false;
  }

  // Allocate for the maximum sensor dimensions because the legacy decoder
  // receives no destination size, including after a resolution switch.
  const int64_t decodeStarted = esp_timer_get_time();
  auto pixels = allocate(1600 * 1200 * 3);
  if (!pixels || !fmt2rgb888(source.buf, source.len, PIXFORMAT_JPEG, pixels.get())) {
    return false;
  }

  const int64_t adjustmentsStarted = esp_timer_get_time();
  timings.decodeMs = (adjustmentsStarted - decodeStarted) / 1000;
  const size_t pixelBytes = source.width * source.height * 3;
  uint8_t tables[3][256];
  buildColorTables(settings, tables);
  uint8_t *pixel = pixels.get();
  for (size_t i = 0; i < pixelBytes; i += 3, pixel += 3) {
    pixel[0] = tables[0][pixel[0]];
    pixel[1] = tables[1][pixel[1]];
    pixel[2] = tables[2][pixel[2]];
  }
  if (!sharpen(pixels.get(), source.width, source.height,
               std::clamp(0.55f + settings.sharpness, 0.0f, 2.0f))) {
    return false;
  }

  const int64_t encodeStarted = esp_timer_get_time();
  timings.adjustmentsMs = (encodeStarted - adjustmentsStarted) / 1000;
  auto encoded = allocate(kJpegCapacity);
  if (!encoded) {
    return false;
  }
  JpegOutput output{encoded.get()};
  if (!fmt2jpg_cb(pixels.get(), pixelBytes, source.width, source.height, PIXFORMAT_RGB888,
                  92, writeJpeg, &output) ||
      output.overflow || output.length < 4 ||
      output.data[0] != 0xff || output.data[1] != 0xd8 ||
      output.data[output.length - 2] != 0xff || output.data[output.length - 1] != 0xd9) {
    return false;
  }
  timings.encodeMs = (esp_timer_get_time() - encodeStarted) / 1000;
  jpeg = encoded.release();
  length = output.length;
  return true;
}
