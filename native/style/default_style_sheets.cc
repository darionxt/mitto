// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
// Copyright (C) 2013 Google Inc. All rights reserved.
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
// This file is part of the theme implementation for form controls in WebCore.
//
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2012 Apple Computer, Inc.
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

#include "mitto/style/default_style_sheets.h"

#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/media_query_evaluator.h"
#include "mitto/css/media_values.h"
#include "mitto/css/style_sheet_rules.h"
#include "mitto/style/counter_style_map.h"
#include "mitto/style/default_style_sheet_texts.h"

namespace mitto {

namespace {

using bindings::RuntimeFeature;

std::string TextOf(DefaultStyleSheet sheet,
                   const bindings::RuntimeFeatureSet& features) {
  switch (sheet) {
    case DefaultStyleSheet::kHtml:
      return features.IsEnabled(RuntimeFeature::kInputMultipleFieldsUI)
                 ? base::StrCat({kHtmlSheet, kInputMultipleFieldsSheet})
                 : kHtmlSheet;
    case DefaultStyleSheet::kForcedColors:
      return kForcedColorsSheet;
    case DefaultStyleSheet::kQuirks:
      return kQuirksSheet;
    case DefaultStyleSheet::kSvg:
    case DefaultStyleSheet::kForcedColorsSvg:
      return kSvgSheet;
    case DefaultStyleSheet::kMathMl:
      return kMathmlSheet;
    case DefaultStyleSheet::kCapabilityElement:
      return kCapabilityElementSheet;
    case DefaultStyleSheet::kJsonDocument:
      return kJsonDocumentSheet;
    case DefaultStyleSheet::kMarker:
      return kMarkerSheet;
    case DefaultStyleSheet::kScrollButton:
      return kScrollButtonSheet;
    case DefaultStyleSheet::kScrollMarker:
      return kScrollMarkerSheet;
    case DefaultStyleSheet::kViewTransition:
      return kTransitionSheet;
  }
}

// The type of the medium that the sheet's @media rules are for, as ScreenEval()
// and ForcedColorsEval() have it. Nothing else of the medium counts.
std::string_view MediaTypeOf(DefaultStyleSheet sheet) {
  return sheet == DefaultStyleSheet::kForcedColors ||
                 sheet == DefaultStyleSheet::kForcedColorsSvg
             ? "ua-forced-colors"
             : "screen";
}

}  // namespace

DefaultStyleSheets::DefaultStyleSheets(
    const bindings::RuntimeFeatureSet& features)
    : features_(features),
      counter_styles_(base::MakeRefCounted<CounterStyleMap>(features)) {}
DefaultStyleSheets::~DefaultStyleSheets() = default;

const scoped_refptr<const RuleSet>& DefaultStyleSheets::Rules(
    DefaultStyleSheet sheet) {
  scoped_refptr<const RuleSet>& rules = rules_[static_cast<size_t>(sheet)];
  if (!rules) {
    rules =
        Parse(base::ASCIIToUTF16(TextOf(sheet, features_)), MediaTypeOf(sheet));
  }
  return rules;
}

scoped_refptr<const RuleSet> DefaultStyleSheets::RulesOf(
    std::u16string_view text) const {
  return Parse(text, "screen");
}

scoped_refptr<const RuleSet> DefaultStyleSheets::Parse(
    std::u16string_view text,
    std::string_view media_type) const {
  CssParserContext::Options options;
  options.features = features_;
  options.mode = CssParserMode::kUaSheetMode;
  const std::unique_ptr<StyleSheetRules> parsed = ParseStyleSheet(
      text, base::MakeRefCounted<CssParserContext>(std::move(options)));
  MediaValues values;
  values.media_type = media_type;
  return base::MakeRefCounted<RuleSet>(StyleSheetWithImports(parsed.get()),
                                       MediaQueryEvaluator(values));
}

}  // namespace mitto
