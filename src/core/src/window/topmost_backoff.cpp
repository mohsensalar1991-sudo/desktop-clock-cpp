#include "desktop_clock/core/window/topmost_backoff.hpp"

#include <algorithm>

namespace desktop_clock::core::window {

bool TopmostBackoff::should_attempt(std::intptr_t window, const IntRect& bounds,
                                    std::int64_t now_ms) {
  if (window == 0) {
    return false;
  }
  align(window, bounds, now_ms);
  return !backed_off_;
}

void TopmostBackoff::record_cover(std::intptr_t window, const IntRect& bounds,
                                  std::int64_t now_ms) {
  if (window == 0) {
    return;
  }
  align(window, bounds, now_ms);
  covers_.push_back(now_ms);
  if (static_cast<int>(covers_.size()) >= kCoversBeforeBackoff) {
    backed_off_ = true;
  }
}

void TopmostBackoff::reset() {
  window_ = 0;
  bounds_ = {};
  covers_.clear();
  backed_off_ = false;
}

void TopmostBackoff::align(std::intptr_t window, const IntRect& bounds, std::int64_t now_ms) {
  if (window != window_ || !(bounds == bounds_)) {
    reset();
    window_ = window;
    bounds_ = bounds;
  }
  covers_.erase(
      std::remove_if(covers_.begin(), covers_.end(),
                     [now_ms](std::int64_t covered) { return now_ms - covered > kCoverWindowMs; }),
      covers_.end());
}

}  // namespace desktop_clock::core::window
