// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A stream of CSS tokens, as Blink's CSSParserTokenStream: a block is entered
// only through a guard, which consumes the whole block when it goes, the end
// of the current block reads as the end of the stream, and the stream can be
// saved and restored within a block.
//
// It tokenizes as it goes, one token ahead. A token that Peek() or a Consume()
// returns by reference is there until the stream reads the next one.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_token_stream.h
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_token_stream.cc

#ifndef MITTO_CSS_CSS_TOKEN_STREAM_H_
#define MITTO_CSS_CSS_TOKEN_STREAM_H_

#include <stddef.h>
#include <stdint.h>

#include <string_view>
#include <utility>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_tokenizer.h"

namespace mitto {

class CssTokenStream {
 public:
  // Where the stream is, to go back to with Restore(). A pair of Save() and
  // Restore() must not cross a guard's or a Boundary's start or end.
  struct State {
    size_t offset;
    uint64_t boundaries;
  };

  // Enters the block that starts at the next token, and when it goes,
  // consumes the rest of the block and its end.
  class BlockGuard {
   public:
    explicit BlockGuard(CssTokenStream& stream);
    BlockGuard(const BlockGuard&) = delete;
    BlockGuard& operator=(const BlockGuard&) = delete;
    ~BlockGuard();

    // Does so before the guard goes, once.
    void SkipToEndOfBlock();

   private:
    const raw_ref<CssTokenStream> stream_;
    const uint64_t boundaries_;
    bool skipped_to_end_of_block_ = false;
  };

  // Enters the block that starts at the next token, and when it goes, puts
  // the stream back where it was before it, unless Release() succeeded.
  class RestoringBlockGuard {
   public:
    explicit RestoringBlockGuard(CssTokenStream& stream);
    RestoringBlockGuard(const RestoringBlockGuard&) = delete;
    RestoringBlockGuard& operator=(const RestoringBlockGuard&) = delete;
    ~RestoringBlockGuard();

    // At the end of the block, consumes its end and returns true; elsewhere
    // returns false, and the guard still restores the stream.
    bool Release();

   private:
    const raw_ref<CssTokenStream> stream_;
    const uint64_t boundaries_;
    State state_;
    bool released_ = false;
  };

  // While it lives, a token of `type` outside any block that starts after it
  // reads as the end of the stream too. For example, with one of kSemicolon
  // the stream ends at the ";" between "b" and "c" here, as the others are
  // within a block:
  //
  //   a[1;2;3]b;c
  class Boundary {
   public:
    Boundary(CssTokenStream& stream, CssTokenType type);
    Boundary(const Boundary&) = delete;
    Boundary& operator=(const Boundary&) = delete;
    ~Boundary();

   private:
    const raw_ref<CssTokenStream> stream_;
    const uint64_t boundaries_;
  };

  // While it lives, the stream reads `u+` as the start of a range of
  // characters, if `allowed`:
  // https://drafts.csswg.org/css-syntax/#consume-unicode-range-value
  class EnableUnicodeRanges {
   public:
    EnableUnicodeRanges(CssTokenStream& stream, bool allowed);
    EnableUnicodeRanges(const EnableUnicodeRanges&) = delete;
    EnableUnicodeRanges& operator=(const EnableUnicodeRanges&) = delete;
    ~EnableUnicodeRanges();

   private:
    const raw_ref<CssTokenStream> stream_;
    const bool previously_allowed_;
  };

  // Parts of the input, each [start, end), which an attr() put there.
  using AttrTaintRanges = std::vector<std::pair<size_t, size_t>>;

  // `input`, and `attr_taint_ranges` unless null, must outlive the stream.
  explicit CssTokenStream(std::u16string_view input, size_t offset = 0);
  CssTokenStream(std::u16string_view input,
                 const AttrTaintRanges* attr_taint_ranges);
  CssTokenStream(const CssTokenStream&) = delete;
  CssTokenStream& operator=(const CssTokenStream&) = delete;
  ~CssTokenStream();

  // Whether any of [start_offset, end_offset) came from an attr(), whose text
  // a URL must not hold.
  bool IsAttrTainted(size_t start_offset, size_t end_offset) const;

  // Reads the next token, if that is still to do.
  void EnsureLookAhead() {
    if (!has_look_ahead_) {
      next_ = tokenizer_.TokenizeSingle();
      has_look_ahead_ = true;
    }
  }
  bool HasLookAhead() const { return has_look_ahead_; }

  const CssToken& Peek() {
    EnsureLookAhead();
    return next_;
  }

  // At the end of the input, at a boundary, or at the end of the block that
  // the stream is in.
  bool AtEnd() {
    EnsureLookAhead();
    return TokenMarksEnd<>(next_);
  }

  // Consumes the next token, which must not start or end a block.
  const CssToken& Consume();
  // Consumes the next token, even one that starts or ends a block, which the
  // caller keeps count of.
  const CssToken& ConsumeRaw();
  void ConsumeWhitespace();
  CssToken ConsumeIncludingWhitespace();
  CssToken ConsumeIncludingWhitespaceRaw();
  // Consumes a comment that comes right next and returns true, or reads the
  // next token ahead and returns false. The stream must not have done so.
  bool ConsumeCommentOrNothing();

  // Skips tokens, and whole blocks, until the next is of one of `types`
  // outside any block, or the stream is at its end.
  template <CssTokenType... types>
  void SkipUntilPeekedTypeIs() {
    EnsureLookAhead();
    if (TokenMarksEnd<types...>(next_)) {
      return;
    }
    size_t nesting_level =
        next_.block_type == CssBlockType::kBlockStart ? 1 : 0;
    while (true) {
      next_ = tokenizer_.TokenizeSingle();
      if (next_.type == CssTokenType::kEndOfFile ||
          (nesting_level == 0 && TokenMarksEnd<types...>(next_))) {
        offset_ = tokenizer_.PreviousOffset();
        return;
      }
      if (next_.block_type == CssBlockType::kBlockStart) {
        ++nesting_level;
      } else if (next_.block_type == CssBlockType::kBlockEnd) {
        --nesting_level;
      }
    }
  }

  // Where in the input the next character to consume is: the end of the last
  // token consumed, which comes before any comment that follows it.
  size_t Offset() const { return offset_; }
  // Where the next token starts, once the stream has read it ahead.
  size_t LookAheadOffset() const;
  std::u16string_view StringRangeAt(size_t start, size_t length) const {
    return tokenizer_.StringRangeAt(start, length);
  }
  // What is not consumed yet, from the next token's start if the stream has
  // read it ahead.
  std::u16string_view RemainingText() const;

  // Save() takes a stream that has read the next token ahead. Restore() takes
  // any, and leaves one that has.
  State Save() const;
  void Restore(const State& state);

 private:
  static constexpr uint64_t FlagForTokenType(CssTokenType type) {
    return uint64_t{1} << static_cast<uint64_t>(type);
  }

  template <CssTokenType... types>
  bool TokenMarksEnd(const CssToken& token) const {
    return (boundaries_ & FlagForTokenType(token.type)) ||
           token.block_type == CssBlockType::kBlockEnd ||
           ((token.type == types) || ...);
  }

  // Reads the next token again after a change of what the tokenizer makes of
  // it.
  void RetokenizeLookAhead();
  // Consumes the rest of the block the stream is in, and its end.
  void SkipToEndOfBlock();

  CssTokenizer tokenizer_;
  // The next token if `has_look_ahead_`, and otherwise the one last consumed.
  CssToken next_;
  size_t offset_ = 0;
  bool has_look_ahead_ = false;
  // The types of token that end the stream, one bit each.
  uint64_t boundaries_ = FlagForTokenType(CssTokenType::kEndOfFile);
  const raw_ptr<const AttrTaintRanges> attr_taint_ranges_ = nullptr;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_TOKEN_STREAM_H_
