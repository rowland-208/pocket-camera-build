#pragma once
#include "CameraRecipe.h"

struct FilmPreset {
  const char *name;
  const char *labelColor;
  CameraRecipe recipe;
};

// Adjustments relative to the Fast ISP profile, in Cultured Kiwi's review order.
// Warmth, tint, R/G/B, contrast, sharpening, three tone points, monochrome.
constexpr FilmPreset kFilmPresets[] = {
    {"Fujifilm Fujicolor C200", "#326b54", {-3, -2, 0, 1, 1, 0, 0, 25, 50, 76}},
    {"Kodak ColorPlus 200", "#ab542c", {5, 0, 0, 1, -2, 0, -1, 28, 52, 76}},
    {"Kodak Gold 200", "#ac701c", {8, -1, 1, 2, -3, 2, 0, 24, 53, 80}},
    {"Fujicolor Pro 400H", "#397975", {-2, -1, -1, 1, 2, -4, -1, 31, 53, 74}},
    {"Lomography Color Negative 400", "#a34a42", {2, 0, 2, 1, 0, 5, 0, 20, 51, 81}},
    {"Kodak Portra 400", "#926350", {2, 0, 0, 1, 0, -3, -1, 30, 53, 75}},
    {"Kodak UltraMax 400", "#416786", {2, 0, 2, 1, 2, 3, 0, 22, 51, 80}},
    {"Kodak Ektar 100", "#a4413f", {-1, 1, 4, 3, 2, 5, 1, 20, 50, 81}},
    {"Ilford HP5 Plus 400", "#535b60", {0, 0, 0, 0, 0, 3, 0, 24, 51, 79, true}},
    {"AgfaPhoto APX 400", "#61566c", {0, 0, 0, 0, 0, -2, -1, 28, 50, 74, true}},
    {"Fujifilm Velvia 50", "#8c456c", {1, 0, 4, 5, 2, 7, 1, 17, 49, 81}},
    {"Fujichrome Provia 100F", "#436ba0", {-2, 1, 0, 0, 1, 3, 0, 22, 50, 79}},
};
constexpr unsigned kFirstFilmPreset = kUserPresetCount + 1;
constexpr unsigned kPresetCount = kFirstFilmPreset + sizeof(kFilmPresets) / sizeof(kFilmPresets[0]);
