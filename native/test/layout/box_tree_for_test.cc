#include "mitto/test/layout/box_tree_for_test.h"

#include <stdint.h>
#include <string.h>

#include <initializer_list>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/functional/function_ref.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/no_destructor.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/text.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_size_adjust.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/layout_object_factory.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/length_utils.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "mitto/style/style_alignment_data.h"
#include "mitto/style/style_font.h"
#include "mitto/style/style_text_types.h"
#include "mitto/test/fonts/font_test_helpers.h"
#include "mitto/test/layout/geometry_for_test.h"
#include "third_party/icu/source/common/unicode/udata.h"
#include "third_party/icu/source/common/unicode/utypes.h"
#include "v8/include/libplatform/libplatform.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-cppgc.h"
#include "v8/include/v8-initialization.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-snapshot.h"

// The Page program's data, which the test links as the program does.
extern "C" {
extern const char mitto_icu_data[];
extern const char mitto_v8_snapshot[];
extern const uint64_t mitto_v8_snapshot_size;
}

namespace mitto {

namespace {

// V8 and an isolate with a heap for the DOM, entered for good.
class TestIsolate {
 public:
  TestIsolate() : platform_(v8::platform::NewDefaultPlatform()) {
    UErrorCode status = U_ZERO_ERROR;
    udata_setCommonData(mitto_icu_data, &status);
    CHECK(U_SUCCESS(status));
    snapshot_ = {mitto_v8_snapshot,
                 base::checked_cast<int>(mitto_v8_snapshot_size)};
    v8::V8::SetSnapshotDataBlob(&snapshot_);
    v8::V8::InitializePlatform(platform_.get());
    CHECK(v8::V8::Initialize());
    v8::Isolate::CreateParams params;
    params.array_buffer_allocator_shared =
        std::shared_ptr<v8::ArrayBuffer::Allocator>(
            v8::ArrayBuffer::Allocator::NewDefaultAllocator());
    params.cpp_heap =
        v8::CppHeap::Create(platform_.get(), v8::CppHeapCreateParams({}))
            .release();
    isolate_ = v8::Isolate::New(params);
    isolate_->Enter();
    data_ = bindings::PerIsolateData::Create(
        isolate_, bindings::RuntimeFeatureSet::Stable());
  }

 private:
  const std::unique_ptr<v8::Platform> platform_;
  v8::StartupData snapshot_;
  raw_ptr<v8::Isolate> isolate_;
  std::unique_ptr<bindings::PerIsolateData> data_;
};

void EnsureIsolate() {
  static base::NoDestructor<TestIsolate> isolate;
}

std::vector<std::string_view> Split(std::string_view text,
                                    std::string_view separators) {
  return base::SplitStringPiece(text, separators, base::TRIM_WHITESPACE,
                                base::SPLIT_WANT_NONEMPTY);
}

Length ToLength(std::string_view value) {
  if (value == "auto") {
    return Length::Auto();
  }
  if (value == "fit-content") {
    return Length::FitContent();
  }
  const bool is_percentage = value.ends_with('%');
  if (is_percentage) {
    value.remove_suffix(1);
  } else if (value.ends_with("px")) {
    value.remove_suffix(2);
  }
  double number;
  CHECK(base::StringToDouble(value, &number)) << value;
  return is_percentage ? Length::Percent(number) : Length::Fixed(number);
}

// The values of a property that has one for each side.
struct Sides {
  std::string_view top;
  std::string_view right;
  std::string_view bottom;
  std::string_view left;
};

Sides ToSides(std::string_view value) {
  const std::vector<std::string_view> values = Split(value, " ");
  CHECK(!values.empty() && values.size() <= 4) << value;
  Sides sides;
  sides.top = values[0];
  sides.right = values.size() > 1 ? values[1] : sides.top;
  sides.bottom = values.size() > 2 ? values[2] : sides.top;
  sides.left = values.size() > 3 ? values[3] : sides.right;
  return sides;
}

template <typename Value>
using Keywords = std::initializer_list<std::pair<std::string_view, Value>>;

template <typename Value>
Value ToKeyword(std::string_view value, Keywords<Value> keywords) {
  for (const auto& [keyword, result] : keywords) {
    if (keyword == value) {
      return result;
    }
  }
  NOTREACHED() << value;
}

EOverflow ToOverflow(std::string_view value) {
  return ToKeyword<EOverflow>(value, {{"auto", EOverflow::kAuto},
                                      {"clip", EOverflow::kClip},
                                      {"hidden", EOverflow::kHidden},
                                      {"scroll", EOverflow::kScroll},
                                      {"visible", EOverflow::kVisible}});
}

double ToNumber(std::string_view value) {
  double number;
  CHECK(base::StringToDouble(value, &number)) << value;
  return number;
}

StyleContentAlignmentData ToContentAlignment(std::string_view value) {
  using Position = ContentPosition;
  using Distribution = ContentDistributionType;
  return ToKeyword<StyleContentAlignmentData>(
      value,
      {{"center", {Position::kCenter, Distribution::kDefault}},
       {"end", {Position::kEnd, Distribution::kDefault}},
       {"flex-end", {Position::kFlexEnd, Distribution::kDefault}},
       {"flex-start", {Position::kFlexStart, Distribution::kDefault}},
       {"normal", {Position::kNormal, Distribution::kDefault}},
       {"space-around", {Position::kNormal, Distribution::kSpaceAround}},
       {"space-between", {Position::kNormal, Distribution::kSpaceBetween}},
       {"space-evenly", {Position::kNormal, Distribution::kSpaceEvenly}},
       {"start", {Position::kStart, Distribution::kDefault}},
       {"stretch", {Position::kNormal, Distribution::kStretch}}});
}

StyleSelfAlignmentData ToSelfAlignment(std::string_view value) {
  return StyleSelfAlignmentData(
      ToKeyword<ItemPosition>(value, {{"auto", ItemPosition::kAuto},
                                      {"baseline", ItemPosition::kBaseline},
                                      {"center", ItemPosition::kCenter},
                                      {"end", ItemPosition::kEnd},
                                      {"flex-end", ItemPosition::kFlexEnd},
                                      {"flex-start", ItemPosition::kFlexStart},
                                      {"normal", ItemPosition::kNormal},
                                      {"start", ItemPosition::kStart},
                                      {"stretch", ItemPosition::kStretch}}),
      OverflowAlignment::kDefault);
}

// Sets a property whose value is a length. Returns false for another one.
bool SetLength(ComputedStyleBuilder& builder,
               std::string_view property,
               std::string_view value) {
  using Builder = ComputedStyleBuilder;
  using Setter = void (*)(Builder&, Length);
  static constexpr std::pair<std::string_view, Setter> kSetters[] = {
      {"bottom", [](Builder& b, Length l) { b.SetBottom(std::move(l)); }},
      {"flex-basis",
       [](Builder& b, Length l) { b.SetFlexBasis(std::move(l)); }},
      {"height", [](Builder& b, Length l) { b.SetHeight(std::move(l)); }},
      {"left", [](Builder& b, Length l) { b.SetLeft(std::move(l)); }},
      {"margin-bottom",
       [](Builder& b, Length l) { b.SetMarginBottom(std::move(l)); }},
      {"margin-left",
       [](Builder& b, Length l) { b.SetMarginLeft(std::move(l)); }},
      {"margin-right",
       [](Builder& b, Length l) { b.SetMarginRight(std::move(l)); }},
      {"margin-top",
       [](Builder& b, Length l) { b.SetMarginTop(std::move(l)); }},
      {"max-height",
       [](Builder& b, Length l) { b.SetMaxHeight(std::move(l)); }},
      {"max-width", [](Builder& b, Length l) { b.SetMaxWidth(std::move(l)); }},
      {"min-height",
       [](Builder& b, Length l) { b.SetMinHeight(std::move(l)); }},
      {"min-width", [](Builder& b, Length l) { b.SetMinWidth(std::move(l)); }},
      {"padding-bottom",
       [](Builder& b, Length l) { b.SetPaddingBottom(std::move(l)); }},
      {"padding-left",
       [](Builder& b, Length l) { b.SetPaddingLeft(std::move(l)); }},
      {"padding-right",
       [](Builder& b, Length l) { b.SetPaddingRight(std::move(l)); }},
      {"padding-top",
       [](Builder& b, Length l) { b.SetPaddingTop(std::move(l)); }},
      {"right", [](Builder& b, Length l) { b.SetRight(std::move(l)); }},
      {"scroll-padding-bottom",
       [](Builder& b, Length l) { b.SetScrollPaddingBottom(std::move(l)); }},
      {"scroll-padding-left",
       [](Builder& b, Length l) { b.SetScrollPaddingLeft(std::move(l)); }},
      {"scroll-padding-right",
       [](Builder& b, Length l) { b.SetScrollPaddingRight(std::move(l)); }},
      {"scroll-padding-top",
       [](Builder& b, Length l) { b.SetScrollPaddingTop(std::move(l)); }},
      {"top", [](Builder& b, Length l) { b.SetTop(std::move(l)); }},
      {"width", [](Builder& b, Length l) { b.SetWidth(std::move(l)); }},
  };
  for (const auto& [name, set] : kSetters) {
    if (name == property) {
      set(builder, ToLength(value));
      return true;
    }
  }
  return false;
}

// Of the Machine's standard family, 16 pixels high.
scoped_refptr<const StyleFont> TestStyleFont() {
  StyleFontDescription description;
  description.generic_family = StyleFontDescription::GenericFamily::kStandard;
  description.specified_size = 16;
  description.computed_size = 16;
  description.adjusted_size = 16;
  return base::MakeRefCounted<StyleFont>(std::move(description),
                                         fonts::TestFontCache());
}

// Gives the style another font, as the old one may be that of other styles too.
void ChangeFont(ComputedStyleBuilder& builder,
                base::FunctionRef<void(StyleFontDescription&)> change) {
  StyleFontDescription description = builder.BuildStyle()->GetFontDescription();
  change(description);
  builder.SetFont(base::MakeRefCounted<StyleFont>(std::move(description),
                                                  fonts::TestFontCache()));
}

void SetWhiteSpace(ComputedStyleBuilder& builder, std::string_view value) {
  builder.SetWhiteSpaceCollapse(ToKeyword<WhiteSpaceCollapse>(
      value, {{"break-spaces", WhiteSpaceCollapse::kBreakSpaces},
              {"normal", WhiteSpaceCollapse::kCollapse},
              {"nowrap", WhiteSpaceCollapse::kCollapse},
              {"pre", WhiteSpaceCollapse::kPreserve},
              {"pre-line", WhiteSpaceCollapse::kPreserveBreaks},
              {"pre-wrap", WhiteSpaceCollapse::kPreserve}}));
  builder.SetTextWrapMode(value == "nowrap" || value == "pre"
                              ? TextWrapMode::kNowrap
                              : TextWrapMode::kWrap);
}

void SetKeyword(ComputedStyleBuilder& builder,
                std::string_view property,
                std::string_view value) {
  if (property == "-webkit-box-flex") {
    builder.SetBoxFlex(static_cast<float>(ToNumber(value)));
  } else if (property == "-webkit-box-orient") {
    builder.SetBoxOrient(
        ToKeyword<EBoxOrient>(value, {{"horizontal", EBoxOrient::kHorizontal},
                                      {"vertical", EBoxOrient::kVertical}}));
  } else if (property == "-webkit-line-clamp") {
    // With `display: -webkit-box` and `-webkit-box-orient: vertical`, which
    // the style adjuster makes a block of.
    int lines = 0;
    CHECK(base::StringToInt(value, &lines)) << value;
    builder.SetWebkitLineClamp(lines);
    builder.SetDisplay(EDisplay::kFlowRoot);
    builder.SetIsSpecifiedDisplayWebkitBox();
  } else if (property == "-webkit-text-security") {
    builder.SetTextSecurity(
        ToKeyword<ETextSecurity>(value, {{"circle", ETextSecurity::kCircle},
                                         {"disc", ETextSecurity::kDisc},
                                         {"square", ETextSecurity::kSquare}}));
  } else if (property == "align-content") {
    builder.SetAlignContent(ToContentAlignment(value));
  } else if (property == "align-items") {
    builder.SetAlignItems(ToSelfAlignment(value));
  } else if (property == "align-self") {
    builder.SetAlignSelf(ToSelfAlignment(value));
  } else if (property == "border-width") {
    // The borders are solid ones, as others have no width.
    const Sides widths = ToSides(value);
    const auto width = [](std::string_view side) {
      return base::checked_cast<int>(ToLength(side).Pixels());
    };
    builder.SetBorderTopWidth(width(widths.top));
    builder.SetBorderTopStyle(EBorderStyle::kSolid);
    builder.SetBorderRightWidth(width(widths.right));
    builder.SetBorderRightStyle(EBorderStyle::kSolid);
    builder.SetBorderBottomWidth(width(widths.bottom));
    builder.SetBorderBottomStyle(EBorderStyle::kSolid);
    builder.SetBorderLeftWidth(width(widths.left));
    builder.SetBorderLeftStyle(EBorderStyle::kSolid);
  } else if (property == "box-decoration-break") {
    builder.SetBoxDecorationBreak(ToKeyword<EBoxDecorationBreak>(
        value, {{"clone", EBoxDecorationBreak::kClone},
                {"slice", EBoxDecorationBreak::kSlice}}));
  } else if (property == "box-sizing") {
    builder.SetBoxSizing(ToKeyword<EBoxSizing>(
        value, {{"border-box", EBoxSizing::kBorderBox},
                {"content-box", EBoxSizing::kContentBox}}));
  } else if (property == "clear") {
    builder.SetClear(ToKeyword<EClear>(value, {{"both", EClear::kBoth},
                                               {"left", EClear::kLeft},
                                               {"none", EClear::kNone},
                                               {"right", EClear::kRight}}));
  } else if (property == "column-gap") {
    builder.SetColumnGap(ToLength(value));
  } else if (property == "contain") {
    builder.SetContain(ToKeyword<Containment>(
        value, {{"layout", kContainsLayout}, {"paint", kContainsPaint}}));
  } else if (property == "direction") {
    builder.SetDirection(ToKeyword<TextDirection>(
        value, {{"ltr", TextDirection::kLtr}, {"rtl", TextDirection::kRtl}}));
  } else if (property == "display") {
    builder.SetDisplay(
        ToKeyword<EDisplay>(value, {{"-webkit-box", EDisplay::kWebkitBox},
                                    {"block", EDisplay::kBlock},
                                    {"flex", EDisplay::kFlex},
                                    {"flow-root", EDisplay::kFlowRoot},
                                    {"inline", EDisplay::kInline},
                                    {"inline-block", EDisplay::kInlineBlock},
                                    {"ruby", EDisplay::kRuby},
                                    {"ruby-text", EDisplay::kRubyText},
                                    {"table", EDisplay::kTable},
                                    {"table-cell", EDisplay::kTableCell}}));
  } else if (property == "flex-direction") {
    builder.SetFlexDirection(ToKeyword<EFlexDirection>(
        value, {{"column", EFlexDirection::kColumn},
                {"column-reverse", EFlexDirection::kColumnReverse},
                {"row", EFlexDirection::kRow},
                {"row-reverse", EFlexDirection::kRowReverse}}));
  } else if (property == "flex-grow") {
    builder.SetFlexGrow(static_cast<float>(ToNumber(value)));
  } else if (property == "flex-shrink") {
    builder.SetFlexShrink(static_cast<float>(ToNumber(value)));
  } else if (property == "flex-wrap") {
    builder.SetFlexWrap(StyleFlexWrapData(ToKeyword<FlexWrapMode>(
        value, {{"nowrap", FlexWrapMode::kNowrap},
                {"wrap", FlexWrapMode::kWrap},
                {"wrap-reverse", FlexWrapMode::kWrapReverse}})));
  } else if (property == "float") {
    builder.SetFloating(ToKeyword<EFloat>(
        value, {{"left", EFloat::kLeft}, {"right", EFloat::kRight}}));
  } else if (property == "font-family") {
    // One family, by its name.
    ChangeFont(builder, [&](StyleFontDescription& description) {
      description.families = {{.name = base::UTF8ToUTF16(value)}};
      description.generic_family = StyleFontDescription::GenericFamily::kNone;
    });
  } else if (property == "font-size") {
    ChangeFont(builder, [&](StyleFontDescription& description) {
      const float size = ToLength(value).Pixels();
      description.specified_size = size;
      description.computed_size = size;
      description.adjusted_size = size;
    });
  } else if (property == "font-size-adjust") {
    // A number, which is of `ex-height`, after the family and the size.
    double aspect = 0;
    CHECK(base::StringToDouble(value, &aspect)) << value;
    ChangeFont(builder, [&](StyleFontDescription& description) {
      using SizeAdjust = StyleFontDescription::SizeAdjust;
      const fonts::Font font(fonts::TestFontCache(),
                             description.ToFontDescription());
      const std::optional<float> font_aspect =
          FontAspectValue(font.PrimaryFont(), SizeAdjust::Metric::kExHeight);
      CHECK(font_aspect);
      description.size_adjust = SizeAdjust{.value = static_cast<float>(aspect)};
      description.adjusted_size =
          static_cast<float>(aspect) / *font_aspect * description.computed_size;
    });
  } else if (property == "hyphens") {
    builder.SetHyphens(ToKeyword<Hyphens>(value, {{"auto", Hyphens::kAuto},
                                                  {"manual", Hyphens::kManual},
                                                  {"none", Hyphens::kNone}}));
  } else if (property == "justify-content") {
    builder.SetJustifyContent(ToContentAlignment(value));
  } else if (property == "justify-self") {
    builder.SetJustifySelf(StyleSelfAlignmentData(
        ToKeyword<ItemPosition>(value, {{"center", ItemPosition::kCenter},
                                        {"end", ItemPosition::kEnd},
                                        {"stretch", ItemPosition::kStretch}}),
        OverflowAlignment::kDefault));
  } else if (property == "letter-spacing") {
    ChangeFont(builder, [&](StyleFontDescription& description) {
      description.letter_spacing = ToLength(value);
    });
  } else if (property == "line-height") {
    builder.SetLineHeight(value == "normal" ? Length::Auto() : ToLength(value));
  } else if (property == "margin-trim") {
    builder.SetMarginTrim(ToKeyword<EMarginTrim>(
        value, {{"block", kMarginTrimBlock},
                {"block-end", kMarginTrimBlockEnd},
                {"block-start", kMarginTrimBlockStart}}));
  } else if (property == "opacity") {
    builder.SetOpacity(static_cast<float>(ToNumber(value)));
  } else if (property == "order") {
    int order;
    CHECK(base::StringToInt(value, &order)) << value;
    builder.SetOrder(order);
  } else if (property == "overflow-wrap") {
    builder.SetOverflowWrap(ToKeyword<EOverflowWrap>(
        value, {{"anywhere", EOverflowWrap::kAnywhere},
                {"break-word", EOverflowWrap::kBreakWord},
                {"normal", EOverflowWrap::kNormal}}));
  } else if (property == "overflow-x") {
    builder.SetOverflowX(ToOverflow(value));
  } else if (property == "overflow-y") {
    builder.SetOverflowY(ToOverflow(value));
  } else if (property == "position") {
    builder.SetPosition(
        ToKeyword<EPosition>(value, {{"absolute", EPosition::kAbsolute},
                                     {"fixed", EPosition::kFixed},
                                     {"relative", EPosition::kRelative},
                                     {"static", EPosition::kStatic},
                                     {"sticky", EPosition::kSticky}}));
  } else if (property == "reading-flow") {
    builder.SetReadingFlow(ToKeyword<EReadingFlow>(
        value, {{"flex-flow", EReadingFlow::kFlexFlow},
                {"flex-visual", EReadingFlow::kFlexVisual},
                {"normal", EReadingFlow::kNormal}}));
  } else if (property == "row-gap") {
    builder.SetRowGap(ToLength(value));
  } else if (property == "ruby-align") {
    builder.SetRubyAlign(ToKeyword<ERubyAlign>(
        value, {{"center", ERubyAlign::kCenter},
                {"space-around", ERubyAlign::kSpaceAround},
                {"space-between", ERubyAlign::kSpaceBetween},
                {"start", ERubyAlign::kStart}}));
  } else if (property == "ruby-position") {
    builder.SetRubyPosition(ToKeyword<RubyPosition>(
        value,
        {{"over", RubyPosition::kOver}, {"under", RubyPosition::kUnder}}));
  } else if (property == "scrollbar-gutter") {
    builder.SetScrollbarGutter(ToKeyword<unsigned>(
        value,
        {{"both-edges", kScrollbarGutterStable | kScrollbarGutterBothEdges},
         {"stable", kScrollbarGutterStable}}));
  } else if (property == "scrollbar-width") {
    builder.SetScrollbarWidth(ToKeyword<EScrollbarWidth>(
        value,
        {{"none", EScrollbarWidth::kNone}, {"thin", EScrollbarWidth::kThin}}));
  } else if (property == "text-align") {
    builder.SetTextAlign(ToKeyword<ETextAlign>(
        value, {{"-webkit-center", ETextAlign::kWebkitCenter},
                {"-webkit-right", ETextAlign::kWebkitRight},
                {"center", ETextAlign::kCenter},
                {"end", ETextAlign::kEnd},
                {"justify", ETextAlign::kJustify},
                {"left", ETextAlign::kLeft},
                {"right", ETextAlign::kRight},
                {"start", ETextAlign::kStart}}));
  } else if (property == "text-align-last") {
    builder.SetTextAlignLast(
        ToKeyword<ETextAlignLast>(value, {{"auto", ETextAlignLast::kAuto},
                                          {"center", ETextAlignLast::kCenter},
                                          {"end", ETextAlignLast::kEnd},
                                          {"justify", ETextAlignLast::kJustify},
                                          {"left", ETextAlignLast::kLeft},
                                          {"right", ETextAlignLast::kRight},
                                          {"start", ETextAlignLast::kStart}}));
  } else if (property == "text-autospace") {
    builder.SetTextAutospace(ToKeyword<ETextAutospace>(
        value, {{"no-autospace", ETextAutospace::kNoAutospace},
                {"normal", ETextAutospace::kNormal}}));
  } else if (property == "text-combine-upright") {
    builder.SetTextCombine(ToKeyword<ETextCombine>(
        value, {{"all", ETextCombine::kAll}, {"none", ETextCombine::kNone}}));
  } else if (property == "text-decoration-line") {
    builder.SetTextDecorationLine(ToKeyword<TextDecorationLine>(
        value, {{"line-through", TextDecorationLine::kLineThrough},
                {"overline", TextDecorationLine::kOverline},
                {"underline", TextDecorationLine::kUnderline}}));
  } else if (property == "text-emphasis-position") {
    builder.SetTextEmphasisPosition(ToKeyword<TextEmphasisPosition>(
        value, {{"over", TextEmphasisPosition::kOverRight},
                {"under", TextEmphasisPosition::kUnderRight}}));
  } else if (property == "text-emphasis-style") {
    builder.SetTextEmphasisMark(ToKeyword<TextEmphasisMark>(
        value,
        {{"dot", TextEmphasisMark::kDot}, {"none", TextEmphasisMark::kNone}}));
  } else if (property == "text-indent") {
    builder.SetTextIndent(ToLength(value));
  } else if (property == "text-justify") {
    builder.SetTextJustify(ToKeyword<TextJustify>(
        value, {{"auto", TextJustify::kAuto},
                {"inter-character", TextJustify::kInterCharacter},
                {"inter-word", TextJustify::kInterWord},
                {"none", TextJustify::kNone}}));
  } else if (property == "text-orientation") {
    builder.SetTextOrientation(ToKeyword<ETextOrientation>(
        value, {{"mixed", ETextOrientation::kMixed},
                {"sideways", ETextOrientation::kSideways},
                {"upright", ETextOrientation::kUpright}}));
  } else if (property == "text-overflow") {
    // A string is in double quotes.
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
      builder.SetTextOverflow(TextOverflowData(
          base::UTF8ToUTF16(value.substr(1, value.size() - 2))));
    } else {
      builder.SetTextOverflow(
          TextOverflowData(ToKeyword<TextOverflowData::Type>(
              value, {{"clip", TextOverflowData::Type::kClip},
                      {"ellipsis", TextOverflowData::Type::kEllipsis}})));
    }
  } else if (property == "text-transform") {
    builder.SetTextTransform(ToKeyword<ETextTransform>(
        value, {{"capitalize", ETextTransform::kCapitalize},
                {"none", ETextTransform::kNone},
                {"uppercase", ETextTransform::kUppercase}}));
  } else if (property == "text-wrap") {
    // Only the style, as `white-space` gives the mode here.
    builder.SetTextWrapStyle(
        ToKeyword<TextWrapStyle>(value, {{"auto", TextWrapStyle::kAuto},
                                         {"balance", TextWrapStyle::kBalance},
                                         {"pretty", TextWrapStyle::kPretty},
                                         {"stable", TextWrapStyle::kStable}}));
  } else if (property == "unicode-bidi") {
    builder.SetUnicodeBidi(ToKeyword<UnicodeBidi>(
        value, {{"bidi-override", UnicodeBidi::kBidiOverride},
                {"isolate", UnicodeBidi::kIsolate},
                {"isolate-override", UnicodeBidi::kIsolateOverride},
                {"normal", UnicodeBidi::kNormal},
                {"plaintext", UnicodeBidi::kPlaintext}}));
  } else if (property == "vertical-align") {
    builder.SetVerticalAlign(ToKeyword<EVerticalAlign>(
        value, {{"bottom", EVerticalAlign::kBottom},
                {"middle", EVerticalAlign::kMiddle},
                {"sub", EVerticalAlign::kSub},
                {"super", EVerticalAlign::kSuper},
                {"text-bottom", EVerticalAlign::kTextBottom},
                {"text-top", EVerticalAlign::kTextTop},
                {"top", EVerticalAlign::kTop}}));
  } else if (property == "white-space") {
    SetWhiteSpace(builder, value);
  } else if (property == "word-spacing") {
    ChangeFont(builder, [&](StyleFontDescription& description) {
      description.word_spacing = ToLength(value);
    });
  } else if (property == "writing-mode") {
    builder.SetWritingMode(ToKeyword<WritingMode>(
        value, {{"horizontal-tb", WritingMode::kHorizontalTb},
                {"sideways-lr", WritingMode::kSidewaysLr},
                {"sideways-rl", WritingMode::kSidewaysRl},
                {"vertical-lr", WritingMode::kVerticalLr},
                {"vertical-rl", WritingMode::kVerticalRl}}));
  } else {
    NOTREACHED() << property;
  }
}

void SetDeclaration(ComputedStyleBuilder& builder,
                    std::string_view property,
                    std::string_view value) {
  if (SetLength(builder, property, value)) {
    return;
  }
  if (property == "margin" || property == "padding" ||
      property == "scroll-padding") {
    const Sides sides = ToSides(value);
    SetLength(builder, base::StrCat({property, "-top"}), sides.top);
    SetLength(builder, base::StrCat({property, "-right"}), sides.right);
    SetLength(builder, base::StrCat({property, "-bottom"}), sides.bottom);
    SetLength(builder, base::StrCat({property, "-left"}), sides.left);
    return;
  }
  if (property == "scroll-margin") {
    const Sides sides = ToSides(value);
    builder.SetScrollMarginTop(ToLength(sides.top).Pixels());
    builder.SetScrollMarginRight(ToLength(sides.right).Pixels());
    builder.SetScrollMarginBottom(ToLength(sides.bottom).Pixels());
    builder.SetScrollMarginLeft(ToLength(sides.left).Pixels());
    return;
  }
  if (property == "overflow") {
    SetKeyword(builder, "overflow-x", value);
    SetKeyword(builder, "overflow-y", value);
    return;
  }
  if (property == "gap") {
    SetKeyword(builder, "row-gap", value);
    SetKeyword(builder, "column-gap", value);
    return;
  }
  if (property == "flex") {
    // The grow factor, the shrink factor and the basis, as in "1 0 20px".
    const std::vector<std::string_view> values = Split(value, " ");
    CHECK_EQ(values.size(), 3u) << value;
    SetKeyword(builder, "flex-grow", values[0]);
    SetKeyword(builder, "flex-shrink", values[1]);
    SetLength(builder, "flex-basis", values[2]);
    return;
  }
  SetKeyword(builder, property, value);
}

scoped_refptr<const ComputedStyle> StyleWith(std::string_view declarations) {
  return BoxTreeForTest::Style(
      EDisplay::kBlock, [&](ComputedStyleBuilder& builder) {
        BoxTreeForTest::SetDeclarations(builder, declarations);
      });
}

// The container is a horizontal one.
void LayOut(LayoutBox* box, const LogicalSize& size, bool is_new_fc) {
  const WritingDirectionMode writing_direction =
      box->Style().GetWritingDirection();
  ConstraintSpaceBuilder builder(WritingMode::kHorizontalTb, writing_direction,
                                 is_new_fc);
  if (writing_direction.IsHorizontal()) {
    builder.SetInlineAutoBehavior(AutoSizeBehavior::kStretchImplicit);
  } else {
    builder.SetOrthogonalFallbackInlineSize(LayoutUnit(600));
  }
  builder.SetAvailableSize(size);
  builder.SetPercentageResolutionSize(size);
  if (const LayoutView* const view = box->View()) {
    builder.SetContainsAnnotations(view->ContainsAnnotations());
  }
  BlockNode(box).Layout(builder.ToConstraintSpace());
}

}  // namespace

BoxTreeForTest::BoxTreeForTest() {
  EnsureIsolate();
  document_ = Document::CreateHTML();
  view_ = bindings::MakeGarbageCollected<LayoutView>(*document_);
  view_->SetStyle(Style(EDisplay::kBlock, [](ComputedStyleBuilder& builder) {
    builder.SetPosition(EPosition::kAbsolute);
  }));
}

BoxTreeForTest::~BoxTreeForTest() = default;

// static
scoped_refptr<const ComputedStyle> BoxTreeForTest::Style(EDisplay display) {
  return Style(display, [](ComputedStyleBuilder&) {});
}

// static
scoped_refptr<const ComputedStyle> BoxTreeForTest::Style(EDisplay display,
                                                         StyleFunction set) {
  ComputedStyleBuilder builder(ComputedStyle::Initial());
  builder.SetFont(TestStyleFont());
  builder.SetDisplay(display);
  set(builder);
  return builder.BuildStyle();
}

Element& BoxTreeForTest::CreateElement(const std::u16string& name) {
  return *document_->CreateElement(html_names::kXhtmlNamespace, std::nullopt,
                                   name);
}

LayoutObject* BoxTreeForTest::Box(EDisplay display) {
  return Box(display, [](ComputedStyleBuilder&) {});
}

LayoutObject* BoxTreeForTest::Box(EDisplay display, StyleFunction set) {
  const scoped_refptr<const ComputedStyle> style = Style(display, set);
  LayoutObject* const box = CreateLayoutObject(CreateElement(u"div"), *style);
  CHECK(box);
  box->SetStyle(style);
  return box;
}

LayoutObject* BoxTreeForTest::Add(LayoutObject* parent, EDisplay display) {
  return Add(parent, display, [](ComputedStyleBuilder&) {});
}

LayoutObject* BoxTreeForTest::Add(LayoutObject* parent,
                                  EDisplay display,
                                  StyleFunction set) {
  LayoutObject* const box = Box(display, set);
  parent->AddChild(box);
  return box;
}

LayoutBox* BoxTreeForTest::AddBox(LayoutObject* parent,
                                  std::string_view declarations) {
  const scoped_refptr<const ComputedStyle> style = StyleWith(declarations);
  auto* const box =
      To<LayoutBox>(CreateLayoutObject(CreateElement(u"div"), *style));
  box->SetStyle(style);
  parent->AddChild(box);
  return box;
}

// static
void BoxTreeForTest::SetStyle(LayoutBox* box, std::string_view declarations) {
  box->SetStyle(StyleWith(declarations));
}

// static
void BoxTreeForTest::SetDeclarations(ComputedStyleBuilder& builder,
                                     std::string_view declarations) {
  bool is_blockified = false;
  for (const std::string_view declaration : Split(declarations, ";")) {
    const std::vector<std::string_view> parts = Split(declaration, ":");
    CHECK_EQ(parts.size(), 2u) << declaration;
    SetDeclaration(builder, parts[0], parts[1]);
    is_blockified |=
        parts[0] == "float" || parts[1] == "absolute" || parts[1] == "fixed";
  }
  // As Blink's FontBuilder gives the font the orientation of the writing mode
  // and `text-orientation`.
  builder.UpdateFontOrientation();
  const bool is_inline = builder.BuildStyle()->Display() == EDisplay::kInline;
  builder.SetIsOriginalDisplayInlineType(is_inline);
  if (is_inline && is_blockified) {
    builder.SetDisplay(EDisplay::kBlock);
  }
}

void BoxTreeForTest::LayOutView() {
  const PhysicalSize size(800, 600);
  view_->SetInitialContainingBlockSize(size);
  ConstraintSpaceBuilder builder(WritingMode::kHorizontalTb,
                                 view_->Style().GetWritingDirection(),
                                 /*is_new_fc=*/true);
  builder.SetAvailableSize(ToLogicalSize(size, WritingMode::kHorizontalTb));
  builder.SetIsFixedInlineSize(true);
  builder.SetIsFixedBlockSize(true);
  BlockNode(view_).Layout(builder.ToConstraintSpace());
}

LayoutObject* BoxTreeForTest::Text(const std::u16string& data) {
  return Text(data, [](ComputedStyleBuilder&) {});
}

LayoutObject* BoxTreeForTest::Text(const std::u16string& data,
                                   StyleFunction set) {
  auto* const text = bindings::MakeGarbageCollected<LayoutText>(
      mitto::Text::Create(*document_, data), data);
  text->SetStyle(Style(EDisplay::kInline, set));
  return text;
}

LayoutObject* BoxTreeForTest::AddText(LayoutObject* parent,
                                      const std::u16string& data) {
  LayoutObject* const text = Text(data);
  parent->AddChild(text);
  return text;
}

std::string Dump(const LayoutObject& object) {
  std::string text = base::StrCat(
      {object.IsAnonymous() ? "*" : "",
       std::string_view(object.GetName()).substr(strlen("Layout"))});
  const char* separator = "(";
  for (const LayoutObject* child = object.SlowFirstChild(); child;
       child = child->NextSibling()) {
    CHECK_EQ(child->Parent(), &object);
    base::StrAppend(&text, {separator, Dump(*child)});
    separator = " ";
  }
  if (object.SlowFirstChild()) {
    text += ')';
  }
  return text;
}

void ClearMarks(LayoutObject& object) {
  for (LayoutObject* box = &object; box; box = box->NextInPreOrder(&object)) {
    box->ClearNeedsLayout();
    box->ClearIntrinsicLogicalWidthsDirty();
    box->ClearNeedsCollectInlines();
  }
}

void LayOut(LayoutBox* box, int inline_size) {
  LayOut(box, LogicalSize(LayoutUnit(inline_size), kIndefiniteSize),
         BlockNode(box).CreatesNewFormattingContext());
}

void LayOutRoot(LayoutBox* box) {
  LayOut(box, LogicalSize(800, 600), /*is_new_fc=*/true);
}

std::string Place(const LayoutBox* box) {
  const PhysicalSize size = box->StitchedSize();
  const PhysicalOffset offset = box->PhysicalLocation();
  const auto text = [](LayoutUnit value) {
    return base::NumberToString(value.ToDouble());
  };
  return base::StrCat({text(size.width), "x", text(size.height), "@",
                       text(offset.left), ",", text(offset.top)});
}

}  // namespace mitto
