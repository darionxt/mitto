#include "mitto/test/dom/shown_document.h"

#include <string>
#include <string_view>
#include <tuple>

#include "base/memory/weak_ptr.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/intersection_observer_controller.h"
#include "mitto/dom/window.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

ShownDocument::ShownDocument(std::u16string_view markup,
                             const StyledDocumentOptions& options)
    : document_(markup, options),
      handle_scope_(v8::Isolate::GetCurrent()),
      context_(v8::Context::New(v8::Isolate::GetCurrent())),
      timers_(v8::Isolate::GetCurrent(), context_),
      frames_(v8::Isolate::GetCurrent(), context_) {
  // No event loop runs its frames.
  frames_.DeferLifecycleUpdates();
  Window* const window = Window::Create();
  window->BindToContext(v8::Isolate::GetCurrent(), context_);
  window->SetTimers(&timers_);
  window->SetAnimationFrames(&frames_);
  window->SetDocument(&*document_);
  // A frame and its tasks enter the context by the window's wrapper, which a
  // Page's window has from its start. The handle scope keeps this one.
  const v8::Context::Scope context_scope(context_);
  std::ignore = window->ToV8(v8::Isolate::GetCurrent());
}

ShownDocument::~ShownDocument() {
  document_->DefaultView()->SetAnimationFrames(nullptr);
  document_->DefaultView()->SetTimers(nullptr);
}

void ShownDocument::RunFrame() {
  const base::WeakPtr<AnimationFrameController> controllers[] = {
      frames_.GetWeakPtr()};
  AnimationFrameController::UpdateLifecyclePhases(controllers);
  frames_.TakeUnshownChange();
  frames_.MarkPaintTiming();
  IntersectionObserverController::RunIntersectionObserverSteps(
      *document_->DefaultView());
  frames_.RunPostLifecycleSteps();
}

bool ShownDocument::IsLaidOut() const {
  return document_->DidFirstLayout();
}

void ShownDocument::SetStyle(std::u16string_view id,
                             std::u16string_view style) const {
  ById(id).SetAttributeWithoutValidation(u"style", std::u16string(style));
}

int ShownDocument::TopOf(std::u16string_view id) const {
  document_->UpdateStyleAndLayout();
  return To<LayoutBox>(ById(id).GetLayoutObject())
      ->PhysicalLocation()
      .top.ToInt();
}

}  // namespace mitto
