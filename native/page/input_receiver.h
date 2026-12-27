// What the main thread does with what a caller types: each step of an
// InputPlayer goes to the widget of its window, and the Session hears how each
// call went, once.

#ifndef MITTO_PAGE_INPUT_RECEIVER_H_
#define MITTO_PAGE_INPUT_RECEIVER_H_

#include <stdint.h>

#include <set>
#include <string>

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/single_thread_task_runner.h"
#include "mitto/input_messages.h"
#include "mitto/page/input_player.h"

namespace mitto {

class Element;
class FrameWidget;
class InputQueue;
class PageWindow;
class ScriptRunner;

class InputReceiver {
 public:
  using Answer = base::RepeatingCallback<void(InputAnswer answer)>;

  // `runner` and `queue` outlive this. The steps come in tasks of `input`, each
  // out of the queue, which holds those behind it.
  InputReceiver(ScriptRunner& runner,
                InputQueue& queue,
                scoped_refptr<base::SingleThreadTaskRunner> input,
                Answer answer);
  InputReceiver(const InputReceiver&) = delete;
  InputReceiver& operator=(const InputReceiver&) = delete;
  ~InputReceiver();

  // Takes `step`, in a task of its own.
  void Take(InputStep step);

  // The text of the Page's clipboard, in UTF-8.
  const std::string& clipboard() const { return clipboard_; }

 private:
  // The first element of the window's document that `selector` matches, or null
  // once the call has failed, as there is none.
  Element* FindElement(uint64_t call,
                       PageWindow& window,
                       const std::string& selector);
  // The end of a call that a kFocus has no element for.
  void NeedFocus(uint64_t call,
                 PageWindow& window,
                 const std::string& selector);
  // Answers with the place, or ends a call that has none in the viewport.
  void NeedPlace(uint64_t call,
                 PageWindow& window,
                 const InputStep::NeedPlace& place);
  // What waits for the next frame of `window` is about to go out, before other
  // input. Lets the turns of the wheel behind that join it, and the moves too
  // unless `joins_moves` is false, as before an event of the mouse itself.
  void JoinWaitingInput(uint64_t window, FrameWidget& widget, bool joins_moves);
  // The pointerrawupdate events of `window`, in a task behind the steps that
  // have already come, so that one of them stands for all their moves.
  void PostRawUpdates(uint64_t window);
  void DispatchRawUpdates(uint64_t window);
  // The end of a call that has not failed, once the moves of the mouse that
  // wait for the next frame of `window` have reached the page.
  void EndCall(uint64_t call, PageWindow& window);
  // The call has failed, so that nothing more of it reaches a page.
  void Fail(uint64_t call, PageInputOutcome outcome, std::string why);
  void Settle(uint64_t call, PageInputOutcome outcome, std::string why);

  const raw_ref<ScriptRunner> runner_;
  const raw_ref<InputQueue> queue_;
  const scoped_refptr<base::SingleThreadTaskRunner> input_;
  const Answer answer_;
  // The calls that have failed and whose End hasn't come.
  std::set<uint64_t> failed_;
  // The windows that a task of PostRawUpdates() waits for.
  std::set<uint64_t> raw_updates_posted_;
  std::string clipboard_;
  base::WeakPtrFactory<InputReceiver> weak_factory_{this};
};

}  // namespace mitto

#endif  // MITTO_PAGE_INPUT_RECEIVER_H_
