// The default style sheet used to render HTML.
//
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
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
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/html/resources/html.css
// Upstream: third_party/blink/renderer/core/html/resources/input_multiple_fields.css

#include "mitto/style/sheets/sheets.h"

namespace mitto::sheets {

const char kHtmlSheet[] = R"css(
@namespace "http://www.w3.org/1999/xhtml";

html {
    display: block;
}

:root {
    view-transition-name: root;
}

:active-view-transition {
    view-transition-name: root;
}

:active-view-transition:not(:root) {
  view-transition-group: contain;
}

@keyframes -ua-view-transition-fade-in {
  from { opacity: 0; }
}

@keyframes -ua-view-transition-fade-out {
  to { opacity: 0; }
}

@keyframes -ua-mix-blend-mode-plus-lighter {
  from { mix-blend-mode: plus-lighter }
  to { mix-blend-mode: plus-lighter }
}

body {
    display: block;
    margin: 8px;
}

body:-webkit-full-page-media {
    background-color: rgb(0, 0, 0)
}

p {
    display: block;
    margin-block-start: 1__qem;
    margin-block-end: 1__qem;
    margin-inline-start: 0;
    margin-inline-end: 0;
}

div {
    display: block
}

article, aside, footer, header, hgroup, main, nav, search, section {
    display: block
}

marquee {
    display: inline-block;
    width: -webkit-fill-available;
}

address {
    display: block
}

blockquote {
    display: block;
    margin-block-start: 1__qem;
    margin-block-end: 1em;
    margin-inline-start: 40px;
    margin-inline-end: 40px;
}

figcaption {
    display: block
}

figure {
    display: block;
    margin-block-start: 1em;
    margin-block-end: 1em;
    margin-inline-start: 40px;
    margin-inline-end: 40px;
}

q {
    display: inline
}

q:before {
    content: open-quote;
}

q:after {
    content: close-quote;
}

center {
    display: block;

    text-align: -webkit-center
}

hr {
    display: block;
    overflow: hidden;
    margin-block-start: 0.5em;
    margin-block-end: 0.5em;
    margin-inline-start: auto;
    margin-inline-end: auto;
    border-style: inset;
    border-width: 1px;
    color: gray;
}

map {
    display: inline
}

video {
    object-fit: contain;
}

video:-webkit-full-page-media {
    margin: auto;
    position: absolute;
    top: 0;
    right: 0;
    bottom: 0;
    left: 0;
    max-height: 100%;
    max-width: 100%;
}

audio:not([controls]) {
  display: none !important;
}

audio {
  width: 300px;
  height: 54px;
}

video, canvas, img {
  overflow: clip;
  overflow-clip-margin: content-box;
}

iframe, embed, object, fencedframe {
   overflow: clip !important;
   overflow-clip-margin: content-box !important;
}

h1 {
    display: block;
    font-size: 2em;
    margin-block-start: 0.67__qem;
    margin-block-end: 0.67em;
    margin-inline-start: 0;
    margin-inline-end: 0;
    font-weight: bold
}

h2 {
    display: block;
    font-size: 1.5em;
    margin-block-start: 0.83__qem;
    margin-block-end: 0.83em;
    margin-inline-start: 0;
    margin-inline-end: 0;
    font-weight: bold
}

h3 {
    display: block;
    font-size: 1.17em;
    margin-block-start: 1__qem;
    margin-block-end: 1em;
    margin-inline-start: 0;
    margin-inline-end: 0;
    font-weight: bold
}

h4 {
    display: block;
    margin-block-start: 1.33__qem;
    margin-block-end: 1.33em;
    margin-inline-start: 0;
    margin-inline-end: 0;
    font-weight: bold
}

h5 {
    display: block;
    font-size: .83em;
    margin-block-start: 1.67__qem;
    margin-block-end: 1.67em;
    margin-inline-start: 0;
    margin-inline-end: 0;
    font-weight: bold
}

h6 {
    display: block;
    font-size: .67em;
    margin-block-start: 2.33__qem;
    margin-block-end: 2.33em;
    margin-inline-start: 0;
    margin-inline-end: 0;
    font-weight: bold
}

table {
    display: table;
    box-sizing: border-box;
    border-spacing: 2px;
    border-collapse: separate;
    text-indent: initial;
    @supports not blink-feature(TableDefaultBorderColorCurrentColor) {
        border-color: gray;
    }
}

thead {
    display: table-header-group;
    vertical-align: middle;
    border-color: inherit
}

tbody {
    display: table-row-group;
    vertical-align: middle;
    border-color: inherit
}

tfoot {
    display: table-footer-group;
    vertical-align: middle;
    border-color: inherit
}

table > tr {
    vertical-align: middle;
}

col {
    display: table-column
}

colgroup {
    display: table-column-group
}

tr {
    display: table-row;
    vertical-align: inherit;
    border-color: inherit
}

td, th {
    display: table-cell;
    vertical-align: inherit;
}

td:not(table td),
th:not(table th) {
  padding: 1px;
}

th {
    font-weight: bold;
    text-align: -internal-center
}

caption {
    display: table-caption;
    text-align: -webkit-center
}

ul, menu, dir {
    display: block;
    list-style-type: disc;
    margin-block-start: 1__qem;
    margin-block-end: 1em;
    padding-inline-start: 40px
}

ol {
    display: block;
    list-style-type: decimal;
    margin-block-start: 1__qem;
    margin-block-end: 1em;
    padding-inline-start: 40px
}

li {
    display: list-item;
    text-align: match-parent;
}

:is(dir, dl, menu, ol, ul) dir,
:is(dir, dl, menu, ol, ul) dl,
:is(dir, dl, menu, ol, ul) menu,
:is(dir, dl, menu, ol, ul) ol,
:is(dir, dl, menu, ol, ul) ul {
    margin-block-start: 0;
    margin-block-end: 0;
}

:is(dir, menu, ol, ul) dir,
:is(dir, menu, ol, ul) menu,
:is(dir, menu, ol, ul) ul {
    list-style-type: circle
}

:is(dir, menu, ol, ul) :is(dir, menu, ol, ul) dir,
:is(dir, menu, ol, ul) :is(dir, menu, ol, ul) menu,
:is(dir, menu, ol, ul) :is(dir, menu, ol, ul) ul {
    list-style-type: square
}

dd {
    display: block;
    margin-inline-start: 40px
}

dl {
    display: block;
    margin-block-start: 1__qem;
    margin-block-end: 1em;
}

dt {
    display: block
}

form {
    display: block;
    margin-top: 0__qem;
}

:-webkit-any(table, thead, tbody, tfoot, tr) > form:-internal-is-html {
  display: none !important;
}

label {
    cursor: default;
}

fieldset {
    display: block;
    margin-inline: 2px;
    border: groove 2px ThreeDFace;
    padding-block: 0.35em 0.625em;
    padding-inline: 0.75em;
    min-inline-size: min-content;
}

legend {
    display: block;
    padding-inline: 2px;
}

legend[align=left i] {
    justify-self: left;
}

legend[align=center i] {
    justify-self: center;
}

legend[align=right i] {
    justify-self: right;
}

button {
    appearance: auto;
    -internal-align-content-block: center;
}

input, textarea, select, button {
    margin: 0__qem;
    font: -webkit-small-control;
    text-rendering: auto;
    color: FieldText;
    letter-spacing: normal;
    word-spacing: normal;
    line-height: normal;
    text-transform: none;
    text-indent: 0;
    text-shadow: none;
    display: inline-block;
    text-align: start;
}
@supports blink-feature(AppearanceBase) {

  input {
    margin: -internal-auto-base(0__qem, unset);

    text-rendering: -internal-auto-base(auto, unset);
    letter-spacing: -internal-auto-base(normal, unset);
    word-spacing: -internal-auto-base(normal, unset);
    line-height: -internal-auto-base(normal, unset);
    text-shadow: -internal-auto-base(none, unset);

  }

  input, textarea, button {
    color: -internal-auto-base(FieldText, inherit);
    font: -internal-auto-base(-webkit-small-control, inherit);
  }
}

textarea {
    appearance: auto;
    column-count: initial !important;
    -webkit-rtl-ordering: logical;
    cursor: text;
    white-space: pre-wrap;
    word-wrap: break-word;
    font-family: monospace;

    @supports not blink-feature(AppearanceBase) {
        border: 1px solid light-dark(#767676, #858585);
        background-color: Field;
        resize: -internal-textarea-auto;
        padding: 2px;
    }

    @supports blink-feature(AppearanceBase) {
        border: 1px solid -internal-auto-base(light-dark(#767676, #858585), currentColor);
        background-color: -internal-auto-base(Field, transparent);
        resize: -internal-auto-base(-internal-textarea-auto, none);
        padding: -internal-auto-base(2px, unset);
        box-sizing: -internal-auto-base(content-box, border-box);
    }
}

input {
    appearance: auto;
    cursor: text;
    @supports blink-feature(AppearanceBase) {
        padding: -internal-auto-base(1px 0, unset);
        border: -internal-auto-base(2px inset light-dark(#767676, #858585), 1px solid);
        -webkit-rtl-ordering: -internal-auto-base(logical, unset);
        background-color: -internal-auto-base(Field, transparent);
        box-sizing: -internal-auto-base(content-box, border-box);
    }
    @supports not blink-feature(AppearanceBase) {
        padding: 1px 0;
        border: 2px inset light-dark(#767676, #858585);
        -webkit-rtl-ordering: logical;
        background-color: Field;
    }
}

input:not([type="file" i], [type="image" i], [type="checkbox" i], [type="radio" i]) {
    -internal-align-content-block: center;
}

input[type="search" i] {
    appearance: auto;
    box-sizing: border-box;
}

input::-webkit-textfield-decoration-container {
    display: flex !important;
    align-items: center;
    -webkit-user-modify: read-only !important;
    content: none !important;
    writing-mode: inherit !important;
}

input[type="search" i]::-webkit-search-cancel-button {
    appearance: auto;
    display: block;
    cursor: default;
    flex: none;
    -webkit-user-modify: read-only !important;
    margin-inline-start: 1px;
    margin-inline-end: 3px;
    opacity: 0;
    pointer-events: none;
    user-select: none !important;

    @supports blink-feature(AppearanceBase) {

        display: -internal-auto-base(revert-rule, none) !important;
    }
}

input[type="search" i]:enabled:read-write:-webkit-any(:focus,:hover)::-webkit-search-cancel-button {
    opacity: 1;
    pointer-events: auto;
}

@supports not blink-feature(AppearanceBase) {
  input,
  input[type="email" i],
  input[type="number" i],
  input[type="password" i],
  input[type="search" i],
  input[type="tel" i],
  input[type="text" i],
  input[type="url" i] {
    padding-block: 1px;
    padding-inline: 2px;
  }
}
@supports blink-feature(AppearanceBase) {
  input {
    padding-block: -internal-auto-base(1px, unset);
    padding-inline: -internal-auto-base(2px, unset);
  }
}

input[type="tel" i] {
  direction: ltr;
}

input::-webkit-inner-spin-button {
    appearance: auto;
    display: inline-block;
    cursor: default;
    flex: none;
    align-self: stretch;
    -webkit-user-modify: read-only !important;
    opacity: 0;
    pointer-events: none;

    @supports blink-feature(AppearanceBase) {

        display: -internal-auto-base(revert-rule, none) !important;
    }
}

input:enabled:read-write:-webkit-any(:focus,:hover)::-webkit-inner-spin-button {
    opacity: 1;
    pointer-events: auto;
}

::-webkit-input-placeholder {
    -webkit-text-security: none;
    color: #757575;
    direction: inherit !important;
    pointer-events: none !important;
    text-orientation: inherit !important;
    writing-mode: inherit !important;
}

input::-webkit-input-placeholder {
    text-overflow: inherit;
    line-height: initial !important;
    white-space: pre;
    word-wrap: normal;
    overflow: hidden;
    -webkit-user-modify: read-only !important;
}

input::-internal-input-suggested {
    text-overflow: inherit;
    white-space: nowrap;
    overflow: hidden;
}

textarea::-internal-input-suggested {
    max-inline-size: 100%;
    max-block-size: 100%;
    overflow: hidden;
}

input::-internal-input-suggested,
textarea::-internal-input-suggested {
    pointer-events: none !important;
}

@supports blink-feature(AutofillPreviewIgnoreAuthorFont) {
    input::-internal-input-suggested,
    textarea::-internal-input-suggested {
        font: -webkit-small-control !important;
    }
    select:not(:-internal-list-box):-internal-autofill-previewed,
    input::-internal-input-suggested,
    textarea::-internal-input-suggested {

        font-family: sans-serif !important;
    }
    textarea::-internal-input-suggested,
    input:-internal-autofill-previewed::-webkit-datetime-edit,
    input:-internal-autofill-previewed::-webkit-datetime-edit-ampm-field,
    input:-internal-autofill-previewed::-webkit-datetime-edit-day-field,
    input:-internal-autofill-previewed::-webkit-datetime-edit-hour-field,
    input:-internal-autofill-previewed::-webkit-datetime-edit-millisecond-field,
    input:-internal-autofill-previewed::-webkit-datetime-edit-minute-field,
    input:-internal-autofill-previewed::-webkit-datetime-edit-month-field,
    input:-internal-autofill-previewed::-webkit-datetime-edit-second-field,
    input:-internal-autofill-previewed::-webkit-datetime-edit-week-field,
    input:-internal-autofill-previewed::-webkit-datetime-edit-year-field,
    input:-internal-autofill-previewed::-webkit-datetime-edit-text,
    input:-internal-autofill-previewed::-webkit-datetime-edit-fields-wrapper {
        font-family: monospace !important;
    }
    input::-internal-input-suggested,
    textarea::-internal-input-suggested,
    select:not(:-internal-list-box):-internal-autofill-previewed,
    input:-internal-autofill-previewed::-webkit-datetime-edit,
    input:-internal-autofill-previewed::-webkit-datetime-edit-ampm-field,
    input:-internal-autofill-previewed::-webkit-datetime-edit-day-field,
    input:-internal-autofill-previewed::-webkit-datetime-edit-hour-field,
    input:-internal-autofill-previewed::-webkit-datetime-edit-millisecond-field,
    input:-internal-autofill-previewed::-webkit-datetime-edit-minute-field,
    input:-internal-autofill-previewed::-webkit-datetime-edit-month-field,
    input:-internal-autofill-previewed::-webkit-datetime-edit-second-field,
    input:-internal-autofill-previewed::-webkit-datetime-edit-week-field,
    input:-internal-autofill-previewed::-webkit-datetime-edit-year-field,
    input:-internal-autofill-previewed::-webkit-datetime-edit-text,
    input:-internal-autofill-previewed::-webkit-datetime-edit-fields-wrapper {

        font-feature-settings: normal !important;

        overflow: hidden !important;
        overflow-anchor: none;
    }

    input:-internal-autofill-previewed::-webkit-date-and-time-value {
        font-family: monospace !important;
        font-feature-settings: normal !important;
        overflow: hidden !important;
        overflow-anchor: none;
    }
}

@supports not blink-feature(AutofillPreviewIgnoreAuthorFont) {
    input::-internal-input-suggested,
    textarea::-internal-input-suggested {
        font: -webkit-small-control !important;

        @supports blink-feature(AutofillPreviewGenericFontFamily) {
          font-family: sans-serif !important;
        }

        font-feature-settings: normal !important;

        overflow: hidden !important;
        overflow-anchor: none;
    }
    textarea::-internal-input-suggested {
        font-family: monospace !important;
    }
}

input[type="password" i] {
    -webkit-text-security: disc !important;
}

input[type="password" i]::-internal-input-suggested:not(.reveal-password) {
    -webkit-text-security: disc !important;
}

input[type="password" i]::-internal-input-suggested.reveal-password {
    -webkit-text-security: none;
}

input[type="password" i]::-internal-reveal {
  width: 1.3em;
  height: 1.3em;
  cursor: default;
  flex: none;
  background-image: url("data:image/svg+xml;base64,PHN2ZyB3aWR0aD0iMjAiIGhlaWdodD0iMTYiIHZpZXdCb3g9IjAgMCAyMCAxNiIgZmlsbD0ibm9uZSIgeG1sbnM9Imh0dHA6Ly93d3cudzMub3JnLzIwMDAvc3ZnIj4NCjxwYXRoIGQ9Ik0xMCA0QzEwLjc4MTIgNCAxMS41NDE3IDQuMTAxNTYgMTIuMjgxMiA0LjMwNDY5QzEzLjAyMDggNC41MDc4MSAxMy43MjkyIDQuNzg5MDYgMTQuNDA2MiA1LjE0ODQ0QzE1LjA4ODUgNS41MDI2IDE1LjcyOTIgNS45MjQ0OCAxNi4zMjgxIDYuNDE0MDZDMTYuOTMyMyA2LjkwMzY1IDE3LjQ4OTYgNy40MzIyOSAxOCA4QzE3LjQ4OTYgOC41NzI5MiAxNi45MzIzIDkuMTA0MTcgMTYuMzI4MSA5LjU5Mzc1QzE1LjcyOTIgMTAuMDc4MSAxNS4wODg1IDEwLjUgMTQuNDA2MiAxMC44NTk0QzEzLjcyOTIgMTEuMjEzNSAxMy4wMjA4IDExLjQ5MjIgMTIuMjgxMiAxMS42OTUzQzExLjU0MTcgMTEuODk4NCAxMC43ODEyIDEyIDEwIDEyQzkuMjE4NzUgMTIgOC40NTgzMyAxMS44OTg0IDcuNzE4NzUgMTEuNjk1M0M2Ljk3OTE3IDExLjQ5MjIgNi4yNjgyMyAxMS4yMTM1IDUuNTg1OTQgMTAuODU5NEM0LjkwODg1IDEwLjUgNC4yNjgyMyAxMC4wNzgxIDMuNjY0MDYgOS41OTM3NUMzLjA1OTkgOS4xMDQxNyAyLjUwNTIxIDguNTcyOTIgMiA4QzIuNTA1MjEgNy40MzIyOSAzLjA1OTkgNi45MDM2NSAzLjY2NDA2IDYuNDE0MDZDNC4yNjgyMyA1LjkyNDQ4IDQuOTA4ODUgNS41MDI2IDUuNTg1OTQgNS4xNDg0NEM2LjI2ODIzIDQuNzg5MDYgNi45NzkxNyA0LjUwNzgxIDcuNzE4NzUgNC4zMDQ2OUM4LjQ1ODMzIDQuMTAxNTYgOS4yMTg3NSA0IDEwIDRaTTEzIDhDMTMgNy41ODg1NCAxMi45MTkzIDcuMjAwNTIgMTIuNzU3OCA2LjgzNTk0QzEyLjYwMTYgNi40NzEzNSAxMi4zODggNi4xNTM2NSAxMi4xMTcyIDUuODgyODFDMTEuODQ2NCA1LjYxMTk4IDExLjUyODYgNS4zOTg0NCAxMS4xNjQxIDUuMjQyMTlDMTAuNzk5NSA1LjA4MDczIDEwLjQxMTUgNSAxMCA1QzkuNTg4NTQgNSA5LjIwMDUyIDUuMDgwNzMgOC44MzU5NCA1LjI0MjE5QzguNDcxMzUgNS4zOTg0NCA4LjE1MzY1IDUuNjExOTggNy44ODI4MSA1Ljg4MjgxQzcuNjExOTggNi4xNTM2NSA3LjM5NTgzIDYuNDcxMzUgNy4yMzQzOCA2LjgzNTk0QzcuMDc4MTIgNy4yMDA1MiA3IDcuNTg4NTQgNyA4QzcgOC40MTE0NiA3LjA3ODEyIDguNzk5NDggNy4yMzQzOCA5LjE2NDA2QzcuMzk1ODMgOS41Mjg2NSA3LjYxMTk4IDkuODQ2MzUgNy44ODI4MSAxMC4xMTcyQzguMTUzNjUgMTAuMzg4IDguNDcxMzUgMTAuNjA0MiA4LjgzNTk0IDEwLjc2NTZDOS4yMDA1MiAxMC45MjE5IDkuNTg4NTQgMTEgMTAgMTFDMTAuNDExNSAxMSAxMC43OTk1IDEwLjkyMTkgMTEuMTY0MSAxMC43NjU2QzExLjUyODYgMTAuNjA0MiAxMS44NDY0IDEwLjM4OCAxMi4xMTcyIDEwLjExNzJDMTIuMzg4IDkuODQ2MzUgMTIuNjAxNiA5LjUyODY1IDEyLjc1NzggOS4xNjQwNkMxMi45MTkzIDguNzk5NDggMTMgOC40MTE0NiAxMyA4Wk0zLjM4MjgxIDhDMy44NzI0IDguNDczOTYgNC4zOTMyMyA4LjkwODg1IDQuOTQ1MzEgOS4zMDQ2OUM1LjQ5NzQgOS42OTUzMSA2LjA4ODU0IDEwLjAyMzQgNi43MTg3NSAxMC4yODkxQzYuNDg0MzggOS45NTU3MyA2LjMwNDY5IDkuNTkzNzUgNi4xNzk2OSA5LjIwMzEyQzYuMDU5OSA4LjgwNzI5IDYgOC40MDYyNSA2IDhDNiA3LjU5Mzc1IDYuMDU5OSA3LjE5NTMxIDYuMTc5NjkgNi44MDQ2OUM2LjMwNDY5IDYuNDA4ODUgNi40ODQzOCA2LjA0NDI3IDYuNzE4NzUgNS43MTA5NEM2LjA4ODU0IDUuOTc2NTYgNS40OTc0IDYuMzA3MjkgNC45NDUzMSA2LjcwMzEyQzQuMzkzMjMgNy4wOTM3NSAzLjg3MjQgNy41MjYwNCAzLjM4MjgxIDhaTTEzLjI4MTIgMTAuMjg5MUMxMy45MTE1IDEwLjAyMzQgMTQuNTAyNiA5LjY5NTMxIDE1LjA1NDcgOS4zMDQ2OUMxNS42MDY4IDguOTA4ODUgMTYuMTI3NiA4LjQ3Mzk2IDE2LjYxNzIgOEMxNi4xMjc2IDcuNTI2MDQgMTUuNjA2OCA3LjA5Mzc1IDE1LjA1NDcgNi43MDMxMkMxNC41MDI2IDYuMzA3MjkgMTMuOTExNSA1Ljk3NjU2IDEzLjI4MTIgNS43MTA5NEMxMy41MTU2IDYuMDQ0MjcgMTMuNjkyNyA2LjQwODg1IDEzLjgxMjUgNi44MDQ2OUMxMy45Mzc1IDcuMTk1MzEgMTQgNy41OTM3NSAxNCA4QzE0IDguNDA2MjUgMTMuOTM3NSA4LjgwNzI5IDEzLjgxMjUgOS4yMDMxMkMxMy42OTI3IDkuNTkzNzUgMTMuNTE1NiA5Ljk1NTczIDEzLjI4MTIgMTAuMjg5MVpNMTAgOUM5Ljg1OTM4IDkgOS43MjkxNyA4Ljk3Mzk2IDkuNjA5MzggOC45MjE4OEM5LjQ4OTU4IDguODY5NzkgOS4zODI4MSA4Ljc5OTQ4IDkuMjg5MDYgOC43MTA5NEM5LjIwMDUyIDguNjE3MTkgOS4xMzAyMSA4LjUxMDQyIDkuMDc4MTIgOC4zOTA2MkM5LjAyNjA0IDguMjcwODMgOSA4LjE0MDYyIDkgOEM5IDcuODU5MzggOS4wMjYwNCA3LjcyOTE3IDkuMDc4MTIgNy42MDkzOEM5LjEzMDIxIDcuNDg5NTggOS4yMDA1MiA3LjM4NTQyIDkuMjg5MDYgNy4yOTY4OEM5LjM4MjgxIDcuMjAzMTIgOS40ODk1OCA3LjEzMDIxIDkuNjA5MzggNy4wNzgxMkM5LjcyOTE3IDcuMDI2MDQgOS44NTkzOCA3IDEwIDdDMTAuMTQwNiA3IDEwLjI3MDggNy4wMjYwNCAxMC4zOTA2IDcuMDc4MTJDMTAuNTEwNCA3LjEzMDIxIDEwLjYxNDYgNy4yMDMxMiAxMC43MDMxIDcuMjk2ODhDMTAuNzk2OSA3LjM4NTQyIDEwLjg2OTggNy40ODk1OCAxMC45MjE5IDcuNjA5MzhDMTAuOTc0IDcuNzI5MTcgMTEgNy44NTkzOCAxMSA4QzExIDguMTQwNjIgMTAuOTc0IDguMjcwODMgMTAuOTIxOSA4LjM5MDYyQzEwLjg2OTggOC41MTA0MiAxMC43OTY5IDguNjE3MTkgMTAuNzAzMSA4LjcxMDk0QzEwLjYxNDYgOC43OTk0OCAxMC41MTA0IDguODY5NzkgMTAuMzkwNiA4LjkyMTg4QzEwLjI3MDggOC45NzM5NiAxMC4xNDA2IDkgMTAgOVoiIGZpbGw9IldpbmRvd1RleHQiLz4NCjwvc3ZnPg==");
  background-repeat: no-repeat;
  background-position: center;
  background-size: contain;
  margin-left: 3px;
  margin-right: 3px;
}

input[type="password" i]::-internal-reveal.reveal {
  background-image: url("data:image/svg+xml;base64,PHN2ZyB3aWR0aD0iMjAiIGhlaWdodD0iMTYiIHZpZXdCb3g9IjAgMCAyMCAxNiIgZmlsbD0ibm9uZSIgeG1sbnM9Imh0dHA6Ly93d3cudzMub3JnLzIwMDAvc3ZnIj4NCjxwYXRoIGQ9Ik0xMCA0QzEwLjc4MTIgNCAxMS41NDE3IDQuMTAxNTYgMTIuMjgxMiA0LjMwNDY5QzEzLjAyMDggNC41MDc4MSAxMy43MjkyIDQuNzg5MDYgMTQuNDA2MiA1LjE0ODQ0QzE1LjA4ODUgNS41MDI2IDE1LjcyOTIgNS45MjQ0OCAxNi4zMjgxIDYuNDE0MDZDMTYuOTMyMyA2LjkwMzY1IDE3LjQ4OTYgNy40MzIyOSAxOCA4QzE3LjQ4OTYgOC41NzI5MiAxNi45MzIzIDkuMTA0MTcgMTYuMzI4MSA5LjU5Mzc1QzE1LjcyOTIgMTAuMDc4MSAxNS4wODg1IDEwLjUgMTQuNDA2MiAxMC44NTk0QzEzLjcyOTIgMTEuMjEzNSAxMy4wMjA4IDExLjQ5MjIgMTIuMjgxMiAxMS42OTUzQzExLjU0MTcgMTEuODk4NCAxMC43ODEyIDEyIDEwIDEyQzkuMjE4NzUgMTIgOC40NTgzMyAxMS44OTg0IDcuNzE4NzUgMTEuNjk1M0M2Ljk3OTE3IDExLjQ5MjIgNi4yNjgyMyAxMS4yMTM1IDUuNTg1OTQgMTAuODU5NEM0LjkwODg1IDEwLjUgNC4yNjgyMyAxMC4wNzgxIDMuNjY0MDYgOS41OTM3NUMzLjA1OTkgOS4xMDQxNyAyLjUwNTIxIDguNTcyOTIgMiA4QzIuNTA1MjEgNy40MzIyOSAzLjA1OTkgNi45MDM2NSAzLjY2NDA2IDYuNDE0MDZDNC4yNjgyMyA1LjkyNDQ4IDQuOTA4ODUgNS41MDI2IDUuNTg1OTQgNS4xNDg0NEM2LjI2ODIzIDQuNzg5MDYgNi45NzkxNyA0LjUwNzgxIDcuNzE4NzUgNC4zMDQ2OUM4LjQ1ODMzIDQuMTAxNTYgOS4yMTg3NSA0IDEwIDRaTTEzIDhDMTMgNy41ODg1NCAxMi45MTkzIDcuMjAwNTIgMTIuNzU3OCA2LjgzNTk0QzEyLjYwMTYgNi40NzEzNSAxMi4zODggNi4xNTM2NSAxMi4xMTcyIDUuODgyODFDMTEuODQ2NCA1LjYxMTk4IDExLjUyODYgNS4zOTg0NCAxMS4xNjQxIDUuMjQyMTlDMTAuNzk5NSA1LjA4MDczIDEwLjQxMTUgNSAxMCA1QzkuNTg4NTQgNSA5LjIwMDUyIDUuMDgwNzMgOC44MzU5NCA1LjI0MjE5QzguNDcxMzUgNS4zOTg0NCA4LjE1MzY1IDUuNjExOTggNy44ODI4MSA1Ljg4MjgxQzcuNjExOTggNi4xNTM2NSA3LjM5NTgzIDYuNDcxMzUgNy4yMzQzOCA2LjgzNTk0QzcuMDc4MTIgNy4yMDA1MiA3IDcuNTg4NTQgNyA4QzcgOC40MTE0NiA3LjA3ODEyIDguNzk5NDggNy4yMzQzOCA5LjE2NDA2QzcuMzk1ODMgOS41Mjg2NSA3LjYxMTk4IDkuODQ2MzUgNy44ODI4MSAxMC4xMTcyQzguMTUzNjUgMTAuMzg4IDguNDcxMzUgMTAuNjA0MiA4LjgzNTk0IDEwLjc2NTZDOS4yMDA1MiAxMC45MjE5IDkuNTg4NTQgMTEgMTAgMTFDMTAuNDExNSAxMSAxMC43OTk1IDEwLjkyMTkgMTEuMTY0MSAxMC43NjU2QzExLjUyODYgMTAuNjA0MiAxMS44NDY0IDEwLjM4OCAxMi4xMTcyIDEwLjExNzJDMTIuMzg4IDkuODQ2MzUgMTIuNjAxNiA5LjUyODY1IDEyLjc1NzggOS4xNjQwNkMxMi45MTkzIDguNzk5NDggMTMgOC40MTE0NiAxMyA4Wk0zLjM4MjgxIDhDMy44NzI0IDguNDczOTYgNC4zOTMyMyA4LjkwODg1IDQuOTQ1MzEgOS4zMDQ2OUM1LjQ5NzQgOS42OTUzMSA2LjA4ODU0IDEwLjAyMzQgNi43MTg3NSAxMC4yODkxQzYuNDg0MzggOS45NTU3MyA2LjMwNDY5IDkuNTkzNzUgNi4xNzk2OSA5LjIwMzEyQzYuMDU5OSA4LjgwNzI5IDYgOC40MDYyNSA2IDhDNiA3LjU5Mzc1IDYuMDU5OSA3LjE5NTMxIDYuMTc5NjkgNi44MDQ2OUM2LjMwNDY5IDYuNDA4ODUgNi40ODQzOCA2LjA0NDI3IDYuNzE4NzUgNS43MTA5NEM2LjA4ODU0IDUuOTc2NTYgNS40OTc0IDYuMzA3MjkgNC45NDUzMSA2LjcwMzEyQzQuMzkzMjMgNy4wOTM3NSAzLjg3MjQgNy41MjYwNCAzLjM4MjgxIDhaTTEzLjI4MTIgMTAuMjg5MUMxMy45MTE1IDEwLjAyMzQgMTQuNTAyNiA5LjY5NTMxIDE1LjA1NDcgOS4zMDQ2OUMxNS42MDY4IDguOTA4ODUgMTYuMTI3NiA4LjQ3Mzk2IDE2LjYxNzIgOEMxNi4xMjc2IDcuNTI2MDQgMTUuNjA2OCA3LjA5Mzc1IDE1LjA1NDcgNi43MDMxMkMxNC41MDI2IDYuMzA3MjkgMTMuOTExNSA1Ljk3NjU2IDEzLjI4MTIgNS43MTA5NEMxMy41MTU2IDYuMDQ0MjcgMTMuNjkyNyA2LjQwODg1IDEzLjgxMjUgNi44MDQ2OUMxMy45Mzc1IDcuMTk1MzEgMTQgNy41OTM3NSAxNCA4QzE0IDguNDA2MjUgMTMuOTM3NSA4LjgwNzI5IDEzLjgxMjUgOS4yMDMxMkMxMy42OTI3IDkuNTkzNzUgMTMuNTE1NiA5Ljk1NTczIDEzLjI4MTIgMTAuMjg5MVpNMTAgOUM5Ljg1OTM4IDkgOS43MjkxNyA4Ljk3Mzk2IDkuNjA5MzggOC45MjE4OEM5LjQ4OTU4IDguODY5NzkgOS4zODI4MSA4Ljc5OTQ4IDkuMjg5MDYgOC43MTA5NEM5LjIwMDUyIDguNjE3MTkgOS4xMzAyMSA4LjUxMDQyIDkuMDc4MTIgOC4zOTA2MkM5LjAyNjA0IDguMjcwODMgOSA4LjE0MDYyIDkgOEM5IDcuODU5MzggOS4wMjYwNCA3LjcyOTE3IDkuMDc4MTIgNy42MDkzOEM5LjEzMDIxIDcuNDg5NTggOS4yMDA1MiA3LjM4NTQyIDkuMjg5MDYgNy4yOTY4OEM5LjM4MjgxIDcuMjAzMTIgOS40ODk1OCA3LjEzMDIxIDkuNjA5MzggNy4wNzgxMkM5LjcyOTE3IDcuMDI2MDQgOS44NTkzOCA3IDEwIDdDMTAuMTQwNiA3IDEwLjI3MDggNy4wMjYwNCAxMC4zOTA2IDcuMDc4MTJDMTAuNTEwNCA3LjEzMDIxIDEwLjYxNDYgNy4yMDMxMiAxMC43MDMxIDcuMjk2ODhDMTAuNzk2OSA3LjM4NTQyIDEwLjg2OTggNy40ODk1OCAxMC45MjE5IDcuNjA5MzhDMTAuOTc0IDcuNzI5MTcgMTEgNy44NTkzOCAxMSA4QzExIDguMTQwNjIgMTAuOTc0IDguMjcwODMgMTAuOTIxOSA4LjM5MDYyQzEwLjg2OTggOC41MTA0MiAxMC43OTY5IDguNjE3MTkgMTAuNzAzMSA4LjcxMDk0QzEwLjYxNDYgOC43OTk0OCAxMC41MTA0IDguODY5NzkgMTAuMzkwNiA4LjkyMTg4QzEwLjI3MDggOC45NzM5NiAxMC4xNDA2IDkgMTAgOVoiIGZpbGw9IldpbmRvd1RleHQiLz4NCjxsaW5lIHgxPSIzLjM2MDMxIiB5MT0iMTQuNTc1NCIgeDI9IjE3LjM2MDMiIHkyPSIwLjU3NTQwMiIgc3Ryb2tlPSJXaW5kb3dUZXh0Ii8+DQo8L3N2Zz4=");
}

input[type="password" i]::-internal-reveal:hover,
input[type="password" i]::-internal-reveal:focus {
  border-radius: 1px;
  cursor: pointer;
}

input[type="hidden" i], input[type="image" i], input[type="file" i] {
    appearance: none;
    padding: initial;
    background-color: initial;
    border: initial;
    cursor: default;
}

input[type="file" i] {
    align-items: baseline;
    color: inherit;
    text-align: start !important;

    text-overflow: ellipsis !important;
    white-space: pre;
}

input[type="image" i] {
    cursor: pointer;
}

input[type="radio" i],
input[type="checkbox" i] {
    cursor: default;

    @supports not blink-feature(AppearanceBase) {
        padding: initial;
        background-color: initial;
        border: initial;
    }
    @supports blink-feature(AppearanceBase) {
        padding: -internal-auto-base(initial, unset);
        background-color: -internal-auto-base(initial, transparent);
        border: -internal-auto-base(initial, 1px solid currentColor);

        block-size: -internal-auto-base(unset, 1em);
        inline-size: -internal-auto-base(unset, 1em);
        font-size: -internal-auto-base(unset, max(1em, 24px));
        display: -internal-auto-base(inline-block, inline-flex);
        align-items: -internal-auto-base(unset, center);
        justify-content: -internal-auto-base(unset, center);
    }
}

input[type="checkbox" i] {
    @supports not blink-feature(AppearanceBase) {
        margin: 3px 3px 3px 4px;
    }
    @supports blink-feature(AppearanceBase) {
        margin: -internal-auto-base(3px 3px 3px 4px, unset);
    }
}

input[type="radio" i] {
    @supports not blink-feature(AppearanceBase) {
        margin:3px 3px 0 5px;
    }
    @supports blink-feature(AppearanceBase) {
        margin: -internal-auto-base(3px 3px 0 5px, unset);
        border-radius: -internal-auto-base(unset, 50%);
        padding: -internal-auto-base(initial, 0.15em);
    }
}

@supports blink-feature(AppearanceBase) {
    input[type="checkbox" i]::checkmark {
        content: -internal-auto-base(unset, '\2713' / '');
    }

    input[type="radio" i]::checkmark  {
        content: -internal-auto-base(unset, '');
    }

    input[type="checkbox" i]:not(:checked, :indeterminate)::checkmark,
    input[type="radio" i]:not(:checked)::checkmark {
        visibility: hidden;
    }

    input[type="checkbox" i]:indeterminate::checkmark {
        content: -internal-auto-base(unset, '\2500' / '');
    }

    input[type="radio" i]:checked::checkmark {
        background-color: currentColor;
        display: inline-block;
        border-radius: inherit;
        height: 100%;
        width: 100%;
    }
}

input[type="button" i], input[type="submit" i], input[type="reset" i] {
    -internal-empty-line-height: fabricated;
    appearance: auto;
    user-select: none;
    white-space: pre
}

input[type="file" i]::-webkit-file-upload-button {
    appearance: auto;
    -webkit-user-modify: read-only !important;

    @supports not blink-feature(AppearanceBase) {
        white-space: nowrap;
        margin: 0;
        margin-inline-end: 4px;
        font-size: inherit;
    }

    @supports blink-feature(AppearanceBase) {
        white-space: -internal-auto-base(nowrap, revert-rule);
        margin: -internal-auto-base(0, revert-rule);
        margin-inline-end: -internal-auto-base(4px, revert-rule);
        font-size: -internal-auto-base(inherit, revert-rule);
    }
}

input[type="button" i],
input[type="submit" i],
input[type="reset" i],
input[type="file" i]::-webkit-file-upload-button,
button {
    cursor: default;
    box-sizing: border-box;

    @supports not blink-feature(AppearanceBase) {
        text-align: center;
        padding-block: 1px;
        padding-inline: 6px;
        border: 2px outset ButtonBorder;
        background-color: ButtonFace;
        color: ButtonText;
    }

    @supports blink-feature(AppearanceBase) {
        color: -internal-auto-base(ButtonText, inherit);
        background-color: -internal-auto-base(ButtonFace, transparent);
        border: -internal-auto-base(2px outset ButtonBorder, 1px solid currentColor);

        padding-block: -internal-auto-base(1px, 0.25em);
        padding-inline: -internal-auto-base(6px, 0.5em);
        border-radius: -internal-auto-base(unset, 0.5em);
        min-block-size: -internal-auto-base(unset, calc-size(auto, max(size, 24px, 1lh)));
        max-inline-size: -internal-auto-base(unset, calc-size(auto, max(size, 24px)));

        display: -internal-auto-base(revert-rule, inline-flex);
        gap: -internal-auto-base(unset, 0.5em);

        user-select: -internal-auto-base(revert-rule, none);

        text-align: -internal-auto-base(center, initial);
    }
}

input[type="checkbox" i]:disabled,
input[type="file" i]:disabled,
input[type="hidden" i]:disabled,
input[type="image" i]:disabled,
input[type="radio" i]:disabled,
input[type="range" i]:disabled {
    background-color: initial;
}

input[type="range" i] {
    appearance: auto;
    padding: initial;
    border: initial;
    margin: 2px;
    cursor: default;
    color: light-dark(#101010, #ffffff);
}

input[type="range" i]::-webkit-slider-container,
input[type="range" i]::-webkit-media-slider-container {
    appearance: inherit;
    flex: 1;
    min-inline-size: 0;
    box-sizing: border-box;
    -webkit-user-modify: read-only !important;
    display: flex;
}

input[type="range" i]:-internal-has-datalist::-webkit-slider-container {

    min-block-size: 22px;
}

input[type="range" i]::-webkit-slider-runnable-track {
    flex: 1;
    min-inline-size: 0;
    align-self: center;

    box-sizing: border-box;
    -webkit-user-modify: read-only !important;
    display: block;
}

input[type="range" i]::-webkit-slider-thumb,
input[type="range" i]::-webkit-media-slider-thumb {
    appearance: auto;
    box-sizing: border-box;
    -webkit-user-modify: read-only !important;
    display: block;
}

input[type="range" i]:disabled {
  color: #c5c5c5;
}

input[type="button" i]:disabled,
input[type="submit" i]:disabled,
input[type="reset" i]:disabled,
input[type="file" i]:disabled::-webkit-file-upload-button,
button:disabled {
    @supports not blink-feature(AppearanceBase) {
        background-color: light-dark(rgba(239, 239, 239, 0.3), rgba(19, 1, 1, 0.3));
        border-color: light-dark(rgba(118, 118, 118, 0.3), rgba(195, 195, 195, 0.3));
        color: light-dark(rgba(16, 16, 16, 0.3), rgba(255, 255, 255, 0.3));
    }

    @supports blink-feature(AppearanceBase) {
        background-color: -internal-auto-base(light-dark(rgba(239, 239, 239, 0.3), rgba(19, 1, 1, 0.3)), revert-rule);
        border-color: -internal-auto-base(light-dark(rgba(118, 118, 118, 0.3), rgba(195, 195, 195, 0.3)), revert-rule);
        color: -internal-auto-base(light-dark(rgba(16, 16, 16, 0.3), rgba(255, 255, 255, 0.3)), color-mix(currentColor 50%, transparent));
        cursor: -internal-auto-base(default, not-allowed);
    }
}

input[type="color" i]:disabled {
    @supports blink-feature(AppearanceBase) {
        background-color: -internal-auto-base(light-dark(rgba(239, 239, 239, 0.3), rgba(19, 1, 1, 0.3)), transparent);
        border-color: -internal-auto-base(light-dark(rgba(118, 118, 118, 0.3), rgba(195, 195, 195, 0.3)), currentColor);
        color: -internal-auto-base(light-dark(rgba(16, 16, 16, 0.3), rgba(255, 255, 255, 0.3)), color-mix(currentColor 50%, transparent));
        cursor: -internal-auto-base(default, not-allowed);
    }
    @supports not blink-feature(AppearanceBase) {
        background-color: light-dark(rgba(239, 239, 239, 0.3), rgba(19, 1, 1, 0.3));
        border-color: light-dark(rgba(118, 118, 118, 0.3), rgba(195, 195, 195, 0.3));
        color: light-dark(rgba(16, 16, 16, 0.3), rgba(255, 255, 255, 0.3));
    }
}

input[type="button" i]:active, input[type="submit" i]:active, input[type="reset" i]:active, input[type="file" i]:active::-webkit-file-upload-button, button:active {
    @supports not blink-feature(AppearanceBase) {
        border-style: inset;
    }
    @supports blink-feature(AppearanceBase) {
        border-style: -internal-auto-base(inset, revert-rule);
    }
}

input[type="button" i]:active:disabled, input[type="submit" i]:active:disabled, input[type="reset" i]:active:disabled, input[type="file" i]:active:disabled::-webkit-file-upload-button, button:active:disabled {
    @supports not blink-feature(AppearanceBase) {
        border-style: outset;
    }
    @supports blink-feature(AppearanceBase) {
        border-style: -internal-auto-base(outset, revert-rule);
    }
}

input:disabled, textarea:disabled {
    @supports not blink-feature(AppearanceBase) {
        cursor: default;
        background-color: light-dark(rgba(239, 239, 239, 0.3), rgba(59, 59, 59, 0.3));
        color: light-dark(#545454, #aaaaaa);
    }

    @supports blink-feature(AppearanceBase) {
        cursor: -internal-auto-base(default, not-allowed);
        background-color: -internal-auto-base(light-dark(rgba(239, 239, 239, 0.3), rgba(59, 59, 59, 0.3)), unset);
        color: -internal-auto-base(light-dark(#545454, #aaaaaa), color-mix(currentColor 50%, transparent));
    }
}

option:-internal-spatial-navigation-focus {
    outline: light-dark(black, white) dashed 1px;
    outline-offset: -1px;
}

input:not([type="range" i], [type="checkbox" i], [type="radio" i]) {
  overflow: clip !important;
  overflow-clip-margin: 0px !important;
}

input[type="image" i] {
  overflow-clip-margin: content-box !important;
}

@supports blink-feature(HTMLAreaElementDisplayNone) {
  area {
    display: none;
  }
}
base, basefont, datalist, head, link, meta, noembed,
noframes, param, rp, script, style, template, title {
  display: none;
}
input[type="hidden" i] {
  display: none !important;
}
@supports blink-feature(UnboundedElement) {
  [unbounded]:not(:unbounded) {
    visibility: hidden;
  }
  :unbounded {
    -internal-unbounded: active;
  }
}

area:-webkit-any-link {
    cursor: pointer;
}

input[type="checkbox" i] {
    appearance: auto;
    box-sizing: border-box;
}

input[type="radio" i] {
    appearance: auto;
    box-sizing: border-box;
}

input[type="color" i] {
    appearance: auto;
    box-sizing: border-box;
    cursor: default;

    @supports not blink-feature(AppearanceBase) {
        inline-size: 50px;
        block-size: 27px;

        border: 1px solid ButtonBorder;
        padding: 1px 2px;
        background-color: ButtonFace;
        color: ButtonText;
    }

    @supports blink-feature(AppearanceBase) {
        inline-size: -internal-auto-base(50px, auto);
        block-size: -internal-auto-base(27px, auto);

        border: 1px solid -internal-auto-base(ButtonBorder, currentColor);
        padding: -internal-auto-base(1px 2px, 0);
        background-color: -internal-auto-base(ButtonFace, transparent);
        color: -internal-auto-base(ButtonText, inherit);

        min-inline-size: -internal-auto-base(unset, 24px);
        min-block-size: -internal-auto-base(unset, max(24px, 1lh));
        user-select: -internal-auto-base(unset, none);
        display: -internal-auto-base(inline-block, inline-flex);
        gap: -internal-auto-base(unset, 0.5em);
        border-radius: -internal-auto-base(unset, 0.5em);
        overflow: -internal-auto-base(revert-rule, clip);
    }
}

@supports blink-feature(AppearanceBase) {
    input[type="button" i]:enabled:hover,
    input[type="reset" i]:enabled:hover,
    input[type="submit" i]:enabled:hover,
    input[type="file" i]:enabled::-webkit-file-upload-button:hover,
    input[type="color" i]:enabled:hover,
    button:enabled:hover {
        background-color: -internal-auto-base(revert-rule, color-mix(currentColor 10%, transparent));
    }

    input[type="button" i]:enabled:active,
    input[type="reset" i]:enabled:active,
    input[type="submit" i]:enabled:active,
    input[type="file" i]:enabled::-webkit-file-upload-button:active,
    input[type="color" i]:enabled:active,
    button:enabled:active {
        background-color: -internal-auto-base(revert-rule, color-mix(currentColor 20%, transparent));
    }
}

input[type="color" i]::-webkit-color-swatch-wrapper {
    @supports blink-feature(AppearanceBase) {
        display: -internal-auto-base(flex, contents);
    }
    @supports not blink-feature(AppearanceBase) {
        display: flex;
    }

    padding: 4px 2px;
    box-sizing: border-box;
    -webkit-user-modify: read-only !important;
    width: 100%;
    height: 100%
}

input[type="color" i]::-webkit-color-swatch {

    color-scheme: only light;
    background-color: #000000;
    -webkit-user-modify: read-only !important;
    @supports not blink-feature(AppearanceBase) {
        border: 1px solid #777777;
        min-width: 0;
        flex: 1;
    }

    @supports blink-feature(AppearanceBase) {
        border: -internal-auto-base(1px solid #777777, revert-rule);
        min-width: -internal-auto-base(0, revert-rule);
        flex: -internal-auto-base(1, revert-rule);

        color: -internal-auto-base(revert-rule, inherit);
        font: -internal-auto-base(revert-rule, inherit);
        box-sizing: -internal-auto-base(revert-rule, border-box);

        inline-size: -internal-auto-base(revert-rule, stretch);
        block-size: -internal-auto-base(revert-rule, stretch);
        forced-color-adjust: -internal-auto-base(revert-rule, none);
    }
}

input::-webkit-calendar-picker-indicator {
    display: inline-block;
    inline-size: 0.66em;
    block-size: 0.66em;
    padding-block: 0.17em;
    padding-inline: 0.34em;
    -webkit-user-modify: read-only !important;
    opacity: 0;
    cursor: default;
    pointer-events: none;
}

input::-webkit-calendar-picker-indicator:hover {
    background-color: #eee;
}

input:enabled:read-write:-webkit-any(:focus,:hover)::-webkit-calendar-picker-indicator,
input::-webkit-calendar-picker-indicator:focus {
    opacity: 1;
    pointer-events: auto;
}

input[type="date" i]:disabled::-webkit-inner-spin-button,
input[type="datetime-local" i]:disabled::-webkit-inner-spin-button,
input[type="month" i]:disabled::-webkit-inner-spin-button,
input[type="week" i]:disabled::-webkit-inner-spin-button,
input:disabled::-webkit-calendar-picker-indicator,
input[type="date" i][readonly]::-webkit-inner-spin-button,
input[type="datetime-local" i][readonly]::-webkit-inner-spin-button,
input[type="month" i][readonly]::-webkit-inner-spin-button,
input[type="week" i][readonly]::-webkit-inner-spin-button,
input[readonly]::-webkit-calendar-picker-indicator {
    visibility: hidden;
}

input[type="date" i], input[type="datetime-local" i], input[type="month" i],
input[type="week" i], select {
    text-autospace: no-autospace !important;
}

select {
    appearance: auto;
    box-sizing: border-box;
    align-items: center;
    white-space: pre;
    -webkit-rtl-ordering: logical;
    color: FieldText;
    background-color: Field;
    border: 1px solid light-dark(#767676, #858585);
    cursor: default;
    border-radius: 0;
}

select:disabled {
    opacity: -internal-auto-base(0.7, unset);
}

select:-internal-list-box {
    appearance: auto;
    border-radius: -internal-auto-base(2px, 0);
    align-items: -internal-auto-base(flex-start, initial);
    overflow-inline: -internal-auto-base(hidden, auto);
    overflow-block: -internal-auto-base(scroll, auto);
    vertical-align: -internal-auto-base(text-bottom, initial);
    white-space: -internal-auto-base(nowrap, inherit);
    field-sizing: -internal-auto-base(initial, content);
    border: -internal-auto-base(1px solid light-dark(#767676, #858585), 1px solid currentColor);
    box-sizing: -internal-auto-base(border-box, initial);
    block-size: -internal-auto-base(initial, calc(max(24px, 1lh) * attr(size type(<integer>), 4)));
}

select:not(:-internal-list-box) {
    overflow: -internal-auto-base(clip, revert-rule) !important;
    overflow-clip-margin: -internal-auto-base(content-box, revert-rule) !important;
}

select:-internal-list-box optgroup option {
    padding-inline-start: -internal-auto-base(20px, 0.5em);
}

select:-internal-list-box option,
select:-internal-list-box optgroup {
    line-height: -internal-auto-base(initial, revert-rule) !important;
}

select:-internal-list-box:focus option:checked,
select:-internal-list-box:focus option:checked:hover {
    background-color: -internal-auto-base(SelectedItem, revert-rule) !important;
    color: -internal-auto-base(SelectedItemText, revert-rule) !important;
}
select:-internal-list-box:focus option:checked:disabled {
    background-color: -internal-auto-base(-internal-inactive-list-box-selection, revert-rule) !important;
}

select:-internal-list-box option:checked,
select:-internal-list-box option:checked:hover {
    background-color: -internal-auto-base(light-dark(#cecece, #545454), transparent);
    color: -internal-auto-base(light-dark(#101010, #FFFFFF), inherit);
}
select:-internal-list-box:not(:focus) option:checked:enabled:hover,
select:-internal-list-box:not(:focus) option:checked:enabled:active {
    background-color: -internal-auto-base(
        light-dark(#cecece, #545454),
        color-mix(currentColor 10%, transparent));
}
select:-internal-list-box option:checked:disabled:hover,
select:-internal-list-box option:checked:disabled:active {
    background-color: -internal-auto-base(
        light-dark(#cecece, #545454),
        color-mix(currentColor 50%, transparent));
}

select:-internal-list-box:disabled option:checked,
select:-internal-list-box option:checked:disabled,
select:-internal-list-box option:checked:disabled:hover {
    color: -internal-auto-base(light-dark(gray, #aaa), color-mix(currentColor 50%, transparent));
}
select:-internal-list-box:disabled option:checked {

   color: -internal-auto-base(light-dark(gray, #aaa), inherit);
}

select:-internal-list-box hr {
    border-style: -internal-auto-base(none, revert-rule);
    margin-block-start: -internal-auto-base(0.5em, revert-rule);
    margin-block-end: -internal-auto-base(0, revert-rule);;
}

select:-internal-list-box:focus-visible option:-internal-multi-select-focus {
    outline: auto 1px -webkit-focus-ring-color;
    outline-offset: -1px;
}

select option:enabled:hover {
    background-color: -internal-auto-base(initial, color-mix(currentColor 10%, transparent));
}

optgroup {
    font-weight: bolder;
    display: block;
}

optgroup::-internal-optgroup-label {
    padding: 0 2px 1px 2px;
    min-height: 1.2em;
}

option {
    font-weight: -internal-auto-base(normal, inherit);
    display: -internal-auto-base(block, flex);
    padding-inline: -internal-auto-base(2px, 0.5em);
    padding-block-start: 0;
    padding-block-end: -internal-auto-base(1px, 0);
    white-space: nowrap;
    min-inline-size: -internal-auto-base(unset, 24px);
    min-block-size: -internal-auto-base(1.2em, max(24px, 1lh));
    gap: -internal-auto-base(unset, 0.5em);
    align-items: -internal-auto-base(unset, center);
}

input:-internal-autofill-previewed,
input:-internal-autofill-selected,
textarea:-internal-autofill-previewed,
textarea:-internal-autofill-selected,
select:not(:-internal-list-box):-internal-autofill-previewed,
select:-internal-autofill-selected {
  appearance: menulist-button;
  background-image:none !important;
  background-color: light-dark(#E8F0FE, rgba(70,90,126,0.4)) !important;
  color: FieldText !important;
}

input:disabled,
textarea:disabled {
  @supports not blink-feature(AppearanceBase) {
     border-color: rgba(118, 118, 118, 0.3);
  }
  @supports blink-feature(AppearanceBase) {
    border-color: -internal-auto-base(rgba(118, 118, 118, 0.3), currentColor);
  }
}
select:disabled {
  border-color: -internal-auto-base(rgba(118, 118, 118, 0.3), currentColor);
  @supports blink-feature(CustomizableSelectNewUAStyles) {
    cursor: -internal-auto-base(default, not-allowed);
  }
}

select:disabled,
optgroup:disabled,
option:disabled,
select[disabled]>option {
    color: -internal-auto-base(
        light-dark(GrayText, #aaa),
        color-mix(currentColor 50%, transparent));
}

select:disabled option,
optgroup:disabled option {
    color: -internal-auto-base(
        light-dark(GrayText, #aaa),
        inherit);
}

output {
    display: inline;
}

meter {
    -webkit-user-modify: read-only !important;
    appearance: auto;
    box-sizing: border-box;

    @supports not blink-feature(AppearanceBase) {
        block-size: 1em;
        display: inline-block;
        inline-size: 5em;
        vertical-align: -0.2em;
    }

    @supports blink-feature(AppearanceBase) {
        block-size: -internal-auto-base(1em, revert-rule);
        display: -internal-auto-base(inline-block, revert-rule);
        inline-size: -internal-auto-base(5em, 100%);
        vertical-align: -internal-auto-base(-0.2em, revert-rule);

        color: -internal-auto-base(revert-rule, inherit);
        font: -internal-auto-base(revert-rule, inherit);
        background-color: -internal-auto-base(revert-rule, transparent);
    }
}

meter::-webkit-meter-inner-element {
-webkit-user-modify: read-only !important;
appearance: inherit;
block-size: 100%;
box-sizing: inherit;
display: grid;
grid-template-rows: 1fr [line1] 2fr [line2] 1fr;
inline-size: 100%;
position: relative;

@supports blink-feature(AppearanceBase) {

    display: -internal-auto-base(revert-rule, contents) !important;
}
}

meter::-webkit-meter-bar {
    -webkit-user-modify: read-only !important;
    box-sizing: border-box;
    inline-size: 100%;

    @supports not blink-feature(AppearanceBase) {
        align-self: unsafe center;
        background: linear-gradient(to bottom, #ddd, #eee 20%, #ccc 45%, #ccc 55%, #ddd);
        block-size: 100%;
        grid-row-end: line2;
        grid-row-start: line1;
        overflow: hidden;
        position: absolute;
    }

    @supports blink-feature(AppearanceBase) {

        align-self: -internal-auto-base(unsafe center, revert-rule);
        background: -internal-auto-base(linear-gradient(to bottom, #ddd, #eee 20%, #ccc 45%, #ccc 55%, #ddd), revert-rule);
        block-size: -internal-auto-base(100%, 1em);
        grid-row-end: -internal-auto-base(line2, revert-rule);
        grid-row-start: -internal-auto-base(line1, revert-rule);
        overflow: -internal-auto-base(hidden, revert-rule);
        position: -internal-auto-base(absolute, revert-rule);
    }
}

meter::-webkit-meter-bar:-internal-shadow-host-has-non-auto-appearance {
    @supports not blink-feature(AppearanceBase) {
        background: light-dark(#efefef, #3B3B3B);
        border-radius: 20px;
        border: thin solid light-dark(rgba(118, 118, 118, 0.3), #858585);
    }

    @supports blink-feature(AppearanceBase) {

        background: -internal-auto-base(light-dark(#efefef, #3B3B3B), transparent);
        border-radius: -internal-auto-base(20px, revert-rule);
        border: -internal-auto-base(thin solid light-dark(rgba(118, 118, 118, 0.3), #858585), 1px solid currentColor);
    }
}

meter::-webkit-meter-optimum-value {
-webkit-user-modify: read-only !important;
background: linear-gradient(to bottom, #ad7, #cea 20%, #7a3 45%, #7a3 55%, #ad7);
block-size: 100%;
box-sizing: border-box;
}

meter::-webkit-meter-optimum-value:-internal-shadow-host-has-non-auto-appearance {
    @supports not blink-feature(AppearanceBase) {
        background: light-dark(#107c10, #74b374);
    }

    @supports blink-feature(AppearanceBase) {

        background: -internal-auto-base(light-dark(#107c10, #74b374), green);
    }
}

meter::-webkit-meter-suboptimum-value {
-webkit-user-modify: read-only !important;
background: linear-gradient(to bottom, #fe7, #ffc 20%, #db3 45%, #db3 55%, #fe7);
block-size: 100%;
box-sizing: border-box;
}

meter::-webkit-meter-suboptimum-value:-internal-shadow-host-has-non-auto-appearance {
    @supports not blink-feature(AppearanceBase) {
        background: light-dark(#ffb900, #f2c812);
    }

    @supports blink-feature(AppearanceBase) {

        background: -internal-auto-base(light-dark(#ffb900, #f2c812), orange);
    }
}

meter::-webkit-meter-even-less-good-value {
-webkit-user-modify: read-only !important;
background: linear-gradient(to bottom, #f77, #fcc 20%, #d44 45%, #d44 55%, #f77);
block-size: 100%;
box-sizing: border-box;
}

meter::-webkit-meter-even-less-good-value:-internal-shadow-host-has-non-auto-appearance {
    @supports not blink-feature(AppearanceBase) {
        background: light-dark(#d83b01, #e98f6d);
    }

    @supports blink-feature(AppearanceBase) {

        background: -internal-auto-base(light-dark(#d83b01, #e98f6d), red);
    }
}

meter::-webkit-meter-bar,
meter::-webkit-meter-optimum-value,
meter::-webkit-meter-suboptimum-value,
meter::-webkit-meter-even-less-good-value {
    print-color-adjust: exact;
}

progress {
    appearance: auto;
    box-sizing: border-box;

    @supports not blink-feature(AppearanceBase) {
        display: inline-block;
        block-size: 1em;
        inline-size: 10em;
        vertical-align: -0.2em;
    }

    @supports blink-feature(AppearanceBase) {
        display: -internal-auto-base(inline-block, unset);
        block-size: -internal-auto-base(1em, unset);
        inline-size: -internal-auto-base(10em, 100%);
        vertical-align: -internal-auto-base(-0.2em, unset);

        color: -internal-auto-base(unset, inherit);
        font: -internal-auto-base(unset, inherit);
        background-color: -internal-auto-base(unset, transparent);
    }
}

progress::-webkit-progress-inner-element {
    box-sizing: inherit;
    -webkit-user-modify: read-only;
    block-size: 100%;
    inline-size: 100%;

    @supports blink-feature(AppearanceBase) {

        display: -internal-auto-base(revert-rule, contents) !important;
    }
}

progress::-webkit-progress-bar {
    -webkit-user-modify: read-only !important;

    @supports not blink-feature(AppearanceBase) {
        background-color: gray;
        block-size: 100%;
        inline-size: 100%;
        box-sizing: border-box;
    }

    @supports blink-feature(AppearanceBase) {

        background-color: -internal-auto-base(gray, transparent);
        block-size: -internal-auto-base(100%, 1em);
        inline-size: -internal-auto-base(100%, unset);
        box-sizing: -internal-auto-base(border-box, unset);

        border: -internal-auto-base(unset, 1px solid currentColor);
    }
}

progress::-webkit-progress-value {
    block-size: 100%;
    inline-size: 50%;
    -webkit-user-modify: read-only !important;

    @supports not blink-feature(AppearanceBase) {
        background-color: green;
        box-sizing: border-box;
    }

    @supports blink-feature(AppearanceBase) {

        background-color: -internal-auto-base(green, currentColor);
        box-sizing: -internal-auto-base(border-box, unset);
    }
}

u, ins {
    text-decoration: underline
}

abbr[title], acronym[title] {
    text-decoration: dotted underline;
}

strong, b {
    font-weight: bolder;
}

i, cite, em, var, address, dfn {
    font-style: italic
}

tt, code, kbd, samp {
    font-family: monospace
}

pre, xmp, plaintext, listing {
    display: block;
    font-family: monospace;
    white-space: pre;
    margin-block: 1__qem;
    margin-inline: 0;
}

mark {
    background-color: Mark;
    color: MarkText;
}

big {
    font-size: larger
}

small {
    font-size: smaller
}

s, strike, del {
    text-decoration: line-through
}

sub {
    vertical-align: sub;
    font-size: smaller
}

sup {
    vertical-align: super;
    font-size: smaller
}

nobr {
    white-space: nowrap
}

:focus-visible {
    outline: auto 1px -webkit-focus-ring-color
}

button[interestfor] {
  user-select: none;
}

[interestfor]::interest-button {
  display: inline-block;
  vertical-align: middle;
  color: inherit;
  background-color: transparent;
  box-sizing: border-box;
  min-inline-size: 24px;
  min-block-size: max(24px, 1lh);
  align-content: center;
  text-align: center;
  user-select: none;
  cursor: help;
}
[interestfor]::interest-button:hover {
  background-color: color-mix(currentColor 10%, transparent);
}
[interestfor]::interest-button:active {
  background-color: color-mix(currentColor 20%, transparent);
}

html:focus-visible, body:focus-visible {
    outline: none
}

embed:focus-visible, iframe:focus-visible, object:focus-visible {
    outline: none
}

input:focus-visible, textarea:focus-visible, select:focus-visible {
    outline-offset: 0;
}

input[type="button" i]:focus-visible,
input[type="file" i]:focus-visible,
input[type="hidden" i]:focus-visible,
input[type="image" i]:focus-visible,
input[type="reset" i]:focus-visible,
input[type="submit" i]:focus-visible,
input[type="file" i]:focus-visible::-webkit-file-upload-button {
    outline-offset: 0
}

input[type="checkbox" i]:focus-visible,
input[type="radio" i]:focus-visible {
  outline-offset: 2px;
}

input[type="date" i]::-webkit-calendar-picker-indicator,
input[type="datetime-local" i]::-webkit-calendar-picker-indicator,
input[type="month" i]::-webkit-calendar-picker-indicator,
input[type="week" i]::-webkit-calendar-picker-indicator {
  background-image: light-dark(url("data:image/svg+xml;base64,PHN2ZyB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMjAwMC9zdmciIHdpZHRoPSIxNiIgaGVpZ2h0PSIxNSIgdmlld0JveD0iMCAwIDI0IDI0Ij48cGF0aCBmaWxsPSJXaW5kb3dUZXh0IiBkPSJNMjAgM2gtMVYxaC0ydjJIN1YxSDV2Mkg0Yy0xLjEgMC0yIC45LTIgMnYxNmMwIDEuMS45IDIgMiAyaDE2YzEuMSAwIDItLjkgMi0yVjVjMC0xLjEtLjktMi0yLTJ6bTAgMThINFY4aDE2djEzeiIvPjxwYXRoIGZpbGw9Im5vbmUiIGQ9Ik0wIDBoMjR2MjRIMHoiLz48L3N2Zz4="), url("data:image/svg+xml;base64,PHN2ZyB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMjAwMC9zdmciIHdpZHRoPSIxNiIgaGVpZ2h0PSIxNSIgdmlld0JveD0iMCAwIDI0IDI0Ij48cGF0aCBmaWxsPSIjZmZmZmZmIiBkPSJNMjAgM2gtMVYxaC0ydjJIN1YxSDV2Mkg0Yy0xLjEgMC0yIC45LTIgMnYxNmMwIDEuMS45IDIgMiAyaDE2YzEuMSAwIDItLjkgMi0yVjVjMC0xLjEtLjktMi0yLTJ6bTAgMThINFY4aDE2djEzeiIvPjxwYXRoIGZpbGw9Im5vbmUiIGQ9Ik0wIDBoMjR2MjRIMHoiLz48L3N2Zz4="));
  background-origin: content-box;
  background-repeat: no-repeat;
  background-size: contain;
  block-size: 1.0em;
  inline-size: 1.0em;
  opacity: 1;
  outline: none;
  padding: 2px;
}

input[type="time" i]::-webkit-calendar-picker-indicator {
  background-image: light-dark(url("data:image/svg+xml;base64,PHN2ZyB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMjAwMC9zdmciIHdpZHRoPSIxNCIgaGVpZ2h0PSIxNCIgdmlld0JveD0iMCAwIDI0IDI0Ij48cGF0aCBmaWxsPSJXaW5kb3dUZXh0IiBkPSJNMTEuOTkgMkM2LjQ3IDIgMiA2LjQ4IDIgMTJzNC40NyAxMCA5Ljk5IDEwQzE3LjUyIDIyIDIyIDE3LjUyIDIyIDEyUzE3LjUyIDIgMTEuOTkgMnpNMTIgMjBjLTQuNDIgMC04LTMuNTgtOC04czMuNTgtOCA4LTggOCAzLjU4IDggOC0zLjU4IDgtOCA4eiIvPjxwYXRoIGQ9Ik0wIDBoMjR2MjRIMHoiIGZpbGw9Im5vbmUiLz48cGF0aCBmaWxsPSJXaW5kb3dUZXh0IiBkPSJNMTIuNSA3SDExdjZsNS4yNSAzLjE1Ljc1LTEuMjMtNC41LTIuNjd6Ii8+PC9zdmc+"), url("data:image/svg+xml;base64,PHN2ZyB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMjAwMC9zdmciIHdpZHRoPSIxNCIgaGVpZ2h0PSIxNCIgdmlld0JveD0iMCAwIDI0IDI0Ij48cGF0aCBmaWxsPSIjRkZGRkZGIiBkPSJNMTEuOTkgMkM2LjQ3IDIgMiA2LjQ4IDIgMTJzNC40NyAxMCA5Ljk5IDEwQzE3LjUyIDIyIDIyIDE3LjUyIDIyIDEyUzE3LjUyIDIgMTEuOTkgMnpNMTIgMjBjLTQuNDIgMC04LTMuNTgtOC04czMuNTgtOCA4LTggOCAzLjU4IDggOC0zLjU4IDgtOCA4eiIvPjxwYXRoIGQ9Ik0wIDBoMjR2MjRIMHoiIGZpbGw9Im5vbmUiLz48cGF0aCBmaWxsPSIjRkZGRkZGIiBkPSJNMTIuNSA3SDExdjZsNS4yNSAzLjE1Ljc1LTEuMjMtNC41LTIuNjd6Ii8+PC9zdmc+"));
  background-origin: content-box;
  background-repeat: no-repeat;
  background-size: contain;
  opacity: 1;
  outline: none;
  margin-inline-start: 8px;
  padding-inline-start: 3px;
  padding-inline-end: 3px;
  padding-block: 3px;
  block-size: 1.05em;
  inline-size: 1.05em;
}

input[type="date" i]::-webkit-calendar-picker-indicator:focus-visible,
input[type="datetime-local" i]::-webkit-calendar-picker-indicator:focus-visible,
input[type="month" i]::-webkit-calendar-picker-indicator:focus-visible,
input[type="week" i]::-webkit-calendar-picker-indicator:focus-visible,
input[type="time" i]::-webkit-calendar-picker-indicator:focus-visible {
  outline-style: solid;
  outline-width: 2px;

  outline-color: light-dark(-webkit-focus-ring-color, white);
  outline-offset: -2px;
}

input::-webkit-calendar-picker-indicator:hover {
  background-color: initial;
}

input::-webkit-datetime-edit-ampm-field:focus,
input::-webkit-datetime-edit-day-field:focus,
input::-webkit-datetime-edit-hour-field:focus,
input::-webkit-datetime-edit-millisecond-field:focus,
input::-webkit-datetime-edit-minute-field:focus,
input::-webkit-datetime-edit-month-field:focus,
input::-webkit-datetime-edit-second-field:focus,
input::-webkit-datetime-edit-week-field:focus,
input::-webkit-datetime-edit-year-field:focus {
    background-color: light-dark(highlight, #99C8FF);
    color: light-dark(highlighttext, #000000);
    outline: none;
}

input::-webkit-datetime-edit-year-field[disabled],
input::-webkit-datetime-edit-month-field[disabled],
input::-webkit-datetime-edit-week-field[disabled],
input::-webkit-datetime-edit-day-field[disabled],
input::-webkit-datetime-edit-ampm-field[disabled],
input::-webkit-datetime-edit-hour-field[disabled],
input::-webkit-datetime-edit-millisecond-field[disabled],
input::-webkit-datetime-edit-minute-field[disabled],
input::-webkit-datetime-edit-second-field[disabled] {
    color: light-dark(GrayText, rgb(165, 165, 165));
}

a:-webkit-any-link {
    color: -webkit-link;
    text-decoration: underline;
    cursor: pointer;
}

a:-webkit-any-link:active {
    color: -webkit-activelink
}

a:-webkit-any-link:read-write {
    cursor: text;
}

a:-webkit-any-link:focus-visible {
  outline-offset: 1px;
}

ruby, rt {
    text-indent: 0;
}

ruby {
    display: ruby;
}

rt {
    line-height: normal;
    text-emphasis: none;
}

ruby > rt {
    display: ruby-text;
    font-size: 50%;
    text-align: start;
}

frameset, frame {
    display: block
}

frameset {
    border-color: inherit
}

iframe {
    border: 2px inset
}

fencedframe {
    border: 2px inset;
    object-fit: contain !important;
    object-position: 50% 50% !important;
}

details {
    display: block
}

summary {
    display: block
}

details > summary:first-of-type {
    display: list-item;
    counter-increment: list-item 0;
    list-style: disclosure-closed inside;
}

details[open] > summary:first-of-type {
    list-style-type: disclosure-open;
}

address, blockquote, center, div, figure, figcaption, footer, form, header, hr,
legend, listing, main, p, plaintext, pre, summary, xmp, article, aside, h1, h2,
h3, h4, h5, h6, hgroup, nav, section, search, table, caption, colgroup, col,
thead, tbody, tfoot, tr, td, th, dir, dd, dl, dt, menu, ol, ul, li, bdi,
output, [dir=ltr i], [dir=rtl i], [dir=auto i] {
    unicode-bidi: isolate;
}
bdo, bdo[dir] {
    unicode-bidi: isolate-override;
}
textarea[dir=auto i], pre[dir=auto i] {
    unicode-bidi: plaintext;
}

dialog {

    position: absolute;
    inset-inline-start: 0;
    inset-inline-end: 0;
    width: fit-content;
    height: fit-content;
    margin: auto;
    border: solid;
    padding: 1em;
    background-color: Canvas;
    color: CanvasText;
}

dialog:-internal-dialog-in-top-layer {

    position: fixed;
    overflow: auto;
    inset-block-start: 0;
    inset-block-end: 0;
    max-width: calc(100% - 6px - 2em);
    max-height: calc(100% - 6px - 2em);

    user-select: text;
    visibility: visible;
}

[popover] {
    position: fixed;
    inset: 0;
    width: fit-content;
    height: fit-content;
    margin: auto;
    border: solid;
    padding: 0.25em;
    overflow: auto;
    color: CanvasText;
    background-color: Canvas;
}

dialog:not([open]), [popover]:where(:not(:popover-open)) {
    display: none;
}

dialog[open], [popover]:popover-open {
    display: block;
}

dialog:-internal-dialog-in-top-layer::backdrop,
[popover]:-internal-popover-in-top-layer::backdrop {

    position: fixed;
    inset: 0;
}

dialog:-internal-dialog-in-top-layer::backdrop {

    background-color: rgba(0,0,0,0.1);
}

[popover]:-internal-popover-in-top-layer::backdrop {
    pointer-events: none !important;
    background-color: transparent;
}

@supports blink-feature(OverlayProperty) {
  @supports blink-feature(OverlayGlobalRuleRemoval) {

    dialog, [popover] {
      overlay: none !important;
    }
  }

  dialog:modal, [popover]:popover-open {
      overlay: auto !important;
  }
}

@supports blink-feature(MenuElements) {

    menulist:not(:popover-open) {
      display: none;
    }
}

slot {
    display: contents;
}

@page {

  @top-left-corner {
    text-align: right;
    vertical-align: middle;
  }
  @top-left {
    text-align: left;
    vertical-align: middle;
  }
  @top-center {
    text-align: center;
    vertical-align: middle;
  }
  @top-right {
    text-align: right;
    vertical-align: middle;
  }
  @top-right-corner {
    text-align: left;
    vertical-align: middle;
  }
  @right-top {
    text-align: center;
    vertical-align: top;
  }
  @right-middle {
    text-align: center;
    vertical-align: middle;
  }
  @right-bottom {
    text-align: center;
    vertical-align: bottom;
  }
  @bottom-right-corner {
    text-align: left;
    vertical-align: middle;
  }
  @bottom-right {
    text-align: right;
    vertical-align: middle;
  }
  @bottom-center {
    text-align: center;
    vertical-align: middle;
  }
  @bottom-left {
    text-align: left;
    vertical-align: middle;
  }
  @bottom-left-corner {
    text-align: right;
    vertical-align: middle;
  }
  @left-bottom {
    text-align: center;
    vertical-align: bottom;
  }
  @left-middle {
    text-align: center;
    vertical-align: middle;
  }
  @left-top {
    text-align: center;
    vertical-align: top;
  }
}

thead { break-inside: if(media(overflow-block: paged): avoid;) }
tfoot { break-inside: if(media(overflow-block: paged): avoid;) }

html::spelling-error {
    text-decoration: -internal-spelling-error-color spelling-error;
}

html::grammar-error {
    text-decoration: -internal-grammar-error-color grammar-error;
}

img:is([sizes="auto" i], [sizes^="auto," i]) {
  contain: size !important;
  contain-intrinsic-size: 300px 150px;
}

dialog:where(:modal) {
  interactivity: auto;
}

[inert] {
  interactivity: inert !important;
}

select:not(:-internal-list-box) {
  font: -internal-auto-base(-webkit-small-control, inherit);
  text-shadow: -internal-auto-base(none, inherit);
  text-transform: -internal-auto-base(none, initial);
  text-rendering: -internal-auto-base(auto, inherit);
  letter-spacing: -internal-auto-base(normal, inherit);
  word-spacing: -internal-auto-base(normal, inherit);
  text-align: -internal-auto-base(start, initial);
  text-indent: -internal-auto-base(0px, initial);
  -webkit-rtl-ordering: -internal-auto-base(logical, inherit);
  @supports not blink-feature(CustomizableSelectNewUAStyles) {
    cursor: -internal-auto-base(default, inherit);
  }
  white-space: -internal-auto-base(pre, inherit);

  text-autospace: -internal-auto-base(no-autospace !important, inherit);
  color: -internal-auto-base(FieldText, inherit);
  background-color: -internal-auto-base(Field, transparent);
  border: 1px solid -internal-auto-base(light-dark(#767676, #858585), currentColor);
  padding-block: -internal-auto-base(0, 0.25em);
  padding-inline: -internal-auto-base(0, 0.5em);

  min-inline-size: -internal-auto-base(auto, calc-size(auto, max(size, 24px)));

  min-block-size: -internal-auto-base(auto, calc-size(auto, max(size, 24px, 1lh)));

  gap: -internal-auto-base(initial, 0.5em);
  border-radius: -internal-auto-base(0, 0.5em);
  align-items: -internal-auto-base(center, unset);

  user-select: -internal-auto-base(auto, none);
}
select {
  font: -internal-auto-base(-webkit-small-control, inherit);
  text-shadow: -internal-auto-base(none, inherit);
  text-transform: -internal-auto-base(none, initial);
  text-rendering: -internal-auto-base(auto, inherit);
  letter-spacing: -internal-auto-base(normal, inherit);
  word-spacing: -internal-auto-base(normal, inherit);
  text-align: -internal-auto-base(start, initial);
  text-indent: -internal-auto-base(0px, initial);
  -webkit-rtl-ordering: -internal-auto-base(logical, inherit);
  @supports not blink-feature(CustomizableSelectNewUAStyles) {
    cursor: -internal-auto-base(default, inherit);
  }
  white-space: -internal-auto-base(pre, inherit);

  text-autospace: -internal-auto-base(no-autospace !important, inherit);
  color: -internal-auto-base(FieldText, inherit);
  background-color: -internal-auto-base(Field, transparent);

  min-inline-size: -internal-auto-base(auto, calc-size(auto, max(size, 24px)));
  min-block-size: -internal-auto-base(auto, calc-size(auto, max(size, 24px, 1lh)));

  user-select: -internal-auto-base(auto, none);
}

@supports not blink-feature(CustomizableSelectMultiplePopup) {
  select:not(:-internal-list-box):not([multiple]):not([popover]) {
    display: -internal-auto-base(inline-block, inline-flex);
  }
}
@supports blink-feature(CustomizableSelectMultiplePopup) {
  select:not(:-internal-list-box):not([popover]) {
    display: -internal-auto-base(inline-block, inline-flex);
  }
}

@supports not blink-feature(CustomizableSelectMultiplePopup) {
  select:not(:-internal-list-box):not([multiple]) > button:first-child {
    all: unset;
    display: contents;
    interactivity: inert !important;
  }
}
@supports blink-feature(CustomizableSelectMultiplePopup) {
  select:not(:-internal-list-box) > button:first-child {
    all: unset;
    display: contents;
    interactivity: inert !important;
  }
}

@supports not blink-feature(CustomizableSelectMultiplePopup) {
  select:not(:-internal-list-box):not([multiple]):enabled:hover {
    background-color: -internal-auto-base(Field, color-mix(currentColor 10%, transparent));
  }
  select:not(:-internal-list-box):not([multiple]):enabled:active {
    background-color: -internal-auto-base(Field, color-mix(currentColor 20%, transparent));
  }
  select:not(:-internal-list-box):not([multiple]):disabled {
    opacity: -internal-auto-base(0.7, unset);
    color: -internal-auto-base(light-dark(GrayText, #aaa), color-mix(currentColor 50%, transparent));
    border-color: -internal-auto-base(rgba(118, 118, 118, 0.3), inherit);
  }
}
@supports blink-feature(CustomizableSelectMultiplePopup) {
  select:not(:-internal-list-box):enabled:hover {
    background-color: -internal-auto-base(Field, color-mix(currentColor 10%, transparent));
  }
  select:not(:-internal-list-box):enabled:active {
    background-color: -internal-auto-base(Field, color-mix(currentColor 20%, transparent));
  }
  select:not(:-internal-list-box):disabled {
    opacity: -internal-auto-base(0.7, unset);
    color: -internal-auto-base(light-dark(GrayText, #aaa), color-mix(currentColor 50%, transparent));
    border-color: -internal-auto-base(rgba(118, 118, 118, 0.3), inherit);
  }
}

@supports not blink-feature(CustomizableSelectMultiplePopup) {
  select:not(:-internal-list-box):not([multiple]) > button:first-child,
  select::picker(select) {
    white-space: normal;
  }
}
@supports blink-feature(CustomizableSelectMultiplePopup) {
  select:not(:-internal-list-box) > button:first-child,
  select::picker(select) {
    white-space: normal;
  }
}

select:not(:-internal-list-box)::picker(select) {
  box-sizing: border-box;
  border: 1px solid -internal-auto-base(light-dark(#767676, #858585), currentColor);
  border-radius: -internal-auto-base(2px, 0);
  padding: 0;
  color: -internal-auto-base(inherit, CanvasText);
  background-color: Canvas;
  margin: 0;
  inset: auto;
  min-inline-size: anchor-size(self-inline);

  min-block-size: -internal-auto-base(0, 1lh);

  max-block-size: stretch;
  overflow: auto;

  position-area: self-block-end span-self-inline-end;
  position-try-order: most-block-size;
  position-try-fallbacks:
    self-block-start span-self-inline-end,
    self-block-end span-self-inline-start,
    self-block-start span-self-inline-start;
}

select:not(:-internal-list-box) option {

  min-inline-size: 24px;

  min-block-size: -internal-auto-base(24px, max(24px, 1lh));
  font-weight: -internal-auto-base(normal, inherit);
  align-items: center;
  gap: 0.5em;
}
select:not(:-internal-list-box):not([multiple]) option {
  padding-inline: -internal-auto-base(2px, 0.5em);
  padding-block-end: -internal-auto-base(1px, 0);
  display: -internal-auto-base(block, flex);
}

select:not(:-internal-list-box)[multiple] option {
  padding-inline: 0.5em;
  padding-block-end: 0;
  display: flex;
}

select:not(:-internal-list-box) option:enabled:hover {
  background-color: color-mix(currentColor 10%, transparent);
}
select:not(:-internal-list-box) option:enabled:active {
  background-color: color-mix(currentColor 20%, transparent);
}
select:not(:-internal-list-box) option:disabled {
  color: -internal-auto-base(inherit, color-mix(currentColor 50%, transparent));
}
select:not(:-internal-list-box)[multiple] option:disabled {

  color: color-mix(currentColor 50%, transparent);
}

select:-internal-list-box option:enabled:active {
  background-color: color-mix(currentColor 20%, transparent);
}

select option::checkmark {
  content: '\2713' / '';
}

select[multiple] option::checkmark {

  height: -internal-auto-base(13px, initial);
  content: -internal-auto-base(url(data:image/svg+xml,%3Csvg%20xmlns%3D%22http%3A%2F%2Fwww.w3.org%2F2000%2Fsvg%22%20width%3D%2213%22%20height%3D%2213%22%20viewBox%3D%220%200%2013%2013%22%20fill%3D%22none%22%3E%3Crect%20x%3D%220.5%22%20y%3D%220.5%22%20width%3D%2212%22%20height%3D%2212%22%20rx%3D%222%22%20fill%3D%22none%22%20stroke%3D%22%23767676%22%20stroke-width%3D%221%22%2F%3E%3C%2Fsvg%3E), '\2713' / '');
}
select[multiple] option:checked::checkmark {
  content: -internal-auto-base(url(data:image/svg+xml,%3Csvg%20xmlns%3D%22http%3A%2F%2Fwww.w3.org%2F2000%2Fsvg%22%20width%3D%2213%22%20height%3D%2213%22%20viewBox%3D%220%200%2013%2013%22%20fill%3D%22none%22%3E%3Crect%20x%3D%220%22%20y%3D%220%22%20width%3D%2213%22%20height%3D%2213%22%20rx%3D%222%22%20fill%3D%22%230075FF%22%2F%3E%3Cpath%20d%3D%22M2.6%207%20l2.6%202.5%20L10.4%202.6%22%20stroke%3D%22%23ffffff%22%20stroke-width%3D%222%22%2F%3E%3C%2Fsvg%3E), '\2713' / '');
}
select[multiple] option:disabled::checkmark {
  content: -internal-auto-base(url(data:image/svg+xml,%3Csvg%20xmlns%3D%22http%3A%2F%2Fwww.w3.org%2F2000%2Fsvg%22%20width%3D%2213%22%20height%3D%2213%22%20viewBox%3D%220%200%2013%2013%22%20fill%3D%22none%22%3E%3Crect%20x%3D%220.5%22%20y%3D%220.5%22%20width%3D%2212%22%20height%3D%2212%22%20rx%3D%222%22%20fill%3D%22none%22%20stroke%3D%22%23767676%22%20stroke-opacity%3D%2260%25%22%20fill-opacity%3D%2260%25%22%20stroke-width%3D%221%22%2F%3E%3C%2Fsvg%3E), '\2713' / '');
}
select[multiple] option:checked:disabled::checkmark {
  content: -internal-auto-base(url(data:image/svg+xml,%3Csvg%20xmlns%3D%22http%3A%2F%2Fwww.w3.org%2F2000%2Fsvg%22%20width%3D%2213%22%20height%3D%2213%22%20viewBox%3D%220%200%2013%2013%22%20fill%3D%22none%22%3E%3Crect%20x%3D%220%22%20y%3D%220%22%20width%3D%2213%22%20height%3D%2213%22%20rx%3D%222%22%20fill%3D%22%23767676%22%20fill-opacity%3D%2260%25%22%2F%3E%3Cpath%20d%3D%22M2.6%207%20l2.6%202.5%20L10.4%202.6%22%20stroke%3D%22%23ffffff%22%20stroke-opacity%3D%2260%25%22%20stroke-width%3D%222%22%2F%3E%3C%2Fsvg%3E), '\2713' / '');
}

select option:not(:checked)::checkmark {

  visibility: -internal-auto-base(visible, hidden);
}

select:-internal-autofill-selected,
select::-internal-select-autofill-preview[popover] {
  background-image: none;
  background-color: light-dark(#E8F0FE, rgba(70, 90, 126, 0.4));
  color: FieldText;
}
select::-internal-select-autofill-preview[popover]:popover-open {
  display: grid;
  align-items: center;
  position-area: center;
  height: calc(anchor-size(height) - 2px);
  width: calc(anchor-size(width) - 2px);
  margin: 0;
  padding: 0;
  border: 1px solid black;
}
select::-internal-select-autofill-preview-text {
  overflow: hidden;
  text-overflow: ellipsis;
  text-align: start;
  padding-inline: -internal-auto-base(2px, 0.5em);
  white-space: nowrap;
  font: -webkit-small-control !important;

  @supports blink-feature(AutofillPreviewGenericFontFamily) {
    font-family: sans-serif !important;
  }
  font-feature-settings: normal !important;
}

@supports not blink-feature(CustomizableSelectMultiplePopup) {
  select:not(:-internal-list-box):not([multiple])::picker-icon {
    content: -internal-auto-base(none, counter(fake-counter-name, disclosure-open));

    display: block;
    margin-inline-start: auto;
  }
}
@supports blink-feature(CustomizableSelectMultiplePopup) {
  select:not(:-internal-list-box)::picker-icon {
    content: -internal-auto-base(none, counter(fake-counter-name, disclosure-open));
    display: block;
    margin-inline-start: auto;
  }
}

select:-internal-list-box::picker-icon {
  display: none !important;
}

select optgroup::-internal-optgroup-label {
  padding-inline: -internal-auto-base(2px, 0.5em);
  padding-block: -internal-auto-base(0 1px, 0);
  min-height: -internal-auto-base(1.2em, auto);
}
select optgroup legend {
  padding-inline: -internal-auto-base(2px, 0.5em);
  min-block-size: -internal-auto-base(initial, 1lh);
}

select:-internal-list-box optgroup option,
select:not(:-internal-list-box) optgroup option {
  padding-inline-start: -internal-auto-base(20px, 0.5em);
  font-weight: normal;
}

select:not(:-internal-list-box)[multiple] optgroup::-internal-optgroup-label,
select:not(:-internal-list-box)[multiple] optgroup legend {
  padding-inline: 0.5em;
  padding-block: 0;
}
select:not(:-internal-list-box)[multiple] optgroup option {
  padding-inline-start: -internal-auto-base(1em, 0.5em);
  font-weight: normal;
}

select:not(:-internal-select-has-slotted-button)::-internal-select-button-slot {
  display: none;
}
select:-internal-select-has-slotted-button::-internal-select-inner-element {
  display: -internal-auto-base(block, none);
}
select:-internal-select-has-slotted-button::-internal-select-button-slot {
  display: -internal-auto-base(none, contents);
}

option::-internal-option-label-container {
  display: -internal-auto-base(contents, none);
}
option::-internal-option-slot {
  display: -internal-auto-base(none, contents);
}

option[label]:not([label=""])::-internal-option-label-container {
  display: contents;
}
option[label]:not([label=""])::-internal-option-slot {
  display: none;
}

select optgroup optgroup {
  display: none;
}

@supports blink-feature(MenuElements) {
  menubar {
    display: inline-flex;
    flex-direction: row;
    gap: 0.5em;
    width: max-content;
    background-color: transparent;
    border: 1px solid currentColor;
    border-radius: 0.25em;
    padding: 0.25em;
  }

  menulist {
    display: block;
    position: fixed;
    margin: 0;
    inset: auto;

    width: max-content;
    max-block-size: stretch;
    overflow: auto;
    color: CanvasText;
    background-color: Canvas;
    border: 1px solid currentColor;
    padding: 0.25em;

    position-area: block-end span-inline-end;
  }

  menulist:-internal-popover-in-top-layer::backdrop {
    pointer-events: none !important;
  }

  menulist:-internal-menulist-popover-with-menulist-anchor {

    position-area: inline-end span-block-end;
  }

  menulist > fieldset {

    margin-inline: 0;
    border: none;
    padding-block: 0;
    padding-inline: 0;
  }

  menulist > hr {
    color: inherit;
    margin-inline: 0;
    border: none;
    border-block-start: 1px solid currentColor;
  }

  menuitem::checkmark {
    content: '\2713' / '';
  }

  menuitem:not(:checked)::checkmark {
    visibility: hidden;
  }

  menuitem::expand-icon {
    content: counter(fake-counter-name, disclosure-closed);

    margin-inline-start: auto;
  }

  submenu {
    display: contents;
  }

  menuitem {
    display: inline-flex;

    interest-delay-start: calc(infinity * 1s);
  }

  menubar:where(:-internal-has-open-menuitem) menuitem {
    interest-delay-start: 0s;
  }

  menulist menuitem {
    display: flex;
    interest-delay-start: normal;
  }

  menubar, menulist {
    menuitem {
      align-items: center;
      user-select: none;
      gap: 0.5em;

      min-inline-size: 24px;
      min-block-size: max(24px, 1lh);

      font-weight: inherit;
      padding-inline: 0.5em;
    }

    menuitem:enabled:hover {
      background-color: color-mix(currentColor 10%, transparent);
    }
    menuitem:disabled {
      color: color-mix(currentColor 50%, transparent);
    }

    a:any-link, img[usemap] {

      display: none;
    }
  }
}

[overscrollcontainer] {
  -internal-overscroll-container: auto;
}

[overscrollcontainer] > [overscrollarea]::overscroll-backdrop {
  display: none;
  position: absolute;
  inset: 0;
  background-color: rgba(0,0,0,0.1);
}

[overscrollcontainer] > [overscrollarea]:overscroll-open::overscroll-backdrop {
  display: block;
}

@supports blink-feature(CustomizableCombobox) {

  input:-internal-text-field::-webkit-calendar-picker-indicator {
    display: -internal-auto-base(list-item, none);
  }

  datalist:popover-open {

    position: fixed;
    inset: 0;
    width: fit-content;
    height: fit-content;
    margin: auto;
    border: solid;
    padding: 0.25em;
    overflow: auto;
    color: CanvasText;
    background-color: Canvas;

    display: block;

    box-sizing: border-box;
    border: 1px solid;
    padding: 0;
    color: inherit;
    background-color: Canvas;
    margin: 0;
    inset: auto;
    min-inline-size: anchor-size(self-inline);

    max-block-size: stretch;
    overflow: auto;

    position-area: self-block-end span-self-inline-end;
    position-try-order: most-block-size;
    position-try-fallbacks:
        self-block-start span-self-inline-end,
        self-block-end span-self-inline-start,
        self-block-start span-self-inline-start;
  }

  datalist option {
    min-inline-size: 24px;

    min-block-size: -internal-auto-base(24px, max(24px, 1lh));
    font-weight: -internal-auto-base(normal, inherit);
    padding-inline: -internal-auto-base(2px, 0.5em);
    padding-block-end: -internal-auto-base(1px, 0);
  }

  datalist option:active-option {
    outline: black auto 1px;
  }
  option:filtered {
    display: none;
  }

  select:-internal-list-box:-internal-select-contains-input,
  select:-internal-select-contains-input::picker(select):popover-open {
    overflow: clip;
    display: inline-flex;
    flex-direction: column;
    block-size: -internal-auto-base(initial, calc(max(24px, 1lh) * (1 + attr(size type(<integer>), 4))));
  }
  select::select-listbox {
    overflow: auto;
    flex: 1;
    min-height: 0;
  }
}

@supports blink-feature(FilterableSelect) {
  option:active-option {
    outline: black auto 1px;
  }

  option:filtered,
  select:not(:-internal-list-box):not([multiple]) option:filtered,
  select:not(:-internal-list-box)[multiple] option:filtered {
    display: none;
  }
}
)css";

const char kInputMultipleFieldsSheet[] = R"css(
input[type="date" i],
input[type="datetime-local" i],
input[type="month" i],
input[type="time" i],
input[type="week" i] {
    padding: 0;
    cursor: default;

    @supports not blink-feature(AppearanceBase) {
        font-family: monospace;
        padding-inline-start: 1px;
    }

    @supports blink-feature(AppearanceBase) {
        font-family: -internal-auto-base(monospace, revert-rule);
        padding-inline-start: -internal-auto-base(1px, revert-rule);
    }
}

@supports blink-feature(AppearanceBase) {
    input[type="date" i]:disabled,
    input[type="datetime-local" i]:disabled,
    input[type="month" i]:disabled,
    input[type="time" i]:disabled,
    input[type="week" i]:disabled {
        cursor: -internal-auto-base(default, not-allowed);
    }
}

input::-webkit-datetime-edit {
    flex: 1;
    min-width: 0;
    -webkit-user-modify: read-only !important;
    display: inline-block;
    overflow: hidden;
}

input::-internal-datetime-container {
    display: flex;
    align-items: center;
}

input::-webkit-datetime-edit-fields-wrapper {
    -webkit-user-modify: read-only !important;
    display: inline-block;
    padding: 1px 0;
    white-space: pre;
}

input::-webkit-datetime-edit-ampm-field,
input::-webkit-datetime-edit-day-field,
input::-webkit-datetime-edit-hour-field,
input::-webkit-datetime-edit-millisecond-field,
input::-webkit-datetime-edit-minute-field,
input::-webkit-datetime-edit-month-field,
input::-webkit-datetime-edit-second-field,
input::-webkit-datetime-edit-week-field,
input::-webkit-datetime-edit-year-field {
    -webkit-user-modify: read-only !important;
    border: none;
    display: inline;
    font: inherit !important;
    padding: 1px;
}

input::-webkit-datetime-edit-text {
    -webkit-user-modify: read-only !important;
    display: inline;
    font: inherit !important;
}

input[type="date" i]::-webkit-inner-spin-button,
input[type="datetime" i]::-webkit-inner-spin-button,
input[type="datetime-local" i]::-webkit-inner-spin-button,
input[type="month" i]::-webkit-inner-spin-button,
input[type="time" i]::-webkit-inner-spin-button,
input[type="week" i]::-webkit-inner-spin-button {

    height: 1.5em;
    margin-inline-start: 2px;
}
)css";

}  // namespace mitto::sheets
