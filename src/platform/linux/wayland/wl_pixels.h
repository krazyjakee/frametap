#pragma once

#include "../../../util/color.h"
#include "../../../util/safe_alloc.h"
#include "../capture_area.h"

#include <spa/param/video/raw.h>

#include <cstring>

namespace frametap::internal {

// PipeWire supplies a full frame, possibly with padding between scanlines.
// Read just the requested pixels and convert directly into the final image.
inline ImageData wl_copy_region(const uint8_t *src, int stride, int width,
                                int height, uint32_t format, Rect region) {
  if (width <= 0 || height <= 0)
    return {};
  const auto area = clip_region(region, width, height);
  if (!area.width || !area.height)
    return {};

  ImageData image;
  image.width = area.width;
  image.height = area.height;
  image.data.resize(checked_rgba_size(image.width, image.height));

  for (int y = 0; y < area.height; ++y) {
    const auto *row = src + ptrdiff_t(area.y + y) * stride + area.x * 4;
    auto *dst = image.data.data() + y * image.width * 4;
    if (format == SPA_VIDEO_FORMAT_RGBA || format == SPA_VIDEO_FORMAT_RGBx) {
      std::memcpy(dst, row, image.width * 4);
      if (format == SPA_VIDEO_FORMAT_RGBx)
        for (size_t x = 0; x < image.width; ++x)
          dst[4 * x + 3] = 255;
    } else if (format == SPA_VIDEO_FORMAT_BGRx) {
      bgra_to_rgba<true>(row, dst, image.width);
    } else {
      bgra_to_rgba(row, dst, image.width);
    }
  }
  return image;
}

} // namespace frametap::internal
