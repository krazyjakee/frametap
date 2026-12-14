#include "x11_backend.h"
#include "../../../util/color.h"
#include "../../../util/safe_alloc.h"

#include <X11/Xutil.h>

#include <limits>

namespace frametap::internal {

void X11Backend::validate_region(Rect region) const {
  if (!capture_window_ && region.width > 0 && region.height > 0) {
    if (region.width > std::numeric_limits<int>::max() ||
        region.height > std::numeric_limits<int>::max())
      throw CaptureError("Image dimensions too large for X11");
    checked_rgba_size(static_cast<size_t>(region.width),
                      static_cast<size_t>(region.height));
  }
}

CaptureArea X11Backend::capture_area(Rect region) {
  // This private connection receives geometry changes. Drain pending
  // notifications without a geometry round trip on every frame.
  while (XPending(display_)) {
    XEvent event;
    XNextEvent(display_, &event);
    if (event.type == ConfigureNotify) {
      attrs_.width = event.xconfigure.width;
      attrs_.height = event.xconfigure.height;
    } else if (event.type == DestroyNotify) {
      attrs_.width = attrs_.height = 0;
    }
  }
  if (capture_window_)
    return {0, 0, attrs_.width, attrs_.height};

  return clip_region(region, attrs_.width, attrs_.height);
}

ImageData X11Backend::screenshot(Rect region) {
  std::lock_guard lock(state_mutex_);
  if (!(region.width > 0 && region.height > 0))
    region = region_;
  else
    validate_region(region);

  auto area = capture_area(region);
  if (!capture_window_ && (!area.width || !area.height))
    return {};

  ImageData image;
  if (!read_image(area, image))
    throw CaptureError("Failed to capture X11 image. The window may have been "
                       "closed or the region may be outside screen bounds.");
  return image;
}

bool X11Backend::read_image(CaptureArea area, ImageData &result) {
  const auto [x, y, width, height] = area;
  if (!width || !height)
    return false;

  result.data.resize(checked_rgba_size(width, height));
  result.width = width;
  result.height = height;

  init_shm(width, height);
  XImage *img = shm_image_;
  // Both image reads wait for a server reply. A separate XSync per frame
  // would add another round trip without making the pixels any fresher.
  if (!img || !XShmGetImage(display_, target_, img, x, y, AllPlanes)) {
    img = XGetImage(display_, target_, x, y, width, height, AllPlanes, ZPixmap);
    if (!img)
      return false;
  }

  for (int row = 0; row < height; ++row) {
    const auto *src = reinterpret_cast<const uint8_t *>(img->data) +
                      size_t(row) * img->bytes_per_line;
    auto *dst = result.data.data() + size_t(row) * width * 4;
    if (img->bits_per_pixel == 32 && img->byte_order == LSBFirst &&
        img->red_mask == 0xff0000 && img->green_mask == 0xff00 &&
        img->blue_mask == 0xff) {
      if (img->depth <= 24)
        bgra_to_rgba<true>(src, dst, width);
      else
        bgra_to_rgba(src, dst, width);
    } else {
      // Packed visuals (e.g. RGB565) can have fewer than four bytes per pixel.
      for (int col = 0; col < width; ++col, dst += 4) {
        auto pixel = XGetPixel(img, col, row);
        auto channel = [pixel](unsigned long mask) -> uint8_t {
          return mask ? (pixel & mask) * 255ULL / mask : 0;
        };
        dst[0] = channel(img->red_mask);
        dst[1] = channel(img->green_mask);
        dst[2] = channel(img->blue_mask);
        dst[3] = img->depth == 32 ? pixel >> 24 : 255;
      }
    }
  }

  if (img != shm_image_)
    XDestroyImage(img);
  return true;
}

} // namespace frametap::internal
