// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/resize_observer/resize_observer_test.cc
//
// The frames are those of ShownDocument, which the tests run themselves.
// tests/resize_observer_cases.js has what a page's scripts see of them.

#include "mitto/dom/resize_observer.h"

#include <stddef.h>

#include <string>
#include <string_view>
#include <vector>

#include "base/functional/bind.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_rect_read_only.h"
#include "mitto/dom/element.h"
#include "mitto/dom/resize_observation.h"
#include "mitto/dom/resize_observer_controller.h"
#include "mitto/dom/resize_observer_entry.h"
#include "mitto/dom/resize_observer_utilities.h"
#include "mitto/dom/window.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/test/dom/shown_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-external.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace {

constexpr size_t kDepthBottom = ResizeObserverController::kDepthBottom;

// An observer in the window of `document`, which notes how many entries each of
// its calls got.
class CountingObserver {
 public:
  explicit CountingObserver(const ShownDocument& document) {
    const v8::Local<v8::Context> context = document.Context();
    const v8::Context::Scope context_scope(context);
    const v8::Local<v8::Function> callback =
        v8::Function::New(context, &CountingObserver::Count,
                          v8::External::New(v8::Isolate::GetCurrent(), this,
                                            v8::kExternalPointerTypeTagDefault))
            .ToLocalChecked();
    observer_ = ResizeObserver::Create(callback);
  }
  CountingObserver(const CountingObserver&) = delete;
  CountingObserver& operator=(const CountingObserver&) = delete;
  ~CountingObserver() = default;

  ResizeObserver& operator*() const { return *observer_; }
  ResizeObserver* operator->() const { return observer_.Get(); }

  const std::vector<int>& Calls() const { return calls_; }

 private:
  static void Count(const v8::FunctionCallbackInfo<v8::Value>& info) {
    static_cast<CountingObserver*>(info.Data().As<v8::External>()->Value(
                                       v8::kExternalPointerTypeTagDefault))
        ->calls_.push_back(static_cast<int>(info[0].As<v8::Array>()->Length()));
  }

  cppgc::Persistent<ResizeObserver> observer_;
  std::vector<int> calls_;
};

cppgc::Persistent<ResizeObservation> Observe(
    const ShownDocument& document,
    std::u16string_view id,
    const CountingObserver& observer,
    ResizeObserverBoxOptions box = ResizeObserverBoxOptions::kContentBox) {
  return bindings::MakeGarbageCollected<ResizeObservation>(document.ById(id),
                                                           *observer, box);
}

// Whether `observation` has a target of this size that it has yet to tell of,
// and none once it has.
void ExpectNewSize(ResizeObservation& observation,
                   int inline_size,
                   int block_size) {
  EXPECT_TRUE(observation.ObservationSizeOutOfSync());
  const LogicalSize size = observation.ComputeTargetSize();
  EXPECT_EQ(size.inline_size.ToInt(), inline_size);
  EXPECT_EQ(size.block_size.ToInt(), block_size);
  observation.SetObservationSize(size);
  EXPECT_FALSE(observation.ObservationSizeOutOfSync());
}

bindings::ResizeObserverOptions BorderBox() {
  bindings::ResizeObserverOptions options;
  options.box = u"border-box";
  return options;
}

}  // namespace

// One that no page made hears of the size of each target, and nothing of an
// inline box that lines break if it has no use for those.
TEST(ResizeObserverTest, SizesWithoutInlineBoxes) {
  ShownDocument document(
      u"<body><div id=a style='width: 40px; height: 20px'></div><span id=b>t"
      u"</span><span id=c style='display: inline-block; width: 7px'></span>");
  std::vector<LogicalSize> sizes;
  const cppgc::Persistent<ResizeObserver> observer =
      ResizeObserver::CreateBeforeOthers(
          *(*document).DefaultView(),
          base::BindRepeating(
              [](std::vector<LogicalSize>* sizes, Element& target,
                 const LogicalSize& size) { sizes->push_back(size); },
              base::Unretained(&sizes)),
          ResizeObserver::InlineBoxes::kSkip);
  observer->Observe(&document.ById(u"a"));
  observer->Observe(&document.ById(u"b"));
  observer->Observe(&document.ById(u"c"));
  document.RunFrame();
  ASSERT_EQ(sizes.size(), 2u);
  EXPECT_TRUE(sizes[0] == LogicalSize(LayoutUnit(40), LayoutUnit(20)));
  EXPECT_TRUE(sizes[1].inline_size == LayoutUnit(7));

  document.SetStyle(u"a", u"width: 40px; height: 30px");
  document.RunFrame();
  ASSERT_EQ(sizes.size(), 3u);
  EXPECT_TRUE(sizes[2] == LogicalSize(LayoutUnit(40), LayoutUnit(30)));

  observer->Unobserve(&document.ById(u"a"));
  document.SetStyle(u"a", u"width: 40px; height: 20px");
  document.RunFrame();
  EXPECT_EQ(sizes.size(), 3u);
}

TEST(ResizeObserverTest, ContentBox) {
  const ShownDocument document(
      u"<div id=a style='width: 100px; height: 100px'>yo</div>"
      u"<svg height=200 width=200><circle id=b cx=100 cy=100 r=100 /></svg>");
  const CountingObserver observer(document);
  (*document).UpdateStyleAndLayout();
  const cppgc::Persistent<ResizeObservation> a =
      Observe(document, u"a", observer);
  const cppgc::Persistent<ResizeObservation> b =
      Observe(document, u"b", observer);
  ExpectNewSize(*a, 100, 100);
  ExpectNewSize(*b, 200, 200);
  EXPECT_EQ(b->TargetDepth() - a->TargetDepth(), 1u);
}

TEST(ResizeObserverTest, BorderBox) {
  const ShownDocument document(
      u"<div id=a style='width: 100px; height: 100px; padding: 5px'>yo</div>");
  const CountingObserver observer(document);
  (*document).UpdateStyleAndLayout();
  ExpectNewSize(
      *Observe(document, u"a", observer, ResizeObserverBoxOptions::kBorderBox),
      110, 110);
}

TEST(ResizeObserverTest, DevicePixelContentBox) {
  const ShownDocument document(
      u"<div id=a style='width: 100px; height: 100px'>yo</div>"
      u"<div style='zoom: 3'><div id=b style='width: 50px; height: 30px'>"
      u"</div></div>");
  const CountingObserver observer(document);
  (*document).UpdateStyleAndLayout();
  constexpr auto kPixels = ResizeObserverBoxOptions::kDevicePixelContentBox;
  ExpectNewSize(*Observe(document, u"a", observer, kPixels), 100, 100);
  ExpectNewSize(*Observe(document, u"b", observer, kPixels), 150, 90);
}

TEST(ResizeObserverTest, BoxOverwrite) {
  const ShownDocument document(
      u"<div id=a style='width: 100px; height: 100px'>yo</div>");
  const CountingObserver observer(document);
  EXPECT_EQ(observer->GatherObservations(0), kDepthBottom);
  observer->Observe(&document.ById(u"a"));
  (*document).UpdateStyleAndLayout();
  EXPECT_EQ(observer->GatherObservations(0), size_t{3});
  observer->ClearObservations();
  // One of another box is new, though it is as large.
  observer->Observe(&document.ById(u"a"), BorderBox());
  EXPECT_EQ(observer->GatherObservations(0), size_t{3});
  observer->DeliverObservations();
  EXPECT_EQ(observer.Calls().size(), size_t{1});
  EXPECT_EQ(observer->GatherObservations(0), kDepthBottom);
  observer->Observe(&document.ById(u"a"), BorderBox());
  EXPECT_EQ(observer->GatherObservations(0), kDepthBottom);
}

// A target whose document lost its frame has no size any more, which nobody can
// be told of.
TEST(ResizeObserverTest, FrameIsGone) {
  const ShownDocument document(
      u"<div id=a style='width: 100px; height: 100px'></div>");
  const CountingObserver observer(document);
  observer->Observe(&document.ById(u"a"));
  (*document).UpdateStyleAndLayout();
  EXPECT_EQ(observer->GatherObservations(0), size_t{3});
  observer->DeliverObservations();
  EXPECT_EQ(observer.Calls().size(), size_t{1});
  EXPECT_EQ(observer->GatherObservations(0), kDepthBottom);
  // As PageFrame::DetachWindow() leaves it.
  Window& window = *(*document).DefaultView();
  window.SetTimers(nullptr);
  window.SetAnimationFrames(nullptr);
  observer->UpdateLayoutOfTargets();
  EXPECT_EQ(observer->GatherObservations(0), size_t{3});
  observer->DeliverObservations();
  EXPECT_EQ(observer.Calls().size(), size_t{1});
  EXPECT_FALSE(document.ById(u"a").GetLayoutObject());
}

TEST(ResizeObserverTest, NonBoxTarget) {
  const ShownDocument document(u"<span id=a>yo</span>");
  (*document).UpdateStyleAndLayout();
  const v8::Context::Scope context_scope(document.Context());
  const cppgc::Persistent<ResizeObserverEntry> entry(
      bindings::MakeGarbageCollected<ResizeObserverEntry>(document.ById(u"a")));
  EXPECT_EQ(entry->ContentRect()->Width(), 0.0);
  EXPECT_EQ(entry->ContentRect()->Height(), 0.0);
}

// What an observer costs its document: a layout in the frame after it came, and
// one in the frame after each change.
TEST(ResizeObserverTest, Frames) {
  ShownDocument document(
      u"<div id=a style='width: 100px; height: 100px'></div>"
      u"<div id=b style='width: 100px; height: 100px'></div>");
  const CountingObserver observer(document);
  EXPECT_FALSE(document.WaitsForFrame());
  observer->Observe(&document.ById(u"a"));
  observer->Observe(&document.ById(u"b"));
  EXPECT_TRUE(document.WaitsForFrame());
  EXPECT_FALSE(document.IsLaidOut());
  document.RunFrame();
  EXPECT_TRUE(document.IsLaidOut());
  EXPECT_TRUE(observer.Calls() == std::vector<int>({2}));
  EXPECT_FALSE(document.WaitsForFrame());
  document.SetStyle(u"a", u"width: 200px; height: 100px");
  EXPECT_TRUE(document.WaitsForFrame());
  document.RunFrame();
  EXPECT_TRUE(observer.Calls() == std::vector<int>({2, 1}));
  // A change that leaves the sizes as they were.
  document.SetStyle(u"a", u"width: 200px; height: 100px; color: red");
  document.RunFrame();
  EXPECT_TRUE(observer.Calls() == std::vector<int>({2, 1}));
  observer->Unobserve(&document.ById(u"a"));
  document.SetStyle(u"a", u"width: 300px; height: 100px");
  document.RunFrame();
  EXPECT_TRUE(observer.Calls() == std::vector<int>({2, 1}));
  // Nothing is observed any more, so the frames are over.
  observer->Disconnect();
  document.SetStyle(u"b", u"width: 300px; height: 100px");
  document.RunFrame();
  document.SetStyle(u"b", u"width: 400px; height: 100px");
  EXPECT_FALSE(document.WaitsForFrame());
}

// One that no page made hears first, though a page made its own before.
TEST(ResizeObserverTest, BeforeOthers) {
  ShownDocument document(
      u"<div id=a style='width: 100px; height: 100px'></div>");
  const CountingObserver observer(document);
  observer->Observe(&document.ById(u"a"));
  // How often the page's one was called before each call of the other one.
  std::vector<size_t> calls;
  const cppgc::Persistent<ResizeObserver> first =
      ResizeObserver::CreateBeforeOthers(
          *(*document).DefaultView(),
          base::BindRepeating(
              [](std::vector<size_t>* calls, const CountingObserver* observer,
                 Element* expected, Element& target, const LogicalSize& size) {
                EXPECT_TRUE(&target == expected);
                calls->push_back(observer->Calls().size());
              },
              base::Unretained(&calls), base::Unretained(&observer),
              base::Unretained(&document.ById(u"a"))));
  first->Observe(&document.ById(u"a"));
  document.RunFrame();
  EXPECT_TRUE(calls == std::vector<size_t>({0}));
  EXPECT_TRUE(observer.Calls() == std::vector<int>({1}));
  document.SetStyle(u"a", u"width: 200px; height: 100px");
  document.RunFrame();
  EXPECT_TRUE(calls == std::vector<size_t>({0, 1}));
  EXPECT_TRUE(observer.Calls() == std::vector<int>({1, 1}));
  first->Unobserve(&document.ById(u"a"));
  document.SetStyle(u"a", u"width: 300px; height: 100px");
  document.RunFrame();
  EXPECT_EQ(calls.size(), size_t{2});
  EXPECT_TRUE(observer.Calls() == std::vector<int>({1, 1, 1}));
}

}  // namespace mitto
