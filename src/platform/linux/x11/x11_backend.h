#pragma once

#include "../../../backend.h"
#include "../capture_area.h"

#include <X11/Xlib.h>
#include <X11/extensions/XShm.h>
#include <sys/shm.h>

#include <atomic>
#include <mutex>
#include <thread>

namespace frametap::internal {

class X11Backend : public Backend {
public:
  X11Backend();
  explicit X11Backend(Rect region);
  explicit X11Backend(frametap::Monitor monitor);
  explicit X11Backend(frametap::Window window);
  ~X11Backend() override;

  ImageData screenshot(Rect region) override;
  void start(FrameCallback cb) override;
  void stop() override;
  void pause() override;
  void resume() override;
  bool is_paused() const override;
  void set_region(Rect region) override;

private:
  void open_display();
  void validate_region(Rect region) const;
  CaptureArea capture_area(Rect region);
  void init_shm(int width, int height);
  void cleanup_shm();
  // Caller holds state_mutex_ through the read and pixel conversion.
  bool read_image(CaptureArea area, ImageData &result);
  void capture_loop(std::stop_token token);

  Display *display_ = nullptr;
  ::Window target_ = 0;
  bool capture_window_ = false;

  Rect region_{};
  XWindowAttributes attrs_{};

  XShmSegmentInfo shm_info_{};
  XImage *shm_image_ = nullptr;
  bool shm_attached_ = false;
  bool use_shm_ = false;

  FrameCallback callback_;
  std::jthread capture_thread_;
  std::atomic<bool> paused_{false};

  // Serializes screenshots, stream reads and region changes on this display.
  std::mutex state_mutex_;
};

// Enumeration helpers
std::vector<frametap::Monitor> x11_enumerate_monitors();
std::vector<frametap::Window> x11_enumerate_windows();

} // namespace frametap::internal
