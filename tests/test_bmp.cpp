#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "bmp.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <limits>
#include <ostream>
#include <sstream>
#include <streambuf>
#include <vector>

namespace {

class ShortWriteBuffer : public std::streambuf {
public:
  explicit ShortWriteBuffer(std::streamsize capacity) : remaining_(capacity) {}

protected:
  std::streamsize xsputn(const char *, std::streamsize count) override {
    const auto written = std::min(count, remaining_);
    remaining_ -= written;
    return written;
  }

private:
  std::streamsize remaining_;
};

} // namespace

TEST_CASE("BMP encodes exact header, bottom-up BGR, and zero padding",
          "[unit][cli][bmp]") {
  const auto width = GENERATE(1u, 2u, 3u, 4u);
  const uint8_t strides[] = {4, 8, 12, 12};
  const auto stride = strides[width - 1];
  const auto padding = stride - width * 3;
  frametap::ImageData image{{}, width, 2};
  const uint8_t top_rgba[] = {1, 21, 41, 255, 2, 22, 42, 0,
                              3, 23, 43, 200, 4, 24, 44, 100};
  const uint8_t bottom_rgba[] = {5, 25, 245, 1, 6, 26, 246, 2,
                                 7, 27, 247, 3, 8, 28, 248, 4};
  image.data.insert(image.data.end(), top_rgba, top_rgba + width * 4);
  image.data.insert(image.data.end(), bottom_rgba, bottom_rgba + width * 4);

  const auto pixel_size = static_cast<uint8_t>(2 * stride);
  const auto file_size = static_cast<uint8_t>(54 + pixel_size);
  std::vector<uint8_t> expected{
      'B', 'M', file_size, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0,
      40, 0, 0, 0, static_cast<uint8_t>(width), 0, 0, 0, 2, 0, 0, 0,
      1, 0, 24, 0, 0, 0, 0, 0, pixel_size, 0, 0, 0,
      0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  };
  const uint8_t bottom_bgr[] = {245, 25, 5, 246, 26, 6, 247, 27, 7, 248, 28, 8};
  const uint8_t top_bgr[] = {41, 21, 1, 42, 22, 2, 43, 23, 3, 44, 24, 4};
  expected.insert(expected.end(), bottom_bgr, bottom_bgr + width * 3);
  expected.insert(expected.end(), padding, 0);
  expected.insert(expected.end(), top_bgr, top_bgr + width * 3);
  expected.insert(expected.end(), padding, 0);

  std::ostringstream out;
  REQUIRE(cli::write_bmp(out, image));
  const auto bytes = out.str();
  CHECK(std::vector<uint8_t>(bytes.begin(), bytes.end()) == expected);
}

TEST_CASE("BMP rejects invalid dimensions and incomplete RGBA input",
          "[unit][cli][bmp]") {
  std::ostringstream out;
  CHECK_FALSE(cli::write_bmp(out, {{}, 0, 1}));
  CHECK_FALSE(cli::write_bmp(out, {{}, 1, 0}));
  CHECK_FALSE(cli::write_bmp(out, {{}, std::numeric_limits<size_t>::max(), 1}));
  CHECK_FALSE(cli::write_bmp(out, {{}, 65536, 65536}));
  CHECK_FALSE(cli::write_bmp(out, {{1, 2, 3, 4, 5, 6, 7}, 1, 2}));
  CHECK(out.str().empty());
}

TEST_CASE("BMP reports short writes in the header and pixel data",
          "[unit][cli][bmp]") {
  const frametap::ImageData image{{1, 2, 3, 4}, 1, 1};
  const auto capacity = GENERATE(53, 57);
  ShortWriteBuffer buffer(capacity);
  std::ostream out(&buffer);
  CHECK_FALSE(cli::write_bmp(out, image));
  CHECK(out.bad());
}

TEST_CASE("BMP reports a file open error", "[unit][cli][bmp]") {
  CHECK_FALSE(cli::save_bmp("", {{1, 2, 3, 4}, 1, 1}));
}

#ifdef __linux__
TEST_CASE("BMP reports a buffered file write error on close",
          "[unit][cli][bmp]") {
  if (!std::ifstream("/dev/full", std::ios::binary))
    SKIP("/dev/full is unavailable");
  CHECK_FALSE(cli::save_bmp("/dev/full", {{1, 2, 3, 4}, 1, 1}));
}
#endif

TEST_CASE("BMP encoding throughput", "[cli][bmp][.benchmark]") {
  constexpr size_t width = 1920;
  constexpr size_t height = 1080;
  const frametap::ImageData image{
      std::vector<uint8_t>(width * height * 4, 128), width, height};
  std::ostringstream out;
  REQUIRE(cli::write_bmp(out, image));

  BENCHMARK("1080p RGBA to 24-bit BMP in memory") {
    out.seekp(0);
    return cli::write_bmp(out, image);
  };
}
