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

#include "opengl_renderer.hpp"

#include "error.hpp"
#include "context.hpp"
#include "window.hpp"

#ifdef __APPLE__
#  define GL_SILENCE_DEPRECATION
#  include <OpenGL/gl3.h>
#elif _WIN32
#  include <imgui/backends/imgui_impl_opengl3_loader.h>
#else
#  include <epoxy/gl.h>
#endif

#include <cstdint>
#include <cstdio>
#include <imgui/imgui.h>

REGISTER_RENDERER(90, opengl3, "OpenGL 3.2",
  OpenGLRenderer::creator, OpenGLRenderer::flags);

constexpr const char *VERTEX_SHADER {R"(
#version 150

uniform mat4 ProjMtx;

in vec2 Position;
in vec2 UV;
in vec4 Color;

out vec2 Frag_UV;
out vec4 Frag_Color;

void main()
{
  Frag_UV = UV;
  Frag_Color = Color;
  gl_Position = ProjMtx * vec4(Position.xy,0,1);
}
)"};

constexpr const char *FRAGMENT_SHADER {R"(
#version 150

uniform sampler2D Texture;

in vec2 Frag_UV;
in vec4 Frag_Color;

out vec4 Out_Color;

// Interleaved gradient noise (Jimenez 2014): a fixed screen-space pattern in
// [0, 1) with blue-noise-like spacing, so the dither reads as fine grain.
float dither_noise(vec2 pixel)
{
  return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
}

void main()
{
  Out_Color = Frag_Color * texture(Texture, Frag_UV.st);
  // Dither before the 8-bit framebuffer quantizes the blend, divided by alpha
  // because blending multiplies the colour by it. A translucent draw gets a
  // full level of spread, which leaves no band anywhere; an opaque one only
  // 0.8, so a flat colour already on a level rounds back to it even where a
  // driver rounds loosely.
  bool translucent = Out_Color.a < 0.99;
  float noise = dither_noise(gl_FragCoord.xy);
  float scale = (translucent ? 1.0 : 0.8) / 255.0 / max(Out_Color.a, 1.0 / 255.0);
  // The framebuffer clamps colour to [0, 1] before blending, which would cut
  // the dither of a translucent channel near black or white (a shadow, a
  // dimming layer) in half. Such a channel's window slides away from the bound
  // as it nears it, continuously so the gradient keeps its order, and keeps the
  // whole spread. The cost, since the shader cannot see what is under it: at
  // the bound itself (a translucent pure black or white) the window is
  // one-sided, so over any background the blend averages half a level lighter
  // for black (darker for white) and shows single-level grain even where the
  // exact blend lands on a level (a 50% black over level 100 alternates 50 and
  // 51). No zero-mean dither exists there: it would need a colour beyond the
  // bound. The half-level shift is too small to see, and the step it makes at
  // the opaque switch along a pure white or black antialiased edge is too.
  vec3 center = vec3(0.5);
  if (translucent) {
    vec3 low = min(Out_Color.rgb / scale, vec3(0.5));
    vec3 high = min((vec3(1.0) - Out_Color.rgb) / scale, vec3(0.5));
    center = mix(vec3(1.0) - high, low, lessThan(low, vec3(0.5)));
  }
  Out_Color.rgb += (noise - center) * scale;
}
)"};

// these must match with the sizes of the corresponding member arrays
enum Buffers   {VertexBuf, IndexBuf};
enum Locations {ProjMtxUniLoc, TexUniLoc,
                VtxColorAttrLoc, VtxPosAttrLoc, VtxUVAttrLoc};

// The extra {Local,Shared}Tex complexity layer is for handling non-shared
// OpenGL contexts created using OpenGLRenderer{share = false} (eg. GDKOpenGL)
//
// TexID is this object's address. It names the texture in every block, so a
// block cannot mistake one texture's slot for another's.
struct SharedTex {
  unsigned int version, refCount; // refCount: how many blocks hold a GL texture
};

// A block forgetting what it holds, with or without a GL context to free it in
static void forget(ImTextureData *tex)
{
  auto shared = static_cast<SharedTex *>(tex->BackendUserData);
  if(--shared->refCount)
    return;

  delete shared;
  tex->SetTexID(ImTextureID_Invalid);
  tex->BackendUserData = nullptr;
  if(tex->Status == ImTextureStatus_WantDestroy)
    tex->SetStatus(ImTextureStatus_Destroyed);
  else
    tex->SetStatus(ImTextureStatus_WantCreate);
}

OpenGLRenderer::Shared::Shared()
  : m_setupCount {}, m_program {}
{
}

// Teardown frees everything in a current GL context. Anything still here was
// never torn down (the platform lost the GL context first): its GL objects die
// with the share group, but the textures must not go on counting this block.
// Debug builds report it, this is a destructor and must not throw.
OpenGLRenderer::Shared::~Shared()
{
#ifndef NDEBUG
  if(!m_textures.empty())
    fprintf(stderr, "nvk_GUI: OpenGL block dropped %zu textures without a teardown\n",
      m_textures.size());
#endif

  for(auto &[texId, local] : m_textures)
    forget(local.owner);
}

void OpenGLRenderer::Shared::setup()
{
  const unsigned int vertShader {glCreateShader(GL_VERTEX_SHADER)};
  glShaderSource(vertShader, 1, &VERTEX_SHADER, nullptr);
  glCompileShader(vertShader);

  const unsigned int fragShader {glCreateShader(GL_FRAGMENT_SHADER)};
  glShaderSource(fragShader, 1, &FRAGMENT_SHADER, nullptr);
  glCompileShader(fragShader);

  m_program = glCreateProgram();
  glAttachShader(m_program, vertShader);
  glAttachShader(m_program, fragShader);
  glLinkProgram(m_program);

  glDetachShader(m_program, vertShader);
  glDetachShader(m_program, fragShader);
  glDeleteShader(vertShader);
  glDeleteShader(fragShader);

  int shadersStatus;
  glGetProgramiv(m_program, GL_LINK_STATUS, &shadersStatus);
  if(!shadersStatus)
    throw backend_error {"failed to compile or link OpenGL shaders"};

  m_locations[ProjMtxUniLoc]   = glGetUniformLocation(m_program, "ProjMtx");
  m_locations[TexUniLoc]       = glGetUniformLocation(m_program, "Texture");
  m_locations[VtxColorAttrLoc] = glGetAttribLocation (m_program, "Color");
  m_locations[VtxPosAttrLoc]   = glGetAttribLocation (m_program, "Position");
  m_locations[VtxUVAttrLoc]    = glGetAttribLocation (m_program, "UV");

  glActiveTexture(GL_TEXTURE0);
}

void OpenGLRenderer::Shared::teardown()
{
  glDeleteProgram(m_program);

  // This runs from the renderer's destructor, where a failed IM_ASSERT throws
  // through noexcept and terminates REAPER. Nothing here may assert or depend
  // on which ImGui context is current: the block knows what it holds.
#ifndef NDEBUG
  // Every texture a block holds is alive in the context that rendered it. One
  // that is not listed there means the ownership above has been broken.
  if(ImGui::GetCurrentContext()) {
    const auto &live {ImGui::GetPlatformIO().Textures};
    for(const auto &[texId, local] : m_textures) {
      if(!live.contains(local.owner)) {
        fprintf(stderr, "nvk_GUI: OpenGL teardown found texture %u (TexID %llx) "
          "unknown to the current ImGui context\n",
          local.id, static_cast<unsigned long long>(texId));
      }
    }
  }
#endif

  for(auto &[texId, local] : m_textures) {
    glDeleteTextures(1, &local.id);
    forget(local.owner);
  }
  m_textures.clear();
}

void OpenGLRenderer::Shared::processTexture(ImTextureData *tex)
{
  switch(tex->Status) {
  case ImTextureStatus_OK:
  case ImTextureStatus_WantUpdates: {
    auto shared = static_cast<SharedTex *>(tex->BackendUserData);
    if(tex->Status == ImTextureStatus_WantUpdates) {
      ++shared->version;
      tex->SetStatus(ImTextureStatus_OK);
    }
    const auto local {m_textures.find(tex->TexID)};
    if(local == m_textures.end())
      createTexture(tex);
    else if(local->second.version != shared->version)
      updateTexture(local->second, tex);
    break;
  }
  case ImTextureStatus_WantCreate: {
    auto shared {new SharedTex {}};
    tex->BackendUserData = shared;
    tex->SetTexID(static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(shared)));
    createTexture(tex);
    tex->SetStatus(ImTextureStatus_OK);
    break;
  }
  case ImTextureStatus_WantDestroy:
    // No backend ever saw it (an image dropped before its first render)
    if(!tex->BackendUserData)
      tex->SetStatus(ImTextureStatus_Destroyed);
    else
      releaseTexture(tex);
    break;
  case ImTextureStatus_Destroyed:
    break;
  }
}

void OpenGLRenderer::Shared::createTexture(ImTextureData *tex)
{
  auto shared = static_cast<SharedTex *>(tex->BackendUserData);
  IM_ASSERT(tex->Format == ImTextureFormat_RGBA32);
  void *pixels {tex->GetPixels()}; // may throw: before the block holds anything

  LocalTex &local {m_textures[tex->TexID]};
  local.version = shared->version;
  local.owner = tex;
  ++shared->refCount;

  glGenTextures(1, &local.id);
  glBindTexture(GL_TEXTURE_2D, local.id);

  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tex->Width, tex->Height,
    0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
}

void OpenGLRenderer::Shared::updateTexture(LocalTex &local, ImTextureData *tex)
{
  const auto version {static_cast<SharedTex *>(tex->BackendUserData)->version};
  const bool incremental {local.version + 1 == version && !tex->Updates.empty()};
  local.version = version;
  glBindTexture(GL_TEXTURE_2D, local.id);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, tex->Width);

  // A skipped viewport may have missed several batches, or the last batch may
  // already have been retired. Its private GL copy then needs the whole image.
  if(!incremental) {
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, tex->Width, tex->Height,
      GL_RGBA, GL_UNSIGNED_BYTE, tex->GetPixels());
  }
  else {
    for(const ImTextureRect &rect : tex->Updates) {
      glTexSubImage2D(GL_TEXTURE_2D, 0,
        rect.x, rect.y, rect.w, rect.h, GL_RGBA, GL_UNSIGNED_BYTE,
        tex->GetPixelsAt(rect.x, rect.y));
    }
  }

  glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
}

// Called for every window rendering a texture that wants destroying, until the
// last block lets go. A block that has already let go has nothing to release:
// counting it again would orphan the GL texture of a block yet to render.
void OpenGLRenderer::Shared::releaseTexture(ImTextureData *tex)
{
  const auto local {m_textures.find(tex->TexID)};
  if(local == m_textures.end())
    return;

  glDeleteTextures(1, &local->second.id);
  m_textures.erase(local);
  forget(tex);
}

unsigned int OpenGLRenderer::Shared::glName(const ImTextureID texId) const
{
  const auto local {m_textures.find(texId)};
  return local == m_textures.end() ? 0 : local->second.id;
}

OpenGLRenderer::OpenGLRenderer
  (RendererFactory *factory, Window *window, const bool share)
  : Renderer {window}
{
  m_shared = factory->getSharedData<Shared>();
  if(!m_shared || !share) {
    m_shared = std::make_shared<Shared>();
    factory->setSharedData(m_shared);
  }
}

void OpenGLRenderer::setup()
{
  if(++m_shared->m_setupCount == 1)
    m_shared->setup();

  glUseProgram(m_shared->m_program);
  glUniform1i(m_shared->m_locations[TexUniLoc], 0);

  glGenVertexArrays(1, &m_vbo);
  glBindVertexArray(m_vbo);

  glGenBuffers(m_buffers.size(), m_buffers.data());
  glBindBuffer(GL_ARRAY_BUFFER, m_buffers[VertexBuf]);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_buffers[IndexBuf]);
  glEnableVertexAttribArray(m_shared->m_locations[VtxPosAttrLoc]);
  glVertexAttribPointer(m_shared->m_locations[VtxPosAttrLoc],
    2, GL_FLOAT, GL_FALSE, sizeof(ImDrawVert),
    reinterpret_cast<void *>(offsetof(ImDrawVert, pos)));
  glEnableVertexAttribArray(m_shared->m_locations[VtxUVAttrLoc]);
  glVertexAttribPointer(m_shared->m_locations[VtxUVAttrLoc],
    2, GL_FLOAT, GL_FALSE, sizeof(ImDrawVert),
    reinterpret_cast<void *>(offsetof(ImDrawVert, uv)));
  glEnableVertexAttribArray(m_shared->m_locations[VtxColorAttrLoc]);
  glVertexAttribPointer(m_shared->m_locations[VtxColorAttrLoc],
    4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(ImDrawVert),
    reinterpret_cast<void *>(offsetof(ImDrawVert, col)));

  glEnable(GL_BLEND);
  glBlendEquation(GL_FUNC_ADD);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}

void OpenGLRenderer::teardown()
{
  glDeleteBuffers(m_buffers.size(), m_buffers.data());
  glDeleteVertexArrays(1, &m_vbo);

  if(m_shared->m_setupCount-- == 1)
    m_shared->teardown();
}

void OpenGLRenderer::render(const bool flip)
{
  const ImGuiViewport *viewport {m_window->viewport()};
  const ImDrawData *drawData {viewport->DrawData};

  for(ImTextureData *tex : *drawData->Textures)
    m_shared->processTexture(tex);

  if(!(viewport->Flags & ImGuiViewportFlags_NoRendererClear)) {
    glClearColor(0.f, 0.f, 0.f, 0.f); // premultiplied alpha
    glClear(GL_COLOR_BUFFER_BIT);
  }

  glEnable(GL_SCISSOR_TEST);

  const float height {drawData->DisplaySize.y * viewport->DpiScale};
  glViewport(0, 0, drawData->DisplaySize.x * viewport->DpiScale, height);

  // re-bind non-shared objets (we're reusing the same GL context on Windows)
  glBindVertexArray(m_vbo);
  glBindBuffer(GL_ARRAY_BUFFER, m_buffers[VertexBuf]);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_buffers[IndexBuf]);

  // update shader variables
  const ProjMtx projMtx {drawData->DisplayPos, drawData->DisplaySize, flip};
  glUniformMatrix4fv(m_shared->m_locations[ProjMtxUniLoc], 1, GL_FALSE, &projMtx);

  const ImVec2 &clipOffset {drawData->DisplayPos},
               &clipScale  {viewport->DpiScale, viewport->DpiScale};
  for(const ImDrawList *cmdList : drawData->CmdLists) {
    glBufferData(GL_ARRAY_BUFFER,
      static_cast<GLsizeiptr>(cmdList->VtxBuffer.Size * sizeof(ImDrawVert)),
      static_cast<const void *>(cmdList->VtxBuffer.Data), GL_STREAM_DRAW);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
      static_cast<GLsizeiptr>(cmdList->IdxBuffer.Size * sizeof(ImDrawIdx)),
      static_cast<const void *>(cmdList->IdxBuffer.Data), GL_STREAM_DRAW);

    for(const ImDrawCmd &cmd : cmdList->CmdBuffer) {
      if(cmd.UserCallback)
        continue; // no need to call the callback, not using them

      const ClipRect clipRect {cmd.ClipRect, clipOffset, clipScale};
      if(!clipRect)
        continue;
      glScissor(clipRect.left, flip ? clipRect.top : height - clipRect.bottom,
        clipRect.right - clipRect.left, clipRect.bottom - clipRect.top);

      glBindTexture(GL_TEXTURE_2D, m_shared->glName(cmd.GetTexID()));
      glDrawElementsBaseVertex(GL_TRIANGLES, cmd.ElemCount,
        sizeof(ImDrawIdx) == 2 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT,
        (void*)(intptr_t)(cmd.IdxOffset * sizeof(ImDrawIdx)), cmd.VtxOffset);
    }
  }

  // allow glClear to modify the whole framebuffer
  glDisable(GL_SCISSOR_TEST);

  if(const GLenum err {glGetError()})
    throw backend_error {"rendering failed with OpenGL error {:#x}", err};
}
