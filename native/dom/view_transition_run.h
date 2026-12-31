// Copyright 2020 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// One view transition within a document, from startViewTransition() to its end:
// Blink's ViewTransition, whose name the class of the interface has here, with
// what counts here of its ViewTransitionStyleTracker. A Page paints nothing, so
// that the captures are done as soon as they are asked for, and the
// pseudo-elements that would show them have styles alone, which say how long
// the transition animates.
//
// Upstream: third_party/blink/renderer/core/view_transition/view_transition.cc
// Upstream: third_party/blink/renderer/core/view_transition/view_transition.h
// Upstream: third_party/blink/renderer/core/view_transition/view_transition_style_builder.cc
// Upstream: third_party/blink/renderer/core/view_transition/view_transition_style_tracker.cc

#ifndef MITTO_DOM_VIEW_TRANSITION_RUN_H_
#define MITTO_DOM_VIEW_TRANSITION_RUN_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/time/time.h"
#include "base/token.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/view_transition_names.h"
#include "mitto/dom/view_transition_skip_reason.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/rule_set.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"

namespace cppgc {
class Visitor;
}  // namespace cppgc

namespace mitto {

class ComputedStyle;
enum class CssPseudoType : uint8_t;
class Document;
class DocumentViewTransitions;
class Element;
class ViewTransition;
class ViewTransitionTypeSet;

class ViewTransitionRun final
    : public cppgc::GarbageCollected<ViewTransitionRun> {
 public:
  // Of `element`, the document's if that is the document element. `update` is
  // empty for no callback. `transitions` is null for one that is skipped at
  // once.
  ViewTransitionRun(Element& element,
                    v8::Local<v8::Function> update,
                    const std::vector<std::u16string>& types,
                    DocumentViewTransitions* transitions);
  ViewTransitionRun(const ViewTransitionRun&) = delete;
  ViewTransitionRun& operator=(const ViewTransitionRun&) = delete;
  ~ViewTransitionRun();

  void Trace(cppgc::Visitor* visitor) const;

  // The end of Blink's constructor. The transition waits until the callback of
  // `previously_active` has run, if that is not null and has yet to run its.
  void Start(ViewTransitionRun* previously_active);

  void SkipTransition(ViewTransitionRejection rejection,
                      ViewTransitionSkipReason reason);
  ViewTransition& GetScriptObject() const { return *script_object_; }
  ViewTransitionTypeSet& Types() const { return *types_; }
  // The element whose transition it is, or null for a document that has lost
  // its document element.
  Element* Scope() const;
  bool HasDocumentScope() const { return has_document_scope_; }
  // By which the callbacks of those that are captured together run in the order
  // in which they were made.
  uint64_t Id() const { return id_; }
  bool IsDone() const { return IsTerminal(state_); }
  bool IsCapturing() const { return state_ == State::kCapturing; }
  // PendingDomCallback(): it is skipped, and its callback has yet to run.
  bool IsCallbackPending() const { return pending_dom_callback_; }

  // What the styles ask for.
  //
  // Whether `:active-view-transition-type()` matches with one of `types`.
  bool MatchesTypes(const std::vector<std::u16string>& types) const;
  // Whether `:only-child` matches the pseudo-element `pseudo_id` for `name`.
  bool MatchesOnlyChild(PseudoId pseudo_id, std::u16string_view name) const;
  // The rules of the pseudo-elements that are the transition's own, or null
  // while there are none (UAStyleSheet()).
  scoped_refptr<const RuleSet> UserAgentRules() const {
    return user_agent_rules_;
  }
  // The classes that a selector can ask for beside `name`.
  std::vector<std::u16string> ClassesOf(std::u16string_view name) const;
  bool NeedsContainmentForDurationOfCapture() const {
    return NeedsContainmentForDurationOfCapture(state_);
  }
  // IsTransitionElementExcludingRoot().
  bool HasParticipant(const Element& element) const;
  // GetTransitioningElements(): those that take part, but for the document
  // element.
  HeapValueVector<cppgc::Member<Element>> TransitioningElements() const;

  // RunViewTransitionStepsDuringMainFrame(): in each frame, once the document
  // is laid out.
  void RunStepsInFrame();
  // WillCommitCompositorFrame(): the display gets what the frame shows.
  void WillCommitFrame();
  // A capture is done, and so are all others of the document.
  void OnCaptureCommitted();
  // The display has answered for this one, which goes on once its callback has
  // finished.
  void OnCaptureRectsReceived();
  // Whether the display should have answered by `now`, though the task that
  // says so has yet to come.
  bool HasOverdueCaptureRects(base::TimeTicks now) const {
    return is_rendering_paused_ && !has_capture_rects_ &&
           now >= capture_rects_due_;
  }

  // What the script's object says.
  void NotifyDomCallbackFinished(bool success);
  void DidScheduleDomCallbackOfSkipped();
  // NotifyInvokeDOMChangeCallback(): the callback has run, but its promise may
  // wait.
  void DidInvokeDomCallback();
  void DidChangeTypes();
  void IncrementWaitUntilPromises() { ++wait_until_promise_count_; }
  void DecrementWaitUntilPromises();

 private:
  // Those of Blink's that a transition within a document can be in.
  enum class State {
    kInitial,
    kCaptureTagDiscovery,
    kCaptureRequestPending,
    kCapturing,
    kCaptureCommitted,
    kDomCallbackRunning,
    kDomCallbackFinished,
    kWaitingForCaptureRects,
    kAnimateTagDiscovery,
    kAnimateRequestPending,
    kAnimating,
    kPendingDone,
    kFinished,
    kAborted,
    kTimedOut,
  };

  // What one name stands for, as Blink's ElementData.
  struct NamedElement {
    CPPGC_DISALLOW_NEW();

   public:
    NamedElement();
    NamedElement(const NamedElement&);
    NamedElement& operator=(const NamedElement&);
    ~NamedElement();

    void Trace(cppgc::Visitor* visitor) const;

    std::u16string name;
    std::vector<std::u16string> classes;
    // The one that has the name now, or null.
    cppgc::Member<Element> target;
    bool has_old_image = false;
    bool has_new_image = false;
  };

  // An animation that a pseudo-element's style names, as Blink's CssAnimations
  // keep one: from the first frame that has it to the last.
  struct PseudoAnimation {
    // Later than it was by as long as the animation has been held.
    base::TimeTicks begin;
    // Of one that is paused or pending, which stands still.
    std::optional<base::TimeTicks> held_since;
    // Begins, or goes on, with the next frame, about when Chrome's compositor
    // says that it has started.
    bool is_pending;
    // Null for one that never ends.
    std::optional<base::TimeDelta> duration;
    // Whether the styles of this frame have it.
    bool is_there;
  };
  // The pseudo-element, its name, that of the animation, and which one of that
  // name it is in the style.
  using AnimationKey =
      std::tuple<PseudoId, std::u16string, std::u16string, size_t>;

  static bool IsTerminal(State state) {
    return state == State::kFinished || state == State::kAborted ||
           state == State::kTimedOut;
  }
  static bool RunsInFrame(State state) {
    return state == State::kCaptureTagDiscovery ||
           state == State::kCaptureRequestPending || state == State::kAnimating;
  }
  static bool NeedsContainmentForDurationOfCapture(State state) {
    return state == State::kCaptureCommitted ||
           state == State::kDomCallbackRunning;
  }

  // Whether the new state is to be processed at once.
  bool AdvanceTo(State state);
  void ProcessCurrentState();
  void RequestFrame();
  // ContextDestroyed().
  void DidLoseContext();

  // Element::ActiveViewTransitionStateChanged() and
  // ActiveViewTransitionTypeStateChanged().
  static void DidChangePseudoClassOf(Element& element, CssPseudoType type);
  void DidChangeActiveState();

  // The one of `name`, or null.
  const NamedElement* FindNamed(std::u16string_view name) const;
  // Its name is a new one.
  void AddNamed(NamedElement named);

  bool IsUnsupportedCapture();
  // HasIncompatibleStyle(): whether the scope's box can hold no transition.
  bool HasIncompatibleStyle() const;
  bool Capture();
  bool StartAnimations();
  // ViewTransitionStyleTracker::EndTransition(): nothing takes part any more.
  void FinishStyles();
  // RunPostPrePaintSteps(): whether what takes part still has boxes.
  bool AreParticipantsUnchanged() const;
  std::optional<PhysicalSize> SnapshotRootSize() const;
  bool DidSnapshotRootChangeSize() const;
  // The name of `participant`, which a `match-element` gets from here.
  std::u16string NameOf(const ViewTransitionParticipant& participant);
  // The styles of `elements`, and those of the scope, are others.
  void DidChangeParticipants(const HeapValueVector<NamedElement>& elements);
  std::u16string UserAgentSheet() const;

  // HasActiveAnimations(): whether an animation of a pseudo-element runs or is
  // paused. If one ends later, a frame comes then.
  bool HasActiveAnimations();
  // Keeps the animations that the styles of the pseudo-elements name, and gives
  // when the last one of them ends, or nullopt for never.
  std::optional<base::TimeTicks> UpdateAnimations();
  // When `animation` ends if nothing holds it from now on, or nullopt for one
  // that is paused or never ends.
  std::optional<base::TimeTicks> EndOf(const PseudoAnimation& animation) const;
  // Those that waited for a frame begin, or go on, with this one.
  void BeginPendingAnimations();
  // Keeps the animations that `style`, that of a pseudo-element of `scope`,
  // names, and gives when the last one of them ends, or nullopt for never.
  std::optional<base::TimeTicks> UpdateAnimationsOf(
      const ComputedStyle& style,
      const Element& scope,
      PseudoId pseudo_id,
      std::u16string_view pseudo_name);
  // Whether the transition's own style sheet has keyframes of that name.
  bool HasUserAgentKeyframes(const std::u16string& animation_name) const;
  // A frame looks at the animations again at `end`, unless one does before.
  void AwaitEndOfAnimations(base::TimeTicks end);
  // A frame looks at the animations again once some style or element changes.
  void AwaitChange();

  void PauseRendering();
  // CaptureResolved(): nothing stands for the old state any more.
  void LetOldTargetsGo();
  void ResumeRendering();
  void OnRenderingPausedTimeout();
  void SaveRememberedSizeIfNeeded(State old_state, State new_state);

  const uint64_t id_;
  const cppgc::Member<Document> document_;
  // Null for the document's transition.
  const cppgc::Member<Element> scope_;
  const bool has_document_scope_;
  const cppgc::Member<DocumentViewTransitions> transitions_;
  cppgc::Member<ViewTransition> script_object_;
  cppgc::Member<ViewTransitionTypeSet> types_;
  // The one whose callback has to run before anything happens here, and the one
  // that waits for the callback of this.
  cppgc::Member<ViewTransitionRun> blocked_on_;
  cppgc::Member<ViewTransitionRun> blocking_;
  // What tells of the end of the document's context, while it is of use.
  std::optional<uint64_t> context_callback_;

  State state_ = State::kInitial;
  bool in_frame_ = false;
  bool pending_dom_callback_ = false;
  bool is_rendering_paused_ = false;
  bool has_capture_rects_ = false;
  base::TimeTicks capture_rects_due_;
  bool is_first_animating_frame_ = true;
  // Whether no steps have run since the last frame. A frame that lays out again
  // runs them again, but what it has found begins with the next one.
  bool may_begin_animations_ = true;
  bool awaits_change_ = false;
  int wait_until_promise_count_ = 0;

  ViewTransitionParticipants participants_;
  // In the order in which Blink's view_transition_names_ has them.
  HeapValueVector<NamedElement> named_elements_;
  // Where each name is in there.
  absl::flat_hash_map<std::u16string, size_t> name_indexes_;
  // Whether they stand for elements: not once the display has captured them,
  // until the new state is there.
  bool has_targets_ = false;
  // Those that have had a name for `match-element`, whose place is in it.
  WeakHeapVector<Element> matched_elements_;
  // Keeps those names from being one that the page gives. Zero before the
  // first of them.
  base::Token token_;
  scoped_refptr<const RuleSet> user_agent_rules_;
  std::optional<PhysicalSize> snapshot_root_size_;
  double device_pixel_ratio_ = 1;
  // The animations of the groups for which that sheet has keyframes.
  absl::flat_hash_set<std::u16string> group_animations_;
  absl::flat_hash_map<AnimationKey, PseudoAnimation> animations_;
  // When a frame looks at the animations again.
  std::optional<base::TimeTicks> next_look_;
};

}  // namespace mitto

#endif  // MITTO_DOM_VIEW_TRANSITION_RUN_H_
