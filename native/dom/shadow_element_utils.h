// Copyright 2016 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The parts of the user agent's shadow trees of controls, by their ids and the
// names of their pseudo-elements.
//
// Upstream: third_party/blink/renderer/core/html/shadow/shadow_element_names.json5
// Upstream: third_party/blink/renderer/core/html/shadow/shadow_element_utils.h
// Upstream: third_party/blink/renderer/core/html/shadow/shadow_element_utils.cc

#ifndef MITTO_DOM_SHADOW_ELEMENT_UTILS_H_
#define MITTO_DOM_SHADOW_ELEMENT_UTILS_H_

namespace mitto {

class Element;
class Node;

// The ids of shadow_element_names.json5 in the tree of a control or a
// <details>.
inline constexpr char16_t kIdDateTimeEdit[] = u"date-time-edit";
inline constexpr char16_t kIdDetailsContent[] = u"details-content";
inline constexpr char16_t kIdEditingViewPort[] = u"editing-view-port";
inline constexpr char16_t kIdFileUploadButton[] = u"file-upload-button";
inline constexpr char16_t kIdPickerIndicator[] = u"picker";
inline constexpr char16_t kIdPlaceholder[] = u"placeholder";
inline constexpr char16_t kIdSelectOptions[] = u"select-options";
inline constexpr char16_t kIdSearchClearButton[] = u"search-clear";
inline constexpr char16_t kIdSliderThumb[] = u"thumb";
inline constexpr char16_t kIdSliderTrack[] = u"track";
inline constexpr char16_t kIdSpinButton[] = u"spin";
inline constexpr char16_t kIdTextFieldContainer[] = u"text-field-container";

// Its names of pseudo-elements.
inline constexpr char16_t kPseudoCalendarPickerIndicator[] =
    u"-webkit-calendar-picker-indicator";
inline constexpr char16_t kPseudoFileUploadButton[] =
    u"-webkit-file-upload-button";
inline constexpr char16_t kPseudoMeterInnerElement[] =
    u"-webkit-meter-inner-element";
inline constexpr char16_t kPseudoOptGroupLabel[] = u"-internal-optgroup-label";
inline constexpr char16_t kPseudoOptionLabelContainer[] =
    u"-internal-option-label-container";
inline constexpr char16_t kPseudoOptionSlot[] = u"-internal-option-slot";
inline constexpr char16_t kPseudoPickerSelect[] = u"picker(select)";
inline constexpr char16_t kPseudoSelectButtonSlot[] =
    u"-internal-select-button-slot";
inline constexpr char16_t kPseudoSelectInnerElement[] =
    u"-internal-select-inner-element";
inline constexpr char16_t kPseudoSliderContainer[] =
    u"-webkit-slider-container";
inline constexpr char16_t kPseudoSliderThumb[] = u"-webkit-slider-thumb";
inline constexpr char16_t kPseudoSliderTrack[] =
    u"-webkit-slider-runnable-track";

// Whether `element` is the box around a range's track, or `node`, which may be
// null, its thumb.
bool IsSliderContainer(const Element& element);
bool IsSliderThumb(const Node* node);
// Whether `node`, which may be null, is the box around a text field's inner
// editor and buttons, or the placeholder of a text control.
bool IsTextControlContainer(const Node* node);
bool IsTextControlPlaceholder(const Node* node);

}  // namespace mitto

#endif  // MITTO_DOM_SHADOW_ELEMENT_UTILS_H_
