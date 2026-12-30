#include "mitto/test/dom/test_event_loop.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "base/functional/callback.h"
#include "base/location.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"

namespace mitto {

class TestTaskRunner final : public base::SingleThreadTaskRunner {
 public:
  TestTaskRunner() = default;

  bool PostDelayedTask(const base::Location& from_here,
                       base::OnceClosure task,
                       base::TimeDelta delay) override {
    tasks_.emplace_back(base::TimeTicks::Now() + delay, std::move(task));
    return true;
  }
  bool PostNonNestableDelayedTask(const base::Location& from_here,
                                  base::OnceClosure task,
                                  base::TimeDelta delay) override {
    return PostDelayedTask(from_here, std::move(task), delay);
  }
  bool RunsTasksInCurrentSequence() const override { return true; }

  void RunTasks() {
    for (;;) {
      const auto due = std::ranges::find_if(tasks_, [](const auto& task) {
        return task.first <= base::TimeTicks::Now();
      });
      if (due == tasks_.end()) {
        return;
      }
      base::OnceClosure task = std::move(due->second);
      tasks_.erase(due);
      std::move(task).Run();
    }
  }

 private:
  ~TestTaskRunner() override = default;

  std::vector<std::pair<base::TimeTicks, base::OnceClosure>> tasks_;
};

TestEventLoop::TestEventLoop()
    : runner_(base::MakeRefCounted<TestTaskRunner>()) {
  Set(this);
}

TestEventLoop::~TestEventLoop() {
  Set(nullptr);
}

void TestEventLoop::RunTasks() {
  runner_->RunTasks();
}

scoped_refptr<base::SingleThreadTaskRunner> TestEventLoop::TaskRunner(
    TaskType type) {
  return runner_;
}

scoped_refptr<base::SingleThreadTaskRunner> TestEventLoop::TaskRunner(
    Queue queue) {
  return runner_;
}

void TestEventLoop::PostIdleTask(const base::Location& from_here,
                                 IdleTask task) {
  NOTREACHED();
}

void TestEventLoop::RequestBeginFrame(BeginFrameCallback begin_frame) {}

void TestEventLoop::DidHandleDiscreteInput() {}

void TestEventLoop::SetRefreshRate(int refresh_rate) {}

}  // namespace mitto
