// Copyright 2014 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of CssTokenizer and CssToken, which are Blink's of CSSTokenizer and
// CSSParserToken. Left out: SerializeDoubles, as nothing writes a token back,
// and what tells an 8-bit string from a 16-bit one.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_tokenizer_test.cc
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_token_test.cc

#include "mitto/css/css_tokenizer.h"

#include <stddef.h>

#include <string>
#include <string_view>

#include "base/strings/utf_string_conversion_utils.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// This let's us see the line numbers of failing tests
#define TEST_TOKENS(string, ...)    \
  {                                 \
    const std::u16string s(string); \
    SCOPED_TRACE(s);                \
    TestTokens(s, __VA_ARGS__);     \
  }

void CompareTokens(const CssToken& expected, const CssToken& actual) {
  ASSERT_EQ(expected.type, actual.type);
  switch (expected.type) {
    case CssTokenType::kDelimiter:
      ASSERT_EQ(expected.delimiter, actual.delimiter);
      break;
    case CssTokenType::kIdent:
    case CssTokenType::kAtKeyword:
    case CssTokenType::kFunction:
    case CssTokenType::kString:
    case CssTokenType::kUrl:
      ASSERT_EQ(expected.value, actual.value);
      break;
    case CssTokenType::kDimension:
      ASSERT_EQ(expected.value, actual.value);
      ASSERT_EQ(expected.numeric_value_type, actual.numeric_value_type);
      ASSERT_DOUBLE_EQ(expected.numeric_value, actual.numeric_value);
      break;
    case CssTokenType::kNumber:
      ASSERT_EQ(expected.numeric_sign, actual.numeric_sign);
      [[fallthrough]];
    case CssTokenType::kPercentage:
      ASSERT_EQ(expected.numeric_value_type, actual.numeric_value_type);
      ASSERT_DOUBLE_EQ(expected.numeric_value, actual.numeric_value);
      break;
    case CssTokenType::kUnicodeRange:
      ASSERT_EQ(expected.unicode_range_start, actual.unicode_range_start);
      ASSERT_EQ(expected.unicode_range_end, actual.unicode_range_end);
      break;
    case CssTokenType::kHash:
      ASSERT_EQ(expected.value, actual.value);
      ASSERT_EQ(expected.hash_type, actual.hash_type);
      break;
    default:
      break;
  }
}

void TestTokens(std::u16string_view string,
                const CssToken& token1,
                const CssToken& token2 = CssToken(),
                const CssToken& token3 = CssToken(),
                bool unicode_ranges_allowed = false) {
  CssTokenStream stream(string);
  CssTokenStream::EnableUnicodeRanges enable(stream, unicode_ranges_allowed);
  CompareTokens(token1, stream.Peek());
  if (!stream.AtEnd()) {
    stream.ConsumeRaw();
    CompareTokens(token2, stream.Peek());
    if (!stream.AtEnd()) {
      stream.ConsumeRaw();
      CompareTokens(token3, stream.Peek());
    }
  }
}

void TestUnicodeRangeTokens(std::u16string_view string,
                            const CssToken& token1,
                            const CssToken& token2 = CssToken(),
                            const CssToken& token3 = CssToken()) {
  TEST_TOKENS(string, token1, token2, token3, true);
}

CssToken Token(CssTokenType type, std::u16string_view value = {}) {
  CssToken token;
  token.type = type;
  token.value = value;
  return token;
}

CssToken Ident(std::u16string_view string) {
  return Token(CssTokenType::kIdent, string);
}
CssToken AtKeyword(std::u16string_view string) {
  return Token(CssTokenType::kAtKeyword, string);
}
CssToken GetString(std::u16string_view string) {
  return Token(CssTokenType::kString, string);
}
CssToken Func(std::u16string_view string) {
  return Token(CssTokenType::kFunction, string);
}
CssToken Url(std::u16string_view string) {
  return Token(CssTokenType::kUrl, string);
}
CssToken GetHash(std::u16string_view string, CssHashType type) {
  CssToken token = Token(CssTokenType::kHash, string);
  token.hash_type = type;
  return token;
}
CssToken Delim(char16_t c) {
  CssToken token = Token(CssTokenType::kDelimiter);
  token.delimiter = c;
  return token;
}

CssToken UnicodeRng(char32_t start, char32_t end) {
  CssToken token = Token(CssTokenType::kUnicodeRange);
  token.unicode_range_start = start;
  token.unicode_range_end = end;
  return token;
}

CssToken Number(CssNumericValueType type, double value, CssNumericSign sign) {
  CssToken token = Token(CssTokenType::kNumber);
  token.numeric_value = value;
  token.numeric_value_type = type;
  token.numeric_sign = sign;
  token.unit = CssUnit::kNumber;
  return token;
}

CssToken Dimension(CssNumericValueType type,
                   double value,
                   std::u16string_view string) {
  CssToken token = Number(type, value, CssNumericSign::kNoSign);
  token.type = CssTokenType::kDimension;
  token.value = string;
  token.unit = CssUnitFromName(string);
  return token;
}

CssToken Percentage(CssNumericValueType type, double value) {
  CssToken token = Number(type, value, CssNumericSign::kNoSign);
  token.type = CssTokenType::kPercentage;
  token.unit = CssUnit::kPercentage;
  return token;
}

#define DEFINE_TOKEN(name, type) \
  CssToken name() {              \
    return Token(type);          \
  }

DEFINE_TOKEN(Whitespace, CssTokenType::kWhitespace)
DEFINE_TOKEN(Colon, CssTokenType::kColon)
DEFINE_TOKEN(Semicolon, CssTokenType::kSemicolon)
DEFINE_TOKEN(Comma, CssTokenType::kComma)
DEFINE_TOKEN(IncludeMatch, CssTokenType::kIncludeMatch)
DEFINE_TOKEN(DashMatch, CssTokenType::kDashMatch)
DEFINE_TOKEN(PrefixMatch, CssTokenType::kPrefixMatch)
DEFINE_TOKEN(SuffixMatch, CssTokenType::kSuffixMatch)
DEFINE_TOKEN(SubstringMatch, CssTokenType::kSubstringMatch)
DEFINE_TOKEN(Column, CssTokenType::kColumn)
DEFINE_TOKEN(Cdo, CssTokenType::kCdo)
DEFINE_TOKEN(Cdc, CssTokenType::kCdc)
DEFINE_TOKEN(LeftParenthesis, CssTokenType::kLeftParenthesis)
DEFINE_TOKEN(RightParenthesis, CssTokenType::kRightParenthesis)
DEFINE_TOKEN(LeftBracket, CssTokenType::kLeftBracket)
DEFINE_TOKEN(RightBracket, CssTokenType::kRightBracket)
DEFINE_TOKEN(LeftBrace, CssTokenType::kLeftBrace)
DEFINE_TOKEN(RightBrace, CssTokenType::kRightBrace)
DEFINE_TOKEN(BadString, CssTokenType::kBadString)
DEFINE_TOKEN(BadUrl, CssTokenType::kBadUrl)

#undef DEFINE_TOKEN

std::u16string FromUChar32(char32_t c) {
  if (c <= 0xFFFF) {
    // A surrogate stays the one code unit it is.
    return std::u16string(1, static_cast<char16_t>(c));
  }
  std::u16string text;
  base::WriteUnicodeCharacter(static_cast<int32_t>(c), &text);
  return text;
}

// A literal's text with the NULs in it.
template <size_t size>
std::u16string WithNuls(const char16_t (&literal)[size]) {
  return std::u16string(literal, size - 1);
}

TEST(CssTokenTest, IdentTokenEquality) {
  EXPECT_EQ(Ident(u"foo"), Ident(u"foo"));
  EXPECT_NE(Ident(u"bar"), Ident(u"foo"));
}

TEST(CssTokenTest, DimensionTokenEquality) {
  const auto dimension = [](double value, std::u16string_view unit) {
    return Dimension(CssNumericValueType::kNumber, value, unit);
  };
  EXPECT_EQ(dimension(1, u"em"), dimension(1, u"em"));
  EXPECT_NE(dimension(1, u"em"), dimension(1, u"rem"));
  EXPECT_NE(dimension(2, u"em"), dimension(1, u"em"));
}

// Not a test of Blink's, whose tokens compare equal here.
TEST(CssTokenizerTest, AtKeywordsCompareByName) {
  EXPECT_TRUE(AtKeyword(u"media") == AtKeyword(u"media"));
  EXPECT_FALSE(AtKeyword(u"media") == AtKeyword(u"import"));
}

TEST(CssTokenizerTest, SingleCharacterTokens) {
  TEST_TOKENS(u"(", LeftParenthesis());
  TEST_TOKENS(u")", RightParenthesis());
  TEST_TOKENS(u"[", LeftBracket());
  TEST_TOKENS(u"]", RightBracket());
  TEST_TOKENS(u",", Comma());
  TEST_TOKENS(u":", Colon());
  TEST_TOKENS(u";", Semicolon());
  TEST_TOKENS(u")[", RightParenthesis(), LeftBracket());
  TEST_TOKENS(u"[)", LeftBracket(), RightParenthesis());
  TEST_TOKENS(u"{}", LeftBrace(), RightBrace());
  TEST_TOKENS(u",,", Comma(), Comma());
}

TEST(CssTokenizerTest, MultipleCharacterTokens) {
  TEST_TOKENS(u"~=", IncludeMatch());
  TEST_TOKENS(u"|=", DashMatch());
  TEST_TOKENS(u"^=", PrefixMatch());
  TEST_TOKENS(u"$=", SuffixMatch());
  TEST_TOKENS(u"*=", SubstringMatch());
  TEST_TOKENS(u"||", Column());
  TEST_TOKENS(u"|||", Column(), Delim(u'|'));
  TEST_TOKENS(u"<!--", Cdo());
  TEST_TOKENS(u"<!---", Cdo(), Delim(u'-'));
  TEST_TOKENS(u"-->", Cdc());
}

TEST(CssTokenizerTest, DelimiterToken) {
  TEST_TOKENS(u"^", Delim(u'^'));
  TEST_TOKENS(u"*", Delim(u'*'));
  TEST_TOKENS(u"%", Delim(u'%'));
  TEST_TOKENS(u"~", Delim(u'~'));
  TEST_TOKENS(u"|", Delim(u'|'));
  TEST_TOKENS(u"&", Delim(u'&'));
  TEST_TOKENS(u"\x7f", Delim(u'\x7f'));
  TEST_TOKENS(u"\1", Delim(u'\x1'));
  TEST_TOKENS(u"~-", Delim(u'~'), Delim(u'-'));
  TEST_TOKENS(u"^|", Delim(u'^'), Delim(u'|'));
  TEST_TOKENS(u"$~", Delim(u'$'), Delim(u'~'));
  TEST_TOKENS(u"*^", Delim(u'*'), Delim(u'^'));
}

TEST(CssTokenizerTest, WhitespaceTokens) {
  TEST_TOKENS(u"   ", Whitespace());
  TEST_TOKENS(u"\n\rS", Whitespace(), Ident(u"S"));
  TEST_TOKENS(u"   *", Whitespace(), Delim(u'*'));
  TEST_TOKENS(
      u"\r\n\f\t2", Whitespace(),
      Number(CssNumericValueType::kInteger, 2, CssNumericSign::kNoSign));
}

TEST(CssTokenizerTest, Escapes) {
  TEST_TOKENS(u"hel\\6Co", Ident(u"hello"));
  TEST_TOKENS(u"\\26 B", Ident(u"&B"));
  TEST_TOKENS(u"'hel\\6c o'", GetString(u"hello"));
  TEST_TOKENS(u"'spac\\65\r\ns'", GetString(u"spaces"));
  TEST_TOKENS(u"spac\\65\r\ns", Ident(u"spaces"));
  TEST_TOKENS(u"spac\\65\n\rs", Ident(u"space"), Whitespace(), Ident(u"s"));
  TEST_TOKENS(u"sp\\61\tc\\65\fs", Ident(u"spaces"));
  TEST_TOKENS(u"hel\\6c  o", Ident(u"hell"), Whitespace(), Ident(u"o"));
  TEST_TOKENS(u"test\\\n", Ident(u"test"), Delim(u'\\'), Whitespace());
  TEST_TOKENS(u"test\\D799", Ident(u"test" + FromUChar32(0xD799)));
  TEST_TOKENS(u"\\E000", Ident(FromUChar32(0xE000)));
  TEST_TOKENS(u"te\\s\\t", Ident(u"test"));
  TEST_TOKENS(u"spaces\\ in\\\tident", Ident(u"spaces in\tident"));
  TEST_TOKENS(u"\\.\\,\\:\\!", Ident(u".,:!"));
  TEST_TOKENS(u"\\\r", Delim(u'\\'), Whitespace());
  TEST_TOKENS(u"\\\f", Delim(u'\\'), Whitespace());
  TEST_TOKENS(u"\\\r\n", Delim(u'\\'), Whitespace());
  const std::u16string replacement = FromUChar32(0xFFFD);
  TEST_TOKENS(WithNuls(u"null\\\0"), Ident(u"null" + replacement));
  TEST_TOKENS(WithNuls(u"null\\\0\0"),
              Ident(u"null" + replacement + replacement));
  TEST_TOKENS(u"null\\0", Ident(u"null" + replacement));
  TEST_TOKENS(u"null\\0000", Ident(u"null" + replacement));
  TEST_TOKENS(u"large\\110000", Ident(u"large" + replacement));
  TEST_TOKENS(u"large\\23456a", Ident(u"large" + replacement));
  TEST_TOKENS(u"surrogate\\D800", Ident(u"surrogate" + replacement));
  TEST_TOKENS(u"surrogate\\0DABC", Ident(u"surrogate" + replacement));
  TEST_TOKENS(u"\\00DFFFsurrogate", Ident(replacement + u"surrogate"));
  TEST_TOKENS(u"\\10fFfF", Ident(FromUChar32(0x10ffff)));
  TEST_TOKENS(u"\\10fFfF0", Ident(FromUChar32(0x10ffff) + u"0"));
  TEST_TOKENS(u"\\10000000", Ident(FromUChar32(0x100000) + u"00"));
  TEST_TOKENS(u"eof\\", Ident(u"eof" + replacement));

  // Long names with escapes.
  std::u16string long_escaped;
  std::u16string long_expected;
  for (int i = 0; i < 400; ++i) {
    long_escaped += u"segment\\:";
    long_expected += u"segment:";
  }
  TEST_TOKENS(long_escaped, Ident(long_expected));
  std::u16string huge_escaped;
  std::u16string huge_expected;
  for (int i = 0; i < 2000; ++i) {
    huge_escaped += u"abcdefghijklmnop\\.";
    huge_expected += u"abcdefghijklmnop.";
  }
  TEST_TOKENS(huge_escaped, Ident(huge_expected));
  // Many escaped names in one stream.
  {
    std::u16string many;
    for (int i = 0; i < 3000; ++i) {
      many += u".w-\\[24px\\] ";
    }
    CssTokenStream stream(many);
    int count = 0;
    while (!stream.AtEnd()) {
      const CssToken& token = stream.ConsumeRaw();
      if (token.type == CssTokenType::kIdent) {
        EXPECT_EQ(token.value, u"w-[24px]");
        ++count;
      }
    }
    EXPECT_EQ(count, 3000);
  }
  // Escapes right at the boundaries of 16-character blocks (the name
  // scanner works in blocks of 16 where SIMD is available).
  TEST_TOKENS(u"abcdefghijklmnop\\:x", Ident(u"abcdefghijklmnop:x"));
  TEST_TOKENS(u"abcdefghijklmno\\:x", Ident(u"abcdefghijklmno:x"));
  TEST_TOKENS(u"abcdefghijklmnopq\\:x", Ident(u"abcdefghijklmnopq:x"));
  TEST_TOKENS(u"\\:abcdefghijklmnopqrstuvwxyz",
              Ident(u":abcdefghijklmnopqrstuvwxyz"));
  // Latin-1 and non-Latin-1 characters mixed with escapes.
  TEST_TOKENS(u"caf\u00e9\\:x", Ident(u"caf\u00e9:x"));
  TEST_TOKENS(u"na\\:\u00efve", Ident(u"na:\u00efve"));
  TEST_TOKENS(u"a\\:\u2026b", Ident(u"a:\u2026b"));
  TEST_TOKENS(u"a\\:\U0001F600b", Ident(u"a:\U0001F600b"));
  TEST_TOKENS(u"\u2026\\:a", Ident(u"\u2026:a"));
  TEST_TOKENS(u"a\\e9 b", Ident(u"a\u00e9b"));
  TEST_TOKENS(u"a\\2026 b", Ident(u"a\u2026b"));
  TEST_TOKENS(u"a\\:\\", Ident(u"a:" + replacement));
  TEST_TOKENS(u"a\\:\\\n", Ident(u"a:"), Delim(u'\\'), Whitespace());
  TEST_TOKENS(WithNuls(u"a\\:\0b"), Ident(u"a:" + replacement + u"b"));
  TEST_TOKENS(WithNuls(u"a\\:b\\\0"), Ident(u"a:b" + replacement));
}

TEST(CssTokenizerTest, IdentToken) {
  TEST_TOKENS(u"simple-ident", Ident(u"simple-ident"));
  TEST_TOKENS(u"testing123", Ident(u"testing123"));
  TEST_TOKENS(u"hello!", Ident(u"hello"), Delim(u'!'));
  TEST_TOKENS(u"world\5", Ident(u"world"), Delim(u'\5'));
  TEST_TOKENS(u"_under score", Ident(u"_under"), Whitespace(), Ident(u"score"));
  TEST_TOKENS(u"-_underscore", Ident(u"-_underscore"));
  TEST_TOKENS(u"-text", Ident(u"-text"));
  TEST_TOKENS(u"-\\6d", Ident(u"-m"));
  TEST_TOKENS(u"--abc", Ident(u"--abc"));
  TEST_TOKENS(u"--", Ident(u"--"));
  TEST_TOKENS(u"--11", Ident(u"--11"));
  TEST_TOKENS(u"---", Ident(u"---"));
  TEST_TOKENS(FromUChar32(0x2003), Ident(FromUChar32(0x2003)));  // em-space
  TEST_TOKENS(FromUChar32(0xA0),
              Ident(FromUChar32(0xA0)));  // non-breaking space
  TEST_TOKENS(FromUChar32(0x1234), Ident(FromUChar32(0x1234)));
  TEST_TOKENS(FromUChar32(0x12345), Ident(FromUChar32(0x12345)));
  TEST_TOKENS(WithNuls(u"\0"), Ident(FromUChar32(0xFFFD)));
  TEST_TOKENS(WithNuls(u"-\0"), Ident(u"-" + FromUChar32(0xFFFD)));
  TEST_TOKENS(WithNuls(u"ab\0c"), Ident(u"ab" + FromUChar32(0xFFFD) + u"c"));
  TEST_TOKENS(WithNuls(u"ab\0c"), Ident(u"ab" + FromUChar32(0xFFFD) + u"c"));
  // Lone surrogates are replaced with U+FFFD per CSS input preprocessing.
  TEST_TOKENS(FromUChar32(0xD800), Ident(FromUChar32(0xFFFD)));
  TEST_TOKENS(u"foo" + FromUChar32(0xD800),
              Ident(u"foo" + FromUChar32(0xFFFD)));
  TEST_TOKENS(FromUChar32(0xD800) + u"foo",
              Ident(FromUChar32(0xFFFD) + u"foo"));
  TEST_TOKENS(u"f" + FromUChar32(0xD800) + u"oo",
              Ident(u"f" + FromUChar32(0xFFFD) + u"oo"));
  TEST_TOKENS(FromUChar32(0xDBFF), Ident(FromUChar32(0xFFFD)));
  TEST_TOKENS(FromUChar32(0xDC00), Ident(FromUChar32(0xFFFD)));
  TEST_TOKENS(FromUChar32(0xDFFF), Ident(FromUChar32(0xFFFD)));
  // Valid surrogate pairs (supplementary characters) are preserved.
  TEST_TOKENS(FromUChar32(0x10000), Ident(FromUChar32(0x10000)));
  TEST_TOKENS(FromUChar32(0x1F600), Ident(FromUChar32(0x1F600)));  // 😀
  TEST_TOKENS(u"foo" + FromUChar32(0x1F600),
              Ident(u"foo" + FromUChar32(0x1F600)));
  TEST_TOKENS(FromUChar32(0x1F600) + u"foo",
              Ident(FromUChar32(0x1F600) + u"foo"));
  TEST_TOKENS(FromUChar32(0x10FFFF), Ident(FromUChar32(0x10FFFF)));
  // Long identifiers (>16 chars) with lone surrogates.
  TEST_TOKENS(u"abcdefghijklmnopqr" + FromUChar32(0xD800),
              Ident(u"abcdefghijklmnopqr" + FromUChar32(0xFFFD)));
  TEST_TOKENS(u"abcdefghijklmnopqr" + FromUChar32(0xDC00),
              Ident(u"abcdefghijklmnopqr" + FromUChar32(0xFFFD)));
  TEST_TOKENS(u"abcdefghijklmnopqr" + FromUChar32(0xD800) + u"suffix",
              Ident(u"abcdefghijklmnopqr" + FromUChar32(0xFFFD) + u"suffix"));
  // Long identifiers with valid surrogate pairs.
  TEST_TOKENS(u"abcdefghijklmnopqr" + FromUChar32(0x1F600),
              Ident(u"abcdefghijklmnopqr" + FromUChar32(0x1F600)));
  TEST_TOKENS(u"abcdefghijklmnopqr" + FromUChar32(0x1F600) + u"suffix",
              Ident(u"abcdefghijklmnopqr" + FromUChar32(0x1F600) + u"suffix"));
}

TEST(CssTokenizerTest, FunctionToken) {
  TEST_TOKENS(u"scale(2)", Func(u"scale"),
              Number(CssNumericValueType::kInteger, 2, CssNumericSign::kNoSign),
              RightParenthesis());
  TEST_TOKENS(u"foo-bar\\ baz(", Func(u"foo-bar baz"));
  TEST_TOKENS(u"fun\\(ction(", Func(u"fun(ction"));
  TEST_TOKENS(u"-foo(", Func(u"-foo"));
  TEST_TOKENS(u"url(\"foo.gif\"", Func(u"url"), GetString(u"foo.gif"));
  TEST_TOKENS(u"foo(  \'bar.gif\'", Func(u"foo"), Whitespace(),
              GetString(u"bar.gif"));
  // To simplify implementation we drop the whitespace in
  // function(url),whitespace,string()
  TEST_TOKENS(u"url(  \'bar.gif\'", Func(u"url"), GetString(u"bar.gif"));
}

TEST(CssTokenizerTest, AtKeywordToken) {
  TEST_TOKENS(u"@at-keyword", AtKeyword(u"at-keyword"));
  TEST_TOKENS(u"@testing123", AtKeyword(u"testing123"));
  TEST_TOKENS(u"@hello!", AtKeyword(u"hello"), Delim(u'!'));
  TEST_TOKENS(u"@-text", AtKeyword(u"-text"));
  TEST_TOKENS(u"@--abc", AtKeyword(u"--abc"));
  TEST_TOKENS(u"@--", AtKeyword(u"--"));
  TEST_TOKENS(u"@--11", AtKeyword(u"--11"));
  TEST_TOKENS(u"@---", AtKeyword(u"---"));
  TEST_TOKENS(u"@\\ ", AtKeyword(u" "));
  TEST_TOKENS(u"@-\\ ", AtKeyword(u"- "));
  TEST_TOKENS(WithNuls(u"@-\0"), AtKeyword(u"-" + FromUChar32(0xFFFD)));
  TEST_TOKENS(u"@@", Delim(u'@'), Delim(u'@'));
  TEST_TOKENS(
      u"@2", Delim(u'@'),
      Number(CssNumericValueType::kInteger, 2, CssNumericSign::kNoSign));
  TEST_TOKENS(
      u"@-1", Delim(u'@'),
      Number(CssNumericValueType::kInteger, -1, CssNumericSign::kMinus));
}

TEST(CssTokenizerTest, UrlToken) {
  TEST_TOKENS(u"url(foo.gif)", Url(u"foo.gif"));
  TEST_TOKENS(u"urL(https://example.com/cats.png)",
              Url(u"https://example.com/cats.png"));
  TEST_TOKENS(u"uRl(what-a.crazy^URL~this\\ is!)",
              Url(u"what-a.crazy^URL~this is!"));
  TEST_TOKENS(u"uRL(123#test)", Url(u"123#test"));
  TEST_TOKENS(u"Url(escapes\\ \\\"\\'\\)\\()", Url(u"escapes \"')("));
  TEST_TOKENS(u"UrL(   whitespace   )", Url(u"whitespace"));
  TEST_TOKENS(u"URl( whitespace-eof ", Url(u"whitespace-eof"));
  TEST_TOKENS(u"URL(eof", Url(u"eof"));
  TEST_TOKENS(u"url(not/*a*/comment)", Url(u"not/*a*/comment"));
  TEST_TOKENS(u"urL()", Url(u""));
  TEST_TOKENS(u"uRl(white space),", BadUrl(), Comma());
  TEST_TOKENS(u"Url(b(ad),", BadUrl(), Comma());
  TEST_TOKENS(u"uRl(ba'd):", BadUrl(), Colon());
  TEST_TOKENS(u"urL(b\"ad):", BadUrl(), Colon());
  TEST_TOKENS(u"uRl(b\"ad):", BadUrl(), Colon());
  TEST_TOKENS(u"Url(b\\\rad):", BadUrl(), Colon());
  TEST_TOKENS(u"url(b\\\nad):", BadUrl(), Colon());
  TEST_TOKENS(u"url(/*'bad')*/", BadUrl(), Delim(u'*'), Delim(u'/'));
  TEST_TOKENS(u"url(ba'd\\\\))", BadUrl(), RightParenthesis());
}

TEST(CssTokenizerTest, StringToken) {
  TEST_TOKENS(u"'text'", GetString(u"text"));
  TEST_TOKENS(u"\"text\"", GetString(u"text"));
  TEST_TOKENS(u"'testing, 123!'", GetString(u"testing, 123!"));
  TEST_TOKENS(u"'es\\'ca\\\"pe'", GetString(u"es'ca\"pe"));
  TEST_TOKENS(u"'\"quotes\"'", GetString(u"\"quotes\""));
  TEST_TOKENS(u"\"'quotes'\"", GetString(u"'quotes'"));
  TEST_TOKENS(u"\"mismatch'", GetString(u"mismatch'"));
  TEST_TOKENS(u"'text\5\t\13'", GetString(u"text\5\t\13"));
  TEST_TOKENS(u"\"end on eof", GetString(u"end on eof"));
  TEST_TOKENS(u"'esca\\\nped'", GetString(u"escaped"));
  TEST_TOKENS(u"\"esc\\\faped\"", GetString(u"escaped"));
  TEST_TOKENS(u"'new\\\rline'", GetString(u"newline"));
  TEST_TOKENS(u"\"new\\\r\nline\"", GetString(u"newline"));
  TEST_TOKENS(u"'bad\nstring", BadString(), Whitespace(), Ident(u"string"));
  TEST_TOKENS(u"'bad\rstring", BadString(), Whitespace(), Ident(u"string"));
  TEST_TOKENS(u"'bad\r\nstring", BadString(), Whitespace(), Ident(u"string"));
  TEST_TOKENS(u"'bad\fstring", BadString(), Whitespace(), Ident(u"string"));
  TEST_TOKENS(WithNuls(u"'\0'"), GetString(FromUChar32(0xFFFD)));
  TEST_TOKENS(WithNuls(u"'hel\0lo'"),
              GetString(u"hel" + FromUChar32(0xFFFD) + u"lo"));
  TEST_TOKENS(WithNuls(u"'h\\65l\0lo'"),
              GetString(u"hel" + FromUChar32(0xFFFD) + u"lo"));
}

TEST(CssTokenizerTest, HashToken) {
  TEST_TOKENS(u"#id-selector", GetHash(u"id-selector", CssHashType::kId));
  TEST_TOKENS(u"#FF7700", GetHash(u"FF7700", CssHashType::kId));
  TEST_TOKENS(u"#3377FF", GetHash(u"3377FF", CssHashType::kUnrestricted));
  TEST_TOKENS(u"#\\ ", GetHash(u" ", CssHashType::kId));
  TEST_TOKENS(WithNuls(u"#\0"), GetHash(FromUChar32(0xFFFD), CssHashType::kId));
  TEST_TOKENS(WithNuls(u"#-\0"),
              GetHash(u"-" + FromUChar32(0xFFFD), CssHashType::kId));
  TEST_TOKENS(u"# ", Delim(u'#'), Whitespace());
  TEST_TOKENS(u"#\\\n", Delim(u'#'), Delim(u'\\'), Whitespace());
  TEST_TOKENS(u"#\\\r\n", Delim(u'#'), Delim(u'\\'), Whitespace());
  TEST_TOKENS(u"#!", Delim(u'#'), Delim(u'!'));
}

TEST(CssTokenizerTest, NumberToken) {
  TEST_TOKENS(u"10", Number(CssNumericValueType::kInteger, 10,
                            CssNumericSign::kNoSign));
  TEST_TOKENS(u"12.0", Number(CssNumericValueType::kNumber, 12,
                              CssNumericSign::kNoSign));
  TEST_TOKENS(u"+45.6", Number(CssNumericValueType::kNumber, 45.6,
                               CssNumericSign::kPlus));
  TEST_TOKENS(
      u"-7", Number(CssNumericValueType::kInteger, -7, CssNumericSign::kMinus));
  TEST_TOKENS(u"010", Number(CssNumericValueType::kInteger, 10,
                             CssNumericSign::kNoSign));
  TEST_TOKENS(u"10e0", Number(CssNumericValueType::kNumber, 10,
                              CssNumericSign::kNoSign));
  TEST_TOKENS(u"12e3", Number(CssNumericValueType::kNumber, 12000,
                              CssNumericSign::kNoSign));
  TEST_TOKENS(u"3e+1", Number(CssNumericValueType::kNumber, 30,
                              CssNumericSign::kNoSign));
  TEST_TOKENS(u"12E-1", Number(CssNumericValueType::kNumber, 1.2,
                               CssNumericSign::kNoSign));
  TEST_TOKENS(u".7", Number(CssNumericValueType::kNumber, 0.7,
                            CssNumericSign::kNoSign));
  TEST_TOKENS(u"-.3", Number(CssNumericValueType::kNumber, -0.3,
                             CssNumericSign::kMinus));
  TEST_TOKENS(u"+637.54e-2", Number(CssNumericValueType::kNumber, 6.3754,
                                    CssNumericSign::kPlus));
  TEST_TOKENS(u"-12.34E+2", Number(CssNumericValueType::kNumber, -1234,
                                   CssNumericSign::kMinus));

  TEST_TOKENS(
      u"+ 5", Delim(u'+'), Whitespace(),
      Number(CssNumericValueType::kInteger, 5, CssNumericSign::kNoSign));
  TEST_TOKENS(u"-+12", Delim(u'-'),
              Number(CssNumericValueType::kInteger, 12, CssNumericSign::kPlus));
  TEST_TOKENS(
      u"+-21", Delim(u'+'),
      Number(CssNumericValueType::kInteger, -21, CssNumericSign::kMinus));
  TEST_TOKENS(u"++22", Delim(u'+'),
              Number(CssNumericValueType::kInteger, 22, CssNumericSign::kPlus));
  TEST_TOKENS(
      u"13.",
      Number(CssNumericValueType::kInteger, 13, CssNumericSign::kNoSign),
      Delim(u'.'));
  TEST_TOKENS(u"1.e2",
              Number(CssNumericValueType::kInteger, 1, CssNumericSign::kNoSign),
              Delim(u'.'), Ident(u"e2"));
  TEST_TOKENS(
      u"2e3.5",
      Number(CssNumericValueType::kNumber, 2000, CssNumericSign::kNoSign),
      Number(CssNumericValueType::kNumber, 0.5, CssNumericSign::kNoSign));
  TEST_TOKENS(
      u"2e3.",
      Number(CssNumericValueType::kNumber, 2000, CssNumericSign::kNoSign),
      Delim(u'.'));
  TEST_TOKENS(
      u"1000000000000000000000000",
      Number(CssNumericValueType::kInteger, 1e24, CssNumericSign::kNoSign));
}

TEST(CssTokenizerTest, DimensionToken) {
  TEST_TOKENS(u"10px", Dimension(CssNumericValueType::kInteger, 10, u"px"));
  TEST_TOKENS(u"12.0em", Dimension(CssNumericValueType::kNumber, 12, u"em"));
  TEST_TOKENS(u"-12.0em", Dimension(CssNumericValueType::kNumber, -12, u"em"));
  TEST_TOKENS(u"+45.6__qem",
              Dimension(CssNumericValueType::kNumber, 45.6, u"__qem"));
  TEST_TOKENS(u"5e", Dimension(CssNumericValueType::kInteger, 5, u"e"));
  TEST_TOKENS(u"5px-2px",
              Dimension(CssNumericValueType::kInteger, 5, u"px-2px"));
  TEST_TOKENS(u"5e-", Dimension(CssNumericValueType::kInteger, 5, u"e-"));
  TEST_TOKENS(u"5\\ ", Dimension(CssNumericValueType::kInteger, 5, u" "));
  TEST_TOKENS(u"40\\70\\78",
              Dimension(CssNumericValueType::kInteger, 40, u"px"));
  TEST_TOKENS(u"4e3e2", Dimension(CssNumericValueType::kNumber, 4000, u"e2"));
  TEST_TOKENS(u"0x10px", Dimension(CssNumericValueType::kInteger, 0, u"x10px"));
  TEST_TOKENS(u"4unit ", Dimension(CssNumericValueType::kInteger, 4, u"unit"),
              Whitespace());
  TEST_TOKENS(WithNuls(u"1-\0"), Dimension(CssNumericValueType::kInteger, 1,
                                           u"-" + FromUChar32(0xFFFD)));
  TEST_TOKENS(u"5e+", Dimension(CssNumericValueType::kInteger, 5, u"e"),
              Delim(u'+'));
  TEST_TOKENS(
      u"2e.5", Dimension(CssNumericValueType::kInteger, 2, u"e"),
      Number(CssNumericValueType::kNumber, 0.5, CssNumericSign::kNoSign));
  TEST_TOKENS(u"2e+.5", Dimension(CssNumericValueType::kInteger, 2, u"e"),
              Number(CssNumericValueType::kNumber, 0.5, CssNumericSign::kPlus));
}

TEST(CssTokenizerTest, PercentageToken) {
  TEST_TOKENS(u"10%", Percentage(CssNumericValueType::kInteger, 10));
  TEST_TOKENS(u"+12.0%", Percentage(CssNumericValueType::kNumber, 12));
  TEST_TOKENS(u"-48.99%", Percentage(CssNumericValueType::kNumber, -48.99));
  TEST_TOKENS(u"6e-1%", Percentage(CssNumericValueType::kNumber, 0.6));
  TEST_TOKENS(u"5%%", Percentage(CssNumericValueType::kInteger, 5),
              Delim(u'%'));
}

TEST(CssTokenizerTest, UnicodeRangeToken) {
  TestUnicodeRangeTokens(u"u+012345-123456", UnicodeRng(0x012345, 0x123456));
  TestUnicodeRangeTokens(u"U+1234-2345", UnicodeRng(0x1234, 0x2345));
  TestUnicodeRangeTokens(u"u+222-111", UnicodeRng(0x222, 0x111));
  TestUnicodeRangeTokens(u"U+CafE-d00D", UnicodeRng(0xcafe, 0xd00d));
  TestUnicodeRangeTokens(u"U+2??", UnicodeRng(0x200, 0x2ff));
  TestUnicodeRangeTokens(u"U+ab12??", UnicodeRng(0xab1200, 0xab12ff));
  TestUnicodeRangeTokens(u"u+??????", UnicodeRng(0x000000, 0xffffff));
  TestUnicodeRangeTokens(u"u+??", UnicodeRng(0x00, 0xff));

  TestUnicodeRangeTokens(
      u"u+222+111", UnicodeRng(0x222, 0x222),
      Number(CssNumericValueType::kInteger, 111, CssNumericSign::kPlus));
  TestUnicodeRangeTokens(
      u"u+12345678", UnicodeRng(0x123456, 0x123456),
      Number(CssNumericValueType::kInteger, 78, CssNumericSign::kNoSign));
  TestUnicodeRangeTokens(
      u"u+123-12345678", UnicodeRng(0x123, 0x123456),
      Number(CssNumericValueType::kInteger, 78, CssNumericSign::kNoSign));
  TestUnicodeRangeTokens(u"u+cake", UnicodeRng(0xca, 0xca), Ident(u"ke"));
  TestUnicodeRangeTokens(u"u+1234-gggg", UnicodeRng(0x1234, 0x1234),
                         Ident(u"-gggg"));
  TestUnicodeRangeTokens(u"U+ab12???", UnicodeRng(0xab1200, 0xab12ff),
                         Delim(u'?'));
  TestUnicodeRangeTokens(
      u"u+a1?-123", UnicodeRng(0xa10, 0xa1f),
      Number(CssNumericValueType::kInteger, -123, CssNumericSign::kMinus));
  TestUnicodeRangeTokens(
      u"u+1??4", UnicodeRng(0x100, 0x1ff),
      Number(CssNumericValueType::kInteger, 4, CssNumericSign::kNoSign));
  TEST_TOKENS(u"u+z", Ident(u"u"), Delim(u'+'), Ident(u"z"));
  TEST_TOKENS(u"u+", Ident(u"u"), Delim(u'+'));
  TEST_TOKENS(
      u"u+-543", Ident(u"u"), Delim(u'+'),
      Number(CssNumericValueType::kInteger, -543, CssNumericSign::kMinus));

  TEST_TOKENS(
      u"u+012345", Ident(u"u"),
      Number(CssNumericValueType::kInteger, 12345, CssNumericSign::kPlus));
  TEST_TOKENS(u"u+a", Ident(u"u"), Delim(u'+'), Ident(u"a"));
  TestUnicodeRangeTokens(u"u+a", UnicodeRng(0xa, 0xa));
}

TEST(CssTokenizerTest, CommentToken) {
  TEST_TOKENS(u"/*comment*/a", Ident(u"a"));
  TEST_TOKENS(u"/**\\2f**//", Delim(u'/'));
  TEST_TOKENS(u"/**y*a*y**/ ", Whitespace());
  TEST_TOKENS(u",/* \n :) \n */)", Comma(), RightParenthesis());
  TEST_TOKENS(u":/*/*/", Colon());
  TEST_TOKENS(u"/**/*", Delim(u'*'));
  TEST_TOKENS(u";/******", Semicolon());
}

#undef TEST_TOKENS

}  // namespace

}  // namespace mitto
