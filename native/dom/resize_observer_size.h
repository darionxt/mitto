// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSS Resize Observer's ResizeObserverSize: how large one box of an observed
// element is, along the inline and the block axis of its own writing mode, in
// CSS pixels, or in the display's for its device-pixel-content-box.
//
// Upstream: third_party/blink/renderer/core/resize_observer/resize_observer_size.h
// Upstream: third_party/blink/renderer/core/resize_observer/resize_observer_size.cc

#ifndef MITTO_DOM_RESIZE_OBSERVER_SIZE_H_
#define MITTO_DOM_RESIZE_OBSERVER_SIZE_H_

#include "mitto/bindings/script_wrappable.h"

namespace mitto {

class ResizeObserverSize final : public bindings::ScriptWrappable {
 public:
  ResizeObserverSize(double inline_size, double block_size);
  ~ResizeObserverSize() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  double InlineSize() const { return inline_size_; }
  double BlockSize() const { return block_size_; }

 private:
  const double inline_size_;
  const double block_size_;
};

}  // namespace mitto

#endif  // MITTO_DOM_RESIZE_OBSERVER_SIZE_H_
