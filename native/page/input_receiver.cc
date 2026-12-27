#include "mitto/page/input_receiver.h"

#include <algorithm>
#include <optional>
#include <utility>
#include <variant>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/scoped_refptr.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_rect.h"
#include "mitto/dom/dom_rect_list.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/frame_widget.h"
#include "mitto/dom/pending_user_input.h"
#include "mitto/dom/web_keyboard_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/web_mouse_wheel_event.h"
#include "mitto/dom/window.h"
#include "mitto/page/input_queue.h"
#include "mitto/page/page_frame.h"
#include "mitto/page/page_window.h"
#include "mitto/page/script_runner.h"
#include "mitto/page_messages.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

InputReceiver::InputReceiver(ScriptRunner& runner,
                             InputQueue& queue,
                             scoped_refptr<base::SingleThreadTaskRunner> input,
                             Answer answer)
    : runner_(runner),
      queue_(queue),
      input_(std::move(input)),
      answer_(std::move(answer)) {}

InputReceiver::~InputReceiver() = default;

void InputReceiver::Take(InputStep step) {
  if (const auto* const joined = std::get_if<InputStep::Joined>(&step.what)) {
    PageWindow* const window =
        joined->has_raw_update ? runner_->FindWindow(step.window) : nullptr;
    if (window) {
      window->frame().GetFrameWidget().QueueRawUpdatesBehindKey();
      PostRawUpdates(step.window);
    }
    return;
  }
  const auto* const mouse = std::get_if<InputStep::Mouse>(&step.what);
  const auto* const wheel = std::get_if<InputStep::Wheel>(&step.what);
  if (mouse || wheel || std::holds_alternative<WebKeyboardEvent>(step.what)) {
    PendingUserInput::OnDequeue(step.window);
  }
  if (failed_.contains(step.call)) {
    if (std::holds_alternative<InputStep::End>(step.what)) {
      failed_.erase(step.call);
    }
    return;
  }
  PageWindow* const window = runner_->FindWindow(step.window);
  if (!window && mouse && mouse->may_have_closed) {
    return;
  }
  if (!window) {
    if (runner_->HasClosed(step.window)) {
      Fail(step.call, PageInputOutcome::kWindowClosed,
           "Execution context was destroyed.");
    } else {
      failed_.insert(step.call);
      runner_->refuse().Run(base::StrCat({"an input in window ",
                                          base::NumberToString(step.window),
                                          ", which the Page never opened"}));
    }
    if (std::holds_alternative<InputStep::End>(step.what)) {
      failed_.erase(step.call);
    }
    return;
  }
  if (const auto* const key = std::get_if<WebKeyboardEvent>(&step.what)) {
    // The widget is the top-level frame's, whatever the event does to the
    // window, which lives until the task ends.
    FrameWidget& widget = window->frame().GetFrameWidget();
    JoinWaitingInput(step.window, widget, /*joins_moves=*/true);
    widget.HandleKeyboardEvent(*key);
    EventLoop::Get()->DidHandleDiscreteInput();
  } else if (mouse) {
    FrameWidget& widget = window->frame().GetFrameWidget();
    if (mouse->event.type != WebMouseEvent::Type::kMouseMove) {
      JoinWaitingInput(step.window, widget, /*joins_moves=*/false);
    }
    widget.HandleMouseEvent(mouse->event);
    if (mouse->comes_twice) {
      widget.HandleMouseEvent(mouse->event);
    }
    if (mouse->event.IsButton()) {
      EventLoop::Get()->DidHandleDiscreteInput();
    }
    PostRawUpdates(step.window);
  } else if (wheel) {
    window->frame().GetFrameWidget().HandleWheelEvent(wheel->event);
  } else if (auto* const set_clipboard =
                 std::get_if<InputStep::SetClipboard>(&step.what)) {
    clipboard_ = std::move(set_clipboard->text);
  } else if (const auto* const need_focus =
                 std::get_if<InputStep::NeedFocus>(&step.what)) {
    NeedFocus(step.call, *window, need_focus->selector);
  } else if (const auto* const need_place =
                 std::get_if<InputStep::NeedPlace>(&step.what)) {
    NeedPlace(step.call, *window, *need_place);
  } else if (auto* const refuse = std::get_if<InputStep::Refuse>(&step.what)) {
    Fail(step.call, refuse->outcome, std::move(refuse->why));
  } else if (std::holds_alternative<InputStep::End>(step.what)) {
    EndCall(step.call, *window);
  }
}

void InputReceiver::JoinWaitingInput(uint64_t window,
                                     FrameWidget& widget,
                                     bool joins_moves) {
  if (!widget.HasQueuedInput()) {
    return;
  }
  queue_->JoinInput(
      window,
      [&widget, joins_moves](
          const WebMouseEvent& event) -> std::optional<InputStep::Joined> {
        const bool had_raw_update = widget.HasRawUpdatesBehindKey();
        if (!joins_moves || !widget.JoinQueuedMoves(event)) {
          return std::nullopt;
        }
        return InputStep::Joined{.has_raw_update =
                                     !had_raw_update &&
                                     widget.HasRawUpdatesBehindKey()};
      },
      [&widget](const WebMouseWheelEvent& event) {
        return widget.JoinQueuedWheels(event);
      });
}

void InputReceiver::PostRawUpdates(uint64_t window) {
  PageWindow* const page_window = runner_->FindWindow(window);
  if (!page_window ||
      !page_window->frame().GetFrameWidget().HasQueuedRawUpdates() ||
      !raw_updates_posted_.insert(window).second) {
    return;
  }
  input_->PostTask(
      FROM_HERE,
      base::BindOnce(
          [](base::WeakPtr<InputReceiver> receiver, uint64_t window) {
            if (receiver) {
              receiver->runner_->RunTask(base::BindOnce(
                  &InputReceiver::DispatchRawUpdates, receiver, window));
            }
          },
          weak_factory_.GetWeakPtr(), window));
}

void InputReceiver::DispatchRawUpdates(uint64_t window) {
  raw_updates_posted_.erase(window);
  if (PageWindow* const page_window = runner_->FindWindow(window)) {
    page_window->frame().GetFrameWidget().DispatchRawUpdates();
  }
}

void InputReceiver::EndCall(uint64_t call, PageWindow& window) {
  window.frame().GetFrameWidget().CallWhenInputDispatched(base::BindOnce(
      [](base::WeakPtr<InputReceiver> receiver, uint64_t call,
         bool dispatched) {
        if (receiver) {
          receiver->Settle(
              call,
              dispatched ? PageInputOutcome::kPlayed
                         : PageInputOutcome::kWindowClosed,
              dispatched ? std::string() : "Execution context was destroyed.");
        }
      },
      weak_factory_.GetWeakPtr(), call));
}

Element* InputReceiver::FindElement(uint64_t call,
                                    PageWindow& window,
                                    const std::string& selector) {
  v8::Isolate* const isolate = runner_->isolate();
  const v8::TryCatch try_catch(isolate);
  bindings::ExceptionState exception_state(isolate);
  Element* const element =
      window.frame().DomWindow()->GetDocument().QuerySelector(
          base::UTF8ToUTF16(selector), exception_state);
  if (exception_state.HadException()) {
    Fail(call, PageInputOutcome::kBadSelector,
         base::StrCat({"'", selector, "' is not a valid selector"}));
    return nullptr;
  }
  if (!element) {
    Fail(call, PageInputOutcome::kNoElement,
         base::StrCat({"no element matches '", selector, "'"}));
  }
  return element;
}

void InputReceiver::NeedPlace(uint64_t call,
                              PageWindow& window,
                              const InputStep::NeedPlace& place) {
  // The moves before the call may change where the element is.
  window.frame().GetFrameWidget().DispatchRafAlignedInput();
  const v8::Context::Scope context_scope(window.frame().context());
  Element* const element = FindElement(call, window, place.selector);
  if (!element) {
    return;
  }
  // WebDriver's in-view center point.
  const DOMRect* const rect = element->GetClientRects()->Item(0);
  if (!rect) {
    Fail(call, PageInputOutcome::kOutsideViewport,
         base::StrCat(
             {"the element that matches '", place.selector, "' has no box"}));
    return;
  }
  const Window& dom_window = *window.frame().DomWindow();
  const auto middle = [](double start, double size, int32_t viewport) {
    return base::ClampFloor(
        (std::max(start, 0.0) +
         std::min(start + size, static_cast<double>(viewport))) /
        2);
  };
  const gfx::Point point =
      gfx::Point(middle(rect->X(), rect->Width(), dom_window.InnerWidth()),
                 middle(rect->Y(), rect->Height(), dom_window.InnerHeight())) +
      place.offset;
  if (!gfx::Rect(dom_window.InnerWidth(), dom_window.InnerHeight())
           .Contains(point)) {
    Fail(call, PageInputOutcome::kOutsideViewport,
         base::StrCat({"the place in the element that matches '",
                       place.selector, "' is outside the viewport"}));
    return;
  }
  answer_.Run({.call = call, .goes_on = true, .place = point});
}

void InputReceiver::NeedFocus(uint64_t call,
                              PageWindow& window,
                              const std::string& selector) {
  // The moves before the call may change the element and the focus.
  window.frame().GetFrameWidget().DispatchRafAlignedInput();
  const v8::Context::Scope context_scope(window.frame().context());
  Document& document = window.frame().DomWindow()->GetDocument();
  const Element* const element = FindElement(call, window, selector);
  if (!element) {
    return;
  }
  // The frame's owner while a frame under it has the focus.
  const Element* const focused = document.AdjustedFocusedElementIn(document);
  if (!focused || !element->IsShadowIncludingInclusiveAncestorOf(*focused)) {
    Fail(call, PageInputOutcome::kNeedsPointer,
         base::StrCat({"the element that matches '", selector,
                       "' doesn't have the focus"}));
    return;
  }
  answer_.Run({.call = call, .goes_on = true, .place = std::nullopt});
}

void InputReceiver::Fail(uint64_t call,
                         PageInputOutcome outcome,
                         std::string why) {
  failed_.insert(call);
  Settle(call, outcome, std::move(why));
  answer_.Run({.call = call, .goes_on = false, .place = std::nullopt});
}

void InputReceiver::Settle(uint64_t call,
                           PageInputOutcome outcome,
                           std::string why) {
  PageInputPlayed played;
  played.call = call;
  played.outcome = outcome;
  played.message = std::move(why);
  runner_->Settle(EncodeInputPlayed(played));
}

}  // namespace mitto
