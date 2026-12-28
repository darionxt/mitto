// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/html/html_image_fallback_helper.cc

#include "mitto/dom/html_image_fallback_helper.h"

#include <optional>
#include <string>

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_image_element.h"
#include "mitto/dom/html_span_element.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/text.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/computed_style_getters.h"
#include "mitto/style/length.h"

namespace mitto {

namespace {

constexpr char16_t kIdAltText[] = u"alttext";

// The host of the tree that `part` is in, and its style. A part takes from
// them what Blink hands down in StyleUAShadowHostData, as the host has its
// style before its parts have theirs, and they have new ones with it.
const HTMLElement& HostOf(const Element& part) {
  return static_cast<const HTMLElement&>(*part.OwnerShadowHost());
}
const ComputedStyle& HostStyleOf(const Element& part) {
  return *HostOf(part).LastComputedStyle();
}

bool ImageRepresentsNothing(const HTMLElement& host) {
  // We source fallback content/alternative text from more than just the 'alt'
  // attribute, so consider the element to represent text in those cases as
  // well.
  const std::optional<std::u16string> alt_text = host.AltText();
  const std::u16string* const src = host.FindAttribute(u"src");
  const bool src_is_set = src && !src->empty();
  if (src_is_set && alt_text && alt_text->empty()) {
    return true;
  }
  return !src_is_set && (!alt_text || alt_text->empty());
}

bool ImageSmallerThanAltImage(const Length& width, const Length& height) {
  // 16px for the image and 2px for its top/left border/padding offset.
  constexpr int kPixelsForAltImage = 18;

  // We don't have a layout tree so can't compute the size of an image
  // relative dimensions - so we just assume we should display the alt image.
  if (!width.IsFixed() && !height.IsFixed()) {
    return false;
  }
  if (height.IsFixed() && height.Pixels() < kPixelsForAltImage) {
    return true;
  }
  return width.IsFixed() && width.Pixels() < kPixelsForAltImage;
}

// `host_style` is the host's own, or what there is of it so far.
bool TreatImageAsReplaced(const HTMLElement& host,
                          const ComputedStyleGetters& host_style) {
  const bool has_intrinsic_dimensions =
      !host_style.Width().IsAuto() && !host_style.Height().IsAuto();
  const bool has_dimensions_from_ar =
      !host_style.AspectRatio().IsAuto() &&
      (!host_style.Width().IsAuto() || !host_style.Height().IsAuto());
  const std::u16string* const alt = host.FindAttribute(u"alt");
  const bool has_no_alt_attribute = !alt || alt->empty();
  return (has_intrinsic_dimensions || has_dimensions_from_ar) &&
         (host.GetDocument().InQuirksMode() || has_no_alt_attribute);
}

// Around the icon and the text.
class HTMLAltTextContainerElement final : public HTMLSpanElement {
 public:
  explicit HTMLAltTextContainerElement(Document& document)
      : HTMLSpanElement(document) {}

  void AdjustStyle(ComputedStyleBuilder& builder) const override {
    const ComputedStyle& host_style = HostStyleOf(*this);

    if (GetDocument().InQuirksMode() && !host_style.Width().IsAuto() &&
        !host_style.Height().IsAuto()) {
      builder.SetVerticalAlign(EVerticalAlign::kBaseline);
    }

    if (TreatImageAsReplaced(HostOf(*this), host_style)) {
      // https://html.spec.whatwg.org/C/#images-3:
      // "If the element does not represent an image, but the element already
      // has intrinsic dimensions (e.g. from the dimension attributes or CSS
      // rules), and either: the user agent has reason to believe that the image
      // will become available and be rendered in due course, or the element has
      // no alt attribute, or the Document is in quirks mode The user agent is
      // expected to treat the element as a replaced element whose content is
      // the text that the element represents, if any."
      ShowAsReplaced(builder, host_style);

      if (!ImageSmallerThanAltImage(host_style.Width(), host_style.Height())) {
        ShowBorder(builder);
      }
    }
  }

 private:
  static void ShowAsReplaced(ComputedStyleBuilder& builder,
                             const ComputedStyle& host_style) {
    builder.SetOverflowX(EOverflow::kHidden);
    builder.SetOverflowY(EOverflow::kHidden);
    builder.SetDisplay(EDisplay::kFlowRoot);
    builder.SetPointerEvents(EPointerEvents::kNone);
    builder.SetMaxHeight(host_style.MaxHeight());
    builder.SetHeight(host_style.Height());
    builder.SetWidth(host_style.Width());
    builder.SetMaxWidth(host_style.MaxWidth());
    // Text decorations must be reset for inline-block,
    // see StopPropagateTextDecorations in style_adjuster.cc.
    builder.SetBaseTextDecorationData(TextDecorationLine::kNone);
  }

  // Its color, silver, is for painting alone.
  static void ShowBorder(ComputedStyleBuilder& builder) {
    const int border_width = static_cast<int>(builder.EffectiveZoom());
    builder.SetBorderTopWidth(border_width);
    builder.SetBorderRightWidth(border_width);
    builder.SetBorderBottomWidth(border_width);
    builder.SetBorderLeftWidth(border_width);

    constexpr EBorderStyle kBorderStyle = EBorderStyle::kSolid;
    builder.SetBorderTopStyle(kBorderStyle);
    builder.SetBorderRightStyle(kBorderStyle);
    builder.SetBorderBottomStyle(kBorderStyle);
    builder.SetBorderLeftStyle(kBorderStyle);

    const Length padding = Length::Fixed(builder.EffectiveZoom());
    builder.SetPaddingTop(padding);
    builder.SetPaddingRight(padding);
    builder.SetPaddingBottom(padding);
    builder.SetPaddingLeft(padding);

    builder.SetBoxSizing(EBoxSizing::kBorderBox);
  }
};

// The icon of a broken image, 16 by 16 pixels.
class HTMLAltTextImageElement final : public HTMLImageElement {
 public:
  explicit HTMLAltTextImageElement(Document& document)
      : HTMLImageElement(document) {
    SetIsFallbackImage();
  }

  void AdjustStyle(ComputedStyleBuilder& builder) const override {
    const HTMLElement& host = HostOf(*this);
    const ComputedStyle& host_style = HostStyleOf(*this);
    // An image that is treated as replaced has the icon where there is room
    // for it. "If the element is an img element that represents nothing and the
    // user agent does not expect this to change the user agent is expected to
    // treat the element as an empty inline element.": we achieve this by hiding
    // the broken image so that the span is empty. "If the element is an img
    // element that represents some text and the user agent does not expect this
    // to change the user agent is expected to treat the element as a
    // non-replaced phrasing element whose content is the text, optionally with
    // an icon indicating that an image is missing, so that the user can request
    // the image be displayed or investigate why it is not rendering."
    const bool hides_icon =
        TreatImageAsReplaced(host, host_style)
            ? ImageSmallerThanAltImage(host_style.Width(), host_style.Height())
            : ImageRepresentsNothing(host);
    if (hides_icon) {
      builder.SetDisplay(EDisplay::kNone);
    } else {
      ShowBrokenImageIcon(builder);
    }
  }

 private:
  static void ShowBrokenImageIcon(ComputedStyleBuilder& builder) {
    // See AdjustStyleForDisplay() in style_adjuster.cc.
    if (builder.IsInInlinifyingDisplay()) {
      builder.SetDisplay(EDisplay::kInline);
      builder.SetFloating(EFloat::kNone);
      return;
    }

    // Use kFlowRoot to unconditionally establish a new formatting context.
    builder.SetDisplay(EDisplay::kFlowRoot);

    // Make sure the broken image icon appears on the appropriate side of the
    // image for the element's writing direction.
    const bool is_ltr = builder.Direction() == TextDirection::kLtr;
    builder.SetFloating(is_ltr ? EFloat::kLeft : EFloat::kRight);
  }
};

}  // namespace

void CreateAltTextShadowTree(HTMLElement& element) {
  Document& document = element.GetDocument();

  auto* const container =
      bindings::MakeGarbageCollected<HTMLAltTextContainerElement>(document);
  container->SetAttributeWithoutValidation(u"id", u"alttext-container");

  auto* const broken_image =
      bindings::MakeGarbageCollected<HTMLAltTextImageElement>(document);
  broken_image->SetAttributeWithoutValidation(u"id", u"alttext-image");
  broken_image->SetAttributeWithoutValidation(u"width", u"16");
  broken_image->SetAttributeWithoutValidation(u"height", u"16");
  broken_image->SetAttributeWithoutValidation(u"align", u"left");
  broken_image->SetInlineStyleProperties(u"margin: 0px");
  container->ParserAppendChild(broken_image);

  HTMLSpanElement* const alt_text = HTMLSpanElement::Create(document);
  alt_text->SetAttributeWithoutValidation(u"id", kIdAltText);
  alt_text->ParserAppendChild(
      Text::Create(document, element.AltText().value_or(std::u16string())));
  container->ParserAppendChild(alt_text);

  element.EnsureUserAgentShadowRoot().ParserAppendChild(container);
}

void UpdateAltText(HTMLElement& element) {
  ShadowRoot* const shadow_root = element.UserAgentShadowRoot();
  Element* const text =
      shadow_root ? shadow_root->GetElementById(kIdAltText) : nullptr;
  const std::u16string value = element.AltText().value_or(std::u16string());
  if (text && text->DescendantTextContent() != value) {
    text->SetTextContent(value);
  }
}

void AdjustHostStyleForAltText(const HTMLElement& element,
                               ComputedStyleBuilder& builder) {
  DCHECK(element.UserAgentShadowRoot());
  if (element.GetDocument().InQuirksMode()) {
    // Mimic the behaviour of the image host by setting symmetric dimensions if
    // only one dimension is specified.
    if (!builder.Width().IsAuto() && builder.Height().IsAuto()) {
      builder.SetHeight(builder.Width());
    } else if (!builder.Height().IsAuto() && builder.Width().IsAuto()) {
      builder.SetWidth(builder.Height());
    }
  }

  // What this leaves is treated the same way as what was there before, so the
  // parts can go by the style of the host.
  if (!TreatImageAsReplaced(element, builder) &&
      builder.Display() == EDisplay::kInline) {
    builder.SetWidth(Length());
    builder.SetHeight(Length());
    builder.SetAspectRatio(ComputedStyle::Initial().AspectRatio());
  }
}

}  // namespace mitto
