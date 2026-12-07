#include "../src/test_input.hpp"

#include <imgui/imgui_internal.h>
#include <gtest/gtest.h>

#include <cstring>
#include <iterator>
#include <vector>

// TestInput against a real ImGui context: the same frame order the extension
// uses (real cursor polled at the start of a frame unless injection owns it).
class TestInputTest : public testing::Test {
protected:
  void SetUp() override
  {
    ctx = ImGui::CreateContext();
    auto &io {ctx->IO};
    io.DisplaySize = ImVec2(640, 480);
    io.DeltaTime = 1.f / 60;
    io.IniFilename = nullptr;
    io.ConfigMacOSXBehaviors = false;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    ASSERT_NE(io.Fonts->AddFontFromFileTTF(TEST_FONT_PATH, 13.f), nullptr);
    frame();
    frame();
  }

  void TearDown() override { ImGui::DestroyContext(ctx); }

  void frame()
  {
    now += 1.0 / 60;
    if(input.acceptRealCursor(ctx, cursor, overContext(), now))
      ctx->IO.AddMousePosEvent(cursor.x, cursor.y);
    ImGui::NewFrame();
    if(focusRequest) { // where the extension applies a "focus" injection
      TestInput::focus(ctx, focusRequest);
      focusRequest = nullptr;
    }
    ImGui::SetNextWindowPos(ImVec2(20, 20));
    ImGui::SetNextWindowSize(ImVec2(320, 200));
    ImGui::Begin("test", nullptr, ImGuiWindowFlags_NoSavedSettings);
    clicked = ImGui::Button("button", ImVec2(180, 40));
    button = center();
    hovered = ImGui::IsItemHovered();
    rightClicked = ImGui::IsItemClicked(ImGuiMouseButton_Right);
    doubleClicked = ImGui::IsItemHovered() &&
      ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
    ImGui::InputText("field", text, sizeof(text));
    field = center();
    // A command palette: a popup whose field takes the keyboard when it opens.
    if(openPopup) {
      ImGui::OpenPopup("palette");
      openPopup = false;
      popupFieldFocus = true;
    }
    popupOpen = ImGui::BeginPopup("palette");
    if(popupOpen) {
      if(popupFieldFocus)
        ImGui::SetKeyboardFocusHere();
      popupFieldFocus = false;
      ImGui::InputText("query", query, sizeof(query));
      ImGui::EndPopup();
    }
    for(size_t i {}; i < chords.size(); ++i) {
      // Shortcut routing, as SHARED's routed actions read it, and the plain
      // chord test its keychord actions use.
      if(ImGui::Shortcut(chords[i], ImGuiInputFlags_RouteGlobal))
        ++routed[i];
      if(ImGui::IsKeyChordPressed(chords[i]))
        ++pressed[i];
    }
    ImGui::End();
    escape = ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    wheel = ctx->IO.MouseWheel;
    ImGui::EndFrame();
  }

  void frames(int count) { while(count-- > 0) frame(); }

  static ImVec2 center()
  {
    const ImVec2 min {ImGui::GetItemRectMin()}, max {ImGui::GetItemRectMax()};
    return ImVec2((min.x + max.x) / 2, (min.y + max.y) / 2);
  }

  bool overContext() const
    { return cursor.x >= 20 && cursor.x < 340 && cursor.y >= 20 && cursor.y < 220; }

  void click(ImVec2 point, int mouseButton = ImGuiMouseButton_Left)
  {
    input.move(ctx, 0, point, now);
    frame();
    input.button(ctx, mouseButton, true, now);
    frame();
    input.button(ctx, mouseButton, false, now);
  }

  // A press as DevInput queues it: modifiers then the key down in one frame,
  // the key then the modifiers up in the next.
  void press(ImGuiKeyChord chord)
  {
    const ImGuiKey mods[] {ImGuiMod_Ctrl, ImGuiMod_Shift, ImGuiMod_Alt,
      ImGuiMod_Super};
    const ImGuiKey key {static_cast<ImGuiKey>(chord & ~ImGuiMod_Mask_)};
    for(const ImGuiKey mod : mods)
      if(chord & mod) input.key(ctx, mod, true, now);
    input.key(ctx, key, true, now);
    frame();
    input.key(ctx, key, false, now);
    for(auto it {std::rbegin(mods)}; it != std::rend(mods); ++it)
      if(chord & *it) input.key(ctx, *it, false, now);
    frame();
  }

  void watch(std::vector<ImGuiKeyChord> list)
  {
    chords = std::move(list);
    routed.assign(chords.size(), 0);
    pressed.assign(chords.size(), 0);
  }

  ImGuiContext *ctx {};
  TestInput input;
  const char *focusRequest {};
  bool openPopup {}, popupOpen {}, popupFieldFocus {};
  char query[32] {};
  std::vector<ImGuiKeyChord> chords;
  std::vector<int> routed, pressed;
  double now {};
  ImVec2 cursor {600, 400}, button {}, field {};
  bool clicked {}, hovered {}, rightClicked {}, doubleClicked {}, escape {};
  float wheel {};
  char text[32] {};
};

TEST_F(TestInputTest, HoverLandsBeforeTheClick)
{
  input.move(ctx, 0, button, now);
  frame();
  EXPECT_TRUE(hovered);
  EXPECT_FALSE(clicked);
  input.button(ctx, ImGuiMouseButton_Left, true, now);
  frame();
  EXPECT_FALSE(clicked);
  input.button(ctx, ImGuiMouseButton_Left, false, now);
  frame();
  EXPECT_TRUE(clicked);
}

TEST_F(TestInputTest, QueuedSequenceTricklesInOrder)
{
  // All at once: ImGui spreads the press and release over frames.
  input.move(ctx, 0, button, now);
  input.button(ctx, ImGuiMouseButton_Left, true, now);
  input.button(ctx, ImGuiMouseButton_Left, false, now);
  int clicks {};
  for(int i {}; i < 4; ++i) {
    frame();
    clicks += clicked;
  }
  EXPECT_EQ(clicks, 1);
}

TEST_F(TestInputTest, HoverOutlastsTheSequenceWhileTheRealCursorMoves)
{
  input.move(ctx, 0, button, now);
  for(int i {}; i < 120; ++i) { // two seconds, long past busy
    cursor = ImVec2(600 - i, 400); // the person works elsewhere
    frame();
  }
  EXPECT_TRUE(hovered);
  EXPECT_TRUE(input.owns());
  EXPECT_EQ(ctx->IO.MousePos.x, button.x);
}

TEST_F(TestInputTest, RightClickAndDoubleClick)
{
  input.move(ctx, 0, button, now);
  frame();
  input.button(ctx, ImGuiMouseButton_Right, true, now);
  frame();
  EXPECT_TRUE(rightClicked);
  input.button(ctx, ImGuiMouseButton_Right, false, now);
  frame();

  input.move(ctx, 0, button, now);
  frame();
  bool doubled {};
  for(int i {}; i < 2; ++i) {
    input.button(ctx, ImGuiMouseButton_Left, true, now);
    frame();
    doubled |= doubleClicked;
    input.button(ctx, ImGuiMouseButton_Left, false, now);
    frame();
  }
  EXPECT_TRUE(doubled);
}

TEST_F(TestInputTest, ControlClickStaysALeftClickOnMac)
{
  ctx->IO.ConfigMacOSXBehaviors = true;
  input.key(ctx, ImGuiMod_Ctrl, true, now); // physical Control
  frame();
  click(button);
  frame();
  EXPECT_TRUE(clicked);
}

TEST_F(TestInputTest, WheelReachesTheHoveredWindow)
{
  input.move(ctx, 0, button, now);
  frame();
  input.wheel(ctx, 0.f, -2.f, now);
  frame();
  EXPECT_EQ(wheel, -2.f);
}

TEST_F(TestInputTest, KeysWithModifiers)
{
  input.key(ctx, ImGuiMod_Shift, true, now);
  input.key(ctx, ImGuiKey_Escape, true, now);
  frame();
  EXPECT_TRUE(escape);
  EXPECT_TRUE(ctx->IO.KeyShift);
  input.key(ctx, ImGuiKey_Escape, false, now);
  input.key(ctx, ImGuiMod_Shift, false, now);
  frame();
  EXPECT_FALSE(ctx->IO.KeyShift);
}

TEST_F(TestInputTest, CommandIsCtrlToTheScriptOnMac)
{
  ctx->IO.ConfigMacOSXBehaviors = true;
  input.key(ctx, ImGuiMod_Super, true, now); // physical Command
  frame();
  EXPECT_TRUE(ctx->IO.KeyCtrl);
  EXPECT_FALSE(ctx->IO.KeySuper);
}

TEST_F(TestInputTest, TypesIntoAFocusedField)
{
  click(field);
  frame();
  input.text(ctx, "hé!", now);
  frames(2);
  EXPECT_STREQ(text, "hé!");
}

TEST_F(TestInputTest, ShortcutsWithModifiersLandInTheirFrame)
{
  // Command+P, Command+Enter (physical Command is Super; scripts read Ctrl),
  // Tab, Shift+Tab and Escape, each pressed once and seen once.
  ctx->IO.ConfigMacOSXBehaviors = true;
  click(button);
  watch({ImGuiMod_Ctrl | ImGuiKey_P, ImGuiMod_Ctrl | ImGuiKey_Enter,
    ImGuiKey_Tab, ImGuiMod_Shift | ImGuiKey_Tab, ImGuiKey_Escape});
  frame(); // a route takes effect the frame after Shortcut first asks for it
  press(ImGuiMod_Super | ImGuiKey_P);
  press(ImGuiMod_Super | ImGuiKey_Enter);
  press(ImGuiKey_Tab);
  press(ImGuiMod_Shift | ImGuiKey_Tab);
  press(ImGuiKey_Escape);
  frames(2);
  EXPECT_EQ(routed, (std::vector<int> {1, 1, 1, 1, 1}));
  EXPECT_EQ(pressed, (std::vector<int> {1, 1, 1, 1, 1}));
}

TEST_F(TestInputTest, FocusLeavesAnOpenPopupOpen)
{
  click(button);
  openPopup = true;
  frames(2);
  ASSERT_TRUE(popupOpen);
  focusRequest = "test"; // the start of the next queue
  frame();
  EXPECT_TRUE(popupOpen);
  input.text(ctx, "rev", now);
  frames(2);
  EXPECT_TRUE(popupOpen);
  EXPECT_STREQ(query, "rev");
  EXPECT_STREQ(text, "");
  focusRequest = ""; // frontmost: something already has focus
  frame();
  EXPECT_TRUE(popupOpen);
}

TEST_F(TestInputTest, FocusTakesTheWindowWhenNothingHasIt)
{
  ImGui::FocusWindow(nullptr);
  frame();
  ASSERT_EQ(ctx->NavWindow, nullptr);
  focusRequest = "";
  frame();
  ASSERT_NE(ctx->NavWindow, nullptr);
  EXPECT_STREQ(ctx->NavWindow->Name, "test");
  ImGui::FocusWindow(nullptr);
  focusRequest = "test";
  frame();
  ASSERT_NE(ctx->NavWindow, nullptr);
  EXPECT_STREQ(ctx->NavWindow->Name, "test");
}

TEST_F(TestInputTest, RealEventsWaitUntilTheSequenceIsIdle)
{
  input.move(ctx, 0, button, now);
  frame();
  EXPECT_FALSE(input.acceptRealEvent(ctx, true, now));  // busy: dropped
  now += TestInput::BUSY_SECONDS;
  EXPECT_FALSE(input.acceptRealEvent(ctx, false, now)); // a release alone
  EXPECT_TRUE(input.owns());
  EXPECT_TRUE(input.acceptRealEvent(ctx, true, now));   // a press takes it back
  EXPECT_FALSE(input.owns());
  EXPECT_TRUE(input.acceptRealEvent(ctx, false, now));
}

TEST_F(TestInputTest, PointerOverTheContextTakesItBackWhenIdle)
{
  input.move(ctx, 0, button, now);
  cursor = ImVec2(100, 100); // over the window, while busy
  frame();
  frame();
  EXPECT_TRUE(input.owns());
  now += TestInput::BUSY_SECONDS;
  frame(); // idle, but the pointer has not moved
  EXPECT_TRUE(input.owns());
  cursor = ImVec2(500, 400); // moves, outside
  frame();
  EXPECT_TRUE(input.owns());
  cursor = ImVec2(120, 110); // moves over it
  frame();
  EXPECT_FALSE(input.owns());
  EXPECT_EQ(ctx->IO.MousePos.x, cursor.x);
}

TEST_F(TestInputTest, ReleaseLiftsHeldButtonsAndKeys)
{
  input.move(ctx, 0, button, now);
  input.button(ctx, ImGuiMouseButton_Left, true, now);
  input.key(ctx, ImGuiMod_Shift, true, now);
  frames(3);
  EXPECT_TRUE(ctx->IO.MouseDown[0]);
  EXPECT_TRUE(ctx->IO.KeyShift);
  input.release(ctx);
  frames(2);
  EXPECT_FALSE(input.owns());
  EXPECT_FALSE(ctx->IO.MouseDown[0]);
  EXPECT_FALSE(ctx->IO.KeyShift);
  EXPECT_EQ(ctx->IO.MousePos.x, cursor.x); // polled again
}

TEST_F(TestInputTest, TakingInputDropsHeldRealInput)
{
  ctx->IO.AddMouseButtonEvent(0, true);
  ctx->IO.AddKeyEvent(ImGuiKey_A, true);
  frame();
  EXPECT_TRUE(ctx->IO.MouseDown[0]);
  input.move(ctx, 0, ImVec2(500, 400), now);
  frame();
  EXPECT_FALSE(ctx->IO.MouseDown[0]);
  EXPECT_FALSE(ImGui::IsKeyDown(ImGuiKey_A));
}

TEST(TestInputKeys, Validity)
{
  EXPECT_TRUE(TestInput::validKey(ImGuiKey_Escape));
  EXPECT_TRUE(TestInput::validKey(ImGuiKey_LeftSuper));
  EXPECT_TRUE(TestInput::validKey(ImGuiMod_Super));
  EXPECT_FALSE(TestInput::validKey(ImGuiKey_None));
  EXPECT_FALSE(TestInput::validKey(static_cast<ImGuiKey>(65))); // legacy
  EXPECT_FALSE(TestInput::validKey(ImGuiKey_MouseLeft));        // alias
  EXPECT_FALSE(TestInput::validKey(ImGuiKey_ReservedForModCtrl));
  EXPECT_FALSE(TestInput::validKey(
    static_cast<ImGuiKey>(ImGuiMod_Ctrl | ImGuiMod_Shift)));
}
