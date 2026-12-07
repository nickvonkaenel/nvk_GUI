#include "../src/window_rescue.hpp"

#include <gtest/gtest.h>
#include <limits>

using namespace WindowRescue;

namespace {
// Two displays side by side with a gap, as macOS arranges them: a 1920x1080
// primary with a menu bar, and a 1600x900 one left of it at a different height
// and density.
const std::vector<Monitor> twoDisplays {
  {{0, 0, 1920, 1080}, {0, 25, 1920, 1055}, 2.0},
  {{-1700, -300, 1600, 900}, {-1700, -300, 1600, 900}, 1.0},
};

bool run(const Rect &saved, Rect *out,
  const std::vector<Monitor> &monitors = twoDisplays, size_t preferred = 0,
  double minW = 280, double minH = 180)
{
  return rescue(saved, minW, minH, monitors, preferred, out);
}
}

TEST(WindowRescueTest, FarOffscreenIsCenteredOnThePreferredWorkArea)
{
  Rect out {};
  ASSERT_TRUE(run({5800, -2300, 420, 360}, &out));
  EXPECT_EQ(out.w, 420); EXPECT_EQ(out.h, 360);
  EXPECT_EQ(out.x, 750); EXPECT_EQ(out.y, 25 + 347);

  ASSERT_TRUE(run({5800, -2300, 420, 360}, &out, twoDisplays, 1));
  EXPECT_EQ(out.x, -1700 + 590); EXPECT_EQ(out.y, -300 + 270);
}

TEST(WindowRescueTest, AnyVisibleSliverIsLeftAlone)
{
  Rect out {7, 7, 7, 7};
  // On the secondary display at negative coordinates.
  EXPECT_FALSE(run({-1410, -90, 420, 360}, &out));
  // One point inside the primary's right edge.
  EXPECT_FALSE(run({1919, 500, 420, 360}, &out));
  // A fractional sliver over the secondary's top.
  EXPECT_FALSE(run({-1000, -659.5, 420, 360}, &out));
  // Only in the menu bar strip, outside the work area but on the display.
  EXPECT_FALSE(run({100, -350, 420, 360}, &out));
  EXPECT_EQ(out.x, 7); EXPECT_EQ(out.w, 7);
}

TEST(WindowRescueTest, GapBetweenDisplaysIsLost)
{
  // Inside the union's bounding box, on neither display.
  Rect out {};
  EXPECT_TRUE(run({-90, -280, 80, 200}, &out, twoDisplays, 0, 0, 0));
  // Below the secondary, left of the primary.
  EXPECT_TRUE(run({-1500, 700, 420, 300}, &out));
}

TEST(WindowRescueTest, TouchingOrNearlyTouchingADisplayIsLeftAlone)
{
  Rect out {};
  // Sharing an edge, or a fraction of a point away: possibly a sliver.
  EXPECT_FALSE(run({1920, 100, 420, 360}, &out));
  EXPECT_FALSE(run({100, 1080, 420, 360}, &out));
  EXPECT_FALSE(run({1920.75, 100, 420, 360}, &out));
  EXPECT_FALSE(run({-420.5, 100, 420, 360}, &out, {twoDisplays[0]}));
  // Clearly past the margin.
  EXPECT_TRUE(run({1921.5, 100, 420, 360}, &out));
  EXPECT_TRUE(run({100, 1081.5, 420, 360}, &out));
}

TEST(WindowRescueTest, JudgedAtTheSizeItOpensAt)
{
  const std::vector<Monitor> one {{{0, 0, 1920, 1080}, {0, 25, 1920, 1055}, 2.0}};
  Rect out {7, 7, 7, 7};
  // Saved 300 wide ending at -50, but the minimum is now 420 (a larger UI
  // scale): it opens reaching +70, partly on screen.
  EXPECT_FALSE(run({-350, 100, 300, 360}, &out, one, 0, 420, 180));
  // Taller likewise.
  EXPECT_FALSE(run({100, -400, 420, 300}, &out, one, 0, 280, 450));
  EXPECT_EQ(out.x, 7); EXPECT_EQ(out.w, 7);
  // At the minimum it was saved with, the same place is lost.
  EXPECT_TRUE(run({-350, 100, 300, 360}, &out, one, 0, 280, 180));
  // A minimum a float cannot hold beside the position: left alone.
  EXPECT_FALSE(run({-350, 100, 300, 360}, &out, one, 0, 1e300, 180));
}

TEST(WindowRescueTest, ASizeThatFitsIsKeptExactly)
{
  Rect out {};
  // Fractional, and below the minimum the caller's constraints will raise it
  // to: returned as saved, centered at the size it will open at.
  ASSERT_TRUE(run({5800, -2300, 200.25, 100.5}, &out));
  EXPECT_EQ(out.w, 200.25); EXPECT_EQ(out.h, 100.5);
  EXPECT_EQ(out.x, 820); EXPECT_EQ(out.y, 25 + 437);
  // Exactly the work area: kept, not shrunk.
  ASSERT_TRUE(run({5800, -2300, 1920, 1055}, &out));
  EXPECT_EQ(out.w, 1920); EXPECT_EQ(out.h, 1055);
  EXPECT_EQ(out.x, 0); EXPECT_EQ(out.y, 25);
  // Only the side that does not fit changes.
  ASSERT_TRUE(run({5800, -2300, 420, 2000}, &out));
  EXPECT_EQ(out.w, 420); EXPECT_EQ(out.h, 1055);
}

TEST(WindowRescueTest, OversizeShrinksToTheWorkAreaButNotBelowTheMinimum)
{
  Rect out {};
  ASSERT_TRUE(run({9000, 9000, 4000, 3000}, &out));
  EXPECT_EQ(out.x, 0); EXPECT_EQ(out.y, 25);
  EXPECT_EQ(out.w, 1920); EXPECT_EQ(out.h, 1055);

  const std::vector<Monitor> tiny {{{0, 0, 200, 150}, {0, 0, 200, 150}, 1.0}};
  ASSERT_TRUE(run({9000, 9000, 4000, 3000}, &out, tiny));
  EXPECT_EQ(out.w, 280); EXPECT_EQ(out.h, 180);
  EXPECT_EQ(out.x, 0); EXPECT_EQ(out.y, 0);
}

TEST(WindowRescueTest, FractionalWorkAreaKeepsTheWindowInside)
{
  const std::vector<Monitor> fractional {{{0.5, 0, 1000, 800}, {0.5, 24.5, 1000, 775.5}, 2.0}};
  Rect out {};
  ASSERT_TRUE(run({-5000, 0, 301, 200}, &out, fractional));
  EXPECT_GE(out.x, 0.5); EXPECT_LE(out.x + out.w, 1000.5);
  EXPECT_GE(out.y, 24.5); EXPECT_LE(out.y + out.h, 800);
}

TEST(WindowRescueTest, InvalidSavedRectangleIsLeftAlone)
{
  const double inf {std::numeric_limits<double>::infinity()},
               nan {std::numeric_limits<double>::quiet_NaN()};
  Rect out {};
  EXPECT_FALSE(run({nan, 0, 420, 360}, &out));
  EXPECT_FALSE(run({inf, 0, 420, 360}, &out));
  EXPECT_FALSE(run({5800, -2300, 0, 360}, &out));
  EXPECT_FALSE(run({5800, -2300, 420, -1}, &out));
  EXPECT_FALSE(run({5800, -2300, 420, inf}, &out));
  EXPECT_FALSE(run({5800, -2300, 420, 360}, &out, twoDisplays, 0, nan, 180));
  EXPECT_FALSE(run({5800, -2300, 420, 360}, nullptr));
}

TEST(WindowRescueTest, CorruptedExtremeGeometryIsLeftAlone)
{
  const double dmax {std::numeric_limits<double>::max()},
               fmax {std::numeric_limits<float>::max()},
               denorm {std::numeric_limits<double>::denorm_min()};
  Rect out {7, 7, 7, 7};
  // Endpoints that overflow, or values a float cannot hold.
  EXPECT_FALSE(run({dmax, 0, dmax, 360}, &out));
  EXPECT_FALSE(run({-dmax, 0, 420, 360}, &out));
  EXPECT_FALSE(run({1e300, -1e300, 420, 360}, &out));
  EXPECT_FALSE(run({fmax * 2, 0, 420, 360}, &out));
  EXPECT_FALSE(run({fmax, 0, fmax, 360}, &out));        // x + w past float
  EXPECT_FALSE(run({0, 5000, 420, fmax * 2}, &out));
  // A size that rounds away next to its position, in double or in float.
  EXPECT_FALSE(run({1e30, 0, 420, 360}, &out));
  EXPECT_FALSE(run({1e17, 0, 1, 360}, &out));
  // Rounding the saved endpoints separately suggests two positions, but the
  // size added to the rounded start in ImGui reaches the same float.
  EXPECT_FALSE(run({16777216.75, 5000, 0.5, 360}, &out));
  EXPECT_FALSE(run({5800, -2300, denorm, 360}, &out));
  EXPECT_FALSE(run({5800, -2300, 420, -0.0}, &out));
  EXPECT_EQ(out.x, 7); EXPECT_EQ(out.w, 7);
  // Far but representable: still rescued.
  EXPECT_TRUE(run({-1e7, 1e7, 420, 360}, &out));
}

TEST(WindowRescueTest, UntrustworthyDisplaysAreLeftAlone)
{
  Rect out {};
  const Rect lost {5800, -2300, 420, 360};
  EXPECT_FALSE(run(lost, &out, {}));

  auto broken {twoDisplays};
  broken[1].main.w = 0; // a display mid-transition
  EXPECT_FALSE(run(lost, &out, broken));
  broken = twoDisplays;
  broken[1].scale = 0; // unknown density
  EXPECT_FALSE(run(lost, &out, broken));
  broken = twoDisplays;
  broken[1].scale = std::numeric_limits<double>::quiet_NaN();
  EXPECT_FALSE(run(lost, &out, broken));
  broken = twoDisplays;
  broken[0].work = {0, 25, 3840, 2110}; // work area in another unit
  EXPECT_FALSE(run(lost, &out, broken));
  broken = twoDisplays;
  broken[0].work.y = std::numeric_limits<double>::infinity();
  EXPECT_FALSE(run(lost, &out, broken));
  broken = twoDisplays;
  broken[1].main = {1e300, 0, 1e300, 900}; // not representable
  EXPECT_FALSE(run(lost, &out, broken));
}

TEST(WindowRescueTest, UnknownPreferredDisplayFallsBackToTheFirst)
{
  Rect out {};
  ASSERT_TRUE(run({5800, -2300, 420, 360}, &out, twoDisplays, 9));
  EXPECT_EQ(out.x, 750);
}
