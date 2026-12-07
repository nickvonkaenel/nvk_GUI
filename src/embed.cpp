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

#include "embed.hpp"

#include "context.hpp"
#include "platform.hpp"
#include "window.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <unordered_map>

#ifndef _WIN32
#  include <swell/swell.h>
#endif

namespace {
  struct Slot {
    HWND parent {};
    EmbedHost *host {}; // the viewport sitting in parent, if any
  };

  // Main thread only, like everything touching windows.
  std::unordered_map<std::string, Slot> &slots()
  {
    static std::unordered_map<std::string, Slot> map;
    return map;
  }

  // Frames a node stays alive without a script asking for it. Long enough to
  // survive a script skipping a frame, short enough to undock its windows
  // soon after the script stops embedding them.
  constexpr int STALE_FRAMES {30};

  // Embed node ids carry this tag in their top bits so that nodes persisted
  // in the context's ini file by an earlier session can be recognized and
  // removed: their parents (and keys) no longer exist.
  constexpr ImGuiID NODE_TAG_MASK {0xFF000000}, NODE_TAG {0xE5000000};
}

bool EmbedRegistry::supported()
{
#if defined(_WIN32) || defined(__APPLE__)
  return true;
#else
  // Linux: REAPER hands CLAP editors an X11 window id (and SWELL's GDK
  // windows cannot be reparented into a foreign X11 window). Unsupported for
  // now; native callers keep their own fallback UI there.
  return false;
#endif
}

bool EmbedRegistry::setParent(const char *key, HWND parent)
{
  if(!key || !*key)
    return false;

  auto &map {slots()};
  if(!parent) {
    const auto it {map.find(key)};
    if(it == map.end())
      return true;
    // Detach before forgetting: the caller may destroy the parent as soon as
    // this returns.
    if(EmbedHost *host {it->second.host})
      host->detach();
    map.erase(it);
    return true;
  }

  if(!supported())
    return false;

  Slot &slot {map[key]};
  if(slot.parent != parent && slot.host)
    slot.host->detach(); // re-attached to the new parent at its next update
  slot.parent = parent;
  return true;
}

HWND EmbedRegistry::parent(const std::string &key)
{
  const auto &map {slots()};
  const auto it {map.find(key)};
  return it == map.end() ? nullptr : it->second.parent;
}

bool EmbedRegistry::isHosted(const char *key)
{
  if(!key)
    return false;
  const auto &map {slots()};
  const auto it {map.find(key)};
  return it != map.end() && it->second.host && it->second.host->attached();
}

const Context *EmbedRegistry::owner(const std::string &key)
{
  const auto &map {slots()};
  const auto it {map.find(key)};
  return it == map.end() || !it->second.host ?
    nullptr : it->second.host->context();
}

// EmbedList

EmbedList::EmbedList() = default;
EmbedList::~EmbedList() = default;

ImGuiID EmbedList::nodeIdFor(const std::string &key)
{
  // ImHashData, not ImHashStr: the key is opaque, so "###" must not reset it.
  char seed[] {"nvkgui_embed"};
  const ImGuiID hash {ImHashData(key.data(), key.size(), ImHashStr(seed))};
  return (hash & ~NODE_TAG_MASK) | NODE_TAG;
}

ImGuiID EmbedList::uniqueNodeIdFor(const std::string &key) const
{
  // The tag leaves 24 bits of hash: probe past another key's node.
  ImGuiID id {nodeIdFor(key)};
  while(std::any_of(m_entries.begin(), m_entries.end(),
      [id](const auto &entry) { return entry->nodeId == id; }))
    id = ((id + 1) & ~NODE_TAG_MASK) | NODE_TAG;
  return id;
}

bool EmbedList::isEmbedNodeId(const ImGuiID id)
{
  return (id & NODE_TAG_MASK) == NODE_TAG;
}

ImGuiID EmbedList::dockId(const char *key)
{
  if(!key || !*key)
    return 0;
  // DockSpace does nothing without docking, and DockBuilderAddNode would then
  // use the node it failed to create.
  if(!(ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_DockingEnable))
    return 0;

  const std::string keyStr {key};
  if(!EmbedRegistry::parent(keyStr))
    return 0;
  const Context *owner {EmbedRegistry::owner(keyStr)};
  if(owner && owner != Context::current())
    return 0;

  const int frame {ImGui::GetFrameCount()};
  auto it {std::find_if(m_entries.begin(), m_entries.end(),
    [&keyStr](const auto &entry) { return entry->key == keyStr; })};
  if(it == m_entries.end()) {
    auto entry {std::make_unique<Entry>()};
    entry->key = keyStr;
    entry->nodeId = uniqueNodeIdFor(keyStr);
    snprintf(entry->windowTitle, sizeof(entry->windowTitle),
      "nvkgui_embed_%08X", entry->nodeId);
    entry->windowId = ImHashStr(entry->windowTitle);
    it = m_entries.insert(m_entries.end(), std::move(entry));
  }

  Entry &entry {**it};
  entry.lastWanted = frame;
  // The host window draws the dock space from the next frame on. Create the
  // node now so that SetNextWindowDockID finds a dock space this frame
  // instead of making a floating node of its own.
  if(!ImGui::DockBuilderGetNode(entry.nodeId))
    ImGui::DockBuilderAddNode(entry.nodeId, ImGuiDockNodeFlags_DockSpace);
  return entry.nodeId;
}

const std::string *EmbedList::findByViewport(const ImGuiViewport *viewport) const
{
  const auto *viewportPrivate {static_cast<const ImGuiViewportP *>(viewport)};
  if(ImGuiWindow *userWindow {viewportPrivate->Window}) {
    for(const auto &entry : m_entries) {
      if(entry->windowId == userWindow->ID)
        return &entry->key;
    }
  }
  return nullptr;
}

void EmbedList::drawAll()
{
  const int frame {ImGui::GetFrameCount()};
  m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(),
    [frame](const auto &entry) {
      if(frame - entry->lastWanted <= STALE_FRAMES)
        return false;
      ImGui::DockBuilderRemoveNode(entry->nodeId); // undocks its windows
      return true;
    }), m_entries.end());

  for(const auto &entry : m_entries)
    draw(*entry);

  removeStaleNodes();
}

void EmbedList::draw(Entry &entry)
{
  const HWND parent {EmbedRegistry::parent(entry.key)};
  const Context *owner {EmbedRegistry::owner(entry.key)};
  if(!parent || (owner && owner != Context::current())) {
    // Keep the node, and the script's window docked (hidden) in it, until
    // the parent comes back or the script stops asking. Letting the node go
    // would undock the window into a floating one.
    ImGui::DockSpace(entry.nodeId, {0.f, 0.f}, ImGuiDockNodeFlags_KeepAliveOnly);
    return;
  }

  constexpr ImGuiWindowFlags windowFlags {
    ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
    ImGuiWindowFlags_NoFocusOnAppearing |
    ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus |
    ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings
  };

  // No tab bar or title: the parent frames the window. Users cannot split,
  // undock or drop other windows into it.
  constexpr ImGuiDockNodeFlags dockSpaceFlags {
    static_cast<ImGuiDockNodeFlags>(ImGuiDockNodeFlags_NoTabBar) |
    static_cast<ImGuiDockNodeFlags>(ImGuiDockNodeFlags_NoDockingSplit) |
    static_cast<ImGuiDockNodeFlags>(ImGuiDockNodeFlags_NoUndocking) |
    static_cast<ImGuiDockNodeFlags>(ImGuiDockNodeFlags_NoResize) |
    static_cast<ImGuiDockNodeFlags>(ImGuiDockNodeFlags_NoWindowMenuButton) |
    static_cast<ImGuiDockNodeFlags>(ImGuiDockNodeFlags_NoCloseButton) |
    static_cast<ImGuiDockNodeFlags>(ImGuiDockNodeFlags_NoDockingOverMe)
  };

  // Until a viewport exists, start the host window over the parent so the
  // platform window is created at the right size. Afterwards EmbedHost
  // reports the parent's geometry (see EmbedHost::onChanged).
  ImGuiWindow *hostWindow {ImGui::FindWindowByID(entry.windowId)};
  const bool hosted {hostWindow && hostWindow->ViewportOwned &&
    hostWindow->Viewport && hostWindow->Viewport->PlatformUserData};
  if(!hosted) {
    RECT rect;
    GetClientRect(parent, &rect);
    POINT origin {};
    ClientToScreen(parent, &origin);
    ImVec2 pos {static_cast<float>(origin.x), static_cast<float>(origin.y)};
    Platform::scalePosition(&pos, false);
    ImVec2 size {static_cast<float>(rect.right - rect.left),
                 static_cast<float>(rect.bottom - rect.top)};
#ifndef __APPLE__
    const float scale {Platform::scaleForWindow(parent)};
    size.x /= scale, size.y /= scale;
#endif
    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImMax(size, ImVec2 {1.f, 1.f}), ImGuiCond_Always);
  }

  // Never merged into another viewport: this one must stay a window of its own
  // to be reparented.
  ImGuiWindowClass windowClass;
  windowClass.ViewportFlagsOverrideSet = ImGuiViewportFlags_NoAutoMerge;
  ImGui::SetNextWindowClass(&windowClass);

  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.f, 0.f});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
  const bool visible {ImGui::Begin(entry.windowTitle, nullptr, windowFlags)};
  ImGui::PopStyleVar(3);
  if(visible)
    ImGui::DockSpace(entry.nodeId, {0.f, 0.f}, dockSpaceFlags);
  ImGui::End();
}

void EmbedList::removeStaleNodes()
{
  // Nodes left by an earlier session (from the ini file) or by an entry that
  // went away without removing its node would keep their windows hidden.
  ImGuiDockContext &dc {ImGui::GetCurrentContext()->DockContext};
  ImVector<ImGuiID> stale;
  for(const ImGuiStoragePair &pair : dc.Nodes.Data) {
    const auto *node {static_cast<const ImGuiDockNode *>(pair.val_p)};
    if(!node || !node->IsRootNode() || !isEmbedNodeId(node->ID))
      continue;
    const bool live {std::any_of(m_entries.begin(), m_entries.end(),
      [node](const auto &entry) { return entry->nodeId == node->ID; })};
    if(!live)
      stale.push_back(node->ID);
  }
  for(const ImGuiID id : stale)
    ImGui::DockBuilderRemoveNode(id);
}

// EmbedHost

EmbedHost::EmbedHost(const std::string &key, ImGuiViewport *viewport)
  : HostViewport {viewport}, m_key {key},
    m_window {Platform::createWindow(viewport, this)}, m_parent {}
{
}

EmbedHost::~EmbedHost()
{
  auto &map {slots()};
  if(const auto it {map.find(m_key)}; it != map.end() && it->second.host == this)
    it->second.host = nullptr;
}

void EmbedHost::create()
{
  m_window->create();
  m_viewport->PlatformHandle = m_window->nativeHandle();
  reconcile();
}

void EmbedHost::destroy()
{
  detach();
  auto &map {slots()};
  if(const auto it {map.find(m_key)}; it != map.end() && it->second.host == this)
    it->second.host = nullptr;

  m_viewport->PlatformHandle = nullptr;
  m_window->destroy();

  // like DockerHost::destroy: let a later viewport for this window be created
  m_viewport->Size = {}, m_viewport->Flags &= ~ImGuiViewportFlags_IsMinimized;
}

void EmbedHost::reconcile()
{
  if(!m_window->isAlive()) {
    m_parent = nullptr;
    return;
  }

  auto &map {slots()};
  const auto it {map.find(m_key)};
  HWND wanted {};
  if(it != map.end() && (!it->second.host || it->second.host == this))
    wanted = it->second.parent;

  if(wanted == m_parent)
    return;

  detach();
  if(wanted) {
    it->second.host = this;
    attach(wanted);
  }
}

void EmbedHost::attach(HWND parent)
{
  HWND hwnd {m_window->nativeHandle()};

#ifdef _WIN32
  // A child window: no frame, no owner, clipped to the parent, never layered
  // or topmost (WS_EX_LAYERED children require a manifest and Windows 8).
  ShowWindow(hwnd, SW_HIDE);
  LONG_PTR style {GetWindowLongPtr(hwnd, GWL_STYLE)};
  style &= ~(WS_POPUP | WS_OVERLAPPEDWINDOW | WS_DLGFRAME | WS_BORDER);
  style |= WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
  SetWindowLongPtr(hwnd, GWL_STYLE, style);
  LONG_PTR exStyle {GetWindowLongPtr(hwnd, GWL_EXSTYLE)};
  exStyle &= ~(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW |
               WS_EX_APPWINDOW | WS_EX_DLGMODALFRAME | WS_EX_TRANSPARENT);
  SetWindowLongPtr(hwnd, GWL_EXSTYLE, exStyle);
  SetParent(hwnd, parent);
#else
  // SWELL: the window is the content view of a top-level dialog; SetParent
  // moves the view into the parent (any NSView, SWELL's or not) and destroys
  // the dialog's now empty NSWindow. The renderer stays attached to the view,
  // as when REAPER docks a window (DockerHost).
  SetParent(hwnd, parent);
#endif

  m_parent = parent;
  // Forced: reparenting keeps the window's old offset, which is not
  // necessarily the parent's origin.
  fitToParent(true);
  ShowWindow(hwnd, SW_SHOWNA);
}

void EmbedHost::detach()
{
  if(!m_parent)
    return;
  m_parent = nullptr;

  if(!m_window->isAlive())
    return;

  HWND hwnd {m_window->nativeHandle()};
  if(Platform::getCapture() == hwnd)
    Platform::releaseCapture();
  ShowWindow(hwnd, SW_HIDE);

#ifdef _WIN32
  SetParent(hwnd, nullptr);
  LONG_PTR style {GetWindowLongPtr(hwnd, GWL_STYLE)};
  style &= ~WS_CHILD;
  style |= WS_POPUP;
  SetWindowLongPtr(hwnd, GWL_STYLE, style);
  SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE |
    SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
#else
  // SWELL makes a hidden top-level window around the view (the view was
  // hidden first, and SWELL does not order the new window front).
  SetParent(hwnd, nullptr);
#endif
}

void EmbedHost::fitToParent(const bool force)
{
  if(!m_parent || !m_window->isAlive())
    return;

  // Client rects only: SWELL's screen rects are flipped on macOS, and the
  // window always sits at the parent's origin.
  RECT parentRect, ownRect;
  HWND hwnd {m_window->nativeHandle()};
  GetClientRect(m_parent, &parentRect);
  GetClientRect(hwnd, &ownRect);
  const int width  {parentRect.right - parentRect.left},
            height {std::abs(parentRect.bottom - parentRect.top)};
  if(!force && ownRect.right - ownRect.left == width &&
      std::abs(ownRect.bottom - ownRect.top) == height)
    return;

  SetWindowPos(hwnd, nullptr, 0, 0, width, height,
    SWP_NOZORDER | SWP_NOACTIVATE);
}

HWND EmbedHost::nativeHandle() const
{
  return m_window->nativeHandle();
}

void EmbedHost::show()
{
  m_window->show(); // a no-op for hosted windows: attach shows it
}

void EmbedHost::setPosition(ImVec2)
{
}

ImVec2 EmbedHost::getPosition() const
{
  return m_window->getPosition();
}

void EmbedHost::setSize(ImVec2)
{
}

ImVec2 EmbedHost::getSize() const
{
  return m_window->getSize();
}

void EmbedHost::setFocus()
{
  if(m_parent)
    m_window->setFocus();
}

bool EmbedHost::hasFocus() const
{
  return m_parent && m_window->hasFocus();
}

bool EmbedHost::isMinimized() const
{
  // Detached (hidden) or gone with its parent: nothing to render into.
  return !m_parent || !m_window->isAlive() || m_window->isMinimized();
}

void EmbedHost::setTitle(const char *)
{
}

void EmbedHost::setAlpha(float)
{
}

void EmbedHost::update()
{
  reconcile();
  if(!m_window->isAlive())
    return;
  fitToParent();
  m_window->update();
}

float EmbedHost::scaleFactor() const
{
  return m_window->scaleFactor();
}

bool EmbedHost::canPresentNow() const
{
  return m_window && m_window->canPresentNow();
}

void EmbedHost::onChanged()
{
  if(!m_parent || !m_window->isAlive())
    return;

  fitToParent();
  m_window->onChanged();

  // Like DockerHost: the parent decides where the window is and how big.
  ImGuiViewportP *viewport {static_cast<ImGuiViewportP *>(m_viewport)};
  if(ImGuiWindow *userWindow {viewport->Window}) {
    userWindow->Pos = viewport->Pos = viewport->LastPlatformPos = getPosition();
    userWindow->Size = userWindow->SizeFull =
      viewport->Size = viewport->LastPlatformSize = getSize();
  }
}

void EmbedHost::setIME(ImGuiPlatformImeData *data)
{
  m_window->setIME(data);
}
