#include <Arduino.h>
#include <SdFat.h>
#include <SPI.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_camera.h>
#include <mbedtls/base64.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <esp_sleep.h>
#include <driver/rtc_io.h>

#include "PhotoPipeline.h"
#include "CameraRecipe.h"
#include "FilmRecipes.h"
#include "ConfiguratorPage.h"

namespace {
constexpr int kSdChipSelect = 21;
constexpr unsigned long kStatusPulseIntervalMs = 2000;
constexpr unsigned long kStatusPulseDurationMs = 45;
unsigned long statusPulseStartedMs = 0;
bool statusPulseOn = false;

constexpr gpio_num_t kShutterPin = GPIO_NUM_2;  // XIAO D1
constexpr unsigned long kDebounceMs = 20;
constexpr unsigned long kIdleSleepMs = 60000;
constexpr unsigned long kViewerSessionMs = 300000;
constexpr unsigned long kViewerHoldMs = 2000;
unsigned long buttonPressedMs = 0;
bool longPressHandled = false;
bool viewerActive = false;
unsigned long viewerStartedMs = 0;
WebServer viewer(80);
CameraPresets presets{};
CameraRecipe activeRecipe{};
const CameraRecipe defaultRecipe{};
char viewerToken[17]{};
const char *requestHeaders[] = {"X-Camera-Token"};
constexpr char kPresetNamespace[] = "camera";
constexpr char kPresetKey[] = "recipes-v2";
unsigned long lastActivityMs = 0;
unsigned long buttonChangedMs = 0;
bool rawButtonDown = false;
bool stableButtonDown = false;
SdFs photoCard;
unsigned sdClockMHz = 0;
constexpr int kSensorJpegQuality = 12;
constexpr int kFastJpegQuality = 9;
constexpr char kPhotoDirectory[] = "/photos";
constexpr char kPendingPhoto[] = "/photos/pending.tmp";
constexpr uint32_t kLastPhotoNumber = 999999;
constexpr uint32_t kPhotosPerRoll = 36;
char photoFloorKey[15]{};
bool photoNumberReady = false;
uint32_t nextPhotoNumber = 1;
uint8_t *latestJpeg = nullptr;
size_t latestJpegLength = 0;
bool ready = false;
bool sdReady = false;
constexpr PhotoSettings kDefaultPhotoSettings{};

// GPIO21 is both active-low LED and microSD chip select. SdFat owns the
// pin while a card is mounted. The idle heartbeat is for cardless use.
void endIdleStatusPulse() {
  if (statusPulseOn) {
    digitalWrite(kSdChipSelect, HIGH);
    statusPulseOn = false;
  }
}

void updateIdleStatusLight() {
  const unsigned long now = millis();
  const unsigned long elapsed = now - statusPulseStartedMs;
  if (statusPulseOn) {
    if (elapsed >= kStatusPulseDurationMs) {
      endIdleStatusPulse();
    }
  } else if (ready && !sdReady && elapsed >= kStatusPulseIntervalMs) {
    statusPulseStartedMs = now;
    digitalWrite(kSdChipSelect, LOW);
    statusPulseOn = true;
  }
}

bool beginCamera() {
  if (!psramFound()) {
    Serial.println("ERROR PSRAM unavailable. Enable OPI PSRAM in the board settings.");
    return false;
  }

  // XIAO ESP32S3 Sense camera connector pinout.
  camera_config_t config{};
  config.pin_d0 = 15;
  config.pin_d1 = 17;
  config.pin_d2 = 18;
  config.pin_d3 = 16;
  config.pin_d4 = 14;
  config.pin_d5 = 12;
  config.pin_d6 = 11;
  config.pin_d7 = 48;
  config.pin_xclk = 10;
  config.pin_pclk = 13;
  config.pin_vsync = 38;
  config.pin_href = 47;
  config.pin_sccb_sda = 40;
  config.pin_sccb_scl = 39;
  config.pin_pwdn = -1;
  config.pin_reset = -1;
  config.xclk_freq_hz = 20000000;
  config.ledc_timer = LEDC_TIMER_0;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.pixel_format = PIXFORMAT_JPEG;
  config.frame_size = FRAMESIZE_UXGA;
  config.jpeg_quality = kSensorJpegQuality;
  config.fb_location = CAMERA_FB_IN_PSRAM;
  config.fb_count = 1;
  config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;

  const esp_err_t result = esp_camera_init(&config);
  if (result != ESP_OK) {
    Serial.printf("ERROR Camera initialization failed (0x%x).\n", unsigned(result));
    return false;
  }
  return true;
}

bool beginSD() {
  SPI.begin(7, 8, 9, kSdChipSelect);
  if (photoCard.begin(SdSpiConfig(kSdChipSelect, DEDICATED_SPI, SD_SCK_MHZ(20), &SPI))) {
    sdClockMHz = 20;
  } else {
    photoCard.end();
    if (!photoCard.begin(SdSpiConfig(kSdChipSelect, SHARED_SPI, SD_SCK_MHZ(4), &SPI))) {
      Serial.println("microSD unavailable. Latest photo will be kept in RAM.");
      return false;
    }
    sdClockMHz = 4;
  }
  if (!photoCard.exists(kPhotoDirectory) && !photoCard.mkdir(kPhotoDirectory)) {
    photoCard.end();
    Serial.println("ERROR Could not create /photos.");
    return false;
  }
  return true;
}

const char *cardFormat() {
  return photoCard.fatType() == FAT_TYPE_EXFAT ? "exFAT" : "FAT";
}

bool savePhoto(const camera_fb_t &frame, const char *path) {
  const int64_t started = esp_timer_get_time();
  FsFile file = photoCard.open(kPendingPhoto, O_WRONLY | O_CREAT | O_TRUNC);
  const int64_t opened = esp_timer_get_time();
  if (!file) {
    return false;
  }
  const size_t written = file.write(frame.buf, frame.len);
  const int64_t writeFinished = esp_timer_get_time();
  const bool flushed = file.close();
  const int64_t closed = esp_timer_get_time();
  const bool installed = written == frame.len && flushed && photoCard.rename(kPendingPhoto, path);
  const int64_t finished = esp_timer_get_time();
  if (!installed) {
    photoCard.remove(kPendingPhoto);
    return false;
  }
  Serial.printf("SAVE microSD %u bytes: open %lu us, write %lu us, close %lu us, rename %lu us\n",
                unsigned(written), static_cast<unsigned long>(opened - started),
                static_cast<unsigned long>(writeFinished - opened),
                static_cast<unsigned long>(closed - writeFinished),
                static_cast<unsigned long>(finished - closed));
  return true;
}

bool validPhotoName(const char *name) {
  if (strlen(name) != 14 || strncmp(name, "IMG_", 4) != 0 ||
      strcmp(name + 10, ".JPG") != 0) {
    return false;
  }
  for (unsigned i = 4; i < 10; ++i) {
    if (name[i] < '0' || name[i] > '9') {
      return false;
    }
  }
  return true;
}

void formatPhotoPath(char (&path)[32], uint32_t number) {
  snprintf(path, sizeof(path), "/photos/IMG_%06lu.JPG", static_cast<unsigned long>(number));
}

bool preparePhotoNumber() {
  if (photoNumberReady) {
    return true;
  }
  FsFile directory = photoCard.open(kPhotoDirectory);
  if (!directory) {
    return false;
  }
  cid_t cardId{};
  if (!photoCard.card()->readCID(&cardId)) {
    return false;
  }
  uint32_t cardHash = 2166136261U;
  const auto *cardBytes = reinterpret_cast<const uint8_t *>(&cardId);
  for (size_t i = 0; i < sizeof(cardId); ++i) {
    cardHash = (cardHash ^ cardBytes[i]) * 16777619U;
  }
  snprintf(photoFloorKey, sizeof(photoFloorKey), "roll-%08lx", static_cast<unsigned long>(cardHash));
  Preferences storage;
  if (storage.begin(kPresetNamespace, true)) {
    const uint32_t floor = storage.getUInt(photoFloorKey, 1);
    if (floor > 0 && floor <= kLastPhotoNumber + 1) {
      nextPhotoNumber = floor;
    }
  }
  FsFile file;
  while (file.openNext(&directory, O_RDONLY)) {
    char name[15]{};
    if (!file.isDir() && file.getName(name, sizeof(name)) && validPhotoName(name)) {
      nextPhotoNumber = max(nextPhotoNumber, static_cast<uint32_t>(strtoul(name + 4, nullptr, 10)) + 1);
    }
    file.close();
  }
  photoNumberReady = true;
  return true;
}

bool archivePhoto(const camera_fb_t &frame) {
  if (!preparePhotoNumber()) {
    Serial.println("ERROR Could not open the photo directory.");
    return false;
  }
  char path[32];
  while (nextPhotoNumber <= kLastPhotoNumber) {
    formatPhotoPath(path, nextPhotoNumber);
    if (!photoCard.exists(path)) {
      break;
    }
    ++nextPhotoNumber;
  }
  if (nextPhotoNumber > kLastPhotoNumber) {
    Serial.println("ERROR No photo numbers available. Free a filename and reset.");
    return false;
  }
  if (!savePhoto(frame, path)) {
    Serial.println("ERROR microSD archive failed. Check card space and seating.");
    return false;
  }
  Serial.printf("OK microSD %s\n", path);
  ++nextPhotoNumber;
  return true;
}

void sendLatestPhoto() {
  if (!latestJpeg) {
    Serial.println("ERROR No photo in RAM. Take a photo first.");
    return;
  }

  Serial.printf("BEGIN JPEG %u\n", unsigned(latestJpegLength));
  unsigned char output[77];
  for (size_t offset = 0; offset < latestJpegLength; offset += 57) {
    const size_t count = min(size_t(57), latestJpegLength - offset);
    size_t encoded = 0;
    if (mbedtls_base64_encode(output, sizeof(output), &encoded, latestJpeg + offset, count) != 0) {
      Serial.println("ERROR Could not encode photo for USB.");
      return;
    }
    Serial.write(output, encoded);
    Serial.println();
  }
  Serial.println("END JPEG");
}

// OV3660 ISP gamma knots, final segment slope, and manual edge controls.
constexpr int kColorMatrixFirst = 0x5381;
constexpr int kColorMatrixCount = 11;
constexpr int kGammaFirst = 0x5481;
constexpr int kGammaCount = 16;
constexpr int kGammaEnableReg = 0x5000;
constexpr int kEdgeControlReg = 0x5308;
constexpr int kEdgeStrengthReg = 0x5302;
struct SensorIspState {
  uint8_t colorMatrix[kColorMatrixCount];
  uint8_t gamma[kGammaCount];
  uint8_t gammaEnable;
  uint8_t edgeControl;
  uint8_t edgeStrength;
};

SensorIspState originalIsp{};
bool ispModified = false;
bool fastIspReady = false;

bool readRegisters(sensor_t *sensor, int first, uint8_t *values, size_t count) {
  for (size_t i = 0; i < count; ++i) {
    const int value = sensor->get_reg(sensor, first + i, 0xff);
    if (value < 0) {
      return false;
    }
    values[i] = value;
  }
  return true;
}

bool writeRegisters(sensor_t *sensor, int first, const uint8_t *values, size_t count) {
  for (size_t i = 0; i < count; ++i) {
    if (sensor->set_reg(sensor, first + i, 0xff, values[i]) != 0) {
      return false;
    }
  }
  return true;
}

bool readIsp(sensor_t *sensor, SensorIspState &state) {
  if (!readRegisters(sensor, kColorMatrixFirst, state.colorMatrix, kColorMatrixCount) ||
      !readRegisters(sensor, kGammaFirst, state.gamma, kGammaCount)) {
    return false;
  }
  const int gammaEnable = sensor->get_reg(sensor, kGammaEnableReg, 0x20);
  const int edgeControl = sensor->get_reg(sensor, kEdgeControlReg, 0x40);
  const int edgeStrength = sensor->get_reg(sensor, kEdgeStrengthReg, 0xff);
  if (gammaEnable < 0 || edgeControl < 0 || edgeStrength < 0) {
    return false;
  }
  state.gammaEnable = gammaEnable;
  state.edgeControl = edgeControl;
  state.edgeStrength = edgeStrength;
  return true;
}

bool writeIsp(sensor_t *sensor, const SensorIspState &state) {
  return writeRegisters(sensor, kColorMatrixFirst, state.colorMatrix, kColorMatrixCount) &&
         writeRegisters(sensor, kGammaFirst, state.gamma, kGammaCount) &&
         sensor->set_reg(sensor, kGammaEnableReg, 0x20, state.gammaEnable) == 0 &&
         sensor->set_reg(sensor, kEdgeStrengthReg, 0xff, state.edgeStrength) == 0 &&
         sensor->set_reg(sensor, kEdgeControlReg, 0x40, state.edgeControl) == 0;
}

// The ISP matrix maps sensor color to signed YUV. Compose its output with an
// encoded RGB gain approximation while keeping automatic white balance active.
void adjustColorMatrix(uint8_t *matrix, const CameraRecipe &recipe) {
  constexpr float kRgbToYuv[3][3] = {
      {0.299f, 0.587f, 0.114f},
      {-0.168736f, -0.331264f, 0.5f},
      {0.5f, -0.418688f, -0.081312f},
  };
  constexpr float kYuvToRgb[3][3] = {
      {1, 0, 1.402f},
      {1, -0.344136f, -0.714136f},
      {1, 1.772f, 0},
  };
  const float gain[3] = {
      1.012f * (1 + (recipe.red + recipe.warmth) / 100.0f),
      0.92f * (1 + (recipe.green - recipe.tint) / 100.0f),
      0.991f * (1 + (recipe.blue - recipe.warmth) / 100.0f),
  };
  int coefficients[9];
  for (int i = 0; i < 9; ++i) {
    const bool negative = i == 8 ? (matrix[9] & 1) : (matrix[10] & (1 << i));
    coefficients[i] = negative ? -matrix[i] : matrix[i];
  }
  matrix[9] &= ~1;
  matrix[10] = 0;
  for (int row = 0; row < 3; ++row) {
    for (int column = 0; column < 3; ++column) {
      float value = 0;
      for (int rgb = 0; rgb < 3; ++rgb) {
        for (int yuv = 0; yuv < 3; ++yuv) {
          value += kRgbToYuv[row][rgb] * gain[rgb] * kYuvToRgb[rgb][yuv] *
                   coefficients[yuv * 3 + column];
        }
      }
      const int i = row * 3 + column;
      if (recipe.monochrome && row != 0) {
        value = 0;
      }
      matrix[i] = min(255L, lroundf(fabsf(value)));
      if (value < 0 && matrix[i]) {
        if (i == 8) {
          matrix[9] |= 1;
        } else {
          matrix[10] |= 1 << i;
        }
      }
    }
  }
}

float fastContrast(float value, float strength) {
  return 1.0f / (1.0f + expf(-strength * (value - 0.45f)));
}

float applyToneCurve(float value, const CameraRecipe &recipe) {
  const float points[] = {0, recipe.q1 / 100.0f, recipe.q2 / 100.0f,
                          recipe.q3 / 100.0f, 1};
  const unsigned segment = min(3U, static_cast<unsigned>(value * 4));
  const float position = value * 4 - segment;
  return points[segment] + (points[segment + 1] - points[segment]) * position;
}

bool configureFastIsp(sensor_t *sensor, bool fast) {
  fastIspReady = false;
  if (ispModified && !writeIsp(sensor, originalIsp)) {
    return false;
  }
  ispModified = false;
  if (!fast) {
    return true;
  }
  if (!readIsp(sensor, originalIsp)) {
    return false;
  }

  SensorIspState adjusted = originalIsp;
  adjustColorMatrix(adjusted.colorMatrix, activeRecipe);
  const float strength = 3.0f + activeRecipe.contrast * 0.2f;
  const float black = fastContrast(0, strength);
  const float range = fastContrast(1, strength) - black;
  for (int i = 0; i < kGammaCount - 1; ++i) {
    const float value = originalIsp.gamma[i] / 255.0f;
    const float tone = (fastContrast(value, strength) - black) / range;
    adjusted.gamma[i] = lroundf(255.0f * applyToneCurve(tone, activeRecipe));
  }
  // Scale the original final slope by the new distance from the last knot to white.
  const int lastKnot = kGammaCount - 2;
  adjusted.gamma[kGammaCount - 1] = min(255L,
      lroundf(originalIsp.gamma[kGammaCount - 1] *
              (256.0f - adjusted.gamma[lastKnot]) / (256.0f - originalIsp.gamma[lastKnot])));
  adjusted.gammaEnable = 0x20;
  adjusted.edgeControl = 0x40;
  adjusted.edgeStrength = 0x0c + activeRecipe.sharpness * 4;
  ispModified = true;
  if (writeIsp(sensor, adjusted)) {
    fastIspReady = true;
    return true;
  }
  if (writeIsp(sensor, originalIsp)) {
    ispModified = false;
  }
  return false;
}

enum class CaptureMode { Default, Sensor, Fast };

bool takePhoto(framesize_t size, CaptureMode mode = CaptureMode::Default,
               bool archive = true) {
  endIdleStatusPulse();
  statusPulseStartedMs = millis();
  const unsigned long shutterStarted = millis();
  if (!ready) {
    Serial.println("ERROR Initialization failed. Check startup output after reset.");
    return false;
  }

  sensor_t *sensor = esp_camera_sensor_get();
  const bool resolutionChanged = sensor->status.framesize != size;
  if (resolutionChanged && sensor->set_framesize(sensor, size) != 0) {
    Serial.println("ERROR Could not change capture resolution.");
    return false;
  }

  const bool fast = mode == CaptureMode::Fast;
  if (fast && sensor->id.PID != OV3660_PID) {
    Serial.println("ERROR Hardware gamma and sharpening require an OV3660.");
    return false;
  }
  const int jpegQuality = fast ? kFastJpegQuality : kSensorJpegQuality;
  // The gamma curve provides contrast in Fast mode.
  const int contrast = 0;
  const bool ispNeedsUpdate = fast ? !fastIspReady : ispModified;
  const bool profileChanged = sensor->status.quality != jpegQuality ||
                              sensor->status.contrast != contrast || ispNeedsUpdate;
  const unsigned long sensorSettingsStarted = millis();
  if (profileChanged &&
      (sensor->set_quality(sensor, jpegQuality) != 0 ||
       sensor->set_contrast(sensor, contrast) != 0 ||
       (ispNeedsUpdate && !configureFastIsp(sensor, fast)))) {
    Serial.println("ERROR Could not set sensor profile.");
    return false;
  }
  const unsigned long sensorSettingsMs = millis() - sensorSettingsStarted;

  // The single framebuffer may contain a frame from before the shutter command.
  // The sensor can emit transitional JPEGs after switching resolutions.
  const unsigned framesToDiscard = (resolutionChanged || profileChanged) ? 3 : 1;
  for (unsigned i = 0; i < framesToDiscard; ++i) {
    camera_fb_t *previous = esp_camera_fb_get();
    if (previous) {
      esp_camera_fb_return(previous);
    }
  }
  camera_fb_t *frame = esp_camera_fb_get();
  if (!frame) {
    Serial.println("ERROR Camera capture failed.");
    return false;
  }

  if (frame->format != PIXFORMAT_JPEG || frame->len == 0) {
    Serial.println("ERROR Camera returned an empty or non-JPEG frame.");
  } else {
    camera_fb_t photo = *frame;
    uint8_t *processed = nullptr;
    size_t processedLength = 0;
    const unsigned long captureMs = millis() - shutterStarted;
    unsigned long processingMs = sensorSettingsMs;
    if (mode == CaptureMode::Default) {
      const unsigned long started = millis();
      const size_t freeBefore = ESP.getFreePsram();
      const size_t largestBefore = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
      PhotoTimings timings;
      if (processPhoto(*frame, kDefaultPhotoSettings, processed, processedLength, timings)) {
        processingMs += millis() - started;
        Serial.printf("STAGES decode %lu ms, adjustments %lu ms, encode %lu ms\n",
                      timings.decodeMs, timings.adjustmentsMs, timings.encodeMs);
        photo.buf = processed;
        photo.len = processedLength;
        Serial.printf("PROFILE Default %lu ms, PSRAM free %u, largest block %u, low-water mark %u\n",
                      millis() - started, unsigned(freeBefore), unsigned(largestBefore),
                      unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM)));
      } else {
        Serial.println("WARN Processing failed. Saving sensor JPEG.");
      }
    }
    if (!processed) {
      processed = static_cast<uint8_t *>(
          heap_caps_malloc(photo.len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
      if (processed) {
        memcpy(processed, photo.buf, photo.len);
      }
    }
    if (processed) {
      free(latestJpeg);
      latestJpeg = processed;
      latestJpegLength = photo.len;
      photo.buf = latestJpeg;
      esp_camera_fb_return(frame);
      Serial.printf("TIMING %s capture %lu ms, processing %lu ms, shutter-to-RAM %lu ms\n",
                    fast ? "Fast" : mode == CaptureMode::Sensor ? "Sensor" : "Default",
                    captureMs, processingMs, millis() - shutterStarted);
      Serial.printf("OK RAM latest.jpg (%ux%u, %u bytes)\n", unsigned(photo.width),
                    unsigned(photo.height), unsigned(photo.len));
      if (archive && sdReady && archivePhoto(photo)) {
        Serial.printf("TIMING shutter-to-microSD %lu ms\n", millis() - shutterStarted);
      }
      return true;
    }

    Serial.println("ERROR Could not buffer latest photo in PSRAM.");
    if (archive && sdReady && archivePhoto(photo)) {
      Serial.printf("TIMING shutter-to-microSD %lu ms\n", millis() - shutterStarted);
    }
  }
  esp_camera_fb_return(frame);
  return false;
}
bool validRecipe(const CameraRecipe &r) {
  return abs(r.warmth) <= 15 && abs(r.tint) <= 15 && abs(r.red) <= 15 &&
         abs(r.green) <= 15 && abs(r.blue) <= 15 && abs(r.contrast) <= 10 &&
         abs(r.sharpness) <= 3 && r.q1 >= 0 && r.q1 <= 50 &&
         r.q2 >= 25 && r.q2 <= 75 && r.q3 >= 50 && r.q3 <= 100 &&
         r.q1 <= r.q2 && r.q2 <= r.q3;
}

bool validPresetName(const char *name) {
  const size_t length = strnlen(name, 21);
  if (!length || length > 20 || strcasecmp(name, "Default") == 0) {
    return false;
  }
  for (size_t i = 0; i < length; ++i) {
    if (!isalnum(static_cast<unsigned char>(name[i])) && name[i] != ' ' &&
        name[i] != '-' && name[i] != '_') {
      return false;
    }
  }
  return true;
}

const CameraRecipe &presetRecipe(unsigned id) {
  if (id >= kFirstFilmPreset) {
    return kFilmPresets[id - kFirstFilmPreset].recipe;
  }
  return id ? presets.users[id - 1].recipe : defaultRecipe;
}

void loadPresets() {
  Preferences storage;
  CameraPresets saved{};
  if (!storage.begin(kPresetNamespace, true)) {
    return;
  }
  if (storage.getBytesLength(kPresetKey) != sizeof(saved) ||
      storage.getBytes(kPresetKey, &saved, sizeof(saved)) != sizeof(saved)) {
    struct {
      uint8_t active;
      struct {
        char name[21];
        ColorRecipe recipe;
      } users[kUserPresetCount];
    } legacy{};
    if (storage.getBytesLength("recipes-v1") != sizeof(legacy) ||
        storage.getBytes("recipes-v1", &legacy, sizeof(legacy)) != sizeof(legacy)) {
      return;
    }
    saved.active = legacy.active <= kUserPresetCount ? legacy.active : 0;
    for (unsigned i = 0; i < kUserPresetCount; ++i) {
      memcpy(saved.users[i].name, legacy.users[i].name, sizeof(legacy.users[i].name));
      static_cast<ColorRecipe &>(saved.users[i].recipe) = legacy.users[i].recipe;
    }
  }
  for (auto &entry : saved.users) {
    if (!validPresetName(entry.name) || !validRecipe(entry.recipe)) {
      entry = UserPreset{};
    }
  }
  if (saved.active >= kPresetCount ||
      (saved.active && saved.active < kFirstFilmPreset && !saved.users[saved.active - 1].name[0])) {
    saved.active = 0;
  }
  presets = saved;
  activeRecipe = presetRecipe(presets.active);
}

bool storePresets(const CameraPresets &next) {
  Preferences storage;
  if (!storage.begin(kPresetNamespace) ||
      storage.putBytes(kPresetKey, &next, sizeof(next)) != sizeof(next)) {
    return false;
  }
  presets = next;
  return true;
}

bool readNumber(const char *key, int minimum, int maximum, int &value) {
  const String text = viewer.arg(key);
  if (!text.length()) {
    return false;
  }
  char *end;
  const long number = strtol(text.c_str(), &end, 10);
  if (*end || number < minimum || number > maximum) {
    return false;
  }
  value = number;
  return true;
}

bool readRecipe(CameraRecipe &recipe) {
  const char *keys[] = {"warmth", "tint", "red", "green", "blue", "contrast", "sharpness", "q1", "q2", "q3"};
  int8_t *fields[] = {&recipe.warmth, &recipe.tint, &recipe.red, &recipe.green,
                      &recipe.blue, &recipe.contrast, &recipe.sharpness,
                      &recipe.q1, &recipe.q2, &recipe.q3};
  for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
    int value;
    if (!readNumber(keys[i], -100, 100, value)) {
      return false;
    }
    *fields[i] = value;
  }
  int monochrome = 0;
  if (viewer.hasArg("monochrome") && !readNumber("monochrome", 0, 1, monochrome)) {
    return false;
  }
  recipe.monochrome = monochrome != 0;
  return validRecipe(recipe);
}

String recipeJson(const CameraRecipe &r) {
  char json[160];
  snprintf(json, sizeof(json),
           "{\"warmth\":%d,\"tint\":%d,\"red\":%d,\"green\":%d,\"blue\":%d,\"contrast\":%d,\"sharpness\":%d,\"q1\":%d,\"q2\":%d,\"q3\":%d,\"monochrome\":%d}",
           r.warmth, r.tint, r.red, r.green, r.blue, r.contrast, r.sharpness, r.q1, r.q2, r.q3, r.monochrome);
  return String(json);
}

void beginViewerRequest() {
  endIdleStatusPulse();
  viewer.sendHeader("Cache-Control", "no-store");
}

bool allowViewerWrite() {
  beginViewerRequest();
  if (viewer.header("X-Camera-Token") != viewerToken) {
    viewer.send(403, "text/plain", "Reload the camera page and try again.");
    return false;
  }
  return true;
}

unsigned long viewerRemainingMs() {
  const unsigned long elapsed = millis() - viewerStartedMs;
  return elapsed < kViewerSessionMs ? kViewerSessionMs - elapsed : 0;
}

void viewerState() {
  beginViewerRequest();
  String json = "{\"token\":\"" + String(viewerToken) + "\",\"selected\":" + String(presets.active);
  json += sdReady ? ",\"sd\":true" : ",\"sd\":false";
  json += ",\"current\":" + recipeJson(activeRecipe);
  json += ",\"presets\":[{\"id\":0,\"name\":\"Default\",\"recipe\":" + recipeJson(defaultRecipe) + "}";
  for (unsigned i = 0; i < kUserPresetCount; ++i) {
    const auto &entry = presets.users[i];
    if (entry.name[0]) {
      json += ",{\"id\":" + String(i + 1) + ",\"name\":\"" + String(entry.name) +
              "\",\"recipe\":" + recipeJson(entry.recipe) + "}";
    }
  }
  json += "],\"films\":[";
  for (unsigned i = 0; i < kPresetCount - kFirstFilmPreset; ++i) {
    const auto &film = kFilmPresets[i];
    if (i) {
      json += ',';
    }
    json += "{\"id\":" + String(i + kFirstFilmPreset) + ",\"name\":\"" + film.name +
            "\",\"color\":\"" + film.labelColor + "\",\"recipe\":" + recipeJson(film.recipe) + "}";
  }
  viewer.send(200, "application/json", json + "]}");
}

bool applyViewerRecipe(const CameraRecipe &recipe) {
  const CameraRecipe previous = activeRecipe;
  if (memcmp(&activeRecipe, &recipe, sizeof(recipe)) != 0) {
    activeRecipe = recipe;
    fastIspReady = false;
  }
  if (takePhoto(FRAMESIZE_UXGA, CaptureMode::Fast, false)) {
    return true;
  }
  activeRecipe = previous;
  fastIspReady = false;
  viewer.send(503, "text/plain", "The camera could not apply settings and capture a preview.");
  return false;
}

void viewerGetPreview() {
  beginViewerRequest();
  if (!latestJpeg || !latestJpegLength) {
    viewer.send(404, "text/plain", "Sync to capture a preview first.");
    return;
  }
  viewer.setContentLength(latestJpegLength);
  viewer.send(200, "image/jpeg", "");
  auto client = viewer.client();
  for (size_t offset = 0; offset < latestJpegLength && client.connected() && viewerRemainingMs();) {
    const size_t count = min(size_t(1024), latestJpegLength - offset);
    if (client.write(latestJpeg + offset, count) != count) {
      break;
    }
    offset += count;
  }
}

void viewerSync() {
  if (!allowViewerWrite()) {
    return;
  }
  CameraRecipe recipe;
  if (!readRecipe(recipe)) {
    viewer.send(400, "text/plain", "Invalid adjustment or tone curve.");
  } else if (applyViewerRecipe(recipe)) {
    viewer.send(204);
  }
}

void viewerUsePreset() {
  if (!allowViewerWrite()) {
    return;
  }
  int id;
  if (!readNumber("id", 0, kPresetCount - 1, id) ||
      (id && id < int(kFirstFilmPreset) && !presets.users[id - 1].name[0])) {
    viewer.send(404, "text/plain", "Preset not found.");
    return;
  }
  CameraPresets next = presets;
  next.active = id;
  const CameraRecipe previous = activeRecipe;
  if (applyViewerRecipe(presetRecipe(id))) {
    if (storePresets(next)) {
      viewer.send(204);
    } else {
      activeRecipe = previous;
      fastIspReady = false;
      viewer.send(500, "text/plain", "Could not store the active preset.");
    }
  }
}

void viewerSavePreset() {
  if (!allowViewerWrite()) {
    return;
  }
  String name = viewer.arg("name");
  name.trim();
  CameraRecipe recipe;
  if (!validPresetName(name.c_str()) || !readRecipe(recipe)) {
    viewer.send(400, "text/plain", "Use a name of 1–20 letters, numbers, spaces, hyphens or underscores. Default is read-only.");
    return;
  }
  unsigned slot = kUserPresetCount;
  for (unsigned i = 0; i < kUserPresetCount; ++i) {
    if (strcasecmp(presets.users[i].name, name.c_str()) == 0) {
      slot = i;
      break;
    }
    if (!presets.users[i].name[0] && slot == kUserPresetCount) {
      slot = i;
    }
  }
  if (slot == kUserPresetCount) {
    viewer.send(409, "text/plain", "All six slots are in use. Save under an existing name to replace that preset.");
    return;
  }
  CameraPresets next = presets;
  next.active = slot + 1;
  next.users[slot] = UserPreset{};
  name.toCharArray(next.users[slot].name, sizeof(next.users[slot].name));
  next.users[slot].recipe = recipe;
  const CameraRecipe previous = activeRecipe;
  if (applyViewerRecipe(recipe)) {
    if (storePresets(next)) {
      viewer.send(204);
    } else {
      activeRecipe = previous;
      fastIspReady = false;
      viewer.send(500, "text/plain", "Could not save the preset.");
    }
  }
}

void viewerListPhotos() {
  beginViewerRequest();
  if (!sdReady) {
    viewer.send(200, "application/json", "[]");
    return;
  }
  FsFile directory = photoCard.open(kPhotoDirectory);
  if (!directory) {
    viewer.send(503, "text/plain", "Could not open the photo directory.");
    return;
  }
  viewer.setContentLength(CONTENT_LENGTH_UNKNOWN);
  viewer.send(200, "application/json", "");
  viewer.sendContent("[");
  FsFile file;
  bool first = true;
  while (file.openNext(&directory, O_RDONLY)) {
    char name[15]{};
    if (!file.isDir() && file.getName(name, sizeof(name)) && validPhotoName(name)) {
      char item[20];
      snprintf(item, sizeof(item), "%s\"%s\"", first ? "" : ",", name);
      viewer.sendContent(item);
      first = false;
    }
    file.close();
    if (!viewer.client().connected() || !viewerRemainingMs()) {
      break;
    }
  }
  viewer.sendContent("]");
  viewer.sendContent("");
}

void viewerGetPhoto() {
  beginViewerRequest();
  const String name = viewer.arg("name");
  if (!sdReady || !validPhotoName(name.c_str())) {
    viewer.send(404, "text/plain", "Photo not found.");
    return;
  }
  const String path = String(kPhotoDirectory) + "/" + name;
  FsFile file = photoCard.open(path.c_str(), O_RDONLY);
  if (!file || file.isDir()) {
    viewer.send(404, "text/plain", "Photo not found.");
    return;
  }
  if (viewer.arg("download") == "1") {
    viewer.sendHeader("Content-Disposition", "attachment; filename=\"" + name + "\"");
  }
  viewer.setContentLength(file.fileSize());
  viewer.send(200, "image/jpeg", "");
  uint8_t buffer[1024];
  int count;
  auto client = viewer.client();
  while (client.connected() && viewerRemainingMs() && (count = file.read(buffer, sizeof(buffer))) > 0) {
    if (client.write(buffer, count) != static_cast<size_t>(count)) {
      break;
    }
  }
  file.close();
}

void viewerDeleteRoll() {
  if (!allowViewerWrite()) {
    return;
  }
  int roll;
  if (!sdReady || !readNumber("roll", 1, (kLastPhotoNumber + kPhotosPerRoll - 1) / kPhotosPerRoll, roll)) {
    viewer.send(404, "text/plain", "Roll not found.");
    return;
  }
  const uint32_t first = (roll - 1) * kPhotosPerRoll + 1;
  const uint32_t last = min(kLastPhotoNumber, first + kPhotosPerRoll - 1);
  uint32_t photos[kPhotosPerRoll];
  unsigned count = 0;
  char path[32];
  for (uint32_t number = first; number <= last; ++number) {
    formatPhotoPath(path, number);
    FsFile photo = photoCard.open(path, O_RDONLY);
    if (photo && !photo.isDir()) {
      photos[count++] = number;
    }
  }
  if (!count) {
    viewer.send(404, "text/plain", "Roll not found.");
    return;
  }
  if (!preparePhotoNumber()) {
    viewer.send(503, "text/plain", "Could not open the photo directory.");
    return;
  }

  // Reserve the numbering before deleting files, including an unfinished roll.
  const uint32_t floor = max(nextPhotoNumber, last + 1);
  Preferences storage;
  if (!storage.begin(kPresetNamespace) || storage.putUInt(photoFloorKey, floor) != sizeof(floor)) {
    viewer.send(500, "text/plain", "Could not reserve photo numbers. The roll was left intact.");
    return;
  }
  nextPhotoNumber = floor;
  unsigned removed = 0;
  for (unsigned i = 0; i < count; ++i) {
    formatPhotoPath(path, photos[i]);
    if (photoCard.remove(path)) {
      ++removed;
    }
  }
  if (removed != count) {
    viewer.send(500, "text/plain", "Some photos could not be deleted. Refresh the roll.");
  } else {
    viewer.send(204);
  }
}

void registerViewerRoutes() {
  viewer.collectHeaders(requestHeaders, 1);
  viewer.on("/", HTTP_GET, [] {
    beginViewerRequest();
    viewer.send_P(200, "text/html; charset=utf-8", kConfiguratorPage);
  });
  viewer.on("/api/state", HTTP_GET, viewerState);
  viewer.on("/api/timer", HTTP_GET, [] {
    viewer.sendHeader("Cache-Control", "no-store");
    viewer.send(200, "text/plain", String(viewerRemainingMs()));
  });
  viewer.on("/api/sync", HTTP_POST, viewerSync);
  viewer.on("/api/use", HTTP_POST, viewerUsePreset);
  viewer.on("/api/save", HTTP_POST, viewerSavePreset);
  viewer.on("/api/photos", HTTP_GET, viewerListPhotos);
  viewer.on("/api/photo", HTTP_GET, viewerGetPhoto);
  viewer.on("/api/roll/delete", HTTP_POST, viewerDeleteRoll);
  viewer.on("/api/preview", HTTP_GET, viewerGetPreview);
}

void startViewer() {
  if (viewerActive) {
    return;
  }
  endIdleStatusPulse();
  const IPAddress address(192, 168, 4, 1);
  WiFi.mode(WIFI_AP);
  if (!WiFi.softAPConfig(address, address, IPAddress(255, 255, 255, 0)) ||
      !WiFi.softAP("Keychain Camera", "keychain camera configurator")) {
    WiFi.mode(WIFI_OFF);
    Serial.println("ERROR Could not start camera Wi-Fi.");
    return;
  }
  snprintf(viewerToken, sizeof(viewerToken), "%08lx%08lx",
           static_cast<unsigned long>(esp_random()), static_cast<unsigned long>(esp_random()));
  viewer.begin();
  viewerStartedMs = millis();
  viewerActive = true;
  Serial.println("VIEWER Keychain Camera at http://192.168.4.1");
}

void stopViewer() {
  viewer.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  viewerActive = false;
}

void restartViewerTimer() {
  if (viewerActive) {
    viewerStartedMs = millis();
  } else {
    startViewer();
  }
}

bool shutterDown() {
  return digitalRead(kShutterPin) == LOW;
}

void captureWithShutter() {
  takePhoto(FRAMESIZE_UXGA, CaptureMode::Fast);
  lastActivityMs = millis();
}

void pollShutter() {
  const unsigned long now = millis();
  const bool down = shutterDown();
  if (down != rawButtonDown) {
    rawButtonDown = down;
    buttonChangedMs = now;
  }
  if (down != stableButtonDown && now - buttonChangedMs >= kDebounceMs) {
    stableButtonDown = down;
    if (down) {
      buttonPressedMs = buttonChangedMs;
      longPressHandled = false;
    } else if (!longPressHandled) {
      if (buttonChangedMs - buttonPressedMs >= kViewerHoldMs) {
        longPressHandled = true;
        restartViewerTimer();
      } else {
        captureWithShutter();
      }
    }
  }
  if (stableButtonDown && down && !longPressHandled &&
      now - buttonPressedMs >= kViewerHoldMs) {
    longPressHandled = true;
    restartViewerTimer();
  }
}

void sleepIfReleased() {
  if (viewerActive || rawButtonDown || stableButtonDown || shutterDown()) {
    return;
  }
  if (rtc_gpio_pullup_en(kShutterPin) != ESP_OK ||
      rtc_gpio_pulldown_dis(kShutterPin) != ESP_OK ||
      // EXT1 can wake from the shutter while the RTC peripheral domain powers down.
      esp_sleep_enable_ext1_wakeup(1ULL << kShutterPin, ESP_EXT1_WAKEUP_ANY_LOW) != ESP_OK) {
    Serial.println("ERROR Could not enable shutter wake.");
    lastActivityMs = millis();
    return;
  }
  // Photo saves are synchronous and have finished before the loop calls this.
  endIdleStatusPulse();
  if (ready) {
    sensor_t *sensor = esp_camera_sensor_get();
    // OV3660 SYSTEM CTRL0 bit 6 puts the sensor into software standby.
    if (sensor && sensor->id.PID == OV3660_PID &&
        sensor->set_reg(sensor, 0x3008, 0x40, 0x40) != 0) {
      Serial.println("WARN Could not put the camera sensor in standby.");
    }
    esp_camera_deinit();
  }
  if (sdReady) {
    photoCard.end();
  }
  Serial.println("SLEEP");
  esp_deep_sleep_start();
}
}  // namespace

void setup() {
  const bool shutterWake = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1 &&
                           (esp_sleep_get_ext1_wakeup_status() & (1ULL << kShutterPin));
  rtc_gpio_deinit(kShutterPin);
  pinMode(kShutterPin, INPUT_PULLUP);
  Serial.begin(115200);
  buttonPressedMs = millis();
  loadPresets();
  registerViewerRoutes();
  sdReady = beginSD();
  if (!sdReady) {
    pinMode(kSdChipSelect, OUTPUT);
    digitalWrite(kSdChipSelect, HIGH);
  }
  ready = beginCamera();
  if (ready) {
    if (sdReady) {
      Serial.printf("microSD mounted (%s, %u MHz SPI).\n", cardFormat(), sdClockMHz);
    }
    Serial.printf("Camera sensor PID: 0x%04x\n", unsigned(esp_camera_sensor_get()->id.PID));
    Serial.println("Ready. Press the shutter or send ? for USB commands.");
  }
  rawButtonDown = shutterDown();
  stableButtonDown = shutterWake && rawButtonDown;
  buttonChangedMs = millis();
  lastActivityMs = buttonChangedMs;
  if (shutterWake && !rawButtonDown) {
    captureWithShutter();
  }
}

void loop() {
  pollShutter();
  if (viewerActive) {
    if (!viewerRemainingMs()) {
      stopViewer();
    } else {
      viewer.handleClient();
    }
  }
  const int command = Serial.read();
  if (command >= 0) {
    endIdleStatusPulse();
    lastActivityMs = millis();
  }
  switch (command) {
    case 'p':
    case 'P':
      takePhoto(FRAMESIZE_SVGA);
      break;
    case 'h':
    case 'H':
      takePhoto(FRAMESIZE_UXGA);
      break;
    case 'r':
    case 'R':
      takePhoto(FRAMESIZE_UXGA, CaptureMode::Sensor);
      break;
    case 'f':
    case 'F':
      takePhoto(FRAMESIZE_UXGA, CaptureMode::Fast);
      break;
    case 'g':
    case 'G':
      sendLatestPhoto();
      break;
    case 'v':
      startViewer();
      break;
    case 'z':
      sleepIfReleased();
      break;
    case '?':
      Serial.println("p: 800x600 photo. h: 1600x1200 photo. r: 1600x1200 sensor JPEG. f: 1600x1200 hardware gamma and sharpening. g: retrieve latest JPEG as Base64. v: start Wi-Fi viewer. z: enter deep sleep.");
      if (ready) {
        Serial.printf("Camera sensor PID: 0x%04x\n", unsigned(esp_camera_sensor_get()->id.PID));
      }
      if (sdReady) {
        Serial.printf("microSD mounted (%s, %u MHz SPI).\n", cardFormat(), sdClockMHz);
      } else {
        Serial.println("microSD unavailable.");
      }
      Serial.println(ready ? "Ready." : "Initialization failed. Reset to see startup errors.");
      break;
    case '\r':
    case '\n':
      break;
    case -1:
      delay(2);
      break;
    default:
      Serial.println("Unknown command. Send ? for help.");
  }
  // Capture and USB transfers can block. Start the idle interval after they finish.
  if (command >= 0) {
    lastActivityMs = millis();
  }
  if (millis() - lastActivityMs >= kIdleSleepMs) {
    sleepIfReleased();
  }
  updateIdleStatusLight();
}
