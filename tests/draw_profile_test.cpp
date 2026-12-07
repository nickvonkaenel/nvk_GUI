#include "draw_test_context.hpp"
#include "../src/frame_snapshot.hpp"
#include "../src/native_region.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <cstdio>

struct DrawProfileTest : testing::Test, DrawTestContext {};

// Opt in with --gtest_also_run_disabled_tests --gtest_filter=DrawProfileTest.*.
// CPU-only microbenchmark; this does not measure Lua, Metal, or total host CPU.
TEST_F(DrawProfileTest, DISABLED_CpuPipeline)
{
  ImDrawList source(ImGui::GetDrawListSharedData());
  ImDrawList expanded(ImGui::GetDrawListSharedData());
  ImDrawList scratch(ImGui::GetDrawListSharedData());
  const auto texture = context->IO.Fonts->TexRef;
  const int drawer = NativeRegion::registerDrawer("profile", [](void *, const NvkGui_RegionInfo *,
    NvkGui_RegionPainter *, const NvkGui_RegionPaintApi *) { return 1; }, nullptr);
  auto build = [&] {
    source._ResetForNewFrame();
    source._SetPixelDensity(2.f);
    source.PushTexture(texture);
    source.PushClipRect(ImVec2(0, 0), ImVec2(1600, 1200));
    for(int i = 0; i < 256; ++i) {
      const float x = (i % 16) * 90.f, y = (i / 16) * 60.f;
      source.AddRectFilled(ImVec2(x, y), ImVec2(x + 80, y + 50), IM_COL32_WHITE, 6.f);
    }
    for(int i = 0; i < 512; ++i)
      source.AddLine(ImVec2(i * 2.f, 50), ImVec2(i * 2.f + 1, 150), IM_COL32_WHITE);
  };
  auto measure = [](const char *name, auto &&fn) {
    for(int i = 0; i < 50; ++i) fn();
    double samples[7];
    for(double &sample : samples) {
      auto begin = std::chrono::steady_clock::now();
      for(int i = 0; i < 2000; ++i) fn();
      sample = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begin).count() / 2000;
    }
    std::sort(std::begin(samples), std::end(samples));
    std::printf("PROFILE %s %.3f us\n", name, samples[3]);
  };
  measure("build", build);
  for(auto *tex : context->IO.Fonts->TexList)
    tex->SetStatus(ImTextureStatus_OK);
  ImDrawData data;
  data.Valid = true;
  data.DisplaySize = ImVec2(1600, 1200);
  data.FramebufferScale = ImVec2(2, 2);
  data.CmdLists.push_back(&source);
  FrameSnapshot previous, next;
  ASSERT_TRUE(previous.capture(&data));
  bool equal = false;
  measure("snapshot_capture_compare", [&] { equal = next.capture(&data) && next == previous; });
  EXPECT_TRUE(equal);
  measure("snapshot_compare_in_place", [&] { equal = previous.matches(&data); });
  EXPECT_TRUE(equal);
  std::printf("PROFILE geometry %d vertices %d indices\n", source.VtxBuffer.Size, source.IdxBuffer.Size);
  for(int i = 0; i < 8; ++i)
    NativeRegion::add(&source, drawer, i, ImVec2(0, 0), ImVec2(1600, 1200));
  NativeRegion::Paint paint = [](const NativeRegion::Payload &, ImDrawList *dl) {
    for(int i = 0; i < 128; ++i)
      dl->AddLine(ImVec2(i * 2.f, 50), ImVec2(i * 2.f + 1, 150), IM_COL32_WHITE);
    return true;
  };
  bool live = false;
  auto composite = [&] { NativeRegion::expand(source, expanded, scratch, texture, paint, &live); };
  // Reproduce the original assignment's capacity-discarding behavior.
  measure("composite_discard_capacity", [&] {
    expanded.VtxBuffer.clear();
    expanded.IdxBuffer.clear();
    composite();
  });
  measure("composite_reuse_capacity", composite);
}
