// Compiled with the production effectiveFlags definition by
// window_effective_flags.ps1, using real Dear ImGui contexts and viewports.
#include <imgui.h>
#include <imgui_internal.h>
#include "viewport_flags.hpp"
#include <cstdio>
#include <cstring>
#include <windows.h>

struct Context {
  ImGuiContext *value;
  ImGuiContext *imgui() const { return value; }
};

namespace Platform { bool modalActive(); }
static bool g_modal;
static int g_modalChecks;
bool Platform::modalActive() { ++g_modalChecks; return g_modal; }

struct Window {
  Context *m_ctx;
  ImGuiViewport *m_viewport;
  ImGuiViewportFlags effectiveFlags() const;
};

#include "effective_flags.inc"

int main(int argc, char **argv)
{
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
  ImGuiContext *owner {ImGui::CreateContext()};
  ImGuiContext *other {ImGui::CreateContext()};
  Context context {owner};
  ImGuiViewportP child;
  child.ID = 42;
  child.Flags = ImGuiViewportFlags_NoDecoration;
  child.ParentViewportId = owner->Viewports[0]->ID;
  owner->Viewports[0]->Flags |= ReaImGuiViewportFlags_AlwaysOnTop;
  Window window {&context, &child};
  ImGuiContext *current {argc > 1 && !std::strcmp(argv[1], "null") ? nullptr : other};
  ImGui::SetCurrentContext(current);
  std::puts("Checking owning-context inheritance outside a frame");
  std::fflush(stdout);
  auto check = [&](bool condition, const char *message) {
    if(!condition) { std::fprintf(stderr, "FAIL: %s\n", message); return false; }
    return true;
  };
  bool passed = check(window.effectiveFlags() ==
    (child.Flags | ReaImGuiViewportFlags_AlwaysOnTop), "owner always-on-top was not inherited");
  passed &= check(ImGui::GetCurrentContext() == current, "current context changed");
  child.ParentViewportId = 123456;
  passed &= check(window.effectiveFlags() == child.Flags, "missing parent changed flags");
  child.ParentViewportId = 0;
  passed &= check(window.effectiveFlags() == child.Flags, "parentless window changed flags");
  // Two-level ancestry and a cycle without an always-on-top ancestor.
  auto *parent = IM_NEW(ImGuiViewportP)();
  parent->ID = 43;
  parent->ParentViewportId = owner->Viewports[0]->ID;
  owner->Viewports.push_back(parent);
  child.ParentViewportId = parent->ID;
  passed &= check(window.effectiveFlags() & ReaImGuiViewportFlags_AlwaysOnTop,
    "grandparent always-on-top was not inherited");
  parent->ParentViewportId = parent->ID;
  passed &= check(window.effectiveFlags() == child.Flags, "cycle changed flags");
  // A window that is not on top never asks whether a modal dialog is open.
  parent->ParentViewportId = 0;
  g_modal = true;
  g_modalChecks = 0;
  passed &= check(window.effectiveFlags() == child.Flags, "modal changed a plain window");
  passed &= check(g_modalChecks == 0, "a plain window checked for a modal dialog");
  g_modal = false;
  // A modal dialog REAPER shows takes both always-on-top levels away, inherited or not.
  child.Flags |= ImGuiViewportFlags_TopMost;
  parent->ParentViewportId = owner->Viewports[0]->ID;
  g_modal = true;
  passed &= check(!(window.effectiveFlags() &
    (ImGuiViewportFlags_TopMost | ReaImGuiViewportFlags_AlwaysOnTop)),
    "a modal dialog left the window on top");
  g_modal = false;
  passed &= check((window.effectiveFlags() & ImGuiViewportFlags_TopMost) &&
    (window.effectiveFlags() & ReaImGuiViewportFlags_AlwaysOnTop),
    "closing the modal dialog did not restore on-top flags");
  ImGui::DestroyContext(other);
  ImGui::DestroyContext(owner);
  return passed ? 0 : 1;
}
