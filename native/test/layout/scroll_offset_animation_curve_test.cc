#include "mitto/layout/scroll_offset_animation_curve.h"

#include <stddef.h>

#include "base/containers/span.h"
#include "base/numerics/safe_conversions.h"
#include "base/time/time.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {

namespace {

// Of Chrome without a window, whose frames the offsets below are of.
constexpr base::TimeDelta kFrameInterval = base::Microseconds(16666);

// Where Chrome 157 had a box at the start of each frame of a smooth scroll.
constexpr int kOver100[] = {0, 3, 20, 57, 76, 86, 92, 96, 98, 100, 100, 100};
constexpr int kOver1000[] = {0,   2,   10,  26,  53,   98,  171, 286, 419,
                             531, 615, 680, 732, 775,  810, 840, 866, 888,
                             907, 923, 937, 950, 960,  969, 976, 983, 988,
                             992, 995, 998, 999, 1000, 1000};

ScrollOffsetAnimationCurve MakeCurve(const gfx::PointF& start,
                                     const gfx::PointF& target) {
  ScrollOffsetAnimationCurve curve(target);
  curve.SetInitialValue(start);
  return curve;
}

void ExpectOffsets(base::span<const int> offsets) {
  const float distance = static_cast<float>(offsets.back());
  const ScrollOffsetAnimationCurve down =
      MakeCurve(gfx::PointF(), gfx::PointF(0, distance));
  const ScrollOffsetAnimationCurve left =
      MakeCurve(gfx::PointF(distance, 7), gfx::PointF(0, 7));
  for (size_t i = 0; i < offsets.size(); ++i) {
    const base::TimeDelta time = kFrameInterval * i;
    EXPECT_EQ(base::ClampRound(down.GetValue(time).y()), offsets[i]);
    EXPECT_EQ(down.GetValue(time).x(), 0.f);
    EXPECT_EQ(base::ClampRound(distance - left.GetValue(time).x()), offsets[i]);
    EXPECT_EQ(left.GetValue(time).y(), 7.f);
  }
}

TEST(ScrollOffsetAnimationCurveTest, OffsetsOfChrome) {
  ExpectOffsets(kOver100);
  ExpectOffsets(kOver1000);
}

// The square root of the longer way in pixels, in sixtieths of a second.
TEST(ScrollOffsetAnimationCurveTest, Duration) {
  const auto duration = [](float x, float y) {
    return MakeCurve(gfx::PointF(10, 10), gfx::PointF(10 + x, 10 + y))
        .Duration()
        .InMicroseconds();
  };
  EXPECT_EQ(duration(0, 0), 0);
  EXPECT_EQ(duration(0, 1), 16666);
  EXPECT_EQ(duration(0, 900), 500000);
  EXPECT_EQ(duration(-900, 300), 500000);
  // It takes no longer than this.
  EXPECT_EQ(duration(0, 8100), 1500000);
  EXPECT_EQ(duration(0, 30000), 1500000);
}

TEST(ScrollOffsetAnimationCurveTest, BeforeAndAfter) {
  const ScrollOffsetAnimationCurve curve =
      MakeCurve(gfx::PointF(5, 0), gfx::PointF(5, 100));
  EXPECT_TRUE(curve.GetValue(base::Milliseconds(-1)) == gfx::PointF(5, 0));
  EXPECT_TRUE(curve.GetValue(base::TimeDelta()) == gfx::PointF(5, 0));
  EXPECT_TRUE(curve.GetValue(curve.Duration()) == gfx::PointF(5, 100));
  EXPECT_TRUE(curve.GetValue(base::Seconds(9)) == gfx::PointF(5, 100));
  // One that has no start yet is at its end.
  EXPECT_TRUE(ScrollOffsetAnimationCurve(gfx::PointF(5, 100))
                  .GetValue(base::TimeDelta()) == gfx::PointF(5, 100));
}

// Of a key, however far it goes.
TEST(ScrollOffsetAnimationCurveTest, AKeysScrollTakesNineSixtieths) {
  for (const float distance : {1.f, 40.f, 5000.f}) {
    ScrollOffsetAnimationCurve curve(
        gfx::PointF(0, distance),
        ScrollOffsetAnimationCurve::ScrollType::kKeyboard);
    curve.SetInitialValue(gfx::PointF());
    EXPECT_EQ(curve.Duration().InMilliseconds(), 150);
    // `ease-in-out` is the same from both ends.
    EXPECT_EQ(base::ClampRound(curve.GetValue(base::Milliseconds(75)).y() * 2),
              base::ClampRound(distance));
    EXPECT_TRUE(curve.GetValue(base::Milliseconds(30)).y() < distance / 5);
    EXPECT_EQ(curve.GetValue(base::Milliseconds(150)).y(), distance);
  }
}

// As cc's UpdateTarget test has it: it goes on from where it is, without a
// jump, and is at the new target nine sixtieths later.
TEST(ScrollOffsetAnimationCurveTest, UpdateTarget) {
  ScrollOffsetAnimationCurve curve(
      gfx::PointF(0, 40), ScrollOffsetAnimationCurve::ScrollType::kKeyboard);
  curve.SetInitialValue(gfx::PointF());
  constexpr base::TimeDelta kTurn = base::Milliseconds(75);
  const float before = curve.GetValue(kTurn).y();
  curve.UpdateTarget(kTurn, gfx::PointF(0, 80));
  EXPECT_EQ(curve.GetValue(kTurn).y(), before);
  EXPECT_EQ(curve.Duration().InMilliseconds(), 225);
  // It is faster than one that starts at rest.
  EXPECT_TRUE(curve.GetValue(base::Milliseconds(90)).y() > before + 5);
  EXPECT_EQ(curve.GetValue(base::Milliseconds(225)).y(), 80.f);

  // The same target changes nothing.
  curve.UpdateTarget(base::Milliseconds(100), gfx::PointF(0, 80));
  EXPECT_EQ(curve.Duration().InMilliseconds(), 225);

  // One where it has come to ends it.
  const gfx::PointF place = curve.GetValue(base::Milliseconds(120));
  curve.UpdateTarget(base::Milliseconds(120), place);
  EXPECT_EQ(curve.Duration().InMilliseconds(), 120);
  EXPECT_TRUE(curve.GetValue(base::Milliseconds(200)) == place);
}

ScrollOffsetAnimationCurve MakeWheelCurve(float distance,
                                          base::TimeDelta delayed_by = {}) {
  ScrollOffsetAnimationCurve curve(
      gfx::PointF(0, distance),
      ScrollOffsetAnimationCurve::ScrollType::kMouseWheel);
  curve.SetInitialValue(gfx::PointF(), delayed_by);
  return curve;
}

// The further it goes the less it takes, as cc's InverseDelta test has it.
TEST(ScrollOffsetAnimationCurveTest, AWheelsScrollIsFasterTheFurtherItGoes) {
  const auto duration = [](float distance) {
    return MakeWheelCurve(distance).Duration().InMilliseconds();
  };
  EXPECT_EQ(duration(1), 200);
  EXPECT_EQ(duration(120), 200);
  EXPECT_EQ(duration(-200), 177);
  EXPECT_EQ(duration(480), 100);
  EXPECT_EQ(duration(5000), 100);
}

// How long the notch waited is taken off its scroll.
TEST(ScrollOffsetAnimationCurveTest, AWheelsScrollMakesUpForItsDelay) {
  EXPECT_EQ(
      MakeWheelCurve(100, base::Milliseconds(20)).Duration().InMilliseconds(),
      180);
  EXPECT_EQ(MakeWheelCurve(100, base::Seconds(1)).Duration().InMilliseconds(),
            0);
}

}  // namespace

}  // namespace mitto
