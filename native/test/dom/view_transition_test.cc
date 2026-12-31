// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which elements take part in a view transition, what a document without one
// pays, which is nothing, and transitions whose steps come in an order that a
// page rarely gets. tests/test_page_view_transitions.py has the others.

#include <string>
#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/strings/strcat.h"
#include "base/time/time.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/animation/animation_clock.h"
#include "mitto/dom/animation/document_animations.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_view_transitions.h"
#include "mitto/dom/element.h"
#include "mitto/dom/view_transition.h"
#include "mitto/dom/view_transition_names.h"
#include "mitto/dom/view_transition_run.h"
#include "mitto/test/dom/shown_document.h"
#include "mitto/test/dom/test_event_loop.h"
#include "mitto/test/dom/test_frame.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-external.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

// The names of those that take part in a transition of the document, or of the
// element of `scope` if that is not empty, each with a space after it. The
// user agent's style sheet names the root element.
std::u16string NamesIn(const ShownDocument& document,
                       std::u16string_view scope = {}) {
  (*document).UpdateStyleAndLayout();
  std::u16string names;
  for (const ViewTransitionParticipant& participant :
       FindViewTransitionParticipants(
           *document, scope.empty() ? nullptr : &document.ById(scope))) {
    names.append(participant.name).append(u" ");
  }
  return names;
}

// A callback of startViewTransition(), which counts its calls and runs `action`
// in each.
class UpdateCallback {
 public:
  explicit UpdateCallback(
      const ShownDocument& document,
      base::RepeatingClosure action = base::RepeatingClosure())
      : action_(std::move(action)),
        function_(v8::Function::New(
                      document.Context(),
                      &UpdateCallback::Call,
                      v8::External::New(v8::Isolate::GetCurrent(),
                                        this,
                                        v8::kExternalPointerTypeTagDefault))
                      .ToLocalChecked()) {}
  UpdateCallback(const UpdateCallback&) = delete;
  UpdateCallback& operator=(const UpdateCallback&) = delete;
  ~UpdateCallback() = default;

  v8::Local<v8::Function> Function() const { return function_; }
  int Calls() const { return calls_; }

 private:
  static void Call(const v8::FunctionCallbackInfo<v8::Value>& info) {
    auto* const self =
        static_cast<UpdateCallback*>(info.Data().As<v8::External>()->Value(
            v8::kExternalPointerTypeTagDefault));
    ++self->calls_;
    if (self->action_) {
      self->action_.Run();
    }
  }

  const base::RepeatingClosure action_;
  const v8::Local<v8::Function> function_;
  int calls_ = 0;
};

// A document in a frame, whose transitions take each step when the test says.
class TransitioningDocument {
 public:
  explicit TransitioningDocument(std::u16string_view markup)
      : document_(markup),
        frame_(*document_),
        context_scope_(document_.Context()) {
    // What the promises of a skipped transition are rejected with, but of the
    // class of all errors.
    bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
        ->SetDOMExceptionHooks(
            {.create = [](v8::Isolate* isolate, std::string_view name,
                          std::string_view message) -> v8::Local<v8::Value> {
              return v8::Exception::Error(bindings::ToV8StringFromUtf8(
                  isolate, base::StrCat({name, ": ", message})));
            }});
    (*document_).UpdateStyleAndLayout();
  }
  TransitioningDocument(const TransitioningDocument&) = delete;
  TransitioningDocument& operator=(const TransitioningDocument&) = delete;
  ~TransitioningDocument() = default;

  const ShownDocument& operator*() const { return document_; }
  DocumentViewTransitions& Transitions() const {
    return *(*document_).GetViewTransitions();
  }
  // startViewTransition() of the element with this id.
  ViewTransition& Start(std::u16string_view id,
                        const UpdateCallback& update) const {
    return *DocumentViewTransitions::Start(&document_.ById(id),
                                           update.Function(), {});
  }
  ViewTransitionRun* RunOf(std::u16string_view id) const {
    return DocumentViewTransitions::RunOf(document_.ById(id));
  }
  bool IsCapturing(std::u16string_view id) const {
    const ViewTransitionRun* const run = RunOf(id);
    return run && run->IsCapturing();
  }

  // The time of the frames from now on, which is not 0.
  void SetTime(base::TimeDelta time) const {
    AnimationClock& clock = (*document_).GetDocumentAnimations().Clock();
    clock.SetAllowedToDynamicallyUpdateTime(false);
    clock.UpdateTime(base::TimeTicks() + time);
  }
  // As a frame does, which runs them again after each new layout.
  void RunStepsInFrame() const {
    (*document_).UpdateStyleAndLayout();
    while (Transitions().RunStepsInFrame()) {
    }
  }
  // Those that are due, and then the microtasks, as an event loop does after a
  // task.
  void RunTasks() {
    loop_.RunTasks();
    v8::Isolate::GetCurrent()->PerformMicrotaskCheckpoint();
  }

 private:
  const ShownDocument document_;
  const TestFrame frame_;
  const v8::Context::Scope context_scope_;
  TestEventLoop loop_;
};

// The document element and two others can have transitions.
constexpr std::u16string_view kScopes =
    u"<html id=root><body><div id=a style='contain: layout'></div>"
    u"<div id=b style='contain: layout'></div>";

}  // namespace

TEST(ViewTransitionTest, NamesInPaintOrder) {
  const ShownDocument document(
      u"<body><div id=a style='view-transition-name: a; position: relative; "
      u"z-index: 2'></div>"
      u"<div id=b style='view-transition-name: b'>"
      u"<div id=c style='view-transition-name: c'></div></div>"
      u"<div id=d style='view-transition-name: d; position: relative; "
      u"z-index: -1'></div>");
  EXPECT_TRUE(NamesIn(document) == u"root d b c a ");
  EXPECT_FALSE((*document).GetViewTransitions());

  document.SetStyle(u"b", u"view-transition-name: none");
  document.SetStyle(u"a", u"view-transition-name: a; display: none");
  EXPECT_TRUE(NamesIn(document) == u"root d c ");
}

TEST(ViewTransitionTest, NamesInScope) {
  const ShownDocument document(
      u"<body><div id=a style='view-transition-name: a; contain: layout'>"
      u"<div id=b style='view-transition-name: b'></div></div>"
      u"<div id=c style='view-transition-name: c; view-transition-scope: all'>"
      u"<div id=d style='view-transition-name: d'></div></div>");
  EXPECT_TRUE(NamesIn(document, u"a") == u"a b ");
  // Those in another scope are for its own transitions, as it is itself.
  EXPECT_TRUE(NamesIn(document) == u"root a b ");
}

// A name is one of its style sheet's tree, whoever has it.
TEST(ViewTransitionTest, NamesOfTrees) {
  const ShownDocument document(
      u"<body><style>::part(q) { view-transition-name: outer } "
      u"#a::before { content: 'x'; display: block; view-transition-name: b }"
      u"</style><div id=a><template shadowrootmode=open><style>"
      u":host { view-transition-name: host } p { view-transition-name: inner } "
      u"</style><p part=p>t</p><p part=q>t</p></template></div>");
  EXPECT_TRUE(NamesIn(document) == u"root b outer ");
}

TEST(ViewTransitionTest, NamesGivenTwice) {
  const ShownDocument document(
      u"<body><div id=a style='view-transition-name: n'></div>"
      u"<div id=b style='view-transition-name: match-element'></div>"
      u"<div id=c style='view-transition-name: match-element'></div>");
  (*document).EnsureViewTransitions();
  (*document).UpdateStyleAndLayout();
  EXPECT_TRUE(CanTakePart(*document,
                          FindViewTransitionParticipants(*document, nullptr)));
  document.SetStyle(u"b", u"view-transition-name: n");
  (*document).UpdateStyleAndLayout();
  EXPECT_FALSE(CanTakePart(*document,
                           FindViewTransitionParticipants(*document, nullptr)));
}

// All captures of a document end together, so that the end of the last one,
// which is skipped here, runs the callbacks of the others.
TEST(ViewTransitionTest, SkippedAgainAsItIsSkipped) {
  for (const std::u16string_view id :
       {std::u16string_view(u"b"), std::u16string_view(u"root")}) {
    TransitioningDocument document(kScopes);
    cppgc::Persistent<ViewTransition> skipped;
    const UpdateCallback update_waiting(
        *document, base::BindRepeating(
                       [](const cppgc::Persistent<ViewTransition>* skipped) {
                         (*skipped)->SkipTransition();
                       },
                       base::Unretained(&skipped)));
    const UpdateCallback update_skipped(*document);
    document.Start(u"a", update_waiting);
    skipped = &document.Start(id, update_skipped);
    document.RunStepsInFrame();
    ASSERT_TRUE(document.IsCapturing(u"a"));
    ASSERT_TRUE(document.IsCapturing(id));
    document.Transitions().OnCaptureCommitted(*document.RunOf(u"a"));
    EXPECT_EQ(update_waiting.Calls(), 0);

    skipped->SkipTransition();
    EXPECT_EQ(update_waiting.Calls(), 1);
    EXPECT_FALSE(document.RunOf(id));
    EXPECT_EQ(update_skipped.Calls(), 0);
    document.RunTasks();
    EXPECT_EQ(update_waiting.Calls(), 1);
    EXPECT_EQ(update_skipped.Calls(), 1);
  }
}

// Such a callback may also start one of the element that another start is for.
TEST(ViewTransitionTest, StartedAgainAsItIsReplaced) {
  for (const std::u16string_view id :
       {std::u16string_view(u"b"), std::u16string_view(u"root")}) {
    TransitioningDocument document(kScopes);
    const UpdateCallback update_first(*document);
    const UpdateCallback update_between(*document);
    const UpdateCallback update_last(*document);
    const UpdateCallback update_waiting(
        *document,
        base::BindRepeating(
            [](const TransitioningDocument* document, std::u16string_view id,
               const UpdateCallback* update) { document->Start(id, *update); },
            base::Unretained(&document), id,
            base::Unretained(&update_between)));
    document.Start(u"a", update_waiting);
    document.Start(id, update_first);
    document.RunStepsInFrame();
    ASSERT_TRUE(document.IsCapturing(u"a"));
    ASSERT_TRUE(document.IsCapturing(id));
    document.Transitions().OnCaptureCommitted(*document.RunOf(u"a"));

    const ViewTransition& last = document.Start(id, update_last);
    EXPECT_EQ(update_waiting.Calls(), 1);
    ASSERT_TRUE(document.RunOf(id));
    EXPECT_TRUE(&document.RunOf(id)->GetScriptObject() == &last);
    document.RunTasks();
    EXPECT_EQ(update_first.Calls(), 1);
    EXPECT_EQ(update_between.Calls(), 1);
    EXPECT_EQ(update_last.Calls(), 0);
    document.RunStepsInFrame();
    EXPECT_TRUE(document.IsCapturing(id));
  }
}

// A frame begins with the display's answer, however late the task comes that says
// so, but not before it is due: a `setTimeout(0)` of the callback comes first.
TEST(ViewTransitionTest, AnsweredByNextFrame) {
  for (const std::u16string_view id :
       {std::u16string_view(u"a"), std::u16string_view(u"root")}) {
    TransitioningDocument document(kScopes);
    const UpdateCallback update(*document);
    document.Start(id, update);
    document.RunStepsInFrame();
    ASSERT_TRUE(document.IsCapturing(id));
    const base::TimeTicks before = base::TimeTicks::Now();
    document.Transitions().WillCommitFrame();
    const base::TimeTicks after = base::TimeTicks::Now();
    document.Transitions().OnCaptureCommitted(*document.RunOf(id));
    EXPECT_EQ(update.Calls(), 1);
    // The callback's promise.
    v8::Isolate::GetCurrent()->PerformMicrotaskCheckpoint();
    ASSERT_TRUE(document.RunOf(id));
    EXPECT_FALSE(document.RunOf(id)->UserAgentRules());
    document.Transitions().ReceiveOverdueCaptureRects(before);
    ASSERT_TRUE(document.RunOf(id));
    EXPECT_FALSE(document.RunOf(id)->UserAgentRules());

    document.Transitions().ReceiveOverdueCaptureRects(after +
                                                      base::Milliseconds(2));
    ASSERT_TRUE(document.RunOf(id));
    // It has its pseudo-elements now.
    EXPECT_TRUE(document.RunOf(id)->UserAgentRules());
  }
}

// A frame that lays out again runs the steps again. An animation that the first
// of them find begins with the next frame, however late that is.
TEST(ViewTransitionTest, AnimationFoundInFrameWithTwoLayouts) {
  TransitioningDocument document(
      u"<html id=root><style>@keyframes k { to { opacity: 0.5 } } "
      u".c::view-transition { animation: k 0.4s }</style><body>");
  const UpdateCallback update(*document);
  document.SetTime(base::Milliseconds(1000));
  document.Start(u"root", update);
  document.RunStepsInFrame();
  ASSERT_TRUE(document.IsCapturing(u"root"));
  document.Transitions().OnCaptureCommitted(*document.RunOf(u"root"));
  EXPECT_EQ(update.Calls(), 1);
  // The callback's promise.
  v8::Isolate::GetCurrent()->PerformMicrotaskCheckpoint();
  ASSERT_TRUE(document.RunOf(u"root"));
  document.RunOf(u"root")->OnCaptureRectsReceived();

  // Those of the user agent's style sheet begin, and last 250 ms.
  document.RunStepsInFrame();
  document.Transitions().WillCommitFrame();
  (*document).ById(u"root").SetAttributeWithoutValidation(u"class", u"c");
  document.SetTime(base::Milliseconds(1016));
  document.RunStepsInFrame();
  document.RunStepsInFrame();
  document.Transitions().WillCommitFrame();

  const auto is_done_at = [&document](int milliseconds) {
    document.SetTime(base::Milliseconds(milliseconds));
    document.RunStepsInFrame();
    document.Transitions().WillCommitFrame();
    document.RunTasks();
    return !document.RunOf(u"root");
  };
  EXPECT_FALSE(is_done_at(1500));
  EXPECT_FALSE(is_done_at(1899));
  EXPECT_TRUE(is_done_at(1900));
}

}  // namespace mitto
