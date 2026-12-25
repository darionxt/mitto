// The tasks that wait for the end of a microtask checkpoint, which each
// isolate's PerIsolateData keeps: isolates come and go with the workers of a
// Page, and one may get the address of another that went before it.

#include "mitto/bindings/per_isolate_data.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/test/dom/dom_test_helpers.h"
#include "mitto/test/unit_test.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"

namespace mitto {

namespace {

using Count = base::RefCountedData<int>;

// Adds one to `count` at the end of the current isolate's next checkpoint.
void EnqueueCounting(scoped_refptr<Count> count) {
  bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
      ->EnqueueEndOfMicrotaskCheckpointTask(base::BindOnce(
          [](scoped_refptr<Count> count) { ++count->data; }, std::move(count)));
}

void PerformCheckpoint() {
  v8::MicrotasksScope::PerformCheckpoint(v8::Isolate::GetCurrent());
}

}  // namespace

TEST(PerIsolateDataTest, RunsATaskOnceAtTheEndOfTheNextCheckpoint) {
  const TestIsolate isolate;
  const auto count = base::MakeRefCounted<Count>(0);

  EnqueueCounting(count);
  EXPECT_EQ(0, count->data);
  PerformCheckpoint();
  EXPECT_EQ(1, count->data);
  PerformCheckpoint();
  EXPECT_EQ(1, count->data);
}

TEST(PerIsolateDataTest, ATaskQueuedByATaskWaitsForTheNextCheckpoint) {
  const TestIsolate isolate;
  const auto count = base::MakeRefCounted<Count>(0);

  bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
      ->EnqueueEndOfMicrotaskCheckpointTask(
          base::BindOnce(&EnqueueCounting, count));
  PerformCheckpoint();
  EXPECT_EQ(0, count->data);
  PerformCheckpoint();
  EXPECT_EQ(1, count->data);
}

TEST(PerIsolateDataTest, EachOfManyIsolatesInTurnRunsItsTasks) {
  for (int i = 0; i < 12; ++i) {
    const TestIsolate isolate;
    const auto count = base::MakeRefCounted<Count>(0);
    EnqueueCounting(count);
    PerformCheckpoint();
    EXPECT_EQ(1, count->data) << "in isolate " << i;
  }
}

TEST(PerIsolateDataTest, TasksThatNoCheckpointRanGoWithTheirIsolate) {
  const auto count = base::MakeRefCounted<Count>(0);
  {
    const TestIsolate isolate;
    EnqueueCounting(count);
    EXPECT_FALSE(count->HasOneRef());
  }
  EXPECT_TRUE(count->HasOneRef());
  EXPECT_EQ(0, count->data);

  const TestIsolate next;
  PerformCheckpoint();
  EXPECT_EQ(0, count->data);
}

}  // namespace mitto
