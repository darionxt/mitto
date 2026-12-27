// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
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

#include "mitto/dom/style_invalidation.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/fixed_flat_set.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "mitto/css/css_selector.h"
#include "mitto/dom/attribute_names.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/node.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/style_version.h"
#include "mitto/style/rule_features.h"
#include "mitto/style/system_colors.h"

namespace mitto::style_invalidation {

namespace {

// The engine of the node's document, or null where no style is up to date.
StyleEngine* EngineFor(const Node& node) {
  StyleEngine* const engine = node.GetDocument().GetStyleEngine();
  return engine && !engine->IsEverythingOutdated() ? engine : nullptr;
}

// The same for a change of the element itself, which changes no style while it
// is in no document, as Blink's StyleEngine::ShouldSkipInvalidationFor() has
// it.
StyleEngine* EngineForChangeOf(const Element& element) {
  // The engine first, as the other walks up to the root.
  StyleEngine* const engine = EngineFor(element);
  return engine && element.IsConnected() ? engine : nullptr;
}

// Whether the document's own sheets, the presentational hints and the states of
// elements leave the attribute alone, so that only a selector or attr() reads
// it: one of these, or one that Blink has no name for, as those of a page's
// own scripts are. Of the rest, few change often.
bool IsForSelectorsAlone(const QualifiedName& name) {
  static constexpr auto kNames = base::MakeFixedFlatSet<std::u16string_view>(
      {u"alt", u"class", u"id", u"requiredExtensions", u"role", u"style",
       u"systemLanguage", u"title", u"viewBox"});
  return !name.namespace_uri && (kNames.contains(name.local_name) ||
                                 name.local_name.starts_with(u"aria-") ||
                                 name.local_name.starts_with(u"data-") ||
                                 !IsKnownAttribute(name.local_name));
}

// An element with a page's shadow tree, one of MathML, or a sheet in SVG.
// Others go by it and by its children.
bool IsMoreThanAnHtmlElement(const Element& element) {
  return element.AuthorShadowRoot() ||
         element.NamespaceURI() == html_names::kMathMlNamespace ||
         (!element.IsHTMLElement() && element.LocalName() == u"style");
}

// A control whose style is no other's business but by whether it is valid and
// which button of its form is the default one. A radio button answers for all
// of its group.
bool IsControl(const Element& element) {
  return element.HasHTMLTagName(u"button") ||
         element.HasHTMLTagName(u"select") ||
         element.HasHTMLTagName(u"textarea") ||
         (element.HasHTMLTagName(u"input") &&
          static_cast<const HTMLInputElement&>(element).Type() != u"radio");
}

// Whether the element has to do with the styles of others by more than rules
// as it comes, goes or changes, and by more than a control has: as the part of
// a form, of a select, of a picture or of the head, or as a child that the user
// agent's sheets count.
bool IsMoreThanAnElement(const Element& element) {
  static constexpr auto kNames = base::MakeFixedFlatSet<std::u16string_view>(
      {u"base",     u"body",   u"datalist", u"details", u"fieldset", u"frame",
       u"frameset", u"head",   u"hr",       u"html",    u"legend",   u"link",
       u"meta",     u"object", u"optgroup", u"option",  u"output",   u"picture",
       u"slot",     u"source", u"style",    u"summary"});
  return IsMoreThanAnHtmlElement(element) ||
         (element.HasHTMLTagName(u"input") && !IsControl(element)) ||
         (element.IsHTMLElement() && (kNames.contains(element.LocalName()) ||
                                      static_cast<const HTMLElement&>(element)
                                          .IsFormAssociatedCustomElement()));
}

// Whether others go by the children of `parent` also where those are no more
// than elements and text: by the text of a sheet or a text area, the first
// child of a select, or what a slot or an object shows. All that others go by
// in a body, a form or a fieldset is more than an element itself.
bool HasMoreThanChildren(const Element& parent) {
  static constexpr auto kNames = base::MakeFixedFlatSet<std::u16string_view>(
      {u"details", u"object", u"select", u"slot", u"style", u"textarea"});
  return IsMoreThanAnHtmlElement(parent) ||
         (parent.IsHTMLElement() && kNames.contains(parent.LocalName()));
}

// Whether `element` is one of the name or is in one.
bool IsIn(const Element* element, std::u16string_view html_name) {
  for (; element; element = element->ParentElement()) {
    if (element->HasHTMLTagName(html_name)) {
      return true;
    }
  }
  return false;
}

// Whether the element is what a select in `root` lists, which nothing goes by
// but that select.
bool IsListedIn(const Element& root, const Element& element) {
  if (!element.HasHTMLTagName(u"option") &&
      !element.HasHTMLTagName(u"optgroup") && !element.HasHTMLTagName(u"hr")) {
    return false;
  }
  for (const Element* ancestor = &element; ancestor != &root;) {
    ancestor = ancestor->ParentElement();
    if (ancestor->HasHTMLTagName(u"select")) {
      return true;
    }
  }
  return false;
}

// What is in a tree that comes or goes.
enum class Contents { kElements, kControls, kMoreThanElements };

Contents ContentsOf(const Element& root) {
  Contents contents = Contents::kElements;
  for (const Node* node = &root; node; node = node->NextInTree(&root)) {
    if (!node->IsElementNode()) {
      continue;
    }
    const auto& element = static_cast<const Element&>(*node);
    if (IsMoreThanAnElement(element) && !IsListedIn(root, element)) {
      return Contents::kMoreThanElements;
    }
    if (IsControl(element)) {
      contents = Contents::kControls;
    }
  }
  return contents;
}

// How far it reaches that a form or a fieldset is valid or no longer is.
StyleReach ReachOfValidity(const RuleFeatures& features) {
  return std::max(features.OfPseudoClass(CssPseudoType::kValid),
                  features.OfPseudoClass(CssPseudoType::kInvalid));
}

// Controls came into `parent` or left it, or a shadow root where that is null.
// They count for the fieldsets around them, and DidChangeForm() tells of their
// forms. A select goes by the controls in it, whatever they are.
void DidChangeControls(StyleEngine& engine, Element* parent) {
  if (IsIn(parent, u"select")) {
    engine.DidChangeEverything();
    return;
  }
  const StyleReach reach = ReachOfValidity(engine.Features());
  for (Element* ancestor = parent; ancestor;
       ancestor = ancestor->ParentElement()) {
    if (ancestor->HasHTMLTagName(u"fieldset")) {
      engine.DidChange(*ancestor, reach);
    }
  }
}

// The value of a control changed, or whether it is valid for another reason.
// The states below are its own, but for the forms and fieldsets that are valid
// with it, so a script that sets the values of many fields renews no style of
// the others.
void DidChangeValue(StyleEngine& engine, Element& control) {
  // The buttons of a radio button's group are valid with it, and the text of a
  // field can give it a direction.
  if (!IsControl(control) || engine.AsksForTextDirection()) {
    engine.DidChangeEverything();
    return;
  }
  const RuleFeatures& features = engine.Features();
  StyleReach reach = StyleReach::kNone;
  for (const CssPseudoType type :
       {CssPseudoType::kInRange, CssPseudoType::kInvalid,
        CssPseudoType::kOutOfRange, CssPseudoType::kPlaceholderShown,
        CssPseudoType::kUserInvalid, CssPseudoType::kUserValid,
        CssPseudoType::kValid}) {
    reach = std::max(reach, features.OfPseudoClass(type));
  }
  engine.DidChange(control, reach);
  if (Element* const form = static_cast<HTMLElement&>(control).FormOwner()) {
    engine.DidChange(*form, ReachOfValidity(features));
  }
  DidChangeControls(engine, control.ParentElement());
}

// How far a change of the attribute's value reaches through the selectors that
// ask for it and through attr().
StyleReach ReachOfAttribute(const StyleEngine& engine,
                            Element& element,
                            std::u16string_view local_name) {
  const StyleReach reach = engine.Features().OfAttribute(local_name);
  return element.GetStyleMarks().reads_attributes
             ? std::max(reach, StyleReach::kElement)
             : reach;
}

// The names of both lists that the other does not have.
std::vector<std::u16string_view> ChangedNames(const std::u16string* old_value,
                                              const std::u16string* new_value) {
  const auto names = [](const std::u16string* value) {
    std::vector<std::u16string_view> result;
    if (value) {
      result =
          base::SplitStringPiece(*value, u" \t\n\f\r", base::KEEP_WHITESPACE,
                                 base::SPLIT_WANT_NONEMPTY);
      std::ranges::sort(result);
    }
    return result;
  };
  std::vector<std::u16string_view> changed;
  std::ranges::set_symmetric_difference(names(old_value), names(new_value),
                                        std::back_inserter(changed));
  return changed;
}

// What `child` being between `previous` and `next`, or no longer, does to the
// styles of others in `parent`.
void DidChangeChildren(StyleEngine& engine,
                       Node& parent,
                       const Node& child,
                       const Node* previous,
                       const Node* next) {
  // The boxes go by the children and their text, also where no style does.
  engine.DidChangeTree();
  const auto is_before_element = [](const Node* node) {
    while (node && !node->IsElementNode()) {
      node = node->NextSibling();
    }
    return node != nullptr;
  };
  const auto is_after_element = [](const Node* node) {
    while (node && !node->IsElementNode()) {
      node = node->PreviousSibling();
    }
    return node != nullptr;
  };

  const RuleFeatures& features = engine.Features();
  Element* const parent_element =
      parent.IsElementNode() ? static_cast<Element*>(&parent) : nullptr;
  Element* const container =
      parent_element ? parent_element : parent.OwnerShadowHost();
  if (!container || features.AskForRelatives() ||
      engine.AsksForTextDirection() || engine.AsksForElementsById() ||
      (parent_element &&
       // An option's text is its value, by which its select is valid or not.
       (HasMoreThanChildren(*parent_element) ||
        IsIn(parent_element, u"option")))) {
    engine.DidChangeEverything();
    return;
  }
  if (parent_element) {
    engine.DidChange(*parent_element,
                     features.OfPseudoClass(CssPseudoType::kEmpty));
  }
  if (!child.IsElementNode()) {
    return;
  }
  switch (ContentsOf(static_cast<const Element&>(child))) {
    case Contents::kElements:
      break;
    case Contents::kControls:
      DidChangeControls(engine, parent_element);
      break;
    case Contents::kMoreThanElements:
      engine.DidChangeEverything();
      return;
  }
  if ((engine.AsksForSiblingsBefore() && is_before_element(next)) ||
      (engine.AsksForSiblingsAfter() && is_after_element(previous))) {
    engine.DidChangeContentOf(*container);
  }
}

}  // namespace

void DidChangeDocument(Document& document) {
  if (StyleEngine* const engine = EngineFor(document)) {
    engine->DidChangeEverything();
  }
}

// Upstream: third_party/blink/renderer/core/css/style_engine.cc
void DidChangeFirstBodyElement(Document& document) {
  // Only the tables of quirks mode go by its color.
  if (!document.InQuirksMode()) {
    return;
  }
  if (!document.FirstBodyElement()) {
    document.GetTextLinkColors().text = std::nullopt;
  }
  DidChangeDocument(document);
}

void DidChangeAttribute(Element& element,
                        const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) {
  StyleEngine* const engine = EngineForChangeOf(element);
  if (!engine) {
    return;
  }
  if (!IsForSelectorsAlone(name) ||
      (name.local_name == u"id" && engine->AsksForElementsById())) {
    engine->DidChangeEverything();
    return;
  }
  if (name.local_name == u"viewBox" ||
      name.local_name == u"requiredExtensions" ||
      name.local_name == u"systemLanguage") {
    // What is drawn goes by them, though no style does.
    engine->DidChangeTree();
  }
  const RuleFeatures& features = engine->Features();
  StyleReach reach = ReachOfAttribute(*engine, element, name.local_name);
  const bool in_quirks_mode = element.GetDocument().InQuirksMode();
  const auto name_for_lookup = [in_quirks_mode](std::u16string_view text) {
    return in_quirks_mode ? base::ToLowerASCII(text) : std::u16string(text);
  };
  if (name.local_name == u"class") {
    for (const std::u16string_view changed :
         ChangedNames(old_value, new_value)) {
      reach = std::max(reach, features.OfClass(name_for_lookup(changed)));
    }
  } else if (name.local_name == u"id") {
    for (const std::u16string* const id : {old_value, new_value}) {
      if (id) {
        reach = std::max(reach, features.OfId(name_for_lookup(*id)));
      }
    }
  }
  engine->DidChange(element, reach);
}

void DidChangeInlineStyle(Element& element) {
  RunStyleChangeCallbacks();
  if (StyleEngine* const engine = EngineForChangeOf(element)) {
    // The attribute may come later, and tells nobody then.
    engine->DidChange(element,
                      std::max(StyleReach::kElement,
                               ReachOfAttribute(*engine, element, u"style")));
  }
}

void DidChangeStyleOf(Element& element) {
  RunStyleChangeCallbacks();
  if (StyleEngine* const engine = EngineForChangeOf(element)) {
    engine->DidChange(element, StyleReach::kElement);
  }
}

void DidChangePseudoClass(Element& element, CssPseudoType type) {
  RunStyleChangeCallbacks();
  StyleEngine* const engine = EngineForChangeOf(element);
  if (!engine) {
    return;
  }
  switch (type) {
    // What nothing but a selector asks for.
    case CssPseudoType::kDefined:
    case CssPseudoType::kState:
      engine->DidChange(element, engine->Features().OfPseudoClass(type));
      return;
    case CssPseudoType::kInRange:
    case CssPseudoType::kInvalid:
    case CssPseudoType::kOutOfRange:
    case CssPseudoType::kPlaceholderShown:
    case CssPseudoType::kUserInvalid:
    case CssPseudoType::kUserValid:
    case CssPseudoType::kValid:
      DidChangeValue(*engine, element);
      return;
    default:
      engine->DidChangeEverything();
      return;
  }
}

void DidChangeForm(Element& control,
                   HTMLFormElement* old_form,
                   HTMLFormElement* new_form) {
  StyleEngine* const engine = EngineFor(control);
  if (!engine) {
    return;
  }
  const RuleFeatures& features = engine->Features();
  // Which button of a form is the default one goes by all of them.
  if (!IsControl(control) ||
      features.OfPseudoClass(CssPseudoType::kDefault) != StyleReach::kNone) {
    engine->DidChangeEverything();
    return;
  }
  for (HTMLFormElement* const form : {old_form, new_form}) {
    if (form) {
      engine->DidChange(*form, ReachOfValidity(features));
    }
  }
}

// In the user agent's own shadow trees no rule goes by what is beside an
// element or in it, and no element outside goes by them. So a change there
// concerns the boxes alone, and a script that sets the value of a field a
// thousand times renews no other style.
void DidInsertChild(Node& parent, Node& child) {
  StyleEngine* const engine = EngineFor(parent);
  if (!engine || !parent.IsConnected()) {
    return;
  }
  if (child.IsElementNode()) {
    // It may have had a style in another place.
    engine->DidChange(static_cast<Element&>(child), StyleReach::kDescendants);
  } else if (!child.IsTextNode()) {
    return;
  }
  if (parent.IsInUserAgentShadowRoot()) {
    engine->DidChangeTree();
    return;
  }
  DidChangeChildren(*engine, parent, child, child.PreviousSibling(),
                    child.NextSibling());
}

void DidRemoveChild(Node& parent,
                    Node& child,
                    const Node* previous,
                    const Node* next) {
  StyleEngine* const engine = EngineFor(parent);
  if (!engine || !parent.IsConnected() ||
      (!child.IsElementNode() && !child.IsTextNode())) {
    return;
  }
  if (parent.IsInUserAgentShadowRoot()) {
    engine->DidChangeTree();
    return;
  }
  DidChangeChildren(*engine, parent, child, previous, next);
}

void DidChangeText(CharacterData& text) {
  if (!text.IsTextNode()) {
    return;
  }
  RunStyleChangeCallbacks();
  Node* const parent = text.ParentNode();
  StyleEngine* const engine = EngineFor(text);
  if (!parent || !engine || !text.IsConnected()) {
    return;
  }
  if (parent->IsInUserAgentShadowRoot()) {
    engine->DidChangeTree();
    return;
  }
  DidChangeChildren(*engine, *parent, text, /*previous=*/nullptr,
                    /*next=*/nullptr);
}

void DidFinishParsingChildren(Element& element) {
  RunStyleChangeCallbacks();
  StyleEngine* const engine = EngineFor(element);
  if (!engine || !element.IsConnected()) {
    return;
  }
  if (engine->Features().AskForRelatives()) {
    engine->DidChangeEverything();
  } else if (engine->AsksForSiblingsAfter()) {
    engine->DidChangeContentOf(element);
  }
}

}  // namespace mitto::style_invalidation
