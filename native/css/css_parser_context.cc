// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_parser_context.h"

#include <utility>

#include "base/no_destructor.h"
#include "mitto/css/css_url_data.h"

namespace mitto {

namespace {

bool IsSameReferrer(const CssReferrer* a, const CssReferrer* b) {
  return a == b ||
         (a && b && a->referrer == b->referrer && a->policy == b->policy);
}

}  // namespace

CssImageNames::Pause::Pause(CssImageNames& names)
    : reset_(&names.is_paused_, true) {}

CssImageNames::Pause::~Pause() = default;

CssImageNames::CssImageNames(base::RepeatingClosure on_new_name)
    : on_new_name_(std::move(on_new_name)) {}

CssImageNames::~CssImageNames() = default;

void CssImageNames::DidNameImage() {
  if (is_paused_) {
    return;
  }
  has_names_ = true;
  if (!std::exchange(has_new_names_, true)) {
    on_new_name_.Run();
  }
}

CssAnimationUse::CssAnimationUse(base::OnceClosure on_use)
    : on_use_(std::move(on_use)) {}

CssAnimationUse::~CssAnimationUse() = default;

void CssAnimationUse::DidUseAnimation() {
  if (on_use_) {
    std::move(on_use_).Run();
  }
}

CssParserContext::Options::Options()
    : Options(bindings::RuntimeFeatureSet::Stable()) {}
CssParserContext::Options::Options(const bindings::RuntimeFeatureSet& features)
    : features(features) {}
CssParserContext::Options::Options(const Options&) = default;
CssParserContext::Options& CssParserContext::Options::operator=(
    const Options&) = default;
CssParserContext::Options::~Options() = default;

bool CssParserContext::Options::operator==(const Options& other) const {
  // The features are the Page's, whatever the context.
  return mode == other.mode && base_url == other.base_url &&
         encoding == other.encoding &&
         IsSameReferrer(referrer.get(), other.referrer.get()) &&
         origin_clean == other.origin_clean &&
         is_html_document == other.is_html_document &&
         is_secure_context == other.is_secure_context;
}

CssParserContext::CssParserContext(Options options)
    : options_(std::move(options)) {}

CssParserContext::~CssParserContext() = default;

bool CssParserContext::operator==(const CssParserContext& other) const {
  return options_ == other.options_;
}

bool CssParserContext::InElementContext() const {
  switch (mode()) {
    case CssParserMode::kCssFontFaceRuleMode:
    case CssParserMode::kCssPropertyRuleMode:
    case CssParserMode::kCssFontPaletteValuesRuleMode:
    case CssParserMode::kCssCounterStyleRuleMode:
      return false;
    case CssParserMode::kHtmlStandardMode:
    case CssParserMode::kHtmlQuirksMode:
    case CssParserMode::kSvgAttributeMode:
    case CssParserMode::kCssKeyframeRuleMode:
    case CssParserMode::kCssPositionTryRuleMode:
    case CssParserMode::kCssFunctionDescriptorsMode:
    case CssParserMode::kUaSheetMode:
      return true;
  }
}

scoped_refptr<const CssParserContext> CssParserContext::WithMode(
    CssParserMode mode) const {
  if (mode == options_.mode) {
    return this;
  }
  Options options = options_;
  options.mode = mode;
  return base::MakeRefCounted<CssParserContext>(std::move(options));
}

void CssParserContext::DidNameFontSource() const {
  if (options_.on_font_source) {
    options_.on_font_source.Run();
  }
}

void CssParserContext::DidNameScrollSnapping() const {
  if (options_.on_scroll_snapping) {
    options_.on_scroll_snapping.Run();
  }
}

void CssParserContext::DidNameScrollState() const {
  if (options_.on_scroll_state) {
    options_.on_scroll_state.Run();
  }
}

void CssParserContext::DidNameDisplayLock() const {
  if (options_.on_display_lock) {
    options_.on_display_lock.Run();
  }
}

void CssParserContext::DidNameImage() const {
  if (options_.image_names) {
    options_.image_names->DidNameImage();
  }
}

void CssParserContext::DidUseAnimation() const {
  if (options_.animation_use) {
    options_.animation_use->DidUseAnimation();
  }
}

GURL CssParserContext::CompleteUrl(std::u16string_view url) const {
  return ResolveCssUrl(options_.base_url, url, options_.encoding);
}

const CssParserContext* DefaultCssParserContext() {
  static const base::NoDestructor<scoped_refptr<const CssParserContext>>
      context(
          base::MakeRefCounted<CssParserContext>(CssParserContext::Options()));
  return context->get();
}

}  // namespace mitto
