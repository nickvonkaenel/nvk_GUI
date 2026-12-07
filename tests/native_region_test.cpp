#include "draw_test_context.hpp"
#include "../src/native_region.hpp"
#include "../src/image.hpp"

#include <gtest/gtest.h>
#include <imgui/imgui_internal.h>

static int noopDrawer(void *, const NvkGui_RegionInfo *, NvkGui_RegionPainter *,
  const NvkGui_RegionPaintApi *)
{
  return 0;
}

struct NativeRegionTest : testing::Test, DrawTestContext {
  NativeRegionTest()
    : src {&shared}, out {&shared}, scratch {&shared}
  {
    shared.InitialDrawFlags = ImDrawFlags_UseVtxOffset;
    src._ResetForNewFrame();
    src._SetPixelDensity(1.f);
    src.PushTexture(atlas);
    src.PushClipRect(ImVec2(0, 0), ImVec2(100, 100));
    drawer = NativeRegion::registerDrawer("native_region_test", &noopDrawer, nullptr);
  }

  // what a drawer would paint: one filled rectangle over the whole region
  static bool paintRect(const NativeRegion::Payload &payload, ImDrawList *dl)
  {
    dl->AddRectFilled(payload.min, payload.max, IM_COL32_WHITE);
    return payload.key == 1;
  }

  ImDrawListSharedData &shared {*ImGui::GetDrawListSharedData()};
  ImDrawList src, out, scratch;
  ImTextureRef atlas {static_cast<ImTextureID>(42)};
  int drawer;
};

TEST_F(NativeRegionTest, ListWithoutRegionIsLeftAlone) {
  src.AddRectFilled(ImVec2(0, 0), ImVec2(10, 10), IM_COL32_WHITE);
  bool live {};
  EXPECT_FALSE(NativeRegion::expand(src, out, scratch, atlas, &paintRect, &live));
  EXPECT_EQ(out.VtxBuffer.Size, 0);
  EXPECT_FALSE(live);
}

TEST_F(NativeRegionTest, UnknownDrawerIsRefused) {
  EXPECT_FALSE(NativeRegion::add(&src, -1, 0, ImVec2(0, 0), ImVec2(1, 1)));
  EXPECT_FALSE(NativeRegion::add(&src, 1 << 20, 0, ImVec2(0, 0), ImVec2(1, 1)));
}

TEST_F(NativeRegionTest, MarkerIsReplacedInPlace) {
  src.AddRectFilled(ImVec2(0, 0), ImVec2(10, 10), IM_COL32_WHITE);         // behind
  ASSERT_TRUE(NativeRegion::add(&src, drawer, 1, ImVec2(20, 20), ImVec2(60, 60)));
  src.AddRectFilled(ImVec2(30, 30), ImVec2(40, 40), IM_COL32_BLACK);       // in front

  bool live {};
  ASSERT_TRUE(NativeRegion::expand(src, out, scratch, atlas, &paintRect, &live));
  EXPECT_TRUE(live);

  // the script's own geometry is kept as is, the painted rectangle appended
  EXPECT_EQ(out.VtxBuffer.Size, src.VtxBuffer.Size + 4);
  EXPECT_EQ(out.IdxBuffer.Size, src.IdxBuffer.Size + 6);

  std::vector<const ImDrawCmd *> drawn;
  for(const ImDrawCmd &cmd : out.CmdBuffer) {
    EXPECT_EQ(cmd.UserCallback, nullptr); // no marker reaches the renderer
    if(cmd.ElemCount)
      drawn.push_back(&cmd);
  }
  ASSERT_EQ(drawn.size(), 3u);

  // order: behind, region, in front
  EXPECT_EQ(drawn[0]->IdxOffset, 0u);
  const ImDrawCmd &region {*drawn[1]};
  EXPECT_EQ(region.VtxOffset, static_cast<unsigned int>(src.VtxBuffer.Size));
  EXPECT_EQ(region.IdxOffset, static_cast<unsigned int>(src.IdxBuffer.Size));
  EXPECT_EQ(region.ElemCount, 6u);
  EXPECT_EQ(region.TexRef.GetTexID(), atlas.GetTexID());
  EXPECT_EQ(region.ClipRect.x, 20.f);
  EXPECT_EQ(region.ClipRect.w, 60.f);
  EXPECT_EQ(out.VtxBuffer[region.VtxOffset].pos.x, 20.f);
  EXPECT_GT(drawn[2]->IdxOffset, drawn[0]->IdxOffset);
  EXPECT_LT(drawn[2]->IdxOffset, region.IdxOffset);
}

TEST_F(NativeRegionTest, RegionIsClippedByTheWindow) {
  ASSERT_TRUE(NativeRegion::add(&src, drawer, 0, ImVec2(80, 80), ImVec2(150, 150)));
  bool live {};
  ASSERT_TRUE(NativeRegion::expand(src, out, scratch, atlas, &paintRect, &live));
  EXPECT_FALSE(live);
  bool found {};
  for(const ImDrawCmd &cmd : out.CmdBuffer) {
    if(!cmd.ElemCount)
      continue;
    found = true;
    EXPECT_EQ(cmd.ClipRect.x, 80.f);
    EXPECT_EQ(cmd.ClipRect.z, 100.f); // window clip
  }
  EXPECT_TRUE(found);
}

TEST_F(NativeRegionTest, RegionOutsideTheWindowIsSkipped) {
  ASSERT_TRUE(NativeRegion::add(&src, drawer, 1, ImVec2(200, 200), ImVec2(300, 300)));
  bool live {};
  ASSERT_TRUE(NativeRegion::expand(src, out, scratch, atlas, &paintRect, &live));
  EXPECT_FALSE(live); // never painted
  EXPECT_EQ(out.VtxBuffer.Size, src.VtxBuffer.Size);
}

TEST_F(NativeRegionTest, ReregisteringReplacesTheDrawer) {
  EXPECT_EQ(NativeRegion::registerDrawer("native_region_test", nullptr, nullptr), drawer);
  EXPECT_FALSE(NativeRegion::add(&src, drawer, 0, ImVec2(0, 0), ImVec2(1, 1)));
  NativeRegion::registerDrawer("native_region_test", &noopDrawer, nullptr);
  EXPECT_TRUE(NativeRegion::add(&src, drawer, 0, ImVec2(0, 0), ImVec2(1, 1)));
}

TEST_F(NativeRegionTest, ReplayRetainsGeometryCapacity) {
  src.AddRectFilled(ImVec2(0, 0), ImVec2(10, 10), IM_COL32_WHITE);
  ASSERT_TRUE(NativeRegion::add(&src, drawer, 1, ImVec2(20, 20), ImVec2(60, 60)));
  bool live {};
  ASSERT_TRUE(NativeRegion::expand(src, out, scratch, atlas, &paintRect, &live));
  out.VtxBuffer.reserve(out.VtxBuffer.Capacity + 512);
  out.IdxBuffer.reserve(out.IdxBuffer.Capacity + 512);
  auto *vertices = out.VtxBuffer.Data;
  auto *indices = out.IdxBuffer.Data;
  const int vertexCapacity = out.VtxBuffer.Capacity, indexCapacity = out.IdxBuffer.Capacity;
  for(int i = 0; i < 10; ++i) {
    ASSERT_TRUE(NativeRegion::expand(src, out, scratch, atlas, &paintRect, &live));
    EXPECT_EQ(out.VtxBuffer.Data, vertices);
    EXPECT_EQ(out.IdxBuffer.Data, indices);
    EXPECT_EQ(out.VtxBuffer.Capacity, vertexCapacity);
    EXPECT_EQ(out.IdxBuffer.Capacity, indexCapacity);
  }
}

// Text through the painter: only glyphs the frame already baked, placed and
// coloured exactly as DrawList_AddText places them, without touching the atlas.

struct TextRequest {
  double x, y;
  unsigned int rgba;
  const char *text;
};

static int textDrawer(void *user, const NvkGui_RegionInfo *,
  NvkGui_RegionPainter *painter, const NvkGui_RegionPaintApi *api)
{
  const auto *request {static_cast<const TextRequest *>(user)};
  if(api->version >= NVKGUI_NATIVE_REGION_ABI_TEXT && api->text)
    api->text(painter, request->x, request->y, request->rgba, request->text, -1);
  return 0;
}

struct NativeRegionTextTest : NativeRegionTest {
  // the region's painted vertices, from a marker added with the current font
  std::vector<ImDrawVert> paint(const TextRequest &request)
  {
    const int textDrawerIndex {NativeRegion::registerDrawer(
      "native_region_text_test", &textDrawer, const_cast<TextRequest *>(&request))};
    ImDrawList list {&shared};
    list._ResetForNewFrame();
    list._SetPixelDensity(1.f);
    list.PushTexture(atlas);
    list.PushClipRect(ImVec2(0, 0), ImVec2(100, 100));
    EXPECT_TRUE(NativeRegion::add(&list, textDrawerIndex, 0, ImVec2(0, 0), ImVec2(100, 100)));
    std::vector<ImVec2> points;
    const NativeRegion::Paint painter {[&](const NativeRegion::Payload &payload, ImDrawList *dl) {
      return NativeRegion::paint(payload, dl, 1.f, points);
    }};
    bool live {};
    EXPECT_TRUE(NativeRegion::expand(list, out, scratch, atlas, painter, &live));
    return {out.VtxBuffer.begin() + list.VtxBuffer.Size, out.VtxBuffer.end()};
  }

  ImFontBaked *baked()
  {
    return shared.Font->GetFontBaked(shared.FontSize);
  }
};

TEST_F(NativeRegionTextTest, TextMatchesAddText) {
  ASSERT_NE(shared.Font, nullptr);
  ImDrawList reference {&shared};
  reference._ResetForNewFrame();
  reference.PushTexture(atlas);
  reference.PushClipRect(ImVec2(0, 0), ImVec2(100, 100));
  reference.AddText(ImVec2(10.6f, 20.4f), IM_COL32(255, 0, 0, 255), "12");
  ASSERT_EQ(reference.VtxBuffer.Size, 8);

  const int glyphs {baked()->Glyphs.Size};
  const auto painted {paint({10.6, 20.4, 0xFF0000FF, "12"})};
  ASSERT_EQ(painted.size(), 8u);
  for(size_t i {}; i < painted.size(); ++i) {
    EXPECT_EQ(painted[i].pos.x, reference.VtxBuffer[i].pos.x);
    EXPECT_EQ(painted[i].pos.y, reference.VtxBuffer[i].pos.y);
    EXPECT_EQ(painted[i].uv.x, reference.VtxBuffer[i].uv.x);
    EXPECT_EQ(painted[i].uv.y, reference.VtxBuffer[i].uv.y);
    EXPECT_EQ(painted[i].col, reference.VtxBuffer[i].col);
  }
  EXPECT_EQ(baked()->Glyphs.Size, glyphs);
}

TEST_F(NativeRegionTextTest, GlyphsNotYetBakedAreSkipped) {
  ImDrawList reference {&shared};
  reference._ResetForNewFrame();
  reference.PushTexture(atlas);
  reference.PushClipRect(ImVec2(0, 0), ImVec2(100, 100));
  reference.AddText(ImVec2(10.f, 20.f), IM_COL32_WHITE, "3");
  ASSERT_EQ(reference.VtxBuffer.Size, 4);

  ImFontBaked *font {baked()};
  ASSERT_FALSE(font->IsGlyphLoaded('W'));
  const int glyphs {font->Glyphs.Size};
  const auto painted {paint({10.0, 20.0, 0xFFFFFFFF, "3W"})};
  EXPECT_EQ(painted.size(), 4u); // the baked '3' alone
  EXPECT_FALSE(font->IsGlyphLoaded('W'));
  EXPECT_EQ(font->Glyphs.Size, glyphs);
  EXPECT_EQ(painted[0].pos.x, reference.VtxBuffer[0].pos.x);
}

TEST_F(NativeRegionTextTest, FontGoneFromTheAtlasPaintsNothing) {
  ImDrawList reference {&shared};
  reference._ResetForNewFrame();
  reference.PushTexture(atlas);
  reference.AddText(ImVec2(0, 0), IM_COL32_WHITE, "4");
  ImFont *font {shared.Font};
  ImFont gone; // a font the atlas no longer holds
  shared.Font = &gone;
  const auto painted {paint({10.0, 20.0, 0xFFFFFFFF, "4"})};
  shared.Font = font;
  EXPECT_TRUE(painted.empty());
}

TEST_F(NativeRegionTest, ImageUpdatesAndDrawsRequireAnInstalledLiveTexture) {
  Bitmap bitmap {2, 2, 4}, other {2, 2, 4};
  ImTextureData tex;
  auto installation {bitmap.installTexture(context, &tex)};
  tex.SetTexID(73);
  struct Request { Bitmap *image, *other; int expected; } request {&bitmap, &other, 0};
  const auto paintImage = [](void *user, const NvkGui_RegionInfo *, NvkGui_RegionPainter *p,
      const NvkGui_RegionPaintApi *api) -> int {
    auto &r {*static_cast<Request *>(user)};
    EXPECT_GE(api->version, NVKGUI_NATIVE_REGION_ABI_IMAGES);
    constexpr unsigned int pixel {0x123456ff};
    EXPECT_EQ(api->writeImage(p, nullptr, 0, 0, 1, 1, &pixel), 0);
    EXPECT_EQ(api->writeImage(p, r.other, 0, 0, 1, 1, &pixel), 0);
    EXPECT_EQ(api->writeImage(p, r.image, 2, 0, 1, 1, &pixel), 0);
    EXPECT_EQ(api->writeImage(p, r.image, 1, 0, 1, 1, &pixel), r.expected);
    EXPECT_EQ(api->drawImage(p, r.other, 0, 0, 8, 8, 0, 0, 1, 1), 0);
    EXPECT_EQ(api->drawImage(p, r.image, 0, 0, 8, 8, 0, 0, 1, 1), r.expected);
    api->rectFilled(p, 10, 10, 20, 20, 0xffffffff, 0);
    return 0;
  };
  const int index {NativeRegion::registerDrawer("native_region_image_test",paintImage,&request)};
  EXPECT_TRUE(NativeRegion::add(&src,index,0,ImVec2(0,0),ImVec2(100,100)));
  std::vector<ImVec2> points;
  auto replay = [&] {
    bool live {};
    return NativeRegion::expand(src,out,scratch,atlas,[&](const auto &payload,auto *dl) {
      return NativeRegion::paint(payload,dl,1.f,points);
    }, &live);
  };
  EXPECT_TRUE(replay()); // WantCreate
  EXPECT_EQ(tex.Updates.Size, 0);
  tex.SetStatus(ImTextureStatus_OK);
  request.expected = 1;
  EXPECT_TRUE(replay());
  EXPECT_EQ(tex.Status, ImTextureStatus_WantUpdates);
  EXPECT_EQ(tex.Updates.Size, 1);
  const auto *bytes {static_cast<unsigned char *>(tex.GetPixelsAt(1,0))};
  EXPECT_EQ(bytes[0], 0x12);
  EXPECT_EQ(bytes[1], 0x34);
  EXPECT_EQ(bytes[2], 0x56);
  std::vector<ImTextureID> ids;
  for(const auto &cmd : out.CmdBuffer)
    if(cmd.ElemCount) ids.push_back(cmd.GetTexID());
  EXPECT_EQ(ids, (std::vector<ImTextureID>{73,atlas.GetTexID()}));
  EXPECT_TRUE(replay()); // a second write before upload accumulates
  EXPECT_EQ(tex.Updates.Size, 2);
  request.expected = 0;
  tex.WantDestroyNextFrame = true;
  EXPECT_TRUE(replay());
  EXPECT_EQ(tex.Updates.Size, 2);
  installation.uninstall(nullptr);
}
