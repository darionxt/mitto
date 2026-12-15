// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of CssTokenStream, which are Blink's of CSSParserTokenStream.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_token_stream_test.cc

#include "mitto/css/css_token_stream.h"

#include <stddef.h>

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_tokenizer.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// Avoids the DCHECK that we've Peek()-ed before.
const CssToken& ConsumeInTest(CssTokenStream& stream) {
  stream.Peek();
  return stream.Consume();
}

CssToken ConsumeIncludingWhitespaceInTest(CssTokenStream& stream) {
  stream.Peek();
  return stream.ConsumeIncludingWhitespace();
}

std::u16string GetUntilEndOfBlock(CssTokenStream& stream) {
  std::u16string text;
  while (!stream.AtEnd()) {
    const CssToken& token = ConsumeInTest(stream);
    text += stream.StringRangeAt(token.start, token.end - token.start);
  }
  return text;
}

// Each token's type and value.
std::string DescribeTokens(const std::vector<CssToken>& tokens) {
  std::string text;
  for (const CssToken& token : tokens) {
    base::StrAppend(&text, {base::NumberToString(static_cast<int>(token.type)),
                            ":", base::UTF16ToUTF8(token.value), " "});
  }
  return text;
}

TEST(CssTokenStreamTest, EmptyStream) {
  CssTokenStream stream(u"");
  EXPECT_TRUE(ConsumeInTest(stream).type == CssTokenType::kEndOfFile);
  EXPECT_TRUE(stream.Peek().type == CssTokenType::kEndOfFile);
  EXPECT_TRUE(stream.AtEnd());
}

TEST(CssTokenStreamTest, PeekThenConsume) {
  CssTokenStream stream(u"A");  // kIdent
  EXPECT_EQ(CssTokenType::kIdent, stream.Peek().type);
  EXPECT_EQ(CssTokenType::kIdent, ConsumeInTest(stream).type);
  EXPECT_TRUE(stream.AtEnd());
}

TEST(CssTokenStreamTest, ConsumeThenPeek) {
  CssTokenStream stream(u"A");  // kIdent
  EXPECT_EQ(CssTokenType::kIdent, ConsumeInTest(stream).type);
  EXPECT_TRUE(stream.AtEnd());
}

TEST(CssTokenStreamTest, ConsumeMultipleTokens) {
  CssTokenStream stream(u"A 1");  // kIdent kWhitespace kNumber
  EXPECT_EQ(CssTokenType::kIdent, ConsumeInTest(stream).type);
  EXPECT_EQ(CssTokenType::kWhitespace, ConsumeInTest(stream).type);
  EXPECT_EQ(CssTokenType::kNumber, ConsumeInTest(stream).type);
  EXPECT_TRUE(stream.AtEnd());
}

TEST(CssTokenStreamTest, UncheckedPeekAndConsumeAfterPeek) {
  CssTokenStream stream(u"A");  // kIdent
  EXPECT_EQ(CssTokenType::kIdent, stream.Peek().type);
  EXPECT_EQ(CssTokenType::kIdent, stream.Peek().type);
  EXPECT_EQ(CssTokenType::kIdent, stream.Consume().type);
  EXPECT_TRUE(stream.AtEnd());
}

TEST(CssTokenStreamTest, UncheckedPeekAndConsumeAfterAtEnd) {
  CssTokenStream stream(u"A");  // kIdent
  EXPECT_FALSE(stream.AtEnd());
  EXPECT_EQ(CssTokenType::kIdent, stream.Peek().type);
  EXPECT_EQ(CssTokenType::kIdent, stream.Consume().type);
  EXPECT_TRUE(stream.AtEnd());
}

TEST(CssTokenStreamTest, ConsumeWhitespace) {
  CssTokenStream stream(u" \t\n");  // kWhitespace

  EXPECT_EQ(CssTokenType::kWhitespace, ConsumeInTest(stream).type);
  EXPECT_TRUE(stream.AtEnd());
}

TEST(CssTokenStreamTest, ConsumeIncludingWhitespace) {
  CssTokenStream stream(u"A \t\n");  // kIdent kWhitespace

  EXPECT_EQ(CssTokenType::kIdent,
            ConsumeIncludingWhitespaceInTest(stream).type);
  EXPECT_TRUE(stream.AtEnd());
}

TEST(CssTokenStreamTest, BlockErrorRecoveryConsumesRestOfBlock) {
  CssTokenStream stream(u"{B }1");

  {
    CssTokenStream::BlockGuard guard(stream);
    EXPECT_EQ(CssTokenType::kIdent, ConsumeInTest(stream).type);
    EXPECT_FALSE(stream.AtEnd());
  }  // calls destructor

  EXPECT_EQ(CssTokenType::kNumber, ConsumeInTest(stream).type);
}

TEST(CssTokenStreamTest, BlockErrorRecoveryOnSuccess) {
  CssTokenStream stream(u"{B }1");

  {
    CssTokenStream::BlockGuard guard(stream);
    EXPECT_EQ(CssTokenType::kIdent, ConsumeInTest(stream).type);
    EXPECT_EQ(CssTokenType::kWhitespace, ConsumeInTest(stream).type);
    EXPECT_TRUE(stream.AtEnd());
  }  // calls destructor

  EXPECT_EQ(CssTokenType::kNumber, ConsumeInTest(stream).type);
}

TEST(CssTokenStreamTest, OffsetAfterPeek) {
  CssTokenStream stream(u"ABC");

  EXPECT_EQ(0U, stream.Offset());
  EXPECT_EQ(CssTokenType::kIdent, stream.Peek().type);
  EXPECT_EQ(0U, stream.Offset());
}

TEST(CssTokenStreamTest, OffsetAfterConsumes) {
  CssTokenStream stream(u"ABC 1 {23 }");

  EXPECT_EQ(0U, stream.Offset());
  EXPECT_EQ(CssTokenType::kIdent, ConsumeInTest(stream).type);
  EXPECT_EQ(3U, stream.Offset());
  EXPECT_EQ(CssTokenType::kWhitespace, ConsumeInTest(stream).type);
  EXPECT_EQ(4U, stream.Offset());
  EXPECT_EQ(CssTokenType::kNumber,
            ConsumeIncludingWhitespaceInTest(stream).type);
  EXPECT_EQ(6U, stream.Offset());
}

TEST(CssTokenStreamTest, LookAheadOffset) {
  CssTokenStream stream(u"ABC/* *//* */1");

  stream.EnsureLookAhead();
  EXPECT_EQ(0U, stream.Offset());
  EXPECT_EQ(0U, stream.LookAheadOffset());
  EXPECT_EQ(CssTokenType::kIdent, ConsumeInTest(stream).type);

  stream.EnsureLookAhead();
  EXPECT_EQ(3U, stream.Offset());
  EXPECT_EQ(13U, stream.LookAheadOffset());
}

TEST(CssTokenStreamTest, SkipUntilPeekedTypeOffset) {
  CssTokenStream stream(u"a b c;d e f");

  // a
  EXPECT_EQ(CssTokenType::kIdent, stream.Peek().type);
  EXPECT_EQ(0u, stream.Offset());

  stream.SkipUntilPeekedTypeIs<CssTokenType::kSemicolon>();
  EXPECT_EQ(CssTokenType::kSemicolon, stream.Peek().type);
  EXPECT_EQ(5u, stream.Offset());

  // Again, when we're already at CssTokenType::kSemicolon.
  stream.SkipUntilPeekedTypeIs<CssTokenType::kSemicolon>();
  EXPECT_EQ(CssTokenType::kSemicolon, stream.Peek().type);
  EXPECT_EQ(5u, stream.Offset());
}

TEST(CssTokenStreamTest, SkipUntilPeekedTypeOffsetEndOfFile) {
  CssTokenStream stream(u"a b c");

  // a
  EXPECT_EQ(CssTokenType::kIdent, stream.Peek().type);
  EXPECT_EQ(0u, stream.Offset());

  stream.SkipUntilPeekedTypeIs<CssTokenType::kSemicolon>();
  EXPECT_TRUE(stream.AtEnd());
  EXPECT_EQ(5u, stream.Offset());

  // Again, when we're already at EOF.
  stream.SkipUntilPeekedTypeIs<CssTokenType::kSemicolon>();
  EXPECT_TRUE(stream.AtEnd());
  EXPECT_EQ(5u, stream.Offset());
}

TEST(CssTokenStreamTest, SkipUntilPeekedTypeOffsetEndOfBlock) {
  CssTokenStream stream(u"a { a b c } d ;");

  // a
  EXPECT_EQ(0u, stream.Offset());
  EXPECT_EQ(CssTokenType::kIdent, ConsumeInTest(stream).type);

  EXPECT_EQ(1u, stream.Offset());
  EXPECT_EQ(CssTokenType::kWhitespace, ConsumeInTest(stream).type);

  EXPECT_EQ(CssTokenType::kLeftBrace, stream.Peek().type);
  EXPECT_EQ(2u, stream.Offset());

  {
    CssTokenStream::BlockGuard guard(stream);

    EXPECT_EQ(CssTokenType::kWhitespace, stream.Peek().type);
    EXPECT_EQ(3u, stream.Offset());

    stream.SkipUntilPeekedTypeIs<CssTokenType::kSemicolon>();
    EXPECT_TRUE(stream.AtEnd());  // End of block.
    EXPECT_EQ(CssTokenType::kRightBrace, stream.Peek().type);
    EXPECT_EQ(10u, stream.Offset());

    // Again, when we're already at the end-of-block.
    stream.SkipUntilPeekedTypeIs<CssTokenType::kSemicolon>();
    EXPECT_TRUE(stream.AtEnd());  // End of block.
    EXPECT_EQ(CssTokenType::kRightBrace, stream.Peek().type);
    EXPECT_EQ(10u, stream.Offset());
  }

  EXPECT_EQ(CssTokenType::kWhitespace, stream.Peek().type);
  EXPECT_EQ(11u, stream.Offset());
}

TEST(CssTokenStreamTest, SkipUntilPeekedTypeIsEmpty) {
  CssTokenStream stream(u"{23 }");

  stream.SkipUntilPeekedTypeIs<>();
  EXPECT_TRUE(stream.AtEnd());
}

TEST(CssTokenStreamTest, Boundary) {
  CssTokenStream stream(u"foo:red;bar:blue;asdf");

  {
    CssTokenStream::Boundary boundary(stream, CssTokenType::kSemicolon);
    stream.SkipUntilPeekedTypeIs<>();
    EXPECT_TRUE(stream.AtEnd());
  }

  EXPECT_FALSE(stream.AtEnd());
  EXPECT_EQ(CssTokenType::kSemicolon, ConsumeInTest(stream).type);

  {
    CssTokenStream::Boundary boundary(stream, CssTokenType::kSemicolon);
    stream.SkipUntilPeekedTypeIs<>();
    EXPECT_TRUE(stream.AtEnd());
  }

  EXPECT_FALSE(stream.AtEnd());
  EXPECT_EQ(CssTokenType::kSemicolon, ConsumeInTest(stream).type);

  EXPECT_EQ(u"asdf", ConsumeInTest(stream).value);
  EXPECT_TRUE(stream.AtEnd());
}

TEST(CssTokenStreamTest, MultipleBoundaries) {
  CssTokenStream stream(u"a:b,c;d:,;e");

  {
    CssTokenStream::Boundary boundary_semicolon(stream,
                                                CssTokenType::kSemicolon);

    {
      CssTokenStream::Boundary boundary_comma(stream, CssTokenType::kComma);

      {
        CssTokenStream::Boundary boundary_colon(stream, CssTokenType::kColon);
        stream.SkipUntilPeekedTypeIs<>();
        EXPECT_TRUE(stream.AtEnd());
      }

      EXPECT_FALSE(stream.AtEnd());
      EXPECT_EQ(CssTokenType::kColon, ConsumeInTest(stream).type);

      stream.SkipUntilPeekedTypeIs<>();
      EXPECT_TRUE(stream.AtEnd());
    }

    EXPECT_FALSE(stream.AtEnd());
    EXPECT_EQ(CssTokenType::kComma, ConsumeInTest(stream).type);

    stream.SkipUntilPeekedTypeIs<>();
    EXPECT_TRUE(stream.AtEnd());
  }

  EXPECT_FALSE(stream.AtEnd());
  EXPECT_EQ(CssTokenType::kSemicolon, ConsumeInTest(stream).type);

  stream.SkipUntilPeekedTypeIs<>();
  EXPECT_TRUE(stream.AtEnd());
}

TEST(CssTokenStreamTest, IneffectiveBoundary) {
  CssTokenStream stream(u"a:b|");

  {
    CssTokenStream::Boundary boundary_colon(stream, CssTokenType::kColon);

    {
      // It's valid to add another boundary, but it has no affect in this
      // case, since CssTokenType::kColon appears first.
      CssTokenStream::Boundary boundary_semicolon(stream,
                                                  CssTokenType::kSemicolon);

      stream.SkipUntilPeekedTypeIs<>();

      EXPECT_EQ(CssTokenType::kColon, stream.Peek().type);
      EXPECT_TRUE(stream.AtEnd());
    }

    EXPECT_TRUE(stream.AtEnd());
  }

  EXPECT_FALSE(stream.AtEnd());
}

TEST(CssTokenStreamTest, BoundaryBlockGuard) {
  CssTokenStream stream(u"a[b;c]d;e");

  {
    CssTokenStream::Boundary boundary(stream, CssTokenType::kSemicolon);
    EXPECT_EQ(u"a", ConsumeInTest(stream).value);

    {
      CssTokenStream::BlockGuard guard(stream);
      // The boundary does not apply within blocks.
      EXPECT_EQ(u"b;c", GetUntilEndOfBlock(stream));
    }

    // However, now the boundary should apply.
    EXPECT_EQ(u"d", GetUntilEndOfBlock(stream));
  }
}

TEST(CssTokenStreamTest, BoundaryRestoringBlockGuard) {
  CssTokenStream stream(u"a[b;c]d;e");

  {
    CssTokenStream::Boundary boundary(stream, CssTokenType::kSemicolon);
    EXPECT_EQ(u"a", ConsumeInTest(stream).value);

    {
      stream.EnsureLookAhead();
      CssTokenStream::RestoringBlockGuard guard(stream);
      // The boundary does not apply within blocks.
      EXPECT_EQ(u"b;c", GetUntilEndOfBlock(stream));
      EXPECT_TRUE(guard.Release());
    }

    // However, now the boundary should apply.
    EXPECT_EQ(u"d", GetUntilEndOfBlock(stream));
  }
}

TEST(CssTokenStreamTest, SavePointRestoreWithoutLookahead) {
  CssTokenStream stream(u"a b c");
  stream.EnsureLookAhead();

  {
    const CssTokenStream::State state = stream.Save();
    stream.Peek();
    stream.Consume();  // a
    stream.EnsureLookAhead();
    stream.Peek();
    stream.Consume();  // whitespace

    EXPECT_FALSE(stream.HasLookAhead());
    stream.Restore(state);
  }

  // We should have restored to the beginning.
  EXPECT_EQ(u"a", stream.Peek().value);
}

// Not a test of Blink's, which does the same: going back from the end of the
// input keeps the blocks that nothing closed, so that a "]" that ended none now
// ends the one that was left open after it.
TEST(CssTokenStreamTest, RestoreFromUnclosedBlock) {
  CssTokenStream stream(u"][");
  stream.EnsureLookAhead();
  const CssTokenStream::State state = stream.Save();
  EXPECT_EQ(CssBlockType::kNotBlock, stream.Peek().block_type);
  EXPECT_FALSE(stream.AtEnd());
  stream.SkipUntilPeekedTypeIs<>();
  EXPECT_EQ(CssTokenType::kEndOfFile, stream.Peek().type);
  stream.Restore(state);
  EXPECT_EQ(CssTokenType::kRightBracket, stream.Peek().type);
  EXPECT_EQ(CssBlockType::kBlockEnd, stream.Peek().block_type);
  EXPECT_TRUE(stream.AtEnd());
}

// A guard leaves the stream after its block with no token read ahead. Going
// back from there must take back the block's start too, or a later ")" ends
// nothing.
TEST(CssTokenStreamTest, MathFunctionThatFailsConsumesNothing) {
  CssTokenStream stream(u"[calc(red) 1] 2");
  {
    stream.EnsureLookAhead();
    CssTokenStream::BlockGuard guard(stream);
    EXPECT_FALSE(CssMathFunction::Consume(stream, CssValueRange::kAll));
    EXPECT_EQ(CssTokenType::kFunction, stream.Peek().type);
    EXPECT_EQ(u"calc", stream.Peek().value);
    EXPECT_FALSE(CssMathFunction::Consume(stream, CssValueRange::kAll));
    EXPECT_EQ(u"calc", stream.Peek().value);
  }
  stream.ConsumeWhitespace();
  EXPECT_EQ(CssTokenType::kNumber, stream.Peek().type);
  EXPECT_EQ(2, stream.Peek().numeric_value);
}

TEST(CssTokenStreamTest, IsAttrTainted) {
  std::u16string_view str(u"url(https://example.com/404.png), red");
  std::vector<std::pair<size_t, size_t>> tainted_ranges(
      {std::make_pair(0, 32)});
  CssTokenStream stream(str, &tainted_ranges);
  EXPECT_TRUE(stream.IsAttrTainted(0, 32));
  EXPECT_TRUE(stream.IsAttrTainted(0, 33));
  EXPECT_TRUE(stream.IsAttrTainted(0, 37));
  EXPECT_TRUE(stream.IsAttrTainted(0, 38));
  EXPECT_FALSE(stream.IsAttrTainted(35, 38));
  EXPECT_FALSE(stream.IsAttrTainted(32, 38));

  std::vector<std::pair<size_t, size_t>> tainted_ranges2(
      {std::make_pair(4, 32)});
  CssTokenStream stream2(str, &tainted_ranges2);
  EXPECT_TRUE(stream2.IsAttrTainted(0, 32));
  EXPECT_FALSE(stream2.IsAttrTainted(0, 0));
  EXPECT_FALSE(stream2.IsAttrTainted(2, 3));
  EXPECT_FALSE(stream2.IsAttrTainted(2, 4));
}

TEST(CssTokenStreamTest, IsAttrTaintedMultipleRanges) {
  std::u16string_view str(
      u"url(https://example.com/404.png), 10px, red, auto, blue");
  std::vector<std::pair<size_t, size_t>> tainted_ranges(
      {std::make_pair(0, 32), std::make_pair(40, 43), std::make_pair(51, 55)});
  CssTokenStream stream(str, &tainted_ranges);
  EXPECT_TRUE(stream.IsAttrTainted(0, 32));
  EXPECT_TRUE(stream.IsAttrTainted(0, 33));
  EXPECT_TRUE(stream.IsAttrTainted(0, 37));
  EXPECT_TRUE(stream.IsAttrTainted(0, 38));
  EXPECT_TRUE(stream.IsAttrTainted(32, 41));
  EXPECT_TRUE(stream.IsAttrTainted(51, 52));
  EXPECT_FALSE(stream.IsAttrTainted(35, 38));
  EXPECT_FALSE(stream.IsAttrTainted(32, 38));
  EXPECT_FALSE(stream.IsAttrTainted(43, 51));
  EXPECT_FALSE(stream.IsAttrTainted(51, 51));
  EXPECT_FALSE(stream.IsAttrTainted(55, 55));
}

TEST(CssTokenStreamTest, IsAttrTaintedNoRanges) {
  std::u16string_view str(u"url(https://example.com/404.png), red");
  std::vector<std::pair<size_t, size_t>> tainted_ranges;
  CssTokenStream stream(str, &tainted_ranges);
  EXPECT_FALSE(stream.IsAttrTainted(0, 32));
  EXPECT_FALSE(stream.IsAttrTainted(0, 33));
  EXPECT_FALSE(stream.IsAttrTainted(0, 37));
  EXPECT_FALSE(stream.IsAttrTainted(0, 38));
  EXPECT_FALSE(stream.IsAttrTainted(2, 3));
  EXPECT_FALSE(stream.IsAttrTainted(2, 4));
  EXPECT_FALSE(stream.IsAttrTainted(35, 38));
  EXPECT_FALSE(stream.IsAttrTainted(32, 38));
}

namespace {

std::vector<CssToken> TokenizeAll(std::u16string_view string) {
  CssTokenizer tokenizer(string);
  std::vector<CssToken> tokens;
  while (true) {
    const CssToken token = tokenizer.TokenizeSingle();
    if (token.type == CssTokenType::kEndOfFile) {
      return tokens;
    } else {
      tokens.push_back(token);
    }
  }
}

// See struct RestartData.
std::pair<size_t, size_t> ParseRestart(std::u16string_view restart) {
  size_t restart_target = restart.find(u'^');
  size_t restart_offset = restart.find(u'<');
  return std::make_pair(restart_target, restart_offset);
}

// Consume all tokens in `stream`, and store them in `tokens`,
// restarting (once) at the token with offset `restart_offset`
// to the offset specified by `restart_target`.
void TokenizeInto(CssTokenStream& stream,
                  size_t restart_target,
                  size_t restart_offset,
                  std::vector<CssToken>& tokens) {
  std::optional<CssTokenStream::State> saved_state;

  while (true) {
    stream.EnsureLookAhead();

    if (restart_target == stream.Offset()) {
      saved_state = stream.Save();
    }

    if (saved_state.has_value() && restart_offset == stream.Offset()) {
      stream.Restore(saved_state.value());
      saved_state.reset();
      // Do not restart again:
      restart_target = std::u16string::npos;
      continue;
    }

    if (stream.AtEnd()) {
      return;
    }

    if (stream.Peek().block_type == CssBlockType::kBlockStart) {
      // Push block-start token about to be consumed by BlockGuard.
      tokens.push_back(stream.Peek());
      CssTokenStream::BlockGuard guard(stream);
      TokenizeInto(stream, restart_target, restart_offset, tokens);
      // Note that stream.AtEnd() is true for EOF, but also for
      // any block-end token.
      stream.EnsureLookAhead();
      EXPECT_TRUE(stream.AtEnd());
      if (stream.Peek().type != CssTokenType::kEndOfFile) {
        // Add block-end token.
        tokens.push_back(stream.Peek());
      }
    } else {
      tokens.push_back(stream.Consume());
    }
  }
}

}  // namespace

struct RestartData {
  // The string to tokenize.
  const char16_t* input;
  // Specifies where to restart from and to as follows:
  //
  // '^' - Restart to this offset.
  // '<' - Instead of consuming the token at this offset, restart to the
  //       offset indicated '^' instead.
  //
  // Example:
  //
  //  Input:   "foo bar baz"
  //  Restart: "    ^   <  "
  //
  // The above will consume foo, <space>, <bar>, <space>, then restart
  // at bar.
  //
  // Note that the '<' can appear at an offset equal to the length of the
  // input string, to represent restarts that happen when the stream is
  // at EOF.
  const char16_t* restart;
  // Represents the expected token sequence, including the restart.
  // Continuing the example above, the appropriate 'ref' would be:
  //
  //  "foo bar bar baz"
  const char16_t* ref;
};

constexpr RestartData kRestartData[] = {
    // clang-format off
    {
      u"x y z",
      u"^ <  ",
      u"x x y z"
    },
    {
      u"x y z",
      u"  ^ <",
      u"x y y z"
    },
    {
      u"x y z",
      u"   ^<",
      u"x y /**/ z"
    },
    {
      u"x y z",
      u"^<   ",
      u"x/**/x y z"
    },
    {
      u"x y z",
      u"^  <",
      u"x y/**/x y z"
    },

    // Restarting on block-start:
    {
      u"x y { a b c } z",
      u"  ^ <          ",
      u"x y y { a b c } z"
    },
    {
      u"x y ( a b c ) z",
      u"  ^ <          ",
      u"x y y ( a b c ) z"
    },
    {
      u"x y { a b c } z",
      u"  ^ <          ",
      u"x y y { a b c } z"
    },
    {
      u"x y foo( a b c ) z",
      u"  ^ <          ",
      u"x y y foo( a b c ) z"
    },

    // Restarting over a block:
    {
      u"x y { a b c } z w",
      u"  ^           <  ",
      u"x y { a b c } y { a b c } z w"
    },
    {
      u"x y { a b c } z w",
      u"  ^          <   ",
      u"x y { a b c }y { a b c } z w"
    },
    // Restart to block-start:
    {
      u"x y { a b c } z w",
      u"    ^         <   ",
      u"x y { a b c } { a b c } z w"
    },

    // Restarting over an EOF-terminated block
    {
      u"x y { a b c ",
      u"  ^         <",
      u"x y { a b c y { a b c "
    },

    // Restart within block:
    {
      u"x y { a b c } z",
      u"      ^   <    ",
      u"x y { a b a b c } z"
    },
    {
      u"x y { a b c } z",
      u"     ^     <   ",
      u"x y { a b c a b c } z"
    },
    {
      u"x y { a b c } z",
      u"     ^      <  ",
      u"x y { a b c /**/ a b c } z"
    },
    // Restart within EOF-terminated block.
    {
      u"x y {([ a b c d",
      u"        ^   <  ",
      u"x y {([ a b a b c d"
    },
    {
      u"x y {([ a b c d",
      u"        ^     <",
      u"x y {([ a b c a b c d"
    },

    // clang-format on
};

TEST(RestartTest, All) {
  for (const RestartData& param : kRestartData) {
    std::u16string ref(param.ref);
    std::vector<CssToken> ref_tokens = TokenizeAll(ref);

    std::u16string input(param.input);
    CssTokenStream stream(input);

    auto [restart_target, restart_offset] = ParseRestart(param.restart);
    std::vector<CssToken> actual_tokens;
    TokenizeInto(stream, restart_target, restart_offset, actual_tokens);

    SCOPED_TRACE(base::StrCat({"Expected: ", DescribeTokens(ref_tokens)}));
    SCOPED_TRACE(base::StrCat({"Actual: ", DescribeTokens(actual_tokens)}));

    SCOPED_TRACE(param.ref);
    SCOPED_TRACE(param.restart);
    SCOPED_TRACE(param.input);

    EXPECT_EQ(actual_tokens, ref_tokens);
  }
}

// Same as RestartTest, except performs all restarts during a boundary.
TEST(BoundaryRestartTest, All) {
  for (const RestartData& param : kRestartData) {
    std::u16string ref(param.ref);
    std::vector<CssToken> ref_tokens = TokenizeAll(ref);

    std::u16string input(param.input);
    CssTokenStream stream(input);

    CssTokenStream::Boundary boundary(stream, CssTokenType::kSemicolon);

    auto [restart_target, restart_offset] = ParseRestart(param.restart);
    std::vector<CssToken> actual_tokens;
    TokenizeInto(stream, restart_target, restart_offset, actual_tokens);

    SCOPED_TRACE(base::StrCat({"Expected: ", DescribeTokens(ref_tokens)}));
    SCOPED_TRACE(base::StrCat({"Actual: ", DescribeTokens(actual_tokens)}));

    SCOPED_TRACE(param.ref);
    SCOPED_TRACE(param.restart);
    SCOPED_TRACE(param.input);

    EXPECT_EQ(actual_tokens, ref_tokens);
  }
}

// Ignores RestartData.restart, and instead tests restarting to and from
// the same offset, i.e. "restarting" to the offset we're already on.
TEST(NullRestartTest, All) {
  for (const RestartData& param : kRestartData) {
    std::u16string input(param.input);
    std::vector<CssToken> ref_tokens = TokenizeAll(input);

    for (size_t restart_offset = 0; restart_offset <= input.length();
         ++restart_offset) {
      CssTokenStream stream(input);

      std::vector<CssToken> actual_tokens;
      TokenizeInto(stream, /* restart_target */ restart_offset, restart_offset,
                   actual_tokens);

      SCOPED_TRACE(base::StrCat({"Expected: ", DescribeTokens(ref_tokens)}));
      SCOPED_TRACE(base::StrCat({"Actual: ", DescribeTokens(actual_tokens)}));

      SCOPED_TRACE(param.input);
      SCOPED_TRACE(base::StrCat(
          {"restart_offset:", base::NumberToString(restart_offset)}));

      EXPECT_EQ(actual_tokens, ref_tokens);
    }
  }
}

class TestStream {
 public:
  explicit TestStream(std::u16string_view input) : stream_(input) {
    stream_.EnsureLookAhead();
  }

  void EnsureLookahead() { stream_.EnsureLookAhead(); }

  const CssToken& Peek() { return stream_.Peek(); }

  bool AtEnd() { return stream_.AtEnd(); }

  bool ConsumeTokens(std::u16string_view expected) {
    CssTokenizer tokenizer(expected);
    while (true) {
      CssToken expected_token = tokenizer.TokenizeSingle();
      if (expected_token.type == CssTokenType::kEndOfFile) {
        break;
      }
      if (stream_.Peek() != expected_token) {
        return false;
      }
      stream_.Consume();
    }
    return true;
  }

  CssTokenStream::State Save() {
    stream_.EnsureLookAhead();
    return stream_.Save();
  }

 private:
  friend class TestRestoringBlockGuard;
  friend class TestBlockGuard;
  friend class TestBoundary;
  CssTokenStream stream_;
};

// The following various Test* classes only exist to accept
// a TestStream instead of a CssTokenStream.

class TestRestoringBlockGuard {
 public:
  explicit TestRestoringBlockGuard(TestStream& stream)
      : guard_(stream.stream_) {}
  bool Release() { return guard_.Release(); }

 private:
  CssTokenStream::RestoringBlockGuard guard_;
};

class TestBlockGuard {
 public:
  explicit TestBlockGuard(TestStream& stream) : guard_(stream.stream_) {}

 private:
  CssTokenStream::BlockGuard guard_;
};

class TestBoundary {
 public:
  explicit TestBoundary(TestStream& stream, CssTokenType boundary_type)
      : boundary_(stream.stream_, boundary_type) {}

 private:
  CssTokenStream::Boundary boundary_;
};

TEST(RestoringBlockGuardTest, Restore) {
  TestStream stream(u"a b c (d e f) g h i");
  EXPECT_TRUE(stream.ConsumeTokens(u"a b c "));

  // Restore immediately after guard.
  {
    stream.EnsureLookahead();
    TestRestoringBlockGuard guard(stream);
  }
  EXPECT_EQ(CssTokenType::kLeftParenthesis, stream.Peek().type);

  // Restore after consuming one token.
  {
    stream.EnsureLookahead();
    TestRestoringBlockGuard guard(stream);
    EXPECT_TRUE(stream.ConsumeTokens(u"d"));
  }
  EXPECT_EQ(CssTokenType::kLeftParenthesis, stream.Peek().type);

  // Restore in the middle.
  {
    stream.EnsureLookahead();
    TestRestoringBlockGuard guard(stream);
    EXPECT_TRUE(stream.ConsumeTokens(u"d e"));
  }
  EXPECT_EQ(CssTokenType::kLeftParenthesis, stream.Peek().type);

  // Restore with one token left.
  {
    stream.EnsureLookahead();
    TestRestoringBlockGuard guard(stream);
    EXPECT_TRUE(stream.ConsumeTokens(u"d e "));
  }
  EXPECT_EQ(CssTokenType::kLeftParenthesis, stream.Peek().type);

  // Restore at the end (of the block).
  {
    stream.EnsureLookahead();
    TestRestoringBlockGuard guard(stream);
    EXPECT_TRUE(stream.ConsumeTokens(u"d e f"));
    EXPECT_TRUE(stream.AtEnd());
  }
  EXPECT_EQ(CssTokenType::kLeftParenthesis, stream.Peek().type);
}

TEST(RestoringBlockGuardTest, NestedRestore) {
  TestStream stream(u"a b [c (d e f) g] h i");
  EXPECT_TRUE(stream.ConsumeTokens(u"a b "));

  // Restore immediately after inner guard.
  {
    stream.EnsureLookahead();
    TestRestoringBlockGuard outer_guard(stream);  // [
    EXPECT_TRUE(stream.ConsumeTokens(u"c "));
    {
      stream.EnsureLookahead();
      TestRestoringBlockGuard inner_guard(stream);  // (
    }
    EXPECT_EQ(CssTokenType::kLeftParenthesis, stream.Peek().type);
  }
  EXPECT_EQ(CssTokenType::kLeftBracket, stream.Peek().type);

  // Restore in the middle of inner block.
  {
    stream.EnsureLookahead();
    TestRestoringBlockGuard outer_guard(stream);  // [
    EXPECT_TRUE(stream.ConsumeTokens(u"c "));
    {
      stream.EnsureLookahead();
      TestRestoringBlockGuard inner_guard(stream);  // (
      EXPECT_TRUE(stream.ConsumeTokens(u"d "));
    }
    EXPECT_EQ(CssTokenType::kLeftParenthesis, stream.Peek().type);
  }
  EXPECT_EQ(CssTokenType::kLeftBracket, stream.Peek().type);

  // Restore at the end of inner block.
  {
    stream.EnsureLookahead();
    TestRestoringBlockGuard outer_guard(stream);  // [
    EXPECT_TRUE(stream.ConsumeTokens(u"c "));
    {
      stream.EnsureLookahead();
      TestRestoringBlockGuard inner_guard(stream);  // (
      EXPECT_TRUE(stream.ConsumeTokens(u"d e f"));
    }
    EXPECT_EQ(CssTokenType::kLeftParenthesis, stream.Peek().type);
  }
  EXPECT_EQ(CssTokenType::kLeftBracket, stream.Peek().type);
}

TEST(RestoringBlockGuardTest, Release) {
  TestStream stream(u"a b c (d e f) g h i");
  EXPECT_TRUE(stream.ConsumeTokens(u"a b c "));

  // Cannot release unless we're AtEnd.
  {
    stream.EnsureLookahead();
    TestRestoringBlockGuard guard(stream);
    EXPECT_FALSE(guard.Release());
    stream.ConsumeTokens(u"d");
    EXPECT_FALSE(guard.Release());
    stream.ConsumeTokens(u" e ");
    EXPECT_FALSE(guard.Release());
    stream.ConsumeTokens(u"f");
  }
  EXPECT_EQ(CssTokenType::kLeftParenthesis, stream.Peek().type);

  // Same again, except this time with a Release after consuming 'f'.
  {
    stream.EnsureLookahead();
    TestRestoringBlockGuard guard(stream);
    EXPECT_FALSE(guard.Release());
    stream.ConsumeTokens(u"d");
    EXPECT_FALSE(guard.Release());
    stream.ConsumeTokens(u" e ");
    EXPECT_FALSE(guard.Release());
    stream.ConsumeTokens(u"f");
    EXPECT_TRUE(guard.Release());
  }
  EXPECT_TRUE(stream.ConsumeTokens(u" g h i"));
}

TEST(RestoringBlockGuardTest, ReleaseEOF) {
  TestStream stream(u"a b c (d e f");
  EXPECT_TRUE(stream.ConsumeTokens(u"a b c "));

  {
    stream.EnsureLookahead();
    TestRestoringBlockGuard guard(stream);
    EXPECT_FALSE(guard.Release());
    stream.ConsumeTokens(u"d e f");
    EXPECT_TRUE(guard.Release());
  }

  EXPECT_TRUE(stream.Peek().type == CssTokenType::kEndOfFile);
}

TEST(RestoringBlockGuardTest, NestedRelease) {
  TestStream stream(u"a b [c (d e f) g] h i");
  EXPECT_TRUE(stream.ConsumeTokens(u"a b "));

  // Inner guard released, but outer guard is not.
  {
    stream.EnsureLookahead();
    TestRestoringBlockGuard outer_guard(stream);  // [
    EXPECT_TRUE(stream.ConsumeTokens(u"c "));
    EXPECT_FALSE(outer_guard.Release());
    {
      stream.EnsureLookahead();
      TestRestoringBlockGuard inner_guard(stream);  // (
      EXPECT_FALSE(inner_guard.Release());
      EXPECT_TRUE(stream.ConsumeTokens(u"d e f"));
      EXPECT_TRUE(inner_guard.Release());
    }
    EXPECT_TRUE(stream.ConsumeTokens(u" g"));
  }
  EXPECT_EQ(CssTokenType::kLeftBracket, stream.Peek().type);

  // Both guards released.
  {
    stream.EnsureLookahead();
    TestRestoringBlockGuard outer_guard(stream);  // [
    EXPECT_TRUE(stream.ConsumeTokens(u"c "));
    EXPECT_FALSE(outer_guard.Release());
    {
      stream.EnsureLookahead();
      TestRestoringBlockGuard inner_guard(stream);  // (
      EXPECT_FALSE(inner_guard.Release());
      EXPECT_TRUE(stream.ConsumeTokens(u"d e f"));
      EXPECT_TRUE(inner_guard.Release());
    }
    EXPECT_FALSE(outer_guard.Release());
    EXPECT_TRUE(stream.ConsumeTokens(u" g"));
    EXPECT_TRUE(outer_guard.Release());
  }
  EXPECT_TRUE(stream.ConsumeTokens(u" h i"));
}

TEST(RestoringBlockGuardTest, ReleaseImmediate) {
  TestStream stream(u"a b (c d) e");
  EXPECT_TRUE(stream.ConsumeTokens(u"a b "));

  stream.EnsureLookahead();
  TestRestoringBlockGuard guard(stream);
  EXPECT_FALSE(guard.Release());
  EXPECT_TRUE(stream.ConsumeTokens(u"c d"));
  EXPECT_TRUE(guard.Release());
  // The above Release() call should consume the block-end,
  // even if RestoringBlockGuard hasn't gone out of scope.

  EXPECT_EQ(CssTokenType::kWhitespace, stream.Peek().type);
  EXPECT_TRUE(stream.ConsumeTokens(u" e"));
  EXPECT_TRUE(stream.Peek().type == CssTokenType::kEndOfFile);
}

TEST(RestoringBlockGuardTest, BlockStack) {
  TestStream stream(u"a (b c) d) e");
  EXPECT_TRUE(stream.ConsumeTokens(u"a "));

  // Start consuming the block, but abort (restart).
  {
    stream.EnsureLookahead();
    TestRestoringBlockGuard guard(stream);  // (
  }
  EXPECT_EQ(CssTokenType::kLeftParenthesis, stream.Peek().type);

  // Now fully consume the block.
  {
    stream.EnsureLookahead();
    TestRestoringBlockGuard guard(stream);  // (
    EXPECT_TRUE(stream.ConsumeTokens(u"b c"));
    EXPECT_TRUE(guard.Release());
  }
  EXPECT_TRUE(stream.ConsumeTokens(u" d"));

  // The restart should have adjusted the block stack, otherwise
  // the final ")" will incorrectly appear as kBlockEnd.
  EXPECT_EQ(stream.Peek().type, CssTokenType::kRightParenthesis);
  EXPECT_EQ(stream.Peek().block_type, CssBlockType::kNotBlock);
}

TEST(RestoringBlockGuardTest, RestoreDuringBoundary) {
  TestStream stream(u"a (b c ; d e) f; g h");
  EXPECT_TRUE(stream.ConsumeTokens(u"a "));

  TestBoundary boundary(stream, CssTokenType::kSemicolon);

  {
    stream.EnsureLookahead();
    TestRestoringBlockGuard guard(stream);
    // The outer boundary should not apply here, hence we should be able
    // to consume the inner CssTokenType::kSemicolon.
    EXPECT_TRUE(stream.ConsumeTokens(u"b c ; d"));

    // We didn't consume everything in the block, so we should restore
    // `guard` goes out of scope.
  }

  EXPECT_EQ(CssTokenType::kLeftParenthesis, stream.Peek().type);
  // Skip past the block.
  {
    TestBlockGuard block_guard(stream);
  }
  EXPECT_TRUE(stream.ConsumeTokens(u" f"));

  // We're at the outer CssTokenType::kSemicolon, which is considered to be
  // AtEnd due to the boundary.
  EXPECT_TRUE(stream.AtEnd());
}

}  // namespace

}  // namespace mitto
