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

#ifndef REAIMGUI_DRAW_STAMP_HPP
#define REAIMGUI_DRAW_STAMP_HPP

#include <cstdint>
#include <imgui/imgui.h>
#include <vector>

// Records a contiguous slice of an ImDrawList (vertices, indices and command
// segments) relative to a caller-supplied origin, and replays it in one call at
// the same or a pixel-aligned translated origin. Automatically declines replay
// when the font atlas, pixel density, draw flags, tracked image resources or
// clipped text boundaries change so callers can re-record cleanly.
class DrawStampData {
public:
  using ImageResolver = bool (*)(void *userData, void *handle,
    unsigned int uniqId, ImTextureRef *outTex);

  void begin(const ImDrawList *dl, const ImFontAtlas *atlas, ImVec2 origin);
  bool end(const ImDrawList *dl, const ImFontAtlas *atlas);
  bool replay(ImDrawList *dl, const ImFontAtlas *atlas, ImVec2 origin,
    ImageResolver resolveImage = nullptr, void *resolveUserData = nullptr) const;
  void clear();
  void cancelRecording();

  void noteClipPush(ImVec2 clipMin, ImVec2 clipMax, bool intersectWithCurrent);
  void noteClipPop(int clipStackSizeAfterPop);
  void noteText(const ImDrawList *dl, ImVec2 pos, float fontSize,
    const char *text, int vtxBefore, int vtxAfter);
  void noteImage(void *handle, unsigned int uniqId, ImTextureRef texRef);
  void noteSplitterUsed();
  void noteStampReplay(const DrawStampData &replayed, ImVec2 origin,
    const std::vector<ImTextureRef> *resolvedImages = nullptr);

  bool valid() const { return m_valid; }
  bool recording() const { return m_recording; }
  const ImDrawList *recordingDrawList() const { return m_recording ? m_recDl : nullptr; }
  size_t vertexCount() const { return m_verts.size(); }
  size_t indexCount() const { return m_indices.size(); }
  size_t segmentCount() const { return m_segments.size(); }
  bool resolveImages(ImageResolver resolveImage, void *resolveUserData,
    std::vector<ImTextureRef> &out) const;

private:
  struct AtlasSnapshot {
    const ImFontAtlas *atlas {};
    const ImTextureData *texData {};
    ImTextureID texId {ImTextureID_Invalid};
    int texNextUniqueId {};
    int texWidth {};
    int texHeight {};
    int rectsDiscardedCount {};
    ImVec2 uvWhitePixel {};
    ImVec2 uvScale {};

    bool operator==(const AtlasSnapshot &o) const;
    bool operator!=(const AtlasSnapshot &o) const { return !(*this == o); }
  };

  struct RecordedImage {
    void *handle {};
    unsigned int uniqId {};
    ImTextureRef texRef {};
  };

  struct ImageRef {
    void *handle {};
    unsigned int uniqId {};
  };

  struct Segment {
    unsigned int idxOffset {};
    unsigned int elemCount {};
    unsigned int vtxStart {};
    unsigned int vtxEnd {};
    bool hasLocalClip {};
    ImVec4 relClip {}; // relative to origin when hasLocalClip is true
    int imageIndex {-1}; // -1 = outer atlas texture, >= 0 = index into m_images
  };

  static AtlasSnapshot snapshotAtlas(const ImFontAtlas *atlas);

  // Active recording state
  bool m_recording {};
  const ImDrawList *m_recDl {};
  const ImFontAtlas *m_recAtlas {};
  int m_recVtxStart {};
  int m_recIdxStart {};
  int m_recCmdStart {};
  unsigned int m_recLastCmdElemStart {};
  int m_recClipStackSize {};
  int m_recTexStackSize {};
  ImVec4 m_recOuterClip {};
  ImTextureRef m_recOuterTex {};
  bool m_recSplitterActive {};
  bool m_recRejected {};
  uint8_t m_recNearClipMask {};
  float m_recDensity {1.f};
  ImDrawFlags m_recFlags {};
  AtlasSnapshot m_recAtlasSnap {};
  std::vector<RecordedImage> m_recImages;

  // Completed stamp payload
  bool m_valid {};
  bool m_usesAtlasGlyphs {};
  uint8_t m_nearClipMask {}; // bit 0..3 = L/T/R/B edge near recOuterClip
  ImVec2 m_origin {};
  ImVec4 m_relOuterClip {}; // recOuterClip - m_origin
  float m_density {1.f};
  ImDrawFlags m_flags {};
  AtlasSnapshot m_atlasSnap {};
  std::vector<ImDrawVert> m_verts;
  std::vector<ImDrawIdx> m_indices;
  std::vector<ImageRef> m_images;
  std::vector<Segment> m_segments;
};

#endif
