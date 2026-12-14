#pragma once

#include <cstddef>
#include <cstdint>

#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#endif

namespace frametap::internal {

// Both variants support unaligned rows and src == dst. X11's 24-bit
// visuals use a padding byte in place of alpha, so fill it in the same pass.
template <bool opaque = false>
inline void bgra_to_rgba(const uint8_t *src, uint8_t *dst, size_t pixel_count) {
#if defined(__SSE2__) || defined(_M_X64)
  const auto rb = _mm_set1_epi32(0x00ff00ff);
  const auto alpha = _mm_set1_epi32(static_cast<int>(0xff000000));
  for (; pixel_count >= 4; pixel_count -= 4, src += 16, dst += 16) {
    const auto pixels = _mm_loadu_si128(reinterpret_cast<const __m128i *>(src));
    // Swap the two 16-bit halves of each pixel, keeping green and alpha.
    auto swapped = _mm_shufflelo_epi16(pixels, _MM_SHUFFLE(2, 3, 0, 1));
    swapped = _mm_shufflehi_epi16(swapped, _MM_SHUFFLE(2, 3, 0, 1));
    auto result = _mm_or_si128(_mm_and_si128(swapped, rb),
                               _mm_andnot_si128(rb, pixels));
    if constexpr (opaque)
      result = _mm_or_si128(result, alpha);
    _mm_storeu_si128(reinterpret_cast<__m128i *>(dst), result);
  }
#endif
  for (; pixel_count; --pixel_count, src += 4, dst += 4) {
    const uint8_t blue = src[0];
    dst[0] = src[2];
    dst[1] = src[1];
    dst[2] = blue;
    dst[3] = opaque ? 255 : src[3];
  }
}

inline void bgra_to_rgba(uint8_t *buf, size_t pixel_count) {
  bgra_to_rgba(buf, buf, pixel_count);
}

} // namespace frametap::internal
