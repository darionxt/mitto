// Copyright 2014 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/media_query_list.h"

#include <optional>
#include <utility>

#include "base/functional/bind.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_media_query_list.h"
#include "mitto/css/css_token.h"
#include "mitto/css/media_query_evaluator.h"
#include "mitto/css/media_values.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/media_query_list_listener.h"
#include "mitto/dom/media_query_matcher.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/window.h"
#include "mitto/layout/adjust_for_absolute_zoom.h"
#include "mitto/page_messages.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/size_f.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

constexpr char16_t kChange[] = u"change";

// Chrome's screen_info.depth_per_component for a display of 8 bits a channel,
// which a Machine has: it holds no wide-gamut or HDR display.
constexpr int kColorBitsPerComponent = 8;

// What Chrome's bars take of a maximised window's height, in device-independent
// pixels at every scale: a tab strip of 41 and a toolbar of 46.
// Upstream: chrome/browser/ui/layout_constants.cc
constexpr int kMaximisedBars = 87;

// The page area of Chrome's window in CSS pixels, as Blink divides its whole
// pixels of the display by the scale. The Machine holds window.innerHeight,
// which rounds that, so two heights can have the same one, such as 912 and 913
// pixels at 125% with 730. A maximised window tells which it is: its page area
// is a whole number of device-independent pixels high, and the browser rounds
// up what that is in pixels.
// Upstream: content/browser/renderer_host/render_widget_host_view_base.cc
gfx::SizeF PageAreaOf(const PageStart& start) {
  const auto scale = static_cast<float>(start.scale);
  gfx::Size pixels(base::ClampRound(start.viewport_width * scale),
                   base::ClampRound(start.viewport_height * scale));
  if (start.window_state == WindowState::kMaximised) {
    const int height =
        gfx::ScaleToCeiledSize(
            gfx::Size(0, start.window_height - kMaximisedBars), scale)
            .height();
    if (AdjustForAbsoluteZoom::AdjustInt(height, scale) ==
        start.viewport_height) {
      pixels.set_height(height);
    }
  }
  return gfx::ScaleSize(gfx::SizeF(pixels), 1 / scale);
}

// How large `unit` is in the initial font of `document`, in CSS pixels.
double SizeOfInitialFont(const cppgc::WeakPersistent<Document>& document,
                         CssUnit unit) {
  return document
             ? document->EnsureStyleEngineOfWindow().SizeOfInitialFont(unit)
             : 0;
}

// The element that holds the window's frame, or null.
HTMLFrameOwnerElement* OwnerOf(const Window& window) {
  const Frame* const frame = window.GetFrame();
  return frame ? frame->Owner() : nullptr;
}

// What Chrome on Windows gives each media feature for the Session's Machine,
// in a tab of a normal window. A frame's go by the style that its element had
// at the last update.
// Upstream: third_party/blink/renderer/core/css/media_values_dynamic.cc
// Upstream: third_party/blink/renderer/core/css/media_values.cc
// Upstream: ui/base/pointer/pointer_device_win.cc
// Upstream: ui/native_theme/os_settings_provider.cc
MediaValues CurrentMediaValues(Window& window) {
  const PageStart& start = window.Start();
  HTMLFrameOwnerElement* const owner = OwnerOf(window);
  MediaValues values;
  values.media_type = "screen";
  const gfx::SizeF viewport =
      window.IsInFrame() ? window.ViewportSize() : PageAreaOf(start);
  values.viewport_width = viewport.width();
  values.viewport_height = viewport.height();
  values.device_width = start.screen_width;
  values.device_height = start.screen_height;
  // The scale times the zoom, which a Machine holds at 100%, and a frame's
  // element's own.
  values.device_pixel_ratio = window.LayoutZoomFactor();
  values.device_supports_hdr = false;
  values.color_bits_per_component = kColorBitsPerComponent;
  values.monochrome_bits_per_component = 0;
  values.color_gamut = MediaColorGamut::kSrgb;
  values.inverted_colors = start.inverted_colors;
  // A desktop always has a mouse, which Windows reports even for a
  // touchpad, and a touch screen adds a coarse pointer. A tablet with no
  // keyboard would have only the coarse one; a Machine is never one.
  values.primary_pointer_type = kPointerTypeFine;
  values.available_pointer_types =
      kPointerTypeFine | (start.touch_points > 0 ? kPointerTypeCoarse : 0);
  values.primary_hover_type = kHoverTypeHover;
  values.available_hover_types = kHoverTypeHover;
  values.update = MediaUpdate::kFast;
  values.three_d_enabled = true;
  values.display_mode = MediaDisplayMode::kBrowser;
  values.window_show_state = MediaWindowShowState::kDefault;
  values.resizable = true;
  // StyleEngine::UpdateColorScheme().
  const bool prefers_dark =
      owner ? owner->PrefersDark() : start.color_scheme == "dark";
  values.preferred_color_scheme =
      prefers_dark ? MediaColorScheme::kDark : MediaColorScheme::kLight;
  // Every contrast theme that a Machine can have has a contrast of at least
  // 7:1 between its Window and WindowText colours (docs/persona.md).
  const bool contrast_theme =
      !start.contrast_theme.empty() && start.contrast_theme != "none";
  values.forced_colors = contrast_theme;
  values.preferred_contrast =
      contrast_theme ? MediaContrast::kMore : MediaContrast::kNoPreference;
  values.prefers_reduced_motion = start.reduced_motion == "reduce";
  values.prefers_reduced_transparency = start.reduced_transparency == "reduce";
  values.prefers_reduced_data = false;
  values.navigation_controls_back_button = false;
  // A desktop window is one segment.
  values.horizontal_viewport_segments = 1;
  values.vertical_viewport_segments = 1;
  values.device_posture = MediaDevicePosture::kContinuous;
  values.scripting = window.CanExecuteScripts(/*about_to_execute=*/false)
                         ? MediaScripting::kEnabled
                         : MediaScripting::kNone;
  values.of_initial_font = base::BindRepeating(
      &SizeOfInitialFont,
      cppgc::WeakPersistent<Document>(&window.GetDocument()));
  return values;
}

}  // namespace

MediaValues MediaValuesFor(Window& window) {
  HTMLFrameOwnerElement* const owner = OwnerOf(window);
  if (owner && owner->MayHaveBox()) {
    // As MediaQueryList::matches() does for an element with a box.
    owner->GetDocument().UpdateStyleAndLayoutTreeForElement(*owner);
  }
  return CurrentMediaValues(window);
}

// Upstream: third_party/blink/renderer/core/css/media_values_cached.cc
MediaValues CachedMediaValuesFor(Window& window) {
  MediaValues values = MediaValuesFor(window);
  values.of_initial_font.Reset();
  values.line_height = values.em_size;
  return values;
}

bool MediaMatches(Window& window,
                  const std::u16string& media,
                  MediaValues (*values_of)(Window&)) {
  const std::unique_ptr<MediaQuerySet> queries = ParseMediaQuerySet(
      media, MediaQueryFeatures::From(
                 bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
                     ->features()));
  const auto evaluate = [&](MediaQueryResultFlags& flags) {
    MediaValues values = values_of(window);
    values.strict_mode = !window.GetDocument().InQuirksMode();
    return MediaQueryEvaluator(values, &flags).Eval(*queries);
  };
  MediaQueryResultFlags flags;
  const bool matches = evaluate(flags);
  if (!flags.GoesByViewport() || !window.IsViewportSizeOutdated()) {
    return matches;
  }
  window.UpdateViewportSize();
  return evaluate(flags);
}

bool MediaAttributeMatches(const Document& document,
                           const std::u16string& media) {
  Window* const window = document.DefaultView();
  return media.empty() || !window ||
         MediaMatches(*window, media, &MediaValuesFor);
}

// As Blink's MediaQueryMatcher::MatchMedia().
// static
MediaQueryList* MediaQueryList::Create(Window* window,
                                       const std::u16string& query) {
  Document& document = window->GetDocument();
  const Frame* const frame = window->GetFrame();
  const bool is_in_load_event =
      !document.LoadEventStillNeeded() && !document.LoadEventFinished();
  if (frame && frame->Owner() && document.ReadyState() == u"complete" &&
      document.HaveRenderBlockingStylesheetsLoaded() && !is_in_load_event &&
      !document.DidFirstLayout()) {
    // The first layout of a frame's document brings the style of the frame's
    // element up to date, by which the queries go.
    document.UpdateStyleAndLayout();
  }
  if (HTMLFrameOwnerElement* const owner = OwnerOf(*window);
      owner && owner->MayHaveBox()) {
    const Window* const around = owner->GetDocument().DefaultView();
    if (around && around->HadFrameSinceStyleChange()) {
      // The first answer goes by the size that Chrome's last frame gave this
      // one.
      owner->GetDocument().UpdateStyleAndLayout();
    }
  }
  MediaQueryList* const list = CreateForAttribute(document, query);
  list->UpdateMatches();
  return list;
}

// static
MediaQueryList* MediaQueryList::CreateForAttribute(
    Document& document,
    const std::u16string& media) {
  Window* const window = document.DefaultView();
  if (!window) {
    return nullptr;
  }
  const MediaQueryFeatures features = MediaQueryFeatures::From(
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features());
  MediaQueryMatcher& matcher = document.EnsureMediaQueryMatcher();
  auto* const list = bindings::MakeGarbageCollected<MediaQueryList>(
      window, matcher, ParseMediaQuerySet(media, features));
  matcher.AddMediaQueryList(*list);
  return list;
}

MediaQueryList::MediaQueryList(Window* window,
                               MediaQueryMatcher& matcher,
                               std::unique_ptr<MediaQuerySet> media)
    : window_(window), matcher_(&matcher), media_(std::move(media)) {}

MediaQueryList::~MediaQueryList() = default;

const bindings::WrapperTypeInfo* MediaQueryList::GetWrapperTypeInfo() const {
  return &bindings::V8MediaQueryList::kWrapperTypeInfo;
}

void MediaQueryList::Trace(cppgc::Visitor* visitor) const {
  EventTarget::Trace(visitor);
  visitor->Trace(window_);
  visitor->Trace(matcher_);
  visitor->Trace(listeners_);
}

std::u16string MediaQueryList::Media() const {
  return media_->MediaText();
}

bool MediaQueryList::Matches() {
  if (HTMLFrameOwnerElement* const owner = OwnerOf(*window_);
      owner && owner->MayHaveBox()) {
    // The element's box decides the size of the frame's viewport, and its style
    // the color scheme, which that layout leaves alone if nothing shows it.
    owner->GetDocument().UpdateStyleAndLayout();
    owner->GetDocument().UpdateStyleAndLayoutTreeForElement(*owner);
  }
  UpdateMatches();
  return matches_;
}

void MediaQueryList::AddListener(MediaQueryListListener& listener) {
  RemoveListener(listener);
  listeners_.push_back(&listener);
  matcher_->ListenersChanged(*this);
}

void MediaQueryList::RemoveListener(const MediaQueryListListener& listener) {
  listeners_.EraseIf([&listener](const MediaQueryListListener* each) {
    return each == &listener;
  });
  matcher_->ListenersChanged(*this);
}

bool MediaQueryList::MediaFeaturesChanged() {
  if (!UpdateMatches()) {
    return false;
  }
  for (size_t i = 0; i < listeners_.size(); ++i) {
    matcher_->EnqueueListener(*listeners_[i]);
  }
  return HasEventListeners(kChange);
}

// With what the window has now: its machine never changes, but its document's
// mode can, and so can the color scheme that a frame's document prefers.
bool MediaQueryList::UpdateMatches() {
  MediaValues values = CurrentMediaValues(*window_);
  values.strict_mode = !window_->GetDocument().InQuirksMode();
  const bool matches =
      MediaQueryEvaluator(values, &result_flags_).Eval(*media_);
  return std::exchange(matches_, matches) != matches;
}

void MediaQueryList::ListenersChanged(std::u16string_view type) {
  if (type == kChange) {
    matcher_->ListenersChanged(*this);
  }
}

void MediaQueryList::AddDeprecatedListener(v8::Local<v8::Object> listener) {
  AddEventListener(kChange, listener, std::nullopt);
}

void MediaQueryList::RemoveDeprecatedListener(v8::Local<v8::Object> listener) {
  RemoveEventListener(kChange, listener, std::nullopt);
}

}  // namespace mitto
