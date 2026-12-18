// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The text that a value has once its references are replaced, put together
// token by token:
// https://drafts.csswg.org/css-variables/#replace-a-var-function
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_cascade.h
// Upstream: third_party/blink/renderer/core/css/resolver/style_cascade.cc

#ifndef MITTO_STYLE_CSS_TOKEN_SEQUENCE_H_
#define MITTO_STYLE_CSS_TOKEN_SEQUENCE_H_

#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_variable_data.h"

namespace mitto {

// Keeps the tokens as they were written, with a comment between two that would
// read as others without one.
class CssTokenSequence {
 public:
  CssTokenSequence();
  // For the text that replaces that of `data`, which has the taint of it.
  explicit CssTokenSequence(const CssVariableData& data);
  CssTokenSequence(const CssTokenSequence&) = delete;
  CssTokenSequence& operator=(const CssTokenSequence&) = delete;
  ~CssTokenSequence();

  // Appends `token`, whose text is `text` with any comment before it.
  void Append(const CssToken& token,
              std::u16string_view text,
              bool is_attr_tainted);
  // These return false, and leave the sequence as it is, where it would have
  // more than kMaxVariableLength characters.
  bool Append(std::u16string_view text, bool is_attr_tainted);
  bool Append(const CssVariableData& data);
  bool Append(const CssTokenSequence& sequence, bool is_attr_tainted);
  // Without the whitespace and the comments at the fallback's end.
  bool AppendFallback(const CssTokenSequence& fallback, bool is_attr_tainted);

  const std::u16string& Text() const { return text_; }
  const CssTokenStream::AttrTaintRanges& AttrTaintRanges() const {
    return attr_taint_ranges_;
  }
  scoped_refptr<const CssVariableData> BuildVariableData() const;

 private:
  bool HasRoomFor(std::u16string_view text) const;
  // Appends a comment if `next` must not come right after the last token.
  void SeparateFrom(const CssToken& next);
  void AppendText(std::u16string_view text, bool is_attr_tainted);

  std::u16string text_;
  CssTokenStream::AttrTaintRanges attr_taint_ranges_;
  CssVariableData::Features features_;
  bool is_animation_tainted_ = false;
  // Without their values, and of the type kEndOfFile before the first token and
  // after a comment.
  CssToken last_token_;
  CssToken last_non_whitespace_token_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_CSS_TOKEN_SEQUENCE_H_
