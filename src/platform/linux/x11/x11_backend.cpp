#include "x11_backend.h"
#include "x11_error.h"

#include <X11/Xutil.h>

#include <chrono>
#include <mutex>

namespace frametap::internal {

// ---------------------------------------------------------------------------
// Construction / destruction
// ---------------------------------------------------------------------------

X11Backend::X11Backend() { open_display(); }

X11Backend::X11Backend(Rect region) : region_(region) { open_display(); }

X11Backend::X11Backend(frametap::Monitor monitor) {
  region_ = {static_cast<double>(monitor.x), static_cast<double>(monitor.y),
             static_cast<double>(monitor.width),
             static_cast<double>(monitor.height)};
  open_display();
}

X11Backend::X11Backend(frametap::Window window) : capture_window_(true) {
  target_ = static_cast<::Window>(window.id);
  open_display();
}

X11Backend::~X11Backend() {
  stop();
  cleanup_shm();
  if (display_)
    XCloseDisplay(display_);
}

// ---------------------------------------------------------------------------
// Display / SHM setup
// ---------------------------------------------------------------------------

void X11Backend::open_display() {
  validate_region(region_);
  x11_err::install();

  display_ = XOpenDisplay(nullptr);
  if (!display_)
    throw CaptureError(
        "Failed to open X11 display. Check that $DISPLAY is set correctly "
        "and X11 authorization (xauth) allows connections.");

  if (!capture_window_)
    target_ = DefaultRootWindow(display_);

  use_shm_ = XShmQueryExtension(display_);
  // Subscribe before reading the initial geometry so we cannot miss a resize.
  XSelectInput(display_, target_, StructureNotifyMask);
  if (!XGetWindowAttributes(display_, target_, &attrs_)) {
    XCloseDisplay(display_);
    throw CaptureError("Failed to get X11 window attributes");
  }
}

void X11Backend::init_shm(int width, int height) {
  if (!use_shm_ || (shm_image_ && shm_image_->width == width &&
                    shm_image_->height == height))
    return;
  cleanup_shm();

  shm_image_ = XShmCreateImage(
      display_, attrs_.visual, static_cast<unsigned>(attrs_.depth), ZPixmap,
      nullptr, &shm_info_, width, height);
  if (!shm_image_) {
    use_shm_ = false;
    return;
  }

  shm_info_.shmid = shmget(
      IPC_PRIVATE,
      static_cast<size_t>(shm_image_->bytes_per_line) * height,
      IPC_CREAT | 0600);
  if (shm_info_.shmid < 0) {
    XDestroyImage(shm_image_);
    shm_image_ = nullptr;
    use_shm_ = false;
    return;
  }

  // M3: shmat() returns (void*)-1 on failure, not nullptr
  void *shm_addr = shmat(shm_info_.shmid, nullptr, 0);
  if (shm_addr == reinterpret_cast<void *>(-1)) {
    shmctl(shm_info_.shmid, IPC_RMID, nullptr);
    XDestroyImage(shm_image_);
    shm_image_ = nullptr;
    use_shm_ = false;
    return;
  }
  shm_info_.shmaddr = shm_image_->data = static_cast<char *>(shm_addr);
  shm_info_.readOnly = False;

  x11_err::g_code = 0;
  bool attached = XShmAttach(display_, &shm_info_);
  XSync(display_, False);
  shmctl(shm_info_.shmid, IPC_RMID, nullptr);

  shm_attached_ = attached && x11_err::g_code == 0;
  if (!shm_attached_) {
    use_shm_ = false;
    cleanup_shm();
  }
}

void X11Backend::cleanup_shm() {
  if (!shm_image_)
    return;

  if (shm_attached_)
    XShmDetach(display_, &shm_info_);
  shm_image_->data = nullptr;
  XDestroyImage(shm_image_);
  shmdt(shm_info_.shmaddr);

  shm_image_ = nullptr;
  shm_attached_ = false;
}

// ---------------------------------------------------------------------------
// Streaming
// ---------------------------------------------------------------------------

void X11Backend::start(FrameCallback cb) {
  callback_ = std::move(cb);
  capture_thread_ = std::jthread([this](std::stop_token token) {
    capture_loop(token);
  });
}

void X11Backend::stop() {
  if (capture_thread_.joinable()) {
    capture_thread_.request_stop();
    capture_thread_.join();
  }
}

void X11Backend::pause() { paused_.store(true); }

void X11Backend::resume() { paused_.store(false); }

bool X11Backend::is_paused() const { return paused_.load(); }

void X11Backend::set_region(Rect region) {
  std::lock_guard lock(state_mutex_);
  validate_region(region);
  region_ = region;
}

void X11Backend::capture_loop(std::stop_token token) {
  using clock = std::chrono::steady_clock;
  constexpr auto interval = std::chrono::milliseconds(16); // ~60 fps

  Frame frame; // Reuse the pixel buffer between synchronous callbacks.
  auto last_time = clock::now();

  while (!token.stop_requested()) {
    if (paused_.load()) {
      std::this_thread::sleep_for(interval);
      last_time = clock::now();
      continue;
    }

    const auto start = clock::now();
    bool captured;
    {
      std::lock_guard lock(state_mutex_);
      captured = read_image(capture_area(region_), frame.image);
    }
    if (!captured) {
      std::this_thread::sleep_for(interval);
      continue;
    }

    auto now = clock::now();
    frame.duration_ms =
        std::chrono::duration<double, std::milli>(now - last_time).count();
    last_time = now;

    callback_(frame);

    // Include capture and conversion time in the frame budget.
    std::this_thread::sleep_until(start + interval);
  }
}

} // namespace frametap::internal
