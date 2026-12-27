// Copyright 2016 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The parts of a text control's own shadow tree, by their ids.
//
// Upstream: third_party/blink/renderer/core/html/shadow/shadow_element_names.json5
// Upstream: third_party/blink/renderer/core/html/shadow/shadow_element_utils.h
// Upstream: third_party/blink/renderer/core/html/shadow/shadow_element_utils.cc

#ifndef MITTO_DOM_SHADOW_ELEMENT_UTILS_H_
#define MITTO_DOM_SHADOW_ELEMENT_UTILS_H_

namespace mitto {

class Node;

// The ids of shadow_element_names.json5 in an input's or a <textarea>'s tree.
inline constexpr char16_t kIdEditingViewPort[] = u"editing-view-port";
inline constexpr char16_t kIdPickerIndicator[] = u"picker";
inline constexpr char16_t kIdPlaceholder[] = u"placeholder";
inline constexpr char16_t kIdSearchClearButton[] = u"search-clear";
inline constexpr char16_t kIdSpinButton[] = u"spin";
inline constexpr char16_t kIdTextFieldContainer[] = u"text-field-container";

// Whether `node`, which may be null, is the box around a text field's inner
// editor and buttons, or the placeholder of a text control.
bool IsTextControlContainer(const Node* node);
bool IsTextControlPlaceholder(const Node* node);

}  // namespace mitto

#endif  // MITTO_DOM_SHADOW_ELEMENT_UTILS_H_
