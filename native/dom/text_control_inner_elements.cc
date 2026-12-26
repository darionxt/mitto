// Copyright (C) 2006, 2008, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/text_control_inner_elements.h"

#include <algorithm>
#include <limits>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/style_adjuster.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/style_resolver.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/window.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/font_size_style.h"
#include "mitto/style/length.h"

namespace mitto {

namespace {

// LocalFrameView::BarCaretWidth().
float BarCaretWidth(const Document& document) {
  const Window* const window = document.DefaultView();
  return std::max(
      1.0f, window ? static_cast<float>(window->DevicePixelRatio()) : 1.0f);
}

}  // namespace

// static
TextControlInnerEditorElement* TextControlInnerEditorElement::Create(
    Document& document) {
  return bindings::MakeGarbageCollected<TextControlInnerEditorElement>(
      document);
}

TextControlInnerEditorElement::TextControlInnerEditorElement(Document& document)
    : HTMLDivElement(document) {}

void TextControlInnerEditorElement::DefaultEventHandler(Event& event) {
  if (event.Type() == u"scroll" || event.Type() == u"scrollend") {
    // The scroll event won't bubble past the shadow root, and authors cannot
    // add an event listener here.
    if (Element* const host = OwnerShadowHost()) {
      host->DispatchEvent(&event);
    }
  }
  if (!event.DefaultHandled()) {
    HTMLDivElement::DefaultEventHandler(event);
  }
}

Element::FocusableState TextControlInnerEditorElement::SupportsFocus() const {
  return FocusableState::kNotFocusable;
}

std::u16string TextControlInnerEditorElement::FilterBeforeTextInserted(
    const std::u16string& text) {
  Element* const host = OwnerShadowHost();
  return host ? host->FilterBeforeTextInserted(text) : text;
}

void TextControlInnerEditorElement::NotifyEditableContentChanged() {
  if (Element* const host = OwnerShadowHost()) {
    host->NotifyEditableContentChanged();
  }
}

scoped_refptr<const ComputedStyle>
TextControlInnerEditorElement::CustomStyleForLayoutObject(StyleEngine& engine) {
  Element* const host = OwnerShadowHost();
  DCHECK(host);
  const auto& control = static_cast<const TextControlElement&>(*host);
  const ComputedStyle& start_style = *host->ComputedStyleOf(engine.Version());
  ComputedStyleBuilder builder(engine.InitialStyle(), start_style,
                               ComputedStyleBuilder::ShadowBoundary::kCrossed);
  if (start_style.EffectiveZoom() != engine.InitialZoom()) {
    SetZoomedInitialLineWidths(start_style.EffectiveZoom(), builder);
  }
  builder.SetInsideLink(start_style.InsideLink());
  // The direction is that of the host, though the tree around may be another.
  builder.SetDirection(start_style.Direction());
  builder.SetUnicodeBidi(start_style.GetUnicodeBidi());
  builder.SetUserSelect(EUserSelect::kText);
  builder.SetUserModify(control.IsDisabledOrReadOnly()
                            ? EUserModify::kReadOnly
                            : EUserModify::kReadWritePlaintextOnly);
  builder.SetDisplay(EDisplay::kBlock);
  builder.SetBaseTextDecorationData(start_style.AppliedTextDecorationData());
  // ComputedStyle::ApplyControlFixedSize(): a Page fills in no form.
  if (start_style.FieldSizing() != EFieldSizing::kFixed) {
    // The caret of another shape is as wide as a character, which comes with
    // the sizes of the controls.
    const Length caret_width = Length::Fixed(BarCaretWidth(GetDocument()));
    if (IsHorizontalWritingMode(builder.GetWritingMode())) {
      builder.SetMinWidth(caret_width);
    } else {
      builder.SetMinHeight(caret_width);
    }
  }
  builder.SetShouldIgnoreOverflowPropertyForInlineBlockBaseline();
  builder.SetTextOverflow(control.ValueForTextOverflow());

  if (!host->HasHTMLTagName(u"textarea")) {
    builder.SetHasLineIfEmpty(true);
    builder.SetScrollbarColor(nullptr);
    builder.SetWhiteSpaceCollapse(WhiteSpaceCollapse::kPreserve);
    builder.SetTextWrapMode(TextWrapMode::kNowrap);
    builder.SetOverflowWrap(EOverflowWrap::kNormal);
    // Do not allow line-height to be smaller than our default. Neither is it
    // of use where the control has a height of its own that is more than a
    // line, since the scroller clips the text by it. That is not the precise
    // condition, as the height may include border and padding.
    const float line_height =
        start_style.GetFontSizeStyle().ComputedLineHeight();
    // A percentage of a large font can be past an int. x64 makes the lowest one
    // of it, which is less than any font size.
    const int computed_line_height =
        base::IsValueInRangeForNumericType<int>(line_height)
            ? static_cast<int>(line_height)
            : std::numeric_limits<int>::min();
    const Length& logical_height = start_style.LogicalHeight();
    if (builder.FontSize() >= computed_line_height ||
        logical_height.HasPercent() ||
        (logical_height.IsFixed() &&
         logical_height.Pixels() > computed_line_height)) {
      builder.SetLineHeight(Length::Auto());
    }
    // overflow-y: visible doesn't work because overflow-x: scroll makes a
    // layer.
    builder.SetOverflowX(EOverflow::kScroll);
    builder.SetOverflowY(EOverflow::kScroll);
    builder.SetScrollbarWidth(EScrollbarWidth::kNone);
    builder.SetDisplay(EDisplay::kFlowRoot);
  }

  AdjustStyleForEditing(builder);
  if (start_style.IsEnsuredInDisplayNone()) {
    builder.SetIsEnsuredInDisplayNone();
  }
  return builder.BuildStyle();
}

}  // namespace mitto
