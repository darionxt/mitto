// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What an image shows that has nothing to show, as Blink's
// HTMLImageFallbackHelper has it: a shadow tree of the user agent's with an
// icon and the element's alternative text, in a box of the size that the page
// gives the image, or in none at all.
//
// Upstream: third_party/blink/renderer/core/html/html_image_fallback_helper.h
// Upstream: third_party/blink/renderer/core/html/html_image_fallback_helper.cc

#ifndef MITTO_DOM_HTML_IMAGE_FALLBACK_HELPER_H_
#define MITTO_DOM_HTML_IMAGE_FALLBACK_HELPER_H_

namespace mitto {

class ComputedStyleBuilder;
class HTMLElement;

// Puts the tree into the element's shadow root of the user agent's, which it
// makes if there is none.
void CreateAltTextShadowTree(HTMLElement& element);

// The element's alternative text may be another one, which the tree shows, if
// there is one.
void UpdateAltText(HTMLElement& element);

// HTMLImageFallbackHelper::AdjustHostStyle(), for an element that shows the
// tree.
void AdjustHostStyleForAltText(const HTMLElement& element,
                               ComputedStyleBuilder& builder);

}  // namespace mitto

#endif  // MITTO_DOM_HTML_IMAGE_FALLBACK_HELPER_H_
