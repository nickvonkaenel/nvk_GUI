#include "draw_test_context.hpp"

#include <gtest/gtest.h>
#include <imgui/imgui_internal.h>

#include <string>

// SetErrorRecovery relies on ImGui unwinding its own stacks when asserts on
// recoverable errors are off. These are the errors a script can make mid-frame.
struct ErrorRecoveryTest : testing::Test, DrawTestContext {
  ErrorRecoveryTest()
  {
    context->IO.ConfigErrorRecovery = true;
    context->IO.ConfigErrorRecoveryEnableAssert = false;
    context->IO.ConfigErrorRecoveryEnableTooltip = false;
    context->IO.ConfigErrorRecoveryEnableDebugLog = false;
    context->ErrorCallback = [](ImGuiContext *, void *user, const char *msg) {
      static_cast<std::string *>(user)->assign(msg);
    };
    context->ErrorCallbackUserData = &message;
  }

  void nextFrame()
  {
    ImGui::EndFrame();
    ImGui::NewFrame();
  }

  std::string message;
};

TEST_F(ErrorRecoveryTest, MissingEndIsRecovered) {
  ImGui::Begin("window");
  ImGui::BeginChild("child", ImVec2(100, 100));
  ImGui::Button("button");
  // a script error unwinds the Lua stack here, leaving both open
  nextFrame();
  EXPECT_FALSE(message.empty());
  EXPECT_EQ(context->CurrentWindowStack.Size, 1); // only the implicit debug window
}

TEST_F(ErrorRecoveryTest, ChildExtendedByCursorIsRecovered) {
  ImGui::Begin("window");
  ImGui::BeginChild("child", ImVec2(100, 100));
  ImGui::SetCursorPosY(400); // past the content, with no item after it
  ImGui::EndChild();
  ImGui::End();
  nextFrame();
  EXPECT_FALSE(message.empty());
}
