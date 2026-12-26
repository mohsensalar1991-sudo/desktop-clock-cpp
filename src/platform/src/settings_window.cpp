#include "desktop_clock/platform/settings_window.hpp"

#include <windows.h>
#include <windowsx.h>
#include <winreg.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <objbase.h>
#include <oleauto.h>
#include <uiautomationcore.h>
#include <uiautomationcoreapi.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "desktop_clock/core/app_identity.hpp"
#include "desktop_clock/core/input/hotkey_text.hpp"
#include "desktop_clock/core/localization/strings.hpp"
#include "desktop_clock/platform/resource_ids.h"
#include "desktop_clock/platform/settings_services.hpp"
#include "desktop_clock/render/settings_renderer.hpp"
#include "desktop_clock/ui/metrics.hpp"

namespace desktop_clock::platform {
namespace {

constexpr wchar_t kSettingsClassName[] = L"DesktopClockNative.SettingsWindow";
constexpr UINT kCloseApprovedMessage = WM_APP + 10;
constexpr UINT_PTR kSearchHighlightTimerId = 1;
constexpr DWORD kDwmwaUseImmersiveDarkMode = 20;
constexpr DWORD kDwmwaWindowCornerPreference = 33;
constexpr DWORD kDwmwcpRound = 2;
constexpr LONG kUiaRootObjectId = -25;
constexpr int kUiaAppendRuntimeId = 3;

// UI Automation property and control type ids (UIAutomationClient.h values,
// defined here so the provider needs no extra header).
constexpr int kUiaNamePropertyId = 30005;
constexpr int kUiaControlTypePropertyId = 30003;
constexpr int kUiaBoundingRectanglePropertyId = 30001;
constexpr int kUiaIsEnabledPropertyId = 30010;
constexpr int kUiaIsKeyboardFocusablePropertyId = 30009;
constexpr int kUiaHasKeyboardFocusPropertyId = 30008;
constexpr int kUiaIsControlElementPropertyId = 30016;
constexpr int kUiaIsContentElementPropertyId = 30017;
constexpr int kUiaIsOffscreenPropertyId = 30022;
constexpr int kUiaProcessIdPropertyId = 30002;
constexpr int kUiaClassNamePropertyId = 30012;
constexpr int kUiaNativeWindowHandlePropertyId = 30020;
constexpr int kUiaFrameworkIdPropertyId = 30024;
constexpr int kUiaAutomationIdPropertyId = 30011;

constexpr int kUiaButtonControlTypeId = 50000;
constexpr int kUiaCheckBoxControlTypeId = 50002;
constexpr int kUiaComboBoxControlTypeId = 50003;
constexpr int kUiaEditControlTypeId = 50004;
constexpr int kUiaListControlTypeId = 50008;
constexpr int kUiaRadioButtonControlTypeId = 50013;
constexpr int kUiaSliderControlTypeId = 50016;
constexpr int kUiaWindowControlTypeId = 50032;

// UI Automation control pattern ids (UIAutomationClient.h values, defined
// here so the provider needs no extra header).
constexpr int kUiaInvokePatternId = 10000;
constexpr int kUiaRangeValuePatternId = 10003;
constexpr int kUiaTogglePatternId = 10015;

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

std::string wide_to_utf8(const std::wstring& wide) {
  if (wide.empty()) {
    return {};
  }
  const int length = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
                                         nullptr, 0, nullptr, nullptr);
  if (length <= 0) {
    return {};
  }
  std::string utf8(static_cast<std::size_t>(length), '\0');
  WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), utf8.data(), length,
                      nullptr, nullptr);
  return utf8;
}

std::uint32_t argb_from_colorref(COLORREF color) {
  return 0xFF000000u | (static_cast<std::uint32_t>(GetRValue(color)) << 16) |
         (static_cast<std::uint32_t>(GetGValue(color)) << 8) |
         static_cast<std::uint32_t>(GetBValue(color));
}

bool read_high_contrast(ui::HighContrastColors& colors) {
  HIGHCONTRASTW info{};
  info.cbSize = sizeof(info);
  if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(info), &info, 0) == FALSE) {
    return false;
  }
  if ((info.dwFlags & HCF_HIGHCONTRASTON) == 0) {
    return false;
  }
  colors.window = argb_from_colorref(GetSysColor(COLOR_WINDOW));
  colors.window_text = argb_from_colorref(GetSysColor(COLOR_WINDOWTEXT));
  colors.highlight = argb_from_colorref(GetSysColor(COLOR_HIGHLIGHT));
  colors.highlight_text = argb_from_colorref(GetSysColor(COLOR_HIGHLIGHTTEXT));
  colors.button_face = argb_from_colorref(GetSysColor(COLOR_BTNFACE));
  colors.button_text = argb_from_colorref(GetSysColor(COLOR_BTNTEXT));
  colors.gray_text = argb_from_colorref(GetSysColor(COLOR_GRAYTEXT));
  colors.hot_light = argb_from_colorref(GetSysColor(COLOR_HOTLIGHT));
  return true;
}

// Reads the Windows app theme flag used by the "Follow Windows" choice; a
// missing or unreadable value keeps the dark default.
bool read_system_prefers_light() {
  DWORD value = 0;
  DWORD size = sizeof(value);
  const LSTATUS status = RegGetValueW(
      HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
      L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &size);
  return status == ERROR_SUCCESS && value != 0;
}

int dpi_for_window(HWND window) {
  if (window == nullptr) {
    return 96;
  }
  const UINT dpi = GetDpiForWindow(window);
  return dpi >= 48 && dpi <= 480 ? static_cast<int>(dpi) : 96;
}

void set_variant_bstr(VARIANT* value, const std::wstring& text) {
  value->vt = VT_BSTR;
  value->bstrVal = SysAllocStringLen(text.data(), static_cast<UINT>(text.size()));
}

void set_variant_bool(VARIANT* value, bool flag) {
  value->vt = VT_BOOL;
  value->boolVal = flag ? VARIANT_TRUE : VARIANT_FALSE;
}

void set_variant_int(VARIANT* value, int number) {
  value->vt = VT_I4;
  value->lVal = number;
}

HRESULT make_runtime_id(int id, SAFEARRAY** retVal) {
  if (retVal == nullptr) {
    return E_POINTER;
  }
  SAFEARRAY* array = SafeArrayCreateVector(VT_I4, 0, 2);
  if (array == nullptr) {
    *retVal = nullptr;
    return E_OUTOFMEMORY;
  }
  LONG index = 0;
  LONG first = kUiaAppendRuntimeId;
  LONG second = id;
  SafeArrayPutElement(array, &index, &first);
  index = 1;
  SafeArrayPutElement(array, &index, &second);
  *retVal = array;
  return S_OK;
}

void set_uia_rect(const RECT& rect, UiaRect* out) {
  out->left = static_cast<double>(rect.left);
  out->top = static_cast<double>(rect.top);
  out->width = static_cast<double>(rect.right - rect.left);
  out->height = static_cast<double>(rect.bottom - rect.top);
}

int control_type_for_role(ui::AccessibleRole role) {
  switch (role) {
    case ui::AccessibleRole::Button:
      return kUiaButtonControlTypeId;
    case ui::AccessibleRole::CheckBox:
      return kUiaCheckBoxControlTypeId;
    case ui::AccessibleRole::RadioButton:
      return kUiaRadioButtonControlTypeId;
    case ui::AccessibleRole::Slider:
      return kUiaSliderControlTypeId;
    case ui::AccessibleRole::ComboBox:
      return kUiaComboBoxControlTypeId;
    case ui::AccessibleRole::List:
      return kUiaListControlTypeId;
    case ui::AccessibleRole::Edit:
    default:
      return kUiaEditControlTypeId;
  }
}

class SettingsUiaRoot;

// One accessible control of the settings window as a UIA fragment child.
class SettingsUiaItem : public IRawElementProviderSimple,
                        public IRawElementProviderFragment,
                        public IInvokeProvider,
                        public IToggleProvider,
                        public IRangeValueProvider {
 public:
  SettingsUiaItem(SettingsUiaRoot* root, std::string id);
  ~SettingsUiaItem();

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppvObject) override {
    if (ppvObject == nullptr) {
      return E_POINTER;
    }
    if (riid == __uuidof(IUnknown) || riid == __uuidof(IRawElementProviderSimple)) {
      *ppvObject = static_cast<IRawElementProviderSimple*>(this);
      AddRef();
      return S_OK;
    }
    if (riid == __uuidof(IRawElementProviderFragment)) {
      *ppvObject = static_cast<IRawElementProviderFragment*>(this);
      AddRef();
      return S_OK;
    }
    if (riid == __uuidof(IInvokeProvider)) {
      *ppvObject = static_cast<IInvokeProvider*>(this);
      AddRef();
      return S_OK;
    }
    if (riid == __uuidof(IToggleProvider)) {
      *ppvObject = static_cast<IToggleProvider*>(this);
      AddRef();
      return S_OK;
    }
    if (riid == __uuidof(IRangeValueProvider)) {
      *ppvObject = static_cast<IRangeValueProvider*>(this);
      AddRef();
      return S_OK;
    }
    *ppvObject = nullptr;
    return E_NOINTERFACE;
  }

  ULONG STDMETHODCALLTYPE AddRef() override {
    return static_cast<ULONG>(InterlockedIncrement(&ref_count_));
  }

  ULONG STDMETHODCALLTYPE Release() override {
    const LONG count = InterlockedDecrement(&ref_count_);
    if (count == 0) {
      delete this;
    }
    return static_cast<ULONG>(count);
  }

  bool current_item(ui::AccessibleItem& item, int& index) const;

  HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* retVal) override {
    if (retVal == nullptr) {
      return E_POINTER;
    }
    *retVal = ProviderOptions_ServerSideProvider;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID patternId, IUnknown** retVal) override {
    if (retVal == nullptr) {
      return E_POINTER;
    }
    *retVal = nullptr;
    ui::AccessibleItem item;
    int index = -1;
    if (!current_item(item, index)) {
      return S_OK;
    }
    if (patternId == kUiaInvokePatternId && item.invokable) {
      return QueryInterface(__uuidof(IInvokeProvider), reinterpret_cast<void**>(retVal));
    }
    if (patternId == kUiaTogglePatternId && item.togglable) {
      return QueryInterface(__uuidof(IToggleProvider), reinterpret_cast<void**>(retVal));
    }
    if (patternId == kUiaRangeValuePatternId && item.range_supported) {
      return QueryInterface(__uuidof(IRangeValueProvider), reinterpret_cast<void**>(retVal));
    }
    return S_OK;
  }

  // IInvokeProvider
  HRESULT STDMETHODCALLTYPE Invoke() override;

  // IToggleProvider
  HRESULT STDMETHODCALLTYPE get_ToggleState(ToggleState* retVal) override {
    if (retVal == nullptr) {
      return E_POINTER;
    }
    *retVal = ToggleState_Off;
    ui::AccessibleItem item;
    int index = -1;
    if (!current_item(item, index) || !item.togglable) {
      return UIA_E_NOTSUPPORTED;
    }
    *retVal = item.toggle_on ? ToggleState_On : ToggleState_Off;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE Toggle() override;

  // IRangeValueProvider
  HRESULT STDMETHODCALLTYPE SetValue(double val) override;

  HRESULT STDMETHODCALLTYPE get_Value(double* retVal) override {
    return range_property(retVal, &ui::AccessibleItem::range_value);
  }

  HRESULT STDMETHODCALLTYPE get_Maximum(double* retVal) override {
    return range_property(retVal, &ui::AccessibleItem::range_max);
  }

  HRESULT STDMETHODCALLTYPE get_Minimum(double* retVal) override {
    return range_property(retVal, &ui::AccessibleItem::range_min);
  }

  HRESULT STDMETHODCALLTYPE get_LargeChange(double* retVal) override {
    return range_property(retVal, &ui::AccessibleItem::range_large_change);
  }

  HRESULT STDMETHODCALLTYPE get_SmallChange(double* retVal) override {
    return range_property(retVal, &ui::AccessibleItem::range_small_change);
  }

  HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL* retVal) override {
    if (retVal == nullptr) {
      return E_POINTER;
    }
    *retVal = FALSE;
    ui::AccessibleItem item;
    int index = -1;
    if (!current_item(item, index) || !item.range_supported) {
      return UIA_E_NOTSUPPORTED;
    }
    *retVal = item.range_read_only ? TRUE : FALSE;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID propertyId, VARIANT* retVal) override;
  HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(
      IRawElementProviderSimple** retVal) override {
    if (retVal == nullptr) {
      return E_POINTER;
    }
    *retVal = nullptr;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction,
                                     IRawElementProviderFragment** retVal) override;
  HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** retVal) override;
  HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* retVal) override;
  HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** retVal) override {
    if (retVal == nullptr) {
      return E_POINTER;
    }
    *retVal = nullptr;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE SetFocus() override;
  HRESULT STDMETHODCALLTYPE get_FragmentRoot(
      IRawElementProviderFragmentRoot** retVal) override;

 private:
  HRESULT range_property(double* retVal, double ui::AccessibleItem::*member) const {
    if (retVal == nullptr) {
      return E_POINTER;
    }
    *retVal = 0.0;
    ui::AccessibleItem item;
    int index = -1;
    if (!current_item(item, index) || !item.range_supported) {
      return UIA_E_NOTSUPPORTED;
    }
    *retVal = item.*member;
    return S_OK;
  }

  SettingsUiaRoot* root_;
  std::string id_;
  LONG ref_count_ = 1;
};

// The settings window itself as the UIA fragment root, exposing its
// accessible controls as children with names, roles, bounds and focus.
class SettingsUiaRoot : public IRawElementProviderSimple,
                        public IRawElementProviderFragment,
                        public IRawElementProviderFragmentRoot {
 public:
  SettingsUiaRoot(SettingsWindow* owner, HWND window) : owner_(owner), hwnd_(window) {}
  ~SettingsUiaRoot() = default;

  void detach() {
    owner_ = nullptr;
    hwnd_ = nullptr;
  }

  HWND hwnd() const noexcept { return hwnd_; }
  SettingsWindow* owner() const noexcept { return owner_; }

  std::vector<ui::AccessibleItem> items() const {
    if (owner_ == nullptr) {
      return {};
    }
    return owner_->accessible_items_snapshot();
  }

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppvObject) override {
    if (ppvObject == nullptr) {
      return E_POINTER;
    }
    if (riid == __uuidof(IUnknown) || riid == __uuidof(IRawElementProviderSimple)) {
      *ppvObject = static_cast<IRawElementProviderSimple*>(this);
      AddRef();
      return S_OK;
    }
    if (riid == __uuidof(IRawElementProviderFragment)) {
      *ppvObject = static_cast<IRawElementProviderFragment*>(this);
      AddRef();
      return S_OK;
    }
    if (riid == __uuidof(IRawElementProviderFragmentRoot)) {
      *ppvObject = static_cast<IRawElementProviderFragmentRoot*>(this);
      AddRef();
      return S_OK;
    }
    *ppvObject = nullptr;
    return E_NOINTERFACE;
  }

  ULONG STDMETHODCALLTYPE AddRef() override {
    return static_cast<ULONG>(InterlockedIncrement(&ref_count_));
  }

  ULONG STDMETHODCALLTYPE Release() override {
    const LONG count = InterlockedDecrement(&ref_count_);
    if (count == 0) {
      delete this;
    }
    return static_cast<ULONG>(count);
  }

  HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* retVal) override {
    if (retVal == nullptr) {
      return E_POINTER;
    }
    *retVal = ProviderOptions_ServerSideProvider;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID, IUnknown** retVal) override {
    if (retVal == nullptr) {
      return E_POINTER;
    }
    *retVal = nullptr;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID propertyId, VARIANT* retVal) override {
    if (retVal == nullptr) {
      return E_POINTER;
    }
    VariantInit(retVal);
    if (hwnd_ == nullptr) {
      return S_OK;
    }
    switch (propertyId) {
      case kUiaNamePropertyId: {
        wchar_t title[512] = {};
        GetWindowTextW(hwnd_, title, 512);
        set_variant_bstr(retVal, title);
        break;
      }
      case kUiaControlTypePropertyId:
        set_variant_int(retVal, kUiaWindowControlTypeId);
        break;
      case kUiaBoundingRectanglePropertyId: {
        RECT rect{};
        GetWindowRect(hwnd_, &rect);
        retVal->vt = static_cast<VARTYPE>(VT_R8 | VT_ARRAY);
        SAFEARRAY* array = SafeArrayCreateVector(VT_R8, 0, 4);
        if (array != nullptr) {
          const double values[4] = {
              static_cast<double>(rect.left), static_cast<double>(rect.top),
              static_cast<double>(rect.right - rect.left),
              static_cast<double>(rect.bottom - rect.top)};
          for (LONG i = 0; i < 4; ++i) {
            SafeArrayPutElement(array, &i, const_cast<double*>(&values[i]));
          }
          retVal->parray = array;
        }
        break;
      }
      case kUiaIsEnabledPropertyId:
        set_variant_bool(retVal, true);
        break;
      case kUiaIsKeyboardFocusablePropertyId:
        set_variant_bool(retVal, false);
        break;
      case kUiaHasKeyboardFocusPropertyId:
        set_variant_bool(retVal, ::GetFocus() == hwnd_);
        break;
      case kUiaIsControlElementPropertyId:
      case kUiaIsContentElementPropertyId:
        set_variant_bool(retVal, true);
        break;
      case kUiaIsOffscreenPropertyId:
        set_variant_bool(retVal, IsWindowVisible(hwnd_) == FALSE);
        break;
      case kUiaProcessIdPropertyId:
        set_variant_int(retVal, static_cast<int>(GetCurrentProcessId()));
        break;
      case kUiaClassNamePropertyId:
        set_variant_bstr(retVal, kSettingsClassName);
        break;
      case kUiaNativeWindowHandlePropertyId:
        set_variant_int(retVal, static_cast<int>(reinterpret_cast<std::intptr_t>(hwnd_)));
        break;
      case kUiaFrameworkIdPropertyId:
        set_variant_bstr(retVal, L"Win32");
        break;
      case kUiaAutomationIdPropertyId:
        set_variant_bstr(retVal, L"settings.window");
        break;
      default:
        break;
    }
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(
      IRawElementProviderSimple** retVal) override {
    if (retVal == nullptr) {
      return E_POINTER;
    }
    if (hwnd_ == nullptr) {
      *retVal = nullptr;
      return S_OK;
    }
    return UiaHostProviderFromHwnd(hwnd_, retVal);
  }

  HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction,
                                     IRawElementProviderFragment** retVal) override {
    if (retVal == nullptr) {
      return E_POINTER;
    }
    *retVal = nullptr;
    const std::vector<ui::AccessibleItem> list = items();
    if (list.empty()) {
      return S_OK;
    }
    int index = -1;
    if (direction == NavigateDirection_FirstChild) {
      index = 0;
    } else if (direction == NavigateDirection_LastChild) {
      index = static_cast<int>(list.size()) - 1;
    }
    if (index >= 0) {
      *retVal = new SettingsUiaItem(this, list[static_cast<std::size_t>(index)].id);
    }
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** retVal) override {
    return make_runtime_id(0, retVal);
  }

  HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* retVal) override {
    if (retVal == nullptr) {
      return E_POINTER;
    }
    RECT rect{};
    if (hwnd_ != nullptr) {
      GetWindowRect(hwnd_, &rect);
    }
    set_uia_rect(rect, retVal);
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** retVal) override {
    if (retVal == nullptr) {
      return E_POINTER;
    }
    *retVal = nullptr;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE SetFocus() override {
    if (hwnd_ != nullptr) {
      ::SetFocus(hwnd_);
    }
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE get_FragmentRoot(
      IRawElementProviderFragmentRoot** retVal) override {
    if (retVal == nullptr) {
      return E_POINTER;
    }
    *retVal = static_cast<IRawElementProviderFragmentRoot*>(this);
    AddRef();
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE ElementProviderFromPoint(
      double x, double y, IRawElementProviderFragment** retVal) override {
    if (retVal == nullptr) {
      return E_POINTER;
    }
    *retVal = nullptr;
    if (hwnd_ == nullptr) {
      return S_OK;
    }
    POINT point{static_cast<LONG>(x), static_cast<LONG>(y)};
    ScreenToClient(hwnd_, &point);
    const std::vector<ui::AccessibleItem> list = items();
    for (auto it = list.rbegin(); it != list.rend(); ++it) {
      if (it->bounds.contains(point.x, point.y)) {
        *retVal = new SettingsUiaItem(this, it->id);
        break;
      }
    }
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GetFocus(IRawElementProviderFragment** retVal) override {
    if (retVal == nullptr) {
      return E_POINTER;
    }
    *retVal = nullptr;
    const std::vector<ui::AccessibleItem> list = items();
    for (const ui::AccessibleItem& item : list) {
      if (item.focused) {
        *retVal = new SettingsUiaItem(this, item.id);
        break;
      }
    }
    return S_OK;
  }

 private:
  SettingsWindow* owner_;
  HWND hwnd_;
  LONG ref_count_ = 1;
};

SettingsUiaItem::SettingsUiaItem(SettingsUiaRoot* root, std::string id)
    : root_(root), id_(std::move(id)) {
  if (root_ != nullptr) {
    root_->AddRef();
  }
}

SettingsUiaItem::~SettingsUiaItem() {
  if (root_ != nullptr) {
    root_->Release();
  }
}

bool SettingsUiaItem::current_item(ui::AccessibleItem& item, int& index) const {
  if (root_ == nullptr) {
    return false;
  }
  const std::vector<ui::AccessibleItem> list = root_->items();
  for (int i = 0; i < static_cast<int>(list.size()); ++i) {
    if (list[static_cast<std::size_t>(i)].id == id_) {
      item = list[static_cast<std::size_t>(i)];
      index = i;
      return true;
    }
  }
  return false;
}

HRESULT STDMETHODCALLTYPE SettingsUiaItem::GetPropertyValue(PROPERTYID propertyId,
                                                            VARIANT* retVal) {
  if (retVal == nullptr) {
    return E_POINTER;
  }
  VariantInit(retVal);
  ui::AccessibleItem item;
  int index = -1;
  if (!current_item(item, index)) {
    return S_OK;
  }
  switch (propertyId) {
    case kUiaNamePropertyId:
      set_variant_bstr(retVal, to_wide(item.name));
      break;
    case kUiaControlTypePropertyId:
      set_variant_int(retVal, control_type_for_role(item.role));
      break;
    case kUiaBoundingRectanglePropertyId: {
      RECT rect{};
      const HWND hwnd = root_ != nullptr ? root_->hwnd() : nullptr;
      POINT top_left{item.bounds.x, item.bounds.y};
      if (hwnd != nullptr) {
        ClientToScreen(hwnd, &top_left);
      }
      rect.left = top_left.x;
      rect.top = top_left.y;
      rect.right = top_left.x + item.bounds.width;
      rect.bottom = top_left.y + item.bounds.height;
      retVal->vt = static_cast<VARTYPE>(VT_R8 | VT_ARRAY);
      SAFEARRAY* array = SafeArrayCreateVector(VT_R8, 0, 4);
      if (array != nullptr) {
        const double values[4] = {
            static_cast<double>(rect.left), static_cast<double>(rect.top),
            static_cast<double>(rect.right - rect.left),
            static_cast<double>(rect.bottom - rect.top)};
        for (LONG i = 0; i < 4; ++i) {
          SafeArrayPutElement(array, &i, const_cast<double*>(&values[i]));
        }
        retVal->parray = array;
      }
      break;
    }
    case kUiaIsEnabledPropertyId:
      set_variant_bool(retVal, item.enabled);
      break;
    case kUiaIsKeyboardFocusablePropertyId:
      set_variant_bool(retVal, item.focusable);
      break;
    case kUiaHasKeyboardFocusPropertyId:
      set_variant_bool(retVal, item.focused);
      break;
    case kUiaIsControlElementPropertyId:
    case kUiaIsContentElementPropertyId:
      set_variant_bool(retVal, true);
      break;
    case kUiaIsOffscreenPropertyId:
      set_variant_bool(retVal, false);
      break;
    case kUiaProcessIdPropertyId:
      set_variant_int(retVal, static_cast<int>(GetCurrentProcessId()));
      break;
    case kUiaFrameworkIdPropertyId:
      set_variant_bstr(retVal, L"Win32");
      break;
    case kUiaAutomationIdPropertyId:
      set_variant_bstr(retVal, to_wide(item.id));
      break;
    default:
      break;
  }
  return S_OK;
}

HRESULT STDMETHODCALLTYPE SettingsUiaItem::Navigate(NavigateDirection direction,
                                                    IRawElementProviderFragment** retVal) {
  if (retVal == nullptr) {
    return E_POINTER;
  }
  *retVal = nullptr;
  if (root_ == nullptr) {
    return S_OK;
  }
  ui::AccessibleItem item;
  int index = -1;
  if (!current_item(item, index)) {
    return S_OK;
  }
  if (direction == NavigateDirection_Parent) {
    *retVal = static_cast<IRawElementProviderFragment*>(root_);
    root_->AddRef();
    return S_OK;
  }
  const std::vector<ui::AccessibleItem> list = root_->items();
  int target = -1;
  if (direction == NavigateDirection_NextSibling && index + 1 < static_cast<int>(list.size())) {
    target = index + 1;
  } else if (direction == NavigateDirection_PreviousSibling && index - 1 >= 0) {
    target = index - 1;
  }
  if (target >= 0) {
    *retVal = new SettingsUiaItem(root_, list[static_cast<std::size_t>(target)].id);
  }
  return S_OK;
}

HRESULT STDMETHODCALLTYPE SettingsUiaItem::GetRuntimeId(SAFEARRAY** retVal) {
  ui::AccessibleItem item;
  int index = -1;
  if (!current_item(item, index)) {
    return make_runtime_id(100000, retVal);
  }
  return make_runtime_id(1 + index, retVal);
}

HRESULT STDMETHODCALLTYPE SettingsUiaItem::get_BoundingRectangle(UiaRect* retVal) {
  if (retVal == nullptr) {
    return E_POINTER;
  }
  UiaRect rect{};
  ui::AccessibleItem item;
  int index = -1;
  if (current_item(item, index)) {
    const HWND hwnd = root_ != nullptr ? root_->hwnd() : nullptr;
    POINT top_left{item.bounds.x, item.bounds.y};
    if (hwnd != nullptr) {
      ClientToScreen(hwnd, &top_left);
    }
    rect.left = static_cast<double>(top_left.x);
    rect.top = static_cast<double>(top_left.y);
    rect.width = static_cast<double>(item.bounds.width);
    rect.height = static_cast<double>(item.bounds.height);
  }
  *retVal = rect;
  return S_OK;
}

HRESULT STDMETHODCALLTYPE SettingsUiaItem::SetFocus() {
  if (root_ != nullptr && root_->owner() != nullptr) {
    root_->owner()->focus_control(id_);
  }
  return S_OK;
}

HRESULT STDMETHODCALLTYPE SettingsUiaItem::get_FragmentRoot(
    IRawElementProviderFragmentRoot** retVal) {
  if (retVal == nullptr) {
    return E_POINTER;
  }
  if (root_ == nullptr) {
    *retVal = nullptr;
    return S_OK;
  }
  *retVal = static_cast<IRawElementProviderFragmentRoot*>(root_);
  root_->AddRef();
  return S_OK;
}

HRESULT STDMETHODCALLTYPE SettingsUiaItem::Invoke() {
  if (root_ == nullptr || root_->owner() == nullptr) {
    return E_FAIL;
  }
  return root_->owner()->invoke_control(id_) ? S_OK : UIA_E_ELEMENTNOTAVAILABLE;
}

HRESULT STDMETHODCALLTYPE SettingsUiaItem::Toggle() {
  if (root_ == nullptr || root_->owner() == nullptr) {
    return E_FAIL;
  }
  return root_->owner()->toggle_control(id_) ? S_OK : UIA_E_ELEMENTNOTENABLED;
}

HRESULT STDMETHODCALLTYPE SettingsUiaItem::SetValue(double val) {
  if (root_ == nullptr || root_->owner() == nullptr) {
    return E_FAIL;
  }
  return root_->owner()->set_control_range_value(id_, val) ? S_OK : UIA_E_ELEMENTNOTENABLED;
}

SettingsUiaRoot* root_from_unknown(IUnknown* unknown) {
  if (unknown == nullptr) {
    return nullptr;
  }
  return static_cast<SettingsUiaRoot*>(static_cast<IRawElementProviderSimple*>(unknown));
}

bool is_modifier_virtual_key(WPARAM key) {
  switch (key) {
    case VK_SHIFT:
    case VK_LSHIFT:
    case VK_RSHIFT:
    case VK_CONTROL:
    case VK_LCONTROL:
    case VK_RCONTROL:
    case VK_MENU:
    case VK_LMENU:
    case VK_RMENU:
    case VK_LWIN:
    case VK_RWIN:
      return true;
    default:
      return false;
  }
}

int current_modifier_mask() {
  int mask = 0;
  if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) {
    mask |= core::input::kModControl;
  }
  if ((GetKeyState(VK_MENU) & 0x8000) != 0) {
    mask |= core::input::kModAlt;
  }
  if ((GetKeyState(VK_SHIFT) & 0x8000) != 0) {
    mask |= core::input::kModShift;
  }
  if ((GetAsyncKeyState(VK_LWIN) & 0x8000) != 0 ||
      (GetAsyncKeyState(VK_RWIN) & 0x8000) != 0) {
    mask |= core::input::kModWin;
  }
  return mask;
}

std::vector<std::wstring> split_pipe_filter(std::string_view filter) {
  std::vector<std::wstring> parts;
  std::size_t start = 0;
  while (start <= filter.size()) {
    const std::size_t separator = filter.find('|', start);
    const std::size_t end = separator == std::string_view::npos ? filter.size() : separator;
    parts.push_back(to_wide(filter.substr(start, end - start)));
    if (separator == std::string_view::npos) {
      break;
    }
    start = separator + 1;
  }
  return parts;
}

std::wstring build_wide_filter(std::string_view filter) {
  // "JSON settings (*.json)|*.json|All files (*.*)|*.*" becomes the
  // double-NUL-terminated list the common file dialogs expect.
  std::wstring result;
  for (const std::wstring& part : split_pipe_filter(filter)) {
    result += part;
    result.push_back(L'\0');
  }
  result.push_back(L'\0');
  return result;
}

ui::UiKey map_virtual_key(WPARAM key) {
  switch (key) {
    case VK_TAB:
      return ui::UiKey::Tab;
    case VK_ESCAPE:
      return ui::UiKey::Escape;
    case VK_RETURN:
      return ui::UiKey::Enter;
    case VK_SPACE:
      return ui::UiKey::Space;
    case VK_UP:
      return ui::UiKey::Up;
    case VK_DOWN:
      return ui::UiKey::Down;
    case VK_LEFT:
      return ui::UiKey::Left;
    case VK_RIGHT:
      return ui::UiKey::Right;
    case VK_HOME:
      return ui::UiKey::Home;
    case VK_END:
      return ui::UiKey::End;
    case VK_PRIOR:
      return ui::UiKey::PageUp;
    case VK_NEXT:
      return ui::UiKey::PageDown;
    case VK_BACK:
      return ui::UiKey::Backspace;
    case VK_DELETE:
      return ui::UiKey::Delete;
    case VK_F4:
      return ui::UiKey::F4;
    case 'S':
      return ui::UiKey::S;
    case 'F':
      return ui::UiKey::F;
    case 'Z':
      return ui::UiKey::Z;
    case 'Y':
      return ui::UiKey::Y;
    default:
      return ui::UiKey::Other;
  }
}

}  // namespace

SettingsWindow::SettingsWindow(HINSTANCE instance, std::filesystem::path data_directory,
                               const core::settings::AppSettings& live,
                               core::localization::Language language, Callbacks callbacks,
                               bool is_portable,
                               const core::settings::AnalogClockSettings& analog_live)
    : instance_(instance),
      data_directory_(std::move(data_directory)),
      callbacks_(std::move(callbacks)),
      language_(language),
      live_settings_(live),
      analog_live_(analog_live),
      ui_store_(data_directory_),
      is_portable_(is_portable) {}

SettingsWindow::~SettingsWindow() {
  close();
  if (uia_root_ != nullptr) {
    SettingsUiaRoot* root = root_from_unknown(uia_root_);
    if (root != nullptr) {
      root->detach();
      root->Release();
    }
    uia_root_ = nullptr;
  }
  if (window_class_registered_) {
    UnregisterClassW(kSettingsClassName, instance_);
    window_class_registered_ = false;
  }
}

bool SettingsWindow::open(ui::SettingsPage page) {
  if (hwnd_ != nullptr) {
    show_page(page);
    activate();
    return true;
  }
  QueryPerformanceCounter(&qpc_start_);
  first_paint_recorded_ = false;

  ui_state_ = ui_store_.load();
  if (ui_state_.ui_language.has_value()) {
    language_ = *ui_state_.ui_language;
  }

  renderer_ = std::make_unique<render::SettingsRenderer>();
  if (!renderer_->ready()) {
    renderer_.reset();
    return false;
  }

  WNDCLASSEXW window_class{};
  window_class.cbSize = sizeof(window_class);
  window_class.style = CS_DBLCLKS;
  window_class.lpfnWndProc = &SettingsWindow::window_proc;
  window_class.hInstance = instance_;
  window_class.lpszClassName = kSettingsClassName;
  window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  window_class.hIcon = static_cast<HICON>(LoadImageW(
      instance_, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, GetSystemMetrics(SM_CXICON),
      GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR | LR_SHARED));
  window_class.hIconSm = static_cast<HICON>(LoadImageW(
      instance_, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
      GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR | LR_SHARED));
  if (RegisterClassExW(&window_class) != 0) {
    window_class_registered_ = true;
  } else if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
    renderer_.reset();
    return false;
  }

  const std::wstring title =
      to_wide(core::localization::get_string(language_, "settings.title"));
  hwnd_ = CreateWindowExW(0, kSettingsClassName, title.c_str(), WS_OVERLAPPEDWINDOW,
                          CW_USEDEFAULT, CW_USEDEFAULT, ui::metrics::kDesiredWidth,
                          ui::metrics::kDesiredHeight, nullptr, nullptr, instance_, this);
  if (hwnd_ == nullptr) {
    renderer_.reset();
    return false;
  }

  dpi_ = dpi_for_window(hwnd_);
  refresh_high_contrast();
  refresh_theme();

  ui::SettingsUiCallbacks ui_callbacks;
  ui_callbacks.preview_changed = callbacks_.preview_changed;
  ui_callbacks.apply_requested = callbacks_.apply_requested;
  ui_callbacks.native_preview_changed = callbacks_.native_preview_changed;
  ui_callbacks.native_apply_requested = callbacks_.native_apply_requested;
  ui_callbacks.widget_preview_renderer = callbacks_.widget_preview_renderer;
  ui_callbacks.clock_size_provider = callbacks_.clock_size_provider;
  ui_callbacks.language_changed = [this](core::localization::Language language) {
    language_ = language;
    ui_state_.ui_language = language;
    ui_store_.save(ui_state_);
    if (hwnd_ != nullptr) {
      const std::wstring new_title =
          to_wide(core::localization::get_string(language_, "settings.title"));
      SetWindowTextW(hwnd_, new_title.c_str());
    }
    apply_window_frame();
    if (callbacks_.language_changed) {
      callbacks_.language_changed(language);
    }
  };
  ui_callbacks.theme = ui_state_.theme;
  ui_callbacks.theme_changed = [this](core::settings::SettingsTheme theme) {
    ui_state_.theme = theme;
    ui_store_.save(ui_state_);
    refresh_theme();
    apply_window_frame();
    invalidate_scene();
  };
  ui_callbacks.reveal_clock_requested = callbacks_.reveal_clock_requested;
  ui_callbacks.position_applied = callbacks_.position_applied;
  ui_callbacks.installed_fonts_provider = [this] { return renderer_->installed_families(); };
  ui_callbacks.recent_colors = ui_state_.recent_colors;
  ui_callbacks.recent_colors_changed = [this](const std::vector<std::string>& colors) {
    ui_state_.recent_colors = colors;
    ui_store_.save(ui_state_);
  };
  ui_callbacks.monitors_provider = [] { return settings_monitor_choices(); };
  ui_callbacks.canonical_monitor_device_name = callbacks_.resolve_monitor_name;
  ui_callbacks.running_processes_provider = [] { return running_process_names(); };
  ui_callbacks.hotkey_availability_probe = [](int modifiers, int virtual_key) {
    return is_hotkey_combination_available(modifiers, virtual_key);
  };
  ui_callbacks.is_portable_provider = [this] { return is_portable_; };
  ui_callbacks.data_directory_provider = [this] {
    return utf8_from_wide(data_directory_.wstring());
  };
  ui_callbacks.executable_path_provider = [] { return executable_path_utf8(); };
  ui_callbacks.startup_registered_provider = [] { return startup_registration_registered(); };
  ui_callbacks.choose_export_path = [this] {
    return choose_file_path(true, "dialog.export.title", "dialog.export.filter");
  };
  ui_callbacks.choose_import_path = [this] {
    return choose_file_path(false, "dialog.import.title", "dialog.import.filter");
  };
  ui_callbacks.open_folder_requested = [](const std::string& path) {
    open_folder_in_explorer(path);
  };
  ui_callbacks.now_provider = [] { return current_local_datetime(); };
  ui_callbacks.close_requested = [this] {
    if (hwnd_ != nullptr) {
      PostMessageW(hwnd_, kCloseApprovedMessage, 0, 0);
    }
  };
  ui_callbacks.time_provider = [] {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    char buffer[32] = {};
    std::snprintf(buffer, sizeof(buffer), "%02u:%02u:%02u", static_cast<unsigned>(now.wHour),
                  static_cast<unsigned>(now.wMinute), static_cast<unsigned>(now.wSecond));
    return std::string(buffer);
  };
  // The live settings at the moment Settings opens seed the edit clone.
  ui_ = std::make_unique<ui::SettingsUi>(live_settings_, language_, dpi_, high_contrast_,
                                         *renderer_, std::move(ui_callbacks), analog_live_);
  ui_->set_high_contrast_colors(high_contrast_colors_);
  ui_->set_light_theme(light_theme_);
  ui_->show_page(page);
  apply_window_frame();
  fit_to_work_area(true);
  scene_valid_ = false;

  if (ui_state_.window_maximized) {
    ShowWindow(hwnd_, SW_SHOWMAXIMIZED);
  } else {
    ShowWindow(hwnd_, SW_SHOWNORMAL);
  }
  SetForegroundWindow(hwnd_);
  UpdateWindow(hwnd_);
  return true;
}

void SettingsWindow::activate() {
  if (hwnd_ == nullptr) {
    return;
  }
  if (IsIconic(hwnd_)) {
    ShowWindow(hwnd_, SW_RESTORE);
  } else {
    ShowWindow(hwnd_, SW_SHOW);
  }
  SetForegroundWindow(hwnd_);
}

void SettingsWindow::show_page(ui::SettingsPage page) {
  if (ui_ == nullptr) {
    return;
  }
  ui_->show_page(page);
  invalidate_scene();
}

void SettingsWindow::close() {
  if (hwnd_ != nullptr) {
    HWND window = hwnd_;
    DestroyWindow(window);
  }
}

void SettingsWindow::sync_window_from_live(const core::settings::AppSettings& live,
                                           unsigned window_fields) {
  if (ui_ != nullptr) {
    ui_->sync_window_from_live(live, window_fields);
    invalidate_scene();
  }
}

void SettingsWindow::sync_position_from_live(const core::settings::AppSettings& live) {
  if (ui_ != nullptr) {
    ui_->sync_position_from_live(live);
    invalidate_scene();
  }
}

void SettingsWindow::report_startup_registration(bool succeeded) {
  if (ui_ != nullptr) {
    ui_->report_startup_registration(succeeded);
    invalidate_scene();
  }
}

double SettingsWindow::first_paint_ms() const {
  if (!first_paint_recorded_) {
    return -1.0;
  }
  LARGE_INTEGER frequency{};
  QueryPerformanceFrequency(&frequency);
  if (frequency.QuadPart == 0) {
    return -1.0;
  }
  return static_cast<double>(qpc_first_paint_.QuadPart - qpc_start_.QuadPart) * 1000.0 /
         static_cast<double>(frequency.QuadPart);
}

std::vector<ui::AccessibleItem> SettingsWindow::accessible_items_snapshot() const {
  if (ui_ == nullptr) {
    return {};
  }
  return ui_->accessible_items();
}

void SettingsWindow::focus_control(const std::string& id) {
  if (ui_ != nullptr && ui_->focus_control(id)) {
    invalidate_scene();
  }
}

bool SettingsWindow::invoke_control(const std::string& id) {
  if (ui_ == nullptr || !ui_->invoke_control(id)) {
    return false;
  }
  invalidate_scene();
  if (built_width_ > 0 && built_height_ > 0) {
    ensure_scene(built_width_, built_height_);
  }
  return true;
}

bool SettingsWindow::toggle_control(const std::string& id) {
  if (ui_ == nullptr || !ui_->toggle_control(id)) {
    return false;
  }
  invalidate_scene();
  if (built_width_ > 0 && built_height_ > 0) {
    ensure_scene(built_width_, built_height_);
  }
  return true;
}

bool SettingsWindow::set_control_range_value(const std::string& id, double value) {
  if (ui_ == nullptr || !ui_->set_control_range_value(id, value)) {
    return false;
  }
  invalidate_scene();
  if (built_width_ > 0 && built_height_ > 0) {
    ensure_scene(built_width_, built_height_);
  }
  return true;
}

void SettingsWindow::ensure_scene(int width, int height) {
  if (ui_ == nullptr) {
    return;
  }
  if (!scene_valid_ || built_width_ != width || built_height_ != height) {
    ui_->build(width, height);
    built_width_ = width;
    built_height_ = height;
    scene_valid_ = true;
  }
}

void SettingsWindow::invalidate_scene() {
  scene_valid_ = false;
  if (hwnd_ != nullptr) {
    InvalidateRect(hwnd_, nullptr, FALSE);
  }
}

void SettingsWindow::apply_window_frame() {
  if (hwnd_ == nullptr) {
    return;
  }
  const BOOL dark = (!high_contrast_ && !light_theme_) ? TRUE : FALSE;
  DwmSetWindowAttribute(hwnd_, kDwmwaUseImmersiveDarkMode, &dark, sizeof(dark));
  const DWORD corner = kDwmwcpRound;
  DwmSetWindowAttribute(hwnd_, kDwmwaWindowCornerPreference, &corner, sizeof(corner));
}

void SettingsWindow::fit_to_work_area(bool center) {
  if (hwnd_ == nullptr) {
    return;
  }
  MONITORINFO monitor{};
  monitor.cbSize = sizeof(monitor);
  if (GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor) == FALSE) {
    return;
  }
  RECT window_rect{};
  RECT client_rect{};
  GetWindowRect(hwnd_, &window_rect);
  GetClientRect(hwnd_, &client_rect);
  const ui::Size frame{window_rect.right - window_rect.left -
                           (client_rect.right - client_rect.left),
                       window_rect.bottom - window_rect.top -
                           (client_rect.bottom - client_rect.top)};
  const int work_width = monitor.rcWork.right - monitor.rcWork.left;
  const int work_height = monitor.rcWork.bottom - monitor.rcWork.top;

  ui::Size requested;
  if (ui_state_.window_width.has_value() && ui_state_.window_height.has_value()) {
    requested = ui::Size{ui::metrics::px(*ui_state_.window_width, dpi_),
                         ui::metrics::px(*ui_state_.window_height, dpi_)};
  } else {
    requested = ui::Size{ui::metrics::px(ui::metrics::kDesiredWidth, dpi_),
                         ui::metrics::px(ui::metrics::kDesiredHeight, dpi_)};
  }
  const ui::Size client = ui::metrics::fit_client_size(
      dpi_, requested, ui::Size{work_width, work_height}, frame, ui::kSettingsTabCount);
  const int window_width = client.width + std::max(0, frame.width);
  const int window_height = client.height + std::max(0, frame.height);

  int x = window_rect.left;
  int y = window_rect.top;
  if (center) {
    x = monitor.rcWork.left + (work_width - window_width) / 2;
    y = monitor.rcWork.top + (work_height - window_height) / 2;
  } else {
    x = std::clamp(window_rect.left, monitor.rcWork.left,
                   std::max(monitor.rcWork.left, monitor.rcWork.right - window_width));
    y = std::clamp(window_rect.top, monitor.rcWork.top,
                   std::max(monitor.rcWork.top, monitor.rcWork.bottom - window_height));
  }
  SetWindowPos(hwnd_, nullptr, x, y, window_width, window_height,
               SWP_NOZORDER | SWP_NOACTIVATE);
  normal_client_width_ = client.width;
  normal_client_height_ = client.height;
}

void SettingsWindow::update_min_max_info(MINMAXINFO* info) const {
  if (info == nullptr || hwnd_ == nullptr) {
    return;
  }
  MONITORINFO monitor{};
  monitor.cbSize = sizeof(monitor);
  if (GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor) == FALSE) {
    return;
  }
  RECT window_rect{};
  RECT client_rect{};
  GetWindowRect(hwnd_, &window_rect);
  GetClientRect(hwnd_, &client_rect);
  const ui::Size frame{window_rect.right - window_rect.left -
                           (client_rect.right - client_rect.left),
                       window_rect.bottom - window_rect.top -
                           (client_rect.bottom - client_rect.top)};
  const ui::Size work{monitor.rcWork.right - monitor.rcWork.left,
                      monitor.rcWork.bottom - monitor.rcWork.top};
  const ui::Size minimum = ui::metrics::minimum_window_size(dpi_, work, frame,
                                                            ui::kSettingsTabCount);
  info->ptMinTrackSize.x = std::max(1L, static_cast<LONG>(minimum.width));
  info->ptMinTrackSize.y = std::max(1L, static_cast<LONG>(minimum.height));
}

void SettingsWindow::save_window_state() {
  if (!ui_state_.ui_language.has_value()) {
    ui_state_.ui_language = language_;
  }
  ui_state_.window_maximized = maximized_;
  if (normal_client_width_ > 0 && normal_client_height_ > 0 && dpi_ > 0) {
    const int dip_width =
        static_cast<int>(std::lround(normal_client_width_ * 96.0 / static_cast<double>(dpi_)));
    const int dip_height =
        static_cast<int>(std::lround(normal_client_height_ * 96.0 / static_cast<double>(dpi_)));
    ui_state_.window_width =
        std::clamp(dip_width, core::settings::UiStateStore::kMinSize,
                   core::settings::UiStateStore::kMaxSize);
    ui_state_.window_height =
        std::clamp(dip_height, core::settings::UiStateStore::kMinSize,
                   core::settings::UiStateStore::kMaxSize);
  }
  ui_store_.save(ui_state_);
}

void SettingsWindow::refresh_high_contrast() {
  high_contrast_ = read_high_contrast(high_contrast_colors_);
  if (ui_ != nullptr) {
    ui_->set_high_contrast_colors(high_contrast_colors_);
    ui_->set_high_contrast(high_contrast_);
  }
}

void SettingsWindow::refresh_theme() {
  system_light_ = read_system_prefers_light();
  light_theme_ = !high_contrast_ &&
                 (ui_state_.theme == core::settings::SettingsTheme::Light ||
                  (ui_state_.theme == core::settings::SettingsTheme::System && system_light_));
  if (ui_ != nullptr) {
    ui_->set_light_theme(light_theme_);
  }
}

std::optional<std::string> SettingsWindow::choose_file_path(bool save, const char* title_key,
                                                            const char* filter_key) {
  if (hwnd_ == nullptr) {
    return std::nullopt;
  }
  const std::wstring title = to_wide(core::localization::get_string(language_, title_key));
  const std::wstring filter =
      build_wide_filter(core::localization::get_string(language_, filter_key));
  std::wstring file_buffer(1024, L'\0');
  if (save) {
    const std::wstring default_name =
        to_wide(core::localization::get_string(language_, "dialog.export.fileName"));
    const std::size_t length = std::min(default_name.size(), file_buffer.size() - 1);
    std::copy_n(default_name.begin(), length, file_buffer.begin());
  }
  OPENFILENAMEW dialog{};
  dialog.lStructSize = sizeof(dialog);
  dialog.hwndOwner = hwnd_;
  dialog.lpstrFilter = filter.c_str();
  dialog.nFilterIndex = 1;
  dialog.lpstrFile = file_buffer.data();
  dialog.nMaxFile = static_cast<DWORD>(file_buffer.size());
  dialog.lpstrTitle = title.c_str();
  dialog.lpstrDefExt = L"json";
  dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR |
                 (save ? (OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST)
                       : (OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST));
  const BOOL chosen = save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog);
  if (chosen == FALSE) {
    return std::nullopt;
  }
  return wide_to_utf8(std::wstring(file_buffer.c_str()));
}

LRESULT CALLBACK SettingsWindow::window_proc(HWND window, UINT message, WPARAM wparam,
                                             LPARAM lparam) {
  SettingsWindow* settings = nullptr;
  if (message == WM_NCCREATE) {
    const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
    settings = static_cast<SettingsWindow*>(create->lpCreateParams);
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(settings));
  } else {
    settings = reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
  }
  if (settings != nullptr) {
    return settings->handle_message(window, message, wparam, lparam);
  }
  return DefWindowProcW(window, message, wparam, lparam);
}

LRESULT SettingsWindow::handle_message(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
  switch (message) {
    case WM_GETMINMAXINFO:
      update_min_max_info(reinterpret_cast<MINMAXINFO*>(lparam));
      return 0;
    case WM_SIZE: {
      if (wparam == SIZE_MAXIMIZED) {
        maximized_ = true;
      } else if (wparam == SIZE_RESTORED) {
        maximized_ = false;
        const int width = LOWORD(lparam);
        const int height = HIWORD(lparam);
        if (width > 0 && height > 0 && IsWindowVisible(window)) {
          normal_client_width_ = width;
          normal_client_height_ = height;
        }
      }
      invalidate_scene();
      return 0;
    }
    case WM_PAINT: {
      PAINTSTRUCT paint{};
      BeginPaint(window, &paint);
      if (ui_ != nullptr && renderer_ != nullptr) {
        RECT client{};
        GetClientRect(window, &client);
        const int width = client.right - client.left;
        const int height = client.bottom - client.top;
        if (width > 0 && height > 0) {
          ensure_scene(width, height);
          if (ui_->search_highlight_id().empty()) {
            if (search_highlight_timer_) {
              KillTimer(window, kSearchHighlightTimerId);
              search_highlight_timer_ = false;
            }
          } else if (!search_highlight_timer_) {
            SetTimer(window, kSearchHighlightTimerId, 1500, nullptr);
            search_highlight_timer_ = true;
          }
          if (renderer_->paint_to_window(ui_->scene(), window, dpi_) && !first_paint_recorded_) {
            QueryPerformanceCounter(&qpc_first_paint_);
            first_paint_recorded_ = true;
          }
        }
      }
      EndPaint(window, &paint);
      return 0;
    }
    case WM_ERASEBKGND:
      return 1;
    case WM_MOUSEMOVE: {
      if (ui_ == nullptr) {
        return 0;
      }
      const int x = GET_X_LPARAM(lparam);
      const int y = GET_Y_LPARAM(lparam);
      bool changed = ui_->mouse_move(x, y);
      if (!tracking_mouse_leave_) {
        TRACKMOUSEEVENT track{};
        track.cbSize = sizeof(track);
        track.dwFlags = TME_LEAVE;
        track.hwndTrack = window;
        if (TrackMouseEvent(&track) != FALSE) {
          tracking_mouse_leave_ = true;
        }
      }
      if (changed) {
        invalidate_scene();
      }
      return 0;
    }
    case WM_MOUSELEAVE:
      tracking_mouse_leave_ = false;
      if (ui_ != nullptr && ui_->mouse_leave()) {
        invalidate_scene();
      }
      return 0;
    case WM_LBUTTONDOWN: {
      if (ui_ == nullptr) {
        return 0;
      }
      SetFocus(window);
      SetCapture(window);
      const int x = GET_X_LPARAM(lparam);
      const int y = GET_Y_LPARAM(lparam);
      if (ui_->mouse_down(x, y)) {
        invalidate_scene();
      }
      return 0;
    }
    case WM_LBUTTONUP: {
      if (ui_ != nullptr) {
        const int x = GET_X_LPARAM(lparam);
        const int y = GET_Y_LPARAM(lparam);
        if (ui_->mouse_up(x, y)) {
          invalidate_scene();
        }
      }
      // Release the capture after the UI saw the button release: releasing
      // first posts WM_CAPTURECHANGED, which cancels the press.
      if (GetCapture() == window) {
        ReleaseCapture();
      }
      return 0;
    }
    case WM_CAPTURECHANGED:
      if (ui_ != nullptr && ui_->cancel_pointer_capture()) {
        invalidate_scene();
      }
      return 0;
    case WM_MOUSEWHEEL: {
      if (ui_ == nullptr) {
        return 0;
      }
      wheel_accumulator_ += GET_WHEEL_DELTA_WPARAM(wparam);
      const int notches = wheel_accumulator_ / WHEEL_DELTA;
      wheel_accumulator_ -= notches * WHEEL_DELTA;
      if (notches != 0) {
        POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
        ScreenToClient(window, &point);
        if (ui_->mouse_wheel(notches, point.x, point.y)) {
          invalidate_scene();
        }
      }
      return 0;
    }
    case WM_KEYDOWN: {
      if (ui_ == nullptr) {
        return 0;
      }
      const int modifiers = current_modifier_mask();
      if (ui_->hotkey_key_down(static_cast<int>(wparam), modifiers,
                               is_modifier_virtual_key(wparam), modifiers != 0)) {
        invalidate_scene();
        return 0;
      }
      const ui::UiKey key = map_virtual_key(wparam);
      const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
      const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
      const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
      if (ui_->key_down(key, ctrl, shift, alt)) {
        invalidate_scene();
      }
      return 0;
    }
    case WM_KEYUP: {
      if (ui_ != nullptr) {
        const int modifiers = current_modifier_mask();
        if (ui_->hotkey_key_up(static_cast<int>(wparam), modifiers,
                               (modifiers & core::input::kModWin) != 0)) {
          invalidate_scene();
        }
      }
      return 0;
    }
    case WM_SYSKEYDOWN: {
      if (ui_ != nullptr) {
        const int modifiers = current_modifier_mask();
        if (ui_->hotkey_key_down(static_cast<int>(wparam), modifiers,
                                 is_modifier_virtual_key(wparam), modifiers != 0)) {
          invalidate_scene();
          return 0;
        }
      }
      if (wparam == VK_F4 && (GetKeyState(VK_MENU) & 0x8000) != 0) {
        if (ui_ != nullptr) {
          ui_->request_close();
          invalidate_scene();
        }
        return 0;
      }
      break;
    }
    case WM_SYSKEYUP: {
      if (ui_ != nullptr) {
        const int modifiers = current_modifier_mask();
        if (ui_->hotkey_key_up(static_cast<int>(wparam), modifiers,
                               (modifiers & core::input::kModWin) != 0)) {
          invalidate_scene();
        }
      }
      break;
    }
    case WM_CHAR: {
      if (ui_ == nullptr) {
        return 0;
      }
      const wchar_t unit = static_cast<wchar_t>(wparam);
      if (unit >= 0x20 && unit != 0x7F) {
        const std::wstring wide(1, unit);
        if (ui_->char_input(wide_to_utf8(wide))) {
          invalidate_scene();
        }
      }
      return 0;
    }
    case WM_DPICHANGED: {
      const UINT new_dpi = HIWORD(wparam);
      if (new_dpi >= 48 && new_dpi <= 480) {
        dpi_ = static_cast<int>(new_dpi);
        if (ui_ != nullptr) {
          ui_->set_dpi(dpi_);
        }
      }
      const auto* suggested = reinterpret_cast<const RECT*>(lparam);
      if (suggested != nullptr) {
        SetWindowPos(window, nullptr, suggested->left, suggested->top,
                     suggested->right - suggested->left, suggested->bottom - suggested->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
      }
      apply_window_frame();
      invalidate_scene();
      return 0;
    }
    case WM_SETTINGCHANGE:
      refresh_high_contrast();
      refresh_theme();
      apply_window_frame();
      invalidate_scene();
      return 0;
    case WM_TIMER:
      if (static_cast<UINT_PTR>(wparam) == kSearchHighlightTimerId) {
        KillTimer(window, kSearchHighlightTimerId);
        search_highlight_timer_ = false;
        if (ui_ != nullptr && ui_->clear_search_highlight()) {
          invalidate_scene();
        }
        return 0;
      }
      break;
    case WM_DISPLAYCHANGE:
      invalidate_scene();
      return 0;
    case WM_GETOBJECT: {
      if (static_cast<LONG>(lparam) != kUiaRootObjectId) {
        break;
      }
      if (uia_root_ == nullptr) {
        auto* root = new SettingsUiaRoot(this, window);
        uia_root_ = static_cast<IUnknown*>(static_cast<IRawElementProviderSimple*>(root));
      }
      SettingsUiaRoot* root = root_from_unknown(uia_root_);
      if (root == nullptr) {
        break;
      }
      root->AddRef();
      const LRESULT result = UiaReturnRawElementProvider(
          window, wparam, lparam, static_cast<IRawElementProviderSimple*>(root));
      root->Release();
      return result;
    }
    case WM_CLOSE:
      if (ui_ != nullptr) {
        ui_->request_close();
        invalidate_scene();
        return 0;
      }
      DestroyWindow(window);
      return 0;
    case kCloseApprovedMessage:
      DestroyWindow(window);
      return 0;
    case WM_DESTROY: {
      save_window_state();
      if (uia_root_ != nullptr) {
        SettingsUiaRoot* root = root_from_unknown(uia_root_);
        if (root != nullptr) {
          root->detach();
          root->Release();
        }
        uia_root_ = nullptr;
      }
      ui_.reset();
      renderer_.reset();
      hwnd_ = nullptr;
      if (callbacks_.closed) {
        callbacks_.closed();
      }
      return 0;
    }
    default:
      break;
  }
  return DefWindowProcW(window, message, wparam, lparam);
}

}  // namespace desktop_clock::platform
