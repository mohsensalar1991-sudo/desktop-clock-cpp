#pragma once

#include <cstdint>
#include <vector>

namespace desktop_clock::core::window {

struct IntRect {
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;

  bool operator==(const IntRect&) const = default;
};

// Back-off state for the topmost guard: a window that covers the clock three
// times within ten seconds is fighting the guard and is left alone until it
// closes, moves or the foreground changes.
class TopmostBackoff {
 public:
  static constexpr int kCoversBeforeBackoff = 3;
  static constexpr std::int64_t kCoverWindowMs = 10000;

  bool should_attempt(std::intptr_t window, const IntRect& bounds, std::int64_t now_ms);
  void record_cover(std::intptr_t window, const IntRect& bounds, std::int64_t now_ms);
  void reset();

  bool is_backed_off() const noexcept { return backed_off_; }
  std::intptr_t remembered_window() const noexcept { return window_; }
  const IntRect& remembered_bounds() const noexcept { return bounds_; }
  bool has_remembered_window() const noexcept { return window_ != 0; }

 private:
  void align(std::intptr_t window, const IntRect& bounds, std::int64_t now_ms);

  std::vector<std::int64_t> covers_;
  std::intptr_t window_ = 0;
  IntRect bounds_;
  bool backed_off_ = false;
};

}  // namespace desktop_clock::core::window
