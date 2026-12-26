#include "desktop_clock/render/layered_window.hpp"

#include <windows.h>

#include <cstring>

namespace desktop_clock::render {

bool apply_layered_window(HWND hwnd, const RenderSurface& surface, int screen_x, int screen_y,
                          std::uint8_t opacity) {
  const int width = surface.width();
  const int height = surface.height();
  if (width <= 0 || height <= 0 ||
      surface.pixels().size() < static_cast<std::size_t>(width) * height * 4) {
    return false;
  }

  HDC screen_dc = GetDC(nullptr);
  if (screen_dc == nullptr) {
    return false;
  }

  HDC memory_dc = nullptr;
  HBITMAP dib = nullptr;
  HGDIOBJ previous = nullptr;
  bool success = false;

  do {
    memory_dc = CreateCompatibleDC(screen_dc);
    if (memory_dc == nullptr) {
      break;
    }

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;  // top-down
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    dib = CreateDIBSection(screen_dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (dib == nullptr || bits == nullptr) {
      break;
    }

    previous = SelectObject(memory_dc, dib);
    if (previous == nullptr || previous == HGDI_ERROR) {
      break;
    }

    std::memcpy(bits, surface.pixels().data(),
                static_cast<std::size_t>(width) * height * 4);

    BLENDFUNCTION blend{};
    blend.BlendOp = AC_SRC_OVER;
    blend.BlendFlags = 0;
    blend.SourceConstantAlpha = opacity;
    blend.AlphaFormat = AC_SRC_ALPHA;

    POINT destination{screen_x, screen_y};
    POINT source{0, 0};
    SIZE size{width, height};

    success = UpdateLayeredWindow(hwnd, screen_dc, &destination, &size, memory_dc, &source, 0,
                                  &blend, ULW_ALPHA) != FALSE;
  } while (false);

  if (memory_dc != nullptr && previous != nullptr && previous != HGDI_ERROR) {
    SelectObject(memory_dc, previous);
  }
  if (dib != nullptr) {
    DeleteObject(dib);
  }
  if (memory_dc != nullptr) {
    DeleteDC(memory_dc);
  }
  ReleaseDC(nullptr, screen_dc);
  return success;
}

}  // namespace desktop_clock::render
