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
//
// The style sheets that Chrome itself brings, which give every element its
// style before the page's own rules do:
// https://html.spec.whatwg.org/multipage/rendering.html
//
// Left out are the sheets that apply to nothing in a Page: those of fullscreen
// elements, of view-source: and of the controls and the text tracks of media,
// and those of pseudo-elements behind features that Chrome has off.
//
// Upstream: third_party/blink/renderer/core/css/css_default_style_sheets.h
// Upstream: third_party/blink/renderer/core/css/css_default_style_sheets.cc
// Upstream: third_party/blink/renderer/core/layout/layout_theme.cc

#ifndef MITTO_STYLE_DEFAULT_STYLE_SHEETS_H_
#define MITTO_STYLE_DEFAULT_STYLE_SHEETS_H_

#include <stdint.h>

#include <array>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/style/counter_style_map.h"
#include "mitto/style/rule_set.h"

namespace mitto {

enum class DefaultStyleSheet : uint8_t {
  // HTML's elements, and every pseudo-element.
  kHtml,
  // What documents in quirks mode have besides.
  kQuirks,
  kSvg,
  // What forced colors mode has besides, for any element, and what of SVG's
  // sheet is for that mode alone.
  kForcedColors,
  kForcedColorsSvg,
  kMathMl,
  // <geolocation> and its kin.
  kCapabilityElement,
  // The document that shows JSON.
  kJsonDocument,
  // Pseudo-elements.
  kMarker,
  kScrollButton,
  kScrollMarker,
  kViewTransition,
  kMaxValue = kViewTransition,
};

// One for all documents of a Page.
class DefaultStyleSheets {
 public:
  explicit DefaultStyleSheets(const bindings::RuntimeFeatureSet& features);
  DefaultStyleSheets(const DefaultStyleSheets&) = delete;
  DefaultStyleSheets& operator=(const DefaultStyleSheets&) = delete;
  ~DefaultStyleSheets();

  // The rules of `sheet`, which is parsed when it is first asked for.
  const scoped_refptr<const RuleSet>& Rules(DefaultStyleSheet sheet);
  // Those of `text`, a style sheet that the browser makes for a document.
  scoped_refptr<const RuleSet> RulesOf(std::u16string_view text) const;
  // The counter styles that every document has.
  const scoped_refptr<const CounterStyleMap>& CounterStyles() const {
    return counter_styles_;
  }

 private:
  scoped_refptr<const RuleSet> Parse(std::u16string_view text,
                                     std::string_view media_type) const;

  const bindings::RuntimeFeatureSet features_;
  const scoped_refptr<const CounterStyleMap> counter_styles_;
  std::array<scoped_refptr<const RuleSet>,
             static_cast<size_t>(DefaultStyleSheet::kMaxValue) + 1>
      rules_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_DEFAULT_STYLE_SHEETS_H_
