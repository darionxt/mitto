// Copyright 2020 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/view_transition_run.h"

#include <stddef.h>
#include <stdlib.h>

#include <algorithm>
#include <utility>

#include "base/auto_reset.h"
#include "base/check.h"
#include "base/check_op.h"
#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/css_serialization.h"
#include "mitto/dom/animation/animation_time_delta.h"
#include "mitto/dom/animation/css_animation_data.h"
#include "mitto/dom/animation/document_animations.h"
#include "mitto/dom/animation/timing.h"
#include "mitto/dom/animation_frame_controller.h"
#include "mitto/dom/display_lock_context.h"
#include "mitto/dom/display_lock_document_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_view_transitions.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/style_invalidation.h"
#include "mitto/dom/style_version.h"
#include "mitto/dom/view_transition.h"
#include "mitto/dom/view_transition_type_set.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/adjust_for_absolute_zoom.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_animation_data.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace {

// How long the display keeps the old state of a document whose callback takes
// its time.
constexpr base::TimeDelta kRenderingPausedTimeout = base::Seconds(4);

// How long after the commit the display answers for a capture, about as in
// Chrome. A `setTimeout(0)` of the callback comes before it.
constexpr base::TimeDelta kCaptureRectsDelay = base::Milliseconds(2);

constexpr std::u16string_view kFadeOut = u"-ua-view-transition-fade-out";
constexpr std::u16string_view kFadeIn = u"-ua-view-transition-fade-in";
constexpr std::u16string_view kPlusLighter = u"-ua-mix-blend-mode-plus-lighter";
constexpr std::u16string_view kGroupPrefix = u"-ua-view-transition-group-anim-";

uint64_t NextId() {
  static uint64_t last_id = 0;
  return ++last_id;
}

// ViewTransitionStyleBuilder::AddRules().
void AddRule(std::u16string_view selector,
             std::u16string_view name,
             std::u16string_view declarations,
             std::u16string& sheet) {
  base::StrAppend(&sheet, {selector, u"("});
  SerializeIdentifier(name, sheet);
  base::StrAppend(&sheet, {u") { ", declarations, u" }\n"});
}

}  // namespace

ViewTransitionRun::NamedElement::NamedElement() = default;
ViewTransitionRun::NamedElement::NamedElement(const NamedElement&) = default;
ViewTransitionRun::NamedElement& ViewTransitionRun::NamedElement::operator=(
    const NamedElement&) = default;
ViewTransitionRun::NamedElement::~NamedElement() = default;

void ViewTransitionRun::NamedElement::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(target);
}

ViewTransitionRun::ViewTransitionRun(Element& element,
                                     v8::Local<v8::Function> update,
                                     const std::vector<std::u16string>& types,
                                     DocumentViewTransitions* transitions)
    : id_(NextId()),
      document_(&element.GetDocument()),
      scope_(document_->DocumentElement() == &element ? nullptr : &element),
      has_document_scope_(!scope_),
      transitions_(transitions),
      script_object_(bindings::MakeGarbageCollected<ViewTransition>(
          document_->ExecutionContextWindow(),
          *this,
          update)),
      types_(
          bindings::MakeGarbageCollected<ViewTransitionTypeSet>(this, types)) {
  if (Window* const window = document_->ExecutionContextWindow()) {
    context_callback_ = window->AddContextDestroyedCallback(base::BindOnce(
        [](const cppgc::WeakPersistent<ViewTransitionRun>& run) {
          if (run) {
            run->DidLoseContext();
          }
        },
        cppgc::WeakPersistent<ViewTransitionRun>(this)));
  }
}

ViewTransitionRun::~ViewTransitionRun() = default;

void ViewTransitionRun::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(scope_);
  visitor->Trace(transitions_);
  visitor->Trace(script_object_);
  visitor->Trace(types_);
  visitor->Trace(blocked_on_);
  visitor->Trace(blocking_);
  visitor->Trace(participants_);
  visitor->Trace(named_elements_);
  visitor->Trace(matched_elements_);
}

void ViewTransitionRun::Start(ViewTransitionRun* previously_active) {
  DidChangeActiveState();
  if (previously_active && previously_active->IsCallbackPending()) {
    previously_active->blocking_ = this;
    blocked_on_ = previously_active;
    return;
  }
  ProcessCurrentState();
}

void ViewTransitionRun::SkipTransition(ViewTransitionRejection rejection,
                                       ViewTransitionSkipReason reason) {
  if (IsTerminal(state_)) {
    return;
  }
  ResumeRendering();
  FinishStyles();
  if (transitions_) {
    transitions_->OnTransitionFinished(*this);
    // The callbacks of those that waited for this capture have run in there,
    // and may have skipped it already.
    if (IsTerminal(state_)) {
      return;
    }
  }
  script_object_->DidSkipTransition(rejection, reason);
  AdvanceTo(State::kAborted);
}

void ViewTransitionRun::DidLoseContext() {
  context_callback_.reset();
  SkipTransition(ViewTransitionRejection::kAbort,
                 ViewTransitionSkipReason::kContextDestroyed);
}

Element* ViewTransitionRun::Scope() const {
  return has_document_scope_ ? document_->DocumentElement() : scope_.Get();
}

bool ViewTransitionRun::MatchesTypes(
    const std::vector<std::u16string>& types) const {
  return !IsTerminal(state_) &&
         std::ranges::any_of(types, [this](const std::u16string& type) {
           return ViewTransitionTypeSet::IsValidType(type) && types_->Has(type);
         });
}

bool ViewTransitionRun::MatchesOnlyChild(PseudoId pseudo_id,
                                         std::u16string_view name) const {
  const NamedElement* const named = FindNamed(name);
  switch (pseudo_id) {
    case kPseudoIdViewTransitionGroup:
      return named && named_elements_.size() == 1;
    case kPseudoIdViewTransitionImagePair:
      // The groups that a group contains are not known here.
      return named;
    case kPseudoIdViewTransitionOld:
      return named && !named->has_new_image;
    case kPseudoIdViewTransitionNew:
      return named && !named->has_old_image;
    default:
      return false;
  }
}

std::vector<std::u16string> ViewTransitionRun::ClassesOf(
    std::u16string_view name) const {
  const NamedElement* const named = FindNamed(name);
  return named ? named->classes : std::vector<std::u16string>();
}

const ViewTransitionRun::NamedElement* ViewTransitionRun::FindNamed(
    std::u16string_view name) const {
  const auto index = name_indexes_.find(std::u16string(name));
  return index == name_indexes_.end() ? nullptr
                                      : &named_elements_[index->second];
}

void ViewTransitionRun::AddNamed(NamedElement named) {
  name_indexes_.emplace(named.name, named_elements_.size());
  named_elements_.push_back(std::move(named));
}

bool ViewTransitionRun::HasParticipant(const Element& element) const {
  return has_targets_ &&
         std::ranges::any_of(named_elements_,
                             [this, &element](const NamedElement& named) {
                               return named.target.Get() == &element &&
                                      document_->DocumentElement() != &element;
                             });
}

HeapValueVector<cppgc::Member<Element>>
ViewTransitionRun::TransitioningElements() const {
  HeapValueVector<cppgc::Member<Element>> elements;
  for (const NamedElement& named : named_elements_) {
    if (named.target && document_->DocumentElement() != named.target.Get()) {
      elements.push_back(named.target);
    }
  }
  return elements;
}

void ViewTransitionRun::RunStepsInFrame() {
  if (blocked_on_) {
    return;
  }
  // The display has answered by the next frame of the page around an element
  // whose transition it is.
  LetOldTargetsGo();
  const base::AutoReset<bool> in_frame(&in_frame_, true);
  if (RunsInFrame(state_)) {
    ProcessCurrentState();
  }
  if (IsTerminal(state_) || state_ == State::kPendingDone) {
    return;
  }
  // Blink skips one with such a style once the styles are up to date.
  if (HasIncompatibleStyle()) {
    SkipTransition(ViewTransitionRejection::kInvalidState,
                   ViewTransitionSkipReason::kIncompatibleStyle);
  } else if (!AreParticipantsUnchanged()) {
    SkipTransition(ViewTransitionRejection::kInvalidState,
                   ViewTransitionSkipReason::kPostPrePaintFailed);
  }
}

void ViewTransitionRun::WillCommitFrame() {
  may_begin_animations_ = true;
  Window* const window = document_->DefaultView();
  if (state_ != State::kCapturing || is_rendering_paused_ || !window) {
    return;
  }
  PauseRendering();
  capture_rects_due_ = base::TimeTicks::Now() + kCaptureRectsDelay;
  PostWindowTask(window, TaskType::kDOMManipulation,
                 base::BindOnce(
                     [](const cppgc::WeakPersistent<ViewTransitionRun>& run) {
                       if (run) {
                         run->transitions_->OnCaptureCommitted(*run);
                       }
                     },
                     cppgc::WeakPersistent<ViewTransitionRun>(this)));
  // LayerTreeHost::NotifyTransitionRequestsFinished(): a task for each.
  PostDelayedTaskInContext(
      window, TaskType::kInternalFrameLifecycleControl,
      base::BindOnce(
          [](const cppgc::WeakPersistent<ViewTransitionRun>& run) {
            if (run) {
              run->OnCaptureRectsReceived();
            }
          },
          cppgc::WeakPersistent<ViewTransitionRun>(this)),
      kCaptureRectsDelay);
}

void ViewTransitionRun::OnCaptureCommitted() {
  if (state_ == State::kCapturing && AdvanceTo(State::kCaptureCommitted)) {
    ProcessCurrentState();
  }
}

void ViewTransitionRun::OnCaptureRectsReceived() {
  has_capture_rects_ = true;
  LetOldTargetsGo();
  if (state_ == State::kWaitingForCaptureRects) {
    ProcessCurrentState();
  }
}

void ViewTransitionRun::NotifyDomCallbackFinished(bool success) {
  if (IsTerminal(state_)) {
    return;
  }
  CHECK(state_ == State::kDomCallbackRunning);
  AdvanceTo(State::kDomCallbackFinished);
  if (!success) {
    SkipTransition(ViewTransitionRejection::kAbort,
                   ViewTransitionSkipReason::kUserSkipped);
  }
  ProcessCurrentState();
}

void ViewTransitionRun::DidScheduleDomCallbackOfSkipped() {
  pending_dom_callback_ = true;
  if (transitions_) {
    transitions_->OnSkippedWithPendingCallback(*this);
  }
}

void ViewTransitionRun::DidInvokeDomCallback() {
  pending_dom_callback_ = false;
  if (transitions_) {
    transitions_->OnSkippedCallbackInvoked(*this);
  }
  if (ViewTransitionRun* const blocked = std::exchange(blocking_, nullptr)) {
    blocked->blocked_on_ = nullptr;
    blocked->ProcessCurrentState();
  }
}

void ViewTransitionRun::DidChangeTypes() {
  // Blink's set tells the document's transition alone.
  if (has_document_scope_ && !IsTerminal(state_)) {
    if (Element* const element = document_->DocumentElement()) {
      DidChangePseudoClassOf(*element,
                             CssPseudoType::kActiveViewTransitionType);
    }
  }
}

void ViewTransitionRun::DecrementWaitUntilPromises() {
  CHECK_GT(wait_until_promise_count_, 0);
  if (--wait_until_promise_count_ == 0) {
    RequestFrame();
  }
}

// static
void ViewTransitionRun::DidChangePseudoClassOf(Element& element,
                                               CssPseudoType type) {
  style_invalidation::DidChangeStyleOf(element);
  style_invalidation::DidChangePseudoClass(element, type);
}

void ViewTransitionRun::DidChangeActiveState() {
  if (Element* const element = Scope()) {
    DidChangePseudoClassOf(*element, CssPseudoType::kActiveViewTransition);
    if (types_->size()) {
      DidChangePseudoClassOf(*element,
                             CssPseudoType::kActiveViewTransitionType);
    }
  }
}

bool ViewTransitionRun::AdvanceTo(State state) {
  CHECK(!blocked_on_ || state == State::kAborted);
  const State old_state = std::exchange(state_, state);
  SaveRememberedSizeIfNeeded(old_state, state);
  if (IsTerminal(state)) {
    if (old_state != State::kInitial) {
      // Blink tells the document element, whose scope the transition is or not.
      if (Element* const element = document_->DocumentElement()) {
        DidChangePseudoClassOf(*element, CssPseudoType::kActiveViewTransition);
        if (types_->size()) {
          DidChangePseudoClassOf(*element,
                                 CssPseudoType::kActiveViewTransitionType);
        }
      }
    }
    if (const std::optional<uint64_t> callback =
            std::exchange(context_callback_, std::nullopt)) {
      if (Window* const window = document_->ExecutionContextWindow()) {
        window->RemoveContextDestroyedCallback(*callback);
      }
    }
  }
  if (RunsInFrame(state) != in_frame_) {
    if (!in_frame_) {
      RequestFrame();
    }
    return false;
  }
  return true;
}

void ViewTransitionRun::ProcessCurrentState() {
  CHECK(!blocked_on_ || state_ == State::kAborted);
  bool process_next_state = true;
  while (process_next_state) {
    process_next_state = false;
    switch (state_) {
      case State::kInitial:
        process_next_state = AdvanceTo(State::kCaptureTagDiscovery);
        break;

      case State::kCaptureTagDiscovery:
        if (IsUnsupportedCapture()) {
          SkipTransition(ViewTransitionRejection::kInvalidState,
                         ViewTransitionSkipReason::kUnsupportedCapture);
          break;
        }
        participants_ = FindViewTransitionParticipants(*document_, scope_);
        process_next_state = AdvanceTo(State::kCaptureRequestPending);
        break;

      case State::kCaptureRequestPending:
        if (!Capture()) {
          SkipTransition(ViewTransitionRejection::kInvalidState,
                         ViewTransitionSkipReason::kCaptureFailed);
          break;
        }
        process_next_state = AdvanceTo(State::kCapturing);
        break;

      case State::kCaptureCommitted:
        script_object_->InvokeDomChangeCallback();
        // The callback may have skipped the transition.
        if (!IsTerminal(state_)) {
          process_next_state = AdvanceTo(State::kDomCallbackRunning);
        }
        break;

      case State::kDomCallbackFinished:
        process_next_state = AdvanceTo(State::kWaitingForCaptureRects);
        break;

      case State::kWaitingForCaptureRects:
        if (!has_capture_rects_) {
          break;
        }
        if (!document_->DefaultView() ||
            !document_->DefaultView()->GetFrame()) {
          SkipTransition(ViewTransitionRejection::kAbort,
                         ViewTransitionSkipReason::kNoView);
          break;
        }
        process_next_state = AdvanceTo(State::kAnimateTagDiscovery);
        break;

      case State::kAnimateTagDiscovery:
        document_->UpdateStyleAndLayout();
        if (IsTerminal(state_) || IsUnsupportedCapture()) {
          SkipTransition(ViewTransitionRejection::kInvalidState,
                         ViewTransitionSkipReason::kUnsupportedCapture);
          break;
        }
        if (DidSnapshotRootChangeSize()) {
          SkipTransition(ViewTransitionRejection::kInvalidState,
                         ViewTransitionSkipReason::kSnapshotRootChangedSize);
          break;
        }
        participants_ = FindViewTransitionParticipants(*document_, scope_);
        process_next_state = AdvanceTo(State::kAnimateRequestPending);
        break;

      case State::kAnimateRequestPending:
        if (IsUnsupportedCapture() || !StartAnimations()) {
          SkipTransition(ViewTransitionRejection::kInvalidState,
                         ViewTransitionSkipReason::kStartFailed);
          break;
        }
        document_->UpdateStyleAndLayout();
        if (IsTerminal(state_)) {
          break;
        }
        if (!AreParticipantsUnchanged()) {
          SkipTransition(ViewTransitionRejection::kInvalidState,
                         ViewTransitionSkipReason::kPostPrePaintFailed);
          break;
        }
        // Those that the styles have now are there, whatever a script does
        // before the next frame, and begin with that.
        UpdateAnimations();
        ResumeRendering();
        process_next_state = AdvanceTo(State::kAnimating);
        script_object_->DidStartAnimating();
        break;

      case State::kAnimating:
        if (std::exchange(may_begin_animations_, false)) {
          BeginPendingAnimations();
        }
        if (is_first_animating_frame_) {
          is_first_animating_frame_ = false;
          // This frame ends nothing.
          HasActiveAnimations();
          RequestFrame();
          break;
        }
        if (HasActiveAnimations() || wait_until_promise_count_ > 0) {
          break;
        }
        PostWindowTask(
            document_->DefaultView(), TaskType::kMiscPlatformAPI,
            base::BindOnce(
                [](const cppgc::WeakPersistent<ViewTransitionRun>& run) {
                  if (run) {
                    run->ProcessCurrentState();
                  }
                },
                cppgc::WeakPersistent<ViewTransitionRun>(this)));
        process_next_state = AdvanceTo(State::kPendingDone);
        break;

      case State::kPendingDone:
        FinishStyles();
        transitions_->OnTransitionFinished(*this);
        script_object_->DidFinishAnimating();
        process_next_state = AdvanceTo(State::kFinished);
        break;

      case State::kCapturing:
      case State::kDomCallbackRunning:
        // Something tells of the end.
        break;
      case State::kFinished:
      case State::kAborted:
      case State::kTimedOut:
        break;
    }
  }
}

void ViewTransitionRun::RequestFrame() {
  if (Window* const window = document_->DefaultView()) {
    // LocalFrameView::ScheduleAnimation(). Each of Blink's frames lays out.
    window->RequestLayoutInFrame(base::BindOnce(
        [](const cppgc::WeakPersistent<Document>& document) {
          if (document) {
            document->UpdateStyleAndLayout();
          }
        },
        cppgc::WeakPersistent<Document>(document_.Get())));
  }
}

bool ViewTransitionRun::IsUnsupportedCapture() {
  if (has_document_scope_) {
    return false;
  }
  if (!scope_->IsConnected() || &scope_->GetDocument() != document_) {
    return true;
  }
  const auto warn = [this](std::string text) {
    if (Window* const window = document_->ExecutionContextWindow()) {
      window->AddConsoleMessage(ConsoleLevel::kWarning, std::move(text));
    }
  };
  const LayoutObject* const object = scope_->GetLayoutObject();
  if (!object || !object->ShouldApplyLayoutContainment()) {
    warn("Scoped view-transitions require layout containment.");
    return true;
  }
  if (object->Style().HasMask()) {
    warn("Scoped view-transitions do not currently support mask-image.");
    return true;
  }
  return false;
}

bool ViewTransitionRun::HasIncompatibleStyle() const {
  const ComputedStyle* const style =
      scope_ ? scope_->LastComputedStyle().get() : nullptr;
  if (!style) {
    return false;
  }
  const LayoutObject* const object = scope_->GetLayoutObject();
  return style->Display() == EDisplay::kContents ||
         style->Display() == EDisplay::kNone ||
         (object && !object->ShouldApplyLayoutContainment(*style));
}

// ViewTransitionStyleTracker::Capture().
bool ViewTransitionRun::Capture() {
  const ViewTransitionParticipants participants =
      std::exchange(participants_, {});
  if (!CanTakePart(*document_, participants)) {
    return false;
  }
  for (const ViewTransitionParticipant& participant : participants) {
    NamedElement named;
    named.name = NameOf(participant);
    named.classes = participant.classes;
    named.target = participant.element;
    named.has_old_image = true;
    AddNamed(std::move(named));
  }
  has_targets_ = true;
  snapshot_root_size_ = SnapshotRootSize();
  device_pixel_ratio_ = document_->DefaultView()->DevicePixelRatio();
  DidChangeParticipants(named_elements_);
  return true;
}

// ViewTransitionStyleTracker::Start().
bool ViewTransitionRun::StartAnimations() {
  const ViewTransitionParticipants participants =
      std::exchange(participants_, {});
  if (!CanTakePart(*document_, participants)) {
    return false;
  }
  for (const ViewTransitionParticipant& participant : participants) {
    const std::u16string name = NameOf(participant);
    if (!name_indexes_.contains(name)) {
      NamedElement added;
      added.name = name;
      AddNamed(std::move(added));
    }
    NamedElement& named = named_elements_[name_indexes_.at(name)];
    named.classes = participant.classes;
    named.target = participant.element;
    named.has_new_image = true;
  }
  has_targets_ = true;
  for (const NamedElement& named : named_elements_) {
    if (named.has_old_image && named.has_new_image) {
      group_animations_.insert(base::StrCat({kGroupPrefix, named.name}));
    }
  }
  // A frame that never had a box has no styles.
  if (StyleEngine* const engine = document_->GetStyleEngine()) {
    user_agent_rules_ = engine->UserAgentRulesOf(UserAgentSheet());
  }
  DidChangeParticipants(named_elements_);
  return true;
}

void ViewTransitionRun::FinishStyles() {
  // Those that took part have other styles from now on, and so has the scope,
  // also where nothing has been captured yet.
  const HeapValueVector<NamedElement> old_elements =
      std::exchange(named_elements_, {});
  name_indexes_.clear();
  has_targets_ = false;
  participants_ = {};
  user_agent_rules_ = nullptr;
  snapshot_root_size_.reset();
  DidChangeParticipants(old_elements);
}

bool ViewTransitionRun::AreParticipantsUnchanged() const {
  const Element* const scope = Scope();
  if (!scope) {
    return false;
  }
  const LayoutObject* const object = scope->GetLayoutObject();
  if (scope_) {
    if (!object || !object->ShouldApplyLayoutContainment()) {
      return false;
    }
  } else if (!DynamicTo<LayoutBox>(object)) {
    return std::ranges::none_of(named_elements_, [](const NamedElement& named) {
      return named.target != nullptr;
    });
  }
  if (!snapshot_root_size_) {
    return true;
  }
  if (device_pixel_ratio_ != document_->DefaultView()->DevicePixelRatio() ||
      DidSnapshotRootChangeSize()) {
    return false;
  }
  return std::ranges::all_of(named_elements_, [](const NamedElement& named) {
    if (!named.target) {
      return true;
    }
    const LayoutObject* const target = named.target->GetLayoutObject();
    const auto* const box = DynamicTo<LayoutBox>(target);
    return target && !(box && box->PhysicalFragmentCount() > 1);
  });
}

// GetSnapshotRootSize(): the viewport with its scroll bars.
std::optional<PhysicalSize> ViewTransitionRun::SnapshotRootSize() const {
  const StyleEngine* const engine = document_->GetStyleEngine();
  return engine ? std::optional(engine->InitialContainingBlockSize())
                : std::nullopt;
}

bool ViewTransitionRun::DidSnapshotRootChangeSize() const {
  const std::optional<PhysicalSize> size = SnapshotRootSize();
  return snapshot_root_size_ && size &&
         (abs(snapshot_root_size_->width.ToInt() - size->width.ToInt()) > 1 ||
          abs(snapshot_root_size_->height.ToInt() - size->height.ToInt()) > 1);
}

std::u16string ViewTransitionRun::NameOf(
    const ViewTransitionParticipant& participant) {
  if (!participant.name.empty()) {
    return participant.name;
  }
  // GenerateAutoName()
  if (token_.is_zero()) {
    token_ = base::Token::CreateRandom();
  }
  size_t index = 0;
  while (index < matched_elements_.size() &&
         matched_elements_[index] != participant.element) {
    ++index;
  }
  if (index == matched_elements_.size()) {
    matched_elements_.push_back(participant.element);
  }
  return base::StrCat({u"-ua-auto-", base::ASCIIToUTF16(token_.ToString()),
                       u"-", base::NumberToString16(index)});
}

// InvalidateStyleAndCompositing().
void ViewTransitionRun::DidChangeParticipants(
    const HeapValueVector<NamedElement>& elements) {
  if (Element* const scope = Scope()) {
    style_invalidation::DidChangeStyleOf(*scope);
  }
  for (const NamedElement& named : elements) {
    if (named.target) {
      style_invalidation::DidChangeStyleOf(*named.target);
    }
  }
  if (DisplayLockDocumentState* const locks =
          document_->GetDisplayLockDocumentState()) {
    locks->DidChangeViewTransitionElements();
  }
}

// ViewTransitionStyleBuilder::AddAnimations(): what of the sheet says how long
// the transition takes.
std::u16string ViewTransitionRun::UserAgentSheet() const {
  std::u16string sheet;
  for (const NamedElement& named : named_elements_) {
    if (!named.has_new_image) {
      AddRule(u"::view-transition-old", named.name,
              base::StrCat({u"animation-name: ", kFadeOut}), sheet);
      continue;
    }
    if (!named.has_old_image) {
      AddRule(u"::view-transition-new", named.name,
              base::StrCat({u"animation-name: ", kFadeIn}), sheet);
      continue;
    }
    AddRule(u"::view-transition-old", named.name,
            base::StrCat({u"animation-name: ", kFadeOut, u", ", kPlusLighter}),
            sheet);
    AddRule(u"::view-transition-new", named.name,
            base::StrCat({u"animation-name: ", kFadeIn, u", ", kPlusLighter}),
            sheet);
    AddRule(u"::view-transition-image-pair", named.name, u"isolation: isolate;",
            sheet);
    std::u16string animation(kGroupPrefix);
    SerializeIdentifier(named.name, animation, /*skip_start_checks=*/true);
    AddRule(u"::view-transition-group", named.name,
            base::StrCat({u"animation-name: ", animation,
                          u"; animation-timing-function: ease; "
                          u"animation-delay: 0s; animation-iteration-count: 1; "
                          u"animation-direction: normal;"}),
            sheet);
  }
  return sheet;
}

bool ViewTransitionRun::HasUserAgentKeyframes(
    const std::u16string& animation_name) const {
  return animation_name == kFadeOut || animation_name == kFadeIn ||
         animation_name == kPlusLighter ||
         group_animations_.contains(animation_name);
}

bool ViewTransitionRun::HasActiveAnimations() {
  const std::optional<base::TimeTicks> end = UpdateAnimations();
  if (end && *end <= document_->GetDocumentAnimations().CurrentTime()) {
    return false;
  }
  AwaitChange();
  if (std::ranges::any_of(animations_, [](const auto& entry) {
        return entry.second.is_pending;
      })) {
    RequestFrame();
  } else if (end) {
    AwaitEndOfAnimations(*end);
  }
  return true;
}

std::optional<base::TimeTicks> ViewTransitionRun::UpdateAnimations() {
  Element* const scope = Scope();
  StyleEngine* const engine = document_->GetStyleEngine();
  if (!scope || !engine) {
    return base::TimeTicks();
  }
  for (auto& [key, animation] : animations_) {
    animation.is_there = false;
  }
  std::optional<base::TimeTicks> end = base::TimeTicks();
  const auto add_end = [&end](std::optional<base::TimeTicks> other) {
    end = end && other ? std::optional(std::max(*end, *other)) : std::nullopt;
  };
  // What is in a pseudo-element: nothing where there is none.
  enum class Contents { kNone, kShown, kSkipped };
  // Of the one that is in `around`.
  const auto add = [&](PseudoId pseudo_id, std::u16string_view name,
                       Contents around) {
    if (around == Contents::kNone) {
      return Contents::kNone;
    }
    if (around == Contents::kSkipped) {
      // UpdateTransitionPseudoElements() goes no further than a display lock.
      // What is in there gets no style, but keeps the animations that it has.
      for (auto& [key, animation] : animations_) {
        if (std::get<0>(key) == pseudo_id && std::get<1>(key) == name) {
          animation.is_there = true;
          add_end(EndOf(animation));
        }
      }
      return Contents::kSkipped;
    }
    const ComputedStyle* const style =
        engine->EnsurePseudoElementStyle(*scope, pseudo_id, name);
    if (!style || style->Display() == EDisplay::kNone) {
      return Contents::kNone;
    }
    add_end(UpdateAnimationsOf(*style, *scope, pseudo_id, name));
    return style->ContentVisibility() == EContentVisibility::kHidden
               ? Contents::kSkipped
               : Contents::kShown;
  };
  const Contents groups =
      add(kPseudoIdViewTransition, /*name=*/{}, Contents::kShown);
  for (const NamedElement& named : named_elements_) {
    const Contents group =
        add(kPseudoIdViewTransitionGroup, named.name, groups);
    const Contents images =
        add(kPseudoIdViewTransitionImagePair, named.name, group);
    if (named.has_old_image) {
      add(kPseudoIdViewTransitionOld, named.name, images);
    }
    if (named.has_new_image) {
      add(kPseudoIdViewTransitionNew, named.name, images);
    }
  }
  absl::erase_if(animations_,
                 [](const auto& entry) { return !entry.second.is_there; });
  return end;
}

std::optional<base::TimeTicks> ViewTransitionRun::EndOf(
    const PseudoAnimation& animation) const {
  if (!animation.duration || (animation.held_since && !animation.is_pending)) {
    return std::nullopt;
  }
  const base::TimeTicks end = animation.begin + *animation.duration;
  return animation.held_since
             ? end + (document_->GetDocumentAnimations().CurrentTime() -
                      *animation.held_since)
             : end;
}

// PendingAnimations::NotifyCompositorAnimationStarted()
void ViewTransitionRun::BeginPendingAnimations() {
  const base::TimeTicks now = document_->GetDocumentAnimations().CurrentTime();
  for (auto& [key, animation] : animations_) {
    if (std::exchange(animation.is_pending, false)) {
      animation.begin +=
          now - *std::exchange(animation.held_since, std::nullopt);
    }
  }
}

std::optional<base::TimeTicks> ViewTransitionRun::UpdateAnimationsOf(
    const ComputedStyle& style,
    const Element& scope,
    PseudoId pseudo_id,
    std::u16string_view pseudo_name) {
  StyleEngine& engine = *document_->GetStyleEngine();
  const Node* const name_tree = engine.FindTreeRoot(
      StyleAnimationData::NameTree(style.Animations()), scope);
  const base::TimeTicks now = document_->GetDocumentAnimations().CurrentTime();
  const CssAnimationData data(style.Animations());
  std::vector<std::u16string> names;
  std::optional<base::TimeTicks> end = base::TimeTicks();
  for (size_t i = 0; i < data.Count(); ++i) {
    const std::optional<std::u16string> name = data.Name(i);
    if (!name) {
      continue;
    }
    const size_t name_index =
        static_cast<size_t>(std::ranges::count(names, *name));
    names.push_back(*name);
    const Node* const tree =
        data.HasStringForName(i) ? document_.Get() : name_tree;
    if (!HasUserAgentKeyframes(*name) &&
        !engine.FindKeyframesRule(scope, *name, tree).rule) {
      continue;
    }
    PseudoAnimation& animation =
        animations_
            .try_emplace(AnimationKey(pseudo_id, std::u16string(pseudo_name),
                                      *name, name_index),
                         PseudoAnimation{.begin = now,
                                         .held_since = now,
                                         .is_pending = true,
                                         .duration = std::nullopt,
                                         .is_there = true})
            .first->second;
    animation.is_there = true;
    if (data.IsPaused(i)) {
      animation.is_pending = false;
      if (!animation.held_since) {
        animation.held_since = now;
      }
    } else if (animation.held_since) {
      animation.is_pending = true;
    }
    const AnimationTimeDelta duration =
        data.ConvertToTiming(i).Normalize().end_time;
    animation.duration.reset();
    if (!duration.is_inf() &&
        data.Timeline(i) == CssAnimationData::TimelineKind::kDocument) {
      animation.duration = base::Seconds(duration.InSecondsF());
    }
    const std::optional<base::TimeTicks> its_end = EndOf(animation);
    end = end && its_end ? std::optional(std::max(*end, *its_end))
                         : std::nullopt;
  }
  return end;
}

void ViewTransitionRun::AwaitEndOfAnimations(base::TimeTicks end) {
  Window* const window = document_->DefaultView();
  if (!window || (next_look_ && *next_look_ <= end)) {
    return;
  }
  next_look_ = end;
  PostDelayedTaskInContext(
      window, TaskType::kInternalFrameLifecycleControl,
      base::BindOnce(
          [](const cppgc::WeakPersistent<ViewTransitionRun>& run,
             base::TimeTicks end) {
            // Another look may have come in its place.
            if (!run || run->next_look_ != end) {
              return;
            }
            run->next_look_.reset();
            if (run->state_ == State::kAnimating) {
              run->RequestFrame();
            }
          },
          cppgc::WeakPersistent<ViewTransitionRun>(this), end),
      // The time of the frame, by which it ends, may be behind.
      std::max(end - base::TimeTicks::Now(), base::TimeDelta()));
}

void ViewTransitionRun::AwaitChange() {
  if (awaits_change_) {
    return;
  }
  awaits_change_ = true;
  RunAtNextStyleChange(base::BindOnce(
      [](const cppgc::WeakPersistent<ViewTransitionRun>& run) {
        if (run && run->state_ == State::kAnimating) {
          run->awaits_change_ = false;
          run->RequestFrame();
        }
      },
      cppgc::WeakPersistent<ViewTransitionRun>(this)));
}

void ViewTransitionRun::PauseRendering() {
  Window* const window = document_->DefaultView();
  CHECK(!is_rendering_paused_);
  is_rendering_paused_ = true;
  if (AnimationFrameController* const frames = window->GetAnimationFrames();
      frames && has_document_scope_) {
    frames->SetThrottledForViewTransition(true);
  }
  PostDelayedTaskInContext(
      window, TaskType::kInternalFrameLifecycleControl,
      base::BindOnce(
          [](const cppgc::WeakPersistent<ViewTransitionRun>& run) {
            if (run) {
              run->OnRenderingPausedTimeout();
            }
          },
          cppgc::WeakPersistent<ViewTransitionRun>(this)),
      kRenderingPausedTimeout);
}

void ViewTransitionRun::LetOldTargetsGo() {
  if (!is_rendering_paused_ || !has_targets_) {
    return;
  }
  for (NamedElement& named : named_elements_) {
    if (named.target) {
      style_invalidation::DidChangeStyleOf(*named.target);
      named.target = nullptr;
    }
  }
  has_targets_ = false;
  if (DisplayLockDocumentState* const locks =
          document_->GetDisplayLockDocumentState()) {
    locks->DidChangeViewTransitionElements();
  }
}

void ViewTransitionRun::ResumeRendering() {
  if (!is_rendering_paused_) {
    return;
  }
  is_rendering_paused_ = false;
  const Window* const window = document_->DefaultView();
  if (AnimationFrameController* const frames =
          window ? window->GetAnimationFrames() : nullptr;
      frames && has_document_scope_) {
    frames->SetThrottledForViewTransition(false);
  }
}

void ViewTransitionRun::OnRenderingPausedTimeout() {
  if (!is_rendering_paused_) {
    return;
  }
  ResumeRendering();
  SkipTransition(ViewTransitionRejection::kTimeout,
                 ViewTransitionSkipReason::kTimeout);
  AdvanceTo(State::kTimedOut);
}

void ViewTransitionRun::SaveRememberedSizeIfNeeded(State old_state,
                                                   State new_state) {
  const bool needs_containment =
      NeedsContainmentForDurationOfCapture(new_state);
  if (!scope_ ||
      NeedsContainmentForDurationOfCapture(old_state) == needs_containment) {
    return;
  }
  DisplayLockDocumentState& locks = document_->EnsureDisplayLockDocumentState();
  const ComputedStyle* const style = scope_->LastComputedStyle().get();
  if (needs_containment) {
    // Element::ProcessContainIntrinsicSizeChanges(), which runs with a new
    // style only once the document has something that may skip its contents.
    locks.ObserveForIntrinsicSize(*scope_);
  } else if (!style || (!style->ContainIntrinsicInlineSize().HasAuto() &&
                        !style->ContainIntrinsicBlockSize().HasAuto())) {
    locks.UnobserveForIntrinsicSize(*scope_);
  }
  if (style && needs_containment) {
    if (const auto* const box =
            DynamicTo<LayoutBox>(scope_->GetLayoutObject())) {
      const PhysicalRect content = PhysicalContentBoxRect(*box);
      const LayoutUnit width =
          AdjustForAbsoluteZoom::AdjustLayoutUnit(content.Width(), *style);
      const LayoutUnit height =
          AdjustForAbsoluteZoom::AdjustLayoutUnit(content.Height(), *style);
      const bool is_horizontal = style->IsHorizontalWritingMode();
      scope_->EnsureDisplayLockContext().SetLastRememberedSizes(
          is_horizontal ? width : height, is_horizontal ? height : width);
    }
  } else if (DisplayLockContext* const context =
                 scope_->GetDisplayLockContext();
             style && context) {
    if (!style->ContainIntrinsicInlineSize().HasAuto()) {
      context->ForgetInlineSize();
    }
    if (!style->ContainIntrinsicBlockSize().HasAuto()) {
      context->ForgetBlockSize();
    }
  }
  style_invalidation::DidChangeStyleOf(*scope_);
}

}  // namespace mitto
