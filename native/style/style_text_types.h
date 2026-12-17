// Copyright 2022 The Chromium Authors
// Copyright 2024 The Chromium Authors.
// Copyright 2026 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The values of the properties of text that a length or a keyword alone does
// not hold.
//
// Upstream: third_party/blink/renderer/core/style/style_hyphenate_limit_chars.h
// Upstream: third_party/blink/renderer/core/style/style_initial_letter.h
// Upstream: third_party/blink/renderer/core/style/style_initial_letter.cc
// Upstream: third_party/blink/renderer/core/style/text_box_edge.h
// Upstream: third_party/blink/renderer/core/style/text_decoration_inset.h
// Upstream: third_party/blink/renderer/core/style/text_decoration_thickness.h
// Upstream: third_party/blink/renderer/core/style/text_decoration_thickness.cc
// Upstream: third_party/blink/renderer/core/style/text_fit.h
// Upstream: third_party/blink/renderer/core/style/text_overflow_data.h
// Upstream: third_party/blink/renderer/core/style/text_size_adjust.h
// Upstream: third_party/blink/renderer/platform/text/tab_size.h

#ifndef MITTO_STYLE_STYLE_TEXT_TYPES_H_
#define MITTO_STYLE_STYLE_TEXT_TYPES_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/length.h"

namespace mitto {

// tab-size, in spaces or in pixels.
enum class TabSizeValueType : uint8_t { kLength, kSpace };

struct TabSize {
  TabSize(float value, TabSizeValueType type = TabSizeValueType::kSpace)
      : value(value), type(type) {}

  bool operator==(const TabSize& other) const = default;

  bool IsSpaces() const { return type == TabSizeValueType::kSpace; }
  float GetPixelSize(float space_width,
                     float letter_spacing,
                     float word_spacing) const {
    return IsSpaces() ? value * (space_width + letter_spacing + word_spacing)
                      : value;
  }

  float value;
  TabSizeValueType type;
};

// text-size-adjust.
class TextSizeAdjust {
 public:
  static TextSizeAdjust AdjustAuto() { return TextSizeAdjust(-1); }
  static TextSizeAdjust AdjustNone() { return TextSizeAdjust(1); }

  explicit TextSizeAdjust(float multiplier) : multiplier_(multiplier) {}

  bool operator==(const TextSizeAdjust& other) const = default;

  bool IsAuto() const { return multiplier_ < 0; }
  float Multiplier() const {
    DCHECK(!IsAuto());
    return multiplier_;
  }

 private:
  float multiplier_;
};

// text-overflow.
class TextOverflowData {
 public:
  enum class Type : uint8_t { kClip, kEllipsis, kString };

  explicit TextOverflowData(Type type) : type_(type) {
    DCHECK_NE(type, Type::kString);
  }
  explicit TextOverflowData(std::u16string string)
      : type_(Type::kString), string_(std::move(string)) {}

  bool operator==(const TextOverflowData& other) const = default;

  Type GetType() const { return type_; }
  bool IsClip() const { return type_ == Type::kClip; }
  // Empty but for a string.
  const std::u16string& StringValue() const { return string_; }

 private:
  Type type_;
  std::u16string string_;
};

// text-box-edge and line-fit-edge: where a line's over and under sides are.
class TextBoxEdge {
 public:
  enum class Type : uint8_t { kAuto, kText, kCap, kEx, kAlphabetic };

  constexpr TextBoxEdge() = default;
  constexpr TextBoxEdge(Type over, Type under) : over_(over), under_(under) {
    DCHECK_EQ(over == Type::kAuto, under == Type::kAuto);
  }
  // The same in a field's bits.
  explicit constexpr TextBoxEdge(unsigned bits)
      : over_(static_cast<Type>(bits & kTypeMask)),
        under_(static_cast<Type>(bits >> kTypeBits & kTypeMask)) {}
  explicit constexpr operator unsigned() const {
    return static_cast<unsigned>(over_) | static_cast<unsigned>(under_)
                                              << kTypeBits;
  }

  constexpr bool operator==(const TextBoxEdge& other) const = default;

  constexpr Type Over() const { return over_; }
  constexpr Type Under() const { return under_; }
  constexpr bool IsAuto() const { return over_ == Type::kAuto; }
  // Whether the under side is the one that the over side alone stands for.
  constexpr bool IsUnderDefault() const {
    return (over_ == Type::kAuto || over_ == Type::kText) && under_ == over_;
  }

 private:
  static constexpr unsigned kTypeBits = 3;
  static constexpr unsigned kTypeMask = (1 << kTypeBits) - 1;

  Type over_ = Type::kAuto;
  Type under_ = Type::kAuto;
};

// text-decoration-thickness.
class TextDecorationThickness {
 public:
  TextDecorationThickness() = default;
  explicit TextDecorationThickness(Length length)
      : length_(std::move(length)) {}
  // Of from-font, the one keyword but for auto.
  explicit TextDecorationThickness(CssValueId from_font) : from_font_(true) {
    DCHECK(from_font == CssValueId::kFromFont);
  }

  bool operator==(const TextDecorationThickness& other) const = default;

  bool IsFromFont() const { return from_font_; }
  bool IsAuto() const { return !from_font_ && length_.IsAuto(); }
  const Length& Thickness() const {
    DCHECK(!from_font_);
    return length_;
  }

 private:
  Length length_;
  bool from_font_ = false;
};

// text-decoration-inset, where auto is two lengths of auto.
class TextDecorationInset {
 public:
  TextDecorationInset() = default;
  TextDecorationInset(Length start, Length end)
      : start_(std::move(start)), end_(std::move(end)) {}

  bool operator==(const TextDecorationInset& other) const = default;

  const Length& GetStart() const { return start_; }
  const Length& GetEnd() const { return end_; }

 private:
  Length start_;
  Length end_;
};

// initial-letter.
class StyleInitialLetter {
 public:
  static StyleInitialLetter Normal() { return StyleInitialLetter(); }
  static StyleInitialLetter Drop(float size);
  static StyleInitialLetter Raise(float size);

  // normal.
  StyleInitialLetter() = default;
  // A size with no sink, which drops the letter.
  explicit StyleInitialLetter(float size);
  StyleInitialLetter(float size, int sink);

  bool operator==(const StyleInitialLetter& other) const = default;

  bool IsNormal() const { return !size_; }
  bool IsDrop() const { return sink_type_ == SinkType::kDrop; }
  bool IsRaise() const { return sink_type_ == SinkType::kRaise; }
  bool IsIntegerSink() const { return sink_type_ == SinkType::kInteger; }
  float Size() const { return size_; }
  int Sink() const { return sink_; }

 private:
  enum class SinkType : uint8_t { kNone, kOmitted, kInteger, kDrop, kRaise };

  StyleInitialLetter(float size, int sink, SinkType sink_type);

  float size_ = 0;
  int sink_ = 0;
  SinkType sink_type_ = SinkType::kNone;
};

// hyphenate-limit-chars, where 0 is auto.
class StyleHyphenateLimitChars {
 public:
  StyleHyphenateLimitChars() = default;
  StyleHyphenateLimitChars(unsigned min_word_chars,
                           unsigned min_before_chars,
                           unsigned min_after_chars);

  bool operator==(const StyleHyphenateLimitChars& other) const = default;

  unsigned MinWordChars() const { return min_word_chars_; }
  unsigned MinBeforeChars() const { return min_before_chars_; }
  unsigned MinAfterChars() const { return min_after_chars_; }

 private:
  uint8_t min_word_chars_ = 0;
  uint8_t min_before_chars_ = 0;
  uint8_t min_after_chars_ = 0;
};

// text-fit.
enum class TextFitType : uint8_t { kNone, kGrow, kShrink };
enum class TextFitTarget : uint8_t { kConsistent, kPerLine, kPerLineAll };

struct TextFit {
  bool operator==(const TextFit& other) const = default;

  TextFitType type = TextFitType::kNone;
  TextFitTarget target = TextFitTarget::kConsistent;
  std::optional<float> scale_factor_limit;
};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_TEXT_TYPES_H_
