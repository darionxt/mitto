// Which elements skip their contents for `content-visibility: auto`, and what
// they remember of them. tests/content_visibility_auto_cases.js has what a
// page's scripts see of it, frame by frame.

#include "mitto/dom/display_lock_context.h"

#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_parser.h"
#include "mitto/css/css_value_id.h"
#include "mitto/dom/display_lock_document_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_dispatcher.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/node.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/test/dom/shown_document.h"
#include "mitto/test/dom/test_event_loop.h"
#include "mitto/test/dom/test_frame.h"
#include "mitto/test/unit_test.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

constexpr std::u16string_view kAuto = u"content-visibility: auto";
// Two in the viewport, and one far below it.
constexpr std::u16string_view kMarkup =
    u"<!doctype html><body style='margin: 0'>"
    u"<div id=o><p id=i style='margin: 0; height: 40px'></p></div>"
    u"<div style='height: 5000px'></div>"
    u"<div id=f><p id=j style='margin: 0; height: 40px'></p></div>";

// A document that a frame shows, without which no element skips anything.
class LockableDocument {
 public:
  explicit LockableDocument(std::u16string_view markup)
      : document_(markup), frame_(*document_) {}
  LockableDocument(const LockableDocument&) = delete;
  LockableDocument& operator=(const LockableDocument&) = delete;
  ~LockableDocument() = default;

  const ShownDocument& operator*() const { return document_; }
  Document& GetDocument() const { return *document_; }
  Element& ById(std::u16string_view id) const { return document_.ById(id); }
  bool WaitsForFrame() const { return document_.WaitsForFrame(); }
  void SetStyle(std::u16string_view id, std::u16string_view style) const {
    document_.SetStyle(id, style);
  }

  bool HasBox(std::u16string_view id) const {
    return ById(id).GetLayoutObject();
  }
  int HeightOf(std::u16string_view id) const {
    return static_cast<HTMLElement&>(ById(id)).OffsetHeightForBinding();
  }
  // Whether the element of `id` skips its contents.
  bool IsLocked(std::u16string_view id) const {
    const DisplayLockContext* const context = ById(id).GetDisplayLockContext();
    return context && context->IsLocked();
  }

  // A frame, and the tasks that it posts.
  void RunFrame() {
    document_.RunFrame();
    loop_.RunTasks();
  }

 private:
  ShownDocument document_;
  const TestFrame frame_;
  TestEventLoop loop_;
};

}  // namespace

TEST(DisplayLockContextTest, ValuesThatMayLock) {
  const auto may_lock = [](CssPropertyId property_id, CssValueId value_id) {
    return MayLockDisplay(property_id,
                          *base::MakeRefCounted<CssIdentifierValue>(value_id));
  };
  EXPECT_TRUE(may_lock(CssPropertyId::kContentVisibility, CssValueId::kAuto));
  EXPECT_FALSE(
      may_lock(CssPropertyId::kContentVisibility, CssValueId::kVisible));
  EXPECT_FALSE(
      may_lock(CssPropertyId::kContentVisibility, CssValueId::kHidden));
  EXPECT_FALSE(
      may_lock(CssPropertyId::kContainIntrinsicWidth, CssValueId::kNone));
  EXPECT_FALSE(may_lock(CssPropertyId::kWidth, CssValueId::kAuto));
}

// A page that names neither does none of the work.
TEST(DisplayLockContextTest, NothingWithoutAuto) {
  LockableDocument document(kMarkup);
  document.SetStyle(u"o", u"content-visibility: visible; width: auto");
  document.SetStyle(u"f",
                    u"content-visibility: hidden; contain-intrinsic-size: 9px");
  document.RunFrame();
  EXPECT_FALSE(document.GetDocument().MayLockDisplay());
  EXPECT_FALSE(document.GetDocument().GetDisplayLockDocumentState());
  EXPECT_FALSE(document.ById(u"o").GetDisplayLockContext());
  EXPECT_FALSE(document.ById(u"f").GetDisplayLockContext());

  for (const std::u16string_view style :
       {kAuto, std::u16string_view(u"contain-intrinsic-height: auto 9px"),
        std::u16string_view(u"content-visibility: var(--a)")}) {
    LockableDocument other(kMarkup);
    EXPECT_FALSE(other.GetDocument().MayLockDisplay());
    other.SetStyle(u"o", style);
    EXPECT_TRUE(other.GetDocument().MayLockDisplay());
  }
}

TEST(DisplayLockContextTest, SkipsWhatIsFar) {
  LockableDocument document(kMarkup);
  document.SetStyle(u"o", kAuto);
  document.SetStyle(u"f", kAuto);
  // Until a frame has looked, both do.
  document.GetDocument().UpdateStyleAndLayout();
  EXPECT_TRUE(document.IsLocked(u"o"));
  EXPECT_TRUE(document.IsLocked(u"f"));
  EXPECT_FALSE(document.HasBox(u"i"));

  // The first look counts in the same frame.
  document.RunFrame();
  EXPECT_FALSE(document.IsLocked(u"o"));
  EXPECT_TRUE(document.HasBox(u"i"));
  EXPECT_TRUE(document.IsLocked(u"f"));
  EXPECT_FALSE(document.HasBox(u"j"));

  document.SetStyle(u"f", u"");
  document.GetDocument().UpdateStyleAndLayout();
  EXPECT_FALSE(document.IsLocked(u"f"));
  EXPECT_TRUE(document.HasBox(u"j"));
}

// A later look counts from the start of the next frame.
TEST(DisplayLockContextTest, HearsLaterOfWhatMoves) {
  LockableDocument document(kMarkup);
  document.SetStyle(u"o", kAuto);
  document.RunFrame();
  EXPECT_FALSE(document.IsLocked(u"o"));

  document.SetStyle(u"o", u"content-visibility: auto; margin-top: 9000px");
  document.RunFrame();
  EXPECT_FALSE(document.IsLocked(u"o"));
  EXPECT_TRUE(document.WaitsForFrame());
  document.RunFrame();
  EXPECT_TRUE(document.IsLocked(u"o"));
  EXPECT_FALSE(document.HasBox(u"i"));
}

// A question about something in there opens the element, but none in it whose
// contents are hidden.
TEST(DisplayLockContextTest, QuestionLeavesHiddenOnesShut) {
  LockableDocument document(
      u"<!doctype html><body><div style='height: 5000px'></div>"
      u"<div id=f><p id=j></p><div id=h style='content-visibility: hidden'>"
      u"<p id=k></p></div></div>");
  document.SetStyle(u"f", kAuto);
  document.RunFrame();
  EXPECT_FALSE(document.HasBox(u"j"));

  document.GetDocument().UpdateStyleAndLayoutTreeForNode(document.ById(u"k"),
                                                         /*only_auto=*/true);
  EXPECT_TRUE(document.IsLocked(u"f"));
  EXPECT_TRUE(document.HasBox(u"j"));
  EXPECT_TRUE(document.HasBox(u"h"));
  EXPECT_FALSE(document.HasBox(u"k"));
}

// What asks for styles and boxes alone leaves the contents out of the next
// layout, unless something asks for their layout before that.
TEST(DisplayLockContextTest, QuestionLeavesContentOutOfLayout) {
  for (const std::u16string_view style :
       {kAuto, std::u16string_view(u"content-visibility: hidden")}) {
    SCOPED_TRACE(style);
    LockableDocument document(
        u"<!doctype html><body><div style='height: 5000px'></div>"
        u"<div id=f><p id=j></p></div>");
    document.SetStyle(u"f", style);
    document.RunFrame();
    ASSERT_FALSE(document.HasBox(u"j"));

    Element& inside = document.ById(u"j");
    document.GetDocument().UpdateStyleAndLayoutTreeForNode(inside);
    EXPECT_TRUE(document.HasBox(u"j"));
    document.GetDocument().UpdateStyleAndLayoutTreeForNode(inside);
    EXPECT_TRUE(document.HasBox(u"j"));
    document.GetDocument().UpdateStyleAndLayout();
    EXPECT_FALSE(document.HasBox(u"j"));

    document.GetDocument().UpdateStyleAndLayoutTreeForNode(inside);
    document.GetDocument().UpdateStyleAndLayoutForNode(inside);
    EXPECT_TRUE(document.HasBox(u"j"));
    document.GetDocument().UpdateStyleAndLayout();
    EXPECT_TRUE(document.HasBox(u"j"));
  }
}

// One with `auto` always shows its content, unlike Chrome's.
TEST(DisplayLockContextTest, PseudoElementIsKnownGap) {
  struct Case {
    std::u16string_view style;
    bool is_known_gap;
  };
  for (const Case& test : {
           Case{u"display: block; content-visibility: auto", true},
           // Nothing in Chrome skips the contents of an inline box.
           Case{u"content-visibility: auto", false},
           Case{u"display: block; content-visibility: hidden", false},
       }) {
    SCOPED_TRACE(test.style);
    const LockableDocument document(
        base::StrCat({u"<!doctype html><style>#o::before { content: 'x'; ",
                      test.style, u" }</style><body><div id=o></div>"}));
    document.GetDocument().UpdateStyleAndLayout();
    ASSERT_TRUE(document.HasBox(u"o"));
    EXPECT_EQ(document.ById(u"o").GetLayoutObject()->View()->HasStandInLayout(),
              test.is_known_gap);
  }
}

// An element shows its contents for as long as something else goes by an anchor
// in there.
TEST(DisplayLockContextTest, ShowsAnchorOfAnother) {
  LockableDocument document(
      u"<!doctype html><body style='margin: 0'>"
      u"<div id=o><p id=i style='anchor-name: --a'>x</p></div>"
      u"<div id=x style='position: absolute; top: anchor(--a bottom)'></div>");
  document.SetStyle(u"o", kAuto);
  document.RunFrame();
  EXPECT_FALSE(document.IsLocked(u"o"));

  document.SetStyle(u"o", u"content-visibility: auto; margin-top: 9000px");
  for (int i = 0; i < 4; ++i) {
    document.RunFrame();
  }
  EXPECT_FALSE(document.IsLocked(u"o"));

  document.SetStyle(u"x", u"position: absolute; top: 0");
  for (int i = 0; i < 4; ++i) {
    document.RunFrame();
  }
  EXPECT_TRUE(document.IsLocked(u"o"));
}

// What scrolls to something in there has it laid out for two frames.
TEST(DisplayLockContextTest, ActivationLastsTwoFrames) {
  LockableDocument document(kMarkup);
  document.SetStyle(u"f", kAuto);
  document.RunFrame();
  EXPECT_TRUE(document.IsLocked(u"f"));

  document.GetDocument()
      .GetDisplayLockDocumentState()
      ->ActivateDisplayLocksAround(document.ById(u"j"));
  EXPECT_FALSE(document.IsLocked(u"f"));
  document.RunFrame();
  EXPECT_FALSE(document.IsLocked(u"f"));
  EXPECT_TRUE(document.HasBox(u"j"));
  EXPECT_TRUE(document.WaitsForFrame());
  document.RunFrame();
  EXPECT_TRUE(document.IsLocked(u"f"));
  EXPECT_FALSE(document.HasBox(u"j"));
}

// So has a click that nobody made with the mouse, an access key's among them.
TEST(DisplayLockContextTest, SimulatedClickActivates) {
  LockableDocument document(kMarkup);
  document.SetStyle(u"f", kAuto);
  document.RunFrame();
  EXPECT_TRUE(document.IsLocked(u"f"));
  EventDispatcher::DispatchSimulatedClickFromUserAgent(document.ById(u"j"));
  EXPECT_FALSE(document.IsLocked(u"f"));

  for (int i = 0; i < 3; ++i) {
    document.RunFrame();
  }
  EXPECT_TRUE(document.IsLocked(u"f"));
  EventDispatcher::DispatchSimulatedClick(document.ById(u"j"));
  EXPECT_FALSE(document.IsLocked(u"f"));
}

// Nothing in what `hidden` hides is activated.
TEST(DisplayLockContextTest, HiddenAround) {
  LockableDocument document(
      u"<!doctype html><div id=h><div id=o><p id=i>t</p></div></div>");
  document.SetStyle(u"o", kAuto);
  document.RunFrame();
  EXPECT_FALSE(document.IsLocked(u"o"));
  document.SetStyle(u"h", u"content-visibility: hidden");
  document.RunFrame();
  EXPECT_FALSE(document.HasBox(u"o"));
  document.GetDocument()
      .GetDisplayLockDocumentState()
      ->ActivateDisplayLocksAround(document.ById(u"i"));
  document.RunFrame();
  EXPECT_FALSE(document.HasBox(u"o"));
}

TEST(DisplayLockContextTest, RemembersSize) {
  constexpr std::u16string_view kRemembers =
      u"contain-intrinsic-size: auto 100px";
  LockableDocument document(kMarkup);
  document.SetStyle(u"o", kRemembers);
  document.RunFrame();
  const DisplayLockContext* const context =
      document.ById(u"o").GetDisplayLockContext();
  ASSERT_TRUE(context);
  EXPECT_FALSE(context->IsLocked());
  EXPECT_TRUE(context->LastRememberedBlockSize() == LayoutUnit(40));
  // Beside the scrollbar of the viewport.
  EXPECT_TRUE(context->LastRememberedInlineSize() == LayoutUnit(785));

  // It counts while the contents are skipped, whatever skips them.
  document.SetStyle(
      u"o", u"contain-intrinsic-size: auto 100px; content-visibility: hidden");
  document.RunFrame();
  EXPECT_EQ(document.HeightOf(u"o"), 40);
  EXPECT_TRUE(context->LastRememberedBlockSize() == LayoutUnit(40));

  // Without `auto` it is gone.
  document.SetStyle(
      u"o", u"contain-intrinsic-size: 100px; content-visibility: hidden");
  document.RunFrame();
  EXPECT_EQ(document.HeightOf(u"o"), 100);
  EXPECT_FALSE(context->RemembersSize());
}

// The size stays with an element that is back before the next frame.
TEST(DisplayLockContextTest, ForgetsSizeOutOfDocument) {
  LockableDocument document(kMarkup);
  document.SetStyle(u"o", u"contain-intrinsic-size: auto 100px");
  document.RunFrame();
  Element& element = document.ById(u"o");
  const DisplayLockContext* const context = element.GetDisplayLockContext();
  ASSERT_TRUE(context);
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  element.Remove(exception_state);
  EXPECT_TRUE(context->RemembersSize());
  document.GetDocument().Body()->AppendChild(&element, exception_state);
  document.RunFrame();
  EXPECT_TRUE(context->RemembersSize());

  element.Remove(exception_state);
  document.RunFrame();
  EXPECT_FALSE(context->RemembersSize());
}

}  // namespace mitto
