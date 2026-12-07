#ifndef NVKGUI_DRAW_TEST_CONTEXT_HPP
#define NVKGUI_DRAW_TEST_CONTEXT_HPP

#include <imgui/imgui_internal.h>

// Since 1.93 even simple primitives use atlas-backed line data. Exercise the
// production setup instead of constructing an incomplete shared-data object.
struct DrawTestContext {
  DrawTestContext()
  {
    context = ImGui::CreateContext();
    auto &io = context->IO;
    io.IniFilename = nullptr;
    io.ConfigDebugDrawListDefaultsToStrokeLegacy = true;
    io.DisplaySize = ImVec2(640, 480);
    io.DeltaTime = 1.f / 60;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.Fonts->AddFontFromFileTTF(TEST_FONT_PATH, 13.f);
    ImGui::NewFrame();
  }
  ~DrawTestContext()
  {
    ImGui::EndFrame();
    ImGui::DestroyContext(context);
  }
  ImGuiContext *context;
};
#endif
