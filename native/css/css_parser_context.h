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
// Known Gap: it does not hold the world of the script that made it, or the
// restriction to data: URLs that the sheets of some embedders have.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_context.h
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_context.cc

#ifndef MITTO_CSS_CSS_PARSER_CONTEXT_H_
#define MITTO_CSS_CSS_PARSER_CONTEXT_H_

#include <string>
#include <string_view>

#include "base/auto_reset.h"
#include "base/functional/callback.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_url_data.h"
#include "url/gurl.h"

namespace mitto {

// Whether the CSS of a document names an image, which the document then brings
// its styles up to date for. One that names none pays for none.
class CssImageNames : public base::RefCounted<CssImageNames> {
 public:
  // Nothing that is parsed meanwhile names an image, as while a style is
  // resolved: what a var() stands for was named as its own text was parsed.
  class [[nodiscard]] Pause {
    STACK_ALLOCATED();

   public:
    explicit Pause(CssImageNames& names);
    Pause(const Pause&) = delete;
    Pause& operator=(const Pause&) = delete;
    ~Pause();

   private:
    const base::AutoReset<bool> reset_;
  };

  // `on_new_name` runs at the first name, and at the first after each
  // ForgetNewNames(). That may be while text is parsed, so it only asks for
  // something later.
  explicit CssImageNames(base::RepeatingClosure on_new_name);
  CssImageNames(const CssImageNames&) = delete;
  CssImageNames& operator=(const CssImageNames&) = delete;

  void DidNameImage();
  bool HasNames() const { return has_names_; }
  bool HasNewNames() const { return has_new_names_; }
  void ForgetNewNames() { has_new_names_ = false; }

 private:
  friend class base::RefCounted<CssImageNames>;
  ~CssImageNames();

  const base::RepeatingClosure on_new_name_;
  bool has_names_ = false;
  bool has_new_names_ = false;
  bool is_paused_ = false;
};

// Hears whether the CSS of a document may start an animation or a transition.
class CssAnimationUse : public base::RefCounted<CssAnimationUse> {
 public:
  // `on_use` runs the first time. Neither the text that is parsed nor the
  // script's animation has changed anything by then.
  explicit CssAnimationUse(base::OnceClosure on_use);

  void DidUseAnimation();
  bool HasUse() const { return !on_use_; }

 private:
  friend class base::RefCounted<CssAnimationUse>;
  ~CssAnimationUse();

  base::OnceClosure on_use_;
};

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
    // Null for none.
    scoped_refptr<const CssReferrer> referrer;
    // Null where no document shows what the text says.
    scoped_refptr<CssImageNames> image_names;
    // Runs at each source of an @font-face rule. That is while text is parsed,
    // so it only asks for something later. Null for no one that asks.
    base::RepeatingClosure on_font_source;
    // Told of each animation-name but `none`. May be null too.
    scoped_refptr<CssAnimationUse> animation_use;
    // The same at each declaration by which a layout may scroll something.
    base::RepeatingClosure on_scroll_snapping;
    // The same at each scroll-state() of an @container rule.
    base::RepeatingClosure on_scroll_state;
    // The same at each declaration that may have an element skip its contents
    // while nobody sees them, or remember its size.
    base::RepeatingClosure on_display_lock;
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
  const scoped_refptr<const CssReferrer>& Referrer() const {
    return options_.referrer;
  }
  bool IsOriginClean() const { return options_.origin_clean; }
  bool IsHtmlDocument() const { return options_.is_html_document; }
  bool IsSecureContext() const { return options_.is_secure_context; }

  // Whether a value is for an element, which sibling-index(),
  // sibling-count() and random() need.
  bool InElementContext() const;

  // This context, or a copy of it in `mode`.
  scoped_refptr<const CssParserContext> WithMode(CssParserMode mode) const;

  // The text names an image, or may name one once a var() has a value.
  void DidNameImage() const;
  // The text names a font by a url() or local() of an @font-face rule.
  void DidNameFontSource() const;
  // The text names an animation, gives transitions a time, or has a style that
  // they start from, or may do so in the same way.
  void DidUseAnimation() const;
  // The text has a `scroll-snap-type` or a `scroll-initial-target`.
  void DidNameScrollSnapping() const;
  // The text has a query for the scroll-state() of a container.
  void DidNameScrollState() const;
  // The text has a declaration for which MayLockDisplay() holds.
  void DidNameDisplayLock() const;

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
