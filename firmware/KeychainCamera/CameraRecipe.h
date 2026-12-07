#pragma once
#include <stdint.h>

struct ColorRecipe {
  int8_t warmth = 0, tint = 0, red = 0, green = 0, blue = 0;
  int8_t contrast = 0, sharpness = 0;
  int8_t q1 = 25, q2 = 50, q3 = 75;
};

struct CameraRecipe : ColorRecipe {
  bool monochrome = false;

  constexpr CameraRecipe() = default;
  constexpr CameraRecipe(int8_t warmth, int8_t tint, int8_t red, int8_t green, int8_t blue,
                         int8_t contrast, int8_t sharpness, int8_t q1, int8_t q2, int8_t q3,
                         bool monochrome = false)
      : ColorRecipe{warmth, tint, red, green, blue, contrast, sharpness, q1, q2, q3},
        monochrome(monochrome) {}
};

constexpr unsigned kUserPresetCount = 6;
struct UserPreset {
  char name[21]{};
  CameraRecipe recipe;
};
struct CameraPresets {
  uint8_t active = 0;
  UserPreset users[kUserPresetCount];
};
