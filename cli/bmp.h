#pragma once

#include <frametap/types.h>

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <limits>
#include <ostream>
#include <vector>

namespace cli {

inline bool write_bmp(std::ostream &out, const frametap::ImageData &img) {
  constexpr uint32_t header_size = 54;
  constexpr auto max_dimension = std::numeric_limits<int32_t>::max();
  if (img.width == 0 || img.height == 0 || img.width > max_dimension ||
      img.height > max_dimension)
    return false;

  const uint64_t row_bytes = static_cast<uint64_t>(img.width) * 3;
  const uint64_t stride = (row_bytes + 3) & ~uint64_t{3};
  const uint64_t pixel_size = stride * img.height;
  const uint64_t input_stride = static_cast<uint64_t>(img.width) * 4;
  if (pixel_size > std::numeric_limits<uint32_t>::max() - header_size ||
      input_stride > img.data.size() / img.height)
    return false;

  uint8_t header[header_size] = {};
  const auto put_u32 = [&header](size_t offset, uint32_t value) {
    for (size_t i = 0; i < 4; ++i) {
      header[offset + i] = static_cast<uint8_t>(value);
      value >>= 8;
    }
  };
  header[0] = 'B';
  header[1] = 'M';
  put_u32(2, header_size + static_cast<uint32_t>(pixel_size));
  header[10] = header_size;
  header[14] = 40; // BITMAPINFOHEADER size
  put_u32(18, static_cast<uint32_t>(img.width));
  put_u32(22, static_cast<uint32_t>(img.height));
  header[26] = 1;  // Color planes
  header[28] = 24; // Bits per pixel
  put_u32(34, static_cast<uint32_t>(pixel_size));

  if (!out.write(reinterpret_cast<const char *>(header), sizeof(header)))
    return false;

  // BMP stores rows bottom-to-top, in BGR order. Keep the padding zero
  // while reusing the row buffer for every scanline.
  const auto rgba_stride = static_cast<size_t>(input_stride);
  std::vector<uint8_t> row(static_cast<size_t>(stride));
  for (size_t y = img.height; y-- > 0;) {
    const uint8_t *src = img.data.data() + y * rgba_stride;
    uint8_t *dst = row.data();
    for (size_t x = 0; x < img.width; ++x, src += 4, dst += 3) {
      dst[0] = src[2];
      dst[1] = src[1];
      dst[2] = src[0];
    }
    if (!out.write(reinterpret_cast<const char *>(row.data()),
                   static_cast<std::streamsize>(row.size())))
      return false;
  }

  return true;
}

inline bool save_bmp(const char *path, const frametap::ImageData &img) {
  std::ofstream out(path, std::ios::binary);
  if (!out || !write_bmp(out, img))
    return false;

  // Closing flushes buffered output and exposes any deferred write error.
  out.close();
  return out.good();
}

} // namespace cli
