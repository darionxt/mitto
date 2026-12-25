// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The text of a value that holds no more than tokens yet: a custom property's,
// or any property's that holds var() or another reference to substitute when
// its style is computed.
//
// Upstream: third_party/blink/renderer/core/css/css_variable_data.h
// Upstream: third_party/blink/renderer/core/css/css_variable_data.cc

#ifndef MITTO_CSS_CSS_VARIABLE_DATA_H_
#define MITTO_CSS_CSS_VARIABLE_DATA_H_

#include <stddef.h>

#include <string>
#include <string_view>

#include "base/containers/enum_set.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"

namespace mitto {

struct CssToken;

class CssVariableData : public base::RefCounted<CssVariableData> {
 public:
  // What the tokens hold that a computed value depends on.
  enum class Feature {
    kFontUnits,
    kRootFontUnits,
    kLineHeightUnits,
    kDashedFunctions,
    // var(), env(), attr(), if() or a custom function.
    kReferences,
    kRandomFunctions,
    // url() or image-set(), which can name an image.
    kUrls,
    kMinValue = kFontUnits,
    kMaxValue = kUrls,
  };
  using Features =
      base::EnumSet<Feature, Feature::kMinValue, Feature::kMaxValue>;

  // In characters, whatever Blink's kMaxVariableBytes says.
  static constexpr size_t kMaxVariableLength = 2097152;

  // The features that `token` alone shows.
  static Features ExtractFeatures(const CssToken& token);

  // `original_text` has at most kMaxVariableLength.
  CssVariableData(std::u16string_view original_text,
                  bool is_animation_tainted,
                  bool is_attr_tainted,
                  Features features);
  // Finds the features of `original_text` itself but for references.
  static scoped_refptr<const CssVariableData> Create(
      std::u16string_view original_text,
      bool is_animation_tainted,
      bool is_attr_tainted,
      bool has_references);
  CssVariableData(const CssVariableData&) = delete;
  CssVariableData& operator=(const CssVariableData&) = delete;

  bool operator==(const CssVariableData& other) const;

  const std::u16string& OriginalText() const { return original_text_; }
  // The text, with what an unfinished escape at its end stands for.
  std::u16string Serialize() const;

  bool IsAnimationTainted() const { return is_animation_tainted_; }
  bool IsAttrTainted() const { return is_attr_tainted_; }
  bool NeedsVariableResolution() const {
    return features_.Has(Feature::kReferences);
  }
  Features features() const { return features_; }

 private:
  friend class base::RefCounted<CssVariableData>;
  ~CssVariableData();

  const std::u16string original_text_;
  const Features features_;
  const bool is_animation_tainted_;
  const bool is_attr_tainted_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_VARIABLE_DATA_H_
