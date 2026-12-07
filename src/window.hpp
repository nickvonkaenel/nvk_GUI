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

#ifndef REAIMGUI_WINDOW_HPP
#define REAIMGUI_WINDOW_HPP

#include "plugin_register.hpp"
#include "viewport.hpp"
#include "viewport_flags.hpp"
#include "win32_unicode.hpp"

#include <memory>
#include <optional>
#include <reaper_plugin.h>


class Renderer;
typedef int ImGuiKeyChord;
typedef int ImGuiMouseButton;
typedef int ImGuiViewportFlags;

class Window : public Viewport {
public:
  enum Accel {
#ifdef _WIN32
    PassToWindow = -20, // don't drop WM_SYSKEY*/VK_MENU
#else
    PassToWindow = -1,
#endif
    NotOurWindow = 0,
    EatKeystroke = 1,
  };

  static HINSTANCE s_instance;
  static Context *contextFromHwnd(HWND);

  Window(ImGuiViewport *, HostViewport * = nullptr);
  ~Window() override;

  // platform callbacks
  void destroy() override;
  void show() override;
  HWND nativeHandle() const override { return m_hwnd; }
  void setFocus() override;
  bool hasFocus() const override;
  bool isMinimized() const override;
  void onChanged() override {}
  bool canPresentNow() const override;

  void mouseDown(ImGuiMouseButton);
  void mouseUp(ImGuiMouseButton);
  void releaseMouse();
  // Docked in REAPER or embedded in a foreign parent: the platform window is
  // a child of a window we do not own, which sets its position and size.
  bool isHosted() const { return !!m_host; }
  bool isEmbedded() const { return m_host && !m_host->docker(); }
  // False once the native window received WM_DESTROY, which happens without
  // destroy() when the foreign parent of a hosted window is destroyed first.
  bool isAlive() const { return m_hwnd && !m_nativeDestroyed; }

  // Hands the left-button drag in progress over to the operating system's own
  // window-move tracking, the way dragging a title bar does. Returns false and
  // leaves the drag alone when the button was not pressed on this window, the
  // window is docked or embedded, or the platform cannot take over.
  bool startMove();

  // m_viewport->Flags plus the always-on-top state inherited from the
  // viewports this one was opened from (popups, menus and tooltips)
  ImGuiViewportFlags effectiveFlags() const;

  const char *getSwellClass() const;

protected:
  void releaseWheelModifiers();
  static constexpr const auto *CLASS_NAME {TEXT("reaper_nvkgui_context")};
  static LRESULT CALLBACK proc(HWND, unsigned int, WPARAM, LPARAM);

  void createSwellDialog();
  HWND parentHandle();

  virtual std::optional<LRESULT> handleMessage(unsigned int msg, WPARAM, LPARAM) = 0;
  virtual int handleAccelerator(MSG *);

  // Called by startMove with the left button down on this window. Once the
  // takeover is certain, the implementation must call mouseUp(Left) before
  // handing the pointer over: the platform keeps the release for itself, and
  // ImGui's item under the pointer (a text field, typically) has to stop
  // tracking the drag. Returns false, without releasing anything, when the
  // platform cannot take over.
  virtual bool platformStartMove() = 0;

  HWND m_hwnd;
  std::unique_ptr<Renderer> m_renderer;

private:
  static int hwndInfo(HWND, INT_PTR type);
  static int translateAccel(MSG *msg, accelerator_register_t *accel);
  ImGuiKeyChord heldModifiers(bool fromWheelEvent);
  void updateModifiers();
  void mouseWheel(bool horizontal, float delta);
  void transferCapture();
  void contextMenu(short x, short y);

  HostViewport *m_host;

  accelerator_register_t m_accel;
  PluginRegister m_accelReg;
  std::shared_ptr<PluginRegister> m_hwndInfo;

  int m_mouseDown;
  ImGuiKeyChord m_wheelModifiers {};
  bool m_noFocus;
  bool m_nativeDestroyed {};
};

#endif
