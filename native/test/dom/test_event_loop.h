#ifndef MITTO_TEST_DOM_TEST_EVENT_LOOP_H_
#define MITTO_TEST_DOM_TEST_EVENT_LOOP_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/dom/event_loop.h"

namespace base {
class Location;
class SingleThreadTaskRunner;
}  // namespace base

namespace mitto {

class TestTaskRunner;

// The thread's event loop while a test runs, which keeps the tasks for the test
// to run and has no frames of its own. It goes before the document that its
// tasks refer to, so that a test makes it after that.
class TestEventLoop final : public EventLoop {
 public:
  TestEventLoop();
  TestEventLoop(const TestEventLoop&) = delete;
  TestEventLoop& operator=(const TestEventLoop&) = delete;
  ~TestEventLoop() override;

  // Runs the tasks that are due, and those that they post.
  void RunTasks();

  scoped_refptr<base::SingleThreadTaskRunner> TaskRunner(
      TaskType type) override;
  scoped_refptr<base::SingleThreadTaskRunner> TaskRunner(Queue queue) override;
  void PostIdleTask(const base::Location& from_here, IdleTask task) override;
  void RequestBeginFrame(BeginFrameCallback begin_frame) override;
  void DidHandleDiscreteInput() override;
  void SetRefreshRate(int refresh_rate) override;

 private:
  const scoped_refptr<TestTaskRunner> runner_;
};

}  // namespace mitto

#endif  // MITTO_TEST_DOM_TEST_EVENT_LOOP_H_
