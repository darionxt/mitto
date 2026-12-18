// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_cascade.cc

#include "mitto/style/css_token_sequence.h"

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "mitto/css/css_tokenizer.h"
#include "mitto/css/css_variable_parser.h"

namespace mitto {

namespace {

CssToken WithoutValue(const CssToken& token) {
  CssToken result;
  result.type = token.type;
  result.delimiter = token.delimiter;
  return result;
}

}  // namespace

CssTokenSequence::CssTokenSequence() = default;

CssTokenSequence::CssTokenSequence(const CssVariableData& data)
    : features_(data.features()),
      is_animation_tainted_(data.IsAnimationTainted()) {
  features_.Remove(CssVariableData::Feature::kReferences);
}

CssTokenSequence::~CssTokenSequence() = default;

void CssTokenSequence::Append(const CssToken& token,
                              std::u16string_view text,
                              bool is_attr_tainted) {
  features_.PutAll(CssVariableData::ExtractFeatures(token));
  SeparateFrom(token);
  last_token_ = WithoutValue(token);
  if (token.type != CssTokenType::kWhitespace) {
    last_non_whitespace_token_ = last_token_;
  }
  AppendText(text, is_attr_tainted);
}

bool CssTokenSequence::Append(std::u16string_view text, bool is_attr_tainted) {
  if (!HasRoomFor(text)) {
    return false;
  }
  CssTokenizer tokenizer(text);
  CssToken token = tokenizer.TokenizeSingle();
  const bool starts_with_comment = token.start != 0;
  if (!starts_with_comment) {
    SeparateFrom(token);
  }
  size_t end = 0;
  for (; token.type != CssTokenType::kEndOfFile;
       token = tokenizer.TokenizeSingle()) {
    features_.PutAll(CssVariableData::ExtractFeatures(token));
    last_token_ = WithoutValue(token);
    if (token.type != CssTokenType::kWhitespace) {
      last_non_whitespace_token_ = last_token_;
    }
    end = token.end;
  }
  if (end != text.size()) {
    // A comment follows the last token.
    last_token_ = CssToken();
  }
  AppendText(text, is_attr_tainted);
  return true;
}

bool CssTokenSequence::Append(const CssVariableData& data) {
  if (!Append(data.OriginalText(), data.IsAttrTainted())) {
    return false;
  }
  is_animation_tainted_ |= data.IsAnimationTainted();
  return true;
}

bool CssTokenSequence::Append(const CssTokenSequence& sequence,
                              bool is_attr_tainted) {
  if (!Append(sequence.text_,
              is_attr_tainted || !sequence.attr_taint_ranges_.empty())) {
    return false;
  }
  is_animation_tainted_ |= sequence.is_animation_tainted_;
  return true;
}

bool CssTokenSequence::AppendFallback(const CssTokenSequence& fallback,
                                      bool is_attr_tainted) {
  if (!HasRoomFor(fallback.text_)) {
    return false;
  }
  if (fallback.text_.empty()) {
    return true;
  }
  const std::u16string_view text =
      CssVariableParser::StripTrailingWhitespaceAndComments(fallback.text_);
  const CssToken first = CssTokenizer(text).TokenizeSingle();
  if (first.start == 0) {
    SeparateFrom(first);
  }
  last_token_ = fallback.last_non_whitespace_token_;
  last_non_whitespace_token_ = fallback.last_non_whitespace_token_;
  is_animation_tainted_ |= fallback.is_animation_tainted_;
  features_.PutAll(fallback.features_);
  AppendText(text, is_attr_tainted);
  return true;
}

scoped_refptr<const CssVariableData> CssTokenSequence::BuildVariableData()
    const {
  CHECK(!features_.Has(CssVariableData::Feature::kReferences));
  return base::MakeRefCounted<CssVariableData>(
      text_, is_animation_tainted_, !attr_taint_ranges_.empty(), features_);
}

bool CssTokenSequence::HasRoomFor(std::u16string_view text) const {
  return text_.size() + text.size() <= CssVariableData::kMaxVariableLength;
}

void CssTokenSequence::SeparateFrom(const CssToken& next) {
  if (NeedsInsertedComment(last_token_, next)) {
    text_ += u"/**/";
  }
}

void CssTokenSequence::AppendText(std::u16string_view text,
                                  bool is_attr_tainted) {
  // The range starts after a comment that separates it.
  const size_t start = text_.size();
  text_ += text;
  if (is_attr_tainted) {
    attr_taint_ranges_.emplace_back(start, text_.size());
  }
}

}  // namespace mitto
