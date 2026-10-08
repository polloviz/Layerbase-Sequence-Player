#pragma once
#include "Image.h"
#include <string>
struct DefireflySettings {
    bool enabled = false, preview = false;
    float threshold = 8.0f, strength = 1.0f;
    int radius = 1; // original source pixels, applied before proxy reduction
    bool operator==(const DefireflySettings&) const = default;
    std::string key() const;
};
ImagePtr DefireflyImage(const ImagePtr& image, const DefireflySettings& settings);
