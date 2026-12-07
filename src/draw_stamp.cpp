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

#include "draw_stamp.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <imgui/imgui_internal.h>

namespace {
constexpr uint8_t CLIP_EDGE_LEFT   = 1u << 0;
constexpr uint8_t CLIP_EDGE_TOP    = 1u << 1;
constexpr uint8_t CLIP_EDGE_RIGHT  = 1u << 2;
constexpr uint8_t CLIP_EDGE_BOTTOM = 1u << 3;
constexpr uint8_t CLIP_EDGE_ALL    = CLIP_EDGE_LEFT | CLIP_EDGE_TOP | CLIP_EDGE_RIGHT | CLIP_EDGE_BOTTOM;
constexpr float CLIP_TOUCH_EPS     = 1.f;

bool vec4Equal(const ImVec4 &a, const ImVec4 &b)
{
  return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w;
}

bool vec2Equal(const ImVec2 &a, const ImVec2 &b)
{
  return a.x == b.x && a.y == b.y;
}

ImVec4 intersectClip(const ImVec4 &a, const ImVec4 &b)
{
  const float x1 {std::max(a.x, b.x)};
  const float y1 {std::max(a.y, b.y)};
  const float x2 {std::max(x1, std::min(a.z, b.z))};
  const float y2 {std::max(y1, std::min(a.w, b.w))};
  return ImVec4(x1, y1, x2, y2);
}

ImVec4 offsetClip(const ImVec4 &r, const ImVec2 o)
{
  return ImVec4(r.x + o.x, r.y + o.y, r.z + o.x, r.w + o.y);
}
} // namespace

bool DrawStampData::AtlasSnapshot::operator==(const AtlasSnapshot &o) const
{
  return atlas == o.atlas &&
    texData == o.texData &&
    texId == o.texId &&
    texNextUniqueId == o.texNextUniqueId &&
    texWidth == o.texWidth &&
    texHeight == o.texHeight &&
    rectsDiscardedCount == o.rectsDiscardedCount &&
    vec2Equal(uvWhitePixel, o.uvWhitePixel) &&
    vec2Equal(uvScale, o.uvScale);
}

DrawStampData::AtlasSnapshot DrawStampData::snapshotAtlas(const ImFontAtlas *atlas)
{
  AtlasSnapshot s;
  s.atlas = atlas;
  if(!atlas)
    return s;

  s.texData = atlas->TexData;
  s.texId = atlas->TexRef.GetTexID();
  s.texNextUniqueId = atlas->TexNextUniqueID;
  if(atlas->TexData) {
    s.texWidth = atlas->TexData->Width;
    s.texHeight = atlas->TexData->Height;
  }
  if(atlas->Builder)
    s.rectsDiscardedCount = atlas->Builder->RectsDiscardedCount;
  s.uvWhitePixel = atlas->TexUvWhitePixel;
  s.uvScale = atlas->TexUvScale;
  return s;
}

void DrawStampData::clear()
{
  m_recording = false;
  m_recRejected = false;
  m_recNearClipMask = 0;
  m_valid = false;
  m_usesAtlasGlyphs = false;
  m_nearClipMask = 0;
  m_verts.clear();
  m_indices.clear();
  m_recImages.clear();
  m_images.clear();
  m_segments.clear();
}

void DrawStampData::cancelRecording()
{
  if(m_recording)
    clear();
}

void DrawStampData::noteClipPush(const ImVec2 clipMin, const ImVec2 clipMax,
  const bool intersectWithCurrent)
{
  if(!m_recording)
    return;

  // Replay always intersects recorded local clips with the live outer clip, so
  // non-intersecting pushes (including PushClipRectFullScreen) cannot replay.
  if(!intersectWithCurrent) {
    m_recRejected = true;
    return;
  }

  // Track any edge of the requested clip that touched or extended past the
  // outer clip at recording time, even when clamping collapses the resulting
  // command clip rect onto m_recOuterClip.
  if(clipMin.x <= m_recOuterClip.x)
    m_recNearClipMask |= CLIP_EDGE_LEFT;
  if(clipMin.y <= m_recOuterClip.y)
    m_recNearClipMask |= CLIP_EDGE_TOP;
  if(clipMax.x >= m_recOuterClip.z)
    m_recNearClipMask |= CLIP_EDGE_RIGHT;
  if(clipMax.y >= m_recOuterClip.w)
    m_recNearClipMask |= CLIP_EDGE_BOTTOM;
}

void DrawStampData::noteClipPop(const int clipStackSizeAfterPop)
{
  if(!m_recording)
    return;
  if(clipStackSizeAfterPop < m_recClipStackSize)
    m_recRejected = true;
}

void DrawStampData::noteText(const ImDrawList *dl, const ImVec2 pos,
  const float fontSize, const char *text, const int vtxBefore,
  const int vtxAfter)
{
  if(!m_recording || dl != m_recDl || !text || !text[0])
    return;

  int nonSpace {};
  for(const unsigned char *p {reinterpret_cast<const unsigned char *>(text)}; *p; ++p) {
    if((*p & 0xC0u) != 0x80u && *p > ' ')
      ++nonSpace;
  }
  if(nonSpace == 0)
    return;

  const int vtxAdded {vtxAfter - vtxBefore};
  if(vtxAdded <= 0) {
    // Non-whitespace text emitted zero vertices (CPU-culled against the clip
    // rect). Force a re-record whenever the outer clip widens on any edge.
    m_recNearClipMask |= CLIP_EDGE_ALL;
    return;
  }

  if(vtxAdded < nonSpace * 4) {
    float tMinX {FLT_MAX}, tMinY {FLT_MAX}, tMaxX {-FLT_MAX}, tMaxY {-FLT_MAX};
    const int start {std::max(0, vtxBefore)};
    const int stop {std::min(vtxAfter, dl->VtxBuffer.Size)};
    for(int i {start}; i < stop; ++i) {
      const ImVec2 p {dl->VtxBuffer[i].pos};
      if(p.x < tMinX) tMinX = p.x;
      if(p.y < tMinY) tMinY = p.y;
      if(p.x > tMaxX) tMaxX = p.x;
      if(p.y > tMaxY) tMaxY = p.y;
    }
    const float margin {std::max(fontSize * 2.f, 32.f)};
    if(pos.x <= m_recOuterClip.x + margin || tMinX <= m_recOuterClip.x + margin)
      m_recNearClipMask |= CLIP_EDGE_LEFT;
    if(pos.y <= m_recOuterClip.y + margin || tMinY <= m_recOuterClip.y + margin)
      m_recNearClipMask |= CLIP_EDGE_TOP;
    if(pos.x >= m_recOuterClip.z - margin || tMaxX >= m_recOuterClip.z - margin)
      m_recNearClipMask |= CLIP_EDGE_RIGHT;
    if(pos.y >= m_recOuterClip.w - margin || tMaxY >= m_recOuterClip.w - margin)
      m_recNearClipMask |= CLIP_EDGE_BOTTOM;
  }
}

void DrawStampData::noteImage(void *handle, const unsigned int uniqId,
  const ImTextureRef texRef)
{
  if(!m_recording || !handle)
    return;
  for(const RecordedImage &entry : m_recImages) {
    if(entry.texRef == texRef && entry.handle == handle && entry.uniqId == uniqId)
      return;
  }
  m_recImages.push_back({handle, uniqId, texRef});
}

void DrawStampData::noteSplitterUsed()
{
  if(m_recording)
    m_recRejected = true;
}

void DrawStampData::noteStampReplay(const DrawStampData &replayed,
  const ImVec2 origin, const std::vector<ImTextureRef> *resolvedImages)
{
  if(!m_recording)
    return;

  // Carry over any clip-widening sensitivity from the replayed stamp and check
  // each of its local clips against this recording's outer clip so clamping a
  // nested replay's clip onto m_recOuterClip still invalidates on clip widen.
  m_recNearClipMask |= replayed.m_nearClipMask;
  for(const Segment &seg : replayed.m_segments) {
    if(!seg.hasLocalClip)
      continue;
    const ImVec4 c {offsetClip(seg.relClip, origin)};
    noteClipPush(ImVec2(c.x, c.y), ImVec2(c.z, c.w), true);
  }
  if(resolvedImages && resolvedImages->size() == replayed.m_images.size()) {
    for(size_t i {}; i < replayed.m_images.size(); ++i)
      noteImage(replayed.m_images[i].handle, replayed.m_images[i].uniqId, (*resolvedImages)[i]);
  }
}

void DrawStampData::begin(const ImDrawList *dl, const ImFontAtlas *atlas,
  const ImVec2 origin)
{
  clear();
  if(!dl || !atlas || dl->_ClipRectStack.Size == 0 || dl->_TextureStack.Size == 0)
    return;

  m_recording = true;
  m_recDl = dl;
  m_recAtlas = atlas;
  m_origin = origin;
  m_recVtxStart = dl->VtxBuffer.Size;
  m_recIdxStart = dl->IdxBuffer.Size;
  m_recCmdStart = dl->CmdBuffer.Size;
  m_recLastCmdElemStart = dl->CmdBuffer.Size > 0 ? dl->CmdBuffer.back().ElemCount : 0u;
  m_recClipStackSize = dl->_ClipRectStack.Size;
  m_recTexStackSize = dl->_TextureStack.Size;
  m_recOuterClip = dl->_ClipRectStack.back();
  m_recOuterTex = dl->_TextureStack.back();
  m_recSplitterActive = dl->_Splitter._Count > 1;
  m_recDensity = dl->_InvFringeScale;
  m_recFlags = dl->Flags;
  m_recAtlasSnap = snapshotAtlas(atlas);
}

bool DrawStampData::end(const ImDrawList *dl, const ImFontAtlas *atlas)
{
  if(!m_recording)
    return false;
  m_recording = false;

  if(!dl || !atlas || dl != m_recDl || atlas != m_recAtlas ||
      m_recRejected || m_recSplitterActive || dl->_Splitter._Count > 1 ||
      dl->_ClipRectStack.Size != m_recClipStackSize ||
      dl->_TextureStack.Size != m_recTexStackSize ||
      dl->VtxBuffer.Size < m_recVtxStart ||
      dl->IdxBuffer.Size < m_recIdxStart ||
      dl->CmdBuffer.Size < m_recCmdStart ||
      dl->_InvFringeScale != m_recDensity ||
      dl->Flags != m_recFlags) {
    clear();
    return false;
  }

  const AtlasSnapshot nowAtlas {snapshotAtlas(atlas)};
  if(nowAtlas != m_recAtlasSnap) {
    clear();
    return false;
  }

  const int vtxCount {dl->VtxBuffer.Size - m_recVtxStart};
  const int idxCount {dl->IdxBuffer.Size - m_recIdxStart};
  if(vtxCount == 0 && idxCount == 0) {
    m_recImages.clear();
  m_valid = true;
    m_nearClipMask = m_recNearClipMask;
    m_density = m_recDensity;
    m_flags = m_recFlags;
    m_atlasSnap = nowAtlas;
    m_relOuterClip = ImVec4(
      m_recOuterClip.x - m_origin.x, m_recOuterClip.y - m_origin.y,
      m_recOuterClip.z - m_origin.x, m_recOuterClip.w - m_origin.y);
    return true;
  }

  if(vtxCount <= 0 || idxCount <= 0) {
    clear();
    return false;
  }
  if(sizeof(ImDrawIdx) == 2 && !(dl->Flags & ImDrawFlags_UseVtxOffset) &&
      static_cast<unsigned int>(vtxCount) >= (1u << 16)) {
    clear();
    return false;
  }

  // Copy vertices relative to origin and inspect UV usage and bounds.
  m_verts.resize(static_cast<size_t>(vtxCount));
  const ImDrawVert *srcV {dl->VtxBuffer.Data + m_recVtxStart};
  const ImVec2 whiteUv {atlas->TexUvWhitePixel};
  bool usesGlyphs {};
  float minX {FLT_MAX}, minY {FLT_MAX}, maxX {-FLT_MAX}, maxY {-FLT_MAX};
  for(int i {}; i < vtxCount; ++i) {
    ImDrawVert v {srcV[i]};
    if(v.pos.x < minX) minX = v.pos.x;
    if(v.pos.y < minY) minY = v.pos.y;
    if(v.pos.x > maxX) maxX = v.pos.x;
    if(v.pos.y > maxY) maxY = v.pos.y;
    if(!vec2Equal(v.uv, whiteUv))
      usesGlyphs = true;
    v.pos.x -= m_origin.x;
    v.pos.y -= m_origin.y;
    m_verts[static_cast<size_t>(i)] = v;
  }

  m_indices.clear();
  m_indices.reserve(static_cast<size_t>(idxCount));
  m_images.clear();
  m_segments.clear();
  uint8_t cmdNearClipMask {};

  const auto findOrAddImage = [&](const ImTextureRef texRef) -> int {
    for(size_t i {}; i < m_recImages.size(); ++i) {
      if(m_recImages[i].texRef == texRef) {
        const RecordedImage &rec {m_recImages[i]};
        for(size_t j {}; j < m_images.size(); ++j) {
          if(m_images[j].handle == rec.handle && m_images[j].uniqId == rec.uniqId)
            return static_cast<int>(j);
        }
        m_images.push_back({rec.handle, rec.uniqId});
        return static_cast<int>(m_images.size() - 1);
      }
    }
    return -2;
  };

  const auto appendCmdSlice = [&](const ImDrawCmd &cmd,
      const unsigned int idxStart, const unsigned int elemCount,
      const bool checkCallbackWhenEmpty) -> bool {
    if(checkCallbackWhenEmpty && cmd.UserCallback != nullptr)
      return false;
    if(elemCount == 0)
      return true;
    if(cmd.UserCallback != nullptr)
      return false;
    int imageIndex {-1};
    if(cmd.TexRef != m_recOuterTex) {
      imageIndex = findOrAddImage(cmd.TexRef);
      if(imageIndex < 0)
        return false;
    }
    if(static_cast<int>(idxStart + elemCount) > dl->IdxBuffer.Size)
      return false;

    const bool hasLocalClip {!vec4Equal(cmd.ClipRect, m_recOuterClip)};
    ImVec4 relClip {};
    if(hasLocalClip) {
      // If a nested clip rect touched an outer clip edge, scrolling the region
      // into view could widen that edge; mark those edges so replay re-records
      // if the outer clip opens up on them.
      if(cmd.ClipRect.x == m_recOuterClip.x)
        cmdNearClipMask |= CLIP_EDGE_LEFT;
      if(cmd.ClipRect.y == m_recOuterClip.y)
        cmdNearClipMask |= CLIP_EDGE_TOP;
      if(cmd.ClipRect.z == m_recOuterClip.z)
        cmdNearClipMask |= CLIP_EDGE_RIGHT;
      if(cmd.ClipRect.w == m_recOuterClip.w)
        cmdNearClipMask |= CLIP_EDGE_BOTTOM;
      relClip = ImVec4(
        cmd.ClipRect.x - m_origin.x, cmd.ClipRect.y - m_origin.y,
        cmd.ClipRect.z - m_origin.x, cmd.ClipRect.w - m_origin.y);
    }

    const unsigned int segIdxOffset {static_cast<unsigned int>(m_indices.size())};
    const ImDrawIdx *srcI {dl->IdxBuffer.Data + idxStart};
    unsigned int minRelVtx {UINT32_MAX};
    unsigned int maxRelVtx {0u};
    for(unsigned int j {}; j < elemCount; ++j) {
      const unsigned int absVtx {cmd.VtxOffset + static_cast<unsigned int>(srcI[j])};
      if(absVtx < static_cast<unsigned int>(m_recVtxStart) ||
          absVtx >= static_cast<unsigned int>(dl->VtxBuffer.Size))
        return false;
      const unsigned int relVtx {absVtx - static_cast<unsigned int>(m_recVtxStart)};
      if(relVtx < minRelVtx) minRelVtx = relVtx;
      if(relVtx > maxRelVtx) maxRelVtx = relVtx;
    }
    if(sizeof(ImDrawIdx) == 2 && (maxRelVtx - minRelVtx) >= (1u << 16))
      return false;

    const bool canMerge {!m_segments.empty() &&
      m_segments.back().imageIndex == imageIndex &&
      m_segments.back().hasLocalClip == hasLocalClip &&
      (!hasLocalClip || vec4Equal(m_segments.back().relClip, relClip)) &&
      minRelVtx >= m_segments.back().vtxStart &&
      (sizeof(ImDrawIdx) != 2 ||
        (std::max(m_segments.back().vtxEnd, maxRelVtx) - m_segments.back().vtxStart) < (1u << 16))};

    const unsigned int segVtxStart {canMerge ? m_segments.back().vtxStart : minRelVtx};
    for(unsigned int j {}; j < elemCount; ++j) {
      const unsigned int relVtx {
        (cmd.VtxOffset + static_cast<unsigned int>(srcI[j])) - static_cast<unsigned int>(m_recVtxStart)
      };
      m_indices.push_back(static_cast<ImDrawIdx>(relVtx - segVtxStart));
    }

    if(canMerge) {
      m_segments.back().elemCount += elemCount;
      if(maxRelVtx > m_segments.back().vtxEnd)
        m_segments.back().vtxEnd = maxRelVtx;
    }
    else {
      m_segments.push_back({segIdxOffset, elemCount, minRelVtx, maxRelVtx,
        hasLocalClip, relClip, imageIndex});
    }
    return true;
  };

  // Handle indices appended to the command that was active at begin().
  if(m_recCmdStart > 0) {
    const ImDrawCmd &prevCmd {dl->CmdBuffer[m_recCmdStart - 1]};
    if(prevCmd.ElemCount < m_recLastCmdElemStart) {
      clear();
      return false;
    }
    const unsigned int added {prevCmd.ElemCount - m_recLastCmdElemStart};
    if(!appendCmdSlice(prevCmd, prevCmd.IdxOffset + m_recLastCmdElemStart, added, false)) {
      clear();
      return false;
    }
  }

  for(int c {m_recCmdStart}; c < dl->CmdBuffer.Size; ++c) {
    const ImDrawCmd &cmd {dl->CmdBuffer[c]};
    if(!appendCmdSlice(cmd, cmd.IdxOffset, cmd.ElemCount, true)) {
      clear();
      return false;
    }
  }

  if(static_cast<int>(m_indices.size()) != idxCount) {
    clear();
    return false;
  }

  uint8_t nearClipMask {};
  if(usesGlyphs) {
    if(m_origin.x < m_recOuterClip.x || minX <= m_recOuterClip.x + CLIP_TOUCH_EPS)
      nearClipMask |= CLIP_EDGE_LEFT;
    if(m_origin.y < m_recOuterClip.y || minY <= m_recOuterClip.y + CLIP_TOUCH_EPS)
      nearClipMask |= CLIP_EDGE_TOP;
    if(m_origin.x > m_recOuterClip.z || maxX >= m_recOuterClip.z - CLIP_TOUCH_EPS)
      nearClipMask |= CLIP_EDGE_RIGHT;
    if(m_origin.y > m_recOuterClip.w || maxY >= m_recOuterClip.w - CLIP_TOUCH_EPS)
      nearClipMask |= CLIP_EDGE_BOTTOM;
  }

  m_recImages.clear();
  m_valid = true;
  m_usesAtlasGlyphs = usesGlyphs;
  m_nearClipMask = static_cast<uint8_t>(m_recNearClipMask | cmdNearClipMask | nearClipMask);
  m_density = m_recDensity;
  m_flags = m_recFlags;
  m_atlasSnap = nowAtlas;
  m_relOuterClip = ImVec4(
    m_recOuterClip.x - m_origin.x, m_recOuterClip.y - m_origin.y,
    m_recOuterClip.z - m_origin.x, m_recOuterClip.w - m_origin.y);
  return true;
}

bool DrawStampData::resolveImages(const ImageResolver resolveImage,
  void *resolveUserData, std::vector<ImTextureRef> &out) const
{
  out.clear();
  if(m_images.empty())
    return true;
  if(!resolveImage)
    return false;
  out.resize(m_images.size());
  for(size_t i {}; i < m_images.size(); ++i) {
    if(!resolveImage(resolveUserData, m_images[i].handle, m_images[i].uniqId, &out[i]))
      return false;
  }
  return true;
}

bool DrawStampData::replay(ImDrawList *dl, const ImFontAtlas *atlas,
  const ImVec2 origin, const ImageResolver resolveImage,
  void *resolveUserData) const
{
  if(!m_valid || m_recording || !dl || !atlas ||
      dl->_Splitter._Count > 1 ||
      dl->_ClipRectStack.Size == 0 || dl->_TextureStack.Size == 0)
    return false;

  if(dl->_InvFringeScale != m_density || dl->Flags != m_flags)
    return false;

  if(snapshotAtlas(atlas) != m_atlasSnap)
    return false;

  const ImVec4 outerClip {dl->_ClipRectStack.back()};
  // If glyphs were recorded near/outside an outer clip edge (so AddText may
  // have CPU-culled characters there) or a nested clip touched/crossed an outer
  // clip edge, force a re-record whenever the clip opens up further on that
  // edge relative to the stamp origin.
  if(m_nearClipMask) {
    if((m_nearClipMask & CLIP_EDGE_LEFT) &&
        (outerClip.x - origin.x) < m_relOuterClip.x - 1e-3f)
      return false;
    if((m_nearClipMask & CLIP_EDGE_TOP) &&
        (outerClip.y - origin.y) < m_relOuterClip.y - 1e-3f)
      return false;
    if((m_nearClipMask & CLIP_EDGE_RIGHT) &&
        (outerClip.z - origin.x) > m_relOuterClip.z + 1e-3f)
      return false;
    if((m_nearClipMask & CLIP_EDGE_BOTTOM) &&
        (outerClip.w - origin.y) > m_relOuterClip.w + 1e-3f)
      return false;
  }

  if(m_verts.empty())
    return true;

  if(dl->_TextureStack.back() != m_recOuterTex)
    return false;

  // Keep pixel-snapped strokes and glyphs crisp on translation.
  const float dx {(origin.x - m_origin.x) * m_density};
  const float dy {(origin.y - m_origin.y) * m_density};
  if(std::abs(dx - std::round(dx)) > 1e-3f || std::abs(dy - std::round(dy)) > 1e-3f)
    return false;

  std::vector<ImTextureRef> resolvedImages;
  if(!resolveImages(resolveImage, resolveUserData, resolvedImages))
    return false;

  const int vtxCount {static_cast<int>(m_verts.size())};
  if(sizeof(ImDrawIdx) == 2 && !(dl->Flags & ImDrawFlags_UseVtxOffset) &&
      (dl->_VtxCurrentIdx + static_cast<unsigned int>(vtxCount) >= (1u << 16)))
    return false;

  if(dl->CmdBuffer.Size == 0)
    dl->AddDrawCmd();

  const int vtxOldSize {dl->VtxBuffer.Size};
  dl->VtxBuffer.resize(vtxOldSize + vtxCount);
  ImDrawVert *dstV {dl->VtxBuffer.Data + vtxOldSize};
  const ImDrawVert *srcV {m_verts.data()};
  const float ox {origin.x}, oy {origin.y};
  for(int i {}; i < vtxCount; ++i) {
    ImDrawVert v {srcV[i]};
    v.pos.x += ox;
    v.pos.y += oy;
    dstV[i] = v;
  }
  dl->_VtxWritePtr = dl->VtxBuffer.Data + dl->VtxBuffer.Size;

  const ImDrawIdx *srcI {m_indices.data()};
  for(const Segment &seg : m_segments) {
    const unsigned int absStart {static_cast<unsigned int>(vtxOldSize) + seg.vtxStart};
    const unsigned int absEnd {static_cast<unsigned int>(vtxOldSize) + seg.vtxEnd};
    if(sizeof(ImDrawIdx) == 2 &&
        (absStart < dl->_CmdHeader.VtxOffset ||
         (absEnd - dl->_CmdHeader.VtxOffset) >= (1u << 16))) {
      dl->_CmdHeader.VtxOffset = absStart;
      dl->_OnChangedVtxOffset();
    }
    const unsigned int idxDelta {absStart - dl->_CmdHeader.VtxOffset};

    const ImTextureRef targetTex {
      seg.imageIndex >= 0 ? resolvedImages[static_cast<size_t>(seg.imageIndex)]
                          : m_recOuterTex
    };
    if(dl->_CmdHeader.TexRef != targetTex) {
      dl->_CmdHeader.TexRef = targetTex;
      dl->_OnChangedTexture();
    }
    const ImVec4 targetClip {
      seg.hasLocalClip ? intersectClip(outerClip, offsetClip(seg.relClip, origin))
                       : outerClip
    };
    if(!vec4Equal(dl->_CmdHeader.ClipRect, targetClip)) {
      dl->_CmdHeader.ClipRect = targetClip;
      dl->_OnChangedClipRect();
    }

    ImDrawCmd *cmd {&dl->CmdBuffer.back()};
    cmd->ElemCount += seg.elemCount;

    const int idxOldSize {dl->IdxBuffer.Size};
    dl->IdxBuffer.resize(idxOldSize + static_cast<int>(seg.elemCount));
    ImDrawIdx *dstI {dl->IdxBuffer.Data + idxOldSize};
    const ImDrawIdx *segSrc {srcI + seg.idxOffset};
    for(unsigned int j {}; j < seg.elemCount; ++j)
      dstI[j] = static_cast<ImDrawIdx>(segSrc[j] + idxDelta);
    dl->_IdxWritePtr = dl->IdxBuffer.Data + dl->IdxBuffer.Size;
  }

  if(dl->_CmdHeader.TexRef != m_recOuterTex) {
    dl->_CmdHeader.TexRef = m_recOuterTex;
    dl->_OnChangedTexture();
  }
  if(!vec4Equal(dl->_CmdHeader.ClipRect, outerClip)) {
    dl->_CmdHeader.ClipRect = outerClip;
    dl->_OnChangedClipRect();
  }

  const unsigned int newVtxSize {static_cast<unsigned int>(dl->VtxBuffer.Size)};
  if(sizeof(ImDrawIdx) == 2 &&
      (newVtxSize < dl->_CmdHeader.VtxOffset ||
       (newVtxSize - dl->_CmdHeader.VtxOffset) >= (1u << 16))) {
    dl->_CmdHeader.VtxOffset = newVtxSize;
    dl->_OnChangedVtxOffset();
  }
  else {
    dl->_VtxCurrentIdx = newVtxSize - dl->_CmdHeader.VtxOffset;
  }

  return true;
}
