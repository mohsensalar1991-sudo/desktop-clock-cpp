#include "desktop_clock/render/clock_renderer.hpp"

#include <windows.h>
#include <objbase.h>
#include <wincodec.h>
#include <dxgiformat.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "desktop_clock/core/formatting/clock_samples.hpp"
#include "desktop_clock/core/formatting/clock_text_formatter.hpp"
#include "desktop_clock/core/formatting/numeral_converter.hpp"
#include "desktop_clock/core/settings/analog_settings.hpp"
#include "desktop_clock/core/settings/color_util.hpp"

namespace desktop_clock::render {
namespace {

using Microsoft::WRL::ComPtr;
namespace formatting = core::formatting;
namespace settings = core::settings;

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

int round_half_even(double value) {
  return static_cast<int>(std::nearbyint(value));
}

int clamp_int(int value, int minimum, int maximum) {
  return std::max(minimum, std::min(value, maximum));
}

std::wstring to_wide(std::string_view utf8) {
  if (utf8.empty()) {
    return {};
  }
  const int length = MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
                                         static_cast<int>(utf8.size()), nullptr, 0);
  if (length <= 0) {
    return {};
  }
  std::wstring wide(static_cast<std::size_t>(length), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(),
                      length);
  return wide;
}

std::string to_utf8(std::wstring_view wide) {
  if (wide.empty()) {
    return {};
  }
  const int length = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
                                         nullptr, 0, nullptr, nullptr);
  if (length <= 0) {
    return {};
  }
  std::string utf8(static_cast<std::size_t>(length), '\0');
  WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), utf8.data(),
                      length, nullptr, nullptr);
  return utf8;
}

std::string format_fixed_number(double value, int decimals) {
  char buffer[64] = {};
  std::snprintf(buffer, sizeof(buffer), "%.*f", decimals, value);
  std::string text = buffer;
  const std::size_t dot = text.find('.');
  if (dot != std::string::npos) {
    while (!text.empty() && text.back() == '0') {
      text.pop_back();
    }
    if (!text.empty() && text.back() == '.') {
      text.pop_back();
    }
  }
  if (text == "-0") {
    text = "0";
  }
  return text;
}

bool ascii_equals_ignore_case(std::string_view left, std::string_view right) {
  if (left.size() != right.size()) {
    return false;
  }
  auto lower = [](char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
  };
  for (std::size_t i = 0; i < left.size(); ++i) {
    if (lower(left[i]) != lower(right[i])) {
      return false;
    }
  }
  return true;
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

D2D1_COLOR_F d2d_color(std::uint32_t argb) {
  D2D1_COLOR_F color{};
  color.r = static_cast<float>((argb >> 16) & 0xFF) / 255.0f;
  color.g = static_cast<float>((argb >> 8) & 0xFF) / 255.0f;
  color.b = static_cast<float>(argb & 0xFF) / 255.0f;
  color.a = static_cast<float>((argb >> 24) & 0xFF) / 255.0f;
  return color;
}

std::uint32_t argb_from_rgb_alpha(std::uint32_t rgb, int alpha) {
  return (static_cast<std::uint32_t>(clamp_int(alpha, 0, 255)) << 24) | (rgb & 0x00FFFFFFu);
}

struct RoundedShape {
  D2D1_RECT_F rect{};
  D2D1_ROUNDED_RECT rounded{};
  bool use_rounded = false;
};

RoundedShape make_rounded_shape(const Rect& bounds, int radius) {
  RoundedShape shape;
  const float left = static_cast<float>(bounds.x);
  const float top = static_cast<float>(bounds.y);
  const float right = static_cast<float>(bounds.x + bounds.width);
  const float bottom = static_cast<float>(bounds.y + bounds.height);
  shape.rect = D2D1::RectF(left, top, right, bottom);

  const int diameter =
      std::max(1, std::min(radius * 2, std::min(bounds.width, bounds.height)));
  if (diameter <= 2) {
    shape.use_rounded = false;
  } else {
    shape.use_rounded = true;
    shape.rounded.rect = shape.rect;
    shape.rounded.radiusX = static_cast<float>(diameter) / 2.0f;
    shape.rounded.radiusY = shape.rounded.radiusX;
  }
  return shape;
}

void fill_shape(ID2D1RenderTarget* target, const RoundedShape& shape, ID2D1Brush* brush) {
  if (shape.use_rounded) {
    target->FillRoundedRectangle(&shape.rounded, brush);
  } else {
    target->FillRectangle(&shape.rect, brush);
  }
}

void stroke_shape(ID2D1RenderTarget* target, const RoundedShape& shape, ID2D1Brush* brush,
                  float stroke_width) {
  if (shape.use_rounded) {
    target->DrawRoundedRectangle(&shape.rounded, brush, stroke_width);
  } else {
    target->DrawRectangle(&shape.rect, brush, stroke_width);
  }
}

DWRITE_TEXT_ALIGNMENT to_dwrite_alignment(settings::TextAlignment alignment) {
  switch (alignment) {
    case settings::TextAlignment::Left:
      return DWRITE_TEXT_ALIGNMENT_LEADING;
    case settings::TextAlignment::Right:
      return DWRITE_TEXT_ALIGNMENT_TRAILING;
    default:
      return DWRITE_TEXT_ALIGNMENT_CENTER;
  }
}

struct FontSpec {
  std::string family;
  int pixel_size = 12;
  int weight = 400;
  bool italic = false;
  bool strikeout = false;
};

FontSpec font_spec_from_settings(const std::string& family, double size_dip, int weight,
                                 float scale, bool italic = false, bool strikeout = false) {
  FontSpec spec;
  spec.family = family;
  spec.pixel_size = std::max(6, round_half_even(size_dip * static_cast<double>(scale)));
  spec.weight = std::clamp(weight, 1, 999);
  spec.italic = italic;
  spec.strikeout = strikeout;
  return spec;
}

struct MeasuredLine {
  WidgetLine line;
  float width = 0.0f;
  float height = 0.0f;
};

struct TextSize {
  float width = 0.0f;
  float height = 0.0f;
};

}  // namespace

struct RenderSurface::Impl {
  ComPtr<IWICBitmap> bitmap;
  ComPtr<ID2D1RenderTarget> target;
  int width = 0;
  int height = 0;
  std::vector<std::uint8_t> pixels;
};

RenderSurface::RenderSurface() : impl_(std::make_unique<Impl>()) {}
RenderSurface::~RenderSurface() = default;
RenderSurface::RenderSurface(RenderSurface&&) noexcept = default;
RenderSurface& RenderSurface::operator=(RenderSurface&&) noexcept = default;

int RenderSurface::width() const noexcept {
  return impl_ ? impl_->width : 0;
}

int RenderSurface::height() const noexcept {
  return impl_ ? impl_->height : 0;
}

const std::vector<std::uint8_t>& RenderSurface::pixels() const noexcept {
  static const std::vector<std::uint8_t> empty;
  return impl_ ? impl_->pixels : empty;
}

bool RenderSurface::save_png(const std::filesystem::path& path) const {
  if (!impl_ || impl_->width <= 0 || impl_->height <= 0 ||
      impl_->pixels.size() < static_cast<std::size_t>(impl_->width) * impl_->height * 4) {
    return false;
  }

  ComScope com_scope;

  ComPtr<IWICImagingFactory> factory;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                              __uuidof(IWICImagingFactory),
                              reinterpret_cast<void**>(factory.GetAddressOf())))) {
    return false;
  }

  const int width = impl_->width;
  const int height = impl_->height;
  const std::size_t pixel_count = static_cast<std::size_t>(width) * height;
  std::vector<std::uint8_t> straight(pixel_count * 4, 0);
  for (std::size_t i = 0; i < pixel_count; ++i) {
    const std::uint8_t b = impl_->pixels[i * 4 + 0];
    const std::uint8_t g = impl_->pixels[i * 4 + 1];
    const std::uint8_t r = impl_->pixels[i * 4 + 2];
    const std::uint8_t a = impl_->pixels[i * 4 + 3];
    auto unpremultiply = [a](std::uint8_t channel) -> std::uint8_t {
      if (a == 0) {
        return 0;
      }
      const int value = (static_cast<int>(channel) * 255 + static_cast<int>(a) / 2) /
                        static_cast<int>(a);
      return static_cast<std::uint8_t>(std::min(255, value));
    };
    straight[i * 4 + 0] = unpremultiply(b);
    straight[i * 4 + 1] = unpremultiply(g);
    straight[i * 4 + 2] = unpremultiply(r);
    straight[i * 4 + 3] = a;
  }

  ComPtr<IWICBitmap> bitmap;
  const UINT stride = static_cast<UINT>(width) * 4;
  if (FAILED(factory->CreateBitmapFromMemory(
          static_cast<UINT>(width), static_cast<UINT>(height), GUID_WICPixelFormat32bppBGRA,
          stride, static_cast<UINT>(straight.size()), straight.data(), &bitmap))) {
    return false;
  }

  std::error_code ec;
  if (path.has_parent_path()) {
    std::filesystem::create_directories(path.parent_path(), ec);
  }

  ComPtr<IWICStream> stream;
  if (FAILED(factory->CreateStream(&stream))) {
    return false;
  }
  if (FAILED(stream->InitializeFromFilename(path.wstring().c_str(), GENERIC_WRITE))) {
    return false;
  }

  ComPtr<IWICBitmapEncoder> encoder;
  if (FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder))) {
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
  if (FAILED(frame->WriteSource(bitmap.Get(), nullptr))) {
    return false;
  }
  if (FAILED(frame->Commit())) {
    return false;
  }
  return SUCCEEDED(encoder->Commit());
}

struct ClockRenderer::Impl {
  ComScope com_scope_;

  Impl() {
    ID2D1Factory* raw_d2d = nullptr;
    if (SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &raw_d2d))) {
      d2d_factory.Attach(raw_d2d);
      D2D1_STROKE_STYLE_PROPERTIES stroke{};
      stroke.startCap = D2D1_CAP_STYLE_ROUND;
      stroke.endCap = D2D1_CAP_STYLE_ROUND;
      stroke.dashCap = D2D1_CAP_STYLE_ROUND;
      stroke.lineJoin = D2D1_LINE_JOIN_ROUND;
      stroke.miterLimit = 10.0f;
      stroke.dashStyle = D2D1_DASH_STYLE_SOLID;
      stroke.dashOffset = 0.0f;
      d2d_factory->CreateStrokeStyle(stroke, nullptr, 0, &round_stroke);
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
  }

  ~Impl() {
    round_stroke.Reset();
    d2d_factory.Reset();
    dwrite_factory.Reset();
    wic_factory.Reset();
  }

  bool ready() const {
    return d2d_factory.Get() != nullptr && dwrite_factory.Get() != nullptr &&
           wic_factory.Get() != nullptr;
  }

  void ensure_fonts() {
    if (fonts_loaded) {
      return;
    }
    fonts_loaded = true;
    installed_families.clear();
    if (!dwrite_factory.Get()) {
      installed_families.push_back("Segoe UI");
      return;
    }
    ComPtr<IDWriteFontCollection> collection;
    if (FAILED(dwrite_factory->GetSystemFontCollection(&collection, FALSE))) {
      installed_families.push_back("Segoe UI");
      return;
    }
    const UINT32 count = collection->GetFontFamilyCount();
    installed_families.reserve(count);
    for (UINT32 i = 0; i < count; ++i) {
      ComPtr<IDWriteFontFamily> family;
      if (FAILED(collection->GetFontFamily(i, &family))) {
        continue;
      }
      ComPtr<IDWriteLocalizedStrings> names;
      if (FAILED(family->GetFamilyNames(&names))) {
        continue;
      }
      UINT32 index = 0;
      BOOL exists = FALSE;
      if (FAILED(names->FindLocaleName(L"en-us", &index, &exists)) || !exists) {
        index = 0;
      }
      UINT32 length = 0;
      if (FAILED(names->GetStringLength(index, &length))) {
        continue;
      }
      std::wstring name(length + 1, L'\0');
      if (FAILED(names->GetString(index, name.data(), length + 1))) {
        continue;
      }
      name.resize(length);
      const std::string utf8 = to_utf8(name);
      if (!utf8.empty()) {
        installed_families.push_back(utf8);
      }
    }
    if (installed_families.empty()) {
      installed_families.push_back("Segoe UI");
    }
    std::sort(installed_families.begin(), installed_families.end(),
              [](const std::string& left, const std::string& right) {
                return ascii_less_ignore_case(left, right);
              });
  }

  bool has_installed(std::string_view family) {
    ensure_fonts();
    for (const std::string& installed : installed_families) {
      if (ascii_equals_ignore_case(installed, family)) {
        return true;
      }
    }
    return false;
  }

  std::string resolve_family_internal(const std::string& requested) {
    const std::string_view trimmed = trim_view(requested);
    if (trimmed.empty()) {
      return "Segoe UI";
    }
    ensure_fonts();
    const std::string requested_string(trimmed);
    if (has_installed(requested_string)) {
      return requested_string;
    }
    if (has_installed("Segoe UI")) {
      return "Segoe UI";
    }
    return installed_families.empty() ? "Segoe UI" : installed_families.front();
  }

  static std::string_view trim_view(std::string_view text) {
    auto space = [](char c) {
      return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
    };
    std::size_t start = 0;
    std::size_t end = text.size();
    while (start < end && space(text[start])) {
      ++start;
    }
    while (end > start && space(text[end - 1])) {
      --end;
    }
    return text.substr(start, end - start);
  }

  ComPtr<IDWriteTextFormat> create_text_format(const FontSpec& font,
                                               settings::TextAlignment alignment,
                                               bool right_to_left) const {
    ComPtr<IDWriteTextFormat> format;
    if (!dwrite_factory.Get()) {
      return format;
    }
    const std::wstring family = to_wide(font.family.empty() ? "Segoe UI" : font.family);
    const DWRITE_FONT_WEIGHT weight =
        static_cast<DWRITE_FONT_WEIGHT>(std::clamp(font.weight, 1, 999));
    const DWRITE_FONT_STYLE style =
        font.italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL;
    if (FAILED(dwrite_factory->CreateTextFormat(
            family.c_str(), nullptr, weight, style, DWRITE_FONT_STRETCH_NORMAL,
            static_cast<float>(font.pixel_size), L"en-us", &format))) {
      format.Reset();
      return format;
    }
    format->SetTextAlignment(to_dwrite_alignment(alignment));
    format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    format->SetReadingDirection(right_to_left ? DWRITE_READING_DIRECTION_RIGHT_TO_LEFT
                                              : DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
    return format;
  }

  TextSize measure_text(const std::wstring& text, IDWriteTextFormat* format) const {
    TextSize size;
    if (!dwrite_factory.Get() || format == nullptr || text.empty()) {
      return size;
    }
    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dwrite_factory->CreateTextLayout(text.data(), static_cast<UINT32>(text.size()),
                                                format, 100000.0f, 100000.0f, &layout))) {
      return size;
    }
    DWRITE_TEXT_METRICS metrics{};
    if (FAILED(layout->GetMetrics(&metrics))) {
      return size;
    }
    size.width = metrics.width;
    size.height = metrics.height;
    return size;
  }

  ComPtr<IDWriteTextLayout> create_layout(const std::wstring& text, IDWriteTextFormat* format,
                                          float max_width, float max_height,
                                          bool strikeout) const {
    ComPtr<IDWriteTextLayout> layout;
    if (!dwrite_factory.Get() || format == nullptr) {
      return layout;
    }
    if (FAILED(dwrite_factory->CreateTextLayout(text.data(), static_cast<UINT32>(text.size()),
                                                format, max_width, max_height, &layout))) {
      layout.Reset();
      return layout;
    }
    if (strikeout && !text.empty()) {
      DWRITE_TEXT_RANGE range{0, static_cast<UINT32>(text.size())};
      layout->SetStrikethrough(TRUE, range);
    }
    return layout;
  }

  TextSize measure_font_text(const std::string& text, const FontSpec& font,
                             settings::TextAlignment alignment, bool right_to_left) const {
    ComPtr<IDWriteTextFormat> format = create_text_format(font, alignment, right_to_left);
    if (format.Get() == nullptr) {
      return {};
    }
    return measure_text(to_wide(text), format.Get());
  }

  std::string widest_digit(formatting::NumeralSystem system, const FontSpec& font) const {
    const auto digits = formatting::sample_digits(system);
    std::string widest = digits[0];
    float widest_width = -1.0f;
    for (const std::string& digit : digits) {
      const TextSize size =
          measure_font_text(digit, font, settings::TextAlignment::Center, false);
      if (size.width > widest_width) {
        widest_width = size.width;
        widest = digit;
      }
    }
    return widest;
  }

  TextSize measure_widest(const std::vector<std::string>& samples, const FontSpec& font,
                          settings::TextAlignment alignment, bool right_to_left) const {
    ComPtr<IDWriteTextFormat> format = create_text_format(font, alignment, right_to_left);
    if (format.Get() == nullptr) {
      return {};
    }
    TextSize result;
    for (const std::string& sample : samples) {
      const TextSize size = measure_text(to_wide(sample), format.Get());
      result.width = std::max(result.width, size.width);
      result.height = std::max(result.height, size.height);
    }
    return result;
  }

  std::string fixed_key(const settings::AppSettings& value, float scale, int gap) const {
    auto boolean = [](bool flag) { return flag ? '1' : '0'; };
    std::string key;
    key.reserve(256);
    key += boolean(value.clock.show_clock);
    key += '|';
    key += boolean(value.clock.use_24_hour);
    key += '|';
    key += boolean(value.clock.show_seconds);
    key += '|';
    key += std::to_string(static_cast<int>(value.clock.numerals));
    key += '|';
    key += std::to_string(static_cast<int>(value.clock.designator));
    key += '|';
    key += value.clock.font_family;
    key += '|';
    key += format_fixed_number(value.clock.font_size, 2);
    key += '|';
    key += std::to_string(value.clock.font_weight);
    key += '|';
    key += boolean(value.clock.italic);
    key += '|';
    key += boolean(value.clock.strikeout);
    key += '|';
    key += std::to_string(static_cast<int>(value.clock.alignment));
    key += '|';
    key += boolean(value.dates.persian.visible);
    key += '|';
    key += std::to_string(static_cast<int>(value.dates.persian.format));
    key += '|';
    key += std::to_string(static_cast<int>(value.dates.persian.numerals));
    key += '|';
    key += value.dates.persian.font_family;
    key += '|';
    key += format_fixed_number(value.dates.persian.font_size, 2);
    key += '|';
    key += std::to_string(value.dates.persian.font_weight);
    key += '|';
    key += boolean(value.dates.gregorian.visible);
    key += '|';
    key += std::to_string(static_cast<int>(value.dates.gregorian.format));
    key += '|';
    key += std::to_string(static_cast<int>(value.dates.gregorian.numerals));
    key += '|';
    key += value.dates.gregorian.font_family;
    key += '|';
    key += format_fixed_number(value.dates.gregorian.font_size, 2);
    key += '|';
    key += std::to_string(value.dates.gregorian.font_weight);
    key += '|';
    key += std::to_string(static_cast<int>(value.dates.order));
    key += '|';
    key += format_fixed_number(static_cast<double>(scale), 3);
    key += '|';
    key += std::to_string(gap);
    return key;
  }

  std::pair<int, int> measure_fixed_content(const settings::AppSettings& value, float scale,
                                            int gap) {
    const std::string key = fixed_key(value, scale, gap);
    if (fixed_valid && key == fixed_key_cache) {
      return fixed_size;
    }

    int width = 1;
    int height = 0;
    int line_count = 0;

    if (value.clock.show_clock) {
      FontSpec font = font_spec_from_settings(
          resolve_family_internal(value.clock.font_family), value.clock.font_size,
          value.clock.font_weight, scale, value.clock.italic, value.clock.strikeout);
      const std::string digit = widest_digit(value.clock.numerals, font);
      const std::vector<std::string> samples =
          formatting::time_samples(value.clock, digit);
      const TextSize size = measure_widest(samples, font, value.clock.alignment, false);
      width = std::max(width, static_cast<int>(std::ceil(size.width)));
      height += static_cast<int>(std::ceil(size.height));
      ++line_count;
    }
    if (value.dates.persian.visible) {
      FontSpec font = font_spec_from_settings(resolve_family_internal(value.dates.persian.font_family),
                                              value.dates.persian.font_size,
                                              value.dates.persian.font_weight, scale);
      const std::string digit = widest_digit(value.dates.persian.numerals, font);
      const std::vector<std::string> samples =
          formatting::persian_date_samples(value.dates.persian, digit);
      const TextSize size =
          measure_widest(samples, font, settings::TextAlignment::Center, true);
      width = std::max(width, static_cast<int>(std::ceil(size.width)));
      height += static_cast<int>(std::ceil(size.height));
      ++line_count;
    }
    if (value.dates.gregorian.visible) {
      FontSpec font = font_spec_from_settings(
          resolve_family_internal(value.dates.gregorian.font_family),
          value.dates.gregorian.font_size, value.dates.gregorian.font_weight, scale);
      const std::string digit = widest_digit(value.dates.gregorian.numerals, font);
      const std::vector<std::string> samples =
          formatting::gregorian_date_samples(value.dates.gregorian, digit);
      const TextSize size =
          measure_widest(samples, font, settings::TextAlignment::Center, false);
      width = std::max(width, static_cast<int>(std::ceil(size.width)));
      height += static_cast<int>(std::ceil(size.height));
      ++line_count;
    }

    height += gap * std::max(0, line_count - 1);
    fixed_key_cache = key;
    fixed_size = {std::max(1, width), std::max(1, height)};
    fixed_valid = true;
    return fixed_size;
  }

  std::vector<MeasuredLine> build_lines(const formatting::ClockLines& lines,
                                        const settings::AppSettings& value, float scale,
                                        bool include_time = true) {
    const settings::AppearanceSettings& appearance = value.appearance;
    std::vector<MeasuredLine> result;
    result.reserve(3);

    auto add = [&](const std::optional<std::string>& text, const std::string& family,
                   double size_dip, int weight, bool italic, bool strikeout,
                   const std::string& colour, bool right_to_left,
                   settings::TextAlignment alignment) {
      if (!text.has_value() || text->empty()) {
        return;
      }
      FontSpec font = font_spec_from_settings(resolve_family_internal(family), size_dip, weight,
                                              scale, italic, strikeout);
      MeasuredLine measured;
      measured.line.text = *text;
      measured.line.font_family = font.family;
      measured.line.pixel_size = font.pixel_size;
      measured.line.font_weight = font.weight;
      measured.line.italic = font.italic;
      measured.line.strikeout = font.strikeout;
      measured.line.color_argb = settings::parse_color_or(colour, 0xFFFFFFFFu);
      measured.line.style = appearance.text_style;
      measured.line.right_to_left = right_to_left;
      measured.line.alignment = alignment;
      const TextSize size = measure_font_text(*text, font, alignment, right_to_left);
      measured.width = size.width;
      measured.height = size.height;
      result.push_back(std::move(measured));
    };

    const settings::ClockSettings& clock = value.clock;
    const settings::PersianDateSettings& persian = value.dates.persian;
    const settings::GregorianDateSettings& gregorian = value.dates.gregorian;
    auto add_time_line = [&] {
      if (!include_time) {
        return;
      }
      add(lines.time, clock.font_family, clock.font_size, clock.font_weight, clock.italic,
          clock.strikeout, clock.color, false, clock.alignment);
    };

    switch (value.dates.order) {
      case settings::StackOrder::PersianFirst:
        add(lines.persian_date, persian.font_family, persian.font_size, persian.font_weight,
            false, false, persian.color, true, settings::TextAlignment::Center);
        add_time_line();
        add(lines.gregorian_date, gregorian.font_family, gregorian.font_size,
            gregorian.font_weight, false, false, gregorian.color, false,
            settings::TextAlignment::Center);
        break;
      case settings::StackOrder::GregorianFirst:
        add(lines.gregorian_date, gregorian.font_family, gregorian.font_size,
            gregorian.font_weight, false, false, gregorian.color, false,
            settings::TextAlignment::Center);
        add_time_line();
        add(lines.persian_date, persian.font_family, persian.font_size, persian.font_weight,
            false, false, persian.color, true, settings::TextAlignment::Center);
        break;
      default:
        add_time_line();
        add(lines.persian_date, persian.font_family, persian.font_size, persian.font_weight,
            false, false, persian.color, true, settings::TextAlignment::Center);
        add(lines.gregorian_date, gregorian.font_family, gregorian.font_size,
            gregorian.font_weight, false, false, gregorian.color, false,
            settings::TextAlignment::Center);
        break;
    }
    return result;
  }

  WidgetFrame build_analog(const core::DateTime& now, const settings::AppSettings& value,
                           const settings::AnalogClockSettings& analog, float scale,
                           int max_width) {
    const formatting::ClockLines clock_lines = formatting::build_clock_lines(now, value);
    const settings::AppearanceSettings& appearance = value.appearance;

    const int padding = round_half_even(appearance.padding * static_cast<double>(scale));
    const int corner_radius =
        round_half_even(appearance.corner_radius * static_cast<double>(scale));
    const int border_thickness =
        appearance.show_border
            ? std::max(1, round_half_even(appearance.border_thickness * static_cast<double>(scale)))
            : 0;
    const int gap = round_half_even(appearance.line_gap * static_cast<double>(scale));
    const int shadow_spread =
        appearance.card_shadow > 0 ? std::max(2, round_half_even(6.0 * static_cast<double>(scale)))
                                   : 0;

    std::vector<MeasuredLine> dates = build_lines(clock_lines, value, scale, false);
    const bool face_visible = value.clock.show_clock;
    const int requested_size =
        std::clamp(analog.size_px, settings::kMinAnalogSize, settings::kMaxAnalogSize);
    int face_px = face_visible
                      ? std::max(1, round_half_even(static_cast<double>(requested_size) *
                                                 static_cast<double>(scale)))
                      : 0;
    if (max_width > 0 && face_visible) {
      const int available_content =
          max_width - (shadow_spread * 2) - (padding * 2) - (border_thickness * 2);
      if (available_content > 0) {
        face_px = std::min(face_px, available_content);
      }
    }

    float dates_width = 0.0f;
    float dates_height = 0.0f;
    for (const MeasuredLine& item : dates) {
      dates_width = std::max(dates_width, item.width);
      dates_height += item.height;
    }
    if (dates.size() > 1) {
      dates_height += static_cast<float>(gap) * static_cast<float>(dates.size() - 1);
    }
    const int date_count = static_cast<int>(dates.size());

    int content_width =
        std::max(1, std::max(face_visible ? face_px : 1,
                             static_cast<int>(std::ceil(dates_width))));
    int content_height = 1;
    if (face_visible) {
      content_height = face_px;
    }
    if (date_count > 0) {
      if (face_visible) {
        content_height += gap;
      }
      content_height += std::max(1, static_cast<int>(std::ceil(dates_height)));
    }
    if (appearance.fixed_size) {
      settings::AppSettings date_only = value;
      date_only.clock.show_clock = false;
      const auto fixed = measure_fixed_content(date_only, scale, gap);
      content_width = std::max(content_width, fixed.first);
    }

    int width = content_width + (padding * 2) + (border_thickness * 2);
    int height = content_height + (padding * 2) + (border_thickness * 2);
    width = std::max(width,
                     round_half_even(appearance.min_width * static_cast<double>(scale)));
    height = std::max(height,
                      round_half_even(appearance.min_height * static_cast<double>(scale)));
    width += shadow_spread * 2;
    height += shadow_spread * 2;
    if (max_width > 0) {
      width = std::min(width, max_width);
    }
    width = std::max(1, width);
    height = std::max(1, height);

    const Rect card_bounds{shadow_spread, shadow_spread,
                           std::max(1, width - (shadow_spread * 2)),
                           std::max(1, height - (shadow_spread * 2))};
    const int inset = padding + border_thickness;
    const int box_x = card_bounds.x + inset;
    const int box_width = std::max(1, card_bounds.width - (inset * 2));

    std::vector<WidgetLine> placed;
    Rect face_bounds;
    if (face_visible) {
      face_bounds = Rect{box_x + (box_width - face_px) / 2,
                         card_bounds.y + std::max(inset, (card_bounds.height - content_height) / 2),
                         face_px, face_px};
    }
    int y = card_bounds.y + std::max(inset, (card_bounds.height - content_height) / 2);
    if (face_visible) {
      y += face_px;
      if (date_count > 0) {
        y += gap;
      }
    }
    for (const MeasuredLine& item : dates) {
      const int line_height = static_cast<int>(std::ceil(item.height));
      WidgetLine line = item.line;
      line.bounds = Rect{box_x, y, box_width, line_height};
      placed.push_back(std::move(line));
      y += line_height + gap;
    }

    const settings::AnalogFacePalette palette = settings::analog_face_palette(analog);
    if (face_visible) {
      const double radius = static_cast<double>(face_px) / 2.0;
      const double cx = static_cast<double>(face_bounds.x) + radius;
      const double cy = static_cast<double>(face_bounds.y) + radius;
      const int numeral_font =
          std::max(6, round_half_even(static_cast<double>(face_px) * settings::kAnalogNumeralSize));
      const int numeral_box = std::max(1, round_half_even(static_cast<double>(face_px) * 0.30));
      const std::string numeral_family = resolve_family_internal("Segoe UI");
      for (const int hour : settings::analog_numeral_hours(analog.numbers)) {
        const double degrees = static_cast<double>(hour % 12) * 30.0;
        const double radians = degrees * 3.14159265358979323846 / 180.0;
        const double tx = cx + std::sin(radians) * radius * settings::kAnalogNumeralRadius;
        const double ty = cy - std::cos(radians) * radius * settings::kAnalogNumeralRadius;
        WidgetLine line;
        line.text = settings::analog_numeral_text(hour, value.clock.numerals);
        line.font_family = numeral_family;
        line.pixel_size = numeral_font;
        line.font_weight = 600;
        line.italic = false;
        line.strikeout = false;
        line.color_argb = palette.numeral_argb;
        line.style = settings::TextStyle::Normal;
        line.bounds = Rect{round_half_even(tx) - numeral_box / 2, round_half_even(ty) - numeral_box / 2,
                           numeral_box, numeral_box};
        line.right_to_left = false;
        line.alignment = settings::TextAlignment::Center;
        placed.push_back(std::move(line));
      }
    }

    const settings::AnalogHandAngles angles = settings::analog_hand_angles(now);
    WidgetFrame frame;
    frame.width = width;
    frame.height = height;
    frame.scale = scale;
    frame.card_bounds = card_bounds;
    frame.corner_radius = corner_radius;
    frame.background_mode = appearance.background_mode;
    const std::uint32_t background =
        settings::parse_color_or(appearance.background_color, 0xFF16181Du);
    int background_alpha = 0;
    switch (appearance.background_mode) {
      case settings::BackgroundMode::Transparent:
        background_alpha = 0;
        break;
      case settings::BackgroundMode::Solid:
        background_alpha = 255;
        break;
      default:
        background_alpha = round_half_even(appearance.background_opacity * 2.55);
        break;
    }
    frame.background_argb = argb_from_rgb_alpha(background, background_alpha);
    frame.show_border = appearance.show_border && appearance.border_thickness > 0;
    frame.border_argb = settings::parse_color_or(appearance.border_color, 0x33FFFFFFu);
    frame.border_thickness = border_thickness;
    frame.lines = std::move(placed);
    frame.analog.visible = face_visible;
    frame.analog.bounds = face_bounds;
    frame.analog.design = analog.face;
    frame.analog.numbers = analog.numbers;
    frame.analog.persian_numerals = value.clock.numerals == formatting::NumeralSystem::Persian;
    frame.analog.show_second_hand = analog.show_second_hand;
    frame.analog.face_argb = palette.face_argb;
    frame.analog.ring_argb = palette.ring_argb;
    frame.analog.tick_argb = palette.tick_argb;
    frame.analog.hand_argb = palette.hand_argb;
    frame.analog.accent_argb = palette.accent_argb;
    frame.analog.hour_angle_deg = angles.hour_degrees;
    frame.analog.minute_angle_deg = angles.minute_degrees;
    frame.analog.second_angle_deg = angles.second_degrees;
    frame.shadow_opacity = appearance.shadow_opacity;
    frame.card_shadow = appearance.card_shadow;
    frame.card_shadow_spread = shadow_spread;
    return frame;
  }

  WidgetFrame build(const core::DateTime& now, const settings::AppSettings& value,
                    const settings::AnalogClockSettings& analog, float scale, int max_width) {
    if (analog.display == settings::ClockDisplayMode::Analog) {
      return build_analog(now, value, analog, scale, max_width);
    }
    const formatting::ClockLines lines = formatting::build_clock_lines(now, value);
    const settings::AppearanceSettings& appearance = value.appearance;

    const int padding = round_half_even(appearance.padding * static_cast<double>(scale));
    const int corner_radius =
        round_half_even(appearance.corner_radius * static_cast<double>(scale));
    const int border_thickness =
        appearance.show_border
            ? std::max(1, round_half_even(appearance.border_thickness * static_cast<double>(scale)))
            : 0;
    const int gap = round_half_even(appearance.line_gap * static_cast<double>(scale));

    std::vector<MeasuredLine> measured = build_lines(lines, value, scale);
    int content_width = 1;
    int content_height = 1;
    if (appearance.fixed_size) {
      const auto fixed = measure_fixed_content(value, scale, gap);
      content_width = fixed.first;
      content_height = fixed.second;
    } else if (!measured.empty()) {
      float max_line_width = 0.0f;
      float sum_height = 0.0f;
      for (const MeasuredLine& item : measured) {
        max_line_width = std::max(max_line_width, item.width);
        sum_height += item.height;
      }
      content_width = std::max(1, static_cast<int>(std::ceil(max_line_width)));
      content_height = static_cast<int>(std::ceil(sum_height)) +
                       gap * (static_cast<int>(measured.size()) - 1);
    }

    int width = content_width + (padding * 2) + (border_thickness * 2);
    int height = content_height + (padding * 2) + (border_thickness * 2);
    width = std::max(width,
                     round_half_even(appearance.min_width * static_cast<double>(scale)));
    height = std::max(height,
                      round_half_even(appearance.min_height * static_cast<double>(scale)));

    const int shadow_spread =
        appearance.card_shadow > 0 ? std::max(2, round_half_even(6.0 * static_cast<double>(scale)))
                                   : 0;
    width += shadow_spread * 2;
    height += shadow_spread * 2;

    if (max_width > 0) {
      width = std::min(width, max_width);
    }
    width = std::max(1, width);
    height = std::max(1, height);

    const Rect card_bounds{shadow_spread, shadow_spread,
                           std::max(1, width - (shadow_spread * 2)),
                           std::max(1, height - (shadow_spread * 2))};
    const int inset = padding + border_thickness;

    std::vector<WidgetLine> placed;
    placed.reserve(measured.size());
    if (!measured.empty()) {
      float sum_height = 0.0f;
      for (const MeasuredLine& item : measured) {
        sum_height += item.height;
      }
      const int content_height_px =
          static_cast<int>(std::ceil(sum_height)) +
          gap * (static_cast<int>(measured.size()) - 1);
      int y = card_bounds.y + std::max(inset, (card_bounds.height - content_height_px) / 2);
      const int box_width = std::max(1, card_bounds.width - (inset * 2));
      for (const MeasuredLine& item : measured) {
        const int line_height = static_cast<int>(std::ceil(item.height));
        WidgetLine line = item.line;
        line.bounds = Rect{card_bounds.x + inset, y, box_width, line_height};
        placed.push_back(std::move(line));
        y += line_height + gap;
      }
    }

    WidgetFrame frame;
    frame.width = width;
    frame.height = height;
    frame.scale = scale;
    frame.card_bounds = card_bounds;
    frame.corner_radius = corner_radius;
    frame.background_mode = appearance.background_mode;
    const std::uint32_t background =
        settings::parse_color_or(appearance.background_color, 0xFF16181Du);
    int background_alpha = 0;
    switch (appearance.background_mode) {
      case settings::BackgroundMode::Transparent:
        background_alpha = 0;
        break;
      case settings::BackgroundMode::Solid:
        background_alpha = 255;
        break;
      default:
        background_alpha = round_half_even(appearance.background_opacity * 2.55);
        break;
    }
    frame.background_argb = argb_from_rgb_alpha(background, background_alpha);
    frame.show_border = appearance.show_border && appearance.border_thickness > 0;
    frame.border_argb = settings::parse_color_or(appearance.border_color, 0x33FFFFFFu);
    frame.border_thickness = border_thickness;
    frame.lines = std::move(placed);
    frame.shadow_opacity = appearance.shadow_opacity;
    frame.card_shadow = appearance.card_shadow;
    frame.card_shadow_spread = shadow_spread;
    return frame;
  }

  bool ensure_surface(RenderSurface& surface, int width, int height) {
    if (!ready() || width <= 0 || height <= 0) {
      return false;
    }
    if (!surface.impl_) {
      surface.impl_ = std::make_unique<RenderSurface::Impl>();
    }
    RenderSurface::Impl& impl = *surface.impl_;
    if (impl.bitmap.Get() != nullptr && impl.target.Get() != nullptr &&
        impl.width == width && impl.height == height) {
      return true;
    }

    impl.target.Reset();
    impl.bitmap.Reset();
    impl.pixels.clear();
    impl.width = 0;
    impl.height = 0;

    HRESULT hr = wic_factory->CreateBitmap(static_cast<UINT>(width), static_cast<UINT>(height),
                                           GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad,
                                           &impl.bitmap);
    if (FAILED(hr)) {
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

    hr = d2d_factory->CreateWicBitmapRenderTarget(impl.bitmap.Get(), properties, &impl.target);
    if (FAILED(hr)) {
      impl.bitmap.Reset();
      return false;
    }

    impl.width = width;
    impl.height = height;
    impl.pixels.assign(static_cast<std::size_t>(width) * height * 4, 0);
    return true;
  }

  static ComPtr<ID2D1SolidColorBrush> make_brush(ID2D1RenderTarget* target,
                                                 std::uint32_t argb) {
    ComPtr<ID2D1SolidColorBrush> brush;
    if (target != nullptr) {
      target->CreateSolidColorBrush(d2d_color(argb), &brush);
    }
    return brush;
  }

  bool paint(const WidgetFrame& frame, RenderSurface& surface) {
    if (!ready() || !ensure_surface(surface, frame.width, frame.height)) {
      return false;
    }
    RenderSurface::Impl& impl = *surface.impl_;
    ID2D1RenderTarget* target = impl.target.Get();
    if (target == nullptr) {
      return false;
    }

    target->BeginDraw();
    target->SetTransform(D2D1::Matrix3x2F::Identity());
    target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    D2D1_COLOR_F transparent{};
    transparent.r = transparent.g = transparent.b = transparent.a = 0.0f;
    target->Clear(transparent);

    if (frame.card_shadow > 0 && frame.card_shadow_spread > 0) {
      const int spread = frame.card_shadow_spread;
      const int peak = clamp_int(round_half_even(frame.card_shadow * 2.55), 0, 255);
      for (int distance = spread; distance >= 1; --distance) {
        const double falloff =
            1.0 - (static_cast<double>(distance) / static_cast<double>(spread + 1));
        const int alpha =
            round_half_even(static_cast<double>(peak) * falloff * 0.45);
        if (alpha <= 0) {
          continue;
        }
        const Rect bounds{frame.card_bounds.x - distance, frame.card_bounds.y - distance,
                          frame.card_bounds.width + (distance * 2),
                          frame.card_bounds.height + (distance * 2)};
        const RoundedShape shape = make_rounded_shape(bounds, frame.corner_radius + distance);
        ComPtr<ID2D1SolidColorBrush> brush = make_brush(target, argb_from_rgb_alpha(0, alpha));
        if (brush.Get() != nullptr) {
          fill_shape(target, shape, brush.Get());
        }
      }
    }

    if (frame.background_mode != settings::BackgroundMode::Transparent || frame.show_border) {
      const RoundedShape shape = make_rounded_shape(frame.card_bounds, frame.corner_radius);
      if (frame.background_mode != settings::BackgroundMode::Transparent) {
        ComPtr<ID2D1SolidColorBrush> brush = make_brush(target, frame.background_argb);
        if (brush.Get() != nullptr) {
          fill_shape(target, shape, brush.Get());
        }
      }
      if (frame.show_border) {
        ComPtr<ID2D1SolidColorBrush> brush = make_brush(target, frame.border_argb);
        if (brush.Get() != nullptr) {
          stroke_shape(target, shape, brush.Get(),
                       static_cast<float>(std::max(1, frame.border_thickness)));
        }
      }
    }

    if (frame.analog.visible && frame.analog.bounds.width > 0 &&
        frame.analog.bounds.height > 0) {
      const Rect& face = frame.analog.bounds;
      const float diameter = static_cast<float>(std::max(1, std::min(face.width, face.height)));
      const float radius = diameter / 2.0f;
      const float cx = static_cast<float>(face.x) + static_cast<float>(face.width) / 2.0f;
      const float cy = static_cast<float>(face.y) + static_cast<float>(face.height) / 2.0f;
      const float pi = 3.14159265358979323846f;
      const D2D1_ELLIPSE face_ellipse{D2D1::Point2F(cx, cy), radius, radius};
      if (ComPtr<ID2D1SolidColorBrush> brush = make_brush(target, frame.analog.face_argb)) {
        target->FillEllipse(&face_ellipse, brush.Get());
      }
      if (ComPtr<ID2D1SolidColorBrush> ring = make_brush(target, frame.analog.ring_argb)) {
        target->DrawEllipse(&face_ellipse, ring.Get(),
                            std::max(1.0f, diameter * static_cast<float>(settings::kAnalogRingWidth)),
                            round_stroke.Get());
      }
      const std::vector<int> numeral_hours = settings::analog_numeral_hours(frame.analog.numbers);
      auto has_numeral = [&](int hour) {
        return std::find(numeral_hours.begin(), numeral_hours.end(), hour) != numeral_hours.end();
      };
      if (ComPtr<ID2D1SolidColorBrush> tick = make_brush(target, frame.analog.tick_argb)) {
        for (int hour = 1; hour <= 12; ++hour) {
          if (has_numeral(hour)) {
            continue;
          }
          const float radians = static_cast<float>(hour % 12) * 30.0f * pi / 180.0f;
          const float inner = radius * static_cast<float>(settings::kAnalogTickInner);
          const float outer = radius * static_cast<float>(settings::kAnalogTickOuter);
          const D2D1_POINT_2F from{std::sin(radians) * inner, -std::cos(radians) * inner};
          const D2D1_POINT_2F to{D2D1::Point2F(cx + std::sin(radians) * outer,
                                               cy - std::cos(radians) * outer)};
          const float width =
              (hour % 3 == 0)
                  ? std::max(1.0f, diameter * static_cast<float>(settings::kAnalogQuarterTickWidth))
                  : std::max(1.0f, diameter * static_cast<float>(settings::kAnalogTickWidth));
          target->DrawLine(D2D1::Point2F(cx + from.x, cy + from.y), to, tick.Get(), width,
                           round_stroke.Get());
        }
      }
      auto draw_hand = [&](double degrees, double length_ratio, double width_ratio,
                           std::uint32_t color) {
        ComPtr<ID2D1SolidColorBrush> brush = make_brush(target, color);
        if (brush.Get() == nullptr) {
          return;
        }
        const float radians = static_cast<float>(degrees) * pi / 180.0f;
        const float length = radius * static_cast<float>(length_ratio);
        const D2D1_POINT_2F end{D2D1::Point2F(cx + std::sin(radians) * length,
                                             cy - std::cos(radians) * length)};
        target->DrawLine(D2D1::Point2F(cx, cy), end, brush.Get(),
                         std::max(1.0f, diameter * static_cast<float>(width_ratio)),
                         round_stroke.Get());
      };
      draw_hand(frame.analog.hour_angle_deg, settings::kAnalogHourLength,
                settings::kAnalogHourWidth, frame.analog.hand_argb);
      draw_hand(frame.analog.minute_angle_deg, settings::kAnalogMinuteLength,
                settings::kAnalogMinuteWidth, frame.analog.hand_argb);
      if (frame.analog.show_second_hand) {
        draw_hand(frame.analog.second_angle_deg, settings::kAnalogSecondLength,
                  settings::kAnalogSecondWidth, frame.analog.accent_argb);
      }
      if (ComPtr<ID2D1SolidColorBrush> hub = make_brush(target, frame.analog.accent_argb)) {
        const float hub_radius =
            std::max(1.0f, diameter * static_cast<float>(settings::kAnalogHubRadius));
        const D2D1_ELLIPSE hub_ellipse{D2D1::Point2F(cx, cy), hub_radius, hub_radius};
        target->FillEllipse(&hub_ellipse, hub.Get());
      }
    }

    for (const WidgetLine& line : frame.lines) {
      FontSpec font;
      font.family = line.font_family;
      font.pixel_size = line.pixel_size;
      font.weight = line.font_weight;
      font.italic = line.italic;
      font.strikeout = line.strikeout;
      ComPtr<IDWriteTextFormat> format =
          create_text_format(font, line.alignment, line.right_to_left);
      if (format.Get() == nullptr) {
        continue;
      }
      const std::wstring wide = to_wide(line.text);
      ComPtr<IDWriteTextLayout> layout =
          create_layout(wide, format.Get(), static_cast<float>(std::max(1, line.bounds.width)),
                        static_cast<float>(std::max(1, line.bounds.height)), line.strikeout);
      if (layout.Get() == nullptr) {
        continue;
      }

      if (line.style == settings::TextStyle::Outline) {
        const int spread = std::max(1, round_half_even(1.3 * static_cast<double>(frame.scale)));
        ComPtr<ID2D1SolidColorBrush> outline = make_brush(target, 0xC8000000u);
        if (outline.Get() != nullptr) {
          for (int dx = -spread; dx <= spread; ++dx) {
            for (int dy = -spread; dy <= spread; ++dy) {
              if ((dx == 0 && dy == 0) || ((dx * dx) + (dy * dy)) > spread * spread) {
                continue;
              }
              target->DrawTextLayout(
                  D2D1::Point2F(static_cast<float>(line.bounds.x + dx),
                                static_cast<float>(line.bounds.y + dy)),
                  layout.Get(), outline.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
            }
          }
        }
      } else if (line.style == settings::TextStyle::Shadow) {
        const int alpha = clamp_int(round_half_even(frame.shadow_opacity * 2.55), 0, 255);
        ComPtr<ID2D1SolidColorBrush> shadow = make_brush(target, argb_from_rgb_alpha(0, alpha));
        if (shadow.Get() != nullptr) {
          const float offset = 1.2f * frame.scale;
          target->DrawTextLayout(D2D1::Point2F(static_cast<float>(line.bounds.x) + offset,
                                               static_cast<float>(line.bounds.y) + offset),
                                 layout.Get(), shadow.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
        }
      }

      ComPtr<ID2D1SolidColorBrush> main_brush = make_brush(target, line.color_argb);
      if (main_brush.Get() != nullptr) {
        target->DrawTextLayout(
            D2D1::Point2F(static_cast<float>(line.bounds.x), static_cast<float>(line.bounds.y)),
            layout.Get(), main_brush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
      }
    }

    const HRESULT hr = target->EndDraw();
    if (FAILED(hr)) {
      return false;
    }

    ComPtr<IWICBitmapLock> lock;
    if (FAILED(impl.bitmap->Lock(nullptr, WICBitmapLockRead, &lock))) {
      return false;
    }
    UINT stride = 0;
    UINT buffer_size = 0;
    BYTE* data = nullptr;
    if (FAILED(lock->GetStride(&stride)) ||
        FAILED(lock->GetDataPointer(&buffer_size, &data)) || data == nullptr) {
      return false;
    }
    const std::size_t row_bytes = static_cast<std::size_t>(impl.width) * 4;
    impl.pixels.resize(row_bytes * static_cast<std::size_t>(impl.height));
    for (int y = 0; y < impl.height; ++y) {
      std::memcpy(impl.pixels.data() + (static_cast<std::size_t>(y) * row_bytes),
                  data + (static_cast<std::size_t>(y) * stride), row_bytes);
    }
    return true;
  }

  ComPtr<ID2D1Factory> d2d_factory;
  ComPtr<IDWriteFactory> dwrite_factory;
  ComPtr<IWICImagingFactory> wic_factory;
  ComPtr<ID2D1StrokeStyle> round_stroke;

  bool fonts_loaded = false;
  std::vector<std::string> installed_families;

  bool fixed_valid = false;
  std::string fixed_key_cache;
  std::pair<int, int> fixed_size{1, 1};
};

ClockRenderer::ClockRenderer() : impl_(std::make_unique<Impl>()) {}
ClockRenderer::~ClockRenderer() = default;

bool ClockRenderer::ready() const {
  return impl_ && impl_->ready();
}

WidgetFrame ClockRenderer::build(const core::DateTime& now,
                                 const core::settings::AppSettings& settings, float scale,
                                 int max_width) {
  if (!impl_) {
    return {};
  }
  return impl_->build(now, settings, core::settings::AnalogClockSettings{}, scale, max_width);
}

WidgetFrame ClockRenderer::build(const core::DateTime& now,
                                 const core::settings::AppSettings& settings,
                                 const core::settings::AnalogClockSettings& analog, float scale,
                                 int max_width) {
  if (!impl_) {
    return {};
  }
  return impl_->build(now, settings, analog, scale, max_width);
}

bool ClockRenderer::paint(const WidgetFrame& frame, RenderSurface& surface) {
  return impl_ && impl_->paint(frame, surface);
}

bool ClockRenderer::render_to_png(const WidgetFrame& frame,
                                  const std::filesystem::path& path) {
  RenderSurface surface;
  if (!paint(frame, surface)) {
    return false;
  }
  return surface.save_png(path);
}

std::string ClockRenderer::resolve_family(const std::string& requested) {
  return impl_ ? impl_->resolve_family_internal(requested) : "Segoe UI";
}

std::vector<std::string> ClockRenderer::installed_families() {
  if (!impl_) {
    return {"Segoe UI"};
  }
  impl_->ensure_fonts();
  return impl_->installed_families;
}

}  // namespace desktop_clock::render
