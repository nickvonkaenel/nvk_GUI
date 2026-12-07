#include "draw_test_context.hpp"
#include "../src/draw_batch.hpp"

#include <cstring>
#include <gtest/gtest.h>
#include <iterator>
#include <imgui/imgui_internal.h>

// A batch must leave a draw list byte for byte as the separate calls would.
struct DrawBatchTest : testing::TestWithParam<ImDrawFlags>, DrawTestContext {
  DrawBatchTest()
    : batched {&shared}, single {&shared}
  {
    shared.InitialDrawFlags = GetParam();
    for(ImDrawList *drawList : {&batched, &single}) {
      drawList->_ResetForNewFrame();
    drawList->_SetPixelDensity(1.f);
      drawList->PushTexture(atlas);
      drawList->PushClipRect(ImVec2(0, 0), ImVec2(400, 300));
    }
  }

  void expectSame()
  {
    ASSERT_EQ(batched.VtxBuffer.Size, single.VtxBuffer.Size);
    ASSERT_EQ(batched.IdxBuffer.Size, single.IdxBuffer.Size);
    ASSERT_EQ(batched.CmdBuffer.Size, single.CmdBuffer.Size);
    EXPECT_EQ(0, std::memcmp(batched.VtxBuffer.Data, single.VtxBuffer.Data,
      batched.VtxBuffer.size_in_bytes()));
    EXPECT_EQ(0, std::memcmp(batched.IdxBuffer.Data, single.IdxBuffer.Data,
      batched.IdxBuffer.size_in_bytes()));
  }

  ImDrawListSharedData &shared {*ImGui::GetDrawListSharedData()};
  ImDrawList batched, single;
  ImTextureRef atlas {static_cast<ImTextureID>(42)};
};

// x1,y1,x2,y2: steep, flat, fractional and reversed lines, as a waveform's edge has.
static const double LINES[] {
  10.5, 20.25, 11.5, 80.75,
  11.5, 80.75, 12.5, 15.0,
  12.5, 15.0, 13.5, 15.0,
  40.0, 40.0, 2.0, 2.0,
  100.125, 150.5, 300.875, 151.0,
};

// min_x,min_y,max_x,max_y: whole-pixel columns and a fractional one.
static const double RECTS[] {
  10.0, 20.0, 11.0, 81.0,
  11.0, 15.0, 12.0, 16.0,
  12.0, 14.0, 14.0, 90.0,
  50.25, 60.5, 70.75, 61.25,
};

TEST_P(DrawBatchTest, LinesMatchSeparateCalls) {
  const ImU32 col {IM_COL32(200, 100, 50, 180)};
  for(const float thickness : {1.0f, 1.5f, 3.0f}) {
    DrawBatch::addLines(&batched, LINES, std::size(LINES), col, thickness);
    for(size_t i {}; i < std::size(LINES); i += 4) {
      single.AddLine(ImVec2(LINES[i], LINES[i + 1]),
        ImVec2(LINES[i + 2], LINES[i + 3]), col, thickness);
    }
  }
  expectSame();
}

TEST_P(DrawBatchTest, RectsMatchSeparateCalls) {
  const ImU32 col {IM_COL32(10, 200, 160, 56)};
  DrawBatch::addRectsFilled(&batched, RECTS, std::size(RECTS), col);
  for(size_t i {}; i < std::size(RECTS); i += 4) {
    single.AddRectFilled(ImVec2(RECTS[i], RECTS[i + 1]),
      ImVec2(RECTS[i + 2], RECTS[i + 3]), col);
  }
  expectSame();
}

TEST_P(DrawBatchTest, GradientRectsMatchSeparateCalls) {
  // A waveform column's two halves: fading out from the zero line, both ways,
  // and with one corner color clear.
  const ImU32 solid {IM_COL32(10, 200, 160, 220)}, faint {IM_COL32(10, 200, 160, 48)};
  const ImU32 clear {IM_COL32(10, 200, 160, 0)};
  const ImU32 colors[][4] {
    {faint, faint, solid, solid},
    {solid, solid, faint, faint},
    {clear, faint, solid, solid},
    {clear, clear, clear, clear}, // nothing to draw, as the single call decides
  };
  for(const auto &col : colors) {
    DrawBatch::addRectsFilledMultiColor(&batched, RECTS, std::size(RECTS),
      col[0], col[1], col[2], col[3]);
    for(size_t i {}; i < std::size(RECTS); i += 4) {
      single.AddRectFilledMultiColor(ImVec2(RECTS[i], RECTS[i + 1]),
        ImVec2(RECTS[i + 2], RECTS[i + 3]), col[0], col[1], col[2], col[3]);
    }
  }
  expectSame();
}

TEST_P(DrawBatchTest, VerticalGradientRectsMatchSeparateCalls) {
  const double vrects[] {
    10.0, 20.0, 11.0, 81.0, static_cast<double>(0x0AC8A000u), static_cast<double>(0x0AC8A0DCu),
    11.0, 15.0, 12.0, 16.0, static_cast<double>(0xFF8040FFu), static_cast<double>(0xFF8040FFu),
    12.0, 14.0, 14.0, 90.0, static_cast<double>(0x0AC8A0DCu), static_cast<double>(0x0AC8A000u),
    50.25, 60.5, 70.75, 61.25, static_cast<double>(0x12345600u), static_cast<double>(0x12345600u),
  };
  DrawBatch::addRectsFilledVerticalGradient(&batched, vrects, std::size(vrects));
  for(size_t i {}; i < std::size(vrects); i += 6) {
    const uint32_t topRgba {static_cast<uint32_t>(vrects[i + 4])};
    const uint32_t botRgba {static_cast<uint32_t>(vrects[i + 5])};
    const ImU32 topCol {IM_COL32((topRgba >> 24) & 0xFFu, (topRgba >> 16) & 0xFFu,
      (topRgba >> 8) & 0xFFu, topRgba & 0xFFu)};
    const ImU32 botCol {IM_COL32((botRgba >> 24) & 0xFFu, (botRgba >> 16) & 0xFFu,
      (botRgba >> 8) & 0xFFu, botRgba & 0xFFu)};
    single.AddRectFilledMultiColor(ImVec2(vrects[i], vrects[i + 1]),
      ImVec2(vrects[i + 2], vrects[i + 3]), topCol, topCol, botCol, botCol);
  }
  expectSame();
}

// A rounded outline's points, closed: the shape a gradient region border strokes.
static const ImVec2 OUTLINE[] {
  {20.f, 11.f}, {120.f, 11.f}, {124.f, 12.f}, {127.f, 15.f}, {128.f, 19.f},
  {128.f, 61.f}, {127.f, 65.f}, {124.f, 68.f}, {120.f, 69.f}, {20.f, 69.f},
  {16.f, 68.f}, {13.f, 65.f}, {12.f, 61.f}, {12.f, 19.f}, {13.f, 15.f},
  {16.f, 12.f},
};

TEST_P(DrawBatchTest, GradientPolylineWithOneColorMatchesPolyline) {
  const double stops[] {50.0, static_cast<double>(0xC8643240u)};
  const ImU32 col {IM_COL32(0xC8, 0x64, 0x32, 0x40)};
  for(const float thickness : {1.0f, 2.0f, 3.5f}) {
    for(const ImDrawFlags closed : {ImDrawFlags_None, ImDrawFlags_Closed}) {
      DrawBatch::addPolylineHorizontalGradient(&batched, OUTLINE,
        static_cast<int>(std::size(OUTLINE)), stops, std::size(stops), thickness, closed);
      single.AddPolyline(OUTLINE, static_cast<int>(std::size(OUTLINE)), col, thickness, closed);
    }
  }
  expectSame();
}

TEST_P(DrawBatchTest, GradientPolylineColorsFollowX) {
  const double stops[] {
    12.0, static_cast<double>(0xFF0000FFu),
    70.0, static_cast<double>(0x00FF00FFu),
    128.0, static_cast<double>(0x0000FF80u),
  };
  DrawBatch::addPolylineHorizontalGradient(&batched, OUTLINE,
    static_cast<int>(std::size(OUTLINE)), stops, std::size(stops), 2.f, ImDrawFlags_Closed);
  ASSERT_GT(batched.VtxBuffer.Size, 0);
  for(const ImDrawVert &vert : batched.VtxBuffer) {
    const ImU32 expected {DrawBatch::horizontalGradientColorAt(stops, 3, vert.pos.x)};
    EXPECT_EQ(vert.col & ~IM_COL32_A_MASK, expected & ~IM_COL32_A_MASK) << vert.pos.x;
    const ImU32 alpha {(vert.col >> IM_COL32_A_SHIFT) & 0xFFu};
    EXPECT_LE(alpha, (expected >> IM_COL32_A_SHIFT) & 0xFFu) << vert.pos.x;
  }
  EXPECT_EQ(DrawBatch::horizontalGradientColorAt(stops, 3, 0.f), IM_COL32(0xFF, 0, 0, 0xFF));
  EXPECT_EQ(DrawBatch::horizontalGradientColorAt(stops, 3, 41.f), IM_COL32(0x80, 0x80, 0, 0xFF));
  EXPECT_EQ(DrawBatch::horizontalGradientColorAt(stops, 3, 70.f), IM_COL32(0, 0xFF, 0, 0xFF));
  EXPECT_EQ(DrawBatch::horizontalGradientColorAt(stops, 3, 500.f), IM_COL32(0, 0, 0xFF, 0x80));
}

// A list reset for a new frame keeps its buffers but has a null write pointer
// until its first draw: a gradient outline drawn first must still color its own
// vertices, as a native region's border is in its freshly reset scratch list.
TEST_P(DrawBatchTest, GradientPolylineFirstAfterResetColorsItsVertices) {
  const double stops[] {
    12.0, static_cast<double>(0xFF0000FFu),
    128.0, static_cast<double>(0x0000FFFFu),
  };
  batched.AddRectFilled(ImVec2(0, 0), ImVec2(50, 50), IM_COL32_WHITE);
  batched._ResetForNewFrame();
  batched._SetPixelDensity(1.f);
  batched.PushTexture(atlas);
  batched.PushClipRect(ImVec2(0, 0), ImVec2(400, 300));
  ASSERT_EQ(batched.VtxBuffer.Size, 0);
  ASSERT_NE(batched.VtxBuffer.Data, nullptr);
  ASSERT_EQ(batched._VtxWritePtr, nullptr);
  DrawBatch::addPolylineHorizontalGradient(&batched, OUTLINE,
    static_cast<int>(std::size(OUTLINE)), stops, std::size(stops), 2.f, ImDrawFlags_Closed);
  ASSERT_GT(batched.VtxBuffer.Size, 0);
  for(const ImDrawVert &vert : batched.VtxBuffer) {
    const ImU32 expected {DrawBatch::horizontalGradientColorAt(stops, 2, vert.pos.x)};
    EXPECT_EQ(vert.col & ~IM_COL32_A_MASK, expected & ~IM_COL32_A_MASK) << vert.pos.x;
  }
}

TEST_P(DrawBatchTest, PartialGroupIsIgnored) {
  const ImU32 col {IM_COL32_WHITE};
  const double vrects[] {
    10.0, 20.0, 11.0, 81.0, static_cast<double>(0xFFFFFFFFu), static_cast<double>(0xFFFFFFFFu),
    11.0, 15.0, 12.0, 16.0, static_cast<double>(0xFFFFFFFFu),
  };
  DrawBatch::addLines(&batched, LINES, 7, col, 1.0f);
  DrawBatch::addRectsFilled(&batched, RECTS, 6, col);
  DrawBatch::addRectsFilledMultiColor(&batched, RECTS, 5, col, col, col, col);
  DrawBatch::addRectsFilledVerticalGradient(&batched, vrects, std::size(vrects));
  single.AddLine(ImVec2(LINES[0], LINES[1]), ImVec2(LINES[2], LINES[3]), col, 1.0f);
  single.AddRectFilled(ImVec2(RECTS[0], RECTS[1]), ImVec2(RECTS[2], RECTS[3]), col);
  single.AddRectFilledMultiColor(ImVec2(RECTS[0], RECTS[1]),
    ImVec2(RECTS[2], RECTS[3]), col, col, col, col);
  single.AddRectFilledMultiColor(ImVec2(vrects[0], vrects[1]),
    ImVec2(vrects[2], vrects[3]), col, col, col, col);
  expectSame();
}

INSTANTIATE_TEST_SUITE_P(Flags, DrawBatchTest, testing::Values(
  ImDrawFlags_UseVtxOffset,
  ImDrawFlags_UseVtxOffset | ImDrawFlags_AALines,
  ImDrawFlags_UseVtxOffset | ImDrawFlags_AALines |
    ImDrawFlags_AAFill
));
