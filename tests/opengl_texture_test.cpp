// The OpenGL renderer's texture ownership, against a real GL context. Nothing here
// needs a window: macOS gives an offscreen core-profile context. Elsewhere this
// skips, as no context can be made without a display.

#include "../src/opengl_renderer.hpp"

#include <gtest/gtest.h>
#include <imgui/imgui.h>
#include <memory>
#include <vector>

#ifdef __APPLE__
#  define GL_SILENCE_DEPRECATION
#  include <OpenGL/OpenGL.h>
#  include <OpenGL/gl3.h>

namespace {

class GLContext {
public:
  GLContext()
  {
    const CGLPixelFormatAttribute attrs[] {
      kCGLPFAOpenGLProfile,
      static_cast<CGLPixelFormatAttribute>(kCGLOGLPVersion_3_2_Core),
      kCGLPFAAllowOfflineRenderers,
      static_cast<CGLPixelFormatAttribute>(0),
    };
    CGLPixelFormatObj format {};
    GLint formats {};
    if(CGLChoosePixelFormat(attrs, &format, &formats) || !format)
      return;
    CGLCreateContext(format, nullptr, &m_ctx);
    CGLDestroyPixelFormat(format);
    CGLSetCurrentContext(m_ctx);
  }
  ~GLContext()
  {
    CGLSetCurrentContext(nullptr);
    if(m_ctx)
      CGLDestroyContext(m_ctx);
  }
  explicit operator bool() const { return m_ctx != nullptr; }

private:
  CGLContextObj m_ctx {};
};

// Shared is the renderer's protected state; the test drives it directly, as render()
// and teardown() do. Each block stands for one GL context's worth of holdings:
// on Linux that is one per window.
struct Backend : OpenGLRenderer {
  using OpenGLRenderer::Shared;
};
using Block = Backend::Shared;

struct Texture : ImTextureData {
  Texture()
  {
    Status = ImTextureStatus_WantCreate;
    Format = ImTextureFormat_RGBA32;
    Width = Height = 2;
    BytesPerPixel = 4;
    Pixels = pixels;
  }
  ~Texture() { Pixels = nullptr; }
  void drop() { Status = ImTextureStatus_WantDestroy; Pixels = nullptr; }

  unsigned char pixels[16] {};
};

// Every GL texture alive in the context, found by name.
int liveGLTextures()
{
  int live {};
  for(GLuint name {1}; name < 256; ++name)
    live += glIsTexture(name) == GL_TRUE;
  return live;
}

class OpenGLTextureTest : public testing::Test {
protected:
  void SetUp() override
  {
    if(!gl)
      GTEST_SKIP() << "no offscreen OpenGL context";
    ASSERT_EQ(liveGLTextures(), 0);
  }

  GLContext gl;
};

// Render order on Linux, one window minimised: only A runs for two frames while the
// texture wants destroying. A has let go after the first; the second must not count again.
TEST_F(OpenGLTextureTest, BlockThatLetGoDoesNotReleaseAgain)
{
  Block a, b;
  Texture tex;
  a.processTexture(&tex);
  b.processTexture(&tex);
  EXPECT_EQ(liveGLTextures(), 2);

  tex.drop();
  a.processTexture(&tex);
  a.processTexture(&tex);
  EXPECT_EQ(tex.Status, ImTextureStatus_WantDestroy) << "B still holds it";
  EXPECT_EQ(liveGLTextures(), 1);

  b.processTexture(&tex);
  EXPECT_EQ(tex.Status, ImTextureStatus_Destroyed);
  EXPECT_EQ(tex.GetTexID(), ImTextureID_Invalid);
  EXPECT_EQ(liveGLTextures(), 0);
}

TEST_F(OpenGLTextureTest, SkippedViewportCatchesUpWithReplayWrites)
{
  Block a, b;
  Texture tex;
  a.processTexture(&tex);
  b.processTexture(&tex);
  for(int row {}; row < 2; ++row) {
    tex.pixels[row * 8] = 150 + row;
    tex.Updates.push_back({0, static_cast<unsigned short>(row), 1, 1});
    tex.SetStatus(ImTextureStatus_WantUpdates);
    a.processTexture(&tex);
    tex.Updates.resize(0);
  }
  b.processTexture(&tex);
  unsigned char readback[16] {};
  glBindTexture(GL_TEXTURE_2D, b.glName(tex.GetTexID()));
  glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, readback);
  EXPECT_EQ(readback[0], 150);
  EXPECT_EQ(readback[8], 151);
  a.teardown();
  b.teardown();
}

// A window closing must not take a texture from the windows still drawing it, and
// must not count one it never held.
TEST_F(OpenGLTextureTest, TeardownReleasesOnlyWhatTheBlockHolds)
{
  Block a, b;
  Texture both, onlyB;
  a.processTexture(&both);
  b.processTexture(&both);
  b.processTexture(&onlyB);

  a.teardown();
  EXPECT_EQ(both.Status, ImTextureStatus_OK) << "B still holds it";
  EXPECT_NE(both.GetTexID(), ImTextureID_Invalid);
  EXPECT_EQ(onlyB.Status, ImTextureStatus_OK);
  EXPECT_EQ(liveGLTextures(), 2);

  b.teardown();
  EXPECT_EQ(both.Status, ImTextureStatus_WantCreate);
  EXPECT_EQ(onlyB.Status, ImTextureStatus_WantCreate);
  EXPECT_EQ(both.GetTexID(), ImTextureID_Invalid);
  EXPECT_EQ(liveGLTextures(), 0);
}

// Two blocks creating textures independently must not hand them the same id, or
// one's GL texture stands in for the other's.
TEST_F(OpenGLTextureTest, BlocksDoNotShareIdsBetweenTextures)
{
  Block a, b;
  Texture first, second;
  a.processTexture(&first);
  b.processTexture(&second);
  ASSERT_NE(first.GetTexID(), second.GetTexID());

  a.processTexture(&second);
  b.processTexture(&first);
  EXPECT_EQ(liveGLTextures(), 4);
  EXPECT_NE(a.glName(first.GetTexID()), a.glName(second.GetTexID()));
  EXPECT_NE(b.glName(first.GetTexID()), b.glName(second.GetTexID()));

  a.teardown();
  b.teardown();
  EXPECT_EQ(liveGLTextures(), 0);
}

// A block that goes without a teardown leaves the texture to be made again by the next
// one, rather than counting a holder that no longer exists.
TEST_F(OpenGLTextureTest, BlockLostWithoutTeardownStopsCounting)
{
  std::vector<GLuint> orphans;
  Texture tex;
  {
    Block lost;
    lost.processTexture(&tex);
    orphans.push_back(lost.glName(tex.GetTexID()));
  }
  EXPECT_EQ(tex.Status, ImTextureStatus_WantCreate);
  EXPECT_EQ(tex.GetTexID(), ImTextureID_Invalid);
  glDeleteTextures(orphans.size(), orphans.data()); // the share group's job, in real use

  Block next;
  next.processTexture(&tex);
  EXPECT_EQ(tex.Status, ImTextureStatus_OK);
  next.teardown();
  EXPECT_EQ(tex.Status, ImTextureStatus_WantCreate);
  EXPECT_EQ(liveGLTextures(), 0);
}

// An image can be dropped before any window rendered it.
TEST_F(OpenGLTextureTest, DroppedBeforeFirstRender)
{
  Block block;
  Texture tex;
  tex.drop();
  block.processTexture(&tex);
  EXPECT_EQ(tex.Status, ImTextureStatus_Destroyed);
  EXPECT_EQ(liveGLTextures(), 0);
}

// Teardown runs from a noexcept destructor. It holds whatever it holds whichever ImGui
// context is current, or none.
TEST_F(OpenGLTextureTest, TeardownNeedsNoImGuiContext)
{
  ImGuiContext *current {ImGui::GetCurrentContext()};
  ImGui::SetCurrentContext(nullptr);
  Block block;
  Texture tex;
  block.processTexture(&tex);
  EXPECT_NO_THROW(block.teardown());
  ImGui::SetCurrentContext(current);
  EXPECT_EQ(tex.Status, ImTextureStatus_WantCreate);
  EXPECT_EQ(liveGLTextures(), 0);
}

#ifndef NDEBUG
// Teardown never aborts a user's REAPER, so debug builds are where a leftover shows.
TEST_F(OpenGLTextureTest, DebugBuildsReportLeftovers)
{
  Texture tex;
  testing::internal::CaptureStderr();
  {
    Block lost;
    lost.processTexture(&tex);
    const GLuint name {lost.glName(tex.GetTexID())};
    glDeleteTextures(1, &name);
  }
  EXPECT_NE(testing::internal::GetCapturedStderr().find("without a teardown"), std::string::npos);

  ImGuiContext *current {ImGui::GetCurrentContext()};
  ImGuiContext *other {ImGui::CreateContext()};
  ImGui::SetCurrentContext(other);
  {
    Block block;
    Texture unlisted;
    block.processTexture(&unlisted);
    testing::internal::CaptureStderr();
    block.teardown();
    EXPECT_NE(testing::internal::GetCapturedStderr().find("unknown to the current ImGui context"),
      std::string::npos);
  }
  ImGui::DestroyContext(other);
  ImGui::SetCurrentContext(current);
  EXPECT_EQ(liveGLTextures(), 0);
}
#endif

} // namespace
#endif
