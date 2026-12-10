#include "mitto/dom/window_tasks.h"

#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/task/single_thread_task_runner.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

WindowTasks::WindowTasks(v8::Isolate* isolate, v8::Local<v8::Context> context)
    : isolate_(isolate), context_(isolate, context) {}

WindowTasks::~WindowTasks() = default;

void WindowTasks::PostTask(TaskType type,
                           base::OnceClosure task,
                           const base::Location& from_here) {
  // The Page program makes the event loop before any window.
  EventLoop* const event_loop = EventLoop::Get();
  CHECK(event_loop);
  event_loop->TaskRunner(type)->PostTask(
      from_here, base::BindOnce(&WindowTasks::Run, weak_factory_.GetWeakPtr(),
                                type, /*delayed=*/false, std::move(task)));
}

void WindowTasks::PostDelayedTask(TaskType type,
                                  base::OnceClosure task,
                                  base::TimeDelta delay,
                                  const base::Location& from_here) {
  EventLoop* const event_loop = EventLoop::Get();
  CHECK(event_loop);
  event_loop->TaskRunner(type)->PostDelayedTask(
      from_here,
      base::BindOnce(&WindowTasks::Run, weak_factory_.GetWeakPtr(), type,
                     /*delayed=*/delay.is_positive(), std::move(task)),
      delay);
}

void WindowTasks::Freeze(ExecutionContext& window) {
  frozen_ = &window;
}

void WindowTasks::Resume() {
  frozen_.Clear();
}

void WindowTasks::Run(TaskType type, bool delayed, base::OnceClosure task) {
  // The frame's lifecycle control runs on a queue that FrameScheduler does
  // not freeze, as UnpausableTaskQueueTraits() can be frozen no more than
  // paused.
  ExecutionContext* const frozen = frozen_.Get();
  if (frozen && type != TaskType::kInternalFrameLifecycleControl) {
    frozen->HoldTaskOf(
        EventLoop::Get()->TaskRunner(type),
        base::BindOnce(&WindowTasks::Run, weak_factory_.GetWeakPtr(), type,
                       delayed, std::move(task)),
        delayed);
    return;
  }
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_.Get(isolate_));
  std::move(task).Run();
}

}  // namespace mitto
