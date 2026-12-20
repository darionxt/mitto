// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// `text-autospace`: the space between ideographs and the letters and digits of
// other scripts, which the shaped text of a block's items gets once.
//
// Upstream: third_party/blink/renderer/core/layout/inline/text_auto_space.h
// Upstream: third_party/blink/renderer/core/layout/inline/text_auto_space.cc

#ifndef MITTO_LAYOUT_INLINE_TEXT_AUTO_SPACE_H_
#define MITTO_LAYOUT_INLINE_TEXT_AUTO_SPACE_H_

#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "mitto/fonts/shape_result.h"

namespace mitto {

class InlineNode;
struct InlineItemsData;

// A wrapper of TextAutoSpace for the inline layout.
class TextAutoSpace {
 public:
  // A class for testing to inspect what `TextAutoSpace` did.
  class Callback {
   public:
    virtual void DidApply(
        base::span<const fonts::OffsetWithSpacing> offsets) = 0;
  };

  explicit TextAutoSpace(const InlineItemsData& data);

  // True if this may apply auto-spacing. If this is false, it's safe to skip
  // calling `Apply()`.
  bool MayApply() const { return may_apply_; }

  // Apply auto-spacing as per CSS Text:
  // https://drafts.csswg.org/css-text-4/#propdef-text-autospace
  //
  // The `data` must be the same instance as the one given to the constructor.
  // `has_ruby` is whether the node has ruby text, which Blink asks the node's
  // data, as the block holds it while its text is shaped.
  void Apply(const InlineNode& node, InlineItemsData& data, bool has_ruby);
  void ApplyIfNeeded(const InlineNode& node,
                     InlineItemsData& data,
                     bool has_ruby) {
    if (MayApply()) [[unlikely]] {
      Apply(node, data, has_ruby);
    }
  }

  void SetCallbackForTesting(Callback* callback) {
    callback_for_testing_ = callback;
  }

 private:
  bool may_apply_ = false;
  raw_ptr<Callback> callback_for_testing_ = nullptr;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_TEXT_AUTO_SPACE_H_
