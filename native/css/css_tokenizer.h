// Copyright 2014 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSS Syntax's tokenizer, as Blink's CSSTokenizer runs it:
// https://drafts.csswg.org/css-syntax/#tokenization
//
// It reads UTF-16 code units, as Blink does, and replaces U+0000 and lone
// surrogates with U+FFFD where CSS Syntax's preprocessing would, without a
// pass of its own. It marks block starts and the ends that close them, so that
// a parser can find where each block ends. It tokenizes as its stream asks
// (css_token_stream.h), as the parser decides whether `u+1` is a range of
// characters or what is left of a selector.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_tokenizer.h
// Upstream: third_party/blink/renderer/core/css/parser/css_tokenizer.cc
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_idioms.cc

#ifndef MITTO_CSS_CSS_TOKENIZER_H_
#define MITTO_CSS_CSS_TOKENIZER_H_

#include <stddef.h>

#include <string>
#include <string_view>
#include <vector>

#include "mitto/css/css_token.h"
#include "mitto/css/css_tokenizer_input_stream.h"

namespace mitto {

class CssTokenizer {
 public:
  // Starts at `offset`. `input` must outlive the tokenizer.
  explicit CssTokenizer(std::u16string_view input, size_t offset = 0);
  CssTokenizer(const CssTokenizer&) = delete;
  CssTokenizer& operator=(const CssTokenizer&) = delete;
  ~CssTokenizer();

  // The next token, after any comments.
  CssToken TokenizeSingle();
  // The next token or comment.
  CssToken TokenizeSingleWithComments();

  // Where the next token is read from, and where the last one started.
  size_t Offset() const { return input_.Offset(); }
  size_t PreviousOffset() const { return token_start_; }
  std::u16string_view StringRangeAt(size_t start, size_t length) const {
    return input_.Range(start, length);
  }
  std::u16string_view StringRangeFrom(size_t start) const {
    return input_.RangeFrom(start);
  }

  // Goes back to `offset`, with `next` the last token read, and returns the
  // token there. Only `next` may have started or ended a block since then.
  CssToken Restore(const CssToken& next, size_t offset);

  // Forgets the start of the block that the tokenizer is in.
  void PopBlockStack() { block_stack_.pop_back(); }

  // Whether `u+` starts a range of characters, as in the unicode-range
  // descriptor alone:
  // https://drafts.csswg.org/css-syntax/#consume-unicode-range-value
  bool unicode_ranges_allowed() const { return unicode_ranges_allowed_; }
  void set_unicode_ranges_allowed(bool allowed) {
    unicode_ranges_allowed_ = allowed;
  }

 private:
  static CssToken Simple(CssTokenType type,
                         CssBlockType block_type = CssBlockType::kNotBlock);
  static CssToken Delimiter(char32_t c);
  static CssToken WithValue(CssTokenType type, std::u16string value);
  char16_t Consume();
  void Reconsume() { input_.PushBack(); }
  bool ConsumeIfNext(char16_t c);
  CssToken BlockStart(CssTokenType type);
  CssToken BlockEnd(CssTokenType type, CssTokenType start_type);
  CssToken NextToken(bool skip_comments);
  CssToken HyphenMinus(char16_t cc);
  CssToken Hash(char16_t cc);
  CssToken LetterU(char16_t cc);
  CssToken ConsumeUnicodeRange();
  // http://www.w3.org/TR/css3-syntax/#consume-a-number
  CssToken ConsumeNumber();
  // http://www.w3.org/TR/css3-syntax/#consume-a-numeric-token
  CssToken ConsumeNumericToken();
  // https://drafts.csswg.org/css-syntax/#consume-ident-like-token
  CssToken ConsumeIdentLikeToken();
  // https://drafts.csswg.org/css-syntax/#consume-a-string-token
  CssToken ConsumeStringTokenUntil(char16_t ending_code_point);
  // https://drafts.csswg.org/css-syntax/#consume-url-token
  CssToken ConsumeUrlToken();
  // https://drafts.csswg.org/css-syntax/#consume-the-remnants-of-a-bad-url
  void ConsumeBadUrlRemnants();
  void ConsumeSingleWhitespaceIfNext();
  void ConsumeUntilCommentEndFound();
  // http://www.w3.org/TR/css3-syntax/#consume-a-name
  std::u16string ConsumeName();
  // https://drafts.csswg.org/css-syntax/#consume-an-escaped-code-point
  char32_t ConsumeEscape();
  // http://www.w3.org/TR/css3-syntax/#starts-with-a-number
  bool NextCharsAreNumber(char16_t first) const;
  // https://drafts.csswg.org/css-syntax/#would-start-an-identifier
  bool NextCharsAreIdentifier(char16_t first) const;
  bool NextCharsAreIdentifier();

  CssTokenizerInputStream input_;
  std::vector<CssTokenType> block_stack_;
  size_t token_start_ = 0;
  bool unicode_ranges_allowed_ = false;
};

// Every token of `input`, ending with one of type kEndOfFile.
std::vector<CssToken> TokenizeCss(std::u16string_view input);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_TOKENIZER_H_
