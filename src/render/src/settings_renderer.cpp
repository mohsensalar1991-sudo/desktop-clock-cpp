#include "desktop_clock/render/settings_renderer.hpp"

#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace desktop_clock::render {
namespace {

using Microsoft::WRL::ComPtr;
namespace ui = desktop_clock::ui;

class ComScope {
 public:
  ComScope() {
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    initialized_ = SUCCEEDED(hr);
  }
  ~ComScope() {
    if (initialized_) {
      CoUninitialize();
    }
  }
  ComScope(const ComScope&) = delete;
  ComScope& operator=(const ComScope&) = delete;

 private:
  bool initialized_ = false;
};

std::wstring to_wide(std::string_view utf8) {
  if (utf8.empty()) {
    return {};
  }
  const int length =
      MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
  if (length <= 0) {
    return {};
  }
  std::wstring wide(static_cast<std::size_t>(length), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), length);
  return wide;
}

D2D1_COLOR_F d2d_color(std::uint32_t argb) {
  D2D1_COLOR_F color{};
  color.r = static_cast<float>((argb >> 16) & 0xFF) / 255.0f;
  color.g = static_cast<float>((argb >> 8) & 0xFF) / 255.0f;
  color.b = static_cast<float>(argb & 0xFF) / 255.0f;
  color.a = static_cast<float>((argb >> 24) & 0xFF) / 255.0f;
  return color;
}

D2D1_RECT_F d2d_rect(const ui::Rect& rect) {
  return D2D1::RectF(static_cast<float>(rect.x), static_cast<float>(rect.y),
                     static_cast<float>(rect.x + rect.width),
                     static_cast<float>(rect.y + rect.height));
}

DWRITE_TEXT_ALIGNMENT to_dwrite_alignment(ui::TextAlign align, bool rtl) {
  switch (align) {
    case ui::TextAlign::Center:
      return DWRITE_TEXT_ALIGNMENT_CENTER;
    case ui::TextAlign::Left:
      return rtl ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING;
    case ui::TextAlign::Right:
    default:
      return rtl ? DWRITE_TEXT_ALIGNMENT_LEADING : DWRITE_TEXT_ALIGNMENT_TRAILING;
  }
}

bool ascii_less_ignore_case(std::string_view left, std::string_view right) {
  const std::size_t count = std::min(left.size(), right.size());
  auto lower = [](char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
  };
  for (std::size_t i = 0; i < count; ++i) {
    const char l = lower(left[i]);
    const char r = lower(right[i]);
    if (l != r) {
      return l < r;
    }
  }
  return left.size() < right.size();
}

}  // namespace

struct SettingsRenderer::Impl {
  ComScope com_scope;
  ComPtr<ID2D1Factory> d2d_factory;
  ComPtr<IDWriteFactory> dwrite_factory;
  ComPtr<IWICImagingFactory> wic_factory;
  ComPtr<ID2D1StrokeStyle> round_stroke;
  ComPtr<ID2D1HwndRenderTarget> hwnd_target;
  HWND target_hwnd = nullptr;

  bool fonts_loaded = false;
  std::vector<std::string> installed_fonts;

  Impl() {
    ID2D1Factory* raw_d2d = nullptr;
    if (SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &raw_d2d))) {
      d2d_factory.Attach(raw_d2d);
    }
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(dwrite_factory.GetAddressOf())))) {
      dwrite_factory.Reset();
    }
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                __uuidof(IWICImagingFactory),
                                reinterpret_cast<void**>(wic_factory.GetAddressOf())))) {
      wic_factory.Reset();
    }
    if (d2d_factory.Get() != nullptr) {
      D2D1_STROKE_STYLE_PROPERTIES properties{};
      properties.startCap = D2D1_CAP_STYLE_ROUND;
      properties.endCap = D2D1_CAP_STYLE_ROUND;
      properties.dashCap = D2D1_CAP_STYLE_ROUND;
      properties.lineJoin = D2D1_LINE_JOIN_ROUND;
      properties.miterLimit = 10.0f;
      properties.dashStyle = D2D1_DASH_STYLE_SOLID;
      properties.dashOffset = 0.0f;
      d2d_factory->CreateStrokeStyle(properties, nullptr, 0, &round_stroke);
    }
  }

  ~Impl() {
    hwnd_target.Reset();
    round_stroke.Reset();
    d2d_factory.Reset();
    dwrite_factory.Reset();
    wic_factory.Reset();
  }

  bool ready() const {
    return d2d_factory.Get() != nullptr && dwrite_factory.Get() != nullptr &&
           wic_factory.Get() != nullptr;
  }

  ComPtr<IDWriteTextFormat> create_format(std::string_view family, float pixel_size, int weight,
                                          bool italic, ui::TextAlign align, bool rtl, bool wrap,
                                          bool ellipsis) const {
    ComPtr<IDWriteTextFormat> format;
    if (dwrite_factory.Get() == nullptr) {
      return format;
    }
    const std::wstring wide_family =
        to_wide(family.empty() ? std::string_view("Segoe UI") : family);
    const DWRITE_FONT_WEIGHT dwrite_weight =
        static_cast<DWRITE_FONT_WEIGHT>(std::clamp(weight, 1, 999));
    const DWRITE_FONT_STYLE dwrite_style =
        italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL;
    if (FAILED(dwrite_factory->CreateTextFormat(
            wide_family.c_str(), nullptr, dwrite_weight, dwrite_style, DWRITE_FONT_STRETCH_NORMAL,
            std::max(1.0f, pixel_size), L"en-us", &format))) {
      format.Reset();
      return format;
    }
    format->SetTextAlignment(to_dwrite_alignment(align, rtl));
    format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    format->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    format->SetReadingDirection(rtl ? DWRITE_READING_DIRECTION_RIGHT_TO_LEFT
                                    : DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
    if (ellipsis && !wrap) {
      DWRITE_TRIMMING trimming{};
      trimming.granularity = DWRITE_TRIMMING_GRANULARITY_CHARACTER;
      ComPtr<IDWriteInlineObject> sign;
      if (SUCCEEDED(dwrite_factory->CreateEllipsisTrimmingSign(format.Get(), &sign))) {
        format->SetTrimming(&trimming, sign.Get());
      }
    }
    return format;
  }

  ComPtr<IDWriteTextLayout> create_layout(const std::wstring& text, IDWriteTextFormat* format,
                                          float max_width) const {
    ComPtr<IDWriteTextLayout> layout;
    if (dwrite_factory.Get() == nullptr || format == nullptr) {
      return layout;
    }
    if (FAILED(dwrite_factory->CreateTextLayout(text.data(), static_cast<UINT32>(text.size()),
                                                format, std::max(1.0f, max_width), 100000.0f,
                                                &layout))) {
      layout.Reset();
    }
    return layout;
  }

  void ensure_fonts() {
    if (fonts_loaded) {
      return;
    }
    fonts_loaded = true;
    installed_fonts.clear();
    if (dwrite_factory.Get() == nullptr) {
      return;
    }
    ComPtr<IDWriteFontCollection> collection;
    if (FAILED(dwrite_factory->GetSystemFontCollection(&collection, FALSE)) ||
        collection.Get() == nullptr) {
      return;
    }
    const UINT32 count = collection->GetFontFamilyCount();
    for (UINT32 i = 0; i < count; ++i) {
      ComPtr<IDWriteFontFamily> family;
      if (FAILED(collection->GetFontFamily(i, &family)) || family.Get() == nullptr) {
        continue;
      }
      ComPtr<IDWriteLocalizedStrings> names;
      if (FAILED(family->GetFamilyNames(&names)) || names.Get() == nullptr) {
        continue;
      }
      UINT32 index = 0;
      BOOL exists = FALSE;
      if (FAILED(names->FindLocaleName(L"en-us", &index, &exists)) || !exists) {
        index = 0;
      }
      UINT32 length = 0;
      if (FAILED(names->GetStringLength(index, &length)) || length == 0 ||
          length > 512) {
        continue;
      }
      std::wstring name(static_cast<std::size_t>(length) + 1, L'\0');
      if (FAILED(names->GetString(index, name.data(), length + 1))) {
        continue;
      }
      name.resize(length);
      const int utf8_length = WideCharToMultiByte(CP_UTF8, 0, name.data(),
                                                  static_cast<int>(name.size()), nullptr, 0,
                                                  nullptr, nullptr);
      if (utf8_length <= 0) {
        continue;
      }
      std::string utf8(static_cast<std::size_t>(utf8_length), '\0');
      WideCharToMultiByte(CP_UTF8, 0, name.data(), static_cast<int>(name.size()), utf8.data(),
                          utf8_length, nullptr, nullptr);
      installed_fonts.push_back(std::move(utf8));
    }
    std::sort(installed_fonts.begin(), installed_fonts.end(), ascii_less_ignore_case);
    installed_fonts.erase(std::unique(installed_fonts.begin(), installed_fonts.end()),
                          installed_fonts.end());
    if (installed_fonts.empty()) {
      installed_fonts.push_back("Segoe UI");
    }
  }

  HRESULT draw_scene(ID2D1RenderTarget* target, const ui::Scene& scene, int dpi) const {
    if (target == nullptr) {
      return E_FAIL;
    }
    target->BeginDraw();
    target->SetTransform(D2D1::Matrix3x2F::Identity());
    target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    target->Clear(D2D1::ColorF(0, 0, 0, 0));

    bool clip_active = false;
    ui::Rect current_clip{};
    for (const ui::SceneCommand& command : scene.commands()) {
      const bool want_clip = command.clip_active && !command.clip.empty();
      if (want_clip != clip_active ||
          (want_clip && (command.clip.x != current_clip.x ||
                         command.clip.y != current_clip.y ||
                         command.clip.width != current_clip.width ||
                         command.clip.height != current_clip.height))) {
        if (clip_active) {
          target->PopAxisAlignedClip();
          clip_active = false;
        }
        if (want_clip) {
          target->PushAxisAlignedClip(d2d_rect(command.clip), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
          clip_active = true;
          current_clip = command.clip;
        }
      }

      switch (command.type) {
        case ui::SceneCommandType::FillRect: {
          if (command.rect.empty()) {
            break;
          }
          ComPtr<ID2D1SolidColorBrush> brush;
          target->CreateSolidColorBrush(d2d_color(command.color), &brush);
          if (brush.Get() != nullptr) {
            target->FillRectangle(d2d_rect(command.rect), brush.Get());
          }
          break;
        }
        case ui::SceneCommandType::FillRoundedRect: {
          if (command.rect.empty()) {
            break;
          }
          ComPtr<ID2D1SolidColorBrush> brush;
          target->CreateSolidColorBrush(d2d_color(command.color), &brush);
          if (brush.Get() == nullptr) {
            break;
          }
          const float max_radius =
              static_cast<float>(std::min(command.rect.width, command.rect.height)) / 2.0f;
          const float radius = std::min(command.radius, max_radius);
          if (radius <= 0.5f) {
            target->FillRectangle(d2d_rect(command.rect), brush.Get());
          } else {
            const D2D1_ROUNDED_RECT rounded{d2d_rect(command.rect), radius, radius};
            target->FillRoundedRectangle(&rounded, brush.Get());
          }
          break;
        }
        case ui::SceneCommandType::StrokeRoundedRect: {
          if (command.rect.empty()) {
            break;
          }
          const float width = std::max(1.0f, command.stroke_width);
          ComPtr<ID2D1SolidColorBrush> brush;
          target->CreateSolidColorBrush(d2d_color(command.color), &brush);
          if (brush.Get() == nullptr) {
            break;
          }
          const float inset = width / 2.0f;
          const float left = static_cast<float>(command.rect.x) + inset;
          const float top = static_cast<float>(command.rect.y) + inset;
          const float right = static_cast<float>(command.rect.right()) - inset;
          const float bottom = static_cast<float>(command.rect.bottom()) - inset;
          if (right <= left || bottom <= top) {
            break;
          }
          const float max_radius = std::min(right - left, bottom - top) / 2.0f;
          const float radius =
              std::min(std::max(1.0f, command.radius - inset), max_radius);
          if (radius <= 0.5f) {
            target->DrawRectangle(D2D1::RectF(left, top, right, bottom), brush.Get(), width);
          } else {
            const D2D1_ROUNDED_RECT rounded{D2D1::RectF(left, top, right, bottom), radius, radius};
            target->DrawRoundedRectangle(&rounded, brush.Get(), width);
          }
          break;
        }
        case ui::SceneCommandType::Text: {
          if (command.rect.empty() || command.text.empty()) {
            break;
          }
          const float pixel_size =
              static_cast<float>(command.font.size_dip * static_cast<double>(dpi) / 96.0);
          ComPtr<IDWriteTextFormat> format =
              create_format(command.font.family, pixel_size, command.font.weight,
                            command.font.italic, command.align, command.rtl, command.wrap,
                            command.ellipsis);
          if (format.Get() == nullptr) {
            break;
          }
          const std::wstring wide = to_wide(command.text);
          ComPtr<IDWriteTextLayout> layout =
              create_layout(wide, format.Get(), static_cast<float>(std::max(1, command.rect.width)));
          if (layout.Get() == nullptr) {
            break;
          }
          DWRITE_TEXT_METRICS metrics{};
          if (FAILED(layout->GetMetrics(&metrics))) {
            break;
          }
          float y = static_cast<float>(command.rect.y);
          if (command.valign == ui::TextVAlign::Center) {
            y += (static_cast<float>(command.rect.height) - metrics.height) / 2.0f;
          }
          ComPtr<ID2D1SolidColorBrush> brush;
          target->CreateSolidColorBrush(d2d_color(command.color), &brush);
          if (brush.Get() != nullptr) {
            target->DrawTextLayout(D2D1::Point2F(static_cast<float>(command.rect.x), y),
                                   layout.Get(), brush.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
          }
          break;
        }
        case ui::SceneCommandType::Polyline: {
          if (command.point_count < 2) {
            break;
          }
          ComPtr<ID2D1SolidColorBrush> brush;
          target->CreateSolidColorBrush(d2d_color(command.color), &brush);
          if (brush.Get() == nullptr) {
            break;
          }
          for (int i = 0; i + 1 < command.point_count; ++i) {
            target->DrawLine(
                D2D1::Point2F(command.points[i].x, command.points[i].y),
                D2D1::Point2F(command.points[i + 1].x, command.points[i + 1].y), brush.Get(),
                std::max(1.0f, command.stroke_width), round_stroke.Get());
          }
          break;
        }
        case ui::SceneCommandType::Image: {
          if (!command.image || command.image->width <= 0 || command.image->height <= 0 ||
              command.rect.empty()) {
            break;
          }
          const ui::SceneImage& image = *command.image;
          const std::size_t expected =
              static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height) * 4u;
          if (image.pixels.size() < expected) {
            break;
          }
          D2D1_BITMAP_PROPERTIES properties{};
          properties.pixelFormat =
              D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
          properties.dpiX = 96.0f;
          properties.dpiY = 96.0f;
          ComPtr<ID2D1Bitmap> bitmap;
          if (FAILED(target->CreateBitmap(
                  D2D1::SizeU(static_cast<UINT32>(image.width),
                              static_cast<UINT32>(image.height)),
                  image.pixels.data(), static_cast<UINT32>(image.width * 4), &properties,
                  &bitmap)) ||
              bitmap.Get() == nullptr) {
            break;
          }
          target->DrawBitmap(bitmap.Get(), d2d_rect(command.rect), 1.0f,
                             D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
          break;
        }
      }
    }

    if (clip_active) {
      target->PopAxisAlignedClip();
    }
    return target->EndDraw();
  }

  bool paint_png(const ui::Scene& scene, int width, int height, int dpi,
                 const std::filesystem::path& path) {
    if (!ready() || width <= 0 || height <= 0) {
      return false;
    }
    ComPtr<IWICBitmap> bitmap;
    if (FAILED(wic_factory->CreateBitmap(static_cast<UINT>(width), static_cast<UINT>(height),
                                         GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad,
                                         &bitmap))) {
      return false;
    }
    D2D1_RENDER_TARGET_PROPERTIES properties{};
    properties.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
    properties.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    properties.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    properties.dpiX = 96.0f;
    properties.dpiY = 96.0f;
    properties.usage = D2D1_RENDER_TARGET_USAGE_NONE;
    properties.minLevel = D2D1_FEATURE_LEVEL_DEFAULT;
    ComPtr<ID2D1RenderTarget> target;
    if (FAILED(d2d_factory->CreateWicBitmapRenderTarget(bitmap.Get(), properties, &target)) ||
        target.Get() == nullptr) {
      return false;
    }
    if (FAILED(draw_scene(target.Get(), scene, dpi))) {
      return false;
    }

    ComPtr<IWICBitmapLock> lock;
    if (FAILED(bitmap->Lock(nullptr, WICBitmapLockRead, &lock))) {
      return false;
    }
    UINT stride = 0;
    UINT buffer_size = 0;
    BYTE* data = nullptr;
    if (FAILED(lock->GetStride(&stride)) || FAILED(lock->GetDataPointer(&buffer_size, &data)) ||
        data == nullptr) {
      return false;
    }
    const std::size_t pixel_count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    std::vector<std::uint8_t> straight(pixel_count * 4, 0);
    for (int y = 0; y < height; ++y) {
      const BYTE* row = data + static_cast<std::size_t>(y) * stride;
      for (int x = 0; x < width; ++x) {
        const std::uint8_t b = row[x * 4 + 0];
        const std::uint8_t g = row[x * 4 + 1];
        const std::uint8_t r = row[x * 4 + 2];
        const std::uint8_t a = row[x * 4 + 3];
        auto unpremultiply = [a](std::uint8_t channel) -> std::uint8_t {
          if (a == 0) {
            return 0;
          }
          const int value = (static_cast<int>(channel) * 255 + static_cast<int>(a) / 2) /
                            static_cast<int>(a);
          return static_cast<std::uint8_t>(std::min(255, value));
        };
        const std::size_t index = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                                   static_cast<std::size_t>(x)) * 4;
        straight[index + 0] = unpremultiply(b);
        straight[index + 1] = unpremultiply(g);
        straight[index + 2] = unpremultiply(r);
        straight[index + 3] = a;
      }
    }

    ComPtr<IWICBitmap> straight_bitmap;
    if (FAILED(wic_factory->CreateBitmapFromMemory(
            static_cast<UINT>(width), static_cast<UINT>(height), GUID_WICPixelFormat32bppBGRA,
            static_cast<UINT>(width) * 4, static_cast<UINT>(straight.size()), straight.data(),
            &straight_bitmap))) {
      return false;
    }
    std::error_code ec;
    if (path.has_parent_path()) {
      std::filesystem::create_directories(path.parent_path(), ec);
    }
    ComPtr<IWICStream> stream;
    if (FAILED(wic_factory->CreateStream(&stream))) {
      return false;
    }
    if (FAILED(stream->InitializeFromFilename(path.wstring().c_str(), GENERIC_WRITE))) {
      return false;
    }
    ComPtr<IWICBitmapEncoder> encoder;
    if (FAILED(wic_factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder))) {
      return false;
    }
    if (FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache))) {
      return false;
    }
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> property_bag;
    if (FAILED(encoder->CreateNewFrame(&frame, &property_bag))) {
      return false;
    }
    if (FAILED(frame->Initialize(property_bag.Get()))) {
      return false;
    }
    if (FAILED(frame->SetSize(static_cast<UINT>(width), static_cast<UINT>(height)))) {
      return false;
    }
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(frame->SetPixelFormat(&format))) {
      return false;
    }
    if (FAILED(frame->WriteSource(straight_bitmap.Get(), nullptr))) {
      return false;
    }
    if (FAILED(frame->Commit())) {
      return false;
    }
    return SUCCEEDED(encoder->Commit());
  }
};

SettingsRenderer::SettingsRenderer() : impl_(std::make_unique<Impl>()) {}
SettingsRenderer::~SettingsRenderer() = default;

bool SettingsRenderer::ready() const {
  return impl_ && impl_->ready();
}

ui::TextMetrics SettingsRenderer::measure(std::string_view text, const ui::FontStyle& font,
                                          int dpi, int max_width, bool wrap) {
  ui::TextMetrics result;
  if (!impl_ || !impl_->ready()) {
    return result;
  }
  const float pixel_size =
      static_cast<float>(font.size_dip * static_cast<double>(dpi) / 96.0);
  ComPtr<IDWriteTextFormat> format = impl_->create_format(
      font.family, pixel_size, font.weight, font.italic, ui::TextAlign::Left, false, wrap, false);
  if (format.Get() == nullptr) {
    return result;
  }
  const std::wstring wide = to_wide(text);
  const std::wstring sample = wide.empty() ? std::wstring(L" ") : wide;
  ComPtr<IDWriteTextLayout> layout =
      impl_->create_layout(sample, format.Get(),
                           wrap && max_width > 0 ? static_cast<float>(max_width) : 100000.0f);
  if (layout.Get() == nullptr) {
    return result;
  }
  DWRITE_TEXT_METRICS metrics{};
  if (FAILED(layout->GetMetrics(&metrics))) {
    return result;
  }
  result.width = static_cast<int>(std::ceil(metrics.width));
  result.height = std::max(1, static_cast<int>(std::ceil(metrics.height)));
  if (wide.empty()) {
    result.width = 0;
  }
  return result;
}

bool SettingsRenderer::paint_to_window(const ui::Scene& scene, HWND window, int dpi) {
  if (!impl_ || !impl_->ready() || window == nullptr) {
    return false;
  }
  RECT client{};
  if (GetClientRect(window, &client) == FALSE) {
    return false;
  }
  const int width = client.right - client.left;
  const int height = client.bottom - client.top;
  if (width <= 0 || height <= 0) {
    return true;
  }
  if (impl_->hwnd_target.Get() == nullptr || impl_->target_hwnd != window) {
    D2D1_RENDER_TARGET_PROPERTIES properties{};
    properties.dpiX = 96.0f;
    properties.dpiY = 96.0f;
    properties.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    properties.pixelFormat.alphaMode = D2D1_ALPHA_MODE_IGNORE;
    properties.usage = D2D1_RENDER_TARGET_USAGE_NONE;
    properties.minLevel = D2D1_FEATURE_LEVEL_DEFAULT;
    D2D1_HWND_RENDER_TARGET_PROPERTIES hwnd_properties{};
    hwnd_properties.hwnd = window;
    hwnd_properties.pixelSize = D2D1::SizeU(static_cast<UINT32>(width), static_cast<UINT32>(height));
    hwnd_properties.presentOptions = D2D1_PRESENT_OPTIONS_NONE;
    ComPtr<ID2D1HwndRenderTarget> target;
    if (FAILED(impl_->d2d_factory->CreateHwndRenderTarget(properties, hwnd_properties, &target)) ||
        target.Get() == nullptr) {
      return false;
    }
    impl_->hwnd_target = target;
    impl_->target_hwnd = window;
  } else {
    const D2D1_SIZE_U size = impl_->hwnd_target->GetPixelSize();
    if (static_cast<int>(size.width) != width || static_cast<int>(size.height) != height) {
      if (FAILED(impl_->hwnd_target->Resize(
              D2D1::SizeU(static_cast<UINT32>(width), static_cast<UINT32>(height))))) {
        impl_->hwnd_target.Reset();
        impl_->target_hwnd = nullptr;
        return false;
      }
    }
  }
  const HRESULT hr = impl_->draw_scene(impl_->hwnd_target.Get(), scene, dpi);
  if (FAILED(hr)) {
    impl_->hwnd_target.Reset();
    impl_->target_hwnd = nullptr;
    return false;
  }
  return true;
}

bool SettingsRenderer::paint_to_png(const ui::Scene& scene, int width, int height, int dpi,
                                    const std::filesystem::path& path) {
  return impl_ && impl_->paint_png(scene, width, height, dpi, path);
}

std::vector<std::string> SettingsRenderer::installed_families() {
  if (!impl_) {
    return {};
  }
  impl_->ensure_fonts();
  return impl_->installed_fonts;
}

}  // namespace desktop_clock::render
