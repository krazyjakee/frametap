#pragma once

#include <frametap/types.h>

#include <algorithm>
#include <cmath>

namespace frametap::internal {

struct CaptureArea {
  int x, y, width, height;
};

// Intersect in double precision before narrowing to avoid overflow on large
// or off-screen rectangles. Preserve truncation of fractional coordinates.
inline CaptureArea clip_region(Rect region, int width, int height) {
  if (!(region.width > 0 && region.height > 0))
    return {0, 0, width, height};
  if (!std::isfinite(region.x) || !std::isfinite(region.y))
    return {};

  const double x = std::trunc(region.x), y = std::trunc(region.y);
  const auto clip = [](double value, int bound) {
    return static_cast<int>(std::clamp(value, 0.0, double(bound)));
  };
  int left = clip(x, width), top = clip(y, height);
  int right = clip(x + std::trunc(region.width), width);
  int bottom = clip(y + std::trunc(region.height), height);
  return {left, top, right - left, bottom - top};
}

} // namespace frametap::internal
