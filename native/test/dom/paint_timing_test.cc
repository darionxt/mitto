#include "mitto/dom/paint_timing.h"

#include <stdint.h>

#include <string>
#include <string_view>

#include "mitto/bindings/exception_state.h"
#include "mitto/dom/animation_frame_controller.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/style_version.h"
#include "mitto/dom/text.h"
#include "mitto/dom/window.h"
#include "mitto/layout/contentful_paints.h"
#include "mitto/layout/cull_rects.h"
#include "mitto/layout/ink_overflow.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/paint_properties.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/test/dom/shown_document.h"
#include "mitto/test/dom/test_event_loop.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/rect.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// Takes in the text of each box, by the number of the frame that each text says
// it came with: how many characters it has.
class TextPainter final : public ContentfulPaints::Client {
  CPPGC_STACK_ALLOCATED();

 public:
  bool HasFirstPaint() const override { return true; }
  bool HasFirstContentfulPaint() const override { return true; }
  void DidPaint() override {}
  void DidPaintContent() override {}
  bool WantsText(const LayoutBoxModelObject& object) const override {
    return true;
  }
  uint32_t FrameOf(const LayoutObject& text,
                   const fonts::Font& font,
                   const fonts::ShapeResult* shape_result) const override {
    return static_cast<uint32_t>(
        static_cast<const Text*>(text.GetNode())->Data().size());
  }
  void DidPaintText(const LayoutBoxModelObject& object,
                    const gfx::Rect& rect,
                    uint32_t frame) override {
    rect_ = rect;
    frame_ = frame;
  }
  void DidPaintImage(const ContentfulPaints::Image& image) override {}

  const gfx::Rect& rect() const { return rect_; }
  uint32_t frame() const { return frame_; }

 private:
  gfx::Rect rect_;
  uint32_t frame_ = 0;
};

// Whether the text that `markup` paints first, in the frame `frame`, is in its
// first line and in its second one, each 100 px high.
void ExpectLines(std::u16string_view markup,
                 uint32_t frame,
                 bool is_in_first,
                 bool is_in_second) {
  const ShownDocument document(markup);
  (*document).UpdateStyleAndLayout();
  const LayoutView& view = *(*document).GetLayoutView();
  InkOverflow ink_overflow;
  PaintProperties paint_properties;
  CullRects cull_rects(view, paint_properties);
  TextPainter painter;
  ContentfulPaints(cull_rects, ink_overflow, paint_properties, painter)
      .Walk(view);
  EXPECT_EQ(painter.frame(), frame);
  EXPECT_FALSE(painter.rect().IsEmpty());
  EXPECT_EQ(painter.rect().y() < 100, is_in_first);
  EXPECT_EQ(painter.rect().bottom() > 100, is_in_second);
}

}  // namespace

// What it costs a page: a layout in each frame that something changed for until
// one paints content, and one after the load. In between, what comes new has a
// frame of its own for its times, which lays nothing out.
TEST(PaintTimingTest, Frames) {
  ShownDocument document(u"<body><p id=a></p><p id=b></p>");
  const TestEventLoop loop;
  EXPECT_FALSE(document.WaitsForFrame());
  (*document).RenderBlockingResourceUnblocked();
  EXPECT_TRUE(document.WaitsForFrame());
  document.RunFrame();
  EXPECT_TRUE(document.IsLaidOut());
  EXPECT_FALSE(document.WaitsForFrame());

  document.SetStyle(u"a", u"width: 100px");
  EXPECT_TRUE(document.WaitsForFrame());
  document.RunFrame();
  document.ById(u"a").SetTextContent(u"A");
  EXPECT_TRUE(document.WaitsForFrame());
  document.RunFrame();
  EXPECT_FALSE(document.WaitsForFrame());

  document.SetStyle(u"b", u"width: 100px");
  EXPECT_FALSE(document.WaitsForFrame());
  const Element& b = document.ById(u"b");
  document.ById(u"b").SetTextContent(u"B");
  EXPECT_TRUE(document.WaitsForFrame());
  document.RunFrame();
  EXPECT_FALSE(b.FirstChild()->GetLayoutObject());
  EXPECT_FALSE(document.WaitsForFrame());

  (*document).GetPaintTiming()->DidDispatchLoadEvent();
  EXPECT_TRUE(document.WaitsForFrame());
  document.RunFrame();
  EXPECT_TRUE(b.FirstChild()->GetLayoutObject());
  document.ById(u"b").SetTextContent(u"C");
  EXPECT_FALSE(document.WaitsForFrame());
}

// Nothing keeps a request that no frame can come for, so that the next one of
// the same reason gets its frame.
TEST(PaintTimingTest, RequestWithoutFrames) {
  const ShownDocument document(u"<body>");
  Window& window = *(*document).DefaultView();
  AnimationFrameController* const frames = window.GetAnimationFrames();
  window.SetAnimationFrames(nullptr);
  (*document).RequestLayoutInFrame(LayoutReason::kAnimations);
  EXPECT_FALSE((*document).WaitsForLayoutInFrame(LayoutReason::kAnimations));
  window.SetAnimationFrames(frames);
  EXPECT_FALSE(document.WaitsForFrame());
  (*document).RequestLayoutInFrame(LayoutReason::kAnimations);
  EXPECT_TRUE((*document).WaitsForLayoutInFrame(LayoutReason::kAnimations));
  EXPECT_TRUE(document.WaitsForFrame());
}

// A text has nothing to paint before it has data.
TEST(PaintTimingTest, FrameOfTextThatGetsItsData) {
  ShownDocument document(u"<body><p id=a>A</p><p id=b></p>");
  const TestEventLoop loop;
  (*document).RenderBlockingResourceUnblocked();
  document.RunFrame();

  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  Text* const text = Text::Create(*document, std::u16string());
  document.ById(u"b").AppendChild(text, exception_state);
  EXPECT_FALSE(exception_state.HadException());
  EXPECT_EQ(text->FrameOfFirstPaint(), 0u);
  EXPECT_FALSE(document.WaitsForFrame());
  text->SetData(u"B");
  EXPECT_TRUE(document.WaitsForFrame());
  const uint32_t frame = text->FrameOfFirstPaint();
  EXPECT_NE(frame, 0u);
  document.RunFrame();
  text->SetData(u"C");
  EXPECT_EQ(text->FrameOfFirstPaint(), frame);
  EXPECT_FALSE(document.WaitsForFrame());
}

// A frame shows what its own layout changes too, which has no other one come.
TEST(PaintTimingTest, FrameOfTextField) {
  ShownDocument document(u"<body><p id=a>A</p><div id=b></div>");
  const TestEventLoop loop;
  // Those of the markup have their inner editors from the start in a test.
  document.ById(u"b").ParserAppendChild(HTMLInputElement::Create(*document));
  (*document).RenderBlockingResourceUnblocked();
  EXPECT_FALSE(document.IsLaidOut());
  EXPECT_TRUE(document.HasUnshownChange());
  const uint64_t count = StyleChangeCount();
  document.RunFrame();
  EXPECT_TRUE(document.IsLaidOut());
  EXPECT_NE(StyleChangeCount(), count);
  EXPECT_FALSE(document.HasUnshownChange());

  document.SetStyle(u"a", u"width: 100px");
  EXPECT_TRUE(document.HasUnshownChange());
  document.RunFrame();
  EXPECT_FALSE(document.HasUnshownChange());
}

// Input before the first frame counts too.
TEST(PaintTimingTest, FramesAfterEarlyInput) {
  ShownDocument document(u"<body><p id=a>A</p>");
  const TestEventLoop loop;
  (*document).DidGetInput();
  EXPECT_FALSE(document.WaitsForFrame());
  (*document).RenderBlockingResourceUnblocked();
  EXPECT_TRUE(document.WaitsForFrame());
  document.RunFrame();
  (*document).GetPaintTiming()->DidDispatchLoadEvent();
  EXPECT_FALSE(document.WaitsForFrame());
}

// Nothing after the user's first input can be the largest paint.
TEST(PaintTimingTest, FramesAfterInput) {
  ShownDocument document(u"<body><p id=a>A</p><p id=b></p>");
  const TestEventLoop loop;
  (*document).RenderBlockingResourceUnblocked();
  document.RunFrame();
  PaintTiming& timing = *(*document).GetPaintTiming();
  timing.NotifyScroll(ScrollType::kProgrammatic);
  document.ById(u"b").SetTextContent(u"B");
  EXPECT_TRUE(document.WaitsForFrame());
  document.RunFrame();

  timing.NotifyInputEvent();
  document.ById(u"b").SetTextContent(u"C");
  EXPECT_FALSE(document.WaitsForFrame());
  timing.DidDispatchLoadEvent();
  EXPECT_FALSE(document.WaitsForFrame());
}

// The text of a box counts as of the first frame that painted some of it.
TEST(PaintTimingTest, FirstFrameOfText) {
  constexpr std::u16string_view kStyle =
      u"<style>body { margin: 0; font: 20px/100px sans-serif }</style>";
  const auto lines = [&kStyle](std::u16string_view text) {
    return std::u16string(kStyle).append(u"<body>").append(text);
  };
  ExpectLines(lines(u"A<br>A"), 1, true, true);
  ExpectLines(lines(u"A<br>AA"), 1, true, false);
  ExpectLines(lines(u"AA<br>A"), 1, false, true);
  ExpectLines(lines(u"AAA<br>AA<br>AAA"), 2, false, true);
}

}  // namespace mitto
