// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_token_stream.h"

#include <algorithm>

#include "base/check.h"
#include "base/check_op.h"

namespace mitto {

CssTokenStream::BlockGuard::BlockGuard(CssTokenStream& stream)
    : stream_(stream), boundaries_(stream.boundaries_) {
  const CssToken& start = stream.ConsumeRaw();
  DCHECK_EQ(start.block_type, CssBlockType::kBlockStart);
  // Boundaries do not apply within blocks.
  stream.boundaries_ = FlagForTokenType(CssTokenType::kEndOfFile);
}

CssTokenStream::BlockGuard::~BlockGuard() {
  if (!skipped_to_end_of_block_) {
    SkipToEndOfBlock();
  }
  stream_->boundaries_ = boundaries_;
}

void CssTokenStream::BlockGuard::SkipToEndOfBlock() {
  DCHECK(!skipped_to_end_of_block_);
  stream_->SkipToEndOfBlock();
  skipped_to_end_of_block_ = true;
}

CssTokenStream::RestoringBlockGuard::RestoringBlockGuard(CssTokenStream& stream)
    : stream_(stream), boundaries_(stream.boundaries_) {
  stream.boundaries_ = FlagForTokenType(CssTokenType::kEndOfFile);
  stream.EnsureLookAhead();
  state_ = stream.Save();
  const CssToken& start = stream.ConsumeRaw();
  DCHECK_EQ(start.block_type, CssBlockType::kBlockStart);
}

CssTokenStream::RestoringBlockGuard::~RestoringBlockGuard() {
  stream_->EnsureLookAhead();
  if (!released_) {
    stream_->Restore(state_);
    // The tokenizer has now read the block's start twice. If the stream was
    // at the block's end, which forgot the start, Restore() put it back.
    stream_->tokenizer_.PopBlockStack();
  }
  stream_->boundaries_ = boundaries_;
}

bool CssTokenStream::RestoringBlockGuard::Release() {
  DCHECK(!released_);
  const CssToken& next = stream_->Peek();
  if (next.type == CssTokenType::kEndOfFile ||
      next.block_type == CssBlockType::kBlockEnd) {
    stream_->ConsumeRaw();
    released_ = true;
    return true;
  }
  return false;
}

CssTokenStream::Boundary::Boundary(CssTokenStream& stream, CssTokenType type)
    : stream_(stream), boundaries_(stream.boundaries_) {
  stream.boundaries_ |= FlagForTokenType(type);
}

CssTokenStream::Boundary::~Boundary() {
  stream_->boundaries_ = boundaries_;
}

CssTokenStream::EnableUnicodeRanges::EnableUnicodeRanges(CssTokenStream& stream,
                                                         bool allowed)
    : stream_(stream),
      previously_allowed_(stream.tokenizer_.unicode_ranges_allowed()) {
  stream.tokenizer_.set_unicode_ranges_allowed(allowed);
  stream.RetokenizeLookAhead();
}

CssTokenStream::EnableUnicodeRanges::~EnableUnicodeRanges() {
  stream_->tokenizer_.set_unicode_ranges_allowed(previously_allowed_);
  stream_->RetokenizeLookAhead();
}

CssTokenStream::CssTokenStream(std::u16string_view input, size_t offset)
    : tokenizer_(input, offset) {}

CssTokenStream::CssTokenStream(std::u16string_view input,
                               const AttrTaintRanges* attr_taint_ranges)
    : tokenizer_(input), attr_taint_ranges_(attr_taint_ranges) {}

CssTokenStream::~CssTokenStream() = default;

bool CssTokenStream::IsAttrTainted(size_t start_offset,
                                   size_t end_offset) const {
  if (!attr_taint_ranges_) {
    return false;
  }
  return std::ranges::any_of(*attr_taint_ranges_, [&](const auto& range) {
    return std::max(start_offset, range.first) <
           std::min(end_offset, range.second);
  });
}

const CssToken& CssTokenStream::Consume() {
  EnsureLookAhead();
  DCHECK_NE(next_.block_type, CssBlockType::kBlockStart);
  DCHECK_NE(next_.block_type, CssBlockType::kBlockEnd);
  return ConsumeRaw();
}

const CssToken& CssTokenStream::ConsumeRaw() {
  EnsureLookAhead();
  has_look_ahead_ = false;
  offset_ = tokenizer_.Offset();
  return next_;
}

void CssTokenStream::ConsumeWhitespace() {
  while (Peek().type == CssTokenType::kWhitespace) {
    Consume();
  }
}

CssToken CssTokenStream::ConsumeIncludingWhitespace() {
  CssToken result = Consume();
  ConsumeWhitespace();
  return result;
}

CssToken CssTokenStream::ConsumeIncludingWhitespaceRaw() {
  CssToken result = ConsumeRaw();
  ConsumeWhitespace();
  return result;
}

bool CssTokenStream::ConsumeCommentOrNothing() {
  DCHECK(!has_look_ahead_);
  next_ = tokenizer_.TokenizeSingleWithComments();
  if (next_.type != CssTokenType::kComment) {
    has_look_ahead_ = true;
    return false;
  }
  offset_ = tokenizer_.Offset();
  return true;
}

size_t CssTokenStream::LookAheadOffset() const {
  DCHECK(has_look_ahead_);
  return tokenizer_.PreviousOffset();
}

std::u16string_view CssTokenStream::RemainingText() const {
  return tokenizer_.StringRangeFrom(has_look_ahead_ ? LookAheadOffset()
                                                    : offset_);
}

CssTokenStream::State CssTokenStream::Save() const {
  DCHECK(has_look_ahead_);
  return {offset_, boundaries_};
}

void CssTokenStream::Restore(const State& state) {
  // The tokenizer may have to undo the start or end of a block, which only the
  // token ahead can tell, and a guard leaves the stream without one. So this
  // reads it first, as Blink's CSSParserSavePoint does.
  EnsureLookAhead();
  if (offset_ == state.offset) {
    return;
  }
  DCHECK_EQ(boundaries_, state.boundaries);
  offset_ = state.offset;
  next_ = tokenizer_.Restore(next_, offset_);
}

void CssTokenStream::RetokenizeLookAhead() {
  if (has_look_ahead_) {
    next_ = tokenizer_.Restore(next_, tokenizer_.PreviousOffset());
  }
}

void CssTokenStream::SkipToEndOfBlock() {
  EnsureLookAhead();
  size_t nesting_level = 1;
  while (next_.type != CssTokenType::kEndOfFile) {
    if (next_.block_type == CssBlockType::kBlockStart) {
      ++nesting_level;
    } else if (next_.block_type == CssBlockType::kBlockEnd) {
      --nesting_level;
    }
    if (nesting_level == 0) {
      break;
    }
    next_ = tokenizer_.TokenizeSingle();
  }
  has_look_ahead_ = false;
  offset_ = tokenizer_.Offset();
}

}  // namespace mitto
