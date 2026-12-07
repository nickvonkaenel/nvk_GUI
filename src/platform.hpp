/* ReaImGui: ReaScript binding for Dear ImGui
 * Copyright (C) 2021-2025  Christian Fillion
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef REAIMGUI_PLATFORM_HPP
#define REAIMGUI_PLATFORM_HPP

#ifdef _WIN32
#  include <windows.h>
#else
#  include <swell/swell-types.h>
#endif

#include "window_rescue.hpp"

class HostViewport;
class Window;
struct ImGuiViewport;
struct ImVec2;
typedef int ImGuiMouseCursor;

namespace Platform {
  void install();
  Window *createWindow(ImGuiViewport *, HostViewport * = nullptr);
  void updateMonitors();
  // The displays as they are at this moment, asked afresh rather than taken
  // from the per-frame monitor list, in the coordinates SetNextWindowPos takes,
  // and which of them holds REAPER's main window (else the primary one).
  // False when the platform cannot answer that with certainty.
  bool currentMonitors(std::vector<WindowRescue::Monitor> *, size_t *preferred);
  HWND windowFromPoint(ImVec2 nativePoint);
  // One of our windows changed what windowFromPoint answers in a way the
  // platform does not announce (its level, or whether it takes the mouse).
  void windowsChanged();
  // Whether the point can be inside the window at all, from the window's own
  // geometry. False only when windowFromPoint could not return the window or
  // one of its children for the point.
  bool windowMayContainPoint(HWND, ImVec2 nativePoint);
  ImVec2 getCursorPos(); // in native coordinates
  void scalePosition(ImVec2 *, bool toHiDpi = false, const ImGuiViewport * = nullptr);
  float scaleForWindow(HWND);
  HCURSOR getCursor(ImGuiMouseCursor, bool splitter);
  HWND getCapture();
  bool isAppActive(); // whether REAPER is the foreground application
  bool modalActive(); // whether REAPER is showing a modal dialog
  void setCapture(HWND);
  void releaseCapture();
};

#endif
