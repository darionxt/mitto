// What PendingUserInput says of the events that wait, as some of them join one
// before them.

#include "mitto/dom/pending_user_input.h"

#include <stdint.h>

#include <vector>

#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {

namespace {

constexpr uint64_t kWindow = 739;

void EnqueueMouse(float x, bool is_continuous) {
  PendingUserInput::OnEnqueue(
      kWindow, {.attribution = PendingUserInput::Attribution::kTargetedFrame,
                .is_continuous = is_continuous,
                .position = gfx::PointF(x, 0)});
}

void EnqueueKey() {
  PendingUserInput::OnEnqueue(
      kWindow, {.attribution = PendingUserInput::Attribution::kFocusedFrame});
}

std::vector<float> Places(bool include_continuous) {
  std::vector<float> places;
  for (const gfx::PointF& position :
       PendingUserInput::Positions(kWindow, include_continuous)) {
    places.push_back(position.x());
  }
  return places;
}

}  // namespace

TEST(PendingUserInput, ThoseThatJoinGoOut) {
  EnqueueMouse(1, /*is_continuous=*/true);
  EnqueueKey();
  EnqueueMouse(2, /*is_continuous=*/true);
  EnqueueMouse(3, /*is_continuous=*/true);
  EnqueueMouse(4, /*is_continuous=*/false);
  EnqueueKey();

  PendingUserInput::OnJoin(kWindow, {});
  EXPECT_TRUE(Places(true) == std::vector<float>({1, 2, 3, 4}));
  PendingUserInput::OnJoin(kWindow, {0, 3});
  EXPECT_TRUE(Places(true) == std::vector<float>({2, 4}));
  EXPECT_TRUE(Places(false) == std::vector<float>({4}));
  PendingUserInput::OnJoin(kWindow, {1, 2});
  EXPECT_TRUE(Places(true).empty());

  // The keys keep their order and their count.
  EXPECT_TRUE(PendingUserInput::HasKey(kWindow));
  PendingUserInput::OnDequeue(kWindow);
  EXPECT_TRUE(PendingUserInput::HasKey(kWindow));
  PendingUserInput::OnDequeue(kWindow);
  EXPECT_FALSE(PendingUserInput::HasKey(kWindow));
}

}  // namespace mitto
