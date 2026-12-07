#include "../src/timer_rate.hpp"

#include <gtest/gtest.h>

TEST(TimerRateTest, IntervalForRate) {
  EXPECT_EQ(TimerRate::intervalMs(0),   0);
  EXPECT_EQ(TimerRate::intervalMs(60),  16); // same as reaper_60fps
  EXPECT_EQ(TimerRate::intervalMs(90),  11);
  EXPECT_EQ(TimerRate::intervalMs(120), 8);
}

TEST(TimerRateTest, MedianIgnoresStalls) {
  EXPECT_EQ(TimerRate::medianIntervalMs({}), 0);
  EXPECT_EQ(TimerRate::medianIntervalMs({30.0, 29.8, 30.3, 60.1, 29.9}), 30);
  EXPECT_EQ(TimerRate::medianIntervalMs({16.0, 15.7, 81.6, 16.3, 16.1}), 16);
}

TEST(TimerRateTest, DefaultIsAlwaysOffered) {
  EXPECT_FALSE(TimerRate::choices().empty());
  EXPECT_TRUE(TimerRate::isChoice(60));
  EXPECT_FALSE(TimerRate::isChoice(0)); // 0 is the default, not a rate
  EXPECT_FALSE(TimerRate::isChoice(1000));
}

TEST(TimerRateTest, DetectsForeignOverride) {
  EXPECT_TRUE(TimerRate::isForeignOverrideModule(
    "/Applications/REAPER/UserPlugins/reaper_60fps.dylib"));
  EXPECT_TRUE(TimerRate::isForeignOverrideModule(
    "C:\\REAPER\\UserPlugins\\REAPER_60FPS-x64.dll"));
  EXPECT_TRUE(TimerRate::isForeignOverrideModule("reaper_60fps.so"));
  EXPECT_FALSE(TimerRate::isForeignOverrideModule(
    "/Applications/REAPER/UserPlugins/reaper_nvkgui-aarch64.dylib"));
  EXPECT_FALSE(TimerRate::isForeignOverrideModule("/tmp/reaper_60fps/other.dylib"));
  EXPECT_FALSE(TimerRate::isForeignOverrideModule(""));
}
