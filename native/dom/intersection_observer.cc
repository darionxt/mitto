// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/intersection_observer.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>
#include <variant>

#include "base/check_op.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_intersection_observer.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/element_intersection_observer_data.h"
#include "mitto/dom/intersection_observer_controller.h"
#include "mitto/dom/intersection_observer_entry.h"
#include "mitto/dom/node.h"
#include "mitto/dom/observer_callback.h"
#include "mitto/dom/script_values.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

// https://w3c.github.io/IntersectionObserver/#parse-a-margin
//
// The lengths of `margin_parameter`, at most four, as CSS's margin has them:
//
// "1px" = top/right/bottom/left
// "1px 2px" = top/bottom left/right
// "1px 2px 3px" = top left/right bottom
// "1px 2px 3px 4px" = top left right bottom
std::vector<Length> ParseMargin(std::u16string_view margin_parameter,
                                bindings::ExceptionState& exception_state,
                                std::string_view margin_name) {
  std::vector<Length> margin;
  CssTokenStream stream(margin_parameter);
  stream.ConsumeWhitespace();
  while (!stream.AtEnd()) {
    if (margin.size() == 4) {
      exception_state.ThrowDOMException(
          "SyntaxError", base::StrCat({"Extra text found at the end of ",
                                       margin_name, "Margin."}));
      break;
    }
    const CssToken& token = stream.Peek();
    if (token.type == CssTokenType::kPercentage) {
      margin.push_back(Length::Percent(token.numeric_value));
    } else if (token.type == CssTokenType::kDimension &&
               CssUnitCategoryOf(token.unit) == CssUnitCategory::kLength) {
      const double pixels =
          token.numeric_value * ConversionToCanonicalUnits(token.unit);
      margin.push_back(
          Length::Fixed(base::saturated_cast<int>(std::floor(pixels))));
    } else {
      exception_state.ThrowDOMException(
          "SyntaxError",
          base::StrCat({margin_name,
                        "Margin must be specified in absolute length units or "
                        "percent."}));
      break;
    }
    stream.ConsumeIncludingWhitespace();
  }
  return margin;
}

std::vector<float> ParseThresholds(
    const std::variant<double, std::vector<double>>& threshold_parameter,
    bindings::ExceptionState& exception_state) {
  std::vector<float> thresholds;
  if (const auto* const threshold = std::get_if<double>(&threshold_parameter)) {
    thresholds.push_back(base::saturated_cast<float>(*threshold));
  } else {
    for (const double value :
         std::get<std::vector<double>>(threshold_parameter)) {
      thresholds.push_back(base::saturated_cast<float>(value));
    }
  }
  if (thresholds.empty()) {
    thresholds.push_back(0.f);
  }
  if (std::ranges::any_of(thresholds, [](float threshold) {
        return std::isnan(threshold) || threshold < 0.0 || threshold > 1.0;
      })) {
    exception_state.ThrowRangeError(
        "Threshold values must be numbers between 0 and 1");
  }
  std::ranges::sort(thresholds);
  return thresholds;
}

// Returns a list of 4 margins (top, right, bottom, left) following
// https://drafts.csswg.org/css-box-4/#margin-shorthand
std::vector<Length> NormalizeMargins(const std::vector<Length>& margins) {
  switch (margins.size()) {
    case 0:
      return std::vector<Length>(4, Length::Fixed(0));
    case 1:
      return std::vector<Length>(4, margins[0]);
    case 2:
      return {margins[0], margins[1], margins[0], margins[1]};
    case 3:
      return {margins[0], margins[1], margins[2], margins[1]};
    case 4:
      return margins;
  }
  NOTREACHED();
}

std::vector<Length> NormalizeScrollMargins(const std::vector<Length>& margins) {
  std::vector<Length> normalized_margins = NormalizeMargins(margins);
  if (std::ranges::all_of(normalized_margins, &Length::IsZero)) {
    return {};
  }
  return normalized_margins;
}

std::u16string StringifyMargin(const std::vector<Length>& margin) {
  if (margin.empty()) {
    return u"0px 0px 0px 0px";
  }
  DCHECK_EQ(margin.size(), 4u);
  std::u16string text;
  for (const Length& length : margin) {
    if (!text.empty()) {
      text += u' ';
    }
    if (length.IsPercent()) {
      text += SixDigitNumberText(length.Percent());
      text += u'%';
    } else {
      text +=
          base::NumberToString16(base::saturated_cast<int>(length.Pixels()));
      text += u"px";
    }
  }
  return text;
}

}  // namespace

IntersectionObserver::Params::Params() = default;
IntersectionObserver::Params::Params(Params&& other) = default;
IntersectionObserver::Params::~Params() = default;

// static
IntersectionObserver* IntersectionObserver::Create(
    v8::Local<v8::Function> callback,
    const bindings::IntersectionObserverInit& init,
    bindings::ExceptionState& exception_state) {
  Node* root = nullptr;
  if (init.root) {
    root = std::visit([](auto* node) -> Node* { return node; }, *init.root);
  }

  Params params;
  params.delay = base::Milliseconds(init.delay);
  params.track_visibility = init.track_visibility;
  if (params.track_visibility && params.delay < base::Milliseconds(100)) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "To enable the 'trackVisibility' option, you must also use a "
        "'delay' option with a value of at least 100. Visibility is more "
        "expensive to compute than the basic intersection; enabling this "
        "option may negatively affect your page's performance. Please make "
        "sure you *really* need visibility tracking before enabling the "
        "'trackVisibility' option.");
    return nullptr;
  }
  params.root_margin =
      NormalizeMargins(ParseMargin(init.root_margin, exception_state, "root"));
  if (exception_state.HadException()) {
    return nullptr;
  }
  params.scroll_margin = NormalizeScrollMargins(
      ParseMargin(init.scroll_margin, exception_state, "scroll"));
  if (exception_state.HadException()) {
    return nullptr;
  }
  params.thresholds = ParseThresholds(init.threshold, exception_state);
  if (exception_state.HadException()) {
    return nullptr;
  }

  if (params.track_visibility) {
    bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
        ->ReportKnownGapOfBehaviour(
            "IntersectionObserverEntry.prototype.isVisible");
  }
  auto* const observer = bindings::MakeGarbageCollected<IntersectionObserver>(
      callback, Window::Current(), root, std::move(params));
  // One that leaves its document and comes back is a root again.
  if (init.root) {
    if (Element* const* const element = std::get_if<Element*>(&*init.root)) {
      (*element)->EnsureIntersectionObserverData().AddObserver(*observer);
    }
  }
  return observer;
}

// static
IntersectionObserver* IntersectionObserver::Create(const Document& document,
                                                   EventCallback callback,
                                                   Params params) {
  return bindings::MakeGarbageCollected<IntersectionObserver>(
      std::move(callback), *document.DefaultView(), std::move(params));
}

IntersectionObserver::IntersectionObserver(v8::Local<v8::Function> callback,
                                           Window& window,
                                           Node* root,
                                           Params params)
    : callback_(v8::Isolate::GetCurrent(), callback),
      realms_(v8::Isolate::GetCurrent(), callback),
      window_(&window),
      root_(root),
      root_margin_(std::move(params.root_margin)),
      scroll_margin_(std::move(params.scroll_margin)),
      thresholds_(std::move(params.thresholds)),
      delay_(params.delay),
      root_is_implicit_(!root),
      track_visibility_(params.track_visibility) {}

IntersectionObserver::IntersectionObserver(EventCallback callback,
                                           Window& window,
                                           Params params)
    : event_callback_(std::move(callback)),
      window_(&window),
      root_margin_(std::move(params.root_margin)),
      scroll_margin_(std::move(params.scroll_margin)),
      thresholds_(std::move(params.thresholds)),
      delay_(params.delay),
      root_is_implicit_(true),
      track_visibility_(params.track_visibility) {}

IntersectionObserver::~IntersectionObserver() = default;

const bindings::WrapperTypeInfo* IntersectionObserver::GetWrapperTypeInfo()
    const {
  return &bindings::V8IntersectionObserver::kWrapperTypeInfo;
}

void IntersectionObserver::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(callback_);
  visitor->Trace(window_);
  visitor->Trace(root_);
  visitor->Trace(tracker_);
  observations_.Trace(visitor);
  active_observations_.Trace(visitor);
  taken_entries_.Trace(visitor);
}

std::u16string IntersectionObserver::RootMargin() const {
  return StringifyMargin(root_margin_);
}

std::u16string IntersectionObserver::ScrollMargin() const {
  return StringifyMargin(scroll_margin_);
}

v8::Local<v8::Value> IntersectionObserver::Thresholds() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  std::vector<v8::Local<v8::Value>> thresholds;
  thresholds.reserve(thresholds_.size());
  for (const float threshold : thresholds_) {
    thresholds.push_back(v8::Number::New(isolate, threshold));
  }
  return FrozenArray(isolate, thresholds);
}

double IntersectionObserver::Delay() const {
  return delay_.InMilliseconds();
}

void IntersectionObserver::Observe(Element* target,
                                   bindings::ExceptionState& exception_state) {
  Observe(*target);
}

void IntersectionObserver::Unobserve(
    Element* target,
    bindings::ExceptionState& exception_state) {
  Unobserve(*target);
}

void IntersectionObserver::Disconnect(
    bindings::ExceptionState& exception_state) {
  Disconnect();
}

void IntersectionObserver::Observe(Element& target) {
  // Held here, as the collector may run below.
  Node* const root = Root();
  if (!root && !RootIsImplicit()) {
    return;
  }
  ElementIntersectionObserverData& data =
      target.EnsureIntersectionObserverData();
  if (data.GetObservationFor(*this)) {
    return;
  }
  auto* const observation =
      bindings::MakeGarbageCollected<IntersectionObservation>(
          *this, root ? *root : target, target);
  data.AddObservation(*observation);
  observations_.PushBackInPlaceOfGone(observation);
  if (Window* const window =
          root ? root->GetDocument().DefaultView() : nullptr) {
    window->EnsureIntersectionObserverController().AddTrackedObserver(*this);
  }
  if (Window* const window = target.GetDocument().DefaultView()) {
    IntersectionObserverController& controller =
        window->EnsureIntersectionObserverController();
    controller.AddTrackedObservation(*observation);
    // The IntersectionObserver spec requires that at least one observation be
    // recorded after observe() is called.
    controller.RequestUpdate();
  }
}

void IntersectionObserver::Unobserve(Element& target) {
  ElementIntersectionObserverData* const data =
      target.GetIntersectionObserverData();
  IntersectionObservation* const observation =
      data ? data->GetObservationFor(*this) : nullptr;
  if (!observation) {
    return;
  }
  observation->Disconnect();
  active_observations_.EraseIf(
      [observation](const auto* active) { return active == observation; });
  // A page that stops with each of many targets, as one that loads what comes
  // into view does, so drops half of the list at a time.
  if (++ended_observations_ > observations_.size() / 2) {
    HasObservations();
  }
}

void IntersectionObserver::Disconnect() {
  for (size_t i = 0; i < observations_.size(); ++i) {
    IntersectionObservation* const observation = observations_[i];
    if (observation && observation->Observer()) {
      observation->Disconnect();
    }
  }
  observations_.clear();
  active_observations_.clear();
  ended_observations_ = 0;
}

std::vector<IntersectionObserverEntry*> IntersectionObserver::TakeRecords(
    bindings::ExceptionState& exception_state) {
  TakeEntries();
  return taken_entries_.ToStdVector();
}

Window* IntersectionObserver::GetWindow() const {
  Window* const window = window_.Get();
  return window && window->HasContext() ? window : nullptr;
}

bool IntersectionObserver::HasObservations() {
  observations_.EraseIf([](const IntersectionObservation* observation) {
    return !observation || !observation->Observer();
  });
  ended_observations_ = 0;
  return !observations_.empty();
}

void IntersectionObserver::ComputeIntersections(
    IntersectionObservation::ComputeFlags flags,
    ComputeIntersectionsContext& context) {
  for (size_t i = 0; i < observations_.size(); ++i) {
    if (IntersectionObservation* const observation = observations_[i]) {
      observation->ComputeIntersection(flags, context);
    }
  }
}

void IntersectionObserver::ReportUpdates(IntersectionObservation& observation) {
  active_observations_.push_back(&observation);
  if (!is_scheduled_) {
    is_scheduled_ = true;
    GetWindow()->EnsureIntersectionObserverController().ScheduleForDelivery(
        *this);
  }
}

void IntersectionObserver::Deliver() {
  is_scheduled_ = false;
  TakeEntries();
  if (taken_entries_.empty()) {
    return;
  }
  if (!IsForScript()) {
    event_callback_.Run(taken_entries_);
    taken_entries_.clear();
    return;
  }
  // The observer holds the entries while their wrappers are made, which hold
  // them from then on, as the callback may take records too.
  std::vector<bindings::ScriptWrappable*> entries;
  entries.reserve(taken_entries_.size());
  for (IntersectionObserverEntry* const entry : taken_entries_.ToStdVector()) {
    entries.push_back(entry);
  }
  InvokeObserverCallback(callback_, realms_, entries, *this);
  taken_entries_.clear();
}

void IntersectionObserver::TakeEntries() {
  // The bindings make the wrappers of what takeRecords() gives once it returns,
  // which can run the collector.
  taken_entries_.clear();
  // ProcessCustomWeakness(): what an observer has yet to tell goes with its
  // root.
  if (!RootIsValid()) {
    Disconnect();
  }
  for (size_t i = 0; i < observations_.size(); ++i) {
    if (IntersectionObservation* const observation = observations_[i]) {
      observation->TakeRecords(taken_entries_);
    }
  }
  active_observations_.clear();
}

}  // namespace mitto
