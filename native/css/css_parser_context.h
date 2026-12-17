// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What CSS text is parsed in: the mode, the URL that its URLs resolve
// against, and what the document that holds it allows.
//
// It does not change once made. Where Blink overrides the mode of a context
// for part of a style sheet, WithMode() makes another one.
//
// Known Gap: it does not hold the referrer of the style sheet, the world of
// the script that made it, or the restriction to data: URLs that the sheets of
// some embedders have, as nothing here fetches what a value names.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_context.h
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_context.cc

#ifndef MITTO_CSS_CSS_PARSER_CONTEXT_H_
#define MITTO_CSS_CSS_PARSER_CONTEXT_H_

#include <string>
#include <string_view>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_parser_mode.h"
#include "url/gurl.h"

namespace mitto {

class CssParserContext : public base::RefCounted<CssParserContext> {
 public:
  struct Options {
    // With the stable features.
    Options();
    explicit Options(const bindings::RuntimeFeatureSet& features);
    Options(const Options&);
    Options& operator=(const Options&);
    ~Options();

    bool operator==(const Options&) const;

    // The features that the Page has on.
    bindings::RuntimeFeatureSet features;
    CssParserMode mode = CssParserMode::kHtmlStandardMode;
    // Empty for a context with no URL, where only absolute ones resolve.
    GURL base_url;
    // The canonical name of the encoding that a URL's query goes in, or empty
    // for UTF-8.
    std::string encoding;
    // Whether script may read the rules:
    // https://drafts.csswg.org/cssom/#concept-css-style-sheet-origin-clean-flag
    bool origin_clean = true;
    bool is_html_document = false;
    bool is_secure_context = false;
  };

  explicit CssParserContext(Options options);
  CssParserContext(const CssParserContext&) = delete;
  CssParserContext& operator=(const CssParserContext&) = delete;

  bool operator==(const CssParserContext& other) const;

  const Options& options() const { return options_; }
  const bindings::RuntimeFeatureSet& features() const {
    return options_.features;
  }
  CssParserMode mode() const { return options_.mode; }
  const GURL& BaseUrl() const { return options_.base_url; }
  const std::string& Encoding() const { return options_.encoding; }
  bool IsOriginClean() const { return options_.origin_clean; }
  bool IsHtmlDocument() const { return options_.is_html_document; }
  bool IsSecureContext() const { return options_.is_secure_context; }

  // Whether a value is for an element, which sibling-index(),
  // sibling-count() and random() need.
  bool InElementContext() const;

  // This context, or a copy of it in `mode`.
  scoped_refptr<const CssParserContext> WithMode(CssParserMode mode) const;

  // `url` resolved against the base URL. See ResolveCssUrl().
  GURL CompleteUrl(std::u16string_view url) const;

 private:
  friend class base::RefCounted<CssParserContext>;
  ~CssParserContext();

  const Options options_;
};

// The context of a value that is in no style sheet: no base URL, and the
// features that Chrome has on.
const CssParserContext* DefaultCssParserContext();

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PARSER_CONTEXT_H_
