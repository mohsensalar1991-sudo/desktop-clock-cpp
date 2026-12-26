#pragma once

#include <windows.h>

#include <cstdint>

#include "desktop_clock/render/clock_renderer.hpp"

namespace desktop_clock::render {

// Presents a premultiplied BGRA frame on a layered window at physical screen
// coordinates with a 1..255 SourceConstantAlpha.
bool apply_layered_window(HWND hwnd, const RenderSurface& surface, int screen_x, int screen_y,
                          std::uint8_t opacity);

}  // namespace desktop_clock::render
