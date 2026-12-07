#include "draw_test_context.hpp"
#include <gtest/gtest.h>
#include <imgui/misc/freetype/imgui_freetype.h>

struct ImGuiUpgradeTest : testing::Test, DrawTestContext {};

TEST_F(ImGuiUpgradeTest, EmSizedFontsKeepIndependentLineHeight)
{
  ImFont *font = context->IO.Fonts->AddFontFromFileTTF(TEST_FONT_PATH, 0.f);
  ASSERT_NE(font, nullptr);
  ImGui::Begin("font metrics");
  ImGui::PushFont(font, 18.f);
  const float height = ImGui::GetTextLineHeight();
  EXPECT_FLOAT_EQ(height, context->FontBaked->LineHeight * context->FontBakedScale);
  EXPECT_NEAR(ImGui::CalcTextSize("A\nB").y, height * 2.f, 0.01f);
  ImGui::PopFont();
  ImGui::End();
}

TEST_F(ImGuiUpgradeTest, LazyFallbackExtendsEveryBakeForEveryAddedSource)
{
  auto loader = *ImGuiFreeType::GetFontLoader();
  loader.FontAddFallbackSrc = [](ImFontAtlas *atlas, ImFont *font, ImWchar c) {
    if((c != 'A' && c != 'B') || font->Sources.Size != 1)
      return;
    static const ImWchar excludeB[] {'B', 'B', 0};
    ImFontConfig config;
    config.MergeTarget = font;
    config.GlyphExcludeRanges = excludeB;
    atlas->AddFontFromFileTTF(TEST_FONT_PATH, 13.f, &config);
    config.GlyphExcludeRanges = nullptr;
    atlas->AddFontFromFileTTF(TEST_FONT_PATH, 13.f, &config);
  };
  ImFontAtlas atlas;
  atlas.SetFontLoader(&loader);
  static const ImWchar excludeAB[] {'A', 'B', 0};
  ImFontConfig config;
  config.GlyphExcludeRanges = excludeAB;
  ImFont *font = atlas.AddFontFromFileTTF(TEST_FONT_PATH, 13.f, &config);
  ImFontAtlasUpdateNewFrame(&atlas, 1, true);
  font->GetFontBaked(13.f);
  font->GetFontBaked(24.f);
  for(float size : {13.f, 24.f}) {
    auto *baked = font->GetFontBaked(size);
    const auto *a = baked->FindGlyphNoFallback('A');
    ASSERT_NE(a, nullptr);
    EXPECT_EQ(a->SourceIdx, 1u);
    const auto *b = baked->FindGlyphNoFallback('B');
    ASSERT_NE(b, nullptr);
    EXPECT_EQ(b->SourceIdx, 2u);
    EXPECT_GT(baked->GetCharAdvance('A'), 0.f);
  }
  EXPECT_EQ(font->Sources.Size, 3);
}

TEST_F(ImGuiUpgradeTest, GlyphIndexRemappingStillWorksWithFallbackHook)
{
  auto *font = context->IO.Fonts->Fonts[0];
  const auto *src = font->Sources[0];
  const auto *loader = context->IO.Fonts->FontLoader;
  const int index = loader->FontSrcGetGlyphIndexFromCodepoint(context->IO.Fonts,
    const_cast<ImFontConfig *>(src), 'A');
  ASSERT_GT(index, 0);
  font->AddRemapCodepointToGlyphIndex(0xE000, 0, index);
  auto *baked = font->GetFontBaked(13.f);
  const auto *mapped = baked->FindGlyphNoFallback(0xE000);
  ASSERT_NE(mapped, nullptr);
  EXPECT_EQ(mapped->Codepoint, 0xE000u);
}

TEST(ImGuiUpgradeFreeTypeTest, BakeMovedByCollectionRasterizesAtItsOwnSize)
{
  ImFontAtlas atlas;
  atlas.SetFontLoader(ImGuiFreeType::GetFontLoader());
  ImFont *font = atlas.AddFontFromFileTTF(TEST_FONT_PATH, 0.f);
  ASSERT_NE(font, nullptr);
  ImFontAtlasUpdateNewFrame(&atlas, 1, true);
  ImFontBaked *small = font->GetFontBaked(13.f);
  ImFontBaked *large = font->GetFontBaked(40.f);
  const ImFontGlyph *a = large->FindGlyphNoFallback('A');
  ASSERT_NE(a, nullptr);
  const float advance = a->AdvanceX;
  // The small bake is the last one the face rasterized for; discarding it frees that size and collection then
  // moves the large bake into its slot, at the address the loader last activated.
  ASSERT_NE(small->FindGlyphNoFallback('A'), nullptr);
  ImFontAtlasBakedDiscard(&atlas, font, small);
  ImFontAtlasUpdateNewFrame(&atlas, 2, true);
  ImFontBaked *moved = font->GetFontBaked(40.f);
  ASSERT_EQ(moved, small);
  // A monospace glyph loaded after the move must match the ones loaded before it.
  const ImFontGlyph *b = moved->FindGlyphNoFallback('B');
  ASSERT_NE(b, nullptr);
  EXPECT_FLOAT_EQ(b->AdvanceX, advance);
  EXPECT_EQ(b->Y1 - b->Y0, moved->FindGlyphNoFallback('A')->Y1 - moved->FindGlyphNoFallback('A')->Y0);
}

static std::string editAndEscape(ImGuiContext *context, ImGuiInputTextFlags flags,
  std::string *edited)
{
  char value[256] = "seed";
  auto frame = [&](bool focus = false) {
    ImGui::SetNextWindowSize(ImVec2(400, 250));
    ImGui::Begin("edit regression");
    if(focus) ImGui::SetKeyboardFocusHere();
    ImGui::InputTextMultiline("input", value, sizeof(value), ImVec2(250, 100), flags);
    ImGui::End();
    ImGui::EndFrame();
    ImGui::NewFrame();
  };
  frame(true);
  frame();
  frame();
  context->IO.AddInputCharactersUTF8("changed");
  frame();
  frame();
  *edited = value;
  context->IO.AddKeyEvent(ImGuiKey_Escape, true);
  frame();
  frame();
  context->IO.AddKeyEvent(ImGuiKey_Escape, false);
  frame();
  return value;
}

TEST_F(ImGuiUpgradeTest, EscapeKeepsLiveWrappedEdits)
{
  std::string edited;
  const auto value = editAndEscape(context,
    ImGuiInputTextFlags_WordWrap | ImGuiInputTextFlags_EscapeKeepsEdits, &edited);
  ASSERT_NE(edited, "seed");
  EXPECT_EQ(value, edited);
}

TEST_F(ImGuiUpgradeTest, DefaultEscapeStillRevertsWrappedEdits)
{
  std::string edited;
  const auto value = editAndEscape(context, ImGuiInputTextFlags_WordWrap, &edited);
  ASSERT_NE(edited, "seed");
  EXPECT_EQ(value, "seed");
}

// Vertices a lone button adds to its window's draw list under the given border sizes, and whether any of them
// carries the button border color.
static std::pair<int, bool> buttonVertices(float frameBorder, float buttonBorder, float fillAlpha = 1.f)
{
  ImGuiStyle &style {ImGui::GetStyle()};
  style.Colors[ImGuiCol_Button].w = fillAlpha;
  style.FrameBorderSize = frameBorder;
  style.ButtonBorderSize = buttonBorder;
  style.Colors[ImGuiCol_ButtonBorder] = ImVec4(1.f, 0.f, 0.f, 1.f);
  std::pair<int, bool> result {};
  // A window's first frame only measures itself, so the second frame is the one that draws.
  for(int frame {}; frame < 2; ++frame) {
    ImGui::SetNextWindowPos(ImVec2(10, 10));
    ImGui::SetNextWindowSize(ImVec2(200, 100));
    ImGui::Begin("button border");
    ImDrawList *drawList {ImGui::GetWindowDrawList()};
    const int before {drawList->VtxBuffer.Size};
    ImGui::Button("Cancel");
    const int after {drawList->VtxBuffer.Size};
    const ImU32 red {ImGui::GetColorU32(ImGuiCol_ButtonBorder)};
    bool colored {};
    for(int i {before}; i < after; ++i)
      colored = colored || drawList->VtxBuffer[i].col == red;
    ImGui::End();
    ImGui::EndFrame();
    ImGui::NewFrame();
    result = {after - before, colored};
  }
  return result;
}

TEST_F(ImGuiUpgradeTest, ButtonBorderOutlinesButtonsOnly)
{
  const auto plain {buttonVertices(0.f, 0.f)};
  EXPECT_FALSE(plain.second);

  const auto bordered {buttonVertices(0.f, 1.f)};
  EXPECT_GT(bordered.first, plain.first);
  EXPECT_TRUE(bordered.second);

  // A pushed frame border already outlines the button, in Col_Border; the button border stays out of its way.
  const auto framed {buttonVertices(1.f, 1.f)};
  EXPECT_EQ(framed.first, buttonVertices(1.f, 0.f).first);
  EXPECT_FALSE(framed.second);

  // A text or icon button, with no resting fill, keeps no outline.
  EXPECT_FALSE(buttonVertices(0.f, 1.f, 0.f).second);
}

TEST(ImGuiUpgradeSharedAtlasTest, TitleGeometrySurvivesBakeCollectionAcrossContexts)
{
  ImFontAtlas atlas;
  ImFont *titleFont = atlas.AddFontFromFileTTF(TEST_FONT_PATH, 13.f);
  ImFont *bodyFont = atlas.AddFontFromFileTTF(TEST_FONT_PATH, 0.f);
  ASSERT_NE(titleFont, nullptr);
  ASSERT_NE(bodyFont, nullptr);
  ImGuiContext *contexts[3];
  int titleVertices[3] {};
  for(auto &ctx : contexts) {
    ctx = ImGui::CreateContext(&atlas);
    ctx->IO.IniFilename = nullptr;
    ctx->IO.DisplaySize = ImVec2(640, 480);
    ctx->IO.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    ctx->IO.FontDefault = titleFont;
  }
  for(int frame = 1; frame <= 360; ++frame) {
    ImFontAtlasUpdateNewFrame(&atlas, frame, true);
    for(int i = 0; i < 3; ++i) {
      ImGui::SetCurrentContext(contexts[i]);
      ImGui::NewFrame();
      ImGui::SetNextWindowSize(ImVec2(320, 240));
      ImGui::Begin("Stable title");
      const int vertices = ImGui::GetWindowDrawList()->VtxBuffer.Size;
      if(frame == 10) titleVertices[i] = vertices;
      if(frame > 10) {
        EXPECT_EQ(vertices, titleVertices[i]) << "frame " << frame;
      }
      ImGui::PushFont(bodyFont, 14.f + i * 2);
      ImGui::TextUnformatted("Body text");
      ImGui::PopFont();
      ImGui::End();
      ImGui::Render();
    }
    for(auto *texture : atlas.TexList)
      texture->SetStatus(ImTextureStatus_OK);
  }
  for(auto *ctx : contexts) ImGui::DestroyContext(ctx);
}

TEST_F(ImGuiUpgradeTest, ProximityScrollbarsSeekAndDragOnBothAxes)
{
  context->IO.ProximityScrollbarScale = 1.f;
  const auto frame = [&] {
    ImGui::SetNextWindowPos({20, 20});
    ImGui::SetNextWindowSize({220, 180});
    ImGui::SetNextWindowContentSize({900, 900});
    ImGui::Begin("Scrolling", nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    ImGuiWindow *window = ImGui::GetCurrentWindow();
    ImGui::End();
    ImGui::EndFrame();
    return window;
  };
  ImGuiWindow *window = frame();
  for (ImGuiAxis axis : {ImGuiAxis_X, ImGuiAxis_Y}) {
    ImGui::NewFrame();
    frame();
    const ImRect rail = ImGui::GetWindowScrollbarRect(window, axis);
    ImVec2 mouse = rail.GetCenter();
    context->IO.AddMousePosEvent(mouse.x, mouse.y);
    ImGui::NewFrame();
    frame();
    context->IO.AddMouseButtonEvent(0, true);
    ImGui::NewFrame();
    frame();
    EXPECT_NEAR(window->Scroll[axis], window->ScrollMax[axis] * 0.5f, 5.f);
    mouse[axis] = rail.Max[axis] - 2.f;
    context->IO.AddMousePosEvent(mouse.x, mouse.y);
    ImGui::NewFrame();
    frame();
    EXPECT_FLOAT_EQ(window->Scroll[axis], window->ScrollMax[axis]);
    context->IO.AddMouseButtonEvent(0, false);
    ImGui::NewFrame();
    frame();
  }
  ImGui::NewFrame();
}
