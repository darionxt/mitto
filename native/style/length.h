// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2011 Rik Cabanier (cabanier@adobe.com)
// Copyright (C) 2011 Adobe Systems Incorporated. All rights reserved.
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller ( mueller@kde.org )
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights
// reserved.
// Copyright (C) 2006 Andrew Wellington (proton@wiretapped.net)
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// A length as style keeps it: a number of pixels or percent, a calculation of
// both, or a keyword such as auto or min-content.
//
// Upstream: third_party/blink/renderer/platform/geometry/length.h
// Upstream: third_party/blink/renderer/platform/geometry/length.cc

#ifndef MITTO_STYLE_LENGTH_H_
#define MITTO_STYLE_LENGTH_H_

#include "base/memory/scoped_refptr.h"

namespace mitto {

class CalculationValue;
struct EvaluationInput;

struct PixelsAndPercent {
  PixelsAndPercent& operator+=(const PixelsAndPercent& other);
  PixelsAndPercent& operator-=(const PixelsAndPercent& other);
  PixelsAndPercent& operator*=(float number);

  float pixels = 0;
  float percent = 0;
  // Whether the value was written with either, which 0px and 0% change.
  bool has_explicit_pixels = false;
  bool has_explicit_percent = false;
};

class Length {
 public:
  enum class ValueRange { kAll, kNonNegative };

  enum Type : unsigned char {
    kAuto,
    kPercent,
    kFixed,
    kMinContent,
    kMaxContent,
    kMinIntrinsic,
    kStretch,
    kFitContent,
    kCalculated,
    kFlex,
    // Only of max-width, max-height and contain-intrinsic-size.
    kNone,
    // Only of flex-basis.
    kContent,
    // Only of the insets of gap decorations.
    kOverlapJoin,
  };

  Length();
  explicit Length(Type type);
  Length(double value, Type type);
  explicit Length(scoped_refptr<const CalculationValue> calculation);
  Length(const Length&);
  Length(Length&&) noexcept;
  Length& operator=(const Length&);
  Length& operator=(Length&&) noexcept;
  ~Length();

  bool operator==(const Length& other) const;

  // The keywords, which live as long as the process, so that a pointer to one
  // may be passed on.
  static const Length& Auto();
  static const Length& Stretch();
  static const Length& FitContent();
  static const Length& MaxContent();
  static const Length& MinContent();
  static const Length& MinIntrinsic();
  static const Length& Content();
  static const Length& None();
  static Length Fixed(double pixels = 0) { return Length(pixels, kFixed); }
  static Length Percent(double percent) { return Length(percent, kPercent); }
  static Length Flex(double value) { return Length(value, kFlex); }

  Type GetType() const { return type_; }
  // Whether a quirk gave the length, such as a margin of the user agent sheet
  // that quirks mode may collapse.
  bool Quirk() const { return quirk_; }
  void SetQuirk(bool quirk) { quirk_ = quirk; }

  float Pixels() const;
  float Percent() const;
  float Flex() const;
  // Of a length that is fixed, a percentage, or a sum of both.
  PixelsAndPercent GetPixelsAndPercent() const;
  const CalculationValue& GetCalculationValue() const;
  // The calculation that gives a length that is no keyword.
  scoped_refptr<const CalculationValue> AsCalculationValue() const;

  // A calculation counts as more than zero, as its value waits for what its
  // percentages are of.
  bool IsZero() const;

  // The type alone, which a calc-size() of a keyword hides.
  bool IsAuto() const { return type_ == kAuto; }
  bool IsFixed() const { return type_ == kFixed; }
  bool IsPercent() const { return type_ == kPercent; }
  bool IsCalculated() const { return type_ == kCalculated; }
  bool IsFlex() const { return type_ == kFlex; }
  bool IsNone() const { return type_ == kNone; }
  bool IsMinContent() const { return type_ == kMinContent; }
  bool IsMaxContent() const { return type_ == kMaxContent; }
  bool IsMinIntrinsic() const { return type_ == kMinIntrinsic; }
  bool IsStretch() const { return type_ == kStretch; }
  bool IsFitContent() const { return type_ == kFitContent; }
  bool IsOverlapJoin() const { return type_ == kOverlapJoin; }

  // What layout takes the length for, where a calc-size() counts as its basis:
  // calc-size(auto, size * 2) is auto, and calc-size(any, 20%) no percentage.
  bool HasAuto() const;
  bool HasContentOrIntrinsic() const;
  bool HasAutoOrContentOrIntrinsic() const;
  bool HasPercent() const;
  bool HasPercentOrStretch() const;
  bool HasStretch() const;
  bool HasMinContent() const;
  bool HasMaxContent() const;
  bool HasMinIntrinsic() const { return IsMinIntrinsic(); }
  bool HasFitContent() const;
  // Whether the length is made of pixels and percentages alone.
  bool HasOnlyFixedAndPercent() const;

  // Whether AsCalculationValue() has a value, a calc-size() of a keyword among
  // them.
  bool CanConvertToCalculation() const {
    return IsFixed() || IsPercent() || IsCalculated();
  }
  // Whether the value may change with what percentages are of, also where
  // HasPercent() says no, as for calc-size(any, 20%).
  bool MayHavePercentDependence() const {
    return IsPercent() || IsCalculated();
  }

  // A calculation's pixels, where 100% is `max_value`.
  float NonNanCalculatedValue(float max_value,
                              const EvaluationInput& input) const;
  // The length `factor` times over, where 100% is `max_value` in a
  // calculation.
  Length Multiplied(float max_value, double factor) const;
  Length SubtractFromOneHundredPercent() const;
  Length Add(const Length& other) const;
  // The length at `progress` of the way from `from` to this one. Neither is a
  // keyword.
  Length Blend(const Length& from, double progress, ValueRange range) const;
  // The length at `factor` times the zoom, which a percentage keeps.
  Length Zoom(double factor) const;

 private:
  float value_ = 0;
  Type type_ = kAuto;
  bool quirk_ = false;
  scoped_refptr<const CalculationValue> calculation_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_LENGTH_H_
