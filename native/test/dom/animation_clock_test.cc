// When a document's animation clock moves: with a frame's time, and from one
// task to the next by itself where it may.

#include "mitto/dom/animation/animation_clock.h"

#include "base/time/tick_clock.h"
#include "base/time/time.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

constexpr base::TimeDelta kFrame = AnimationClock::kApproximateFrameTime;

constexpr base::TimeTicks kStart = base::TimeTicks() + base::Seconds(10);

// A clock, and the one that it reads outside a frame.
class TestClock final : public base::TickClock {
 public:
  TestClock() { clock_.OverrideDynamicClockForTesting(this); }

  AnimationClock* operator->() { return &clock_; }
  void Advance(base::TimeDelta delta) { now_ += delta; }
  // How long it is since the first time of the clock.
  base::TimeDelta Elapsed() { return clock_.CurrentTime() - kStart; }

  // base::TickClock:
  base::TimeTicks NowTicks() const override { return now_; }

 private:
  base::TimeTicks now_ = kStart;
  AnimationClock clock_;
};

TEST(AnimationClockTest, HasNoTimeBeforeTheFirstFrame) {
  AnimationClock clock;
  EXPECT_TRUE(clock.CurrentTime().is_null());
}

TEST(AnimationClockTest, TakesTheTimeOfAFrameAndNeverGoesBack) {
  AnimationClock clock;
  const base::TimeTicks time = base::TimeTicks() + base::Seconds(1);
  clock.UpdateTime(time);
  EXPECT_TRUE(clock.CurrentTime() == time);
  clock.UpdateTime(time - base::Milliseconds(5));
  EXPECT_TRUE(clock.CurrentTime() == time);
  clock.UpdateTime(time + base::Milliseconds(5));
  EXPECT_TRUE(clock.CurrentTime() == time + base::Milliseconds(5));
}

TEST(AnimationClockTest, StandsStillUnlessItMayMove) {
  TestClock clock;
  clock.Advance(kFrame * 3);
  AnimationClock::NotifyTaskStart();
  EXPECT_TRUE(clock.Elapsed().is_zero());

  clock->SetAllowedToDynamicallyUpdateTime(true);
  EXPECT_TRUE(clock.Elapsed() == kFrame * 3);
}

TEST(AnimationClockTest, MovesByWholeFramesFromTaskToTask) {
  TestClock clock;
  clock->SetAllowedToDynamicallyUpdateTime(true);
  AnimationClock::NotifyTaskStart();
  clock.Advance(kFrame / 2);
  EXPECT_TRUE(clock.Elapsed().is_zero());

  // The task that read it goes on, and the time with it stands still.
  clock.Advance(kFrame * 4);
  EXPECT_TRUE(clock.Elapsed().is_zero());

  AnimationClock::NotifyTaskStart();
  EXPECT_TRUE(clock.Elapsed() == kFrame * 4);
}

}  // namespace

}  // namespace mitto
