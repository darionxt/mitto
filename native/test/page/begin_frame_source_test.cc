// When rendering starves, and what a frame comes before by then, on a clock
// that only the tests move. What a page sees of it is
// tests/test_page_content_visibility_auto.py's.

#include "mitto/page/begin_frame_source.h"

#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/location.h"
#include "base/message_loop/message_pump.h"
#include "base/message_loop/message_pump_type.h"
#include "base/run_loop.h"
#include "base/task/sequence_manager/sequence_manager.h"
#include "base/task/sequence_manager/task_queue.h"
#include "base/time/time.h"
#include "base/time/time_override.h"
#include "mitto/page/idle_helper.h"
#include "mitto/test/unit_test.h"

namespace mitto {
namespace {

using base::sequence_manager::QueueName;
using base::sequence_manager::SequenceManager;
using base::sequence_manager::TaskQueue;

// The priorities of a PageScheduler's queues that matter here, highest first.
enum class Priority : TaskQueue::QueuePriority {
  kControl = 0,
  kStarvedRendering = 1,
  kNormal = 2,
  kIdle = 3,
  kCount = 4,
};

// Longer than a frame takes to come once it is asked for: a vsync's period at
// 60 hertz and the frame's own latency.
constexpr base::TimeDelta kLongerThanAFrameTakes = base::Milliseconds(20);

// What base::TimeTicks::Now() gives while a MainThread lives.
base::TimeTicks g_now;

// The queues of a main thread and the source of its frames.
class MainThread {
 public:
  MainThread() {
    manager_->SetDefaultTaskQueue(tasks_.get());
    manager_->BindToMessagePump(
        base::MessagePump::Create(base::MessagePumpType::DEFAULT));
    idle_helper_ = std::make_unique<IdleHelper>(
        manager_.get(), control_->task_runner(), idle_.get());
    frames_ = std::make_unique<BeginFrameSource>(
        manager_.get(), compositor_.get(),
        BeginFrameSource::Priorities{
            .normal = static_cast<TaskQueue::QueuePriority>(Priority::kNormal),
            .starved = static_cast<TaskQueue::QueuePriority>(
                Priority::kStarvedRendering)},
        idle_helper_.get(), base::DoNothing());
  }
  MainThread(const MainThread&) = delete;
  MainThread& operator=(const MainThread&) = delete;
  ~MainThread() {
    frames_.reset();
    idle_helper_.reset();
  }

  bool RenderingStarves() const {
    return compositor_->GetQueuePriority() ==
           static_cast<TaskQueue::QueuePriority>(Priority::kStarvedRendering);
  }

  // Runs a task that takes `duration`.
  void RunTask(base::TimeDelta duration) {
    tasks_->task_runner()->PostTask(
        FROM_HERE,
        base::BindOnce([](base::TimeDelta passed) { g_now += passed; },
                       duration));
    base::RunLoop().RunUntilIdle();
  }

  // Asks for a frame, posts a task, and returns the order in which they run
  // once the frame has come too.
  std::string RunFrameAndTask() {
    std::string order;
    frames_->RequestBeginFrame(base::BindOnce(
        [](std::string* ran, base::TimeTicks) { ran->append("frame "); },
        &order));
    tasks_->task_runner()->PostTask(
        FROM_HERE, base::BindOnce(
                       [](std::string* ran) { ran->append("task "); }, &order));
    g_now += kLongerThanAFrameTakes;
    base::RunLoop().RunUntilIdle();
    return order;
  }

 private:
  static std::unique_ptr<SequenceManager> CreateManager() {
    return base::sequence_manager::CreateUnboundSequenceManager(
        SequenceManager::Settings::Builder()
            .SetPrioritySettings(SequenceManager::PrioritySettings(
                Priority::kCount, Priority::kNormal))
            .Build());
  }

  TaskQueue::Handle CreateQueue(QueueName name, Priority priority) {
    TaskQueue::Handle queue = manager_->CreateTaskQueue(TaskQueue::Spec(name));
    queue->SetQueuePriority(priority);
    return queue;
  }

  // Stands still from here on, whatever the machine does.
  const base::subtle::ScopedTimeClockOverrides clock_{
      nullptr,
      [] {
        if (g_now.is_null()) {
          g_now = base::subtle::TimeTicksNowIgnoringOverride();
        }
        return g_now;
      },
      nullptr};
  const std::unique_ptr<SequenceManager> manager_ = CreateManager();
  const TaskQueue::Handle tasks_ =
      CreateQueue(QueueName::DEFAULT_TQ, Priority::kNormal);
  const TaskQueue::Handle compositor_ =
      CreateQueue(QueueName::COMPOSITOR_TQ, Priority::kNormal);
  const TaskQueue::Handle control_ =
      CreateQueue(QueueName::CONTROL_TQ, Priority::kControl);
  const TaskQueue::Handle idle_ =
      CreateQueue(QueueName::IDLE_TQ, Priority::kIdle);
  std::unique_ptr<IdleHelper> idle_helper_;
  std::unique_ptr<BeginFrameSource> frames_;
};

TEST(BeginFrameSourceTest, StarvesOnceATaskEndsLongAfterTheStartOrAFrame) {
  MainThread thread;
  EXPECT_FALSE(thread.RenderingStarves());
  thread.RunTask(base::Milliseconds(99));
  EXPECT_FALSE(thread.RenderingStarves());
  thread.RunTask(base::Milliseconds(1));
  EXPECT_TRUE(thread.RenderingStarves());

  thread.RunFrameAndTask();
  EXPECT_FALSE(thread.RenderingStarves());
  thread.RunTask(base::Milliseconds(99));
  EXPECT_FALSE(thread.RenderingStarves());
  thread.RunTask(base::Milliseconds(1));
  EXPECT_TRUE(thread.RenderingStarves());
}

TEST(BeginFrameSourceTest, TheFirstFrameWaitsItsTurnUnlessRenderingStarves) {
  {
    MainThread thread;
    EXPECT_EQ(thread.RunFrameAndTask(), "task frame ");
  }
  {
    MainThread thread;
    thread.RunTask(base::Milliseconds(100));
    EXPECT_EQ(thread.RunFrameAndTask(), "frame task ");
  }
}

}  // namespace
}  // namespace mitto
