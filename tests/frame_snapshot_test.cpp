#include "draw_test_context.hpp"
#include "../src/frame_snapshot.hpp"

#include <gtest/gtest.h>
#include <imgui/imgui_internal.h>

static void noopCallback(const ImDrawList *, const ImDrawCmd *) {}

struct FrameSnapshotTest : testing::Test, DrawTestContext {
  FrameSnapshotTest()
    : list {&shared}
  {
    shared.InitialDrawFlags = ImDrawFlags_UseVtxOffset;
    draw(IM_COL32_WHITE);
  }

  // a frame of one draw list holding one rectangle
  void draw(const ImU32 color, const float right = 10.f)
  {
    list._ResetForNewFrame();
    list._SetPixelDensity(1.f);
    list.PushTexture(atlas);
    list.PushClipRect(ImVec2(0, 0), ImVec2(100, 100));
    list.AddRectFilled(ImVec2(0, 0), ImVec2(right, 10), color);
    data.Clear();
    data.Valid = true;
    data.DisplaySize = ImVec2(100, 100);
    data.FramebufferScale = ImVec2(2, 2);
    data.AddDrawList(&list);
  }

  ImDrawListSharedData &shared {*ImGui::GetDrawListSharedData()};
  ImDrawList list;
  ImDrawData data;
  ImTextureRef atlas {static_cast<ImTextureID>(42)};
  FrameSnapshot first, second;
};

TEST_F(FrameSnapshotTest, IdenticalFramesAreEqual) {
  ASSERT_TRUE(first.capture(&data));
  draw(IM_COL32_WHITE);
  ASSERT_TRUE(second.capture(&data));
  EXPECT_FALSE(first.empty());
  EXPECT_TRUE(first == second);
}

TEST_F(FrameSnapshotTest, AnyChangeDiffers) {
  ASSERT_TRUE(first.capture(&data));

  draw(IM_COL32_BLACK); // a vertex colour
  ASSERT_TRUE(second.capture(&data));
  EXPECT_FALSE(first == second);

  draw(IM_COL32_WHITE, 11.f); // a position
  ASSERT_TRUE(second.capture(&data));
  EXPECT_FALSE(first == second);

  draw(IM_COL32_WHITE);
  data.DisplaySize = ImVec2(101, 100); // the window
  ASSERT_TRUE(second.capture(&data));
  EXPECT_FALSE(first == second);

  draw(IM_COL32_WHITE);
  data.FramebufferScale = ImVec2(1, 1); // the DPI
  ASSERT_TRUE(second.capture(&data));
  EXPECT_FALSE(first == second);

  draw(IM_COL32_WHITE);
  list.CmdBuffer.back().ClipRect.z = 50; // a clip rectangle
  ASSERT_TRUE(second.capture(&data));
  EXPECT_FALSE(first == second);

  draw(IM_COL32_WHITE);
  list.CmdBuffer.back().TexRef = ImTextureRef {static_cast<ImTextureID>(43)}; // a texture
  ASSERT_TRUE(second.capture(&data));
  EXPECT_FALSE(first == second);
}

TEST_F(FrameSnapshotTest, PendingTexturesAndCallbacksAreNotCompared) {
  ImTextureData texture;
  ImVector<ImTextureData *> textures;
  textures.push_back(&texture);
  data.Textures = &textures;
  texture.Status = ImTextureStatus_OK;
  EXPECT_TRUE(first.capture(&data));
  texture.Status = ImTextureStatus_WantUpdates;
  EXPECT_FALSE(first.capture(&data));
  texture.Status = ImTextureStatus_WantDestroy;
  EXPECT_FALSE(first.capture(&data));
  data.Textures = nullptr;

  list.AddCallback(&noopCallback, nullptr);
  EXPECT_FALSE(first.capture(&data));

}

TEST_F(FrameSnapshotTest, InvalidDrawDataIsNotCompared) {
  EXPECT_FALSE(first.capture(nullptr));
  data.Valid = false;
  EXPECT_FALSE(first.capture(&data));
  EXPECT_TRUE(first.empty());
}

TEST_F(FrameSnapshotTest, DirectComparisonTracksGeometryAndInvalidation) {
  draw(IM_COL32_WHITE);
  ASSERT_TRUE(first.capture(&data));
  EXPECT_TRUE(first.matches(&data));
  list.VtxBuffer[0].pos.x += 0.25f;
  EXPECT_FALSE(first.matches(&data));
  list.VtxBuffer[0].pos.x -= 0.25f;
  EXPECT_TRUE(first.matches(&data));
  ImTextureData texture;
  texture.Status = ImTextureStatus_OK;
  ImVector<ImTextureData *> textures;
  textures.push_back(&texture);
  data.Textures = &textures;
  EXPECT_TRUE(first.matches(&data));
  texture.WantDestroyNextFrame = true;
  EXPECT_FALSE(first.matches(&data));
  EXPECT_FALSE(second.capture(&data));
  texture.WantDestroyNextFrame = false;
  texture.Status = ImTextureStatus_WantUpdates;
  EXPECT_FALSE(first.matches(&data));
  data.Textures = nullptr;
  list.AddCallback(&noopCallback, nullptr);
  EXPECT_FALSE(first.matches(&data));
  EXPECT_FALSE(first.matches(nullptr));
  first.clear();
  EXPECT_FALSE(first.matches(&data));
}
