// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_variable_data.h"

#include "base/check_op.h"
#include "mitto/css/css_parser_idioms.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

// static
CssVariableData::Features CssVariableData::ExtractFeatures(
    const CssToken& token) {
  Features features;
  if (token.type == CssTokenType::kDimension) {
    switch (token.unit) {
      case CssUnit::kEms:
      case CssUnit::kChs:
      case CssUnit::kExs:
      case CssUnit::kIcs:
      case CssUnit::kCaps:
        features.Put(Feature::kFontUnits);
        break;
      case CssUnit::kRems:
      case CssUnit::kRexs:
      case CssUnit::kRchs:
      case CssUnit::kRics:
      case CssUnit::kRlhs:
      case CssUnit::kRcaps:
        features.Put(Feature::kRootFontUnits);
        break;
      case CssUnit::kLhs:
        features.Put(Feature::kLineHeightUnits);
        break;
      default:
        break;
    }
  } else if (token.type == CssTokenType::kFunction) {
    if (css_parsing_utils::IsDashedFunctionName(token)) {
      features.Put(Feature::kDashedFunctions);
    }
    switch (token.FunctionId()) {
      case CssValueId::kRandom:
        features.Put(Feature::kRandomFunctions);
        break;
      case CssValueId::kUrl:
      case CssValueId::kImageSet:
      case CssValueId::kWebkitImageSet:
        features.Put(Feature::kUrls);
        break;
      default:
        break;
    }
  } else if (token.type == CssTokenType::kUrl) {
    features.Put(Feature::kUrls);
  }
  return features;
}

CssVariableData::CssVariableData(std::u16string_view original_text,
                                 bool is_animation_tainted,
                                 bool is_attr_tainted,
                                 Features features)
    : original_text_(original_text),
      features_(features),
      is_animation_tainted_(is_animation_tainted),
      is_attr_tainted_(is_attr_tainted) {
  CHECK_LE(original_text.size(), kMaxVariableLength);
}

CssVariableData::~CssVariableData() = default;

// static
scoped_refptr<const CssVariableData> CssVariableData::Create(
    std::u16string_view original_text,
    bool is_animation_tainted,
    bool is_attr_tainted,
    bool has_references) {
  Features features;
  if (has_references) {
    features.Put(Feature::kReferences);
  }
  CssTokenStream stream(original_text);
  while (!stream.AtEnd()) {
    features.PutAll(ExtractFeatures(stream.ConsumeRaw()));
  }
  return base::MakeRefCounted<CssVariableData>(
      original_text, is_animation_tainted, is_attr_tainted, features);
}

bool CssVariableData::operator==(const CssVariableData& other) const {
  return original_text_ == other.original_text_ &&
         is_attr_tainted_ == other.is_attr_tainted_;
}

std::u16string CssVariableData::Serialize() const {
  if (!original_text_.ends_with(u'\\')) {
    return original_text_;
  }
  // The escape at the end is unfinished, and stands for U+FFFD in the token
  // that it ends, but for a string, where it stands for nothing.
  std::u16string text = original_text_.substr(0, original_text_.size() - 1);
  CssTokenStream stream(original_text_);
  CssTokenType last_token_type = CssTokenType::kEndOfFile;
  while (stream.Peek().type != CssTokenType::kEndOfFile) {
    last_token_type = stream.ConsumeRaw().type;
  }
  if (last_token_type == CssTokenType::kString) {
    text.push_back(u'"');
  } else {
    text.push_back(static_cast<char16_t>(kCssReplacementCharacter));
  }
  if (last_token_type == CssTokenType::kUrl) {
    text.push_back(u')');
  }
  return text;
}

}  // namespace mitto
