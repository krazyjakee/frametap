#if defined(__linux__) && !defined(__ANDROID__)
#include <catch2/catch_test_macros.hpp>

#include "platform/linux/wayland/wl_pixels.h"

#include <X11/Xlib.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>

using namespace frametap;

TEST_CASE("PipeWire crops before conversion and respects stride",
          "[unit][wayland]") {
  const uint8_t src[] = {
      1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 0, 0, 0, 0,
      13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 0, 0, 0, 0,
  };
  auto copy = [&](uint32_t format, Rect region) {
    return internal::wl_copy_region(src, 16, 3, 2, format, region);
  };
  auto image = copy(SPA_VIDEO_FORMAT_BGRA, {1, 0, 2, 2});
  CHECK(image.width == 2);
  CHECK(image.height == 2);
  CHECK(image.data == std::vector<uint8_t>{7, 6, 5, 8, 11, 10, 9, 12,
                                           19, 18, 17, 20, 23, 22, 21, 24});
  CHECK(copy(SPA_VIDEO_FORMAT_BGRx, {2, 1, 100, 100}).data ==
        std::vector<uint8_t>{23, 22, 21, 255});
  CHECK(copy(SPA_VIDEO_FORMAT_RGBx, {-1, 1, 2, 1}).data ==
        std::vector<uint8_t>{13, 14, 15, 255});
  CHECK(copy(SPA_VIDEO_FORMAT_RGBA, {0, -1, 1, 2}).data ==
        std::vector<uint8_t>{1, 2, 3, 4});
  CHECK(copy(SPA_VIDEO_FORMAT_RGBA, {}).data.size() == 24);
  CHECK(copy(SPA_VIDEO_FORMAT_RGBA, {3, 0, 1, 1}).data.empty());
}

TEST_CASE("X11 screenshots read fresh pixels and survive window resizing",
          "[integration][x11][screenshot]") {
  if (!std::getenv("DISPLAY") || std::getenv("WAYLAND_DISPLAY"))
    SKIP("Needs X11");

  std::unique_ptr<Display, decltype(&XCloseDisplay)> display(
      XOpenDisplay(nullptr), XCloseDisplay);
  auto *dpy = display.get();
  REQUIRE(dpy);
  const auto screen = DefaultScreen(dpy);
  const auto window = XCreateSimpleWindow(dpy, DefaultRootWindow(dpy), 0, 0,
                                          13, 9, 0, 0, BlackPixel(dpy, screen));
  XMapRaised(dpy, window);
  XSync(dpy, False);

  frametap::Window target;
  target.id = window;
  FrameTap tap(target);
  auto first = tap.screenshot();
  REQUIRE(first.data.size() == 13 * 9 * 4);
  CHECK(first.data[0] == 0);

  XSetWindowBackground(dpy, window, WhitePixel(dpy, screen));
  XClearWindow(dpy, window);
  XSync(dpy, False);
  auto next = tap.screenshot();
  REQUIRE(next.data.size() == first.data.size());
  CHECK(next.data[0] == 255);
  CHECK(first.data[0] == 0);

  XResizeWindow(dpy, window, 17, 11);
  XSync(dpy, False);
  auto resized = tap.screenshot();
  CHECK(resized.width == 17);
  CHECK(resized.height == 11);
  XDestroyWindow(dpy, window);
  XSync(dpy, False);
  CHECK_THROWS_AS(tap.screenshot(), CaptureError);
}

TEST_CASE("X11 one-off regions leave the running stream unchanged",
          "[integration][x11][screenshot]") {
  if (!std::getenv("DISPLAY") || std::getenv("WAYLAND_DISPLAY"))
    SKIP("Needs X11");

  FrameTap tap(Rect{0, 0, 21, 19});
  std::atomic<int> frames{0};
  std::atomic<bool> wrong_size{false};
  tap.on_frame([&](const Frame &frame) {
    if (frame.image.width != 21 || frame.image.height != 19)
      wrong_size = true;
    ++frames;
  });
  tap.start_async();
  const auto deadline = std::chrono::steady_clock::now() +
                        std::chrono::seconds(2);
  while (frames < 3 && std::chrono::steady_clock::now() < deadline) {
    auto image = tap.screenshot({3, 4, 13, 11});
    CHECK(image.width == 13);
    CHECK(image.height == 11);
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  tap.stop();
  CHECK(frames >= 3);
  CHECK_FALSE(wrong_size);
  CHECK(tap.screenshot().width == 21);
  tap.set_region({-1, -2, 20, 17});
  auto cropped = tap.screenshot();
  CHECK(cropped.width == 19);
  CHECK(cropped.height == 15);
}
#endif
