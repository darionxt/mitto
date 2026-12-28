// Copyright 2015 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/paint_timing.h"

#include <algorithm>
#include <numeric>
#include <optional>
#include <string>
#include <utility>

#include "base/check.h"
#include "base/check_deref.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/animation_frame_controller.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_load_timing.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_places.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/frame_widget.h"
#include "mitto/dom/image_header.h"
#include "mitto/dom/image_loader.h"
#include "mitto/dom/largest_contentful_paint.h"
#include "mitto/dom/node.h"
#include "mitto/dom/performance.h"
#include "mitto/dom/performance_element_timing.h"
#include "mitto/dom/performance_entry.h"
#include "mitto/dom/performance_paint_timing.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/text.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/contentful_paints.h"
#include "mitto/layout/cull_rects.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/ink_overflow.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/natural_sizing_info.h"
#include "mitto/layout/paint_properties.h"
#include "mitto/page_messages.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/size_f.h"
#include "url/gurl.h"
#include "url/url_constants.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// ElementTiming::kInlineImageMaxChars.
constexpr size_t kInlineImageMaxChars = 100;

// How many frames keep their times before a look makes them needless.
constexpr size_t kMaxKeptFrames = 4096;

// ElementTiming::IsNeededForElementOrContainerTiming().
bool IsForElementTiming(const Element* element) {
  return element && element->FindAttribute(u"elementtiming") &&
         !element->IsInShadowTree();
}

// The element of a record that scripts may see.
Element* ExposedElement(Node& node) {
  return node.IsElementNode() && node.GetPseudoId() == kPseudoIdNone &&
                 !node.IsInShadowTree()
             ? static_cast<Element*>(&node)
             : nullptr;
}

std::u16string IdOf(const Element* element) {
  const std::u16string* const id =
      element ? element->FindAttribute(u"id") : nullptr;
  return id ? *id : std::u16string();
}

// Of an image, cut if it is that of a data: URL.
std::u16string ReportedUrl(const Resource& image) {
  const GURL& url = image.Url();
  std::u16string result = base::UTF8ToUTF16(url.possibly_invalid_spec());
  if (url.SchemeIs(url::kDataScheme)) {
    result.resize(std::min(result.size(), kInlineImageMaxChars));
  }
  return result;
}

// 12.3.1 of Paint Timing: the presentation time is coarsened to the next
// multiple of 4 milliseconds, unless the document may know better.
base::TimeDelta CoarsenedPresentationTime(const Window& window,
                                          base::TimeTicks time) {
  return (time - window.TimeOrigin()).CeilToMultiple(base::Milliseconds(4));
}

// Whether TextPaintTimingDetector::RecordAggregatedText() takes the text of a
// box of `style` as visible. It asks for its `color`, whatever fills the text.
bool IsTextVisible(const ComputedStyle& style) {
  return style.GetCurrentColor().Alpha() > 0 || style.TextShadow() ||
         style.TextStrokeWidth() > 0;
}

// ImageResourceContent::IntrinsicSize().
gfx::Size NaturalSizeOf(const ImageHeader& image,
                        RespectImageOrientationEnum orientation) {
  if (image.kind != ImageHeader::Kind::kSvg) {
    return image.Size(orientation);
  }
  // SVGImage::SizeWithConfig(), with 0 for what the SVG does not say.
  const NaturalSizingInfo& sizing = image.sizing;
  return ToRoundedSize(PhysicalSize::FromSizeFFloor(
      gfx::SizeF(sizing.has_width ? sizing.size.width() : 0,
                 sizing.has_height ? sizing.size.height() : 0)));
}

// Whether an image of `object` that is no background counts for Element
// Timing: that of an <img>, a video or an <image>.
bool IsImageOrVideo(const LayoutObject& object) {
  const Element* const element = object.GetElement();
  return element && (element->HasHTMLTagName(u"img") ||
                     element->HasHTMLTagName(u"video") ||
                     IsSVGElementNamed(element, u"image"));
}

}  // namespace

// Records what a look finds.
class PaintTiming::Painter final : public ContentfulPaints::Client {
  CPPGC_STACK_ALLOCATED();

 public:
  Painter(PaintTiming& timing,
          const LayoutView& view,
          const LayoutView& root_view,
          FramePlaces& places,
          PendingEntries& entries)
      : timing_(timing),
        view_(view),
        root_view_(root_view),
        places_(places),
        entries_(entries),
        scale_(static_cast<float>(
            view.GetDocument().DefaultView()->Start().scale)) {
    for (size_t i = 0; i < timing.recorded_images_.size(); ++i) {
      const RecordedImage& each = timing.recorded_images_[i];
      recorded_images_.emplace(std::pair(each.object.Get(), each.image.Get()),
                               i);
    }
  }

  // ContentfulPaints::Client:
  bool HasFirstPaint() const override { return timing_.has_first_paint_; }
  bool HasFirstContentfulPaint() const override {
    return timing_.has_first_contentful_paint_;
  }
  void DidPaint() override {
    if (!timing_.has_first_paint_) {
      timing_.has_first_paint_ = true;
      entries_.has_first_paint = true;
    }
  }
  void DidPaintContent() override {
    DidPaint();
    if (!timing_.has_first_contentful_paint_) {
      timing_.has_first_contentful_paint_ = true;
      entries_.has_first_contentful_paint = true;
    }
  }

  bool WantsText(const LayoutBoxModelObject& object) const override {
    return !object.HasRecordedTextPaint() &&
           (!timing_.had_input_or_scroll_ ||
            IsForElementTiming(object.GetElement()));
  }

  uint32_t FrameOf(const LayoutObject& text,
                   const fonts::Font& font,
                   const fonts::ShapeResult* shape_result) const override {
    const Node* const node = text.GetNode();
    uint32_t frame = node && node->IsTextNode()
                         ? static_cast<const Text*>(node)->FrameOfFirstPaint()
                         : 0;
    // One that waited for a font of its glyphs was not painted before that
    // came, nor while the page waited for another face of its font. It shows
    // only now if it was there at the last look.
    if (shape_result) {
      for (const fonts::ShapedRun& run : shape_result->runs()) {
        if (run.font) {
          frame = std::max(frame, run.font->GetFramesOfWait().end);
        }
      }
    }
    return FrameSinceLastLook(font.FrameWithoutWait(frame));
  }

  void DidPaintText(const LayoutBoxModelObject& object,
                    const gfx::Rect& rect,
                    uint32_t frame) override {
    if (!IsTextVisible(object.Style())) {
      return;
    }
    object.SetHasRecordedTextPaint();

    Record record;
    record.frame = frame;
    record.node = object.GetNode();
    record.node_box = &object;
    record.size = VisualRect(object, rect).size().GetArea();
    if (Element* const element = object.GetElement();
        IsForElementTiming(element)) {
      record.SetElementForTiming(*element);
      if (record.size) {
        record.intersection_rect = IntersectionRect(object, rect);
      }
    }
    if (record.size || record.element_for_timing) {
      entries_.records.push_back(std::move(record));
    }
  }

  void DidPaintImage(const ContentfulPaints::Image& image) override {
    if (image.resource.ErrorOccurred()) {
      return;
    }
    RecordedImage& recorded = RecordedImageOf(image.object, image.resource);
    Record record;
    if (!recorded.is_for_element_timing &&
        (image.is_background || IsImageOrVideo(image.object))) {
      recorded.is_for_element_timing = true;
      if (IsForElementTiming(&image.element)) {
        record.SetElementForTiming(image.element);
        record.intersection_rect = IntersectionRect(image.object, image.rect);
        record.natural_size = NaturalSizeOf(
            *image.resource.Image(), image.object.Style().ImageOrientation());
      }
    }
    if (image.may_be_largest_paint && !recorded.is_for_largest_paint &&
        !timing_.had_input_or_scroll_) {
      // One that does not show yet is looked at again once it is painted again,
      // which a scroll does not bring about, unless it gives or takes the box a
      // space of its own.
      PhysicalRect painted_at(image.rect_in_contents.value_or(image.rect));
      painted_at.Move(PaintProperties::PaintOffsetOf(image.object));
      if (recorded.hidden_at != painted_at) {
        const std::optional<uint64_t> size = EffectiveVisualSize(image);
        recorded.is_for_largest_paint = size.has_value();
        recorded.hidden_at = painted_at;
        record.size = size.value_or(0);
      }
    }
    if (!record.size && !record.element_for_timing) {
      return;
    }

    const auto [frame, load_time] = FrameAndLoadTimeOf(image);
    record.frame = frame;
    record.load_time = load_time;
    record.image = &image.resource;
    record.node = image.is_background ? &image.element : image.object.GetNode();
    record.node_box = record.node->GetLayoutObject();
    entries_.records.push_back(std::move(record));
  }

 private:
  RecordedImage& RecordedImageOf(const LayoutObject& object,
                                 const Resource& image) {
    const auto [found, is_new] = recorded_images_.try_emplace(
        std::pair(&object, &image), timing_.recorded_images_.size());
    if (is_new) {
      RecordedImage recorded;
      recorded.object = &object;
      recorded.image = &image;
      timing_.recorded_images_.push_back(recorded);
    }
    return timing_.recorded_images_[found->second];
  }

  // The frame that first painted what came with `frame`, or had been there
  // before the last look, which did not see it: it is this one that does.
  uint32_t FrameSinceLastLook(uint32_t frame) const {
    return frame > timing_.last_look_ && frame < timing_.next_frame_
               ? frame
               : timing_.next_frame_;
  }

  const FrameTimes& TimesOf(uint32_t frame) const {
    return timing_.frames_[frame - timing_.last_look_ - 1];
  }

  // The first frame that ended after the image had come, and its box, and
  // ImagePaintTimingDetector::LoadTime().
  std::pair<uint32_t, base::TimeTicks> FrameAndLoadTimeOf(
      const ContentfulPaints::Image& image) const {
    const base::TimeTicks load_end = image.resource.LoadEnd();
    const auto loaded = std::ranges::lower_bound(
        timing_.frames_, load_end, {}, &FrameTimes::rendering_update_end);
    const uint32_t frame_of_load =
        load_end <= timing_.time_of_last_look_
            ? 0
            : timing_.last_look_ + 1 +
                  static_cast<uint32_t>(loaded - timing_.frames_.begin());
    const ImageLoader* const loader =
        image.is_background ? nullptr : ImageLoader::Of(image.element);
    const uint32_t frame_of_element =
        loader ? loader->FrameOfFirstPaint(image.resource) : 0;
    const uint32_t frame =
        FrameSinceLastLook(std::max(frame_of_load, frame_of_element));
    // ImagePaintTimingDetector::NotifyImageFinished(): a box hears of an image
    // that has come before it as it takes it.
    const base::TimeTicks time_of_box = frame_of_load >= frame
                                            ? base::TimeTicks()
                                            : TimesOf(frame).first_content;
    const base::TimeTicks time_of_element =
        loader ? std::min(loader->TimeOfFirstPaint(image.resource),
                          TimesOf(frame).rendering_update_end)
               : base::TimeTicks();
    return {frame, std::max({load_end, time_of_box, time_of_element})};
  }

  gfx::RectF ToDips(const gfx::RectF& rect) const {
    return gfx::ScaleRect(rect, 1 / scale_);
  }

  // PaintTimingDetector::CalculateVisualRect(): what of `rect`, in the space
  // that `object` is painted in, shows in the page.
  gfx::RectF VisualRect(const LayoutObject& object, const gfx::Rect& rect) {
    const gfx::RectF visual_rect = places_.GetPaintProperties().VisualRectIn(
        root_view_, object, gfx::RectF(rect), places_.GetInkOverflow());
    const FramePlaces::Place* const place = places_.PlaceOf(root_view_);
    if (!place) {
      return ToDips(visual_rect);
    }
    // LocalFrameView::MapToVisualRectInRemoteRootFrame().
    PhysicalRect result = PhysicalRect::EnclosingRect(visual_rect);
    if (!result.InclusiveIntersect(
            PhysicalRect(place->main_frame_intersection))) {
      return gfx::RectF();
    }
    const auto to_page = [place](const PhysicalRect& each) {
      return PhysicalRect::EnclosingRect(
          place->main_frame_transform.MapRect(gfx::RectF(each)));
    };
    result = to_page(result);
    if (place->viewport_intersection.IsEmpty() ||
        !result.InclusiveIntersect(PhysicalRect(ToPixelSnappedRect(
            to_page(PhysicalRect(place->viewport_intersection)))))) {
      return gfx::RectF();
    }
    return ToDips(gfx::RectF(result));
  }

  // ElementTiming::ComputeIntersectionRect(): the same in its own frame.
  gfx::RectF IntersectionRect(const LayoutObject& object,
                              const gfx::Rect& rect) {
    return ToDips(places_.GetPaintProperties().VisualRectIn(
        view_, object, gfx::RectF(rect), places_.GetInkOverflow()));
  }

  // LargestContentfulPaintCalculator::ComputeEffectiveVisualSize() and
  // IsEligibleForLcp(): 0 for an image that is no candidate, and nullopt for
  // one that may yet become one.
  std::optional<uint64_t> EffectiveVisualSize(
      const ContentfulPaints::Image& image) {
    uint64_t size = VisualRect(image.object, image.rect).size().GetArea();
    // An SVG image size is computed with respect to the virtual viewport of the
    // SVG, so `size` can be larger than the viewport in edge cases.
    if (size >= ViewportSize()) {
      return 0;
    }
    const uint64_t natural_area = image.natural_size.Area64();
    if (natural_area == 0) {
      return std::nullopt;
    }
    const uint64_t bounding_client_area =
        ToDips(gfx::RectF(image.rect)).size().GetArea();
    if (bounding_client_area > natural_area) {
      size = static_cast<double>(size) * natural_area / bounding_client_area;
    }
    if (size == 0) {
      return std::nullopt;
    }
    // Only for images that the document may read, so that it learns nothing of
    // the length of others.
    constexpr double kMinimumEntropyForLCP = 0.05;
    if (image.resource.IsCorsSameOrigin() &&
        image.resource.ContentSizeForEntropy() * 8.0 / size <
            kMinimumEntropyForLCP) {
      return 0;
    }
    return size;
  }

  // ImagePaintTimingDetector::ViewportSize(): of the page, also for a frame.
  uint64_t ViewportSize() {
    if (!viewport_size_) {
      const Window& window = *view_.GetDocument().DefaultView();
      const Window* const page_window = window.GetFrame()->Top().DomWindow();
      const gfx::SizeF size =
          page_window && page_window->HasDocument()
              ? gfx::ScaleSize(gfx::SizeF(FrameScrolling::VisibleViewportSize(
                                   page_window->GetDocument())),
                               1 / scale_)
              : gfx::SizeF(window.Start().viewport_width,
                           window.Start().viewport_height);
      viewport_size_ = size.GetArea();
    }
    return *viewport_size_;
  }

  PaintTiming& timing_;
  const LayoutView& view_;
  const LayoutView& root_view_;
  FramePlaces& places_;
  PendingEntries& entries_;
  const float scale_;
  std::optional<uint64_t> viewport_size_;
  // Where in the images that are recorded each of them is.
  absl::flat_hash_map<std::pair<const LayoutObject*, const Resource*>, size_t>
      recorded_images_;
};

PaintTiming::Record::Record() = default;
PaintTiming::Record::Record(const Record&) = default;
PaintTiming::Record& PaintTiming::Record::operator=(const Record&) = default;
PaintTiming::Record::~Record() = default;

void PaintTiming::Record::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(node);
  visitor->Trace(node_box);
  visitor->Trace(image);
  visitor->Trace(element_for_timing);
}

void PaintTiming::Record::SetElementForTiming(Element& element) {
  element_for_timing = &element;
  identifier = *element.FindAttribute(u"elementtiming");
  id = IdOf(&element);
}

bool PaintTiming::Record::WasNodeRemoved() const {
  return !node || !node_box || node->GetLayoutObject() != node_box;
}

PaintTiming::RecordedImage::RecordedImage() = default;
PaintTiming::RecordedImage::RecordedImage(const RecordedImage&) = default;
PaintTiming::RecordedImage& PaintTiming::RecordedImage::operator=(
    const RecordedImage&) = default;
PaintTiming::RecordedImage::~RecordedImage() = default;

void PaintTiming::RecordedImage::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(object);
  visitor->Trace(image);
}

PaintTiming::PendingEntries::PendingEntries() = default;
PaintTiming::PendingEntries::PendingEntries(const PendingEntries&) = default;
PaintTiming::PendingEntries::PendingEntries(PendingEntries&&) = default;
PaintTiming::PendingEntries& PaintTiming::PendingEntries::operator=(
    const PendingEntries&) = default;
PaintTiming::PendingEntries& PaintTiming::PendingEntries::operator=(
    PendingEntries&&) = default;
PaintTiming::PendingEntries::~PendingEntries() = default;

void PaintTiming::PendingEntries::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(records);
}

bool PaintTiming::PendingEntries::WerePresented() const {
  return std::ranges::none_of(frames, [](const FrameTimes& times) {
    return times.presentation.is_null();
  });
}

PaintTiming::PaintTiming(Document& document) : document_(&document) {}

PaintTiming::~PaintTiming() = default;

void PaintTiming::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(recorded_images_);
  visitor->Trace(pending_entries_);
  visitor->Trace(awaited_images_);
  visitor->Trace(largest_text_);
  visitor->Trace(largest_image_);
}

bool PaintTiming::LooksAtEachChange() const {
  if (!has_first_contentful_paint_) {
    return true;
  }
  const Window* const window = document_ ? document_->DefaultView() : nullptr;
  const Performance* const performance =
      window ? window->ExistingPerformance() : nullptr;
  return performance &&
         (performance->HasObserverFor(PerformanceEntry::kElement) ||
          (!had_input_or_scroll_ &&
           performance->HasObserverFor(
               PerformanceEntry::kLargestContentfulPaint)));
}

bool PaintTiming::KeepsFrameTimes() const {
  return !had_input_or_scroll_ && look_after_load_ == LookAfterLoad::kNone &&
         !LooksAtEachChange();
}

void PaintTiming::RequestLook() {
  if (document_) {
    document_->RequestLayoutInFrame(LayoutReason::kPaintTiming);
  }
}

void PaintTiming::DidBeginRendering() {
  RequestLook();
}

void PaintTiming::DidDispatchLoadEvent() {
  did_load_ = true;
  if (!had_input_or_scroll_ || LooksAtEachChange()) {
    RequestLook();
  }
}

void PaintTiming::DidChangeObservers() {
  if (has_first_contentful_paint_ && LooksAtEachChange()) {
    RequestLook();
  }
}

uint32_t PaintTiming::DidInsertContent() {
  return NoteNewContent();
}

void PaintTiming::DidLoadImage(Resource& image) {
  Window* const window = document_ ? document_->DefaultView() : nullptr;
  AnimationFrameController* const frames =
      window ? window->GetAnimationFrames() : nullptr;
  if (!frames) {
    return;
  }
  frames->SetNeedsCommit();
  NoteNewContent();
  const bool is_awaited =
      look_after_load_ == LookAfterLoad::kAwaitsPresentation ||
      std::ranges::contains(awaited_images_.ToVector(), &image);
  if (LooksAtEachChange() || (is_awaited && !had_input_or_scroll_)) {
    RequestLook();
  }
}

uint32_t PaintTiming::DidEndWaitForFont() {
  return NoteNewContent();
}

uint32_t PaintTiming::NoteNewContent() {
  if (new_content_time_.is_null() && KeepsFrameTimes()) {
    new_content_time_ = base::TimeTicks::Now();
    if (frames_.size() >= kMaxKeptFrames) {
      RequestLook();
    } else if (Window* const window = document_->DefaultView()) {
      // A frame with nothing to do, for its times.
      window->RequestLayoutForChange(base::DoNothing());
    }
  }
  return next_frame_;
}

bool PaintTiming::MayHaveLeftOutFrameSince(
    const StyleChangeTask& change) const {
  // The next frame lays out the document if each change has it looked at.
  const Window* const window = document_ ? document_->DefaultView() : nullptr;
  return !LooksAtEachChange() && window && window->MayHaveHadFrameSince(change);
}

void PaintTiming::NotifyPaintFinished() {
  const base::TimeTicks new_content_time =
      std::exchange(new_content_time_, base::TimeTicks());
  const bool needs_look = std::exchange(needs_look_, false);
  if (!needs_look && new_content_time.is_null()) {
    return;
  }
  const base::TimeTicks now = base::TimeTicks::Now();
  frames_.push_back(FrameTimes{
      .first_content = new_content_time.is_null() ? now : new_content_time,
      .rendering_update_end = now});
  if (needs_look) {
    Look();
  } else {
    AwaitPresentation(next_frame_);
  }
  ++next_frame_;
}

void PaintTiming::Look() {
  Document& document = CHECK_DEREF(document_.Get());
  // The steps after the layout may have changed something.
  document.UpdateStyleAndLayout();
  // NotifyImageRemoved(): one that comes back into its box is painted for the
  // first time again.
  recorded_images_.EraseIf([](const RecordedImage& each) {
    return !each.object || !each.image ||
           !ContentfulPaints::ShowsImage(*each.object, *each.image);
  });

  PendingEntries entries;
  entries.first_frame = last_look_ + 1;
  entries.frame = next_frame_;
  const LayoutView* const view = document.GetLayoutView();
  if (const LayoutView* const root_view =
          view ? FramePlaces::LocalRootView(*view) : nullptr) {
    InkOverflow ink_overflow;
    PaintProperties paint_properties;
    FramePlaces places(ink_overflow, paint_properties);
    CullRects cull_rects(*root_view, paint_properties);
    Painter painter(*this, *view, *root_view, places, entries);
    ContentfulPaints(cull_rects, ink_overflow, paint_properties, painter)
        .Walk(*view);
  }

  entries.frames = std::exchange(frames_, {});
  time_of_last_look_ = entries.frames.back().rendering_update_end;
  last_look_ = next_frame_;
  const bool is_first_after_load =
      did_load_ && look_after_load_ == LookAfterLoad::kNone;
  if (is_first_after_load) {
    look_after_load_ = LookAfterLoad::kAwaitsPresentation;
    entries.is_after_load = true;
  }
  if (LooksAtEachChange()) {
    document.RequestLayoutAtNextChange(LayoutReason::kPaintTiming);
  }
  if (is_first_after_load || entries.has_first_paint ||
      entries.has_first_contentful_paint || !entries.records.empty()) {
    pending_entries_.push_back(std::move(entries));
    AwaitPresentation(next_frame_);
  }
}

void PaintTiming::AwaitPresentation(uint32_t frame) {
  const Window* const window = document_->DefaultView();
  Frame* const shown_in = window ? window->GetFrame() : nullptr;
  if (!shown_in) {
    return;
  }
  shown_in->GetFrameWidget().NotifyPresentationTime(base::BindOnce(
      [](const cppgc::WeakPersistent<PaintTiming>& timing, uint32_t frame,
         base::TimeTicks presentation_time) {
        if (timing) {
          timing->DidPresentFrame(frame, presentation_time);
        }
      },
      cppgc::WeakPersistent<PaintTiming>(this), frame));
}

void PaintTiming::DidPresentFrame(uint32_t frame,
                                  base::TimeTicks presentation_time) {
  if (frame > last_look_) {
    frames_[frame - last_look_ - 1].presentation = presentation_time;
    return;
  }
  for (PendingEntries& entries : pending_entries_) {
    if (frame >= entries.first_frame && frame <= entries.frame) {
      entries.frames[frame - entries.first_frame].presentation =
          presentation_time;
    }
  }
  // A frame with nothing to show is told of at its end, which may be before the
  // display has shown the ones before it. Its entries wait for those.
  for (PendingEntries& entries : pending_entries_) {
    if (entries.is_flush_posted) {
      continue;
    }
    if (!entries.WerePresented()) {
      return;
    }
    PostFlush(entries);
  }
}

void PaintTiming::PostFlush(PendingEntries& entries) {
  entries.is_flush_posted = true;
  if (entries.is_after_load) {
    // Those that the look has had load, too.
    look_after_load_ = LookAfterLoad::kDone;
    if (const ResourceFetcher* const fetcher =
            document_ ? document_->ExistingFetcher() : nullptr) {
      fetcher->AddLoadingImagesTo(awaited_images_);
    }
  }
  Window* const window = document_ ? document_->DefaultView() : nullptr;
  if (!window) {
    return;
  }
  const base::TimeTicks presentation_time = entries.frames.back().presentation;
  if (entries.has_first_paint) {
    window->GetDocumentLoadTiming().first_paint = presentation_time;
  }
  // The entries come once the time has that they give, and after those before
  // them.
  const base::TimeTicks now = base::TimeTicks::Now();
  if (!window->CrossOriginIsolatedCapability()) {
    last_flush_time_ =
        std::max(last_flush_time_,
                 window->TimeOrigin() +
                     CoarsenedPresentationTime(*window, presentation_time));
  }
  PostDelayedTaskInContext(
      window, TaskType::kPerformanceTimeline,
      base::BindOnce(
          [](const cppgc::WeakPersistent<PaintTiming>& timing, uint32_t frame) {
            if (timing) {
              timing->Flush(frame);
            }
          },
          cppgc::WeakPersistent<PaintTiming>(this), entries.frame),
      std::max(last_flush_time_ - now, base::TimeDelta()));
}

void PaintTiming::Flush(uint32_t frame) {
  const auto found =
      std::ranges::find(pending_entries_, frame, &PendingEntries::frame);
  if (found == pending_entries_.end()) {
    return;
  }
  const PendingEntries entries = std::move(*found);
  pending_entries_.EraseAt(found - pending_entries_.begin());
  Window* const window = document_ ? document_->DefaultView() : nullptr;
  if (!window || !window->GetFrame() ||
      !document_->IsCurrentDocumentOfItsWindow()) {
    return;
  }

  // The records of each frame, in the order in which they were painted.
  std::vector<size_t> order(entries.records.size());
  std::iota(order.begin(), order.end(), 0u);
  const auto frame_of = [&entries](size_t index) {
    return entries.records[index].frame;
  };
  std::ranges::stable_sort(order, {}, frame_of);

  Performance& performance = *window->Performance();
  const auto info_of = [&](const FrameTimes& times) {
    return DOMPaintTimingInfo{
        .paint_time =
            performance.ToHighResTimeStamp(times.rendering_update_end),
        .presentation_time =
            window->CrossOriginIsolatedCapability()
                ? performance.ToHighResTimeStamp(times.presentation)
                : CoarsenedPresentationTime(*window, times.presentation)
                      .InMillisecondsF()};
  };
  const DOMPaintTimingInfo info = info_of(entries.frames.back());
  if (entries.has_first_paint) {
    performance.AddPaintTiming(
        *bindings::MakeGarbageCollected<PerformancePaintTiming>(
            PerformancePaintTiming::PaintType::kFirstPaint, info,
            performance.NavigationId()));
  }
  if (entries.has_first_contentful_paint) {
    performance.AddPaintTiming(
        *bindings::MakeGarbageCollected<PerformancePaintTiming>(
            PerformancePaintTiming::PaintType::kFirstContentfulPaint, info,
            performance.NavigationId()));
  }
  for (size_t start = 0; start < order.size();) {
    const uint32_t shown_in = frame_of(order[start]);
    size_t end = start + 1;
    while (end < order.size() && frame_of(order[end]) == shown_in) {
      ++end;
    }
    const base::span<const size_t> painted =
        base::span(order).subspan(start, end - start);
    start = end;
    const DOMPaintTimingInfo frame_info =
        info_of(entries.frames[shown_in - entries.first_frame]);
    // The images were queued as they were painted, and the texts at the end.
    for (const bool is_image : {true, false}) {
      for (const size_t index : painted) {
        const Record& record = entries.records[index];
        if (record.element_for_timing && !!record.image == is_image) {
          FlushElementTiming(performance, record, frame_info);
        }
      }
    }
    if (!had_input_or_scroll_) {
      FlushLargestPaint(performance, entries.records, painted, frame_info);
    }
  }
}

void PaintTiming::FlushElementTiming(Performance& performance,
                                     const Record& record,
                                     const DOMPaintTimingInfo& info) {
  PerformanceElementTiming::Content content;
  content.name = record.image ? u"image-paint" : u"text-paint";
  if (record.image) {
    content.url = ReportedUrl(*record.image);
  }
  content.intersection_rect = record.intersection_rect;
  content.identifier = record.identifier;
  content.natural_size = record.natural_size;
  content.id = record.id;
  performance.AddElementTiming(
      *bindings::MakeGarbageCollected<PerformanceElementTiming>(
          info, std::move(content),
          performance.ToHighResTimeStamp(record.load_time),
          record.element_for_timing.Get(), performance.NavigationId()));
}

void PaintTiming::FlushLargestPaint(Performance& performance,
                                    const HeapValueVector<Record>& records,
                                    base::span<const size_t> painted,
                                    const DOMPaintTimingInfo& info) {
  for (const size_t index : painted) {
    const Record& record = records[index];
    Record& largest = record.image ? largest_image_ : largest_text_;
    if (record.size > largest.size && !record.WasNodeRemoved()) {
      largest = record;
    }
  }

  // UpdateWebExposedLargestContentfulPaintIfNeeded().
  const Record& largest =
      largest_image_.size > largest_text_.size ? largest_image_ : largest_text_;
  Node* const node = largest.node.Get();
  if (largest.size <= largest_reported_size_ || !node) {
    return;
  }
  largest_reported_size_ = largest.size;
  Element* const element = ExposedElement(*node);
  performance.AddLargestContentfulPaint(
      *bindings::MakeGarbageCollected<LargestContentfulPaint>(
          info, largest.size, performance.ToHighResTimeStamp(largest.load_time),
          IdOf(element),
          largest.image ? ReportedUrl(*largest.image) : std::u16string(),
          element, performance.NavigationId()));
}

void PaintTiming::NotifyInputEvent() {
  had_input_or_scroll_ = true;
}

void PaintTiming::NotifyScroll(ScrollType type) {
  if (type == ScrollType::kUser || type == ScrollType::kCompositor) {
    had_input_or_scroll_ = true;
  }
}

}  // namespace mitto
