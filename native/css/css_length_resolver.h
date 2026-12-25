// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What relative lengths, and what depends on the element that a value is for,
// resolve against.
//
// Upstream: third_party/blink/renderer/core/css/css_length_resolver.h
// Upstream: third_party/blink/renderer/core/css/css_length_resolver.cc

#ifndef MITTO_CSS_CSS_LENGTH_RESOLVER_H_
#define MITTO_CSS_CSS_LENGTH_RESOLVER_H_

#include <optional>

#include "base/functional/callback.h"
#include "mitto/css/css_token.h"

namespace mitto {

class CssRandomKey;
struct CssAnchorQuery;

class CssLengthResolver {
 public:
  virtual ~CssLengthResolver();

  // A length in `unit` in pixels, with the zoom in them.
  double ComputedPixels(double value, CssUnit unit) const;

  float zoom() const { return zoom_; }

  // What sibling-index() and sibling-count() are for the element, if there is
  // one.
  virtual std::optional<double> SiblingIndex() const;
  virtual std::optional<double> SiblingCount() const;
  // The number from 0 up to 1 that a random() of `key`, which no author fixed,
  // goes by, if there is an element.
  virtual std::optional<double> RandomBaseValue(const CssRandomKey& key) const;
  // What a value that asks for a place or a size of an anchor comes to, in
  // pixels with the zoom in them, or nullopt where its fallback counts.
  // `percentage` is that of a side that is one.
  virtual std::optional<double> EvaluateAnchor(const CssAnchorQuery& query,
                                               float percentage) const;

 protected:
  // Which viewport a unit such as vw, svw, lvw or dvw takes.
  enum class Viewport { kDefault, kSmall, kLarge, kDynamic };

  explicit CssLengthResolver(float zoom);
  CssLengthResolver(const CssLengthResolver&);
  CssLengthResolver& operator=(const CssLengthResolver&);

  // One of a unit that a font or a line has, such as em, with the zoom in it,
  // as a font may have one of its own in its sizes.
  virtual double FontRelativeSize(CssUnit unit) const = 0;
  // In CSS pixels.
  virtual double ViewportWidth(Viewport viewport) const = 0;
  virtual double ViewportHeight(Viewport viewport) const = 0;
  virtual double ContainerWidth() const = 0;
  virtual double ContainerHeight() const = 0;
  virtual bool IsHorizontalWritingMode() const = 0;

 private:
  // The sides that a unit such as vw, vh, vi, vb, vmin or vmax goes by.
  enum class Side { kWidth, kHeight, kInline, kBlock, kMin, kMax };

  // Of a viewport, or of the query container for nullopt.
  double SideOf(std::optional<Viewport> viewport, Side side) const;

  float zoom_;
};

// Resolves against sizes that are known beforehand, in horizontal text at a
// zoom of 1, as for a media query or the `sizes` of an image.
class CssFixedLengthResolver final : public CssLengthResolver {
 public:
  struct Sizes {
    Sizes();
    Sizes(const Sizes&);
    Sizes& operator=(const Sizes&);
    ~Sizes();

    double em = 16;
    double rem = 16;
    double ex = 8;
    double rex = 8;
    double ch = 8;
    double rch = 8;
    double ic = 16;
    double ric = 16;
    double cap = 0;
    double rcap = 0;
    double lh = 0;
    double rlh = 0;
    // Gives each of the above but em and rem in place of them, if it is not
    // null, once a length asks for one.
    base::RepeatingCallback<double(CssUnit)> of_font;
    // The viewport, which the small, large and dynamic viewports and a media
    // query's container all equal in a desktop window.
    double viewport_width = 0;
    double viewport_height = 0;
    // Of the element that the value is for, if it has one.
    std::optional<double> sibling_index;
    std::optional<double> sibling_count;
  };

  explicit CssFixedLengthResolver(const Sizes& sizes);
  CssFixedLengthResolver(const CssFixedLengthResolver&);
  CssFixedLengthResolver& operator=(const CssFixedLengthResolver&);
  ~CssFixedLengthResolver() override;

  std::optional<double> SiblingIndex() const override;
  std::optional<double> SiblingCount() const override;

 private:
  double FontRelativeSize(CssUnit unit) const override;
  double ViewportWidth(Viewport viewport) const override;
  double ViewportHeight(Viewport viewport) const override;
  double ContainerWidth() const override;
  double ContainerHeight() const override;
  bool IsHorizontalWritingMode() const override;

  Sizes sizes_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_LENGTH_RESOLVER_H_
