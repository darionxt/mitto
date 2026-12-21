// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/layout_ruby_as_block.h
// Upstream: third_party/blink/renderer/core/layout/layout_ruby_as_block.cc

#include "mitto/layout/layout_ruby_as_block.h"

#include "mitto/dom/element.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

LayoutRubyAsBlock::LayoutRubyAsBlock(Element* element)
    : LayoutBlockFlow(element) {
  AddType(kRuby);
}

LayoutRubyAsBlock::~LayoutRubyAsBlock() = default;

const char* LayoutRubyAsBlock::GetName() const {
  return "LayoutRubyAsBlock";
}

void LayoutRubyAsBlock::AddChild(LayoutObject* child,
                                 LayoutObject* before_child) {
  LayoutObject* inline_ruby = FirstChild();
  if (!inline_ruby) {
    inline_ruby = LayoutInline::CreateAnonymous(
        GetDocument(), CreateAnonymousStyle(Style(), EDisplay::kRuby));
    LayoutBlockFlow::AddChild(inline_ruby);
  } else if (before_child == inline_ruby) {
    inline_ruby->AddChild(child, inline_ruby->SlowFirstChild());
    return;
  }
  inline_ruby->AddChild(child, before_child);
}

void LayoutRubyAsBlock::StyleDidChange(const ComputedStyle* old_style,
                                       const ComputedStyle& new_style) {
  LayoutBlockFlow::StyleDidChange(old_style, new_style);
  PropagateStyleToAnonymousChildren();

  // Because LayoutInline::AnonymousHasStylePropagationOverride() returns
  // true, PropagateStyleToAnonymousChildren() doesn't update the style of
  // the LayoutRuby child.
  if (LayoutObject* const inline_ruby = FirstChild()) {
    inline_ruby->SetStyle(
        CreateAnonymousStyle(new_style, inline_ruby->Style().Display()));
  }
}

}  // namespace mitto
