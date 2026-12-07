/* ReaImGui: ReaScript binding for Dear ImGui
 * Copyright (C) 2021-2025  Christian Fillion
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

#include "helper.hpp"
#include "drawlist.hpp"

#include "../src/color.hpp"
#include "../src/draw_batch.hpp"
#include "../src/font.hpp"
#include "../src/image.hpp"
#include "../src/nine_slice.hpp"

#include <cmath>
#include <imgui/imgui_internal.h> // ShadeVertsTransformPos
#include <vector>

API_SECTION("Draw List",
R"(This is the low-level list of polygons that ImGui functions are filling.
At the end of the frame, all draw lists are passed to the GPU for rendering.

Each dear imgui window contains its own Draw List.
You can use GetWindowDrawList() to access the current window draw list and draw
custom primitives.

The Draw List API uses absolute coordinates (0,0 is the top-left corner of the
primary monitor, not of your window!). See GetCursorScreenPos.)");

API_FUNC(0_1, DrawListProxy*, GetWindowDrawList, (Context*,ctx),
"The draw list associated to the current window, to append your own drawing primitives")
{
  return DrawListProxy::encode<DrawListProxy::Window>(ctx);
}

API_FUNC(0_1, DrawListProxy*, GetBackgroundDrawList, (Context*,ctx),
R"(This draw list will be the first rendering one. Useful to quickly draw
shapes/text behind dear imgui contents.)")
{
  return DrawListProxy::encode<DrawListProxy::Background>(ctx);
}

API_FUNC(0_1, DrawListProxy*, GetForegroundDrawList, (Context*,ctx),
R"(This draw list will be the last rendered one. Useful to quickly draw
shapes/text over dear imgui contents.)")
{
  return DrawListProxy::encode<DrawListProxy::Foreground>(ctx);
}

API_FUNC(0_1, void, DrawList_PushClipRect, (DrawListProxy*,draw_list)
(double,clip_rect_min_x) (double,clip_rect_min_y)
(double,clip_rect_max_x) (double,clip_rect_max_y)
(RO<bool*>,intersect_with_current_clip_rect,false),
R"(Render-level scissoring. Prefer using higher-level PushClipRect to affect
logic (hit-testing and widget culling).)")
{
  Context *ctx {};
  ImDrawList *dl {draw_list->get(&ctx)};
  const ImVec2 crMin(clip_rect_min_x, clip_rect_min_y);
  const ImVec2 crMax(clip_rect_max_x, clip_rect_max_y);
  const bool intersect {API_GET(intersect_with_current_clip_rect)};
  ctx->noteDrawListClipPush(dl, crMin, crMax, intersect);
  dl->PushClipRect(crMin, crMax, intersect);
}

API_FUNC(0_1, void, DrawList_PushClipRectFullScreen, (DrawListProxy*,draw_list),
"")
{
  Context *ctx {};
  ImDrawList *dl {draw_list->get(&ctx)};
  ctx->noteDrawListClipPush(dl, ImVec2(0, 0), ImVec2(0, 0), false);
  dl->PushClipRectFullScreen();
}

API_FUNC(0_1, void, DrawList_PopClipRect, (DrawListProxy*,draw_list),
"See DrawList_PushClipRect")
{
  Context *ctx {};
  ImDrawList *dl {draw_list->get(&ctx)};
  dl->PopClipRect();
  ctx->noteDrawListClipPop(dl);
}

static constexpr int NvkDrawFlags_None = 0, NvkDrawFlags_Closed = 1;
static constexpr int NvkDrawFlags_RoundCornersTopLeft = ImDrawFlags_RoundTopLeft;
static constexpr int NvkDrawFlags_RoundCornersTopRight = ImDrawFlags_RoundTopRight;
static constexpr int NvkDrawFlags_RoundCornersBottomLeft = ImDrawFlags_RoundBottomLeft;
static constexpr int NvkDrawFlags_RoundCornersBottomRight = ImDrawFlags_RoundBottomRight;
static constexpr int NvkDrawFlags_RoundCornersNone = ImDrawFlags_RoundNone;
static constexpr int NvkDrawFlags_RoundCornersTop = ImDrawFlags_RoundTop;
static constexpr int NvkDrawFlags_RoundCornersBottom = ImDrawFlags_RoundBottom;
static constexpr int NvkDrawFlags_RoundCornersLeft = ImDrawFlags_RoundLeft;
static constexpr int NvkDrawFlags_RoundCornersRight = ImDrawFlags_RoundRight;
static constexpr int NvkDrawFlags_RoundCornersAll = ImDrawFlags_RoundAll;

static ImDrawFlags drawFlags(int flags)
{
  return (flags & ~1) | ((flags & 1) ? ImDrawFlags_Closed : 0);
}

API_ENUM_NS(0_2, Nvk, DrawFlags_None, "");
API_ENUM_NS(0_2, Nvk, DrawFlags_Closed,
R"(DrawList_PathStroke, DrawList_AddPolyline: specify that shape should be
   closed (Important: this is always == 1 for legacy reason).)");
API_ENUM_NS(0_2, Nvk, DrawFlags_RoundCornersTopLeft,
R"(DrawList_AddRect, DrawList_AddRectFilled, DrawList_PathRect: enable rounding
   top-left corner only (when rounding > 0.0, we default to all corners).)");
API_ENUM_NS(0_2, Nvk, DrawFlags_RoundCornersTopRight,
R"(DrawList_AddRect, DrawList_AddRectFilled, DrawList_PathRect: enable rounding
   top-right corner only (when rounding > 0.0, we default to all corners).)");
API_ENUM_NS(0_2, Nvk, DrawFlags_RoundCornersBottomLeft,
R"(DrawList_AddRect, DrawList_AddRectFilled, DrawList_PathRect: enable rounding
   bottom-left corner only (when rounding > 0.0, we default to all corners).)");
API_ENUM_NS(0_2, Nvk, DrawFlags_RoundCornersBottomRight,
R"(DrawList_AddRect, DrawList_AddRectFilled, DrawList_PathRect: enable rounding
   bottom-right corner only (when rounding > 0.0, we default to all corners).)");
API_ENUM_NS(0_2, Nvk, DrawFlags_RoundCornersNone,
R"(DrawList_AddRect, DrawList_AddRectFilled, DrawList_PathRect: disable rounding
   on all corners (when rounding > 0.0). This is NOT zero, NOT an implicit flag!.)");
API_ENUM_NS(0_2, Nvk, DrawFlags_RoundCornersTop,    "");
API_ENUM_NS(0_2, Nvk, DrawFlags_RoundCornersBottom, "");
API_ENUM_NS(0_2, Nvk, DrawFlags_RoundCornersLeft,   "");
API_ENUM_NS(0_2, Nvk, DrawFlags_RoundCornersRight,  "");
API_ENUM_NS(0_2, Nvk, DrawFlags_RoundCornersAll,    "");

API_SUBSECTION("Primitives",
R"(Filled shapes must always use clockwise winding order! The anti-aliasing
fringe depends on it. Counter-clockwise shapes will have "inward" anti-aliasing.
So e.g. `DrawList_PathArcTo(center, radius, PI * -0.5, PI)` is ok, whereas
`DrawList_PathArcTo(center, radius, PI, PI * -0.5)` won't have correct
anti-aliasing when followed by DrawList_PathFillConvex.

For rectangular primitives, "p_min" and "p_max" represent the upper-left and
lower-right corners.

For circle primitives, use "num_segments == 0" to automatically calculate
tessellation (preferred).)");

API_FUNC(0_1, void, DrawList_AddLine, (DrawListProxy*,draw_list)
(double,p1_x) (double,p1_y) (double,p2_x) (double,p2_y)
(int,col_rgba) (RO<double*>,thickness,1.0),
"")
{
  draw_list->get()->AddLine(
    ImVec2(p1_x, p1_y), ImVec2(p2_x, p2_y),
    Color::fromBigEndian(col_rgba), API_GET(thickness));
}

API_FUNC(0_1, void, DrawList_AddRect, (DrawListProxy*,draw_list)
(double,p_min_x) (double,p_min_y) (double,p_max_x) (double,p_max_y) (int,col_rgba)
(RO<double*>,rounding,0.0) (RO<int*>,flags,ImDrawFlags_None)
(RO<double*>,thickness,1.0),
"")
{
  draw_list->get()->AddRect(
    ImVec2(p_min_x, p_min_y), ImVec2(p_max_x, p_max_y),
    Color::fromBigEndian(col_rgba),
    API_GET(rounding), API_GET(thickness), drawFlags(API_GET(flags)));
}

API_FUNC(0_1, void, DrawList_AddRectFilled, (DrawListProxy*,draw_list)
(double,p_min_x) (double,p_min_y) (double,p_max_x) (double,p_max_y) (int,col_rgba)
(RO<double*>,rounding,0.0) (RO<int*>,flags,ImDrawFlags_None),
"")
{
  draw_list->get()->AddRectFilled(
    ImVec2(p_min_x, p_min_y), ImVec2(p_max_x, p_max_y),
    Color::fromBigEndian(col_rgba), API_GET(rounding), API_GET(flags));
}

API_FUNC(0_1, void, DrawList_AddRectFilledMultiColor, (DrawListProxy*,draw_list)
(double,p_min_x) (double,p_min_y) (double,p_max_x) (double,p_max_y)
(int,col_upr_left) (int,col_upr_right) (int,col_bot_right) (int,col_bot_left),
"")
{
  draw_list->get()->AddRectFilledMultiColor(
    ImVec2(p_min_x, p_min_y), ImVec2(p_max_x, p_max_y),
    Color::fromBigEndian(col_upr_left),  Color::fromBigEndian(col_upr_right),
    Color::fromBigEndian(col_bot_right), Color::fromBigEndian(col_bot_left));
}

API_FUNC(0_1, void, DrawList_AddQuad, (DrawListProxy*,draw_list)
(double,p1_x) (double,p1_y) (double,p2_x) (double,p2_y)
(double,p3_x) (double,p3_y) (double,p4_x) (double,p4_y)
(int,col_rgba) (RO<double*>,thickness,1.0),
"")
{
  draw_list->get()->AddQuad(
    ImVec2(p1_x, p1_y), ImVec2(p2_x, p2_y), ImVec2(p3_x, p3_y),
    ImVec2(p4_x, p4_y), Color::fromBigEndian(col_rgba), API_GET(thickness));
}

API_FUNC(0_1, void, DrawList_AddQuadFilled, (DrawListProxy*,draw_list)
(double,p1_x) (double,p1_y) (double,p2_x) (double,p2_y)
(double,p3_x) (double,p3_y) (double,p4_x) (double,p4_y)
(int,col_rgba),
"")
{
  draw_list->get()->AddQuadFilled(
    ImVec2(p1_x, p1_y), ImVec2(p2_x, p2_y), ImVec2(p3_x, p3_y),
    ImVec2(p4_x, p4_y), Color::fromBigEndian(col_rgba));
}

API_FUNC(0_1, void, DrawList_AddTriangle, (DrawListProxy*,draw_list)
(double,p1_x) (double,p1_y) (double,p2_x) (double,p2_y)
(double,p3_x) (double,p3_y) (int,col_rgba) (RO<double*>,thickness,1.0),
"")
{
  draw_list->get()->AddTriangle(
    ImVec2(p1_x, p1_y), ImVec2(p2_x, p2_y), ImVec2(p3_x, p3_y),
    Color::fromBigEndian(col_rgba), API_GET(thickness));
}

API_FUNC(0_1, void, DrawList_AddTriangleFilled, (DrawListProxy*,draw_list)
(double,p1_x) (double,p1_y) (double,p2_x) (double,p2_y)
(double,p3_x) (double,p3_y) (int,col_rgba),
"")
{
  draw_list->get()->AddTriangleFilled(
    ImVec2(p1_x, p1_y), ImVec2(p2_x, p2_y), ImVec2(p3_x, p3_y),
    Color::fromBigEndian(col_rgba));
}

API_FUNC(0_1, void, DrawList_AddCircle, (DrawListProxy*,draw_list)
(double,center_x) (double,center_y) (double,radius) (int,col_rgba)
(RO<int*>,num_segments,0) (RO<double*>,thickness,1.0),
R"(Use "num_segments == 0" to automatically calculate tessellation (preferred).)")
{
  draw_list->get()->AddCircle(ImVec2(center_x, center_y), radius,
    Color::fromBigEndian(col_rgba),
    API_GET(num_segments), API_GET(thickness));
}

API_FUNC(0_1, void, DrawList_AddCircleFilled, (DrawListProxy*,draw_list)
(double,center_x) (double,center_y) (double,radius) (int,col_rgba)
(RO<int*>,num_segments,0),
R"(Use "num_segments == 0" to automatically calculate tessellation (preferred).)")
{
  draw_list->get()->AddCircleFilled(ImVec2(center_x, center_y), radius,
    Color::fromBigEndian(col_rgba), API_GET(num_segments));
}

API_FUNC(0_1, void, DrawList_AddNgon, (DrawListProxy*,draw_list)
(double,center_x) (double,center_y) (double,radius) (int,col_rgba)
(int,num_segments) (RO<double*>,thickness,1.0),
"")
{
  draw_list->get()->AddNgon(ImVec2(center_x, center_y), radius,
    Color::fromBigEndian(col_rgba), num_segments, API_GET(thickness));
}

API_FUNC(0_1, void, DrawList_AddNgonFilled, (DrawListProxy*,draw_list)
(double,center_x) (double,center_y) (double,radius) (int,col_rgba)
(int,num_segments),
"")
{
  draw_list->get()->AddNgonFilled(ImVec2(center_x, center_y),
    radius, Color::fromBigEndian(col_rgba), num_segments);
}

API_FUNC(0_9, void, DrawList_AddEllipse, (DrawListProxy*,draw_list)
(double,center_x) (double,center_y) (double,radius_x) (double,radius_y) (int,col_rgba)
(RO<double*>,rot,0.0) (RO<int*>,num_segments,0) (RO<double*>,thickness,1.0),
"")
{
  draw_list->get()->AddEllipse(
    ImVec2(center_x, center_y), ImVec2(radius_x, radius_y),
    Color::fromBigEndian(col_rgba), API_GET(rot), API_GET(num_segments),
    API_GET(thickness));
}

API_FUNC(0_9, void, DrawList_AddEllipseFilled, (DrawListProxy*,draw_list)
(double,center_x) (double,center_y) (double,radius_x) (double,radius_y) (int,col_rgba)
(RO<double*>,rot,0.0) (RO<int*>,num_segments,0),
"")
{
  draw_list->get()->AddEllipseFilled(
    ImVec2(center_x, center_y), ImVec2(radius_x, radius_y),
    Color::fromBigEndian(col_rgba), API_GET(rot), API_GET(num_segments));
}

API_FUNC(0_1, void, DrawList_AddText, (DrawListProxy*,draw_list)
(double,x) (double,y) (int,col_rgba) (const char*,text),
"")
{
  Context *ctx {};
  ImDrawList *dl {draw_list->get(&ctx)};
  const ImU32 col {Color::fromBigEndian(col_rgba)};
  const int vtxBefore {dl->VtxBuffer.Size};
  dl->AddText(ImVec2(x, y), col, text);
  if((col & IM_COL32_A_MASK) != 0)
    ctx->noteDrawListText(dl, ImVec2(x, y), dl->_Data->FontSize, text, vtxBefore, dl->VtxBuffer.Size);
}

API_FUNC(0_4, void, DrawList_AddTextEx, (DrawListProxy*,draw_list)
(Font*,font) (double,font_size) (double,pos_x) (double,pos_y)
(int,col_rgba) (const char*,text) (RO<double*>,wrap_width,0.0)
(RO<double*>,cpu_fine_clip_rect_min_x) (RO<double*>,cpu_fine_clip_rect_min_y)
(RO<double*>,cpu_fine_clip_rect_max_x) (RO<double*>,cpu_fine_clip_rect_max_y),
R"(The last pushed font is used if font is nil.
The size of the last pushed font is used if font_size is 0.
cpu_fine_clip_rect_* only takes effect if all four are non-nil.)")
{
  col_rgba = Color::fromBigEndian(col_rgba);

  ImVec4 cpu_fine_clip_rect, *cpu_fine_clip_rect_ptr;
  if(cpu_fine_clip_rect_min_x && cpu_fine_clip_rect_min_y &&
      cpu_fine_clip_rect_max_x && cpu_fine_clip_rect_max_y) {
    cpu_fine_clip_rect.x = *cpu_fine_clip_rect_min_x;
    cpu_fine_clip_rect.y = *cpu_fine_clip_rect_min_y;
    cpu_fine_clip_rect.z = *cpu_fine_clip_rect_max_x;
    cpu_fine_clip_rect.w = *cpu_fine_clip_rect_max_y;
    cpu_fine_clip_rect_ptr = &cpu_fine_clip_rect;
  }
  else
    cpu_fine_clip_rect_ptr = nullptr;

  Context *ctx;
  ImDrawList *dl {draw_list->get(&ctx)};

  ImFont *imfont = nullptr;
  if(font) {
    assertValid(font);
    imfont = font->instance(ctx);
  }

  const int vtxBefore {dl->VtxBuffer.Size};
  dl->AddText(imfont, font_size, ImVec2(pos_x, pos_y), col_rgba,
    text, nullptr, API_GET(wrap_width), cpu_fine_clip_rect_ptr);
  if((col_rgba & IM_COL32_A_MASK) != 0) {
    const float effectiveSize {
      font_size > 0.0 ? static_cast<float>(font_size) : dl->_Data->FontSize
    };
    ctx->noteDrawListText(dl, ImVec2(pos_x, pos_y), effectiveSize, text, vtxBefore, dl->VtxBuffer.Size);
  }
}

API_FUNC(0_10, void, DrawList_AddTextRotated, (DrawListProxy*,draw_list)
(double,x) (double,y) (int,col_rgba) (const char*,text) (double,angle),
R"(Draw text in the current font turned by angle radians around its top-left
corner at x, y. Positive angles turn clockwise on screen, as in
DrawList_PathArcTo: -pi/2 reads from bottom to top with the top of the line
facing left, and pi/2 reads from top to bottom. The current clip rectangle clips
the text where it lands once turned. Quarter turns from a whole-pixel x, y stay
on the pixel grid.)")
{
  col_rgba = Color::fromBigEndian(col_rgba);
  if(!(col_rgba & IM_COL32_A_MASK))
    return;

  ImDrawList *dl {draw_list->get()};
  const ImVec2 pivot(x, y);
  const int vtxBegin {dl->VtxBuffer.Size};
  // The glyphs are laid out unturned and reach their place only once rotated,
  // so culling them here against the clip rectangle would drop the wrong ones.
  // The draw command keeps that rectangle, which clips the turned text.
  dl->_Data->Font->RenderText(dl, dl->_Data->FontSize, pivot, col_rgba,
    ImVec4(-FLT_MAX, -FLT_MAX, FLT_MAX, FLT_MAX), text, nullptr);

  // Exact quarter turns keep every glyph quad axis-aligned.
  const auto snap {[](const double v) {
    if(std::abs(v) < 1e-6)
      return 0.f;
    if(std::abs(std::abs(v) - 1.0) < 1e-6)
      return v < 0 ? -1.f : 1.f;
    return static_cast<float>(v);
  }};
  ImGui::ShadeVertsTransformPos(dl, vtxBegin, dl->VtxBuffer.Size, pivot,
    snap(std::cos(angle)), snap(std::sin(angle)), pivot);
}

API_FUNC(0_10, void, DrawList_SetTextPixelSnap, (DrawListProxy*,draw_list)
(bool,enabled),
R"(Toggle whole-pixel snapping of text positions for subsequent AddText/AddTextEx
calls on this draw list. Snapping is enabled by default; disabling it renders
glyphs at fractional positions (smooth sub-pixel motion for scrolling text, at
the cost of slightly softer edges). The setting resets to enabled at the start
of every frame.)")
{
  ImDrawList *dl {draw_list->get()};
  if(enabled)
    dl->Flags &= ~ImDrawFlags_TextNoPixelSnap;
  else
    dl->Flags |= ImDrawFlags_TextNoPixelSnap;
}

static const std::vector<ImVec2> &makePointsArray(Context *ctx, const reaper_array *points)
{
  assertValid(points);

  if(points->size % 2) {
    throw reascript_error
      {"an odd amount of points was provided (expected x,y pairs)"};
  }

  auto &out {ctx->drawPoints()};
  out.clear();
  out.reserve(points->size / 2);
  for(unsigned int i {}; i < points->size; i += 2)
    out.push_back(ImVec2(points->data[i], points->data[i+1]));
  return out;
}

API_FUNC(0_1, void, DrawList_AddBezierCubic, (DrawListProxy*,draw_list)
(double,p1_x) (double,p1_y) (double,p2_x) (double,p2_y)
(double,p3_x) (double,p3_y) (double,p4_x) (double,p4_y)
(int,col_rgba) (double,thickness) (RO<int*>,num_segments,0),
"Cubic Bezier (4 control points)")
{
  draw_list->get()->AddBezierCubic(
    ImVec2(p1_x, p1_y), ImVec2(p2_x, p2_y),
    ImVec2(p3_x, p3_y), ImVec2(p4_x, p4_y),
    Color::fromBigEndian(col_rgba), thickness, API_GET(num_segments));
}

API_FUNC(0_1, void, DrawList_AddBezierQuadratic, (DrawListProxy*,draw_list)
(double,p1_x) (double,p1_y) (double,p2_x) (double,p2_y) (double,p3_x) (double,p3_y)
(int,col_rgba) (double,thickness) (RO<int*>,num_segments,0),
"Quadratic Bezier (3 control points)")
{
  draw_list->get()->AddBezierQuadratic(
    ImVec2(p1_x, p1_y), ImVec2(p2_x, p2_y), ImVec2(p3_x, p3_y),
    Color::fromBigEndian(col_rgba), thickness, API_GET(num_segments));
}

API_FUNC(0_2, void, DrawList_AddPolyline, (DrawListProxy*,draw_list)
(reaper_array*,points) (int,col_rgba) (int,flags) (double,thickness),
"Points is a list of x,y coordinates.")
{
  Context *ctx {};
  ImDrawList *dl {draw_list->get(&ctx)};
  const auto &vec2points {makePointsArray(ctx, points)};
  dl->AddPolyline(
    vec2points.data(), vec2points.size(), Color::fromBigEndian(col_rgba),
    thickness, drawFlags(flags));
}

API_FUNC(0_10, void, DrawList_AddPolylineHorizontalGradient,
(DrawListProxy*,draw_list)
(reaper_array*,points) (reaper_array*,stops) (int,flags) (double,thickness),
R"(Strokes the polyline through points (x,y pairs) once, as DrawList_AddPolyline
does, colored by a horizontal gradient: stops holds x,col_rgba pairs in
ascending x, and each part of the stroke takes the color its x falls at,
blended linearly between stops and held past either end. One stroke has exact
joins and no overlaps, so a gradient outline stays even where its segments
meet. nvk_GUI only.)")
{
  Context *ctx {};
  ImDrawList *dl {draw_list->get(&ctx)};
  const auto &vec2points {makePointsArray(ctx, points)};
  assertValid(stops);
  if(stops->size % 2) {
    throw reascript_error
      {"expected two values for each stop (x,col_rgba)"};
  }
  DrawBatch::addPolylineHorizontalGradient(dl, vec2points.data(),
    static_cast<int>(vec2points.size()), stops->data, stops->size,
    thickness, drawFlags(flags));
}

API_FUNC(0_6, void, DrawList_AddConvexPolyFilled, (DrawListProxy*,draw_list)
(reaper_array*,points) (int,col_rgba),
"Note: Anti-aliased filling requires points to be in clockwise order.")
{
  Context *ctx {};
  ImDrawList *dl {draw_list->get(&ctx)};
  const auto &vec2points {makePointsArray(ctx, points)};
  dl->AddConvexPolyFilled(
    vec2points.data(), vec2points.size(), Color::fromBigEndian(col_rgba));
}

API_FUNC(0_9, void, DrawList_AddConcavePolyFilled, (DrawListProxy*,draw_list)
(reaper_array*,points) (int,col_rgba),
"Concave polygon fill is more expensive than convex one: it has O(N^2) complexity.")
{
  Context *ctx {};
  ImDrawList *dl {draw_list->get(&ctx)};
  const auto &vec2points {makePointsArray(ctx, points)};
  dl->AddConcavePolyFilled(
    vec2points.data(), vec2points.size(), Color::fromBigEndian(col_rgba));
}

static void assertGroupsOfFour(const reaper_array *coords, const char *what)
{
  assertValid(coords);

  if(coords->size % 4)
    throw reascript_error {"expected four values for each {}", what};
}

API_FUNC(0_10, void, DrawList_AddLines, (DrawListProxy*,draw_list)
(reaper_array*,lines) (int,col_rgba) (RO<double*>,thickness,1.0),
R"(Draws one straight line for each x1,y1,x2,y2 in lines: the same lines, in the
same order, as calling DrawList_AddLine for each, in a single call. For views
drawing hundreds of separate segments a frame. nvk_GUI only.)")
{
  assertGroupsOfFour(lines, "line (x1,y1,x2,y2)");
  DrawBatch::addLines(draw_list->get(), lines->data, lines->size,
    Color::fromBigEndian(col_rgba), API_GET(thickness));
}

API_FUNC(0_10, void, DrawList_AddRectsFilled, (DrawListProxy*,draw_list)
(reaper_array*,rects) (int,col_rgba),
R"(Fills one rectangle for each min_x,min_y,max_x,max_y in rects: the same
rectangles, in the same order, as calling DrawList_AddRectFilled without
rounding for each, in a single call. nvk_GUI only.)")
{
  assertGroupsOfFour(rects, "rectangle (min_x,min_y,max_x,max_y)");
  DrawBatch::addRectsFilled(draw_list->get(), rects->data, rects->size,
    Color::fromBigEndian(col_rgba));
}

API_FUNC(0_10, void, DrawList_AddRectsFilledMultiColor, (DrawListProxy*,draw_list)
(reaper_array*,rects)
(int,col_upr_left) (int,col_upr_right) (int,col_bot_right) (int,col_bot_left),
R"(Fills one rectangle for each min_x,min_y,max_x,max_y in rects with the same
four corner colors: the same rectangles, in the same order, as calling
DrawList_AddRectFilledMultiColor for each, in a single call. For views drawing
a gradient column per pixel. nvk_GUI only.)")
{
  assertGroupsOfFour(rects, "rectangle (min_x,min_y,max_x,max_y)");
  DrawBatch::addRectsFilledMultiColor(draw_list->get(), rects->data, rects->size,
    Color::fromBigEndian(col_upr_left),  Color::fromBigEndian(col_upr_right),
    Color::fromBigEndian(col_bot_right), Color::fromBigEndian(col_bot_left));
}

API_FUNC(0_10, void, DrawList_AddRectsFilledVerticalGradient, (DrawListProxy*,draw_list)
(reaper_array*,rects),
R"(Fills one vertical-gradient rectangle for each
min_x,min_y,max_x,max_y,col_top_rgba,col_bot_rgba in rects: the same
rectangles, in the same order, as calling DrawList_AddRectFilledMultiColor
with per-rectangle top and bottom colors for each, in a single call.
nvk_GUI only.)")
{
  assertValid(rects);
  if(rects->size % 6) {
    throw reascript_error {
      "expected six values for each rectangle "
      "(min_x,min_y,max_x,max_y,col_top_rgba,col_bot_rgba)"
    };
  }
  DrawBatch::addRectsFilledVerticalGradient(
    draw_list->get(), rects->data, rects->size);
}

API_FUNC(0_8, void, DrawList_AddImage, (DrawListProxy*,draw_list)
(Image*,image)
(double,p_min_x) (double,p_min_y) (double,p_max_x) (double,p_max_y)
(RO<double*>,uv_min_x,0.0) (RO<double*>,uv_min_y,0.0)
(RO<double*>,uv_max_x,1.0) (RO<double*>,uv_max_y,1.0)
(RO<int*>,col_rgba,0xFFFFFFFF),
"")
{
  Context *ctx;
  ImDrawList *dl {draw_list->get(&ctx)};
  assertValid(image);
  if(!image->ready())
    return; // still decoding or failed (see ImageFlags_Async)
  const ImTextureRef tex {image->texture(ctx)};
  ctx->noteDrawListImage(dl, image, image->uniqId(), tex);
  dl->AddImage(tex,
    ImVec2(p_min_x, p_min_y), ImVec2(p_max_x, p_max_y),
    ImVec2(API_GET(uv_min_x), API_GET(uv_min_y)),
    ImVec2(API_GET(uv_max_x), API_GET(uv_max_y)),
    Color::fromBigEndian(API_GET(col_rgba)));
}

API_FUNC(0_10, void, DrawList_AddImage9Slice, (DrawListProxy*,draw_list)
(Image*,image)
(double,p_min_x) (double,p_min_y) (double,p_max_x) (double,p_max_y)
(double,margin) (double,cap_l) (double,cap_t) (double,cap_r) (double,cap_b)
(double,u1) (double,v1) (double,u2) (double,v2)
(RO<int*>,col_rgba,0xFFFFFFFF),
R"(Draws up to 9 slices of an image in a single call. Negative cap skips that
edge slice and its outer margin. When opposite caps together exceed the
rectangle they shrink proportionally to meet and the middle slice is dropped.
nvk_GUI only.)")
{
  Context *ctx;
  ImDrawList *dl {draw_list->get(&ctx)};
  assertValid(image);
  if(!image->ready())
    return;
  const ImTextureRef tex {image->texture(ctx)};
  ctx->noteDrawListImage(dl, image, image->uniqId(), tex);
  const ImU32 tint {Color::fromBigEndian(API_GET(col_rgba))};

  NineSlice::Span xs[3], ys[3];
  const int nx {NineSlice::spans(p_min_x, p_max_x, margin, cap_l, cap_r, u1, u2, xs)};
  const int ny {NineSlice::spans(p_min_y, p_max_y, margin, cap_t, cap_b, v1, v2, ys)};

  for(int iy {}; iy < ny; ++iy) {
    const NineSlice::Span &sy {ys[iy]};
    for(int ix {}; ix < nx; ++ix) {
      const NineSlice::Span &sx {xs[ix]};
      dl->AddImage(tex, ImVec2(sx.a, sy.a), ImVec2(sx.b, sy.b),
        ImVec2(sx.ua, sy.ua), ImVec2(sx.ub, sy.ub), tint);
    }
  }
}

API_FUNC(0_8, void, DrawList_AddImageQuad, (DrawListProxy*,draw_list)
(Image*,image) (double,p1_x) (double,p1_y) (double,p2_x) (double,p2_y)
(double,p3_x) (double,p3_y) (double,p4_x) (double,p4_y)
(RO<double*>,uv1_x,0.0) (RO<double*>,uv1_y,0.0)
(RO<double*>,uv2_x,1.0) (RO<double*>,uv2_y,0.0)
(RO<double*>,uv3_x,1.0) (RO<double*>,uv3_y,1.0)
(RO<double*>,uv4_x,0.0) (RO<double*>,uv4_y,1.0)
(RO<int*>,col_rgba,0xFFFFFFFF),
"")
{
  Context *ctx;
  ImDrawList *dl {draw_list->get(&ctx)};
  assertValid(image);
  if(!image->ready())
    return;
  const ImTextureRef tex {image->texture(ctx)};
  ctx->noteDrawListImage(dl, image, image->uniqId(), tex);
  dl->AddImageQuad(tex,
    ImVec2(p1_x, p1_y), ImVec2(p2_x, p2_y),
    ImVec2(p3_x, p3_y), ImVec2(p4_x, p4_y),
    ImVec2(API_GET(uv1_x), API_GET(uv1_y)),
    ImVec2(API_GET(uv2_x), API_GET(uv2_y)),
    ImVec2(API_GET(uv3_x), API_GET(uv3_y)),
    ImVec2(API_GET(uv4_x), API_GET(uv4_y)),
    Color::fromBigEndian(API_GET(col_rgba)));
}

API_FUNC(0_8, void, DrawList_AddImageRounded, (DrawListProxy*,draw_list)
(Image*,image)
(double,p_min_x) (double,p_min_y) (double,p_max_x) (double,p_max_y)
(double,uv_min_x) (double,uv_min_y) (double,uv_max_x) (double,uv_max_y)
(int,col_rgba) (double,rounding) (RO<int*>,flags,ImDrawFlags_None),
"")
{
  Context *ctx;
  ImDrawList *dl {draw_list->get(&ctx)};
  assertValid(image);
  if(!image->ready())
    return;
  const ImTextureRef tex {image->texture(ctx)};
  ctx->noteDrawListImage(dl, image, image->uniqId(), tex);
  dl->AddImageRounded(tex,
    ImVec2(p_min_x, p_min_y), ImVec2(p_max_x, p_max_y),
    ImVec2(uv_min_x, uv_min_y), ImVec2(uv_max_x, uv_max_y),
    Color::fromBigEndian(col_rgba), rounding, API_GET(flags));
}

API_SUBSECTION("Stateful Path",
"Stateful path API, add points then finish with PathFillConvex() or PathStroke().");

API_FUNC(0_1, void, DrawList_PathClear, (DrawListProxy*,draw_list),
"")
{
  draw_list->get()->PathClear();
}

API_FUNC(0_1, void, DrawList_PathLineTo, (DrawListProxy*,draw_list)
(double,pos_x) (double,pos_y),
"")
{
  draw_list->get()->PathLineToMergeDuplicate(ImVec2(pos_x, pos_y));
}

API_FUNC(0_5_1, void, DrawList_PathFillConvex, (DrawListProxy*,draw_list)
(int,col_rgba),
"")
{
  draw_list->get()->PathFillConvex(Color::fromBigEndian(col_rgba));
}

API_FUNC(0_9, void, DrawList_PathFillConcave, (DrawListProxy*,draw_list)
(int,col_rgba),
"")
{
  draw_list->get()->PathFillConcave(Color::fromBigEndian(col_rgba));
}

API_FUNC(0_2, void, DrawList_PathStroke, (DrawListProxy*,draw_list)
(int,col_rgba) (RO<int*>,flags,ImDrawFlags_None) (RO<double*>,thickness,1.0),
"")
{
  draw_list->get()->PathStroke(
    Color::fromBigEndian(col_rgba), API_GET(thickness), drawFlags(API_GET(flags)));
}

API_FUNC(0_1, void, DrawList_PathArcTo, (DrawListProxy*,draw_list)
(double,center_x) (double,center_y) (double,radius) (double,a_min) (double,a_max)
(RO<int*>,num_segments,0),
"")
{
  draw_list->get()->PathArcTo(ImVec2(center_x, center_y),
    radius, a_min, a_max, API_GET(num_segments));
}

API_FUNC(0_1, void, DrawList_PathArcToFast, (DrawListProxy*,draw_list)
(double,center_x) (double,center_y) (double,radius)
(int,a_min_of_12) (int,a_max_of_12),
"Use precomputed angles for a 12 steps circle.")
{
  draw_list->get()->PathArcToFast(
    ImVec2(center_x, center_y), radius, a_min_of_12, a_max_of_12);
}

API_FUNC(0_9, void, DrawList_PathEllipticalArcTo, (DrawListProxy*,draw_list)
(double,center_x) (double,center_y) (double,radius_x) (double,radius_y)
(double,rot) (double,a_min) (double,a_max) (RO<int*>,num_segments,0),
"Ellipse")
{
  draw_list->get()->PathEllipticalArcTo(
    ImVec2(center_x, center_y), ImVec2(radius_x, radius_y),
    rot, a_min, a_max, API_GET(num_segments));
}

API_FUNC(0_1, void, DrawList_PathBezierCubicCurveTo, (DrawListProxy*,draw_list)
(double,p2_x) (double,p2_y) (double,p3_x) (double,p3_y) (double,p4_x) (double,p4_y)
(RO<int*>,num_segments,0),
"Cubic Bezier (4 control points)")
{
  draw_list->get()->PathBezierCubicCurveTo(
    ImVec2(p2_x, p2_y), ImVec2(p3_x, p3_y), ImVec2(p4_x, p4_y),
    API_GET(num_segments));
}

API_FUNC(0_1, void, DrawList_PathBezierQuadraticCurveTo, (DrawListProxy*,draw_list)
(double,p2_x) (double,p2_y) (double,p3_x) (double,p3_y) (RO<int*>,num_segments,0),
"Quadratic Bezier (3 control points)")
{
  draw_list->get()->PathBezierQuadraticCurveTo(
    ImVec2(p2_x, p2_y), ImVec2(p3_x, p3_y), API_GET(num_segments));
}

API_FUNC(0_1, void, DrawList_PathRect, (DrawListProxy*,draw_list)
(double,rect_min_x) (double,rect_min_y) (double,rect_max_x) (double,rect_max_y)
(RO<double*>,rounding,0.0) (RO<int*>,flags,ImDrawFlags_None),
"")
{
  draw_list->get()->PathRect(ImVec2(rect_min_x, rect_min_y),
    ImVec2(rect_max_x, rect_max_y), API_GET(rounding), API_GET(flags));
}

DrawListSplitter::DrawListSplitter(DrawListProxy *draw_list)
  : m_drawlist {draw_list}, m_lastList {draw_list->get(&m_ctx)}
{
}

DrawListSplitter::~DrawListSplitter()
{
  if(Context *ctx {context()})
    ctx->setDrawListSplitterActive(m_lastList, this, false);
}

bool DrawListSplitter::isValid() const
{
  return !!DrawListProxy::isValid(m_drawlist);
}

Context *DrawListSplitter::context() const
{
  return m_ctx && Resource::isValid(m_ctx) ? m_ctx : nullptr;
}

ImDrawListSplitter *DrawListSplitter::operator->()
{
  assertValid(this);
  return &m_splitter;
}

ImDrawList *DrawListSplitter::drawList(Context **ctxOut) const
{
  // Prevent crashes when calling Merge on a different window and its drawlist
  // (eg. Foreground) is still unused and blank.
  //
  // Merge only copies indices and commands, NOT vertices.
  Context *ctx {};
  if(m_drawlist->get(&ctx) == m_lastList) {
    if(ctxOut)
      *ctxOut = ctx;
    return m_lastList;
  }
  else
    throw reascript_error
      {"cannot use DrawListSplitter over multiple windows"};
}

API_SUBSECTION("Splitter",
R"(Split/Merge functions are used to split the draw list into different layers
which can be drawn into out of order (e.g. submit FG primitives before BG primitives).

Use to minimize draw calls (e.g. if going back-and-forth between multiple
clipping rectangles, prefer to append into separate channels then merge at the end).

Usage:

    if not ImGui.ValidatePtr(splitter, 'ImGui_DrawListSplitter*') then
      splitter = ImGui.CreateDrawListSplitter(draw_list)
    end
    ImGui.DrawListSplitter_Split(splitter, 2)
    ImGui.DrawListSplitter_SetCurrentChannel(splitter, 0)
    ImGui.DrawList_AddRectFilled(draw_list, ...) -- background
    ImGui.DrawListSplitter_SetCurrentChannel(splitter, 1)
    ImGui.DrawList_AddRectFilled(draw_list, ...) -- foreground
    ImGui.DrawListSplitter_SetCurrentChannel(splitter, 0)
    ImGui.DrawList_AddRectFilled(draw_list, ...) -- background
    ImGui.DrawListSplitter_Merge(splitter))");

API_FUNC(0_9, DrawListSplitter*, CreateDrawListSplitter,
(DrawListProxy*,draw_list),
"")
{
  return new DrawListSplitter {draw_list};
}

API_FUNC(0_7_1, void, DrawListSplitter_Clear, (DrawListSplitter*,splitter),
"")
{
  (*splitter)->Clear();
  if(Context *ctx {splitter->context()}) {
    ctx->setDrawListSplitterActive(splitter->lastList(), splitter, false);
    ctx->noteDrawListSplitter(splitter->lastList());
  }
}

API_FUNC(0_7_1, void, DrawListSplitter_Split, (DrawListSplitter*,splitter)
(int,count),
"")
{
  assertValid(splitter);
  Context *ctx {};
  ImDrawList *dl {splitter->drawList(&ctx)};
  (*splitter)->Split(dl, count);
  const bool active {(*splitter)->_Count > 1};
  ctx->setDrawListSplitterActive(dl, splitter, active);
  if(active || count > 1)
    ctx->noteDrawListSplitter(dl);
}

API_FUNC(0_7_1, void, DrawListSplitter_Merge, (DrawListSplitter*,splitter),
"")
{
  assertValid(splitter);
  Context *ctx {};
  ImDrawList *dl {splitter->drawList(&ctx)};
  (*splitter)->Merge(dl);
  ctx->setDrawListSplitterActive(dl, splitter, false);
  ctx->noteDrawListSplitter(dl);
}

API_FUNC(0_7_1, void, DrawListSplitter_SetCurrentChannel,
(DrawListSplitter*,splitter) (int,channel_idx),
"")
{
  assertValid(splitter);
  Context *ctx {};
  ImDrawList *dl {splitter->drawList(&ctx)};
  (*splitter)->SetCurrentChannel(dl, channel_idx);
  ctx->noteDrawListSplitter(dl);
}

DrawStamp::~DrawStamp()
{
  detachRecordingContext();
}

void DrawStamp::detachRecordingContext()
{
  if(m_recordingCtx) {
    if(Resource::isValid(m_recordingCtx))
      m_recordingCtx->endDrawStamp(&m_data);
    m_recordingCtx = nullptr;
  }
}

void DrawStamp::beginRecording(Context *ctx, ImDrawList *dl, const ImVec2 origin)
{
  detachRecordingContext();
  m_data.begin(dl, ctx->IO().Fonts, origin);
  if(m_data.recording()) {
    if(ctx->hasActiveDrawListSplitter(dl))
      m_data.noteSplitterUsed();
    m_recordingCtx = ctx;
    ctx->beginDrawStamp(&m_data);
  }
}

bool DrawStamp::endRecording(Context *ctx, ImDrawList *dl)
{
  detachRecordingContext();
  return m_data.end(dl, ctx->IO().Fonts);
}

void DrawStamp::clearRecording()
{
  detachRecordingContext();
  m_data.clear();
}

API_SUBSECTION("Retained Draw Stamp",
R"(Records a contiguous slice of draw-list primitives relative to an origin and
replays the pre-tessellated vertices and indices in one call on later frames.
nvk_GUI only.)");

API_FUNC(0_10, DrawStamp*, CreateDrawStamp, API_NO_ARGS,
R"(Creates a reusable draw-list stamp. Keep it alive across frames by attaching
it to a context or using it every frame. nvk_GUI only.)")
{
  return new DrawStamp;
}

API_FUNC(0_10, void, DrawStamp_Clear, (DrawStamp*,stamp),
R"(Discards any recorded geometry held by the stamp. nvk_GUI only.)")
{
  assertValid(stamp);
  stamp->clearRecording();
}

API_FUNC(0_10, void, DrawList_BeginStamp,
(DrawListProxy*,draw_list) (DrawStamp*,stamp)
(double,origin_x) (double,origin_y),
R"(Starts recording draw commands appended to draw_list relative to
(origin_x, origin_y). Finish with DrawList_EndStamp on the same draw list.
nvk_GUI only.)")
{
  Context *ctx {};
  ImDrawList *dl {draw_list->get(&ctx)};
  assertValid(stamp);
  stamp->beginRecording(ctx, dl, ImVec2(origin_x, origin_y));
}

API_FUNC(0_10, bool, DrawList_EndStamp,
(DrawListProxy*,draw_list) (DrawStamp*,stamp),
R"(Finishes recording into stamp. Returns true when the recorded geometry can
be replayed with DrawList_ReplayStamp, or false when the slice used unsupported
commands (callbacks, non-atlas textures, split channels or mid-stamp atlas
changes). nvk_GUI only.)")
{
  Context *ctx {};
  ImDrawList *dl {draw_list->get(&ctx)};
  assertValid(stamp);
  return stamp->endRecording(ctx, dl);
}

static bool resolveStampImage(void *userData, void *handle,
  const unsigned int uniqId, ImTextureRef *outTex)
{
  Context *ctx {static_cast<Context *>(userData)};
  Image *img {Image::forReplay(handle, uniqId)};
  if(!img)
    return false;
  *outTex = img->texture(ctx);
  return true;
}

API_FUNC(0_10, bool, DrawList_ReplayStamp,
(DrawListProxy*,draw_list) (DrawStamp*,stamp)
(double,origin_x) (double,origin_y),
R"(Appends the geometry recorded in stamp to draw_list translated to
(origin_x, origin_y). Returns true if replayed, or false if the stamp is empty,
invalidated (atlas repacked, pixel density or draw flags changed, referenced
image destroyed, subpixel shift) and must be re-recorded. A successful replay
counts as using the images the stamp draws, keeping them alive like
DrawList_AddImage would. nvk_GUI only.)")
{
  Context *ctx {};
  ImDrawList *dl {draw_list->get(&ctx)};
  assertValid(stamp);
  if(ctx->hasActiveDrawListSplitter(dl))
    return false;
  const ImVec2 origin(origin_x, origin_y);
  if(!stamp->data().replay(dl, ctx->IO().Fonts, origin, &resolveStampImage, ctx))
    return false;
  std::vector<ImTextureRef> resolved;
  if(stamp->data().resolveImages(&resolveStampImage, ctx, resolved))
    ctx->noteDrawListStampReplay(dl, stamp->data(), origin, &resolved);
  else
    ctx->noteDrawListStampReplay(dl, stamp->data(), origin);
  return true;
}
