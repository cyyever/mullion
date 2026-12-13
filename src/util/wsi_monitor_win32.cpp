/*
 * This file is part of DXMT, Copyright (c) 2023 Feifan He
 *
 * Derived from a part of DXVK (originally under zlib License),
 * Copyright (c) 2017 Philip Rebohle
 * Copyright (c) 2019 Joshua Ashton
 *
 * See <https://github.com/doitsujin/dxvk/blob/master/LICENSE>
 */

#include "wsi_monitor.hpp"

#include "log/log.hpp"
#include "util_string.hpp"

#include <cstring>

#include <setupapi.h>
#include <ntddvdeo.h>
#include <cfgmgr32.h>

namespace mullion::wsi {

HMONITOR getDefaultMonitor() {
  return ::MonitorFromPoint({.x=0, .y=0}, MONITOR_DEFAULTTOPRIMARY);
}

struct MonitorEnumInfo {
  UINT iMonitorId;
  HMONITOR oMonitor;
};

static BOOL CALLBACK MonitorEnumProc(HMONITOR hmon, HDC hdc, LPRECT rect,
                                     LPARAM lp) {
  auto data = reinterpret_cast<MonitorEnumInfo *>(lp); // NOLINT(performance-no-int-to-ptr)

  if (data->iMonitorId--)
    return TRUE; /* continue */

  data->oMonitor = hmon;
  return FALSE; /* stop */
}

HMONITOR enumMonitors(uint32_t index) {
  MonitorEnumInfo info;
  info.iMonitorId = index;
  info.oMonitor = nullptr;

  ::EnumDisplayMonitors(nullptr, nullptr, &MonitorEnumProc,
                        reinterpret_cast<LPARAM>(&info));

  return info.oMonitor;
}

bool getDisplayName(HMONITOR hMonitor, WCHAR (&Name)[32]) {
  // Query monitor info to get the device name
  ::MONITORINFOEXW monInfo;
  monInfo.cbSize = sizeof(monInfo);

  if (!::GetMonitorInfoW(hMonitor, reinterpret_cast<MONITORINFO *>(&monInfo))) {
    Logger::err("Win32 WSI: getDisplayName: Failed to query monitor info");
    return false;
  }

  std::memcpy(Name, monInfo.szDevice, sizeof(Name));

  return true;
}

bool getDesktopCoordinates(HMONITOR hMonitor, RECT &rect) {
  ::MONITORINFOEXW monInfo;
  monInfo.cbSize = sizeof(monInfo);

  if (!::GetMonitorInfoW(hMonitor, reinterpret_cast<MONITORINFO *>(&monInfo))) {
    Logger::err("Win32 WSI: getDisplayName: Failed to query monitor info");
    return false;
  }

  rect = monInfo.rcMonitor;

  return true;
}

static inline void convertMode(const DEVMODEW &mode, WsiMode &outMode) {
  outMode.width = mode.dmPelsWidth;
  outMode.height = mode.dmPelsHeight;
  outMode.refreshRate = WsiRational{.numerator=mode.dmDisplayFrequency * 1000, .denominator=1000};
  outMode.bitsPerPixel = mode.dmBitsPerPel;
  outMode.interlaced = mode.dmDisplayFlags & DM_INTERLACED;
}

static inline bool retrieveDisplayMode(HMONITOR hMonitor, DWORD modeNumber,
                                       WsiMode &mode) {
  // Query monitor info to get the device name
  ::MONITORINFOEXW monInfo;
  monInfo.cbSize = sizeof(monInfo);

  if (!::GetMonitorInfoW(hMonitor, reinterpret_cast<MONITORINFO *>(&monInfo))) {
    Logger::err("Win32 WSI: retrieveDisplayMode: Failed to query monitor info");
    return false;
  }

  DEVMODEW devMode = {};
  devMode.dmSize = sizeof(devMode);

  if (!::EnumDisplaySettingsW(monInfo.szDevice, modeNumber, &devMode))
    return false;

  convertMode(devMode, mode);

  return true;
}

bool getDisplayMode(HMONITOR hMonitor, uint32_t modeNumber, WsiMode &mode) {
  return retrieveDisplayMode(hMonitor, modeNumber, mode);
}

bool getCurrentDisplayMode(HMONITOR hMonitor, WsiMode &mode) {
  return retrieveDisplayMode(hMonitor, ENUM_CURRENT_SETTINGS, mode);
}

bool getDesktopDisplayMode(HMONITOR hMonitor, WsiMode &mode) {
  return retrieveDisplayMode(hMonitor, ENUM_REGISTRY_SETTINGS, mode);
}

} // namespace mullion::wsi