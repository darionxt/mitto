// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2010 Dirk Schulze <krit@webkit.org>
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright 2014 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.cc
// Upstream: third_party/blink/renderer/core/paint/background_image_geometry.cc
// Upstream: third_party/blink/renderer/core/paint/box_fragment_painter.cc
// Upstream: third_party/blink/renderer/core/paint/box_painter_base.cc
// Upstream: third_party/blink/renderer/core/paint/image_painter.cc
// Upstream: third_party/blink/renderer/core/paint/inline_box_fragment_painter.cc
// Upstream: third_party/blink/renderer/core/paint/paint_layer_painter.cc
// Upstream: third_party/blink/renderer/core/paint/scrollable_area_painter.cc
// Upstream: third_party/blink/renderer/core/paint/svg_container_painter.cc
// Upstream: third_party/blink/renderer/core/paint/svg_image_painter.cc
// Upstream: third_party/blink/renderer/core/paint/svg_shape_painter.cc
// Upstream: third_party/blink/renderer/core/paint/text_fragment_painter.cc
// Upstream: third_party/blink/renderer/core/paint/text_painter.cc
// Upstream: third_party/blink/renderer/core/paint/view_painter.cc
// Upstream: third_party/blink/renderer/core/svg/svg_preserve_aspect_ratio.cc

#include "mitto/layout/contentful_paints.h"

#include <algorithm>
#include <optional>
#include <utility>
#include <variant>

#include "base/check.h"
#include "base/containers/adapters.h"
#include "base/functional/function_ref.h"
#include "mitto/css/color.h"
#include "mitto/css/css_image_values.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/html_image_element.h"
#include "mitto/dom/image_header.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/style_images.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/svg_geometry.h"
#include "mitto/dom/svg_image_element.h"
#include "mitto/fonts/font.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/background_image_geometry.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/cull_rects.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/ink_overflow.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_image.h"
#include "mitto/layout/layout_image_resource.h"
#include "mitto/layout/layout_image_resource_style_image.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_replaced.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/natural_sizing_info.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/paint_properties.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/physical_fragment_link.h"
#include "mitto/layout/svg/layout_svg_image.h"
#include "mitto/layout/svg/layout_svg_shape.h"
#include "mitto/layout/svg/svg_layout_support.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/counter_style.h"
#include "mitto/style/css_pseudo_id.h"
#include "mitto/style/fill_layers.h"
#include "mitto/style/gap_data_list.h"
#include "mitto/style/shadow_list.h"
#include "mitto/style/style_font.h"
#include "mitto/style/style_image.h"
#include "third_party/abseil-cpp/absl/strings/ascii.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/size_conversions.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

namespace {

bool IsVisible(const ComputedStyle& style, const StyleColor& color) {
  return style.ResolvedColor(color).Alpha() > 0;
}

bool IsLineVisible(const ComputedStyle& style,
                   EBorderStyle line_style,
                   int width,
                   const StyleColor& color) {
  return line_style > EBorderStyle::kHidden && width > 0 &&
         IsVisible(style, color);
}

bool HasVisibleBorder(const ComputedStyle& style) {
  return IsLineVisible(style, style.BorderTopStyle(), style.BorderTopWidth(),
                       style.BorderTopColor()) ||
         IsLineVisible(style, style.BorderRightStyle(),
                       style.BorderRightWidth(), style.BorderRightColor()) ||
         IsLineVisible(style, style.BorderBottomStyle(),
                       style.BorderBottomWidth(), style.BorderBottomColor()) ||
         IsLineVisible(style, style.BorderLeftStyle(), style.BorderLeftWidth(),
                       style.BorderLeftColor());
}

template <typename T>
bool AnyOf(const GapDataList<T>& list, base::FunctionRef<bool(const T&)> is) {
  return std::ranges::any_of(
      list.Items(), [&is](const typename GapDataList<T>::Item& item) {
        const T* const value = std::get_if<T>(&item);
        return value ? is(*value)
                     : std::ranges::any_of(
                           std::get<typename GapDataList<T>::Repeater>(item)
                               .values,
                           is);
      });
}

// Whether something shows between two columns of `fragment`.
bool HasVisibleColumnRule(const PhysicalBoxFragment& fragment,
                          const ComputedStyle& style) {
  return std::ranges::count_if(fragment.Children(),
                               [](const PhysicalFragmentLink& child) {
                                 return child->IsColumnBox();
                               }) > 1 &&
         AnyOf<EBorderStyle>(style.ColumnRuleStyle(),
                             [](const EBorderStyle& line_style) {
                               return line_style > EBorderStyle::kHidden;
                             }) &&
         AnyOf<int>(style.ColumnRuleWidth(),
                    [](const int& width) { return width > 0; }) &&
         AnyOf<StyleColor>(style.ColumnRuleColor(),
                           [&style](const StyleColor& color) {
                             return IsVisible(style, color);
                           });
}

bool HasBackgroundImage(const ComputedStyle& style) {
  return std::ranges::any_of(
      style.BackgroundLayers().Layers(),
      [](const FillLayer& layer) { return !!layer.image; });
}

// ComputedStyle::HasBackground().
bool HasBackground(const ComputedStyle& style) {
  return IsVisible(style, style.BackgroundColor()) || HasBackgroundImage(style);
}

// The box whose background the view of `document` paints as its own, or null.
const LayoutObject* BoxOfViewBackground(const Document& document) {
  const Element* const root = document.DocumentElement();
  const LayoutObject* const root_box = root ? root->GetLayoutObject() : nullptr;
  if (!root_box || !root->HasHTMLTagName(u"html") ||
      HasBackground(root_box->Style()) ||
      root_box->Style().ShouldApplyAnyContainment()) {
    return root_box;
  }
  const Element* const body = document.FirstBodyElement();
  const LayoutObject* const body_box = body ? body->GetLayoutObject() : nullptr;
  return body_box && !body_box->Style().ShouldApplyAnyContainment() ? body_box
                                                                    : root_box;
}

// LayoutBoxModelObject::BackgroundTransfersToView().
bool BackgroundTransfersToView(const LayoutObject& object) {
  return object.IsDocumentElement() ||
         (object.IsBody() &&
          BoxOfViewBackground(object.GetDocument()) == &object);
}

// Whether Color::Blend() of `color` over `base`, which is opaque, gives another
// color than that.
bool ShowsOver(const Color& color, const Color& base) {
  if (color.IsOpaque()) {
    return color != base;
  }
  return color.Alpha() > 0 &&
         (color.Red() != base.Red() || color.Green() != base.Green() ||
          color.Blue() != base.Blue());
}

// Where ViewPainter::PaintRootElementGroup() calls SetFirstPainted(): whether
// the background of the view, which `style` gives, is of another color than the
// frame has without the page.
bool PaintsAnotherBackgroundColor(Document& document,
                                  const ComputedStyle& style) {
  const Color color = style.ResolvedColor(style.BackgroundColor());
  const Element* const root = document.DocumentElement();
  const LayoutObject* const box = root ? root->GetLayoutObject() : nullptr;
  const bool is_dark = box && box->Style().DarkColorScheme();
  Frame* const frame = document.GetFrame();
  const Element* const owner = frame ? frame->Owner() : nullptr;
  const ComputedStyle* const owner_style =
      owner ? owner->LastComputedStyle().get() : nullptr;
  // LocalFrameView::ShouldPaintBaseBackgroundColor(). A frame in the page has a
  // color of its own under the page's only if its scheme is not that of the
  // element that holds it.
  if (!frame || !frame->Parent() ||
      is_dark != (owner_style && owner_style->DarkColorScheme())) {
    return ShowsOver(color,
                     is_dark ? Color::FromRGB(18, 18, 18) : Color::kWhite);
  }
  // It is transparent else. Blink still compares with the color that the frame
  // was made with, which is white but for one whose parent is in another
  // process.
  if (&event_handling_util::LocalRootOf(*frame) == frame) {
    return color.Alpha() > 0;
  }
  return (color.Alpha() > 0 || HasBackgroundImage(style)) &&
         color != Color::kWhite;
}

// LayoutObject::GeneratingNode(): the element of a box, or that which its
// pseudo-element is of.
Element* GeneratingElement(const LayoutObject& object) {
  Element* element = object.GetElement();
  while (element && element->GetPseudoId() != kPseudoIdNone) {
    element = layout_tree_builder_traversal::ParentElement(*element);
  }
  return element;
}

// Whether a layer around `object`, and in `container` if that is around it,
// has no opacity: what the fragment of a containing block has in it can be in
// one that is not in the way there.
bool IsHiddenBelow(const LayoutObject& object, const LayoutObject* container) {
  for (const LayoutObject* around = object.Parent();
       around && around != container; around = around->Parent()) {
    if (around->Style().Opacity() == 0 && HasLayer(*around)) {
      return true;
    }
  }
  return false;
}

// The same for the frames around that of `view`, in its own process.
bool IsFrameHidden(const LayoutView& view) {
  for (const LayoutBox* owner = OwnerLayoutBox(view); owner;
       owner = OwnerLayoutBox(*owner->View())) {
    if (owner->Style().Visibility() != EVisibility::kVisible ||
        (owner->Style().Opacity() == 0 && HasLayer(*owner)) ||
        IsHiddenBelow(*owner, nullptr)) {
      return true;
    }
  }
  return false;
}

// StyleImage::IsContentful(): whether the image has a part that something
// loaded.
bool IsContentful(const StyleImage& image) {
  switch (image.Value().type()) {
    case CssValue::Type::kUri:
    case CssValue::Type::kImageSet:
    case CssValue::Type::kCrossfade:
      return true;
    default:
      return false;
  }
}

// What a url(), or an image-set() of such, has loaded, or null.
Resource* ResourceOf(const StyleImages& images, const StyleImage& image) {
  const CssValue* value = &image.Value();
  if (const auto* const set = DynamicTo<CssImageSetValue>(value)) {
    const CssImageSetValue::Option* const best = images.BestOptionOf(*set);
    if (!best) {
      return nullptr;
    }
    value = best->image.get();
  }
  const auto* const url = DynamicTo<CssUriValue>(value);
  return url ? images.ResourceOf(*url) : nullptr;
}

// The size of an image in its own pixels. Of an SVG it is that which it is
// painted in.
gfx::Size NaturalSizeOf(const Resource& resource,
                        RespectImageOrientationEnum orientation,
                        const gfx::SizeF& painted_size) {
  const ImageHeader& header = *resource.Image();
  return header.kind == ImageHeader::Kind::kSvg
             ? gfx::ToRoundedSize(painted_size)
             : header.Size(orientation);
}

// Where BoxPainterBase::PaintFillLayer() draws the image of `layer`, or nullopt
// where it draws none.
std::optional<BackgroundImageGeometry> GeometryOfImage(
    const FillLayer& layer,
    const BoxBackgroundPaintContext& paint_context,
    const StyleImages& images) {
  if (!layer.image || !CanRenderStyleImage(*layer.image, images)) {
    return std::nullopt;
  }
  const ComputedStyle& style = paint_context.Style();
  const BackgroundImageGeometry geometry(
      layer, paint_context,
      StyleImageSizingInfo(*layer.image, images, style.EffectiveZoom(),
                           style.ImageOrientation()));
  if (geometry.TileSize().IsEmpty() || geometry.SnappedDestRect().IsEmpty()) {
    return std::nullopt;
  }
  return geometry;
}

// LayoutBox::ComputeBackgroundPaintLocation(), of a scroll container with an
// image that scrolls along: whether that is painted among the contents, which
// the overflow clip cuts. What colors have to do with it is left out.
bool PaintsBackgroundInContents(const LayoutBox& box) {
  const ComputedStyle& style = box.Style();
  const PhysicalSize visible = OverflowClipRect(box).size;
  if (!(style.ScrollsOverflowX() && ScrollWidth(box) > visible.width) &&
      !(style.ScrollsOverflowY() && ScrollHeight(box) > visible.height)) {
    return false;
  }
  const ShadowList* const shadows = style.BoxShadow();
  if (style.BorderImageSource() ||
      (shadows && std::ranges::contains(shadows->Shadows(), ShadowStyle::kInset,
                                        &ShadowData::style))) {
    return false;
  }
  return std::ranges::all_of(
      style.BackgroundLayers().Layers(), [](const FillLayer& layer) {
        return !layer.image || layer.attachment == CssValueId::kLocal;
      });
}

bool PaintsAnything(const SvgPaint& paint) {
  return paint.type != SvgPaint::Type::kNone;
}

// SVGPreserveAspectRatio::TransformRect(), for where the image is painted. One
// that is cut to fit paints in all of `rect`.
gfx::RectF FitImage(gfx::RectF rect,
                    const gfx::SizeF& image_size,
                    const SVGPreserveAspectRatioValue& aspect_ratio) {
  constexpr uint16_t kNone = 1;
  constexpr uint16_t kMeet = 1;
  // From xMinYMin on, row by row.
  constexpr uint16_t kFirst = 2;
  if (aspect_ratio.align <= kNone || aspect_ratio.meet_or_slice != kMeet ||
      image_size.IsEmpty()) {
    return rect;
  }
  const float ratio = image_size.height() / image_size.width();
  const float width = rect.width();
  const float height = rect.height();
  const int column = (aspect_ratio.align - kFirst) % 3;
  const int row = (aspect_ratio.align - kFirst) / 3;
  if (height > width * ratio) {
    rect.set_height(width * ratio);
    rect.set_y(rect.y() + (height - rect.height()) * row / 2);
  }
  if (width > height / ratio) {
    rect.set_width(height / ratio);
    rect.set_x(rect.x() + (width - rect.width()) * column / 2);
  }
  return rect;
}

}  // namespace

ContentfulPaints::ContentfulPaints(CullRects& cull_rects,
                                   InkOverflow& ink_overflow,
                                   PaintProperties& paint_properties,
                                   Client& client)
    : cull_rects_(cull_rects),
      ink_overflow_(ink_overflow),
      paint_properties_(paint_properties),
      client_(client) {}

ContentfulPaints::~ContentfulPaints() = default;

void ContentfulPaints::Walk(const LayoutView& view) {
  if (IsFrameHidden(view)) {
    return;
  }
  PaintView(view);
  for (size_t i = 0; i < view.PhysicalFragmentCount(); ++i) {
    PaintBox(*view.GetPhysicalFragment(i), Context());
  }
  for (const LayoutObject* const box : inline_boxes_) {
    const Text& text = inline_texts_[box];
    if (text.object && !text.rect.IsEmpty()) {
      client_->DidPaintText(*text.object, text.rect, text.frame);
    }
  }
  inline_texts_.clear();
  inline_boxes_.clear();
}

// static
bool ContentfulPaints::ShowsImage(const LayoutObject& object,
                                  const Resource& image) {
  const LayoutImageResource* image_resource = nullptr;
  if (const auto* const layout_image = DynamicTo<LayoutImage>(object)) {
    // One that `content` gave stays as long as its box.
    if (layout_image->IsGeneratedContent()) {
      return true;
    }
    image_resource = layout_image->ImageResource();
  } else if (const auto* const svg_image =
                 DynamicTo<LayoutSVGImage>(object)) {
    image_resource = svg_image->ImageResource();
  }
  if (image_resource && image_resource->CachedImage() == &image) {
    return true;
  }
  const StyleImages& images = object.GetDocument().EnsureStyleImages();
  return std::ranges::any_of(
      object.Style().BackgroundLayers().Layers(),
      [&images, &image](const FillLayer& layer) {
        return layer.image && ResourceOf(images, *layer.image) == &image;
      });
}

void ContentfulPaints::PaintView(const LayoutView& view) {
  Document& document = view.GetDocument();
  if (!client_->HasFirstPaint()) {
    // ScrollableAreaPainter::PaintScrollCorner(), between two scroll bars. One
    // alone counts as no paint.
    const PhysicalBoxStrut scrollbars = view.ComputeScrollbars();
    if (scrollbars.HorizontalSum() && scrollbars.VerticalSum()) {
      client_->DidPaint();
    }
  }
  const LayoutObject* const box = BoxOfViewBackground(document);
  if (!box) {
    return;
  }
  const ComputedStyle& style = box->Style();
  if (!client_->HasFirstPaint() &&
      PaintsAnotherBackgroundColor(document, style)) {
    client_->DidPaint();
  }
  if (!client_->HasFirstContentfulPaint() && HasBackgroundImage(style)) {
    PaintViewBackgroundImages(view, style);
  }
}

void ContentfulPaints::PaintViewBackgroundImages(const LayoutView& view,
                                                 const ComputedStyle& style) {
  Document& document = view.GetDocument();
  const Element* const root = document.DocumentElement();
  const LayoutObject* const root_object =
      root ? root->GetLayoutObject() : nullptr;
  if (!root_object || !root_object->IsBox()) {
    return;
  }
  // The strategy is to issue draw commands in the root element's local space,
  // which requires mapping the document background rect.
  PhysicalRect document_rect = ScrollContainerOverflowRect(view);
  document_rect.offset -= ScrolledContentOffset(view);
  const PhysicalRect paint_rect =
      PhysicalRect::EnclosingRect(paint_properties_->MapRect(
          *paint_properties_->LocalBorderBox(view).transform,
          *paint_properties_->LocalBorderBox(*root_object).transform,
          gfx::RectF(document_rect)));
  BoxBackgroundPaintContext paint_context(To<LayoutBox>(*root_object),
                                          paint_rect);
  paint_context.SetFixedPositioningArea(ViewportIn(*root_object));
  const StyleImages& images = document.EnsureStyleImages();
  for (const FillLayer& layer : style.BackgroundLayers().Layers()) {
    if (!GeometryOfImage(layer, paint_context, images)) {
      continue;
    }
    if (IsContentful(*layer.image)) {
      client_->DidPaintContent();
    } else {
      client_->DidPaint();
    }
  }
}

bool ContentfulPaints::MayPaint(const LayoutBox& box,
                                const PhysicalBoxFragment& fragment,
                                const PhysicalOffset& offset_in_box) {
  // The ink of a box holds its border box, and what of it is out of there costs
  // more to know.
  if (cull_rects_->MayPaint(box, fragment.LocalRect() + offset_in_box)) {
    return true;
  }
  return cull_rects_->MayPaint(
      box, ink_overflow_->ApplyFiltersToRect(
               box, ink_overflow_->InkOverflowRect(fragment)) +
               offset_in_box);
}

void ContentfulPaints::PaintBox(const PhysicalBoxFragment& fragment,
                                Context context) {
  const auto& box = To<LayoutBox>(*fragment.GetLayoutObject());
  if (fragment.IsHiddenDueToLayout()) {
    return;
  }
  const bool has_layer = HasLayer(box);
  if (has_layer && box.Style().Opacity() == 0) {
    return;
  }
  const PhysicalOffset offset_in_box =
      fragment.IsFirstForNode()
          ? PhysicalOffset()
          : fragment.OffsetFromRootFragmentationContext() -
                box.GetPhysicalFragment(0)
                    ->OffsetFromRootFragmentationContext();
  if (has_layer && HasSelfPaintingLayer(box)) {
    context.is_culled = false;
  }
  if (!context.is_culled) {
    context.is_culled = !MayPaint(box, fragment, offset_in_box);
  }

  Text text;
  if (box.GetNode()) {
    context.text = &text;
    if (!context.is_culled && client_->WantsText(box)) {
      text.object = &box;
    }
  }
  const PhysicalOffset paint_offset =
      paint_properties_->LocalBorderBox(box).paint_offset + offset_in_box;
  if (!context.is_culled) {
    if (box.IsSVGForeignObject() && !client_->HasFirstContentfulPaint()) {
      client_->DidPaintContent();
    }
    if (box.Style().Visibility() == EVisibility::kVisible) {
      PaintDecorations(box, fragment,
                       PhysicalRect(paint_offset, fragment.Size()));
    }
  }
  if (box.ChildPaintBlockedByDisplayLock()) {
    return;
  }
  if (box.IsLayoutReplaced()) {
    PaintReplaced(box, paint_offset, context);
  } else {
    PaintContents(fragment, Lines{box, paint_offset, offset_in_box}, context);
  }
  if (text.object && !text.rect.IsEmpty()) {
    client_->DidPaintText(*text.object, text.rect, text.frame);
  }
}

void ContentfulPaints::PaintContents(const PhysicalBoxFragment& fragment,
                                     const Lines& lines,
                                     const Context& context) {
  const FragmentItems* const items = fragment.Items();
  if (items) {
    PaintItems(InlineCursor(fragment, *items), lines, PhysicalOffset(),
               context);
  }
  for (const PhysicalFragmentLink& link : fragment.Children()) {
    const auto* const child = DynamicTo<PhysicalBoxFragment>(link.get());
    if (!child || child->IsLayoutObjectDestroyedOrMoved()) {
      continue;
    }
    if (child->IsFragmentainerBox()) {
      PaintContents(*child,
                    Lines{lines.block, lines.paint_offset + link.Offset(),
                          lines.offset_in_block + link.Offset()},
                    context);
      continue;
    }
    // The others are among the items.
    if (items && !child->IsFloatingOrOutOfFlowPositioned()) {
      continue;
    }
    if (!IsHiddenBelow(*child->GetLayoutObject(), &lines.block)) {
      PaintBox(*child, context);
    }
  }
}

void ContentfulPaints::PaintItems(InlineCursor cursor,
                                  const Lines& lines,
                                  const PhysicalOffset& parent_offset,
                                  const Context& context) {
  for (; cursor; cursor.MoveToNextSkippingChildren()) {
    const FragmentItem& item = *cursor.CurrentItem();
    if (item.IsLayoutObjectDestroyedOrMoved() || item.IsHiddenDueToLayout()) {
      continue;
    }
    if (item.IsText()) {
      PaintText(cursor, lines, parent_offset, context);
      continue;
    }
    const PhysicalBoxFragment* const fragment = item.BoxFragment();
    if (item.Type() == FragmentItem::kLine || !fragment) {
      PaintItems(cursor.CursorForDescendants(), lines,
                 item.OffsetInContainerFragment(), context);
      continue;
    }
    if (fragment->IsInlineBox()) {
      PaintInlineBox(cursor, lines, context);
    } else if (!IsHiddenBelow(*fragment->GetLayoutObject(), &lines.block)) {
      PaintBox(*fragment, context);
    }
  }
}

void ContentfulPaints::PaintInlineBox(const InlineCursor& cursor,
                                      const Lines& lines,
                                      Context context) {
  const FragmentItem& item = *cursor.CurrentItem();
  const PhysicalBoxFragment& fragment = *item.BoxFragment();
  const auto& object = To<LayoutBoxModelObject>(*fragment.GetLayoutObject());
  if (HasSelfPaintingLayer(object)) {
    if (object.Style().Opacity() == 0) {
      return;
    }
    context.is_culled = false;
    if (object.GetNode()) {
      const auto [found, is_new] = inline_texts_.try_emplace(&object);
      context.text = &found->second;
      if (is_new && client_->WantsText(object)) {
        found->second.object = &object;
        inline_boxes_.push_back(&object);
      }
    }
  }
  const PhysicalOffset offset = item.OffsetInContainerFragment();
  if (!context.is_culled &&
      object.Style().Visibility() == EVisibility::kVisible &&
      cull_rects_->MayPaintIn(
          lines.block, ink_overflow_->SelfInkOverflowRect(cursor) + offset +
                           lines.offset_in_block)) {
    PaintDecorations(object, fragment,
                     PhysicalRect(lines.paint_offset + offset, item.Size()));
  }
  PaintItems(cursor.CursorForDescendants(), lines, offset, context);
}

void ContentfulPaints::PaintText(const InlineCursor& cursor,
                                 const Lines& lines,
                                 const PhysicalOffset& parent_offset,
                                 const Context& context) {
  const FragmentItem& item = *cursor.CurrentItem();
  if (context.is_culled || !item.TextLength() || !item.TextShapeResult() ||
      item.IsFlowControl() ||
      item.Style().Visibility() != EVisibility::kVisible) {
    return;
  }
  const bool is_wanted = context.text && context.text->object;
  if (!is_wanted && client_->HasFirstContentfulPaint()) {
    return;
  }

  const LayoutObject& text = *item.GetLayoutObject();
  gfx::Rect visual_rect;
  if (item.IsSvgText()) {
    visual_rect = gfx::ToEnclosingRect(
        svg_layout_support::VisualRectInLocalSVGCoordinates(*text.Parent()));
  } else {
    PhysicalRect ink = ink_overflow_->InkOverflowRect(cursor) +
                       item.OffsetInContainerFragment();
    if (!cull_rects_->MayPaintIn(lines.block, ink + lines.offset_in_block)) {
      return;
    }
    // The glyphs are drawn from a whole pixel on.
    const LayoutUnit line_top = lines.paint_offset.top + parent_offset.top;
    ink.Move(lines.paint_offset);
    ink.offset.top += LayoutUnit(line_top.Round()) - line_top;
    visual_rect = ToEnclosingRect(ink);
  }
  // A list marker's symbol is a drawing.
  if (const auto* const layout_text = DynamicTo<LayoutText>(&text);
      layout_text && layout_text->Symbol() != SymbolMarker::kNone) {
    if (!client_->HasFirstPaint()) {
      client_->DidPaint();
    }
    return;
  }

  // One that waits for its font draws nothing, but counts as the first text.
  const StyleFont& font =
      item.IsSvgText() ? item.ScaledFont() : *item.Style().GetFont();
  const bool draws = !font.GetFont().ShouldSkipDrawing();
  if (!client_->HasFirstContentfulPaint()) {
    if (!std::ranges::all_of(cursor.CurrentText(), [](char16_t character) {
          return character < 0x80 &&
                 absl::ascii_isspace(static_cast<unsigned char>(character));
        })) {
      client_->DidPaintContent();
    } else if (draws && !client_->HasFirstPaint()) {
      client_->DidPaint();
    }
  }
  if (is_wanted && draws) {
    Text& painted = *context.text;
    const uint32_t frame =
        client_->FrameOf(text, font.GetFont(), item.TextShapeResult());
    if (painted.rect.IsEmpty() || frame < painted.frame) {
      painted.rect = visual_rect;
      painted.frame = frame;
    } else if (frame == painted.frame) {
      painted.rect.Union(visual_rect);
    }
  }
}

void ContentfulPaints::PaintReplaced(const LayoutBox& box,
                                     const PhysicalOffset& paint_offset,
                                     const Context& context) {
  if (box.IsSVGRoot()) {
    PaintSvgChildren(box, context);
    return;
  }
  if (context.is_culled || box.Style().Visibility() != EVisibility::kVisible) {
    return;
  }
  if (const auto* const image = DynamicTo<LayoutImage>(box)) {
    PaintImage(*image, paint_offset);
  }
}

void ContentfulPaints::PaintImage(const LayoutImage& image,
                                  const PhysicalOffset& paint_offset) {
  const LayoutImageResource* const image_resource = image.ImageResource();
  if (!image_resource) {
    return;
  }
  const PhysicalRect content_rect =
      PhysicalContentBoxRect(image) + paint_offset;
  const Element* const element_of_image = image.GetElement();
  if (element_of_image && element_of_image->HasHTMLTagName(u"img") &&
      static_cast<const HTMLImageElement*>(element_of_image)
          ->IsFallbackImage()) {
    // LayoutImageResource::UseBrokenImage(): Blink draws the icon as an image
    // of its own, which is not the largest paint.
    if (!client_->HasFirstContentfulPaint() &&
        !ToPixelSnappedRect(content_rect).IsEmpty()) {
      client_->DidPaintContent();
    }
    return;
  }
  if (!image_resource->HasImage()) {
    // An outline where the image should be, but nothing where a poster should.
    if (!image.IsVideo() && content_rect.size.width > 2 &&
        content_rect.size.height > 2 && !client_->HasFirstPaint()) {
      client_->DidPaint();
    }
    return;
  }
  if (content_rect.IsEmpty() || image_resource->ErrorOccurred() ||
      !image_resource->IsSizeAvailable()) {
    return;
  }
  const PhysicalRect dest_rect = image.ReplacedContentRect() + paint_offset;
  gfx::Rect rect = ToPixelSnappedRect(dest_rect);
  if (rect.IsEmpty()) {
    return;
  }
  if (image.ClipsToContentBox() && !content_rect.Contains(dest_rect)) {
    rect.Intersect(ToPixelSnappedRect(content_rect));
    if (rect.IsEmpty()) {
      return;
    }
  }

  Resource* resource = image_resource->CachedImage();
  bool is_contentful = true;
  if (image.IsGeneratedContent()) {
    const StyleImage& style_image =
        static_cast<const LayoutImageResourceStyleImage*>(image_resource)
            ->GetStyleImage();
    resource = ResourceOf(image.GetDocument().EnsureStyleImages(), style_image);
    is_contentful = IsContentful(style_image);
  }
  if (!is_contentful) {
    if (!client_->HasFirstPaint()) {
      client_->DidPaint();
    }
    return;
  }
  if (!client_->HasFirstContentfulPaint()) {
    client_->DidPaintContent();
  }
  if (Element* const element = image.GetElement();
      element && resource && resource->HasImage()) {
    client_->DidPaintImage(
        Image{image, *element, *resource, /*is_background=*/false,
              NaturalSizeOf(*resource, image_resource->ImageOrientation(),
                            gfx::SizeF(dest_rect.size)),
              rect});
  }
}

void ContentfulPaints::PaintSvgChildren(const LayoutObject& parent,
                                        const Context& context) {
  for (const LayoutObject* child = parent.SlowFirstChild(); child;
       child = child->NextSibling()) {
    if (const auto* const box = DynamicTo<LayoutBox>(child)) {
      // A <text> and a <foreignObject>.
      for (size_t i = 0; i < box->PhysicalFragmentCount(); ++i) {
        PaintBox(*box->GetPhysicalFragment(i), context);
      }
      continue;
    }
    if (child->IsSVGHiddenContainer()) {
      continue;
    }
    if (child->IsSVGContainer()) {
      // An empty viewBox disables the rendering of its element.
      if (!child->IsSVGViewportContainer() ||
          !static_cast<const SVGViewportContainerElement*>(child->GetElement())
               ->HasEmptyViewBox()) {
        PaintSvgChildren(*child, context);
      }
      continue;
    }
    const ComputedStyle& style = child->Style();
    if (context.is_culled || style.Visibility() != EVisibility::kVisible ||
        !cull_rects_->MayPaint(
            *child,
            PhysicalRect::EnclosingRect(
                svg_layout_support::VisualRectInLocalSVGCoordinates(*child)))) {
      continue;
    }
    if (const auto* const image = DynamicTo<LayoutSVGImage>(child)) {
      PaintSvgImage(*image);
    } else if (const auto* const shape = DynamicTo<LayoutSVGShape>(child);
               shape && !shape->IsShapeEmpty() &&
               (PaintsAnything(style.FillPaint()) ||
                (PaintsAnything(style.StrokePaint()) &&
                 !style.StrokeWidth().IsZero())) &&
               !client_->HasFirstContentfulPaint()) {
      client_->DidPaintContent();
    }
  }
}

void ContentfulPaints::PaintSvgImage(const LayoutSVGImage& image) {
  const LayoutImageResource* const image_resource = image.ImageResource();
  if (!image_resource || !image_resource->HasImage() ||
      !image.IsObjectBoundingBoxValid() || image_resource->ErrorOccurred()) {
    return;
  }
  if (!client_->HasFirstContentfulPaint()) {
    client_->DidPaintContent();
  }
  Resource* const resource = image_resource->CachedImage();
  if (!resource || !resource->HasImage()) {
    return;
  }
  const float zoom = image.Style().EffectiveZoom();
  const gfx::RectF box = image.ObjectBoundingBox();
  const gfx::SizeF box_size = gfx::ScaleSize(box.size(), zoom);
  auto& element = static_cast<SVGImageElement&>(*image.GetElement());
  const SVGPreserveAspectRatioValue& aspect_ratio =
      element.PreserveAspectRatio()->BaseValue();
  constexpr uint16_t kNone = 1;
  const gfx::Size natural_size = NaturalSizeOf(
      *resource, image_resource->ImageOrientation(),
      aspect_ratio.align == kNone
          ? ConcreteObjectSize(image_resource->GetNaturalDimensions(zoom),
                               box_size)
          : box_size);
  client_->DidPaintImage(
      Image{image, element, *resource, /*is_background=*/false, natural_size,
            gfx::ToEnclosingRect(
                FitImage(box, gfx::SizeF(natural_size), aspect_ratio))});
}

void ContentfulPaints::PaintDecorations(const LayoutBoxModelObject& object,
                                        const PhysicalBoxFragment& fragment,
                                        const PhysicalRect& paint_rect) {
  if (object.IsLayoutView()) {
    // PaintView().
    return;
  }
  const ComputedStyle& style = object.Style();
  // The view paints that of the root element, or of the body.
  const bool has_background = !BackgroundTransfersToView(object);
  if (has_background && HasBackgroundImage(style) && !paint_rect.IsEmpty()) {
    PaintBackgroundImages(object, fragment, paint_rect);
  }

  if (!client_->HasFirstContentfulPaint()) {
    const StyleImages& images = object.GetDocument().EnsureStyleImages();
    const auto paints_image = [&images](const StyleImage* image) {
      return image && IsContentful(*image) &&
             CanRenderStyleImage(*image, images);
    };
    if ((style.HasBorder() && paints_image(style.BorderImageSource())) ||
        paints_image(style.MaskBoxImageSource()) ||
        std::ranges::any_of(style.MaskLayers().Layers(),
                            [&paints_image](const FillLayer& layer) {
                              return paints_image(layer.image.get());
                            })) {
      client_->DidPaintContent();
    }
  }
  if (client_->HasFirstPaint()) {
    return;
  }
  const PhysicalBoxStrut scrollbars = fragment.Scrollbar();
  const bool has_corner =
      (scrollbars.HorizontalSum() && scrollbars.VerticalSum()) ||
      (style.Resize() != EResize::kNone && object.IsScrollContainer());
  const bool has_rule =
      object.IsMulticolContainer() && HasVisibleColumnRule(fragment, style);
  if ((has_background && !paint_rect.IsEmpty() &&
       IsVisible(style, style.BackgroundColor())) ||
      HasVisibleBorder(style) || style.BoxShadow() ||
      style.EffectiveAppearance() != AppearanceValue::kNone ||
      (style.HasOutline() && IsVisible(style, style.OutlineColor())) ||
      has_corner || has_rule) {
    client_->DidPaint();
  }
}

std::optional<PhysicalRect> ContentfulPaints::FixedPositioningArea(
    const LayoutObject& object) {
  for (const LayoutObject* around = &object; !around->IsLayoutView();
       around = around->Parent()) {
    if (HasLayer(*around) && HasTransformRelatedProperty(*around) &&
        (LayerTransform(*around) ||
         around->Style().HasWillChangeAnyTransformProperty())) {
      return std::nullopt;
    }
  }
  return ViewportIn(object);
}

PhysicalRect ContentfulPaints::ViewportIn(const LayoutObject& object) {
  const LayoutView& view = *object.View();
  const gfx::RectF corner = paint_properties_->MapRect(
      *paint_properties_->LocalBorderBox(view).transform,
      *paint_properties_->LocalBorderBox(object).transform, gfx::RectF());
  return PhysicalRect(PhysicalOffset::FromPointFRound(corner.origin()),
                      PhysicalContentBoxRect(view).size);
}

void ContentfulPaints::PaintBackgroundImages(
    const LayoutBoxModelObject& object,
    const PhysicalBoxFragment& fragment,
    const PhysicalRect& paint_rect) {
  const ComputedStyle& style = object.Style();
  const StyleImages& images = object.GetDocument().EnsureStyleImages();
  // The one at the bottom is painted first.
  for (const FillLayer& layer :
       base::Reversed(style.BackgroundLayers().Layers())) {
    const LayoutBox* const scroller =
        layer.attachment == CssValueId::kLocal && fragment.IsScrollContainer()
            ? &To<LayoutBox>(object)
            : nullptr;
    PhysicalRect layer_rect = paint_rect;
    if (scroller) {
      // BoxFragmentPainter::AdjustRectForScrolledContent(): the paint rect
      // reflects a scrolled content box with borders at the ends.
      layer_rect = ScrollContainerOverflowRect(*scroller);
      layer_rect.Expand(fragment.Borders());
      layer_rect.offset += paint_rect.offset - ScrolledContentOffset(*scroller);
    }
    BoxBackgroundPaintContext paint_context(fragment, layer_rect);
    if (layer.attachment == CssValueId::kFixed) {
      if (const std::optional<PhysicalRect> area =
              FixedPositioningArea(object)) {
        paint_context.SetFixedPositioningArea(*area);
      }
    }
    const std::optional<BackgroundImageGeometry> geometry =
        GeometryOfImage(layer, paint_context, images);
    if (!geometry) {
      continue;
    }
    if (!IsContentful(*layer.image)) {
      if (!client_->HasFirstPaint()) {
        client_->DidPaint();
      }
      continue;
    }
    if (!client_->HasFirstContentfulPaint()) {
      client_->DidPaintContent();
    }
    Resource* const resource = ResourceOf(images, *layer.image);
    // Nothing hears of those of a pseudo-element whose element has no box.
    Element* const element = GeneratingElement(object);
    const LayoutObject* const box =
        element ? element->GetLayoutObject() : nullptr;
    if (!resource || !box) {
      continue;
    }
    gfx::Rect rect =
        gfx::ToEnclosingRect(gfx::RectF(geometry->SnappedDestRect()));
    std::optional<gfx::Rect> rect_in_contents;
    if (scroller && PaintsBackgroundInContents(*scroller)) {
      PhysicalRect scrolled_rect = geometry->SnappedDestRect();
      scrolled_rect.Move(ScrolledContentOffset(*scroller));
      rect_in_contents = gfx::ToEnclosingRect(gfx::RectF(scrolled_rect));
      PhysicalRect clip_rect = OverflowClipRect(fragment);
      clip_rect.Move(paint_rect.offset);
      rect.Intersect(gfx::ToEnclosingRect(gfx::RectF(clip_rect)));
    }
    client_->DidPaintImage(Image{
        object, *element, *resource, /*is_background=*/true,
        NaturalSizeOf(*resource, style.ImageOrientation(),
                      gfx::SizeF(geometry->TileSize())),
        rect, rect_in_contents,
        /*may_be_largest_paint=*/!box->IsDocumentElement() && !box->IsBody()});
  }
}

}  // namespace mitto
