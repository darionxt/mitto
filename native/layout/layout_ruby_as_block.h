// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The box of a `display: block ruby` element: a block whose children go into
// one anonymous inline box of `display: ruby`, which lays them out as ruby.
//
// Upstream: third_party/blink/renderer/core/layout/layout_ruby_as_block.h
// Upstream: third_party/blink/renderer/core/layout/layout_ruby_as_block.cc

#ifndef MITTO_LAYOUT_LAYOUT_RUBY_AS_BLOCK_H_
#define MITTO_LAYOUT_LAYOUT_RUBY_AS_BLOCK_H_

#include "mitto/layout/casting.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"

namespace mitto {

class ComputedStyle;
class Element;

class LayoutRubyAsBlock : public LayoutBlockFlow {
 public:
  explicit LayoutRubyAsBlock(Element* element);
  ~LayoutRubyAsBlock() override;

  const char* GetName() const override;

  void AddChild(LayoutObject* child,
                LayoutObject* before_child = nullptr) override;

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;
};

template <>
struct DowncastTraits<LayoutRubyAsBlock> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsRuby() && !object.IsLayoutInline();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_RUBY_AS_BLOCK_H_
