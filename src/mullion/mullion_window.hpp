#pragma once

#include "Metal.hpp"
#include "mullion_pacing.hpp"
#include "winemetal.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <windows.h>

namespace mullion {

inline constexpr UINT kWmMacDrvRemoteLayerPos = 0x80001002u;
inline constexpr UINT kWmMacDrvRemoteLayerSize = 0x80001003u;

// True when the top-level window owning `hWindow`'s macOS NSWindow belongs to
// the current process. Cross-process child HWNDs (e.g. WebView2 / Chromium GPU
// subprocesses) have no local WineWindow in `[NSApp windows]`.
inline bool
isTopLevelWindowLocal(HWND hWindow) {
  if (!hWindow)
    return false;
  HWND top_level = GetAncestor(hWindow, GA_ROOT);
  if (!top_level)
    return false;
  DWORD owner_pid = 0;
  GetWindowThreadProcessId(top_level, &owner_pid);
  return owner_pid != 0 && owner_pid == GetCurrentProcessId();
}

// True when the host process's winemac.drv advertises CALayerHost remote layer
// hosting for `hWindow`'s top-level window.
inline bool
supportsRemoteMetalLayer(HWND hWindow) {
  if (!hWindow)
    return false;
  HWND top_level = GetAncestor(hWindow, GA_ROOT);
  if (!top_level)
    return false;
  return GetPropW(top_level, L"__wine_mac_remote_layer_v1") != nullptr;
}

// where a window's client area is (WMTWindowPlacement), in pixels no DPI awareness has scaled
inline WMTWindowPlacement
windowPlacement(HWND hWindow) {
  auto awareness = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  auto top_level = GetAncestor(hWindow, GA_ROOT);
  RECT client{}, around{}, win_rect{};
  GetClientRect(hWindow, &client);
  GetClientRect(top_level, &around);
  GetWindowRect(top_level, &win_rect);
  MapWindowPoints(hWindow, top_level, reinterpret_cast<POINT *>(&client), 2);
  WMTWindowPlacement placement{
      (uint64_t)(uintptr_t)top_level,
      client.left,
      client.top,
      client.right - client.left,
      client.bottom - client.top,
      around.right,
      around.bottom,
      win_rect.right - win_rect.left,
      win_rect.bottom - win_rect.top,
      (uint32_t)GetSystemMetrics(SM_CXSCREEN),
      (uint32_t)GetSystemMetrics(SM_CYSCREEN),
  };
  SetThreadDpiAwarenessContext(awareness);
  return placement;
}

// keeps a Metal view where its window's client area is, for a Wine whose views do not follow their windows
class WindowFollower {
public:
  ~WindowFollower() {
    detachRemote();
  }

  // the placement to make the window's view with
  WMTWindowPlacement
  placement(HWND hWindow) {
    return placement_ = windowPlacement(hWindow);
  }

  void
  detachRemote() {
    if (remote_context_id_ != 0 && remote_top_level_ != nullptr) {
      SendNotifyMessageW(remote_top_level_, kWmMacDrvRemoteLayerSize, remote_context_id_, 0);
      remote_attached_ = false;
    }
    remote_context_id_ = 0;
    remote_top_level_ = nullptr;
  }

  // after the view is made, and before each frame is presented
  void
  follow(HWND hWindow, WMT::Object view, bool created = false, uint32_t remote_context_id = 0) {
    if (created) {
      follows_ = view && WMT::SetMetalViewPlacement(view, placement_);
      remote_context_id_ = remote_context_id;
      remote_top_level_ =
          remote_context_id != 0 ? reinterpret_cast<HWND>(static_cast<uintptr_t>(placement_.top_level)) : nullptr; // NOLINT(performance-no-int-to-ptr)
      remote_attached_ = false;
      if (remote_context_id_ != 0 && remote_top_level_ != nullptr && IsWindowVisible(hWindow) && !IsIconic(hWindow) &&
          placement_.width > 0 && placement_.height > 0) {
        notifyRemotePlacement(remote_top_level_, placement_);
        remote_attached_ = true;
      }
      return;
    }
    if (!follows_)
      return;
    if (remote_context_id_ != 0) {
      if (!IsWindowVisible(hWindow) || IsIconic(hWindow)) {
        if (remote_attached_ && remote_top_level_ != nullptr) {
          SendNotifyMessageW(remote_top_level_, kWmMacDrvRemoteLayerSize, remote_context_id_, 0);
          remote_attached_ = false;
        }
        return;
      }
      auto now = windowPlacement(hWindow);
      if (now.width <= 0 || now.height <= 0 || now.top_level == 0)
        return;
      if (remote_attached_ && !memcmp(&now, &placement_, sizeof(now)))
        return;
      auto *new_top = reinterpret_cast<HWND>(static_cast<uintptr_t>(now.top_level)); // NOLINT(performance-no-int-to-ptr)
      if (remote_top_level_ != nullptr && remote_top_level_ != new_top && remote_attached_)
        SendNotifyMessageW(remote_top_level_, kWmMacDrvRemoteLayerSize, remote_context_id_, 0);
      remote_top_level_ = new_top;
      placement_ = now;
      WMT::SetMetalViewPlacement(view, now);
      notifyRemotePlacement(remote_top_level_, now);
      remote_attached_ = true;
      return;
    }
    if (IsIconic(hWindow))
      return;
    auto now = windowPlacement(hWindow);
    if (now.width <= 0 || now.height <= 0)
      return;
    if (!memcmp(&now, &placement_, sizeof(now)))
      return;
    placement_ = now;
    WMT::SetMetalViewPlacement(view, now);
  }

private:
  void
  notifyRemotePlacement(HWND top_level, const WMTWindowPlacement &p) const {
    auto x = static_cast<int16_t>(std::clamp(p.x, -32768, 32767));
    auto y = static_cast<int16_t>(std::clamp(p.y, -32768, 32767));
    auto w = static_cast<uint16_t>(std::clamp(p.width, 0, 65535));
    auto h = static_cast<uint16_t>(std::clamp(p.height, 0, 65535));
    SendNotifyMessageW(top_level, kWmMacDrvRemoteLayerPos, remote_context_id_, MAKELPARAM(x, y));
    SendNotifyMessageW(top_level, kWmMacDrvRemoteLayerSize, remote_context_id_, MAKELPARAM(w, h));
  }

  WMTWindowPlacement placement_{};
  HWND remote_top_level_ = nullptr;
  uint32_t remote_context_id_ = 0;
  bool remote_attached_ = false;
  bool follows_ = false;
};

// the screen a swap chain's window is on, whose refreshes its frames are paced on (WMTGetScreenTiming). it is read
// at the first frame, again once kScreenReread has passed, and after reread(): a window moves to another screen, and
// a screen changes its mode, without telling the swap chain
class WindowScreen {
public:
  // before each frame. without a view (frames drawn through GDI), the display the window's monitor is: the primary
  // one or the other
  bool
  follow(HWND hWindow, WMT::Object view) {
    auto now = std::chrono::steady_clock::now();
    if (!ScreenRereadDue(!read_, std::chrono::duration<double>(now - read_at_).count()))
      return false;
    read_ = true;
    read_at_ = now;
    timing_ = {};
    if (!view) {
      bool primary =
          MonitorFromWindow(hWindow, MONITOR_DEFAULTTOPRIMARY) == MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
      timing_.display_id = primary ? WMTGetPrimaryDisplayId() : WMTGetSecondaryDisplayId();
    }
    WMTGetScreenTiming(view.handle, &timing_);
    return true;
  }
  // read it again at the next frame: the buffers, and with them maybe the display mode, changed
  void
  reread() {
    read_ = false;
  }
  // the rate the screen refreshes at; 0 unknown
  double
  rate() const {
    return ScreenRefreshRate(timing_.mode_refresh_rate, timing_.minimum_refresh_interval);
  }
  // the rate a frame is paced on, in full screen or not (PacingRate); 0 for none
  double
  pacingRate(bool full_screen) const {
    return PacingRate(
        rate(), timing_.minimum_refresh_interval, timing_.maximum_refresh_interval, timing_.update_granularity,
        full_screen
    );
  }
  // the rate of the display mode Wine reports as `reported` (DisplayModeRate)
  double
  modeRate(double reported) const {
    return DisplayModeRate(reported, timing_.mode_refresh_rate, rate());
  }

private:
  WMTScreenTiming timing_{};
  bool read_ = false;
  std::chrono::steady_clock::time_point read_at_{};
};

inline uint32_t
occludedPresentIntervalMs(double refresh_rate_hz) {
  if (!(refresh_rate_hz >= 1.0 && refresh_rate_hz <= 1000.0))
    return 16;
  return std::clamp<uint32_t>(static_cast<uint32_t>(std::lround(1000.0 / refresh_rate_hz)), 1u, 100u);
}

inline bool
isWindowPropOccluded(HWND hWindow) {
  if (!hWindow)
    return false;
  HWND top_level = GetAncestor(hWindow, GA_ROOT);
  return GetPropW(top_level ? top_level : hWindow, L"__wine_mac_occluded") != nullptr;
}

inline bool
isWindowOccluded(HWND hWindow, WMT::Object view, bool minimized) {
  if (minimized)
    return true;
  if (view)
    return WMT::IsMetalViewOccluded(view);
  return isWindowPropOccluded(hWindow);
}

inline void
waitWindowVisible(HWND hWindow, WMT::Object view, uint32_t timeout_ms) {
  if (view && WMT::IsMetalViewOccluded(view)) {
    WMT::WaitMetalViewVisible(view, timeout_ms);
    return;
  }
  for (uint32_t waited = 0; waited < timeout_ms;) {
    bool occluded = view ? WMT::IsMetalViewOccluded(view) : isWindowPropOccluded(hWindow);
    if ((!hWindow || !IsIconic(hWindow)) && !occluded)
      break;
    uint32_t step = std::min<uint32_t>(timeout_ms - waited, 4);
    Sleep(step);
    waited += step;
  }
}

} // namespace mullion
