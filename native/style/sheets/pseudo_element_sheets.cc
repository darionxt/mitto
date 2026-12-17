// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/marker.css
// Upstream: third_party/blink/renderer/core/css/scroll_button.css
// Upstream: third_party/blink/renderer/core/css/scroll_marker.css
// Upstream: third_party/blink/renderer/core/css/transition.css

#include "mitto/style/sheets/sheets.h"

namespace mitto::sheets {

const char kMarkerSheet[] = R"css(
::marker, ::before::marker, ::after::marker {
  unicode-bidi: isolate;
  font-variant-numeric: tabular-nums;
  text-transform: none;
  text-indent: 0 !important;
  text-align: start !important;
  text-align-last: auto !important;
}
)css";

const char kScrollButtonSheet[] = R"css(
::scroll-button(*) {
  appearance: auto;
  -internal-align-content-block: center;
  margin: 0__qem;
  font: -webkit-small-control;
  text-rendering: auto;
  letter-spacing: normal;
  word-spacing: normal;
  line-height: normal;
  text-transform: none;
  text-indent: 0;
  text-shadow: none;
  display: inline-block;
  text-align: center;
  cursor: default;
  padding-block: 1px;
  padding-inline: 6px;
  border: 2px outset ButtonBorder;
  box-sizing: border-box;
  background-color: ButtonFace;
  color: ButtonText;
  align-items: flex-start;
}

::scroll-button(*):disabled {
  background-color: light-dark(rgba(239, 239, 239, 0.3), rgba(19, 1, 1, 0.3));
  border-color: light-dark(rgba(118, 118, 118, 0.3), rgba(195, 195, 195, 0.3));
  color: light-dark(rgba(16, 16, 16, 0.3), rgba(255, 255, 255, 0.3));
}

::scroll-button(*):active {
  border-style: inset;
}

::scroll-button(*):active:disabled {
  border-style: outset;
}

::scroll-button(*):focus-visible {
  outline: auto 1px -webkit-focus-ring-color;
}
)css";

const char kScrollMarkerSheet[] = R"css(
::scroll-marker,
::column::scroll-marker {
  color: -webkit-link;
  text-decoration: underline;
  cursor: pointer;
}

::scroll-marker:active,
::column::scroll-marker:active {
  color: -webkit-activelink
}

::scroll-marker:focus-visible,
::column::scroll-marker:focus-visible {
  outline: auto 1px -webkit-focus-ring-color;
  outline-offset: 1px;
}
)css";

const char kViewTransitionSheet[] = R"css(
@namespace "http://www.w3.org/1999/xhtml";

::view-transition {
  position: absolute;
  inset: 0;
}

::view-transition-group(*) {
  position: absolute;
  top: 0;
  left: 0;

  animation-duration: 0.25s;
  animation-fill-mode: both;
}

::view-transition-image-pair(*) {
  position: absolute;
  inset: 0;
}

::view-transition-old(*),
::view-transition-new(*) {
  position: absolute;
  display: block;
  inset-block-start: 0;
  inline-size: 100%;
  block-size: auto;
}

::view-transition-image-pair(*),
::view-transition-old(*),
::view-transition-new(*),
::view-transition-group-children(*) {
  animation-duration: inherit;
  animation-fill-mode: inherit;
  animation-delay: inherit;
  animation-timing-function: inherit;
  animation-iteration-count: inherit;
  animation-direction: inherit;
  animation-play-state: inherit;
}

::view-transition-group-children(*) {
  position: absolute;
  inset: 0;
  border-style: solid;
  border-color: transparent;
}

::view-transition-group-children(*) {
  animation-duration: inherit;
  animation-fill-mode: inherit;
}
)css";

}  // namespace mitto::sheets
