/* nvk_GUI: hosting a context's window inside a native parent window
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

#ifndef NVKGUI_EMBED_HPP
#define NVKGUI_EMBED_HPP

// An embed parent is a native window owned by someone else (a plug-in's
// editor area inside REAPER's FX window, for example) that a native extension
// registers under a string key with RegisterEmbedParent. A script asks for the
// key's dock node with GetEmbedDockID and docks its window there; the platform
// window of that dock node's viewport is then made a child of the registered
// parent and follows its size.
//
//   EmbedRegistry   process-wide: key -> parent, and which viewport hosts it.
//   EmbedList       per context: the dock nodes scripts asked for, and the
//                   hidden host window drawn into each (like Docker).
//   EmbedHost       the platform side of such a host window's viewport.
//
// The parent may be destroyed by its owner at any time after unregistering:
// unregistering detaches the hosted platform window synchronously, leaving a
// hidden top-level window that Dear ImGui destroys normally on the next frame.

#include "viewport.hpp"

#include <memory>
#include <string>
#include <vector>

using ImGuiID = unsigned int;
class EmbedHost;
class Window;
struct ImGuiViewport;

namespace EmbedRegistry {
  // parent == nullptr unregisters the key and detaches any hosted window
  // before returning. Returns false for an empty key, or on platforms without
  // embedding support when registering.
  bool setParent(const char *key, HWND parent);
  HWND parent(const std::string &key);
  // Whether a viewport currently sits inside the key's registered parent.
  bool isHosted(const char *key);
  // The context whose viewport claimed the key, if any.
  const Context *owner(const std::string &key);
  bool supported();
}

class EmbedList {
public:
  EmbedList();
  ~EmbedList();

  // The dock node id for the key, or 0 when no parent is registered for it
  // (or another context already hosts it). Marks the node as wanted.
  ImGuiID dockId(const char *key);
  void drawAll();
  // The key of the host window owning this viewport, or nullptr.
  const std::string *findByViewport(const ImGuiViewport *) const;

  static ImGuiID nodeIdFor(const std::string &key);
  static bool isEmbedNodeId(ImGuiID);

private:
  struct Entry {
    std::string key;
    ImGuiID nodeId, windowId;
    char windowTitle[32];
    int lastWanted; // frame count
  };

  // nodeIdFor, moved past the nodes of other keys' entries
  ImGuiID uniqueNodeIdFor(const std::string &key) const;
  void draw(Entry &);
  void removeStaleNodes();

  std::vector<std::unique_ptr<Entry>> m_entries;
};

class EmbedHost final : public HostViewport {
public:
  EmbedHost(const std::string &key, ImGuiViewport *);
  ~EmbedHost() override;

  const std::string &key() const { return m_key; }
  Window *window() const override { return m_window.get(); }
  bool attached() const { return m_parent != nullptr; }

  // Moves the platform window out of the parent and hides it. Safe to call
  // from outside a frame, from any context: touches native state only.
  void detach();

  void create() override;
  void destroy() override;
  HWND nativeHandle() const override;
  void show() override;
  void setPosition(ImVec2) override;
  ImVec2 getPosition() const override;
  void setSize(ImVec2) override;
  ImVec2 getSize() const override;
  void setFocus() override;
  bool hasFocus() const override;
  bool isMinimized() const override;
  void setTitle(const char *) override;
  void setAlpha(float) override;
  void update() override;
  float scaleFactor() const override;
  void onChanged() override;
  void setIME(ImGuiPlatformImeData *) override;
  bool canPresentNow() const override;

private:
  void reconcile();
  void attach(HWND parent);
  void fitToParent(bool force = false);

  std::string m_key;
  std::unique_ptr<Window> m_window;
  HWND m_parent;
};

#endif
