#include "../src/nine_slice.hpp"

#include <gtest/gtest.h>

using NineSlice::Span;

TEST(NineSliceTest, FitsCapsAndMiddle) {
  Span s[3];
  ASSERT_EQ(NineSlice::spans(10, 110, 2, 20, 30, 0.25, 0.75, s), 3);
  EXPECT_FLOAT_EQ(s[0].a, 8.f);   EXPECT_FLOAT_EQ(s[0].b, 30.f);
  EXPECT_FLOAT_EQ(s[0].ua, 0.f);  EXPECT_FLOAT_EQ(s[0].ub, 0.25f);
  EXPECT_FLOAT_EQ(s[1].a, 30.f);  EXPECT_FLOAT_EQ(s[1].b, 80.f);
  EXPECT_FLOAT_EQ(s[1].ua, .25f); EXPECT_FLOAT_EQ(s[1].ub, 0.75f);
  EXPECT_FLOAT_EQ(s[2].a, 80.f);  EXPECT_FLOAT_EQ(s[2].b, 112.f);
  EXPECT_FLOAT_EQ(s[2].ua, .75f); EXPECT_FLOAT_EQ(s[2].ub, 1.f);
}

// Caps wider than the rectangle used to keep their full size and overlap, so a
// translucent tint drew twice in the overlap. They now shrink proportionally.
TEST(NineSliceTest, OversizedCapsShrinkToMeetWithoutOverlap) {
  Span s[3];
  ASSERT_EQ(NineSlice::spans(0, 30, 0, 30, 15, 0.4, 0.6, s), 2);
  EXPECT_FLOAT_EQ(s[0].a, 0.f);
  EXPECT_FLOAT_EQ(s[0].b, 20.f); // 30 * 30/45
  EXPECT_EQ(s[0].b, s[1].a);     // shared edge, no gap or overlap
  EXPECT_FLOAT_EQ(s[1].b, 30.f);
  EXPECT_FLOAT_EQ(s[0].ub, 0.4f); // the whole cap still maps to the edge
  EXPECT_FLOAT_EQ(s[1].ua, 0.6f);
}

TEST(NineSliceTest, CapsExactlyFillingTheRectangleDropTheMiddle) {
  Span s[3];
  ASSERT_EQ(NineSlice::spans(0.1, 0.7, 0, 0.3, 0.3, 0.5, 0.5, s), 2);
  EXPECT_EQ(s[0].b, s[1].a);
}

TEST(NineSliceTest, NegativeCapSkipsThatEdgeAndItsMargin) {
  Span s[3];
  ASSERT_EQ(NineSlice::spans(0, 100, 4, -1, 10, 0.2, 0.8, s), 2);
  EXPECT_FLOAT_EQ(s[0].a, 0.f);   // middle starts at the rectangle, no margin
  EXPECT_FLOAT_EQ(s[0].b, 90.f);
  EXPECT_FLOAT_EQ(s[1].b, 104.f);

  // A single oversized cap clamps to the rectangle.
  ASSERT_EQ(NineSlice::spans(0, 50, 0, 80, -1, 0.2, 0.8, s), 1);
  EXPECT_FLOAT_EQ(s[0].a, 0.f);
  EXPECT_FLOAT_EQ(s[0].b, 50.f);

  ASSERT_EQ(NineSlice::spans(0, 50, 3, -1, -1, 0.2, 0.8, s), 1);
  EXPECT_FLOAT_EQ(s[0].a, 0.f);
  EXPECT_FLOAT_EQ(s[0].b, 50.f);
  EXPECT_FLOAT_EQ(s[0].ua, 0.2f);
  EXPECT_FLOAT_EQ(s[0].ub, 0.8f);
}

TEST(NineSliceTest, EmptyRectangleCollapsesCapsWithoutOverlap) {
  Span s[3];
  ASSERT_EQ(NineSlice::spans(5, 5, 2, 4, 4, 0.3, 0.7, s), 2);
  EXPECT_FLOAT_EQ(s[0].a, 3.f);
  EXPECT_FLOAT_EQ(s[0].b, 5.f);
  EXPECT_FLOAT_EQ(s[1].a, 5.f);
  EXPECT_FLOAT_EQ(s[1].b, 7.f);
}
