// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/screen.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_screen.h"
#include "mitto/dom/screen_orientation.h"
#include "mitto/dom/window.h"

namespace mitto {
namespace {

// A display that is not HDR, as every Machine's is: the bits of each pixel
// that display::Display gives one by default.
// Upstream: ui/display/display.cc
constexpr uint32_t kColorDepth = 24;

}  // namespace

// static
Screen* Screen::Create(const PageStart& start, Window& window) {
  return bindings::MakeGarbageCollected<Screen>(start, window);
}

Screen::Screen(const PageStart& start, Window& window)
    : window_(&window),
      width_(start.screen_width),
      height_(start.screen_height),
      avail_left_(start.work_area_x),
      avail_top_(start.work_area_y),
      avail_width_(start.work_area_width),
      avail_height_(start.work_area_height) {}

Screen::~Screen() = default;

const bindings::WrapperTypeInfo* Screen::GetWrapperTypeInfo() const {
  return &bindings::V8Screen::kWrapperTypeInfo;
}

void Screen::Trace(cppgc::Visitor* visitor) const {
  EventTarget::Trace(visitor);
  visitor->Trace(window_);
  visitor->Trace(orientation_);
}

bool Screen::HasFrame() const {
  return !window_->LostFrame();
}

int32_t Screen::AvailWidth() const {
  return HasFrame() ? avail_width_ : 0;
}

int32_t Screen::AvailHeight() const {
  return HasFrame() ? avail_height_ : 0;
}

int32_t Screen::Width() const {
  return HasFrame() ? width_ : 0;
}

int32_t Screen::Height() const {
  return HasFrame() ? height_ : 0;
}

uint32_t Screen::ColorDepth() const {
  return kColorDepth;
}

uint32_t Screen::PixelDepth() const {
  return ColorDepth();
}

int32_t Screen::AvailLeft() const {
  return HasFrame() ? avail_left_ : 0;
}

int32_t Screen::AvailTop() const {
  return HasFrame() ? avail_top_ : 0;
}

bool Screen::IsExtended() const {
  // A Machine has one display.
  return false;
}

ScreenOrientation* Screen::Orientation() {
  if (!HasFrame()) {
    return nullptr;
  }
  if (!orientation_) {
    orientation_ = ScreenOrientation::Create(width_, height_);
  }
  return orientation_.Get();
}

}  // namespace mitto
