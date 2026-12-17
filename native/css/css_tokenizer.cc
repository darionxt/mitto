// Copyright 2014 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_tokenizer.h"

#include <stdint.h>

#include <algorithm>
#include <limits>
#include <utility>

#include "base/check_op.h"
#include "base/strings/string_number_conversions.h"

namespace mitto {

namespace {

// https://drafts.csswg.org/css-syntax/#non-printable-code-point
constexpr bool IsNonPrintableCodePoint(char32_t c) {
  return c <= 0x8 || c == 0xB || (c >= 0xE && c <= 0x1F) || c == 0x7F;
}

void ConsumeSingleWhitespaceIfNext(CssTokenizerInputStream& input) {
  // \r\n and HTML's spaces, since nothing preprocessed them.
  const char16_t next = input.PeekWithoutReplacement(0);
  if (next == '\r' && input.PeekWithoutReplacement(1) == '\n') {
    input.Advance(2);
  } else if (IsHtmlSpace(next)) {
    input.Advance();
  }
}

}  // namespace

double CssTokenizerInputStream::GetDouble(size_t length) const {
  std::string number;
  number.reserve(length);
  for (size_t i = 0; i < length; ++i) {
    number.push_back(static_cast<char>(input_[offset_ + i]));
  }
  double value = 0;
  // Too large a number gives an infinity, which the token clamps.
  base::StringToDouble(number, &value);
  return value;
}

// http://www.w3.org/TR/css3-syntax/#consume-a-name
std::u16string ConsumeCssName(CssTokenizerInputStream& input) {
  std::u16string result;
  while (true) {
    const char16_t cc = input.NextInputChar();
    if (IsNameCodePoint(cc)) {
      input.Advance();
      result.push_back(cc);
    } else if (TwoCharsAreValidEscape(cc, input.PeekWithoutReplacement(1))) {
      input.Advance();
      AppendCodePoint(ConsumeCssEscape(input), result);
    } else {
      return result;
    }
  }
}

// https://drafts.csswg.org/css-syntax/#consume-an-escaped-code-point
char32_t ConsumeCssEscape(CssTokenizerInputStream& input) {
  char16_t cc = input.NextInputChar();
  input.Advance();
  if (IsAsciiHexDigit(cc)) {
    size_t consumed_hex_digits = 1;
    uint32_t code_point = HexValue(cc);
    while (consumed_hex_digits < 6 &&
           IsAsciiHexDigit(input.PeekWithoutReplacement(0))) {
      cc = input.NextInputChar();
      input.Advance();
      code_point = code_point * 16 + HexValue(cc);
      ++consumed_hex_digits;
    }
    ConsumeSingleWhitespaceIfNext(input);
    if (code_point == 0 || (code_point >= 0xD800 && code_point <= 0xDFFF) ||
        code_point > 0x10FFFF) {
      return kCssReplacementCharacter;
    }
    return code_point;
  }
  if (cc == kCssEndOfFileMarker) {
    return kCssReplacementCharacter;
  }
  return cc;
}

// https://drafts.csswg.org/css-syntax/#would-start-an-identifier
bool NextCssCharsAreIdentifier(char16_t first,
                               const CssTokenizerInputStream& input) {
  const char16_t second = input.NextInputChar();
  if (IsNameStartCodePoint(first) || TwoCharsAreValidEscape(first, second)) {
    return true;
  }
  if (first == '-') {
    return IsNameStartCodePoint(second) || second == '-' ||
           TwoCharsAreValidEscape(second, input.PeekWithoutReplacement(1));
  }
  return false;
}

CssTokenizer::CssTokenizer(std::u16string_view input) : input_(input) {}

CssTokenizer::~CssTokenizer() = default;

CssToken CssTokenizer::TokenizeSingle() {
  CssToken token = NextToken();
  token.start = token_start_;
  token.end = input_.Offset();
  return token;
}

CssToken CssTokenizer::Restore(const CssToken& next, size_t offset) {
  if (next.block_type == CssBlockType::kBlockStart) {
    PopBlockStack();
  } else if (next.block_type == CssBlockType::kBlockEnd) {
    // Each kind of end comes right after its start.
    static_assert(static_cast<int>(CssTokenType::kLeftParenthesis) ==
                  static_cast<int>(CssTokenType::kRightParenthesis) - 1);
    static_assert(static_cast<int>(CssTokenType::kLeftBracket) ==
                  static_cast<int>(CssTokenType::kRightBracket) - 1);
    static_assert(static_cast<int>(CssTokenType::kLeftBrace) ==
                  static_cast<int>(CssTokenType::kRightBrace) - 1);
    block_stack_.push_back(
        static_cast<CssTokenType>(static_cast<int>(next.type) - 1));
  }
  input_.Restore(offset);
  return TokenizeSingle();
}

void CssTokenizer::PopBlockStack() {
  if (!block_stack_.empty()) {
    block_stack_.pop_back();
  }
}

CssToken CssTokenizer::Simple(CssTokenType type, CssBlockType block_type) {
  CssToken token;
  token.type = type;
  token.block_type = block_type;
  return token;
}

CssToken CssTokenizer::Delimiter(char32_t c) {
  CssToken token = Simple(CssTokenType::kDelimiter);
  token.delimiter = c;
  return token;
}

CssToken CssTokenizer::WithValue(CssTokenType type, std::u16string value) {
  CssToken token = Simple(type);
  token.value = std::move(value);
  return token;
}

char16_t CssTokenizer::Consume() {
  const char16_t current = input_.NextInputChar();
  input_.Advance();
  return current;
}

bool CssTokenizer::ConsumeIfNext(char16_t c) {
  if (input_.PeekWithoutReplacement(0) == c) {
    input_.Advance();
    return true;
  }
  return false;
}

CssToken CssTokenizer::BlockStart(CssTokenType type) {
  block_stack_.push_back(type);
  return Simple(type, CssBlockType::kBlockStart);
}

CssToken CssTokenizer::BlockEnd(CssTokenType type, CssTokenType start_type) {
  if (!block_stack_.empty() && block_stack_.back() == start_type) {
    block_stack_.pop_back();
    return Simple(type, CssBlockType::kBlockEnd);
  }
  return Simple(type);
}

CssToken CssTokenizer::NextToken() {
  while (true) {
    token_start_ = input_.Offset();
    const char16_t cc = Consume();
    switch (cc) {
      case 0:
        return Simple(CssTokenType::kEndOfFile);
      case '\t':
      case '\n':
      case '\f':
      case '\r':
      case ' ':
        input_.AdvanceUntilNonWhitespace();
        return Simple(CssTokenType::kWhitespace);
      case '\'':
      case '"':
        return ConsumeStringTokenUntil(cc);
      case '0':
      case '1':
      case '2':
      case '3':
      case '4':
      case '5':
      case '6':
      case '7':
      case '8':
      case '9':
        Reconsume();
        return ConsumeNumericToken();
      case '(':
        return BlockStart(CssTokenType::kLeftParenthesis);
      case ')':
        return BlockEnd(CssTokenType::kRightParenthesis,
                        CssTokenType::kLeftParenthesis);
      case '[':
        return BlockStart(CssTokenType::kLeftBracket);
      case ']':
        return BlockEnd(CssTokenType::kRightBracket,
                        CssTokenType::kLeftBracket);
      case '{':
        return BlockStart(CssTokenType::kLeftBrace);
      case '}':
        return BlockEnd(CssTokenType::kRightBrace, CssTokenType::kLeftBrace);
      case '+':
      case '.':
        if (NextCharsAreNumber(cc)) {
          Reconsume();
          return ConsumeNumericToken();
        }
        return Delimiter(cc);
      case '-':
        return HyphenMinus(cc);
      case '*':
        if (ConsumeIfNext('=')) {
          return Simple(CssTokenType::kSubstringMatch);
        }
        return Delimiter('*');
      case '<':
        if (input_.PeekWithoutReplacement(0) == '!' &&
            input_.PeekWithoutReplacement(1) == '-' &&
            input_.PeekWithoutReplacement(2) == '-') {
          input_.Advance(3);
          return Simple(CssTokenType::kCdo);
        }
        return Delimiter('<');
      case ',':
        return Simple(CssTokenType::kComma);
      case '/':
        if (ConsumeIfNext('*')) {
          ConsumeUntilCommentEndFound();
          // Read another token.
          continue;
        }
        return Delimiter(cc);
      case '\\':
        if (TwoCharsAreValidEscape(cc, input_.PeekWithoutReplacement(0))) {
          Reconsume();
          return ConsumeIdentLikeToken();
        }
        return Delimiter(cc);
      case ':':
        return Simple(CssTokenType::kColon);
      case ';':
        return Simple(CssTokenType::kSemicolon);
      case '#':
        return Hash(cc);
      case '^':
        if (ConsumeIfNext('=')) {
          return Simple(CssTokenType::kPrefixMatch);
        }
        return Delimiter('^');
      case '$':
        if (ConsumeIfNext('=')) {
          return Simple(CssTokenType::kSuffixMatch);
        }
        return Delimiter('$');
      case '|':
        if (ConsumeIfNext('=')) {
          return Simple(CssTokenType::kDashMatch);
        }
        if (ConsumeIfNext('|')) {
          return Simple(CssTokenType::kColumn);
        }
        return Delimiter('|');
      case '~':
        if (ConsumeIfNext('=')) {
          return Simple(CssTokenType::kIncludeMatch);
        }
        return Delimiter('~');
      case '@':
        if (NextCharsAreIdentifier()) {
          return WithValue(CssTokenType::kAtKeyword, ConsumeCssName(input_));
        }
        return Delimiter('@');
      case 'u':
      case 'U':
        return LetterU(cc);
      case 1:
      case 2:
      case 3:
      case 4:
      case 5:
      case 6:
      case 7:
      case 8:
      case 11:
      case 14:
      case 15:
      case 16:
      case 17:
      case 18:
      case 19:
      case 20:
      case 21:
      case 22:
      case 23:
      case 24:
      case 25:
      case 26:
      case 27:
      case 28:
      case 29:
      case 30:
      case 31:
      case '!':
      case '%':
      case '&':
      case '=':
      case '>':
      case '?':
      case '`':
      case 127:
        return Delimiter(cc);
      default:
        Reconsume();
        return ConsumeIdentLikeToken();
    }
  }
}

CssToken CssTokenizer::HyphenMinus(char16_t cc) {
  if (NextCharsAreNumber(cc)) {
    Reconsume();
    return ConsumeNumericToken();
  }
  if (input_.PeekWithoutReplacement(0) == '-' &&
      input_.PeekWithoutReplacement(1) == '>') {
    input_.Advance(2);
    return Simple(CssTokenType::kCdc);
  }
  if (NextCssCharsAreIdentifier(cc, input_)) {
    Reconsume();
    return ConsumeIdentLikeToken();
  }
  return Delimiter(cc);
}

CssToken CssTokenizer::Hash(char16_t cc) {
  const char16_t next_char = input_.NextInputChar();
  if (IsNameCodePoint(next_char) ||
      TwoCharsAreValidEscape(next_char, input_.PeekWithoutReplacement(1))) {
    const CssHashType type = NextCharsAreIdentifier()
                                 ? CssHashType::kId
                                 : CssHashType::kUnrestricted;
    CssToken token = WithValue(CssTokenType::kHash, ConsumeCssName(input_));
    token.hash_type = type;
    return token;
  }
  return Delimiter(cc);
}

CssToken CssTokenizer::LetterU(char16_t cc) {
  if (unicode_ranges_allowed_ && input_.PeekWithoutReplacement(0) == '+' &&
      (IsAsciiHexDigit(input_.PeekWithoutReplacement(1)) ||
       input_.PeekWithoutReplacement(1) == '?')) {
    input_.Advance();
    return ConsumeUnicodeRange();
  }
  Reconsume();
  return ConsumeIdentLikeToken();
}

// https://drafts.csswg.org/css-syntax/#consume-unicode-range-token
CssToken CssTokenizer::ConsumeUnicodeRange() {
  int length_remaining = 6;
  char32_t start = 0;
  while (length_remaining &&
         IsAsciiHexDigit(input_.PeekWithoutReplacement(0))) {
    start = start * 16 + HexValue(Consume());
    --length_remaining;
  }

  char32_t end = start;
  if (length_remaining && ConsumeIfNext('?')) {
    do {
      start *= 16;
      end = end * 16 + 0xF;
      --length_remaining;
    } while (length_remaining && ConsumeIfNext('?'));
  } else if (input_.PeekWithoutReplacement(0) == '-' &&
             IsAsciiHexDigit(input_.PeekWithoutReplacement(1))) {
    input_.Advance();
    length_remaining = 6;
    end = 0;
    do {
      end = end * 16 + HexValue(Consume());
      --length_remaining;
    } while (length_remaining &&
             IsAsciiHexDigit(input_.PeekWithoutReplacement(0)));
  }

  CssToken token = Simple(CssTokenType::kUnicodeRange);
  token.unicode_range_start = start;
  token.unicode_range_end = end;
  return token;
}

// http://www.w3.org/TR/css3-syntax/#consume-a-number
CssToken CssTokenizer::ConsumeNumber() {
  CssNumericValueType type = CssNumericValueType::kInteger;
  CssNumericSign sign = CssNumericSign::kNoSign;
  size_t number_length = 0;

  char16_t next = input_.PeekWithoutReplacement(0);
  if (next == '+') {
    ++number_length;
    sign = CssNumericSign::kPlus;
  } else if (next == '-') {
    ++number_length;
    sign = CssNumericSign::kMinus;
  }

  number_length = input_.SkipWhilePredicate<IsAsciiDigit>(number_length);
  next = input_.PeekWithoutReplacement(number_length);
  if (next == '.' &&
      IsAsciiDigit(input_.PeekWithoutReplacement(number_length + 1))) {
    type = CssNumericValueType::kNumber;
    number_length = input_.SkipWhilePredicate<IsAsciiDigit>(number_length + 2);
    next = input_.PeekWithoutReplacement(number_length);
  }

  if (next == 'E' || next == 'e') {
    next = input_.PeekWithoutReplacement(number_length + 1);
    if (IsAsciiDigit(next)) {
      type = CssNumericValueType::kNumber;
      number_length =
          input_.SkipWhilePredicate<IsAsciiDigit>(number_length + 1);
    } else if ((next == '+' || next == '-') &&
               IsAsciiDigit(input_.PeekWithoutReplacement(number_length + 2))) {
      type = CssNumericValueType::kNumber;
      number_length =
          input_.SkipWhilePredicate<IsAsciiDigit>(number_length + 3);
    }
  }

  // A leading '+' is left to the sign, as the number itself is unsigned.
  const size_t sign_length = sign == CssNumericSign::kPlus ? 1 : 0;
  input_.Advance(sign_length);
  const double value = input_.GetDouble(number_length - sign_length);
  input_.Advance(number_length - sign_length);

  CssToken token = Simple(CssTokenType::kNumber);
  // Blink holds a number between the largest floats either way.
  token.numeric_value =
      std::clamp(value, -static_cast<double>(std::numeric_limits<float>::max()),
                 static_cast<double>(std::numeric_limits<float>::max()));
  token.numeric_value_type = type;
  token.numeric_sign = sign;
  token.unit = CssUnit::kNumber;
  return token;
}

// http://www.w3.org/TR/css3-syntax/#consume-a-numeric-token
CssToken CssTokenizer::ConsumeNumericToken() {
  CssToken token = ConsumeNumber();
  if (NextCharsAreIdentifier()) {
    token.type = CssTokenType::kDimension;
    token.value = ConsumeCssName(input_);
    token.unit = CssUnitFromName(token.value);
  } else if (ConsumeIfNext('%')) {
    token.type = CssTokenType::kPercentage;
    token.unit = CssUnit::kPercentage;
  }
  return token;
}

// https://drafts.csswg.org/css-syntax/#consume-ident-like-token
CssToken CssTokenizer::ConsumeIdentLikeToken() {
  std::u16string name = ConsumeCssName(input_);
  if (ConsumeIfNext('(')) {
    if (name.size() == 3 && (name[0] | 0x20) == 'u' &&
        (name[1] | 0x20) == 'r' && (name[2] | 0x20) == 'l') {
      // The spec is slightly different so as to avoid dropping whitespace
      // tokens, but they would not be used, as in Blink.
      input_.AdvanceUntilNonWhitespace();
      const char16_t next = input_.PeekWithoutReplacement(0);
      if (next != '"' && next != '\'') {
        return ConsumeUrlToken();
      }
    }
    block_stack_.push_back(CssTokenType::kLeftParenthesis);
    CssToken token = WithValue(CssTokenType::kFunction, std::move(name));
    token.block_type = CssBlockType::kBlockStart;
    return token;
  }
  return WithValue(CssTokenType::kIdent, std::move(name));
}

// https://drafts.csswg.org/css-syntax/#consume-a-string-token
CssToken CssTokenizer::ConsumeStringTokenUntil(char16_t ending_code_point) {
  // A string without escapes or U+0000 is the input as it is, lone
  // surrogates and all, as in Blink.
  for (size_t size = 0;; ++size) {
    const char16_t cc = input_.PeekWithoutReplacement(size);
    if (cc == ending_code_point) {
      const size_t start = input_.Offset();
      input_.Advance(size + 1);
      return WithValue(CssTokenType::kString,
                       std::u16string(input_.Range(start, size)));
    }
    if (IsCssNewLine(cc)) {
      input_.Advance(size);
      return Simple(CssTokenType::kBadString);
    }
    if (cc == kCssEndOfFileMarker || cc == '\\') {
      break;
    }
  }

  std::u16string output;
  while (true) {
    const char16_t cc = Consume();
    if (cc == ending_code_point || cc == kCssEndOfFileMarker) {
      return WithValue(CssTokenType::kString, std::move(output));
    }
    if (IsCssNewLine(cc)) {
      Reconsume();
      return Simple(CssTokenType::kBadString);
    }
    if (cc == '\\') {
      if (input_.NextInputChar() == kCssEndOfFileMarker) {
        continue;
      }
      if (IsCssNewLine(input_.PeekWithoutReplacement(0))) {
        // This handles \r\n too.
        ConsumeSingleWhitespaceIfNext(input_);
      } else {
        AppendCodePoint(ConsumeCssEscape(input_), output);
      }
    } else {
      output.push_back(cc);
    }
  }
}

// https://drafts.csswg.org/css-syntax/#consume-url-token
CssToken CssTokenizer::ConsumeUrlToken() {
  input_.AdvanceUntilNonWhitespace();

  // A URL without escapes is the input as it is, as in Blink.
  for (size_t size = 0;; ++size) {
    const char16_t cc = input_.PeekWithoutReplacement(size);
    if (cc == ')') {
      const size_t start = input_.Offset();
      input_.Advance(size + 1);
      return WithValue(CssTokenType::kUrl,
                       std::u16string(input_.Range(start, size)));
    }
    if (cc <= ' ' || cc == '\\' || cc == '"' || cc == '\'' || cc == '(' ||
        cc == 0x7F) {
      break;
    }
  }

  std::u16string result;
  while (true) {
    const char16_t cc = Consume();
    if (cc == ')' || cc == kCssEndOfFileMarker) {
      return WithValue(CssTokenType::kUrl, std::move(result));
    }
    if (IsHtmlSpace(cc)) {
      input_.AdvanceUntilNonWhitespace();
      if (ConsumeIfNext(')') || input_.NextInputChar() == kCssEndOfFileMarker) {
        return WithValue(CssTokenType::kUrl, std::move(result));
      }
      break;
    }
    if (cc == '"' || cc == '\'' || cc == '(' || IsNonPrintableCodePoint(cc)) {
      break;
    }
    if (cc == '\\') {
      if (TwoCharsAreValidEscape(cc, input_.PeekWithoutReplacement(0))) {
        AppendCodePoint(ConsumeCssEscape(input_), result);
        continue;
      }
      break;
    }
    result.push_back(cc);
  }
  ConsumeBadUrlRemnants();
  return Simple(CssTokenType::kBadUrl);
}

// https://drafts.csswg.org/css-syntax/#consume-the-remnants-of-a-bad-url
void CssTokenizer::ConsumeBadUrlRemnants() {
  while (true) {
    const char16_t cc = Consume();
    if (cc == ')' || cc == kCssEndOfFileMarker) {
      return;
    }
    if (TwoCharsAreValidEscape(cc, input_.PeekWithoutReplacement(0))) {
      ConsumeCssEscape(input_);
    }
  }
}

void CssTokenizer::ConsumeUntilCommentEndFound() {
  char16_t c = Consume();
  while (true) {
    if (c == kCssEndOfFileMarker) {
      return;
    }
    if (c != '*') {
      c = Consume();
      continue;
    }
    c = Consume();
    if (c == '/') {
      return;
    }
  }
}

// http://www.w3.org/TR/css3-syntax/#starts-with-a-number
bool CssTokenizer::NextCharsAreNumber(char16_t first) const {
  const char16_t second = input_.PeekWithoutReplacement(0);
  if (IsAsciiDigit(first)) {
    return true;
  }
  if (first == '+' || first == '-') {
    return IsAsciiDigit(second) ||
           (second == '.' && IsAsciiDigit(input_.PeekWithoutReplacement(1)));
  }
  if (first == '.') {
    return IsAsciiDigit(second);
  }
  return false;
}

bool CssTokenizer::NextCharsAreIdentifier() {
  if (input_.AtEnd()) {
    return false;
  }
  const char16_t first = Consume();
  const bool are_identifier = NextCssCharsAreIdentifier(first, input_);
  Reconsume();
  return are_identifier;
}

std::vector<CssToken> TokenizeCss(std::u16string_view input) {
  CssTokenizer tokenizer(input);
  std::vector<CssToken> tokens;
  do {
    tokens.push_back(tokenizer.TokenizeSingle());
  } while (tokens.back().type != CssTokenType::kEndOfFile);
  return tokens;
}

}  // namespace mitto
