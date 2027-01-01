// Copyright 2017 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The texts and the images that a frame paints, which paint timing goes by.
//
// Blink's painters tell PaintTimingDetector of them as they paint. A Page
// paints nothing, so this walks the boxes of a document, by the same rules and
// in the order of its boxes instead of its layers, which decides nothing but
// which of two of the same size counts.
//
// Upstream: third_party/blink/renderer/core/paint/box_fragment_painter.cc
// Upstream: third_party/blink/renderer/core/paint/box_painter_base.cc
// Upstream: third_party/blink/renderer/core/paint/image_painter.cc
// Upstream: third_party/blink/renderer/core/paint/inline_box_fragment_painter.cc
// Upstream: third_party/blink/renderer/core/paint/paint_layer_painter.cc
// Upstream: third_party/blink/renderer/core/paint/svg_image_painter.cc
// Upstream: third_party/blink/renderer/core/paint/text_fragment_painter.cc
// Upstream: third_party/blink/renderer/core/paint/view_painter.cc

#ifndef MITTO_LAYOUT_CONTENTFUL_PAINTS_H_
#define MITTO_LAYOUT_CONTENTFUL_PAINTS_H_

#include <stdint.h>

#include <optional>
#include <unordered_map>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "mitto/geometry/physical_offset.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class ComputedStyle;
class CullRects;
class Element;
class InkOverflow;
class InlineCursor;
class LayoutBox;
class LayoutBoxModelObject;
class LayoutImage;
class LayoutObject;
class LayoutSVGImage;
class LayoutView;
class PaintProperties;
class PhysicalBoxFragment;
class Resource;
struct PhysicalRect;

namespace fonts {
class Font;
class ShapeResult;
}  // namespace fonts

class ContentfulPaints {
  CPPGC_STACK_ALLOCATED();

 public:
  // Of one image that something paints.
  struct Image {
    CPPGC_STACK_ALLOCATED();

   public:
    // The box of the image, or the one that has it as a background, and the
    // element that it is of, which is not a pseudo-element.
    const LayoutObject& object;
    Element& element;
    Resource& resource;
    bool is_background;
    // In its own pixels, or in those of the tile where it is an SVG.
    gfx::Size natural_size;
    // In the space that `object` is painted in.
    gfx::Rect rect;
    // For one among the contents of `object`, which are cut and scroll: where
    // it is in them.
    std::optional<gfx::Rect> rect_in_contents;
    // IsBodyOrDocumentElement(): the backgrounds of the root element and of the
    // body may not, nor may those of their pseudo-elements.
    bool may_be_largest_paint = true;
  };

  // PaintTiming and PaintTimingDetector, which hear of nothing that a layer
  // without opacity hides.
  class Client {
   public:
    virtual ~Client() = default;

    // Whether there was a first paint, and one with a text or an image. After
    // both, only what is to be recorded is looked for.
    virtual bool HasFirstPaint() const = 0;
    virtual bool HasFirstContentfulPaint() const = 0;
    virtual void DidPaint() = 0;
    virtual void DidPaintContent() = 0;

    // TextPaintTimingDetector::ShouldWalkObject(), of a box with a node, and
    // RecordAggregatedText(), once for each box that wants it. `rect` is in
    // the space that `object` is painted in.
    virtual bool WantsText(const LayoutBoxModelObject& object) const = 0;
    // The number of the frame that first painted `text`, which `font` draws, of
    // which `shape_result` has the glyphs, if any. Of the texts of a box those
    // of the first such frame count.
    virtual uint32_t FrameOf(const LayoutObject& text,
                             const fonts::Font& font,
                             const fonts::ShapeResult* shape_result) const = 0;
    virtual void DidPaintText(const LayoutBoxModelObject& object,
                              const gfx::Rect& rect,
                              uint32_t frame) = 0;
    // ImagePaintTimingDetector::RecordImage(), and that of ElementTiming.
    virtual void DidPaintImage(const Image& image) = 0;
  };

  // With what the frames of the process are laid out with.
  ContentfulPaints(CullRects& cull_rects,
                   InkOverflow& ink_overflow,
                   PaintProperties& paint_properties,
                   Client& client);
  ContentfulPaints(const ContentfulPaints&) = delete;
  ContentfulPaints& operator=(const ContentfulPaints&) = delete;
  ~ContentfulPaints();

  // Tells the client what the document of `view` paints, without the frames in
  // it.
  void Walk(const LayoutView& view);

  // Whether `object` has `image` as its own or as a background.
  static bool ShowsImage(const LayoutObject& object, const Resource& image);

 private:
  // ScopedPaintTimingDetectorBlockPaintHook: the text of one box.
  struct Text {
    // Null for one that wants no text.
    CPPGC_PLUGIN_IGNORE("The document holds the boxes.")
    raw_ptr<const LayoutBoxModelObject> object = nullptr;
    // Empty until one of its texts is found.
    gfx::Rect rect;
    uint32_t frame = 0;
  };

  // What a box is painted in.
  struct Context {
    CPPGC_STACK_ALLOCATED();

   public:
    // Of the nearest box around with a node, or null.
    Text* text = nullptr;
    // Whether the box around is not painted, as it is out of the way. What has
    // a layer in it may still be.
    bool is_culled = false;
  };

  // The lines of a block, or of one of its columns.
  struct Lines {
    CPPGC_STACK_ALLOCATED();

   public:
    const LayoutBox& block;
    PhysicalOffset paint_offset;
    // From the corner of the block.
    PhysicalOffset offset_in_block;
  };

  void PaintView(const LayoutView& view);
  // ViewPainter::PaintRootElementGroup(), of the layers that `style` gives.
  void PaintViewBackgroundImages(const LayoutView& view,
                                 const ComputedStyle& style);
  // BoxFragmentPainter::Paint().
  void PaintBox(const PhysicalBoxFragment& fragment, Context context);
  void PaintContents(const PhysicalBoxFragment& fragment,
                     const Lines& lines,
                     const Context& context);
  // Of the items that `cursor` goes through, in a line or in an inline box at
  // `parent_offset`.
  void PaintItems(InlineCursor cursor,
                  const Lines& lines,
                  const PhysicalOffset& parent_offset,
                  const Context& context);
  void PaintInlineBox(const InlineCursor& cursor,
                      const Lines& lines,
                      Context context);
  void PaintText(const InlineCursor& cursor,
                 const Lines& lines,
                 const PhysicalOffset& parent_offset,
                 const Context& context);
  void PaintReplaced(const LayoutBox& box,
                     const PhysicalOffset& paint_offset,
                     const Context& context);
  void PaintImage(const LayoutImage& image, const PhysicalOffset& paint_offset);
  // What is in an svg, by its boxes.
  void PaintSvgChildren(const LayoutObject& parent, const Context& context);
  void PaintSvgImage(const LayoutSVGImage& image);

  // The backgrounds, the borders and the like of a box, or of what an inline
  // box has in one line.
  void PaintDecorations(const LayoutBoxModelObject& object,
                        const PhysicalBoxFragment& fragment,
                        const PhysicalRect& paint_rect);
  void PaintBackgroundImages(const LayoutBoxModelObject& object,
                             const PhysicalBoxFragment& fragment,
                             const PhysicalRect& paint_rect);
  // BoxBackgroundPaintContext::HasBackgroundFixedToViewport() and
  // FixedAttachmentPositioningArea(): the viewport in the space that `object`
  // is painted in, or nullopt where a transform around it lets it scroll.
  std::optional<PhysicalRect> FixedPositioningArea(const LayoutObject& object);
  PhysicalRect ViewportIn(const LayoutObject& object);

  // PaintInfo::IntersectsCullRect(), without a look at what is around the box
  // where that decides nothing.
  bool MayPaint(const LayoutBox& box,
                const PhysicalBoxFragment& fragment,
                const PhysicalOffset& offset_in_box);

  const raw_ref<CullRects> cull_rects_;
  const raw_ref<InkOverflow> ink_overflow_;
  const raw_ref<PaintProperties> paint_properties_;
  const raw_ref<Client> client_;
  // Those of inline boxes with a layer, which paints all of its lines at once,
  // and the boxes in the order in which they come.
  CPPGC_PLUGIN_IGNORE("The document holds the boxes.")
  std::unordered_map<const LayoutObject*, Text> inline_texts_;
  CPPGC_PLUGIN_IGNORE("The document holds the boxes.")
  std::vector<const LayoutObject*> inline_boxes_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_CONTENTFUL_PAINTS_H_
