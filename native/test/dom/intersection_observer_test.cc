// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// IntersectionObserver: what an observer is made with, what it hears of its
// targets, in which frames, and how long it lasts. Blink's cases but for those
// of what a Page does not have, which are the counts of what is tracked, rects
// that are kept for the next frame, visibility and margins of the target; and
// ours. What else maps a target is in tests/test_page_intersection_observer.py.
//
// Upstream: third_party/blink/renderer/core/intersection_observer/intersection_observer_test.cc

#include "mitto/dom/intersection_observer.h"

#include <stddef.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/location.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "base/time/time_override.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_rect_read_only.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/intersection_observer_entry.h"
#include "mitto/dom/node.h"
#include "mitto/test/dom/shown_document.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/common.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/testing.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-cppgc.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-external.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-message.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

using bindings::IntersectionObserverInit;

// How far a test has moved the clock on.
base::TimeDelta g_later;

// Keeps the tasks for the test to run.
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

  // Runs those that are due, and those that they post.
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

// The thread's event loop while a test runs. Its tasks go before the document
// that they refer to.
class TestEventLoop final : public EventLoop {
 public:
  TestEventLoop() { Set(this); }
  TestEventLoop(const TestEventLoop&) = delete;
  TestEventLoop& operator=(const TestEventLoop&) = delete;
  ~TestEventLoop() override { Set(nullptr); }

  void RunTasks() { runner_->RunTasks(); }

  scoped_refptr<base::SingleThreadTaskRunner> TaskRunner(TaskType) override {
    return runner_;
  }
  scoped_refptr<base::SingleThreadTaskRunner> TaskRunner(Queue) override {
    return runner_;
  }
  void PostIdleTask(const base::Location&, IdleTask) override { NOTREACHED(); }
  void RequestBeginFrame(BeginFrameCallback) override {}
  void DidHandleDiscreteInput() override {}
  void SetRefreshRate(int) override {}

 private:
  const scoped_refptr<TestTaskRunner> runner_ =
      base::MakeRefCounted<TestTaskRunner>();
};

// A document with an event loop, and a clock that goes on by itself and as the
// test moves it.
class ObservedDocument {
 public:
  explicit ObservedDocument(std::u16string_view markup,
                            const StyledDocumentOptions& options = {})
      : document_(markup, options) {
    // As a call of the bindings throws one, but of the class of all errors.
    bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
        ->SetDOMExceptionHooks(
            {.create = [](v8::Isolate* isolate, std::string_view name,
                          std::string_view message) -> v8::Local<v8::Value> {
              return v8::Exception::Error(bindings::ToV8StringFromUtf8(
                  isolate, base::StrCat({name, ": ", message})));
            }});
  }
  ObservedDocument(const ObservedDocument&) = delete;
  ObservedDocument& operator=(const ObservedDocument&) = delete;
  ~ObservedDocument() { g_later = base::TimeDelta(); }

  const ShownDocument& operator*() const { return document_; }
  Element& ById(std::u16string_view id) const { return document_.ById(id); }
  bool WaitsForFrame() const { return document_.WaitsForFrame(); }
  void SetStyle(std::u16string_view id, std::u16string_view style) const {
    document_.SetStyle(id, style);
  }

  // A frame, and the tasks that it posts.
  void RunFrame() { document_.RunFrame(); }
  void RunTasks() { loop_.RunTasks(); }
  void RunFrameAndTasks() {
    RunFrame();
    RunTasks();
  }

 private:
  const base::subtle::ScopedTimeClockOverrides clock_{
      nullptr,
      [] { return base::subtle::TimeTicksNowIgnoringOverride() + g_later; },
      nullptr};
  ShownDocument document_;
  TestEventLoop loop_;
};

IntersectionObserverInit WithRoot(Element& root) {
  IntersectionObserverInit init;
  init.root = &root;
  return init;
}

// The least threshold but 0, which an edge does not reach.
IntersectionObserverInit WithLeastThreshold() {
  IntersectionObserverInit init;
  init.threshold = double{std::numeric_limits<float>::min()};
  return init;
}

// An observer that notes how many entries each call of its callback got.
class TestObserver {
 public:
  explicit TestObserver(const ObservedDocument& document,
                        const IntersectionObserverInit& init = {}) {
    const v8::Local<v8::Context> context = (*document).Context();
    const v8::Context::Scope context_scope(context);
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    v8::TryCatch try_catch(isolate);
    const v8::Local<v8::Function> callback =
        v8::Function::New(context, &TestObserver::Count,
                          v8::External::New(isolate, this,
                                            v8::kExternalPointerTypeTagDefault))
            .ToLocalChecked();
    bindings::ExceptionState exception_state(isolate);
    observer_ = IntersectionObserver::Create(callback, init, exception_state);
    if (try_catch.HasCaught()) {
      error_ = *v8::String::Utf8Value(isolate, try_catch.Message()->Get());
    }
  }
  TestObserver(const TestObserver&) = delete;
  TestObserver& operator=(const TestObserver&) = delete;
  ~TestObserver() = default;

  IntersectionObserver& operator*() const { return *observer_; }
  IntersectionObserver* operator->() const { return observer_.Get(); }

  void Observe(Element& target) const {
    bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
    observer_->Observe(&target, exception_state);
  }
  void Unobserve(Element& target) const {
    bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
    observer_->Unobserve(&target, exception_state);
  }
  void Disconnect() const {
    bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
    observer_->Disconnect(exception_state);
  }
  // The one entry that no call got yet, or null for none or more.
  const IntersectionObserverEntry* TakeEntry() const {
    bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
    const std::vector<IntersectionObserverEntry*> entries =
        observer_->TakeRecords(exception_state);
    return entries.size() == 1 ? entries.front() : nullptr;
  }

  const std::vector<int>& Calls() const { return calls_; }
  // What making it threw.
  const std::string& Error() const { return error_; }
  void Forget() { observer_ = nullptr; }

 private:
  static void Count(const v8::FunctionCallbackInfo<v8::Value>& info) {
    static_cast<TestObserver*>(info.Data().As<v8::External>()->Value(
                                   v8::kExternalPointerTypeTagDefault))
        ->calls_.push_back(static_cast<int>(info[0].As<v8::Array>()->Length()));
  }

  cppgc::Persistent<IntersectionObserver> observer_;
  std::vector<int> calls_;
  std::string error_;
};

std::string ErrorOf(const ObservedDocument& document,
                    const IntersectionObserverInit& init) {
  return TestObserver(document, init).Error();
}

// Whether the observer has one entry, that its target intersects or not, and
// how much of it does, to a thousandth.
void ExpectEntry(const TestObserver& observer,
                 bool is_intersecting,
                 double ratio) {
  const IntersectionObserverEntry* const entry = observer.TakeEntry();
  ASSERT_TRUE(entry);
  EXPECT_EQ(entry->IsIntersecting(), is_intersecting);
  EXPECT_TRUE(entry->IntersectionRatio() > ratio - 0.001);
  EXPECT_TRUE(entry->IntersectionRatio() < ratio + 0.001);
}

// To a ten-thousandth, as Blink's test, for what a scale leaves of a float.
void ExpectRect(const DOMRectReadOnly& rect,
                double x,
                double y,
                double width,
                double height) {
  EXPECT_TRUE(std::abs(rect.X() - x) < 0.0001);
  EXPECT_TRUE(std::abs(rect.Y() - y) < 0.0001);
  EXPECT_TRUE(std::abs(rect.Width() - width) < 0.0001);
  EXPECT_TRUE(std::abs(rect.Height() - height) < 0.0001);
}

// What a scroll margin does with one scroller, or with one in another.
constexpr std::u16string_view kScroller =
    u"<!doctype html><style>"
    u"#scroller { width: 100px; height: 100px; overflow: hidden; }"
    u"#spacer { width: 10px; height: 110px; }"
    u"#target { width: 50px; height: 50px; }</style>"
    u"<div id=scroller><div id=spacer></div><div id=target></div></div>";
constexpr std::u16string_view kNestedScroller =
    u"<!doctype html><style>"
    u"#scroller { width: 100px; height: 100px; overflow: hidden; }"
    u"#scroller2 { width: 130px; height: 130px; overflow: hidden; }"
    u"#spacer { width: 10px; height: 110px; }"
    u"#target { width: 50px; height: 50px; }</style>"
    u"<div id=scroller2><div id=scroller><div id=spacer></div>"
    u"<div id=target></div></div></div>";

void TestScrollMargin(std::u16string_view markup,
                      std::u16string_view scroll_margin,
                      bool is_intersecting,
                      double ratio) {
  ObservedDocument document(markup);
  IntersectionObserverInit init = WithLeastThreshold();
  init.root_margin = u"10px";
  init.scroll_margin = scroll_margin;
  const TestObserver observer(document, init);
  observer.Observe(document.ById(u"target"));
  document.RunFrame();
  ExpectEntry(observer, is_intersecting, ratio);
}

IntersectionObserverInit WithVisibility() {
  IntersectionObserverInit init;
  init.track_visibility = true;
  init.delay = 100;
  return init;
}

// Runs the next frame, once the delay of WithVisibility() is over, and expects
// it to tell that the target intersects, and whether it is visible. No other
// frame follows.
void ExpectVisibilityInNextFrame(ObservedDocument& document,
                                 const TestObserver& observer,
                                 bool is_visible) {
  g_later += base::Seconds(1);
  document.RunFrame();
  const IntersectionObserverEntry* const entry = observer.TakeEntry();
  ASSERT_TRUE(entry);
  EXPECT_TRUE(entry->IsIntersecting());
  EXPECT_EQ(entry->IsVisible(), is_visible);
  document.RunTasks();
  EXPECT_FALSE(document.WaitsForFrame());
}

// The same of the first entry of the element with the id "target".
void TestFirstVisibility(std::u16string_view markup, bool is_visible) {
  ObservedDocument document(markup);
  const TestObserver observer(document, WithVisibility());
  observer.Observe(document.ById(u"target"));
  ExpectVisibilityInNextFrame(document, observer, is_visible);
}

// A precise collection, for which only the heap and its persistent handles keep
// objects alive, and no pointer that is left on the stack.
void CollectGarbage() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const cppgc::testing::OverrideEmbedderStackStateScope no_stack(
      isolate->GetCppHeap()->GetHeapHandle(),
      cppgc::EmbedderStackState::kNoHeapPointers);
  isolate->LowMemoryNotification();
}

// How many of `items` the collector leaves.
template <typename T>
size_t CollectAndCount(std::vector<cppgc::WeakPersistent<T>>& items) {
  CollectGarbage();
  std::erase_if(items,
                [](const cppgc::WeakPersistent<T>& item) { return !item; });
  return items.size();
}

}  // namespace

TEST(IntersectionObserverTest, ObserveSchedulesFrame) {
  ObservedDocument document(u"<div id=target></div>");
  const TestObserver observer(document);
  document.RunFrameAndTasks();
  EXPECT_FALSE(document.WaitsForFrame());
  EXPECT_FALSE(observer.TakeEntry());
  EXPECT_TRUE(observer.Calls().empty());
  observer.Observe(document.ById(u"target"));
  EXPECT_TRUE(document.WaitsForFrame());
}

TEST(IntersectionObserverTest, NotificationSentWhenRootRemoved) {
  ObservedDocument document(
      u"<div id=root><div id=target style='width: 100px; height: 100px'></div>"
      u"</div>");
  Element& root = document.ById(u"root");
  Node* const parent = root.ParentNode();
  const TestObserver observer(document, WithRoot(root));
  observer.Observe(document.ById(u"target"));
  document.RunFrame();
  EXPECT_FALSE(document.WaitsForFrame());
  ExpectEntry(observer, true, 1);

  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  parent->RemoveChild(&root, exception_state);
  EXPECT_TRUE(document.WaitsForFrame());
  document.RunFrame();
  EXPECT_FALSE(document.WaitsForFrame());
  ExpectEntry(observer, false, 0);

  // Once it is back it is observed again.
  parent->AppendChild(&root, exception_state);
  EXPECT_TRUE(document.WaitsForFrame());
  document.RunFrame();
  ExpectEntry(observer, true, 1);
}

TEST(IntersectionObserverTest, ReportsFractionOfTarget) {
  ObservedDocument document(
      u"<style>#target { position: absolute; top: 50px; left: 750px;"
      u"width: 100px; height: 100px; }</style><div id=target></div>");
  IntersectionObserverInit init;
  init.threshold = 0.5;
  const TestObserver observer(document, init);
  observer.Observe(document.ById(u"target"));
  document.RunFrame();
  ExpectEntry(observer, true, 0.5);
}

// An edge of a target that shares one with the root intersects, and so does a
// target that a transform turns to where nothing of it is seen.
TEST(IntersectionObserverTest, TargetRectIsEmptyAfterMapping) {
  ObservedDocument document(
      u"<style>.clipper { transform: rotatey(90deg); }"
      u".container { overflow: hidden; }"
      u"#target { width: 10px; height: 10px; }</style>"
      u"<div class=clipper><div class=container><div id=target></div></div>"
      u"</div>");
  const TestObserver observer(document, WithLeastThreshold());
  observer.Observe(document.ById(u"target"));
  document.RunFrame();
  ExpectEntry(observer, true, 1);
}

TEST(IntersectionObserverTest, DirectlyUpdateTransform) {
  ObservedDocument document(
      u"<style>#container { transform: translateX(100px); width: 100px; }"
      u"#target { width: 10px; height: 10px; }</style>"
      u"<div id=container><div id=target></div></div>");
  const TestObserver observer(document, WithLeastThreshold());
  observer.Observe(document.ById(u"target"));
  document.RunFrame();
  ExpectEntry(observer, true, 1);

  document.SetStyle(u"container", u"transform: translateX(900px)");
  document.RunFrame();
  ExpectEntry(observer, false, 0);

  document.SetStyle(u"container",
                    u"transform: translateX(900px); color: yellow");
  document.RunFrame();
  EXPECT_FALSE(observer.TakeEntry());
}

TEST(IntersectionObserverTest, VisibilityHiddenChangeSize) {
  ObservedDocument document(
      u"<style>#target { position: absolute; visibility: hidden; top: -20px;"
      u"width: 10px; height: 10px; }</style><div id=target></div>");
  const TestObserver observer(document, WithLeastThreshold());
  observer.Observe(document.ById(u"target"));
  document.RunFrame();
  ExpectEntry(observer, false, 0);
  document.SetStyle(u"target", u"height: 100px");
  document.RunFrame();
  ExpectEntry(observer, true, 0.8);
}

TEST(IntersectionObserverTest, DisconnectClearsNotifications) {
  ObservedDocument document(
      u"<!doctype html><div style='height: 700px'></div><div id=target></div>"
      u"<div style='height: 700px'></div>");
  const TestObserver observer(document);
  observer.Observe(document.ById(u"target"));
  document.RunFrameAndTasks();
  EXPECT_TRUE(observer.Calls() == std::vector<int>({1}));

  // If disconnect() is called while an observer has unsent notifications,
  // those notifications should be discarded.
  (**document).DocumentElement()->SetScrollTop(300);
  EXPECT_TRUE(document.WaitsForFrame());
  document.RunFrame();
  observer.Disconnect();
  document.RunTasks();
  EXPECT_TRUE(observer.Calls() == std::vector<int>({1}));
}

TEST(IntersectionObserverTest, Unobserve) {
  ObservedDocument document(u"<div id=a>a</div><div id=b>b</div>");
  const TestObserver observer(document);
  observer.Observe(document.ById(u"a"));
  observer.Observe(document.ById(u"a"));
  observer.Observe(document.ById(u"b"));
  document.RunFrame();
  observer.Unobserve(document.ById(u"a"));
  observer.Unobserve(document.ById(u"a"));
  const IntersectionObserverEntry* entry = observer.TakeEntry();
  ASSERT_TRUE(entry);
  EXPECT_EQ(entry->Target(), &document.ById(u"b"));
  // One that comes back is told of again, whatever it heard before.
  observer.Observe(document.ById(u"a"));
  document.RunFrameAndTasks();
  EXPECT_TRUE(observer.Calls() == std::vector<int>({1}));
  // Nothing is observed any more, so the frames are soon over.
  observer.Unobserve(document.ById(u"a"));
  observer.Unobserve(document.ById(u"b"));
  document.SetStyle(u"a", u"height: 1px");
  document.RunFrame();
  document.SetStyle(u"a", u"height: 2px");
  document.RunFrame();
  document.SetStyle(u"a", u"height: 3px");
  EXPECT_FALSE(document.WaitsForFrame());
  EXPECT_TRUE(observer.Calls() == std::vector<int>({1}));
}

// An observer that no script can reach lasts while it has something to tell,
// and so do the targets that it tells of.
TEST(IntersectionObserverTest, InaccessibleTarget) {
  constexpr size_t kCount = 40;
  std::u16string markup;
  for (size_t i = 0; i < kCount; ++i) {
    markup += u"<div>target</div>";
  }
  ObservedDocument document(markup);
  Element& body = *(**document).Body();
  std::vector<std::unique_ptr<TestObserver>> observers;
  std::vector<cppgc::WeakPersistent<IntersectionObserver>> weak_observers;
  std::vector<cppgc::WeakPersistent<Node>> targets;
  const auto observe = [&] {
    for (Node* node = body.FirstChild(); node; node = node->NextSibling()) {
      observers.push_back(std::make_unique<TestObserver>(document));
      observers.back()->Observe(static_cast<Element&>(*node));
      weak_observers.emplace_back(&**observers.back());
      targets.emplace_back(node);
    }
  };
  observe();
  document.RunFrame();
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  while (body.FirstChild()) {
    body.RemoveChild(body.FirstChild(), exception_state);
  }
  for (const std::unique_ptr<TestObserver>& observer : observers) {
    observer->Forget();
  }
  EXPECT_EQ(CollectAndCount(weak_observers), kCount);
  EXPECT_EQ(CollectAndCount(targets), kCount);

  document.RunTasks();
  for (const std::unique_ptr<TestObserver>& observer : observers) {
    EXPECT_TRUE(observer->Calls() == std::vector<int>({1}));
  }
  // The boxes of the targets go with the next frame, which tells of that too.
  document.RunFrameAndTasks();
  EXPECT_EQ(CollectAndCount(weak_observers), 0u);
  EXPECT_EQ(CollectAndCount(targets), 0u);
}

// A target does not hold an observer whose root is gone, which hears of nothing
// any more.
TEST(IntersectionObserverTest, RootIsCollected) {
  constexpr size_t kCount = 40;
  std::u16string markup = u"<p id=target>target</p>";
  for (size_t i = 0; i < kCount; ++i) {
    markup += u"<div>root</div>";
  }
  ObservedDocument document(markup);
  Element& target = document.ById(u"target");
  Element& body = *(**document).Body();
  std::vector<std::unique_ptr<TestObserver>> observers;
  std::vector<cppgc::WeakPersistent<IntersectionObserver>> weak_observers;
  for (Node* node = target.NextSibling(); node; node = node->NextSibling()) {
    IntersectionObserverInit init;
    init.root = static_cast<Element*>(node);
    observers.push_back(std::make_unique<TestObserver>(document, init));
    observers.back()->Observe(target);
    weak_observers.emplace_back(&**observers.back());
  }
  document.RunFrameAndTasks();
  for (const std::unique_ptr<TestObserver>& observer : observers) {
    observer->Forget();
  }
  EXPECT_EQ(CollectAndCount(weak_observers), kCount);

  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  while (target.NextSibling()) {
    body.RemoveChild(target.NextSibling(), exception_state);
  }
  // The boxes of the roots go with the next frame.
  document.RunFrameAndTasks();
  EXPECT_EQ(CollectAndCount(weak_observers), 0u);

  // The target can be observed again, and moved among the documents.
  const TestObserver observer(document);
  observer.Observe(target);
  body.RemoveChild(&target, exception_state);
  body.AppendChild(&target, exception_state);
  document.RunFrameAndTasks();
  EXPECT_TRUE(observer.Calls() == std::vector<int>({1}));
}

// An observer whose root goes before the task has nothing to tell any more.
TEST(IntersectionObserverTest, RootIsCollectedBeforeDelivery) {
  constexpr size_t kCount = 40;
  std::u16string markup = u"<p id=target>target</p>";
  for (size_t i = 0; i < kCount; ++i) {
    markup += u"<div>root</div>";
  }
  ObservedDocument document(markup);
  Element& target = document.ById(u"target");
  Element& body = *(**document).Body();
  std::vector<std::unique_ptr<TestObserver>> observers;
  std::vector<cppgc::WeakPersistent<Element>> roots;
  // Its observer hears of the target, as all would.
  const cppgc::Persistent<Node> kept_root = target.NextSibling();
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  // Their boxes, which would hold them, go with the frame.
  while (Node* const node = target.NextSibling()) {
    body.RemoveChild(node, exception_state);
    Element& root = *static_cast<Element*>(node);
    observers.push_back(
        std::make_unique<TestObserver>(document, WithRoot(root)));
    observers.back()->Observe(target);
    roots.emplace_back(&root);
  }
  document.RunFrame();
  CollectGarbage();
  EXPECT_TRUE(roots[0].Get() == kept_root.Get());
  for (size_t i = 1; i < kCount; ++i) {
    EXPECT_FALSE(roots[i].Get());
  }

  document.RunTasks();
  EXPECT_TRUE(observers[0]->Calls() == std::vector<int>({1}));
  for (size_t i = 1; i < kCount; ++i) {
    EXPECT_TRUE(observers[i]->Calls().empty());
    EXPECT_FALSE(observers[i]->TakeEntry());
  }
}

TEST(IntersectionObserverTest, RootMarginDevicePixelRatio) {
  ObservedDocument document(
      u"<!doctype html><style>body { margin: 0; } #target { height: 30px; }"
      u"</style><div id=target>Hello, world!</div>",
      {.scale = 3.5});
  IntersectionObserverInit init;
  init.root_margin = u"-31px 0px 0px 0px";
  const TestObserver observer(document, init);
  observer.Observe(document.ById(u"target"));
  document.RunFrame();
  const IntersectionObserverEntry* const entry = observer.TakeEntry();
  ASSERT_TRUE(entry);
  EXPECT_FALSE(entry->IsIntersecting());
  ExpectRect(*entry->RootBounds(), 0, 31, 800, 600 - 31);
  ExpectRect(*entry->BoundingClientRect(), 0, 0, 800, 30);
  ExpectRect(*entry->IntersectionRect(), 0, 0, 0, 0);
}

TEST(IntersectionObserverTest, ScrollMargin) {
  for (const std::u16string_view markup : {kScroller, kNestedScroller}) {
    // The scroller should not clip the content because the scroll margin is
    // larger than the spacer and target should intersect.
    TestScrollMargin(markup, u"20px", true, 0.2);
    // The scroller should clip the content because the scroll margin is
    // smaller than the spacer and target should not intersect.
    TestScrollMargin(markup, u"9px", false, 0);
    TestScrollMargin(markup, u"0px", false, 0);
  }
}

TEST(IntersectionObserverTest, ScrollMarginIntersectingNonScrollingRoot) {
  ObservedDocument document(
      u"<!doctype html><style>"
      u"#scroller { width: 100px; height: 100px; overflow: hidden; }"
      u"#spacer { width: 50px; height: 110px; }"
      u"#target { width: 50px; height: 50px; }</style>"
      u"<div id=scroller><div id=spacer></div>"
      u"<div id=root><div></div><div id=target></div></div></div>");
  IntersectionObserverInit init = WithRoot(document.ById(u"root"));
  init.root_margin = u"10px";
  const TestObserver observer(document, init);
  observer.Observe(document.ById(u"target"));
  document.RunFrame();
  ExpectEntry(observer, true, 1);
}

TEST(IntersectionObserverTest, InlineRoot) {
  ObservedDocument document(
      u"<span id=root><div id=target style='display: inline-block'>TARGET"
      u"</div></span>");
  const TestObserver observer(document, WithRoot(document.ById(u"root")));
  observer.Observe(document.ById(u"target"));
  document.RunFrame();
  // TODO(crbug.com/1456208): Support inline root.
  ExpectEntry(observer, false, 0);
}

TEST(IntersectionObserverTest, ParseMargin) {
  const ObservedDocument document(u"");
  IntersectionObserverInit init;
  init.root_margin = u"1px 2px 3px 4px ExtraText";
  EXPECT_EQ(ErrorOf(document, init),
            "Uncaught Error: SyntaxError: Extra text found at the end of "
            "rootMargin.");
  for (const std::u16string_view margin : {u"7x", u"7", u"1em", u"auto"}) {
    SCOPED_TRACE(margin);
    init.root_margin = margin;
    EXPECT_EQ(ErrorOf(document, init),
              "Uncaught Error: SyntaxError: rootMargin must be specified in "
              "absolute length units or percent.");
  }
  init.root_margin = u"";
  init.scroll_margin = u"7";
  EXPECT_EQ(ErrorOf(document, init),
            "Uncaught Error: SyntaxError: scrollMargin must be specified in "
            "absolute length units or percent.");
}

TEST(IntersectionObserverTest, MarginStrings) {
  struct TestCase {
    std::u16string_view input;
    std::u16string_view expected;
  };
  constexpr TestCase kTestCases[] = {
      {u"10px", u"10px 10px 10px 10px"},
      {u"10cm", u"377px 377px 377px 377px"},
      {u"10mm", u"37px 37px 37px 37px"},
      {u"10q", u"9px 9px 9px 9px"},
      {u"10in", u"960px 960px 960px 960px"},
      {u"10pt", u"13px 13px 13px 13px"},
      {u"10pc", u"160px 160px 160px 160px"},
      {u"7%", u"7% 7% 7% 7%"},
      {u"1px 2%", u"1px 2% 1px 2%"},
      {u" 1px  2px 3px ", u"1px 2px 3px 2px"},
      {u"-1.5px 0 0 0", u""},
      {u"-1.5px 0px 0px 0px", u"-2px 0px 0px 0px"},
      {u"", u"0px 0px 0px 0px"},
      {u"3e9%", u"3.00000e+9% 3.00000e+9% 3.00000e+9% 3.00000e+9%"},
  };
  const ObservedDocument document(u"");
  for (const TestCase& test_case : kTestCases) {
    SCOPED_TRACE(test_case.input);
    IntersectionObserverInit init;
    init.root_margin = test_case.input;
    init.scroll_margin = test_case.input;
    const TestObserver observer(document, init);
    EXPECT_EQ(observer.Error().empty(), !test_case.expected.empty());
    if (observer.Error().empty()) {
      EXPECT_EQ(observer->RootMargin(), test_case.expected);
      EXPECT_EQ(observer->ScrollMargin(), test_case.expected);
    }
  }
}

TEST(IntersectionObserverTest, Thresholds) {
  const ObservedDocument document(u"");
  IntersectionObserverInit init;
  init.threshold = std::vector<double>{1, 0, 0.5};
  EXPECT_TRUE(TestObserver(document, init)->ThresholdValues() ==
              std::vector<float>({0, 0.5, 1}));
  init.threshold = std::vector<double>();
  EXPECT_TRUE(TestObserver(document, init)->ThresholdValues() ==
              std::vector<float>({0}));
  for (const double threshold : {-0.1, 1.1, 1e300}) {
    init.threshold = threshold;
    EXPECT_EQ(ErrorOf(document, init),
              "Uncaught RangeError: Threshold values must be numbers between "
              "0 and 1");
  }
}

TEST(IntersectionObserverTest, DelayedIntersection) {
  ObservedDocument document(
      u"<div id=target style='position: absolute'>Hello world!</div>");
  IntersectionObserverInit init;
  init.delay = 1000;
  const TestObserver observer(document, init);
  observer.Observe(document.ById(u"target"));
  document.RunFrame();
  ExpectEntry(observer, true, 1);

  // What a frame finds before the delay is over waits for its end, and for the
  // frame that comes then, though nothing else asks for one.
  document.SetStyle(u"target", u"position: absolute; top: 2000px");
  document.RunFrameAndTasks();
  EXPECT_FALSE(observer.TakeEntry());
  EXPECT_FALSE(document.WaitsForFrame());
  g_later = base::Seconds(1);
  document.RunTasks();
  EXPECT_TRUE(document.WaitsForFrame());
  document.RunFrame();
  ExpectEntry(observer, false, 0);

  // One that is back before the delay is over tells nothing.
  document.SetStyle(u"target", u"position: absolute; top: 0");
  document.RunFrame();
  document.SetStyle(u"target", u"position: absolute; top: 3000px");
  document.RunFrame();
  g_later = base::Seconds(2);
  document.RunTasks();
  EXPECT_TRUE(document.WaitsForFrame());
  document.RunFrameAndTasks();
  EXPECT_FALSE(observer.TakeEntry());
  g_later = base::Seconds(3);
  document.RunTasks();
  EXPECT_FALSE(document.WaitsForFrame());
}

// What an observer costs its document: a layout in the frame after it came, and
// one in the frame after each change or scroll.
TEST(IntersectionObserverTest, Frames) {
  ObservedDocument document(
      u"<!doctype html><div id=a style='height: 100px'></div>"
      u"<div id=b style='height: 2000px'></div>");
  const TestObserver observer(document);
  EXPECT_FALSE(document.WaitsForFrame());
  observer.Observe(document.ById(u"a"));
  observer.Observe(document.ById(u"b"));
  EXPECT_FALSE((*document).IsLaidOut());
  document.RunFrameAndTasks();
  EXPECT_TRUE((*document).IsLaidOut());
  EXPECT_TRUE(observer.Calls() == std::vector<int>({2}));
  EXPECT_FALSE(document.WaitsForFrame());
  Element& viewport = *(**document).DocumentElement();
  viewport.SetScrollTop(50);
  EXPECT_TRUE(document.WaitsForFrame());
  document.RunFrameAndTasks();
  EXPECT_TRUE(observer.Calls() == std::vector<int>({2}));
  viewport.SetScrollTop(500);
  document.RunFrameAndTasks();
  EXPECT_TRUE(observer.Calls() == std::vector<int>({2, 1}));
}

// An observer of the DOM's own hears within the frame, before the task that
// tells a page's, and may end what it observes meanwhile.
TEST(IntersectionObserverTest, ObserverOfTheDom) {
  struct Heard {
    // Each target's id, with + if it intersects.
    std::vector<std::string> entries;
    cppgc::Persistent<IntersectionObserver> observer;
  };

  ObservedDocument document(
      u"<!doctype html><div id=a style='height: 2000px'></div>"
      u"<div id=b style='height: 100px'></div>");
  Element& a = document.ById(u"a");
  Element& b = document.ById(u"b");
  Heard heard;
  IntersectionObserver::Params params;
  params.thresholds = {std::numeric_limits<float>::min()};
  heard.observer = IntersectionObserver::Create(
      **document,
      base::BindRepeating(
          [](Heard* heard,
             const HeapVector<IntersectionObserverEntry>& entries) {
            for (size_t i = 0; i < entries.size(); ++i) {
              Element& target = *entries[i]->Target();
              const bool is_intersecting = entries[i]->IsIntersecting();
              heard->entries.push_back(
                  base::StrCat({base::UTF16ToUTF8(*target.FindAttribute(u"id")),
                                is_intersecting ? "+" : "-"}));
              if (is_intersecting) {
                heard->observer->Unobserve(target);
              }
            }
          },
          base::Unretained(&heard)),
      std::move(params));
  EXPECT_FALSE(heard.observer->IsForScript());
  const TestObserver page_observer(document);
  EXPECT_TRUE(page_observer->IsForScript());
  page_observer.Observe(b);
  heard.observer->Observe(a);
  heard.observer->Observe(b);
  EXPECT_TRUE(document.WaitsForFrame());

  document.RunFrame();
  EXPECT_TRUE(heard.entries == std::vector<std::string>({"a+", "b-"}));
  EXPECT_TRUE(page_observer.Calls().empty());
  document.RunTasks();
  EXPECT_TRUE(page_observer.Calls() == std::vector<int>({1}));

  Element& viewport = *(**document).DocumentElement();
  viewport.SetScrollTop(3000);
  document.RunFrame();
  EXPECT_TRUE(heard.entries == std::vector<std::string>({"a+", "b-", "b+"}));
  EXPECT_FALSE(heard.observer->HasObservations());

  viewport.SetScrollTop(0);
  document.RunFrameAndTasks();
  EXPECT_EQ(heard.entries.size(), 3u);

  heard.observer->Observe(b);
  heard.observer->Disconnect();
  document.RunFrameAndTasks();
  EXPECT_EQ(heard.entries.size(), 3u);
}

TEST(IntersectionObserverTest, TrackVisibilityInit) {
  const ObservedDocument document(u"<!doctype html>");
  IntersectionObserverInit init;
  EXPECT_FALSE(TestObserver(document, init)->TrackVisibility());

  // This should fail because no delay is set.
  init.track_visibility = true;
  EXPECT_FALSE(ErrorOf(document, init).empty());
  // This should fail because the delay is < 100.
  init.delay = 99;
  EXPECT_FALSE(ErrorOf(document, init).empty());

  init.delay = 101;
  const TestObserver observer(document, init);
  EXPECT_TRUE(observer.Error().empty());
  EXPECT_TRUE(observer->TrackVisibility());
}

TEST(IntersectionObserverTest, BasicOcclusion) {
  ObservedDocument document(
      uR"HTML(
    <style>
      div {
        width: 100px;
        height: 100px;
      }
    </style>
    <div id='target'>
      <div id='child'></div>
    </div>
    <div id='occluder'></div>
  )HTML");
  const TestObserver observer(document, WithVisibility());
  observer.Observe(document.ById(u"target"));
  ExpectVisibilityInNextFrame(document, observer, true);

  document.SetStyle(u"occluder", u"margin-top: -10px");
  ExpectVisibilityInNextFrame(document, observer, false);

  // Zero-opacity objects should not count as occluding.
  document.SetStyle(u"occluder", u"margin-top: -10px; opacity: 0");
  ExpectVisibilityInNextFrame(document, observer, true);

  // A change of what paints alone, which only an observer like this looks at.
  document.SetStyle(u"occluder", u"box-shadow: 0 -10px red");
  ExpectVisibilityInNextFrame(document, observer, false);
}

TEST(IntersectionObserverTest, TableRowOcclusion) {
  // The target is occluded by the drop-shadow of the table row.
  TestFirstVisibility(
      uR"HTML(
    <style>
      #target {
        width: 100px;
        height: 100px;
      }
      #table {
        position: absolute;
        left: 200px;
        top: 0;
        visibility: hidden;
        border-collapse: collapse;
      }
      #row {
        filter: drop-shadow(-200px 0 0 black);
      }
      #cell {
        visibility: visible;
        width: 100px;
        height: 100px;
        background: black;
      }
    </style>
    <div id='target'></div>
    <table id='table'>
      <tr id='row'>
        <td id='cell'></td>
      </tr>
    </table>
  )HTML",
      false);
}

TEST(IntersectionObserverTest, Preserve3DOcclusion) {
  // #target is occluded by #occluder which is in front of it (z=5 vs z=0).
  TestFirstVisibility(
      uR"HTML(
    <style>
      #GP {
        transform: translateX(0);
        transform-style: preserve-3d;
      }
      #TC {
        position: absolute;
        width: 1px; height: 1px;
        transform: translateZ(5px);
        transform-style: preserve-3d;
      }
      #L {
        position: absolute;
        width: 1px; height: 1px;
        isolation: isolate;
      }
      #occluder, #target {
        position: absolute;
        left: 100px; top: 100px;
        width: 100; height: 100;
      }
    </style>
    <div id="GP">
      <div id="TC">
        <div>
          <div id="L">
            <div id="occluder"></div>
          </div>
        </div>
      </div>
      <div id="target"></div>
    </div>
  )HTML",
      false);
}

TEST(IntersectionObserverTest, TableCellOcclusion) {
  // The target is occluded by the drop-shadow of the table cell.
  TestFirstVisibility(
      uR"HTML(
    <style>
      #target {
        width: 100px;
        height: 100px;
      }
      #table {
        position: absolute;
        left: 200px;
        top: 0;
        border-collapse: collapse;
      }
      #cell {
        visibility: hidden;
        filter: drop-shadow(-200px 0 0 black);
      }
      #child {
        visibility: visible;
        width: 100px;
        height: 100px;
        background: black;
      }
    </style>
    <div id='target'></div>
    <table id='table'>
      <tr>
        <td id='cell'><div id='child'></div></td>
      </tr>
    </table>
  )HTML",
      false);
}

TEST(IntersectionObserverTest, TableHeaderGroupOcclusion) {
  // The target is occluded by the drop-shadow of the table header group
  // (thead).
  TestFirstVisibility(
      uR"HTML(
    <style>
      #target {
        width: 100px;
        height: 100px;
      }
      #table {
        position: absolute;
        left: 200px;
        top: 0;
        visibility: hidden;
        border-collapse: collapse;
      }
      #header {
        filter: drop-shadow(-200px 0 0 black);
      }
      #cell {
        visibility: visible;
        width: 100px;
        height: 100px;
        background: black;
      }
    </style>
    <div id='target'></div>
    <table id='table'>
      <thead id='header'>
        <tr>
          <td id='cell'></td>
        </tr>
      </thead>
    </table>
  )HTML",
      false);
}

TEST(IntersectionObserverTest, TableOcclusion) {
  // The target is occluded by the drop-shadow of the table.
  TestFirstVisibility(
      uR"HTML(
    <style>
      #target {
        width: 100px;
        height: 100px;
      }
      #table {
        position: absolute;
        left: 200px;
        top: 0;
        visibility: hidden;
        border-collapse: collapse;
        filter: drop-shadow(-200px 0 0 black);
      }
      #cell {
        visibility: visible;
        width: 100px;
        height: 100px;
        background: black;
      }
    </style>
    <div id='target'></div>
    <table id='table'>
      <tr>
        <td id='cell'></td>
      </tr>
    </table>
  )HTML",
      false);
}

TEST(IntersectionObserverTest, BasicOpacity) {
  ObservedDocument document(
      uR"HTML(
    <style>
      div {
        width: 100px;
        height: 100px;
      }
    </style>
    <div id='transparent'>
      <div id='target'></div>
    </div>
  )HTML");
  const TestObserver observer(document, WithVisibility());
  observer.Observe(document.ById(u"target"));
  ExpectVisibilityInNextFrame(document, observer, true);

  document.SetStyle(u"transparent", u"opacity: 0.99");
  ExpectVisibilityInNextFrame(document, observer, false);
}

TEST(IntersectionObserverTest, BasicTransform) {
  ObservedDocument document(
      uR"HTML(
    <style>
      div {
        width: 100px;
        height: 100px;
      }
    </style>
    <div id='transformed'>
      <div id='target'></div>
    </div>
  )HTML");
  const TestObserver observer(document, WithVisibility());
  observer.Observe(document.ById(u"target"));
  ExpectVisibilityInNextFrame(document, observer, true);

  // 2D translations and proportional upscaling is permitted.
  document.SetStyle(u"transformed",
                    u"transform: translateX(10px) translateY(20px) scale(2)");
  g_later += base::Seconds(1);
  document.RunFrameAndTasks();
  EXPECT_FALSE(observer.TakeEntry());

  // Any other transform is not permitted.
  document.SetStyle(u"transformed", u"transform: skewX(10deg)");
  ExpectVisibilityInNextFrame(document, observer, false);
}

}  // namespace mitto
