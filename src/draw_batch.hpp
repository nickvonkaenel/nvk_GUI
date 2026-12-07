/* nvk_GUI (ReaImGui fork)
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

#ifndef REAIMGUI_DRAW_BATCH_HPP
#define REAIMGUI_DRAW_BATCH_HPP

#include <cstddef>
#include <cstdint>
#include <imgui/imgui.h>

// Many plain primitives in one call, for draw-heavy views that would otherwise
// pay the script bridge once per primitive. Each one goes through the same
// ImDrawList call, with the same arguments, that DrawList_AddLine,
// DrawList_AddRectFilled or DrawList_AddRectFilledMultiColor would make for it,
// in the order given.
namespace DrawBatch {
  // `coords` holds x1,y1,x2,y2 for each line. A trailing partial group is ignored.
  inline void addLines(ImDrawList *drawList, const double *coords,
    const size_t count, const ImU32 col, const float thickness)
  {
    for(size_t i {}; i + 3 < count; i += 4) {
      drawList->AddLine(ImVec2(coords[i], coords[i + 1]),
        ImVec2(coords[i + 2], coords[i + 3]), col, thickness);
    }
  }

  // `coords` holds min_x,min_y,max_x,max_y for each rectangle, filled without
  // rounding. A trailing partial group is ignored.
  inline void addRectsFilled(ImDrawList *drawList, const double *coords,
    const size_t count, const ImU32 col)
  {
    for(size_t i {}; i + 3 < count; i += 4) {
      drawList->AddRectFilled(ImVec2(coords[i], coords[i + 1]),
        ImVec2(coords[i + 2], coords[i + 3]), col);
    }
  }

  // `coords` holds min_x,min_y,max_x,max_y for each rectangle, every one
  // filled with the same four corner colors. A trailing partial group is ignored.
  inline void addRectsFilledMultiColor(ImDrawList *drawList,
    const double *coords, const size_t count, const ImU32 colUprLeft,
    const ImU32 colUprRight, const ImU32 colBotRight, const ImU32 colBotLeft)
  {
    for(size_t i {}; i + 3 < count; i += 4) {
      drawList->AddRectFilledMultiColor(ImVec2(coords[i], coords[i + 1]),
        ImVec2(coords[i + 2], coords[i + 3]),
        colUprLeft, colUprRight, colBotRight, colBotLeft);
    }
  }

  // `rects` holds min_x,min_y,max_x,max_y,col_top_rgba,col_bot_rgba for each
  // rectangle, with colors packed as big-endian 0xRRGGBBAA. A trailing partial
  // group is ignored.
  inline void addRectsFilledVerticalGradient(ImDrawList *drawList,
    const double *rects, const size_t count)
  {
    for(size_t i {}; i + 5 < count; i += 6) {
      const uint32_t topRgba {static_cast<uint32_t>(rects[i + 4])};
      const uint32_t botRgba {static_cast<uint32_t>(rects[i + 5])};
      if(((topRgba | botRgba) & 0xFFu) == 0u)
        continue;
      const ImU32 topCol {IM_COL32((topRgba >> 24) & 0xFFu,
        (topRgba >> 16) & 0xFFu, (topRgba >> 8) & 0xFFu, topRgba & 0xFFu)};
      const ImU32 botCol {IM_COL32((botRgba >> 24) & 0xFFu,
        (botRgba >> 16) & 0xFFu, (botRgba >> 8) & 0xFFu, botRgba & 0xFFu)};
      drawList->AddRectFilledMultiColor(ImVec2(rects[i], rects[i + 1]),
        ImVec2(rects[i + 2], rects[i + 3]), topCol, topCol, botCol, botCol);
    }
  }

  // The color at `x` of a horizontal gradient whose `stops` hold `pairCount`
  // x,col_rgba pairs in ascending x, colors packed as big-endian 0xRRGGBBAA.
  // Channels run linearly between stops, as a multi-color rectangle's do
  // between its corners, and hold the end colors past either end.
  inline ImU32 horizontalGradientColorAt(const double *stops,
    const size_t pairCount, const float x)
  {
    const auto unpack = [](const double packed, float out[4]) {
      const uint32_t rgba {static_cast<uint32_t>(packed)};
      out[0] = static_cast<float>((rgba >> 24) & 0xFFu);
      out[1] = static_cast<float>((rgba >> 16) & 0xFFu);
      out[2] = static_cast<float>((rgba >> 8) & 0xFFu);
      out[3] = static_cast<float>(rgba & 0xFFu);
    };
    size_t upper {};
    while(upper < pairCount && stops[upper * 2] < x)
      ++upper;
    float a[4], b[4];
    if(upper == 0 || upper == pairCount) {
      unpack(stops[(upper == 0 ? 0 : pairCount - 1) * 2 + 1], a);
      return IM_COL32(a[0], a[1], a[2], a[3]);
    }
    const double x0 {stops[(upper - 1) * 2]}, x1 {stops[upper * 2]};
    unpack(stops[(upper - 1) * 2 + 1], a);
    unpack(stops[upper * 2 + 1], b);
    const float t {x1 > x0 ? static_cast<float>((x - x0) / (x1 - x0)) : 1.f};
    float c[4];
    for(int i {}; i < 4; ++i)
      c[i] = a[i] + (b[i] - a[i]) * t + 0.5f;
    return IM_COL32(c[0], c[1], c[2], c[3]);
  }

  // Strokes the polyline through `points` once, exactly as
  // DrawList_AddPolyline does, then colors each vertex by its x on the
  // horizontal gradient `stops` (see horizontalGradientColorAt), scaling its
  // alpha by the stroke's own coverage there. One stroke has exact joins and
  // no overlaps, so a gradient outline stays even where its segments meet,
  // translucent or not. A trailing partial stop is ignored.
  inline void addPolylineHorizontalGradient(ImDrawList *drawList,
    const ImVec2 *points, const int pointCount, const double *stops,
    const size_t stopCount, const float thickness, const ImDrawFlags flags)
  {
    const size_t pairCount {stopCount / 2};
    if(pointCount < 2 || pairCount == 0)
      return;
    // Count vertices by the buffer's size, not _VtxWritePtr: a list reset for a
    // new frame keeps its allocation but has a null write pointer until its
    // first PrimReserve, so the pointer difference would be garbage.
    const int first {drawList->VtxBuffer.Size};
    drawList->AddPolyline(points, pointCount, IM_COL32_WHITE, thickness, flags);
    const int last {drawList->VtxBuffer.Size};
    for(int i {first}; i < last; ++i) {
      ImDrawVert &vert {drawList->VtxBuffer.Data[i]};
      const ImU32 col {horizontalGradientColorAt(stops, pairCount, vert.pos.x)};
      const ImU32 coverage {(vert.col >> IM_COL32_A_SHIFT) & 0xFFu};
      const ImU32 alpha {(((col >> IM_COL32_A_SHIFT) & 0xFFu) * coverage + 127u) / 255u};
      vert.col = (col & ~IM_COL32_A_MASK) | (alpha << IM_COL32_A_SHIFT);
    }
  }
}

#endif
