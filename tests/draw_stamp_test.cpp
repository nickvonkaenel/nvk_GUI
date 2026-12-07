#include "draw_test_context.hpp"
#include "../src/draw_stamp.hpp"

#include <cstring>
#include <gtest/gtest.h>
#include <imgui/imgui_internal.h>

namespace {
void dummyCallback(const ImDrawList *, const ImDrawCmd *) {}

void drawSampleScene(ImDrawList &dl, const ImVec2 origin)
{
  dl.AddRectFilled(
    ImVec2(origin.x + 2.f, origin.y + 3.f),
    ImVec2(origin.x + 42.f, origin.y + 30.f),
    IM_COL32(40, 50, 60, 220), 4.f);
  dl.AddLine(
    ImVec2(origin.x + 4.f, origin.y + 8.f),
    ImVec2(origin.x + 38.f, origin.y + 24.f),
    IM_COL32(255, 180, 40, 255), 1.5f);
  dl.AddCircleFilled(
    ImVec2(origin.x + 20.f, origin.y + 16.f), 8.f,
    IM_COL32(80, 200, 160, 200), 16);
  dl.PathClear();
  dl.PathArcTo(ImVec2(origin.x + 20.f, origin.y + 16.f), 12.f, 0.5f, 3.8f, 18);
  dl.PathStroke(IM_COL32(220, 230, 240, 255), 2.f);
}
} // namespace

struct DrawStampTest : testing::Test, DrawTestContext {
  DrawStampTest()
    : atlas {ImGui::GetIO().Fonts}, stamped {&shared}, direct {&shared}
  {
    shared.InitialDrawFlags =
      ImDrawFlags_UseVtxOffset | ImDrawFlags_AALines | ImDrawFlags_AAFill;
    reset(stamped);
    reset(direct);
  }

  void reset(ImDrawList &dl, const float density = 1.f)
  {
    dl._ResetForNewFrame();
    dl._SetPixelDensity(density);
    dl.PushTexture(atlas->TexRef);
    dl.PushClipRect(ImVec2(0, 0), ImVec2(800, 600));
  }

  void expectSame(const ImDrawList &a, const ImDrawList &b)
  {
    ASSERT_EQ(a.VtxBuffer.Size, b.VtxBuffer.Size);
    ASSERT_EQ(a.IdxBuffer.Size, b.IdxBuffer.Size);
    ASSERT_EQ(a.CmdBuffer.Size, b.CmdBuffer.Size);
    EXPECT_EQ(0, std::memcmp(a.VtxBuffer.Data, b.VtxBuffer.Data,
      a.VtxBuffer.size_in_bytes()));
    EXPECT_EQ(0, std::memcmp(a.IdxBuffer.Data, b.IdxBuffer.Data,
      a.IdxBuffer.size_in_bytes()));
    for(int i {}; i < a.CmdBuffer.Size; ++i) {
      EXPECT_EQ(a.CmdBuffer[i].ElemCount, b.CmdBuffer[i].ElemCount);
      EXPECT_EQ(a.CmdBuffer[i].VtxOffset, b.CmdBuffer[i].VtxOffset);
      EXPECT_EQ(a.CmdBuffer[i].IdxOffset, b.CmdBuffer[i].IdxOffset);
      EXPECT_FLOAT_EQ(a.CmdBuffer[i].ClipRect.x, b.CmdBuffer[i].ClipRect.x);
      EXPECT_FLOAT_EQ(a.CmdBuffer[i].ClipRect.y, b.CmdBuffer[i].ClipRect.y);
      EXPECT_FLOAT_EQ(a.CmdBuffer[i].ClipRect.z, b.CmdBuffer[i].ClipRect.z);
      EXPECT_FLOAT_EQ(a.CmdBuffer[i].ClipRect.w, b.CmdBuffer[i].ClipRect.w);
    }
  }

  ImDrawListSharedData &shared {*ImGui::GetDrawListSharedData()};
  ImFontAtlas *atlas;
  ImDrawList stamped, direct;
};

TEST_F(DrawStampTest, ReplayMatchesDirectByteForByte) {
  DrawStampData stamp;
  const ImVec2 origin(50.f, 70.f);

  // Prefix geometry before the stamp so offsets are non-zero.
  stamped.AddRectFilled(ImVec2(0, 0), ImVec2(10, 10), IM_COL32_WHITE);
  stamp.begin(&stamped, atlas, origin);
  drawSampleScene(stamped, origin);
  ASSERT_TRUE(stamp.end(&stamped, atlas));
  ASSERT_TRUE(stamp.valid());
  EXPECT_GT(stamp.vertexCount(), 0u);
  EXPECT_GT(stamp.indexCount(), 0u);

  // Replay into a fresh draw list with a different prefix and suffix.
  reset(stamped);
  reset(direct);
  for(ImDrawList *dl : {&stamped, &direct})
    dl->AddRectFilled(ImVec2(1, 2), ImVec2(12, 14), IM_COL32(10, 20, 30, 255));

  ASSERT_TRUE(stamp.replay(&stamped, atlas, origin));
  drawSampleScene(direct, origin);

  for(ImDrawList *dl : {&stamped, &direct})
    dl->AddLine(ImVec2(200, 10), ImVec2(250, 20), IM_COL32_WHITE, 1.f);

  expectSame(stamped, direct);
}

TEST_F(DrawStampTest, TranslatesCleanlyOnIntegerShiftAndRejectsSubpixelShift) {
  DrawStampData stamp;
  stamp.begin(&stamped, atlas, ImVec2(10.f, 20.f));
  drawSampleScene(stamped, ImVec2(10.f, 20.f));
  ASSERT_TRUE(stamp.end(&stamped, atlas));

  // Integer shift at density 1.0 replays cleanly and shifts every vertex.
  reset(stamped);
  reset(direct);
  ASSERT_TRUE(stamp.replay(&stamped, atlas, ImVec2(130.f, 95.f)));
  drawSampleScene(direct, ImVec2(130.f, 95.f));
  ASSERT_EQ(stamped.VtxBuffer.Size, direct.VtxBuffer.Size);
  ASSERT_EQ(stamped.IdxBuffer.Size, direct.IdxBuffer.Size);
  for(int i {}; i < stamped.VtxBuffer.Size; ++i) {
    EXPECT_NEAR(stamped.VtxBuffer[i].pos.x, direct.VtxBuffer[i].pos.x, 1e-4f);
    EXPECT_NEAR(stamped.VtxBuffer[i].pos.y, direct.VtxBuffer[i].pos.y, 1e-4f);
    EXPECT_EQ(stamped.VtxBuffer[i].col, direct.VtxBuffer[i].col);
  }

  // Half-pixel shift at density 1.0 is rejected so caller re-records crisply.
  reset(stamped);
  EXPECT_FALSE(stamp.replay(&stamped, atlas, ImVec2(10.5f, 20.f)));
}

TEST_F(DrawStampTest, NestedClipRectsTranslateAndIntersectOuterClip) {
  DrawStampData stamp;
  const ImVec2 origin(100.f, 100.f);
  stamp.begin(&stamped, atlas, origin);
  stamped.AddRectFilled(ImVec2(100, 100), ImVec2(150, 150), IM_COL32_WHITE);
  stamped.PushClipRect(ImVec2(110, 110), ImVec2(140, 140), true);
  stamped.AddRectFilled(ImVec2(105, 105), ImVec2(145, 145), IM_COL32(255, 0, 0, 255));
  stamped.PopClipRect();
  stamped.AddRectFilled(ImVec2(100, 145), ImVec2(150, 150), IM_COL32(0, 255, 0, 255));
  ASSERT_TRUE(stamp.end(&stamped, atlas));
  EXPECT_EQ(stamp.segmentCount(), 3u);

  reset(stamped);
  reset(direct);
  // Replay at shifted origin with a tighter outer clip that cuts the nested clip.
  const ImVec2 shifted(200.f, 120.f);
  stamped.PushClipRect(ImVec2(215, 100), ImVec2(400, 300), true);
  direct.PushClipRect(ImVec2(215, 100), ImVec2(400, 300), true);

  ASSERT_TRUE(stamp.replay(&stamped, atlas, shifted));
  direct.AddRectFilled(ImVec2(200, 120), ImVec2(250, 170), IM_COL32_WHITE);
  direct.PushClipRect(ImVec2(210, 130), ImVec2(240, 160), true);
  direct.AddRectFilled(ImVec2(205, 125), ImVec2(245, 165), IM_COL32(255, 0, 0, 255));
  direct.PopClipRect();
  direct.AddRectFilled(ImVec2(200, 165), ImVec2(250, 170), IM_COL32(0, 255, 0, 255));

  expectSame(stamped, direct);
}

TEST_F(DrawStampTest, RejectsCallbacksAndNonAtlasTextures) {
  DrawStampData stamp;
  stamp.begin(&stamped, atlas, ImVec2(0, 0));
  stamped.AddRectFilled(ImVec2(0, 0), ImVec2(10, 10), IM_COL32_WHITE);
  stamped.AddCallback(&dummyCallback, nullptr);
  EXPECT_FALSE(stamp.end(&stamped, atlas));
  EXPECT_FALSE(stamp.valid());

  reset(stamped);
  stamp.begin(&stamped, atlas, ImVec2(0, 0));
  const ImTextureRef other {static_cast<ImTextureID>(99999)};
  stamped.AddImage(other, ImVec2(0, 0), ImVec2(16, 16));
  EXPECT_FALSE(stamp.end(&stamped, atlas));
  EXPECT_FALSE(stamp.valid());
}

TEST_F(DrawStampTest, ReplaysTrackedImagesAndInvalidatesWhenDestroyed) {
  struct FakeImage {
    unsigned int uniqId;
    bool alive;
    ImTextureRef tex;
  };
  FakeImage imgA {101, true, ImTextureRef(static_cast<ImTextureID>(5001))};
  FakeImage imgB {102, true, ImTextureRef(static_cast<ImTextureID>(5002))};
  auto resolve = [](void *, void *handle, unsigned int uniqId, ImTextureRef *out) -> bool {
    FakeImage *img {static_cast<FakeImage *>(handle)};
    if(!img->alive || img->uniqId != uniqId)
      return false;
    *out = img->tex;
    return true;
  };

  DrawStampData stamp;
  stamp.begin(&stamped, atlas, ImVec2(10, 20));
  stamped.AddRectFilled(ImVec2(10, 20), ImVec2(30, 40), IM_COL32_WHITE);
  stamp.noteImage(&imgA, imgA.uniqId, imgA.tex);
  stamped.AddImage(imgA.tex, ImVec2(12, 22), ImVec2(28, 38));
  stamp.noteImage(&imgB, imgB.uniqId, imgB.tex);
  stamped.AddImage(imgB.tex, ImVec2(30, 22), ImVec2(46, 38));
  stamped.AddRectFilled(ImVec2(50, 20), ImVec2(60, 30), IM_COL32(255, 0, 0, 255));
  ASSERT_TRUE(stamp.end(&stamped, atlas));

  // Replay translated by (+5, +7) and verify exact parity against direct draws.
  reset(stamped);
  ASSERT_TRUE(stamp.replay(&stamped, atlas, ImVec2(15, 27), resolve, nullptr));
  direct.AddRectFilled(ImVec2(15, 27), ImVec2(35, 47), IM_COL32_WHITE);
  direct.AddImage(imgA.tex, ImVec2(17, 29), ImVec2(33, 45));
  direct.AddImage(imgB.tex, ImVec2(35, 29), ImVec2(51, 45));
  direct.AddRectFilled(ImVec2(55, 27), ImVec2(65, 37), IM_COL32(255, 0, 0, 255));
  expectSame(stamped, direct);

  // Without a resolver, a stamp containing tracked images declines replay.
  reset(stamped);
  EXPECT_FALSE(stamp.replay(&stamped, atlas, ImVec2(15, 27)));

  // Destroying an image or recycling its address with a new uniqId invalidates replay.
  imgA.alive = false;
  reset(stamped);
  EXPECT_FALSE(stamp.replay(&stamped, atlas, ImVec2(15, 27), resolve, nullptr));

  imgA.alive = true;
  imgA.uniqId = 999;
  reset(stamped);
  EXPECT_FALSE(stamp.replay(&stamped, atlas, ImVec2(15, 27), resolve, nullptr));
}

TEST_F(DrawStampTest, InvalidatesOnDensityAndAtlasChange) {
  DrawStampData stamp;
  stamp.begin(&stamped, atlas, ImVec2(0, 0));
  drawSampleScene(stamped, ImVec2(0, 0));
  ASSERT_TRUE(stamp.end(&stamped, atlas));

  // Density change invalidates replay.
  reset(stamped, 2.f);
  EXPECT_FALSE(stamp.replay(&stamped, atlas, ImVec2(0, 0)));

  // Same density succeeds, then atlas TexNextUniqueID bump invalidates.
  reset(stamped, 1.f);
  EXPECT_TRUE(stamp.replay(&stamped, atlas, ImVec2(0, 0)));
  atlas->TexNextUniqueID += 1;
  EXPECT_FALSE(stamp.replay(&stamped, atlas, ImVec2(0, 0)));
}

TEST_F(DrawStampTest, HandlesEmptyStamp) {
  DrawStampData stamp;
  stamp.begin(&stamped, atlas, ImVec2(10, 10));
  ASSERT_TRUE(stamp.end(&stamped, atlas));
  EXPECT_EQ(stamp.vertexCount(), 0u);
  EXPECT_TRUE(stamp.replay(&stamped, atlas, ImVec2(20, 30)));
}

TEST_F(DrawStampTest, InvalidatesWhenClipWidensOverCpuCulledText) {
  // Ruler with a visible tick and an offscreen label CPU-culled to zero verts.
  reset(stamped);
  stamped.PushClipRect(ImVec2(0, 0), ImVec2(100, 40), true);
  DrawStampData stamp;
  stamp.begin(&stamped, atlas, ImVec2(0, 0));
  stamped.AddLine(ImVec2(10, 0), ImVec2(10, 10), IM_COL32_WHITE, 1.f);
  const int vtxBefore {stamped.VtxBuffer.Size};
  stamped.AddText(ImVec2(150, 4), IM_COL32_WHITE, "1.0s");
  ASSERT_EQ(stamped.VtxBuffer.Size, vtxBefore);
  stamp.noteText(&stamped, ImVec2(150, 4), 13.f, "1.0s", vtxBefore, stamped.VtxBuffer.Size);
  ASSERT_TRUE(stamp.end(&stamped, atlas));

  // Same or narrower clip replays cleanly.
  reset(stamped);
  stamped.PushClipRect(ImVec2(0, 0), ImVec2(100, 40), true);
  EXPECT_TRUE(stamp.replay(&stamped, atlas, ImVec2(0, 0)));

  reset(stamped);
  stamped.PushClipRect(ImVec2(0, 0), ImVec2(80, 40), true);
  EXPECT_TRUE(stamp.replay(&stamped, atlas, ImVec2(0, 0)));

  // Widening clip (or scrolling origin left) invalidates so label renders.
  reset(stamped);
  stamped.PushClipRect(ImVec2(0, 0), ImVec2(200, 40), true);
  EXPECT_FALSE(stamp.replay(&stamped, atlas, ImVec2(0, 0)));

  reset(stamped);
  stamped.PushClipRect(ImVec2(0, 0), ImVec2(100, 40), true);
  EXPECT_FALSE(stamp.replay(&stamped, atlas, ImVec2(-60, 0)));

  // Empty stamp with only CPU-culled text also invalidates when clip widens.
  reset(stamped);
  stamped.PushClipRect(ImVec2(0, 0), ImVec2(100, 40), true);
  DrawStampData emptyTextStamp;
  emptyTextStamp.begin(&stamped, atlas, ImVec2(0, 0));
  const int emptyBefore {stamped.VtxBuffer.Size};
  stamped.AddText(ImVec2(150, 4), IM_COL32_WHITE, "label");
  emptyTextStamp.noteText(&stamped, ImVec2(150, 4), 13.f, "label", emptyBefore, stamped.VtxBuffer.Size);
  ASSERT_TRUE(emptyTextStamp.end(&stamped, atlas));
  EXPECT_EQ(emptyTextStamp.vertexCount(), 0u);

  reset(stamped);
  stamped.PushClipRect(ImVec2(0, 0), ImVec2(100, 40), true);
  EXPECT_TRUE(emptyTextStamp.replay(&stamped, atlas, ImVec2(0, 0)));

  reset(stamped);
  stamped.PushClipRect(ImVec2(0, 0), ImVec2(200, 40), true);
  EXPECT_FALSE(emptyTextStamp.replay(&stamped, atlas, ImVec2(0, 0)));
}

TEST_F(DrawStampTest, PreservesNestedClipClampedToOuterClip) {
  reset(stamped);
  stamped.PushClipRect(ImVec2(100, 100), ImVec2(200, 200), true);

  DrawStampData stamp;
  stamp.begin(&stamped, atlas, ImVec2(100, 100));
  // Nested clip extends beyond every outer clip edge, so Dear ImGui clamps
  // cmd.ClipRect right onto m_recOuterClip.
  stamp.noteClipPush(ImVec2(50, 50), ImVec2(250, 250), true);
  stamped.PushClipRect(ImVec2(50, 50), ImVec2(250, 250), true);
  stamped.AddRectFilled(ImVec2(0, 0), ImVec2(300, 300), IM_COL32_WHITE);
  stamped.PopClipRect();
  stamp.noteClipPop(stamped._ClipRectStack.Size);
  ASSERT_TRUE(stamp.end(&stamped, atlas));

  // Same or tighter outer clip still matches exactly.
  reset(stamped);
  stamped.PushClipRect(ImVec2(100, 100), ImVec2(200, 200), true);
  EXPECT_TRUE(stamp.replay(&stamped, atlas, ImVec2(100, 100)));

  reset(stamped);
  stamped.PushClipRect(ImVec2(110, 100), ImVec2(190, 200), true);
  EXPECT_TRUE(stamp.replay(&stamped, atlas, ImVec2(100, 100)));

  // Expanding outer clip must invalidate so the caller's [50, 50, 250, 250]
  // nested clip is re-recorded instead of spilling to [0, 0, 400, 400].
  reset(stamped);
  stamped.PushClipRect(ImVec2(0, 0), ImVec2(400, 400), true);
  EXPECT_FALSE(stamp.replay(&stamped, atlas, ImVec2(100, 100)));

  // Non-intersecting clip push (or fullscreen clip) rejects caching outright.
  reset(stamped);
  stamped.PushClipRect(ImVec2(100, 100), ImVec2(200, 200), true);
  DrawStampData nonIntersect;
  nonIntersect.begin(&stamped, atlas, ImVec2(100, 100));
  nonIntersect.noteClipPush(ImVec2(50, 50), ImVec2(250, 250), false);
  stamped.PushClipRect(ImVec2(50, 50), ImVec2(250, 250), false);
  stamped.AddRectFilled(ImVec2(60, 60), ImVec2(240, 240), IM_COL32_WHITE);
  stamped.PopClipRect();
  EXPECT_FALSE(nonIntersect.end(&stamped, atlas));
  EXPECT_FALSE(nonIntersect.valid());
}

TEST_F(DrawStampTest, RejectsExternalSplitterAndUnderflowClipPop) {
  DrawStampData stamp;
  stamp.begin(&stamped, atlas, ImVec2(0, 0));
  stamped.AddRectFilled(ImVec2(0, 0), ImVec2(10, 10), IM_COL32_WHITE);
  stamp.noteSplitterUsed();
  EXPECT_FALSE(stamp.end(&stamped, atlas));
  EXPECT_FALSE(stamp.valid());

  reset(stamped);
  stamped.PushClipRect(ImVec2(10, 10), ImVec2(100, 100), true);
  DrawStampData popUnderflow;
  popUnderflow.begin(&stamped, atlas, ImVec2(0, 0));
  stamped.PopClipRect();
  popUnderflow.noteClipPop(stamped._ClipRectStack.Size);
  stamped.AddRectFilled(ImVec2(0, 0), ImVec2(50, 50), IM_COL32_WHITE);
  stamped.PushClipRect(ImVec2(10, 10), ImVec2(100, 100), true);
  EXPECT_FALSE(popUnderflow.end(&stamped, atlas));
  EXPECT_FALSE(popUnderflow.valid());
}

TEST_F(DrawStampTest, PropagatesClipConstraintsFromNestedStampReplay) {
  // Inner stamp records a local clip [0, 20, 80, 80] under [0, 0, 100, 100].
  reset(stamped);
  stamped.PushClipRect(ImVec2(0, 0), ImVec2(100, 100), true);
  DrawStampData inner;
  inner.begin(&stamped, atlas, ImVec2(0, 0));
  inner.noteClipPush(ImVec2(0, 20), ImVec2(80, 80), true);
  stamped.PushClipRect(ImVec2(0, 20), ImVec2(80, 80), true);
  stamped.AddRectFilled(ImVec2(0, 0), ImVec2(100, 100), IM_COL32_WHITE);
  stamped.PopClipRect();
  inner.noteClipPop(stamped._ClipRectStack.Size);
  ASSERT_TRUE(inner.end(&stamped, atlas));

  // Outer stamp records a replay of inner under a tighter clip [10, 30, 70, 70],
  // which clamps inner's local clip onto outer's outer clip.
  reset(stamped);
  stamped.PushClipRect(ImVec2(10, 30), ImVec2(70, 70), true);
  DrawStampData outer;
  outer.begin(&stamped, atlas, ImVec2(0, 0));
  ASSERT_TRUE(inner.replay(&stamped, atlas, ImVec2(0, 0)));
  outer.noteStampReplay(inner, ImVec2(0, 0));
  ASSERT_TRUE(outer.end(&stamped, atlas));

  // Replaying outer under the same or tighter clip succeeds.
  reset(stamped);
  stamped.PushClipRect(ImVec2(10, 30), ImVec2(70, 70), true);
  EXPECT_TRUE(outer.replay(&stamped, atlas, ImVec2(0, 0)));

  // Expanding the clip must invalidate outer so inner's [0, 20, 80, 80] local
  // clip is preserved instead of spilling to [0, 0, 100, 100].
  reset(stamped);
  stamped.PushClipRect(ImVec2(0, 0), ImVec2(100, 100), true);
  EXPECT_FALSE(outer.replay(&stamped, atlas, ImVec2(0, 0)));
}

TEST_F(DrawStampTest, ReplaysLargeMeshExceeding16BitVertexLimit) {
  auto drawLargeMesh = [](ImDrawList &dl, const ImVec2 origin) {
    // 20,000 filled rects = 80,000 vertices > 65,535 (crosses 16-bit ImDrawIdx boundary).
    for(int i {}; i < 20000; ++i) {
      const float x {origin.x + static_cast<float>(i % 200)};
      const float y {origin.y + static_cast<float>(i / 200)};
      dl.AddRectFilledMultiColor(ImVec2(x, y), ImVec2(x + 1.f, y + 1.f),
        IM_COL32(255, 100, 50, 255), IM_COL32(255, 100, 50, 255),
        IM_COL32(50, 100, 255, 128), IM_COL32(50, 100, 255, 128));
    }
  };

  reset(stamped);
  stamped.Flags |= ImDrawFlags_UseVtxOffset;
  DrawStampData stamp;
  stamp.begin(&stamped, atlas, ImVec2(10, 20));
  drawLargeMesh(stamped, ImVec2(10, 20));
  ASSERT_TRUE(stamp.end(&stamped, atlas));
  EXPECT_EQ(stamp.vertexCount(), 80000u);
  EXPECT_EQ(stamp.indexCount(), 120000u);
  EXPECT_GE(stamp.segmentCount(), 2u);

  // Direct draw at translated origin with a leading and trailing rect.
  reset(direct);
  direct.Flags |= ImDrawFlags_UseVtxOffset;
  direct.AddRectFilled(ImVec2(1, 1), ImVec2(5, 5), IM_COL32_WHITE);
  drawLargeMesh(direct, ImVec2(50, 70));
  direct.AddRectFilled(ImVec2(6, 6), ImVec2(9, 9), IM_COL32_WHITE);

  // Replayed draw at translated origin with the same leading and trailing rect.
  reset(stamped);
  stamped.Flags |= ImDrawFlags_UseVtxOffset;
  stamped.AddRectFilled(ImVec2(1, 1), ImVec2(5, 5), IM_COL32_WHITE);
  ASSERT_TRUE(stamp.replay(&stamped, atlas, ImVec2(50, 70)));
  stamped.AddRectFilled(ImVec2(6, 6), ImVec2(9, 9), IM_COL32_WHITE);

  ASSERT_EQ(stamped.VtxBuffer.Size, direct.VtxBuffer.Size);
  ASSERT_EQ(stamped.IdxBuffer.Size, direct.IdxBuffer.Size);
  for(int i {}; i < direct.VtxBuffer.Size; ++i) {
    EXPECT_FLOAT_EQ(stamped.VtxBuffer[i].pos.x, direct.VtxBuffer[i].pos.x);
    EXPECT_FLOAT_EQ(stamped.VtxBuffer[i].pos.y, direct.VtxBuffer[i].pos.y);
    EXPECT_EQ(stamped.VtxBuffer[i].col, direct.VtxBuffer[i].col);
  }
  // Verify every triangle's resolved vertex indices match identically across VtxOffset splits.
  auto collectResolvedIndices = [](const ImDrawList &dl) {
    std::vector<unsigned int> out;
    out.reserve(static_cast<size_t>(dl.IdxBuffer.Size));
    for(const ImDrawCmd &cmd : dl.CmdBuffer) {
      for(unsigned int j {}; j < cmd.ElemCount; ++j)
        out.push_back(cmd.VtxOffset + static_cast<unsigned int>(dl.IdxBuffer[cmd.IdxOffset + j]));
    }
    return out;
  };
  EXPECT_EQ(collectResolvedIndices(stamped), collectResolvedIndices(direct));

  // Without UseVtxOffset, a > 65,535-vertex mesh is still rejected cleanly.
  reset(stamped);
  stamped.Flags &= ~ImDrawFlags_UseVtxOffset;
  DrawStampData noVtxOffset;
  noVtxOffset.begin(&stamped, atlas, ImVec2(0, 0));
  drawLargeMesh(stamped, ImVec2(0, 0));
  EXPECT_FALSE(noVtxOffset.end(&stamped, atlas));
  EXPECT_FALSE(noVtxOffset.valid());
}
