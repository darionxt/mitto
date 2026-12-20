// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The rule of @position-try and its `style`.
//
// Upstream: third_party/blink/renderer/core/css/css_position_try_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_position_try_descriptors.h
// Upstream: third_party/blink/renderer/core/css/css_position_try_descriptors.cc

#ifndef MITTO_DOM_CSS_POSITION_TRY_RULE_H_
#define MITTO_DOM_CSS_POSITION_TRY_RULE_H_

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/css_rule.h"
#include "mitto/dom/property_set_css_style_declaration.h"

namespace mitto {

// https://drafts.csswg.org/css-anchor-position-1/#csspositiontryrule
class CSSPositionTryRule final : public CSSRule {
 public:
  explicit CSSPositionTryRule(scoped_refptr<const StyleRuleBase> rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The member of the interface beside `style`.
  std::u16string Name() const;

  // CSSRule:
  std::u16string CssText() const override;

 private:
  // CSSRule:
  StyleRuleCSSStyleDeclaration* CreateStyle() override;
};

// https://drafts.csswg.org/css-anchor-position-1/#csspositiontrydescriptors
class CSSPositionTryDescriptors final : public StyleRuleCSSStyleDeclaration {
 public:
  explicit CSSPositionTryDescriptors(CSSRule& parent_rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface: the properties that @position-try takes.
#define MITTO_POSITION_TRY_DESCRIPTOR(Name)                                \
  std::u16string Name() const { return ValueOf(CssPropertyId::k##Name); }  \
  void Set##Name(const std::u16string& value,                              \
                 bindings::ExceptionState& exception_state) {              \
    SetDescriptor(CssPropertyId::k##Name, value, exception_state);         \
  }
  MITTO_POSITION_TRY_DESCRIPTOR(Margin)
  MITTO_POSITION_TRY_DESCRIPTOR(MarginTop)
  MITTO_POSITION_TRY_DESCRIPTOR(MarginRight)
  MITTO_POSITION_TRY_DESCRIPTOR(MarginBottom)
  MITTO_POSITION_TRY_DESCRIPTOR(MarginLeft)
  MITTO_POSITION_TRY_DESCRIPTOR(MarginBlock)
  MITTO_POSITION_TRY_DESCRIPTOR(MarginBlockStart)
  MITTO_POSITION_TRY_DESCRIPTOR(MarginBlockEnd)
  MITTO_POSITION_TRY_DESCRIPTOR(MarginInline)
  MITTO_POSITION_TRY_DESCRIPTOR(MarginInlineStart)
  MITTO_POSITION_TRY_DESCRIPTOR(MarginInlineEnd)
  MITTO_POSITION_TRY_DESCRIPTOR(Inset)
  MITTO_POSITION_TRY_DESCRIPTOR(InsetBlock)
  MITTO_POSITION_TRY_DESCRIPTOR(InsetBlockStart)
  MITTO_POSITION_TRY_DESCRIPTOR(InsetBlockEnd)
  MITTO_POSITION_TRY_DESCRIPTOR(InsetInline)
  MITTO_POSITION_TRY_DESCRIPTOR(InsetInlineStart)
  MITTO_POSITION_TRY_DESCRIPTOR(InsetInlineEnd)
  MITTO_POSITION_TRY_DESCRIPTOR(Top)
  MITTO_POSITION_TRY_DESCRIPTOR(Left)
  MITTO_POSITION_TRY_DESCRIPTOR(Right)
  MITTO_POSITION_TRY_DESCRIPTOR(Bottom)
  MITTO_POSITION_TRY_DESCRIPTOR(Width)
  MITTO_POSITION_TRY_DESCRIPTOR(MinWidth)
  MITTO_POSITION_TRY_DESCRIPTOR(MaxWidth)
  MITTO_POSITION_TRY_DESCRIPTOR(Height)
  MITTO_POSITION_TRY_DESCRIPTOR(MinHeight)
  MITTO_POSITION_TRY_DESCRIPTOR(MaxHeight)
  MITTO_POSITION_TRY_DESCRIPTOR(BlockSize)
  MITTO_POSITION_TRY_DESCRIPTOR(MinBlockSize)
  MITTO_POSITION_TRY_DESCRIPTOR(MaxBlockSize)
  MITTO_POSITION_TRY_DESCRIPTOR(InlineSize)
  MITTO_POSITION_TRY_DESCRIPTOR(MinInlineSize)
  MITTO_POSITION_TRY_DESCRIPTOR(MaxInlineSize)
  MITTO_POSITION_TRY_DESCRIPTOR(PlaceSelf)
  MITTO_POSITION_TRY_DESCRIPTOR(AlignSelf)
  MITTO_POSITION_TRY_DESCRIPTOR(JustifySelf)
  MITTO_POSITION_TRY_DESCRIPTOR(PositionAnchor)
  MITTO_POSITION_TRY_DESCRIPTOR(PositionArea)
#undef MITTO_POSITION_TRY_DESCRIPTOR

 private:
  void SetDescriptor(CssPropertyId property,
                     const std::u16string& value,
                     bindings::ExceptionState& exception_state);

  // PropertySetCSSStyleDeclaration:
  bool IsPropertyValid(CssPropertyId unresolved_property) const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_POSITION_TRY_RULE_H_
