#include "draw_test_context.hpp"

#include "../src/assert_context.hpp"
#include "../src/error.hpp"

#include <gtest/gtest.h>
#include <imgui/imgui_internal.h>

#include <string>

// A failed IM_ASSERT ends its context before the script sees the error, so
// the record kept for crash reports has to be complete at the throw.
struct AssertContextTest : testing::Test, DrawTestContext {
  AssertContextTest() { AssertContext::clear(); }
  ~AssertContextTest() { AssertContext::clear(); }

  static bool has(const std::string &record, const std::string &text)
  {
    return record.find(text) != std::string::npos;
  }
};

TEST_F(AssertContextTest, EmptyUntilAnAssertionFails) {
  EXPECT_STREQ(AssertContext::last(), "");
}

TEST_F(AssertContextTest, RecordsTheFailedVectorIndexInsideATable) {
  ImGui::Begin("assert window");
  ASSERT_TRUE(ImGui::BeginTable("bar", 8));
  ImVector<int> values;
  values.push_back(1);
  EXPECT_THROW(static_cast<void>(values[1]), imgui_error);

  const std::string record {AssertContext::last()};
  EXPECT_TRUE(has(record, "nvk_GUI ")) << record;
  EXPECT_TRUE(has(record, "\nassert i >= 0 && i < Size\n")) << record;
  EXPECT_TRUE(has(record, "\nin_frame 1") || has(record, " in_frame 1\n")) << record;
  EXPECT_TRUE(has(record, "\nwindow assert window\n")) << record;
  EXPECT_TRUE(has(record, " columns 8 ")) << record;
  EXPECT_TRUE(has(record, "tables_stacked 1 ")) << record;
  EXPECT_TRUE(has(record, "\nnative ")) << record;
  EXPECT_FALSE(has(record, "\nerror ")) << record;

  ImGui::EndTable();
  ImGui::End();
}

TEST_F(AssertContextTest, AttachErrorNamesTheApiCallOnce) {
  EXPECT_THROW(Error::throwAssertionFailure("expression"), imgui_error);
  AssertContext::attachError("NvkGui_BeginTable: Assertion failed: expression");
  AssertContext::attachError("NvkGui_Other: second");

  const std::string record {AssertContext::last()};
  const size_t error {record.find("\nerror NvkGui_BeginTable: Assertion failed: expression\n")};
  EXPECT_NE(error, std::string::npos) << record;
  EXPECT_LT(error, record.find("\nassert ")) << record;
  EXPECT_FALSE(has(record, "NvkGui_Other")) << record;
}

TEST_F(AssertContextTest, AttachErrorWithoutAnAssertionDoesNothing) {
  AssertContext::attachError("NvkGui_Begin: expected a valid ImGui_Context*");
  EXPECT_STREQ(AssertContext::last(), "");
}

TEST_F(AssertContextTest, NewAssertionReplacesTheRecord) {
  EXPECT_THROW(Error::throwAssertionFailure("first"), imgui_error);
  AssertContext::attachError("NvkGui_A: Assertion failed: first");
  EXPECT_THROW(Error::throwAssertionFailure("second"), imgui_error);

  const std::string record {AssertContext::last()};
  EXPECT_TRUE(has(record, "\nassert second\n")) << record;
  EXPECT_FALSE(has(record, "first")) << record;
}
