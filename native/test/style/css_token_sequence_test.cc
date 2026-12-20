// What a custom property's text becomes where others stand in it.

#include "mitto/style/css_token_sequence.h"

#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_tokenizer.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

scoped_refptr<const CssVariableData> Data(std::u16string_view text,
                                          bool is_attr_tainted = false) {
  return CssVariableData::Create(text, /*is_animation_tainted=*/false,
                                 is_attr_tainted, /*has_references=*/false);
}

void AppendToken(CssTokenSequence& sequence, std::u16string_view text) {
  sequence.Append(CssTokenizer(text).TokenizeSingle(), text,
                  /*is_attr_tainted=*/false);
}

}  // namespace

// Two that would read as one, in their order, get a comment between them:
// https://drafts.csswg.org/css-syntax-3/#serialization
TEST(CssTokenSequenceTest, SeparatesTokens) {
  static constexpr struct {
    std::u16string_view first;
    std::u16string_view second;
    std::u16string_view text;
  } kCases[] = {
      {u"a", u"b", u"a/**/b"},     {u"a", u" b", u"a b"},
      {u"a ", u"b", u"a b"},       {u"a", u"(b)", u"a/**/(b)"},
      {u"a", u"-b", u"a/**/-b"},   {u"a", u"1", u"a/**/1"},
      {u"1", u"a", u"1/**/a"},     {u"1", u"2", u"1/**/2"},
      {u"1", u"%", u"1/**/%"},     {u"1px", u"2px", u"1px/**/2px"},
      {u"@a", u"b", u"@a/**/b"},   {u"#a", u"b", u"#a/**/b"},
      {u"#", u"a", u"#/**/a"},     {u"-", u"a", u"-/**/a"},
      {u"/", u"*", u"//**/*"},     {u".", u"1", u"./**/1"},
      {u"+", u"1", u"+/**/1"},     {u"a", u",b", u"a,b"},
      {u")", u"a", u")a"},         {u"'a'", u"b", u"'a'b"},
      {u"a/**/", u"b", u"a/**/b"}, {u"a", u"/**/b", u"a/**/b"},
  };
  for (const auto& test : kCases) {
    CssTokenSequence sequence;
    EXPECT_TRUE(sequence.Append(*Data(test.first)));
    EXPECT_TRUE(sequence.Append(*Data(test.second)));
    EXPECT_EQ(sequence.Text(), test.text);
  }
}

TEST(CssTokenSequenceTest, AppendsSingleTokens) {
  CssTokenSequence sequence;
  AppendToken(sequence, u"a");
  AppendToken(sequence, u"b");
  EXPECT_TRUE(sequence.Append(*Data(u"c d")));
  AppendToken(sequence, u"e");
  EXPECT_EQ(sequence.Text(), u"a/**/b/**/c d/**/e");
}

TEST(CssTokenSequenceTest, FallbacksLoseTheirEnd) {
  CssTokenSequence fallback;
  EXPECT_TRUE(fallback.Append(*Data(u" a /* b */ ")));
  CssTokenSequence sequence;
  EXPECT_TRUE(sequence.AppendFallback(fallback, /*is_attr_tainted=*/false));
  EXPECT_EQ(sequence.Text(), u" a");
  AppendToken(sequence, u"b");
  EXPECT_EQ(sequence.Text(), u" a/**/b");

  EXPECT_TRUE(
      sequence.AppendFallback(CssTokenSequence(), /*is_attr_tainted=*/false));
  EXPECT_EQ(sequence.Text(), u" a/**/b");
}

TEST(CssTokenSequenceTest, KnowsWhatCameFromAttributes) {
  CssTokenSequence sequence;
  EXPECT_TRUE(sequence.Append(*Data(u"a")));
  EXPECT_TRUE(sequence.AttrTaintRanges().empty());
  EXPECT_FALSE(sequence.BuildVariableData()->IsAttrTainted());
  EXPECT_TRUE(sequence.Append(*Data(u"b", /*is_attr_tainted=*/true)));
  ASSERT_EQ(sequence.AttrTaintRanges().size(), 1u);
  EXPECT_EQ(sequence.AttrTaintRanges()[0].first, 5u);
  EXPECT_EQ(sequence.AttrTaintRanges()[0].second, 6u);
  EXPECT_TRUE(sequence.BuildVariableData()->IsAttrTainted());
}

TEST(CssTokenSequenceTest, CollectsFeatures) {
  using Feature = CssVariableData::Feature;
  CssTokenSequence sequence;
  EXPECT_TRUE(sequence.Append(*Data(u"1em")));
  EXPECT_TRUE(sequence.Append(*Data(u"1rlh")));
  const CssVariableData::Features features =
      sequence.BuildVariableData()->features();
  EXPECT_TRUE(features.Has(Feature::kFontUnits));
  EXPECT_TRUE(features.Has(Feature::kRootFontUnits) ||
              features.Has(Feature::kLineHeightUnits));
  EXPECT_FALSE(features.Has(Feature::kReferences));
}

TEST(CssTokenSequenceTest, HasAnEnd) {
  const std::u16string half(CssVariableData::kMaxVariableLength / 2, ':');
  CssTokenSequence sequence;
  EXPECT_TRUE(sequence.Append(*Data(half)));
  EXPECT_TRUE(sequence.Append(*Data(half)));
  EXPECT_FALSE(sequence.Append(*Data(u":")));
  EXPECT_TRUE(sequence.Append(*Data(u"")));
  EXPECT_EQ(sequence.Text().size(), CssVariableData::kMaxVariableLength);
}

}  // namespace mitto
